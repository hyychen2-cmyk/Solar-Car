#include "stm32f10x.h"
#include "UID_Storage.h"

#include <stddef.h>
#include <string.h>

/*
 * ============================ 文件整体流程 ============================
 *
 * RAM 中的 uid_map 负责程序运行时快速查找，但 RAM 断电后会丢失。
 * 为了让现场录入的 UID 在断电后仍保留，本文件把整张映射表写入 Flash：
 *
 *   保存：uid_map -> 生成带 CRC 的记录 -> 擦除最后一页 -> 逐字写入
 *         -> 从 Flash 读回 -> 逐字节比较
 *
 *   读取：检查空白 -> 检查记录标志和版本 -> 检查字段范围
 *         -> 重新计算 CRC -> 全部通过后复制到 uid_map
 *
 * Flash 不是 RAM，写入前必须先擦除整页，而且同一位置不能反复覆盖写。
 * 因此每次保存都擦除最后一页，再把完整的 16 条记录重新写进去。
 * ======================================================================
 */

/*
 * STM32F103C8 的 Flash 容量为 64 KB，页大小为 1 KB。
 * 最后一页地址范围为 0x0800FC00~0x0800FFFF，链接脚本已将代码区限制到
 * 0x0800FBFF，因此程序本身不会占用这一页。
 */
#define UID_STORAGE_FLASH_ADDRESS       0x0800FC00UL

/*
 * magic 可以理解为“这是 UID 数据”的暗号。Flash 擦除后全为 0xFF，
 * 第一次读取时看到暗号不对，就知道这里不是本程序保存的数据。
 */
#define UID_STORAGE_MAGIC               0x55494431UL

/*
 * 数据格式版本。以后如果结构体字段发生变化，可以增加版本号，
 * 避免新程序误把旧格式数据当成新格式使用。
 */
#define UID_STORAGE_VERSION             1U

/**
 * @brief 写入 Flash 的完整 UID 映射记录。
 *
 * entries 占 16 × 6 = 96 字节，因此 checksum 正好位于 4 字节对齐的
 * 偏移 104 处，整个结构体大小为 108 字节，不需要额外填充字节。
 */
typedef struct
{
    uint32_t magic;                                /**< 暗号：确认是 UID 记录。 */
    uint16_t version;                              /**< 格式版本，当前为 1。 */
    uint16_t count;                                /**< 后面有多少条映射记录。 */
    UID_MAP_ENTRY entries[UID_STORAGE_SLOT_COUNT]; /**< 16 条 UID 映射记录。 */
    uint32_t checksum;                             /**< 前面所有字段的 CRC32。 */
} UID_FLASH_RECORD;

/*
 * 防止结构体布局意外变化后仍按旧格式存储。条件不成立时数组长度为 -1，
 * 编译器会直接在编译阶段报错。
 */
typedef char UID_FLASH_RECORD_SIZE_CHECK[
    (sizeof(UID_FLASH_RECORD) == 108U) ? 1 : -1];

/**
 * @brief 计算一段数据的 CRC32。
 * @param data 待计算数据首地址，不能为 NULL。
 * @param length 数据字节数。
 * @retval 计算得到的 CRC32 值。
 *
 * 小白理解：
 *   CRC 相当于给一段数据算出的“指纹”。数据哪怕只改坏 1 个 bit，
 *   重新计算出的 CRC 通常也会改变，因此可以判断 Flash 数据是否损坏。
 */
static uint32_t UID_Storage_Crc32(const uint8_t *data, uint32_t length)
{
    uint32_t crc;
    uint32_t i;
    uint8_t bit;

    crc = 0xFFFFFFFFUL;
    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x00000001UL) != 0U)
            {
                crc = (crc >> 1U) ^ 0xEDB88320UL;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return crc ^ 0xFFFFFFFFUL;
}

/**
 * @brief 计算完整 Flash 记录的校验值，校验字段本身不参与计算。
 * @param record 待校验记录，不能为 NULL。
 * @retval 前 104 字节的 CRC32。
 * @note checksum 字段不能把自己也算进去，否则会形成循环依赖。
 */
static uint32_t UID_Storage_RecordChecksum(const UID_FLASH_RECORD *record)
{
    return UID_Storage_Crc32((const uint8_t *)record,
                             (uint32_t)offsetof(UID_FLASH_RECORD, checksum));
}

/**
 * @brief 判断 Flash 保存页是否仍为擦除后的全 0xFF 状态。
 * @param address Flash 页起始地址。
 * @retval 1 全为 0xFF，0 至少有一个字节不是 0xFF。
 *
 * 小白理解：
 *   新芯片或被整页擦除后，Flash 的每个 bit 都是 1，所以逐字节看就是
 *   0xFF。只要找到一个不是 0xFF 的字节，就说明这一页曾经被写过。
 */
static uint8_t UID_Storage_IsBlank(uint32_t address)
{
    uint32_t offset;

    for (offset = 0U; offset < sizeof(UID_FLASH_RECORD); offset++)
    {
        if (*(volatile const uint8_t *)(address + offset) != 0xFFU)
        {
            return 0U;
        }
    }

    return 1U;
}

/**
 * @brief 检查记录中的槽位数量和每个文件夹号、曲目号。
 * @param record 待检查的 Flash 记录，不能为 NULL。
 * @retval 1 字段合法，0 字段越界。
 *
 * CRC 只能说明“数据没有意外损坏”，但不能证明业务字段一定合理。
 * 因此这里再检查数量、文件夹号和曲目号，避免把明显越界的数据送进
 * DFPlayer_PlayFolder()。
 */
static uint8_t UID_Storage_RecordFieldsValid(const UID_FLASH_RECORD *record)
{
    uint32_t i;

    if (record->count != UID_STORAGE_SLOT_COUNT)
    {
        return 0U;
    }

    for (i = 0U; i < UID_STORAGE_SLOT_COUNT; i++)
    {
        if ((record->entries[i].folder < 1U) ||
            (record->entries[i].folder > 99U))
        {
            return 0U;
        }

        /* 下标 0 是保留项，曲目号必须为 0，其余槽位为 1~255。 */
        if (i == UID_RESERVED_INDEX)
        {
            if (record->entries[i].track != 0U)
            {
                return 0U;
            }
        }
        else if ((record->entries[i].track < 1U) ||
                 (record->entries[i].track > 255U))
        {
            return 0U;
        }
    }

    return 1U;
}

void UID_Storage_SetDefaults(UID_MAP_ENTRY *map)
{
    uint32_t i;

    /* 输出数组必须由调用者提供，空指针无法写入。 */
    if (map == NULL)
    {
        return;
    }

    /* 先把所有 UID 清成 0，意思是“16 个槽位暂时都没有录入卡片”。 */
    memset(map, 0, sizeof(UID_MAP_ENTRY) * UID_STORAGE_SLOT_COUNT);

    /*
     * 所有槽位默认使用文件夹 1。
     * 下标 0 的曲目号保持 0，它是永不播放的保留项；
     * 下标 1~15 的曲目号分别为 1~15。
     */
    for (i = 0U; i < UID_STORAGE_SLOT_COUNT; i++)
    {
        map[i].folder = 1U;
        map[i].track = (uint8_t)i;
    }
}

UID_Storage_Status UID_Storage_Load(UID_MAP_ENTRY *map)
{
    UID_FLASH_RECORD record;

    /* 第 1 步：检查调用者是否给了可写的映射表。 */
    if (map == NULL)
    {
        return UID_STORAGE_PARAMETER_ERROR;
    }

    /* 第 2 步：保存页全为 0xFF，说明还没有保存过 UID。 */
    if (UID_Storage_IsBlank(UID_STORAGE_FLASH_ADDRESS) != 0U)
    {
        return UID_STORAGE_EMPTY;
    }

    /*
     * 第 3 步：把 Flash 中的 108 字节复制到 RAM 局部变量。
     * 后面所有检查都读取这份副本，不会直接修改 Flash。
     */
    memcpy(&record, (const void *)UID_STORAGE_FLASH_ADDRESS, sizeof(record));

    /*
     * 第 4 步：检查暗号、版本、槽位数量、文件夹/曲目范围和 CRC。
     * 任何一个条件不满足，都说明数据不可信，直接拒绝并且不覆盖 map。
     */
    if ((record.magic != UID_STORAGE_MAGIC) ||
        (record.version != UID_STORAGE_VERSION) ||
        (UID_Storage_RecordFieldsValid(&record) == 0U) ||
        (record.checksum != UID_Storage_RecordChecksum(&record)))
    {
        return UID_STORAGE_VERIFY_ERROR;
    }

    /* 第 5 步：所有检查通过，把 16 条有效记录复制给调用者。 */
    memcpy(map, record.entries, sizeof(record.entries));
    return UID_STORAGE_OK;
}

UID_Storage_Status UID_Storage_Save(const UID_MAP_ENTRY *map)
{
    UID_FLASH_RECORD record;
    UID_Storage_Status status;
    uint32_t primask;
    uint32_t offset;
    uint32_t word;

    if (map == NULL)
    {
        return UID_STORAGE_PARAMETER_ERROR;
    }

    /*
     * 第 1 步：生成待写入的完整记录。
     * 先清零可以保证结构体中没有未初始化的“垃圾字节”。
     */
    /*
     * 只关闭中断一小段时间，把映射表复制成不可再变化的快照。
     * 若在随后擦写过程中又录入了新卡，定时器会重新置位保存请求，
     * 下一轮主循环会再保存最新数据。
     */
    memset(&record, 0, sizeof(record));
    primask = __get_PRIMASK();
    __disable_irq();
    memcpy(record.entries, map, sizeof(record.entries));
    if (primask == 0U)
    {
        __enable_irq();
    }

    record.magic = UID_STORAGE_MAGIC;
    record.version = UID_STORAGE_VERSION;
    record.count = UID_STORAGE_SLOT_COUNT;
    record.checksum = UID_Storage_RecordChecksum(&record);

    /*
     * 第 2 步：解锁 Flash，清除之前可能残留的错误标志，然后擦除整页。
     * Flash 只能把 1 写成 0，不能直接把旧数据改回 1，所以必须先擦除。
     */
    status = UID_STORAGE_OK;
    FLASH_Unlock();
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);

    if (FLASH_ErasePage(UID_STORAGE_FLASH_ADDRESS) != FLASH_COMPLETE)
    {
        status = UID_STORAGE_ERASE_ERROR;
    }

    /*
     * 第 3 步：擦除成功后，每次按 32 位（4 字节）写入，直到 108 字节
     * 全部写完。任何一次写失败都会立即停止，避免继续写错误数据。
     */
    if (status == UID_STORAGE_OK)
    {
        for (offset = 0U; offset < sizeof(record); offset += 4U)
        {
            memcpy(&word, ((const uint8_t *)&record) + offset, sizeof(word));
            if (FLASH_ProgramWord(UID_STORAGE_FLASH_ADDRESS + offset, word)
                != FLASH_COMPLETE)
            {
                status = UID_STORAGE_PROGRAM_ERROR;
                break;
            }
        }
    }

    /*
     * 第 4 步：无论成功还是失败都要重新锁定 Flash，防止程序其他位置
     * 意外修改 Flash 内容。
     */
    FLASH_Lock();

    /*
     * 第 5 步：从 Flash 读回并和 RAM 快照逐字节比较。
     * 只有“写入成功”还不够，还要验证芯片里实际保存的内容确实一致。
     */
    if ((status == UID_STORAGE_OK) &&
        (memcmp(&record,
                (const void *)UID_STORAGE_FLASH_ADDRESS,
                sizeof(record)) != 0))
    {
        status = UID_STORAGE_VERIFY_ERROR;
    }

    return status;
}
