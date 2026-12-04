#include "stm32f10x.h"
#include "RC522.h"
#include "Delay.h"

/* ==================================================================
 * MFRC522 / RC522 驱动实现（硬件 SPI1 @ 9MHz，模式 0）
 * 移植自 github.com/marcusnogueiraa/rc522-stm32-library (MIT)
 * ================================================================== */

uint8_t RC522_Version = 0;
uint8_t RC522_SAK     = 0;

/* ================================================================
 *                       内部：SPI 底层
 * ================================================================ */

/* 单字节全双工收发（带超时，避免 SPI 配置错时死等） */
static uint8_t RC522_SPI_Transfer(uint8_t tx)
{
    uint32_t timeout;
    uint8_t  rx;

    timeout = 50000;
    while (!(SPI1->SR & SPI_SR_TXE) && --timeout);
    if (timeout == 0) return 0xFF;

    SPI1->DR = tx;

    timeout = 50000;
    while (!(SPI1->SR & SPI_SR_RXNE) && --timeout);
    if (timeout == 0) return 0xFF;

    rx = (uint8_t)SPI1->DR;

    timeout = 50000;
    while ((SPI1->SR & SPI_SR_BSY) && --timeout);

    return rx;
}

/* GPIO + SPI1 初始化 */
static void RC522_GPIO_SPI_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    SPI_InitTypeDef  SPI_InitStructure;

    /* 开时钟：GPIOA（SPI 引脚 + CS）、GPIOB（RST）、SPI1 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA |
                           RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_SPI1, ENABLE);

    /* SCK + MOSI：复用推挽输出（必须是 SPI1 的引脚，默认 PA5 / PA7） */
    GPIO_InitStructure.GPIO_Pin   = RC522_SCK_PIN | RC522_MOSI_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(RC522_SCK_PORT, &GPIO_InitStructure);

    /* MISO：浮空输入（默认 PA6） */
    GPIO_InitStructure.GPIO_Pin  = RC522_MISO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(RC522_MISO_PORT, &GPIO_InitStructure);

    /* CS：推挽输出，默认拉高 */
    GPIO_InitStructure.GPIO_Pin  = RC522_CS_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(RC522_CS_PORT, &GPIO_InitStructure);
    RC522_CS_HIGH();

    /* RST：推挽输出，默认拉高 */
    GPIO_InitStructure.GPIO_Pin  = RC522_RST_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(RC522_RST_PORT, &GPIO_InitStructure);
    RC522_RST_HIGH();

    /* SPI1：主机 / 8 位 / 模式 0 / MSB 先行 / 软件片选 / 72÷8 = 9MHz */
    SPI_InitStructure.SPI_Direction         = SPI_Direction_2Lines_FullDuplex;
    SPI_InitStructure.SPI_Mode              = SPI_Mode_Master;
    SPI_InitStructure.SPI_DataSize          = SPI_DataSize_8b;
    SPI_InitStructure.SPI_CPOL              = SPI_CPOL_Low;
    SPI_InitStructure.SPI_CPHA              = SPI_CPHA_1Edge;
    SPI_InitStructure.SPI_NSS               = SPI_NSS_Soft;
    SPI_InitStructure.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_8;
    SPI_InitStructure.SPI_FirstBit          = SPI_FirstBit_MSB;
    SPI_InitStructure.SPI_CRCPolynomial     = 7;
    SPI_Init(SPI1, &SPI_InitStructure);

    SPI_Cmd(SPI1, ENABLE);
}

/* ================================================================
 *                       内部：寄存器读写
 * ================================================================ */

/* 写寄存器：地址左移 1 位，bit7 = 0 表示写 */
static void Write_MFRC522(uint8_t addr, uint8_t val)
{
    RC522_CS_LOW();
    RC522_SPI_Transfer((addr << 1) & 0x7E);
    RC522_SPI_Transfer(val);
    RC522_CS_HIGH();
}

/* 读寄存器：地址左移 1 位，bit7 = 1 表示读 */
static uint8_t Read_MFRC522(uint8_t addr)
{
    uint8_t val;

    RC522_CS_LOW();
    RC522_SPI_Transfer(((addr << 1) & 0x7E) | 0x80);
    val = RC522_SPI_Transfer(0x00);
    RC522_CS_HIGH();

    return val;
}

static void SetBitMask(uint8_t reg, uint8_t mask)
{
    uint8_t tmp;
    tmp = Read_MFRC522(reg);
    Write_MFRC522(reg, tmp | mask);
}

static void ClearBitMask(uint8_t reg, uint8_t mask)
{
    uint8_t tmp;
    tmp = Read_MFRC522(reg);
    Write_MFRC522(reg, tmp & (uint8_t)(~mask));
}

/* ================================================================
 *                       初始化
 * ================================================================ */

void MFRC522_Reset(void)
{
    Write_MFRC522(CommandReg, PCD_RESETPHASE);
}

void MFRC522_AntennaOn(void)
{
    uint8_t i;
    i = Read_MFRC522(TxControlReg);
    if (!(i & 0x03))
    {
        SetBitMask(TxControlReg, 0x03);
    }
}

void MFRC522_AntennaOff(void)
{
    ClearBitMask(TxControlReg, 0x03);
}

/* 一站式初始化 */
void RC522_Init(void)
{
    RC522_GPIO_SPI_Init();

    /* 硬件复位脉冲 */
    RC522_RST_HIGH();
    Delay_ms(1);
    RC522_RST_LOW();
    Delay_ms(1);
    RC522_RST_HIGH();
    Delay_ms(1);

    /* 软复位 */
    MFRC522_Reset();
    Delay_ms(1);

    /* 配置：定时器 / 调制 / 发送 */
    Write_MFRC522(TModeReg,        0x8D);
    Write_MFRC522(TPrescalerReg,   0x3E);
    Write_MFRC522(TReloadRegL,       30);
    Write_MFRC522(TReloadRegH,        0);
    Write_MFRC522(TxAutoReg,       0x40);
    Write_MFRC522(ModeReg,         0x3D);

    MFRC522_AntennaOn();
    Delay_ms(5);

    /* 读版本号自检：0x91/0x92 = 正常；0x00/0xFF = SPI 或接线有问题 */
    RC522_Version = Read_MFRC522(VersionReg);
}

/* ================================================================
 *                       与卡片通信
 * ================================================================ */

static uint8_t MFRC522_ToCard(uint8_t command,
                              uint8_t *sendData, uint8_t sendLen,
                              uint8_t *backData,  uint32_t *backBits)
{
    uint8_t  status   = MI_ERR;
    uint8_t  irqEn    = 0x00;
    uint8_t  waitIRq  = 0x00;
    uint8_t  lastBits;
    uint8_t  n;
    uint32_t i;

    switch (command)
    {
        case PCD_AUTHENT:
            irqEn   = 0x12;
            waitIRq = 0x10;
            break;

        case PCD_TRANSCEIVE:
            irqEn   = 0x77;
            waitIRq = 0x30;
            break;

        default:
            break;
    }

    Write_MFRC522(CommIEnReg, irqEn | 0x80);
    ClearBitMask(CommIrqReg, 0x80);
    SetBitMask(FIFOLevelReg, 0x80);        /* 清 FIFO */
    Write_MFRC522(CommandReg, PCD_IDLE);

    for (i = 0; i < sendLen; i++)
    {
        Write_MFRC522(FIFODataReg, sendData[i]);
    }

    Write_MFRC522(CommandReg, command);

    if (command == PCD_TRANSCEIVE)
    {
        SetBitMask(BitFramingReg, 0x80);   /* 启动发送 */
    }

    /* 等中断标志，最多约 2000 次 */
    i = 2000;
    do
    {
        n = Read_MFRC522(CommIrqReg);
        i--;
    } while ((i != 0) && !(n & 0x01) && !(n & waitIRq));

    ClearBitMask(BitFramingReg, 0x80);

    if (i != 0)
    {
        if (!(Read_MFRC522(ErrorReg) & 0x1B))
        {
            status = MI_OK;

            if (n & irqEn & 0x01)
            {
                status = MI_NOTAGERR;      /* 定时器超时，通常是无卡 */
            }

            if (command == PCD_TRANSCEIVE)
            {
                n        = Read_MFRC522(FIFOLevelReg);
                lastBits = Read_MFRC522(ControlReg) & 0x07;

                if (lastBits)
                {
                    *backBits = (uint32_t)(n - 1) * 8 + lastBits;
                }
                else
                {
                    *backBits = (uint32_t)n * 8;
                }

                if (n == 0)      n = 1;
                if (n > MAX_LEN) n = MAX_LEN;

                for (i = 0; i < n; i++)
                {
                    backData[i] = Read_MFRC522(FIFODataReg);
                }
            }
        }
        else
        {
            status = MI_ERR;
        }
    }

    return status;
}

/**
 * @brief 寻卡：reqMode = PICC_REQIDL 或 PICC_REQALL。
 * @param reqMode 寻卡命令。
 * @param TagType 输出 ATQA，至少 2 字节。
 * @retval MI_OK 寻卡成功。
 * @retval MI_ERR 无卡响应、通信错误或 ATQA 长度错误。
 * @note 成功时 TagType[0..1] = ATQA（例如 M1 卡常见为 0x04 0x00）。
 */
uint8_t MFRC522_Request(uint8_t reqMode, uint8_t *TagType)
{
    uint8_t  status;
    uint32_t backBits;

    Write_MFRC522(BitFramingReg, 0x07);    /* 7 位帧 */

    TagType[0] = reqMode;
    status = MFRC522_ToCard(PCD_TRANSCEIVE, TagType, 1, TagType, &backBits);

    if ((status != MI_OK) || (backBits != 0x10))
    {
        status = MI_ERR;
    }

    return status;
}

/**
 * @brief 执行 Cascade Level 1 防冲突并校验 BCC。
 * @param serNum 输出缓冲区，成功时
 *               serNum[0..3] 为 4 字节 UID，serNum[4] 为 BCC。
 * @retval MI_OK 防冲突和 BCC 校验成功。
 * @retval MI_ERR 通信失败、响应长度错误或 BCC 错误。
 * @note 当前版本只实现 4 字节 UID 所需的 Level 1。
 */
uint8_t MFRC522_Anticoll(uint8_t *serNum)
{
    uint8_t  status;
    uint8_t  i;
    uint8_t  serNumCheck = 0;
    uint32_t unLen;

    Write_MFRC522(BitFramingReg, 0x00);

    serNum[0] = PICC_ANTICOLL;
    serNum[1] = 0x20;

    status = MFRC522_ToCard(PCD_TRANSCEIVE, serNum, 2, serNum, &unLen);

    if (status == MI_OK)
    {
        if (unLen != 0x28U)                  /* 4 字节 UID + 1 字节 BCC */
        {
            return MI_ERR;
        }

        for (i = 0; i < 4; i++)
        {
            serNumCheck ^= serNum[i];
        }
        if (serNumCheck != serNum[4])
        {
            status = MI_ERR;
        }
    }

    return status;
}

/**
 * @brief 使用 MFRC522 内置 CRC 协处理器计算 CRC-A。
 * @param pIndata 输入数据。
 * @param len 输入字节数。
 * @param pOutData 输出 CRC，低字节在前。
 * @retval 无
 */
static void CalulateCRC(uint8_t *pIndata, uint8_t len, uint8_t *pOutData)
{
    uint8_t i, n;

    ClearBitMask(DivIrqReg, 0x04);
    SetBitMask(FIFOLevelReg, 0x80);

    for (i = 0; i < len; i++)
    {
        Write_MFRC522(FIFODataReg, *(pIndata + i));
    }

    Write_MFRC522(CommandReg, PCD_CALCCRC);

    i = 0xFF;
    do
    {
        n = Read_MFRC522(DivIrqReg);
        i--;
    } while ((i != 0) && !(n & 0x04));

    pOutData[0] = Read_MFRC522(CRCResultRegL);
    pOutData[1] = Read_MFRC522(CRCResultRegH);
}

/**
 * @brief 选择 Cascade Level 1 已识别出的 4 字节 UID 卡片。
 * @param serNum 防冲突得到的 5 字节数据：4 字节 UID + 1 字节 BCC。
 * @retval MI_OK 选卡成功，SAK 保存到 RC522_SAK。
 * @retval MI_ERR 通信失败或选卡响应错误。
 * @note 当前版本只支持单层级、4 字节 UID。
 */
uint8_t MFRC522_SelectTag(uint8_t *serNum)
{
    uint8_t  i;
    uint8_t  status;
    uint32_t recvBits;
    uint8_t  buffer[9];

    buffer[0] = PICC_SElECTTAG;
    buffer[1] = 0x70;
    for (i = 0; i < 5; i++)                 /* 4 字节 UID + 1 字节 BCC */
    {
        buffer[i + 2] = *(serNum + i);
    }

    CalulateCRC(buffer, 7, &buffer[7]);

    status = MFRC522_ToCard(PCD_TRANSCEIVE, buffer, 9, buffer, &recvBits);

    if ((status == MI_OK) && (recvBits == 0x18))
    {
        RC522_SAK = buffer[0];
        status    = MI_OK;
    }
    else
    {
        RC522_SAK = 0;
        status    = MI_ERR;
    }

    return status;
}

/**
 * @brief 让卡片进入 HALT 状态。
 * @param 无
 * @retval 无
 * @note 读取完成后应调用，否则同一张卡可能无法触发下一次“换卡”检测。
 */
void MFRC522_Halt(void)
{
    uint32_t unLen;
    uint8_t  buff[4];

    buff[0] = PICC_HALT;
    buff[1] = 0;
    CalulateCRC(buff, 2, &buff[2]);

    MFRC522_ToCard(PCD_TRANSCEIVE, buff, 4, buff, &unLen);
}

/* 验证密钥：authMode = PICC_AUTHENT1A / PICC_AUTHENT1B */
uint8_t MFRC522_Auth(uint8_t authMode, uint8_t BlockAddr,
                     uint8_t *Sectorkey, uint8_t *serNum)
{
    uint8_t  status;
    uint32_t recvBits;
    uint8_t  i;
    uint8_t  buff[12];

    buff[0] = authMode;
    buff[1] = BlockAddr;

    for (i = 0; i < 6; i++)
    {
        buff[i + 2] = *(Sectorkey + i);
    }
    for (i = 0; i < 4; i++)
    {
        buff[i + 8] = *(serNum + i);
    }

    status = MFRC522_ToCard(PCD_AUTHENT, buff, 12, buff, &recvBits);

    if ((status != MI_OK) || (!(Read_MFRC522(Status2Reg) & 0x08)))
    {
        status = MI_ERR;
    }

    return status;
}

/* 读一块：recvData 至少 18 字节，成功时前 16 字节为数据 */
uint8_t MFRC522_Read(uint8_t blockAddr, uint8_t *recvData)
{
    uint8_t  status;
    uint32_t unLen;

    recvData[0] = PICC_READ;
    recvData[1] = blockAddr;
    CalulateCRC(recvData, 2, &recvData[2]);

    status = MFRC522_ToCard(PCD_TRANSCEIVE, recvData, 4, recvData, &unLen);

    if ((status != MI_OK) || (unLen != 0x90))
    {
        status = MI_ERR;
    }

    return status;
}

/* 写一块：writeData 必须是 16 字节 */
uint8_t MFRC522_Write(uint8_t blockAddr, uint8_t *writeData)
{
    uint8_t  status;
    uint32_t recvBits;
    uint8_t  i;
    uint8_t  buff[18];

    buff[0] = PICC_WRITE;
    buff[1] = blockAddr;
    CalulateCRC(buff, 2, &buff[2]);

    status = MFRC522_ToCard(PCD_TRANSCEIVE, buff, 4, buff, &recvBits);

    if ((status != MI_OK) || (recvBits != 4) || ((buff[0] & 0x0F) != 0x0A))
    {
        status = MI_ERR;
    }

    if (status == MI_OK)
    {
        for (i = 0; i < 16; i++)
        {
            buff[i] = *(writeData + i);
        }
        CalulateCRC(buff, 16, &buff[16]);

        status = MFRC522_ToCard(PCD_TRANSCEIVE, buff, 18, buff, &recvBits);

        if ((status != MI_OK) || (recvBits != 4) || ((buff[0] & 0x0F) != 0x0A))
        {
            status = MI_ERR;
        }
    }

    return status;
}

/* ================================================================
 *                       便捷接口：一步读 UID
 * ================================================================ */

/**
 * @brief 一站式读取一张卡的 4 字节 UID。
 * @param uid 输出缓冲区，至少包含 4 字节。
 * @retval MI_OK 读取成功，uid[0..3] 为 UID。
 * @retval MI_ERR 无卡响应、BCC 校验失败、SPI 通信失败或选卡失败。
 * @note 读取流程：Request -> Anticoll -> SelectTag -> Halt。
 *       当前版本只执行 Cascade Level 1，因此只支持 4 字节 UID。
 *       HALT 用于结束本次通信，使卡片可以在后续扫描中重新响应。
 */
uint8_t RC522_ReadUID(uint8_t *uid)
{
    uint8_t tagType[2];
    uint8_t buf[5];          /* 0..3 = UID，4 = BCC */

    if (uid == 0)
    {
        return MI_ERR;
    }

    if (MFRC522_Request(PICC_REQIDL, tagType) != MI_OK)  return MI_ERR;
    if (MFRC522_Anticoll(buf) != MI_OK)                  return MI_ERR;
    if (MFRC522_SelectTag(buf) != MI_OK)                 return MI_ERR;

    /* Level 1 防冲突返回的前 4 个字节就是完整 UID。 */
    uid[0] = buf[0];
    uid[1] = buf[1];
    uid[2] = buf[2];
    uid[3] = buf[3];

    MFRC522_Halt();  /* 结束本次通信，使卡片可以在后续扫描中重新响应 */

    return MI_OK;
}
