#ifndef __RC522_H
#define __RC522_H

#include "stm32f10x.h"
#include <stdint.h>

/* ==================================================================
 * MFRC522 / RC522 驱动（硬件 SPI 版）
 * 移植自 github.com/marcusnogueiraa/rc522-stm32-library (MIT)
 * 适配：STM32F103 + 标准外设库（SPL）
 *
 * 硬件接线（默认，可按需改下面的宏）：
 *   RC522    STM32
 *   SDA/CS → PA4
 *   SCK    → PA5
 *   MISO   → PA6
 *   MOSI   → PA7
 *   RST    → PB0
 *   VCC    → 3.3V（绝对不能接 5V）
 *   GND    → GND
 * ================================================================== */

/* ---------------- 引脚配置（按实际接线改这里） ---------------- */
#define RC522_CS_PORT       GPIOA          //SDA
#define RC522_CS_PIN        GPIO_Pin_4

#define RC522_SCK_PORT      GPIOA
#define RC522_SCK_PIN       GPIO_Pin_5

#define RC522_MISO_PORT     GPIOA
#define RC522_MISO_PIN      GPIO_Pin_6

#define RC522_MOSI_PORT     GPIOA
#define RC522_MOSI_PIN      GPIO_Pin_7

#define RC522_RST_PORT      GPIOB
#define RC522_RST_PIN       GPIO_Pin_0

/* ---------------- 片选 / 复位 操作 ---------------- */
#define RC522_CS_LOW()      GPIO_ResetBits(RC522_CS_PORT,  RC522_CS_PIN)
#define RC522_CS_HIGH()     GPIO_SetBits  (RC522_CS_PORT,  RC522_CS_PIN)
#define RC522_RST_LOW()     GPIO_ResetBits(RC522_RST_PORT, RC522_RST_PIN)
#define RC522_RST_HIGH()    GPIO_SetBits  (RC522_RST_PORT, RC522_RST_PIN)

/* ---------------- 返回值 ---------------- */
#define MI_OK               0
#define MI_NOTAGERR         1
#define MI_ERR              2

/* ---------------- 数据长度 ---------------- */
#define MAX_LEN             16

/* ---------------- MFRC522 命令字 ---------------- */
#define PCD_IDLE            0x00
#define PCD_AUTHENT         0x0E
#define PCD_RECEIVE         0x08
#define PCD_TRANSMIT        0x04
#define PCD_TRANSCEIVE      0x0C
#define PCD_RESETPHASE      0x0F
#define PCD_CALCCRC         0x03

/* ---------------- 卡片（PICC）命令字 ---------------- */
#define PICC_REQIDL         0x26    /* 寻未休眠的卡（7 位帧） */
#define PICC_REQALL         0x52    /* 寻场内全部卡（7 位帧） */
#define PICC_ANTICOLL       0x93    /* 防冲突，Cascade Level 1 */
#define PICC_SElECTTAG      0x93    /* 选卡，Cascade Level 1 */
#define PICC_AUTHENT1A      0x60    /* 用密钥 A 验证 */
#define PICC_AUTHENT1B      0x61    /* 用密钥 B 验证 */
#define PICC_READ           0x30    /* 读一块 16 字节 */
#define PICC_WRITE          0xA0    /* 写一块 16 字节 */
#define PICC_DECREMENT      0xC0
#define PICC_INCREMENT      0xC1
#define PICC_RESTORE        0xC2
#define PICC_TRANSFER       0xB0
#define PICC_HALT           0x50    /* 让卡片休眠 */

/* ---------------- MFRC522 寄存器 ---------------- */
/* Page 0：命令与状态 */
#define     Reserved00          0x00
#define     CommandReg          0x01
#define     CommIEnReg          0x02
#define     DivlEnReg           0x03
#define     CommIrqReg          0x04
#define     DivIrqReg           0x05
#define     ErrorReg            0x06
#define     Status1Reg          0x07
#define     Status2Reg          0x08
#define     FIFODataReg         0x09
#define     FIFOLevelReg        0x0A
#define     WaterLevelReg       0x0B
#define     ControlReg          0x0C
#define     BitFramingReg       0x0D
#define     CollReg             0x0E
#define     Reserved01          0x0F
/* Page 1：命令 */
#define     Reserved10          0x10
#define     ModeReg             0x11
#define     TxModeReg           0x12
#define     RxModeReg           0x13
#define     TxControlReg        0x14
#define     TxAutoReg           0x15
#define     TxSelReg            0x16
#define     RxSelReg            0x17
#define     RxThresholdReg      0x18
#define     DemodReg            0x19
#define     Reserved11          0x1A
#define     Reserved12          0x1B
#define     MifareReg           0x1C
#define     Reserved13          0x1D
#define     Reserved14          0x1E
#define     SerialSpeedReg      0x1F
/* Page 2：配置 */
#define     Reserved20          0x20
#define     CRCResultRegH       0x21
#define     CRCResultRegL       0x22
#define     Reserved21          0x23
#define     ModWidthReg         0x24
#define     Reserved22          0x25
#define     RFCfgReg            0x26
#define     GsNReg              0x27
#define     CWGsPReg            0x28
#define     ModGsPReg           0x29
#define     TModeReg            0x2A
#define     TPrescalerReg       0x2B
#define     TReloadRegH         0x2C
#define     TReloadRegL         0x2D
#define     TCounterValueRegH   0x2E
#define     TCounterValueRegL   0x2F
/* Page 3：测试寄存器 */
#define     Reserved30          0x30
#define     TestSel1Reg         0x31
#define     TestSel2Reg         0x32
#define     TestPinEnReg        0x33
#define     TestPinValueReg     0x34
#define     TestBusReg          0x35
#define     AutoTestReg         0x36
#define     VersionReg          0x37
#define     AnalogTestReg       0x38
#define     TestDAC1Reg         0x39
#define     TestDAC2Reg         0x3A
#define     TestADCReg          0x3B
#define     Reserved31          0x3C
#define     Reserved32          0x3D
#define     Reserved33          0x3E
#define     Reserved34          0x3F

/* ---------------- 对外变量 ---------------- */
extern uint8_t RC522_Version;   /* 芯片版本号：0x91/0x92 正常，0x00/0xFF 表示 SPI 不通 */
extern uint8_t RC522_SAK;       /* 最近一次选卡的 SAK（0x08=1K, 0x18=4K, 0x00=Ultralight） */

/* ---------------- 对外接口 ---------------- */

/* 一站式初始化：GPIO + SPI1 + 软复位 + 配置时序 + 开天线 */
void    RC522_Init(void);

/**
 * @brief 读取一张卡的 4 字节 UID。
 * @param uid 输出缓冲区，至少包含 4 字节。
 * @retval MI_OK 读取成功，uid[0..3] 为 UID。
 * @retval MI_ERR 无卡响应、SPI 通信、防冲突或选卡失败。
 * @note 当前版本只支持 4 字节 UID，依次执行
 *       Request -> Anticoll -> SelectTag -> Halt。
 */
uint8_t RC522_ReadUID(uint8_t *uid);

/* 底层（一般不用直接调） */
void    MFRC522_Reset(void);
void    MFRC522_AntennaOn(void);
void    MFRC522_AntennaOff(void);
uint8_t MFRC522_Request(uint8_t reqMode, uint8_t *TagType);
uint8_t MFRC522_Anticoll(uint8_t *serNum);
uint8_t MFRC522_SelectTag(uint8_t *serNum);
void    MFRC522_Halt(void);
uint8_t MFRC522_Auth(uint8_t authMode, uint8_t BlockAddr, uint8_t *Sectorkey, uint8_t *serNum);
uint8_t MFRC522_Read(uint8_t blockAddr, uint8_t *recvData);
uint8_t MFRC522_Write(uint8_t blockAddr, uint8_t *writeData);

#endif /* __RC522_H */
