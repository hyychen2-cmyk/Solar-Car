#ifndef DFPLAYER_H
#define DFPLAYER_H

#include "stm32f10x.h"
#include <stdint.h>

/**
 * @brief 默认命令反馈设置。
 *
 * 1 表示要求 DFPlayer Mini 返回 ACK；0 表示不要求 ACK。
 * 反馈字节参与校验，因此修改该值后不能沿用固定的旧校验。
 */
#define DFPLAYER_FEEDBACK                 1U

/**
 * @brief Busy 引脚配置。
 *
 * DFPlayer Mini 播放时 Busy 引脚通常为低电平。没有连接 PA8 时，
 * 应把 DFPLAYER_BUSY_ENABLE 改为 0，并避免调用 DFPlayer_IsBusy()。
 */
#define DFPLAYER_BUSY_ENABLE              1U
#define DFPLAYER_BUSY_PORT                GPIOA
#define DFPLAYER_BUSY_PIN                 GPIO_Pin_8

/* DFPlayer Mini 常用命令字。 */
#define DFP_CMD_PLAY_TRACK                0x03U
#define DFP_CMD_SET_VOLUME                0x06U
#define DFP_CMD_SET_SOURCE                0x09U
#define DFP_CMD_PLAY                      0x0DU
#define DFP_CMD_PAUSE                     0x0EU
#define DFP_CMD_PLAY_FOLDER               0x0FU
#define DFP_CMD_STOP                      0x16U

/* DFPlayer_SetSource() 可使用的设备编号。 */
#define DFPLAYER_SOURCE_USB               1U
#define DFPLAYER_SOURCE_TF                2U
#define DFPLAYER_SOURCE_AUX               3U
#define DFPLAYER_SOURCE_FLASH             4U
#define DFPLAYER_SOURCE_PC                5U
#define DFPLAYER_SOURCE_SLEEP             6U

/* 参数范围。 */
#define DFPLAYER_VOLUME_MIN               0U
#define DFPLAYER_VOLUME_MAX               30U
#define DFPLAYER_DEFAULT_VOLUME           20U
#define DFPLAYER_FOLDER_MIN               1U
#define DFPLAYER_FOLDER_MAX               99U
#define DFPLAYER_TRACK_MIN                1U
#define DFPLAYER_TRACK_MAX                2999U
#define DFPLAYER_FOLDER_TRACK_MAX         255U

/**
 * @brief 驱动函数返回状态。
 */
typedef enum
{
    DFPLAYER_OK = 0U,                     /**< 操作成功。 */
    DFPLAYER_ERROR_PARAMETER = 1U,        /**< 函数参数超出允许范围。 */
    DFPLAYER_ERROR_TIMEOUT = 2U           /**< 等待 USART 标志位超时。 */
} DFPlayer_Status;

/**
 * @brief 模块返回帧对应的事件类型。
 */
typedef enum
{
    DFPLAYER_EVENT_NONE = 0U,             /**< 当前没有新事件。 */
    DFPLAYER_EVENT_READY,                 /**< 模块初始化完成。 */
    DFPLAYER_EVENT_ACK,                   /**< 模块已接收命令。 */
    DFPLAYER_EVENT_PLAY_FINISH,           /**< 当前曲目播放完成。 */
    DFPLAYER_EVENT_ERROR,                 /**< 模块报告错误。 */
    DFPLAYER_EVENT_RESPONSE               /**< 其他状态或查询应答。 */
} DFPlayer_EventType;

/**
 * @brief 从 DFPlayer Mini 接收到的最近一个事件。
 *
 * command 为返回帧中的命令字，parameter 为返回帧中的 16 位参数。
 * 例如 0x40 错误事件中，parameter 表示具体错误码。
 */
typedef struct
{
    DFPlayer_EventType type;
    uint8_t command;
    uint16_t parameter;
} DFPlayer_Event;

/**
 * @brief 初始化 USART1、Busy 引脚和 DFPlayer Mini。
 * @param 无
 * @retval 无
 * @note 默认等待 3 s 让文件系统完成初始化，然后选择 TF/microSD 卡。
 *       本函数只需在 main() 初始化阶段调用一次。
 */
void DFPlayer_Init(void);

/**
 * @brief 按 DFPlayer Mini 协议组装并发送一条 10 字节命令。
 * @param command 命令字，例如 DFP_CMD_PLAY_FOLDER。
 * @param parameter 命令对应的 16 位参数，高字节为 DH、低字节为 DL。
 * @param feedback 0 表示不要求应答；非 0 值按 1 处理，表示要求 ACK。
 * @retval DFPLAYER_OK 命令已全部写入 USART1。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 * @note 函数内部自动计算校验，不需要调用者手工填写校验字节。
 */
DFPlayer_Status DFPlayer_SendCommand(uint8_t command,
                                     uint16_t parameter,
                                     uint8_t feedback);

/**
 * @brief 选择 DFPlayer Mini 的播放设备。
 * @param source 1=U 盘，2=TF/microSD，3=AUX，4=FLASH，5=PC，6=睡眠。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER source 不在 1~6 范围内。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_SetSource(uint8_t source);

/**
 * @brief 设置播放音量。
 * @param volume 音量，有效范围为 0~30；0 基本为静音，30 为最大。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER volume 大于 30。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_SetVolume(uint8_t volume);

/**
 * @brief 按设备物理顺序播放指定曲目。
 * @param track 曲目号，有效范围为 1~2999。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER track 不在有效范围内。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_PlayTrack(uint16_t track);

/**
 * @brief 播放指定文件夹中的指定曲目。
 * @param folder 文件夹号，有效范围为 1~99。
 * @param track 文件序号，有效范围为 1~255。
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_PARAMETER 文件夹号或曲目号不在有效范围内。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 * @note 命令参数为 (folder << 8) | track，文件示例：
 *       /01/001_mark01.mp3。
 */
DFPlayer_Status DFPlayer_PlayFolder(uint8_t folder, uint16_t track);

/**
 * @brief 从当前或已选曲目开始播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Play(void);

/**
 * @brief 暂停当前播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Pause(void);

/**
 * @brief 停止当前播放。
 * @param 无
 * @retval DFPLAYER_OK 命令发送成功。
 * @retval DFPLAYER_ERROR_TIMEOUT USART 标志位等待超时。
 */
DFPlayer_Status DFPlayer_Stop(void);

/**
 * @brief 读取最近一次模块事件，并在读取后清除事件标志。
 * @param event 接收事件的结构体指针，不能为 NULL。
 * @retval 无
 * @note 多个返回帧很快到达时只保留最近一个；类型为
 *       DFPLAYER_EVENT_NONE 表示读取时没有新事件。
 */
void DFPlayer_GetEvent(DFPlayer_Event *event);

/**
 * @brief 查询模块当前是否正在播放。
 * @param 无
 * @retval 1 Busy 引脚为低电平，模块正在播放。
 * @retval 0 模块空闲，或 DFPLAYER_BUSY_ENABLE 为 0。
 * @note 使用前必须确认 PA8 已连接到模块 Busy 引脚。
 */
uint8_t DFPlayer_IsBusy(void);

/**
 * @brief 测试函数，用于测试 DFPlayer是否能正常播放音频功能。
 * @param 无
 * @retval 无
 */
void DFPlayer_Test(void);

#endif
