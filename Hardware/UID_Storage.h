#ifndef UID_STORAGE_H
#define UID_STORAGE_H

#include <stdint.h>

/*
 * ============================ UID 模块说明 ============================
 *
 * 这个模块负责两件事：
 *   1. 定义“UID、文件夹号、曲目号”三者组成的映射记录；
 *   2. 把 16 条映射记录保存到 STM32 内部 Flash，并在上电时读回来。
 *
 * 映射表示例：
 *   uid_map[0] 是保留项，曲目号为 0，永远不录入、不播放；
 *   uid_map[1] 保存“起点 UID”，对应文件夹 1、曲目 1；
 *   uid_map[2] 保存第二张卡，对应文件夹 1、曲目 2；
 *   以此类推，uid_map[15] 对应文件夹 1、曲目 15。
 *
 * 为什么不直接用 0~15 全部播放：
 *   DFPlayer 的曲目号从 1 开始，0 不是有效曲目。把下标 0 留作保留项，
 *   后面的数组下标就能和曲目号一一对应，既容易理解，也不会给 DFPlayer
 *   发送无效曲目号。
 * ======================================================================
 */

/* 映射表一共分配 16 项；下标 0 保留，真正可播放的是下标 1~15。 */
#define UID_STORAGE_SLOT_COUNT       16U

/* 0 号槽位专门保留，不允许用户录入 UID，也不参加播放查找。 */
#define UID_RESERVED_INDEX           0U

/* 用户可以使用的槽位数量：1~15，共 15 个。 */
#define UID_PLAYABLE_SLOT_COUNT      15U

/*
 * 用户槽位号与数组下标一致：槽位 1 → uid_map[1] → 曲目 1，
 * 槽位 15 → uid_map[15] → 曲目 15。
 * 注意：用户槽位号不是 0 开始的数组下标，0 号槽位始终对用户隐藏。
 */
#define UID_SLOT_DISPLAY_MIN         1U
#define UID_SLOT_DISPLAY_MAX         UID_PLAYABLE_SLOT_COUNT

/*
 * 槽位号转换成数组下标。
 * 这里不是常见的“槽位号减 1”，因为下标 0 是故意留空的保留项。
 * 例如 UID_SLOT_TO_INDEX(1) 必须仍然是 1，才能访问 uid_map[1]。
 */
#define UID_SLOT_TO_INDEX(slot)      ((uint8_t)(slot))

/**
 * @brief 一条 UID 映射记录。
 *
 * 可以把它想成一张“索引卡片”：
 *   看到 uid 这串卡号时，就去 folder 文件夹播放 track 曲目。
 */
typedef struct
{
    uint8_t uid[4];    /**< RC522 读到的 4 字节卡号；全 0 表示尚未录入。 */
    uint8_t folder;    /**< DFPlayer 文件夹号，例如 1 表示 SD 卡 /01 目录。 */
    uint8_t track;     /**< DFPlayer 曲目号，例如 1 表示 /01/001.mp3。 */
} UID_MAP_ENTRY;

/**
 * @brief UID Flash 存储函数的执行结果。
 *
 * 调用函数后可以检查返回值，判断究竟成功还是在某一步失败。
 */
typedef enum
{
    UID_STORAGE_OK = 0U,              /**< 成功：读取有效，或保存并回读一致。 */
    UID_STORAGE_EMPTY = 1U,           /**< 空白：Flash 保存页还从未写入过。 */
    UID_STORAGE_PARAMETER_ERROR = 2U, /**< 参数错误：调用者传入了空指针。 */
    UID_STORAGE_ERASE_ERROR = 3U,     /**< 擦除错误：Flash 页没有成功擦干净。 */
    UID_STORAGE_PROGRAM_ERROR = 4U,   /**< 写入错误：某个 32 位数据没有写成功。 */
    UID_STORAGE_VERIFY_ERROR = 5U     /**< 校验错误：CRC 不对或写后回读不一致。 */
} UID_Storage_Status;

/**
 * @brief 生成 16 个默认映射槽位。
 * @param map 输出映射表，长度为 UID_STORAGE_SLOT_COUNT，不能为 NULL。
 * @retval 无
 * @note 默认 UID 全为 0，folder 为 1。下标 0 的 track 固定为 0，
 *       下标 1~15 的 track 分别为 1~15。
 *
 * 小白理解：
 *   这一步只是把 RAM 中的映射表恢复成“尚未录卡”的状态，并不擦写 Flash。
 */
void UID_Storage_SetDefaults(UID_MAP_ENTRY *map);

/**
 * @brief 从 STM32 内部 Flash 读取现场录入的 UID 映射表。
 * @param map 输出映射表，长度为 UID_STORAGE_SLOT_COUNT，不能为 NULL。
 * @retval UID_STORAGE_OK 数据有效，已经复制到 map。
 * @retval UID_STORAGE_EMPTY 保存页为空白，map 不会被修改。
 * @retval UID_STORAGE_PARAMETER_ERROR map 为空指针。
 * @retval UID_STORAGE_VERIFY_ERROR 魔数、版本、字段或 CRC 校验失败，map 不会被修改。
 *
 * 小白理解：
 *   上电时调用一次。函数先确认最后一页 Flash 不是空白，然后检查这是不是
 *   本程序写下的数据，再重新计算 CRC。只有全部检查通过，才会覆盖 map。
 *   如果数据损坏，就拒绝使用坏数据，调用者可以继续使用默认映射。
 */
UID_Storage_Status UID_Storage_Load(UID_MAP_ENTRY *map);

/**
 * @brief 把当前 UID 映射表保存到 STM32 内部 Flash。
 * @param map 待保存映射表，长度为 UID_STORAGE_SLOT_COUNT，不能为 NULL。
 * @retval UID_STORAGE_OK 擦除、写入和回读比较均成功。
 * @retval UID_STORAGE_PARAMETER_ERROR map 为空指针。
 * @retval UID_STORAGE_ERASE_ERROR Flash 页擦除失败。
 * @retval UID_STORAGE_PROGRAM_ERROR Flash 字写入失败。
 * @retval UID_STORAGE_VERIFY_ERROR 回读内容与准备写入的数据不一致。
 * @note 本函数会擦除最后一页 Flash，耗时明显长于普通 RAM 操作，
 *       只应在主循环中调用，不要在定时器或外部中断中调用。
 *
 * 小白理解：
 *   录入一张新卡后，RAM 中的 uid_map 已经改变。本函数会把整个 uid_map
 *   复制成一份快照，附上记录标志、版本、数量和 CRC，再一次性写入 Flash。
 *   写完后还会读回来比较，确认保存的数据确实没有错。
 */
UID_Storage_Status UID_Storage_Save(const UID_MAP_ENTRY *map);

#endif
