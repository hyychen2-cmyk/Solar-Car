#include "stm32f10x.h"
#include "DFPlayer.h"
#include "Serial.h"
#include "Delay.h"

/* DFPlayer Mini 固定为 10 字节帧。 */
#define DFPLAYER_RX_FRAME_SIZE       10U

/*
 * 等待 USART 标志位时的最大轮询次数。
 * 9600 bps 下每个字节约需 1 ms；该上限用于避免串口异常时永久卡死。
 */
#define DFPLAYER_UART_TIMEOUT_COUNT  200000UL

/* 接收状态仅在 USART1 中断中修改。 */
static uint8_t df_rx_frame[DFPLAYER_RX_FRAME_SIZE];
static uint8_t df_rx_count;

/* 最近一次事件由中断写入，由 DFPlayer_GetEvent() 在主循环中读取。 */
static volatile DFPlayer_Event df_event;

/**
 * @brief 等待 USART1 的指定标志位置位。
 * @param flag 要等待的 USART 标志，例如 USART_FLAG_TXE。
 * @retval DFPLAYER_OK 标志位已置位。
 * @retval DFPLAYER_ERROR_TIMEOUT 超过最大轮询次数仍未置位。
 */
static DFPlayer_Status DFPlayer_WaitUSARTFlag(uint16_t flag)
{
    uint32_t timeout = DFPLAYER_UART_TIMEOUT_COUNT;

    while (USART_GetFlagStatus(USART1, flag) == RESET)
    {
        if (timeout == 0U)
        {
            return DFPLAYER_ERROR_TIMEOUT;
        }
        timeout--;
    }

    return DFPLAYER_OK;
}

/**
 * @brief 通过 USART1 发送一个字节。
 * @param byte 要发送的数据。
 * @retval DFPLAYER_OK 数据已写入发送数据寄存器。
 * @retval DFPLAYER_ERROR_TIMEOUT 等待 TXE 标志位超时。
 */
static DFPlayer_Status DFPlayer_SendByte(uint8_t byte)
{
    DFPlayer_Status status;

    status = DFPlayer_WaitUSARTFlag(USART_FLAG_TXE);
    if (status != DFPLAYER_OK)
    {
        return status;
    }

    USART_SendData(USART1, byte);
    return DFPLAYER_OK;
}

/**
 * @brief 解析一个完整的 DFPlayer Mini 返回帧并生成事件。
 * @param frame 指向 10 字节返回帧的指针。
 * @retval 无
 * @note 本函数只在 USART1 接收中断中调用。
 */
static void DFPlayer_HandleFrame(const uint8_t *frame)
{
    uint16_t sum = 0U;
    uint16_t expected_checksum;
    uint8_t i;

    if ((frame[0] != 0x7EU) ||
        (frame[1] != 0xFFU) ||
        (frame[2] != 0x06U) ||
        (frame[9] != 0xEFU))
    {
        return;
    }

    /* 校验范围为 FF、06、CMD、Feedback、DH、DL 六个字节。 */
    for (i = 1U; i <= 6U; i++)
    {
        sum += frame[i];
    }
    expected_checksum = (uint16_t)(0U - sum);

    if (((expected_checksum >> 8) != frame[7]) ||
        ((expected_checksum & 0xFFU) != frame[8]))
    {
        df_event.type = DFPLAYER_EVENT_ERROR;
        df_event.command = 0x40U;
        df_event.parameter = 0x0004U;       /* 0x04：校验错误。 */
        return;
    }

    df_event.command = frame[3];
    df_event.parameter =
        (uint16_t)(((uint16_t)frame[5] << 8) | (uint16_t)frame[6]);

    switch (frame[3])
    {
        case 0x3FU:                         /* 初始化完成。 */
            df_event.type = DFPLAYER_EVENT_READY;
            break;

        case 0x41U:                         /* 命令应答 ACK。 */
            df_event.type = DFPLAYER_EVENT_ACK;
            break;

        case 0x3DU:                         /* TF 卡曲目播放完成。 */
            df_event.type = DFPLAYER_EVENT_PLAY_FINISH;
            break;

        case 0x40U:                         /* 模块报告错误。 */
            df_event.type = DFPLAYER_EVENT_ERROR;
            break;

        default:                            /* 查询结果或其他上报帧。 */
            df_event.type = DFPLAYER_EVENT_RESPONSE;
            break;
    }
}

/**
 * @brief USART1 接收中断，重组 DFPlayer Mini 的 10 字节帧。
 * @param 无
 * @retval 无
 * @note 工程中只能保留这一份 USART1_IRQHandler 实现。
 */
void USART1_IRQHandler(void)
{
    uint8_t byte;

    /* 发生溢出时读取 DR 清除标志，并丢弃当前不完整帧。 */
    if (USART_GetFlagStatus(USART1, USART_FLAG_ORE) == SET)
    {
        (void)USART_ReceiveData(USART1);
        df_rx_count = 0U;
        return;
    }

    if (USART_GetFlagStatus(USART1, USART_FLAG_RXNE) == SET)
    {
        byte = (uint8_t)USART_ReceiveData(USART1);

        if (df_rx_count == 0U)
        {
            if (byte == 0x7EU)
            {
                df_rx_frame[0] = byte;
                df_rx_count = 1U;
            }
        }
        else
        {
            df_rx_frame[df_rx_count] = byte;
            df_rx_count++;

            if (df_rx_count == DFPLAYER_RX_FRAME_SIZE)
            {
                DFPlayer_HandleFrame(df_rx_frame);
                df_rx_count = 0U;
            }
        }
    }
}

/**
 * @brief 初始化 USART1、Busy 引脚和 DFPlayer Mini。
 * @param 无
 * @retval 无
 * @note USART1 使用 PA9=TX、PA10=RX、9600 bps、8N1。
 */
void DFPlayer_Init(void)
{
    df_rx_count = 0U;
    df_event.type = DFPLAYER_EVENT_NONE;
    df_event.command = 0U;
    df_event.parameter = 0U;

    UART1_Init();

#if DFPLAYER_BUSY_ENABLE
    {
        GPIO_InitTypeDef gpio_init_structure;

        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
        gpio_init_structure.GPIO_Pin = DFPLAYER_BUSY_PIN;
        gpio_init_structure.GPIO_Mode = GPIO_Mode_IPU;
        gpio_init_structure.GPIO_Speed = GPIO_Speed_50MHz;
        GPIO_Init(DFPLAYER_BUSY_PORT, &gpio_init_structure);
    }
#endif

    /* 给模块文件系统预留初始化时间。文件较多时可酌情延长。 */
    Delay_ms(3000U);

    /* 选择 TF/microSD 卡后，等待模块完成设备切换。 */
    (void)DFPlayer_SetSource(DFPLAYER_SOURCE_TF);
    Delay_ms(250U);

    /* 固定初始音量为 20（范围 0~30），保证每次上电后音量一致。 */
    (void)DFPlayer_SetVolume(DFPLAYER_DEFAULT_VOLUME);
}

/**
 * @brief 按协议发送一条 DFPlayer Mini 命令。
 * @param command 命令字。
 * @param parameter 16 位参数，高字节为 DH，低字节为 DL。
 * @param feedback 0 表示不要求应答，非 0 值按 1 处理。
 * @retval DFPLAYER_OK 命令已发送。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 * @note 校验按六个数据字节求和后取反加 1 自动计算。
 */
DFPlayer_Status DFPlayer_SendCommand(uint8_t command,
                                     uint16_t parameter,
                                     uint8_t feedback)
{
    uint8_t frame[DFPLAYER_RX_FRAME_SIZE];
    uint16_t sum = 0U;
    uint16_t checksum;
    uint8_t i;
    DFPlayer_Status status;

    frame[0] = 0x7EU;
    frame[1] = 0xFFU;
    frame[2] = 0x06U;
    frame[3] = command;
    frame[4] = (feedback != 0U) ? 0x01U : 0x00U;
    frame[5] = (uint8_t)(parameter >> 8);
    frame[6] = (uint8_t)(parameter & 0x00FFU);

    for (i = 1U; i <= 6U; i++)
    {
        sum += frame[i];
    }
    checksum = (uint16_t)(0U - sum);

    frame[7] = (uint8_t)(checksum >> 8);
    frame[8] = (uint8_t)(checksum & 0x00FFU);
    frame[9] = 0xEFU;

    for (i = 0U; i < DFPLAYER_RX_FRAME_SIZE; i++)
    {
        status = DFPlayer_SendByte(frame[i]);
        if (status != DFPLAYER_OK)
        {
            return status;
        }
    }

    /* 等待最后一个字节移出移位寄存器。 */
    return DFPlayer_WaitUSARTFlag(USART_FLAG_TC);
}

/**
 * @brief 选择播放设备。
 * @param source 1=U 盘，2=TF/microSD，3=AUX，4=FLASH，5=PC，6=睡眠。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER source 不在 1~6 范围内。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_SetSource(uint8_t source)
{
    if ((source < DFPLAYER_SOURCE_USB) ||
        (source > DFPLAYER_SOURCE_SLEEP))
    {
        return DFPLAYER_ERROR_PARAMETER;
    }

    return DFPlayer_SendCommand(DFP_CMD_SET_SOURCE,
                                (uint16_t)source,
                                DFPLAYER_FEEDBACK);
}

/**
 * @brief 设置播放音量。
 * @param volume 音量，范围 0~30。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER volume 大于 30。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_SetVolume(uint8_t volume)
{
    if (volume > DFPLAYER_VOLUME_MAX)
    {
        return DFPLAYER_ERROR_PARAMETER;
    }

    return DFPlayer_SendCommand(DFP_CMD_SET_VOLUME,
                                (uint16_t)volume,
                                DFPLAYER_FEEDBACK);
}

/**
 * @brief 按物理顺序播放指定曲目。
 * @param track 曲目号，范围 1~2999。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER track 不在有效范围内。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_PlayTrack(uint16_t track)
{
    if ((track < DFPLAYER_TRACK_MIN) || (track > DFPLAYER_TRACK_MAX))
    {
        return DFPLAYER_ERROR_PARAMETER;
    }

    return DFPlayer_SendCommand(DFP_CMD_PLAY_TRACK,
                                track,
                                DFPLAYER_FEEDBACK);
}

/**
 * @brief 播放指定文件夹中的指定曲目。
 * @param folder 文件夹号，范围 1~99。
 * @param track 文件序号，范围 1~255。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER 参数超出有效范围。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_PlayFolder(uint8_t folder, uint16_t track)
{
    uint16_t parameter;

    if ((folder < DFPLAYER_FOLDER_MIN) ||
        (folder > DFPLAYER_FOLDER_MAX) ||
        (track < DFPLAYER_TRACK_MIN) ||
        (track > DFPLAYER_FOLDER_TRACK_MAX))
    {
        return DFPLAYER_ERROR_PARAMETER;
    }

    parameter = (uint16_t)(((uint16_t)folder << 8) | (uint16_t)track);
    return DFPlayer_SendCommand(DFP_CMD_PLAY_FOLDER,
                                parameter,
                                DFPLAYER_FEEDBACK);
}

/**
 * @brief 测试函数，用于测试 DFPlayer是否能正常播放音频功能。
 * @param 无
 * @retval 无
 */
void DFPlayer_Test(void)
{
    DFPlayer_PlayFolder(1, 16);
}

/**
 * @brief 从当前或已选曲目开始播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Play(void)
{
    return DFPlayer_SendCommand(DFP_CMD_PLAY, 0x0000U, DFPLAYER_FEEDBACK);
}

/**
 * @brief 暂停当前播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Pause(void)
{
    return DFPlayer_SendCommand(DFP_CMD_PAUSE, 0x0000U, DFPLAYER_FEEDBACK);
}

/**
 * @brief 停止当前播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Stop(void)
{
    return DFPlayer_SendCommand(DFP_CMD_STOP, 0x0000U, DFPLAYER_FEEDBACK);
}

/**
 * @brief 读取最近一次模块事件，并在读取后清除事件标志。
 * @param event 接收事件的结构体指针，不能为 NULL。
 * @retval 无
 * @note 使用 PRIMASK 保护多字段复制，避免读取期间被接收中断打断。
 */
void DFPlayer_GetEvent(DFPlayer_Event *event)
{
    uint32_t primask;

    if (event == 0)
    {
        return;
    }

    primask = __get_PRIMASK();
    __disable_irq();

    event->type = df_event.type;
    event->command = df_event.command;
    event->parameter = df_event.parameter;
    df_event.type = DFPLAYER_EVENT_NONE;

    if (primask == 0U)
    {
        __enable_irq();
    }
}

/**
 * @brief 查询模块当前是否正在播放。
 * @param 无
 * @retval 1 Busy 引脚为低电平，模块正在播放。
 * @retval 0 模块空闲，或 Busy 功能未启用。
 */
uint8_t DFPlayer_IsBusy(void)
{
#if DFPLAYER_BUSY_ENABLE
    return (GPIO_ReadInputDataBit(DFPLAYER_BUSY_PORT,
                                  DFPLAYER_BUSY_PIN) == Bit_RESET)
           ? 1U : 0U;
#else
    return 0U;
#endif
}
