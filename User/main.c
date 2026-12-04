#include "stm32f10x.h"
#include "Timer_1.h"
#include "OLED.h"
#include "Key.h"
#include "Motor.h"
#include "LED.h"
#include "Serial.h"
#include "RC522.h"
#include "DFPlayer.h"
#include "UID_Storage.h"


enum MODE mode = Mode_entry;
enum STATE State = Stop;

/* 当前版本只读取 4 字节 UID。 */
uint8_t uid[4]={0,0,0,0};
uint8_t uid_map_index=UID_SLOT_DISPLAY_MIN;
uint8_t PlayMusic_Num=0;




/*
 * 可写映射表：uid_map[0] 是保留项，永远不播放；
 * 现场录入使用 uid_map[1]~uid_map[15]，分别对应曲目 1~15。
 */
static UID_MAP_ENTRY uid_map[UID_STORAGE_SLOT_COUNT]=
{
    {{0},1,0},   /* 保留槽位：不参与录入和播放。 */
    {{0},1,1},
    {{0},1,2},
    {{0},1,3},
    {{0},1,4},
    {{0},1,5},
    {{0},1,6},
    {{0},1,7},
    {{0},1,8},
    {{0},1,9},
    {{0},1,10},
    {{0},1,11},
    {{0},1,12},
    {{0},1,13},
    {{0},1,14},
    {{0},1,15},
};

/* ==================== 重复播报修复 ==================== */
/* 连续无卡扫描达到该次数后，才确认卡片已经离开读卡区域。 */
#define UID_ABSENT_CONFIRM_COUNT    3U

/* Timer1 每 50 ms 进入一次中断，因此 10 个节拍对应 500 ms。 */
#define TIMER1_UPDATE_PERIOD_MS     50U
#define UID_LED_HOLD_TIME_MS        500U
#define UID_LED_HOLD_TICKS          (UID_LED_HOLD_TIME_MS / TIMER1_UPDATE_PERIOD_MS)

/* 上一次成功读取并处理过的 UID，用于判断当前卡片是否发生变化。 */
static uint8_t last_uid[4];

/* 当前是否检测到卡片：1 表示有卡，0 表示已确认卡片离开。 */
static uint8_t card_present = 0U;

/* 新 UID 事件标志：1 表示出现新卡或 UID 改变，0 表示该 UID 已处理。 */
static uint8_t new_uid_event = 0U;

/* 连续读卡失败次数，用于过滤偶尔出现的单次读取错误。 */
static uint8_t uid_absent_count = 0U;

/* LED 剩余点亮节拍数：检测到新 UID 时设为 10，每个定时器节拍减 1。 */
static uint8_t uid_led_remaining_ticks = 0U;

/*
 * UID 保存请求：1 表示 RAM 中的映射表已更新，等待主循环写入 Flash。
 * Flash 擦写不能在定时器中断内完成，所以只在这里置位请求。
 */
static volatile uint8_t uid_map_save_pending = 0U;

/* 最近一次 Flash 保存结果，供主循环显示；初值表示保存页尚未写入。 */
static volatile UID_Storage_Status uid_storage_status = UID_STORAGE_EMPTY;

/*
 * Motor PWM 定时器周期为 1000，所以比较值 150 对应 15% 占空比。
 * 如果实物接线导致正数不向前，只需要把这里的 150 改为 -150。
 */
#define UID_RUN_MOTOR_PWM            150

/*
 * 起点和终点使用同一个 UID，并固定录入在 uid_map[1]。
 * 注意：这是数组下标 1，对应按键/OLED 显示的用户槽位 1，
 * 不是保留项 uid_map[0]。
 */
#define UID_START_FINISH_INDEX       UID_SLOT_DISPLAY_MIN

/*
 * 起点/终点 UID 的命中次数：
 * 0：本轮 Start 后还没有遇到它；
 * 1：第一次遇到，正常播报；
 * 2：第二次遇到，再次播报后停车，并把 State 切换为 Stop。
 *
 * UID 本身已经保存在 uid_map[1] 中，因此这里只用一个字节记次数，
 * 不需要再复制保存一份 4 字节 UID。
 */
static volatile uint8_t start_finish_uid_hits = 0U;

/**
 * @brief 判断两个 4 字节 UID 是否完全相同。
 * @param uid_a 第一个 UID 缓冲区。
 * @param uid_b 第二个 UID 缓冲区。
 * @retval 1 相同，0 不同。
 */
static uint8_t UID_Equal(const uint8_t *uid_a, const uint8_t *uid_b)
{
    return (uid_a[0] == uid_b[0]) &&
           (uid_a[1] == uid_b[1]) &&
           (uid_a[2] == uid_b[2]) &&
           (uid_a[3] == uid_b[3]);
}

/**
 * @brief 判断映射表中的 UID 是否仍未填写。
 * @param uid_value 要检查的映射表 UID。
 * @retval 1 未填写，0 已填写。
 */
static uint8_t UID_IsEmpty(const uint8_t *uid_value)
{
    return (uid_value[0] == 0U) &&
           (uid_value[1] == 0U) &&
           (uid_value[2] == 0U) &&
           (uid_value[3] == 0U);
}

/**
 * @brief 复制一个 4 字节 UID。
 * @param dest 目标缓冲区。
 * @param src 源 UID 缓冲区。
 */
static void UID_Copy(uint8_t *dest, const uint8_t *src)
{
    dest[0] = src[0];
    dest[1] = src[1];
    dest[2] = src[2];
    dest[3] = src[3];
}

/**
 * @brief 判断 UID 是否已经录入到另一个槽位。
 * @param uid_value 待查找的 4 字节 UID。
 * @param ignore_index 忽略的数组下标，通常是当前正在录入的槽位。
 * @retval 1 其他槽位已有相同 UID，0 没有重复。
 * @note 禁止同一 UID 占用两个槽位，否则播放时只能命中第一个槽位。
 */
static uint8_t UID_ExistsInOtherSlot(const uint8_t *uid_value,
                                     uint8_t ignore_index)
{
    uint8_t i;

    for (i = 0U; i < UID_STORAGE_SLOT_COUNT; i++)
    {
        if ((i != ignore_index) &&
            (UID_IsEmpty(uid_map[i].uid) == 0U) &&
            (UID_Equal(uid_value, uid_map[i].uid) != 0U))
        {
            return 1U;
        }
    }

    return 0U;
}

/* ================== 重复播报修复结束 ================== */



int main()
{
    /*
     * 先放默认值再尝试读取 Flash。保存页为空或数据损坏时继续使用默认值，
     * 有效数据则覆盖默认 mapping，实现现场录入后掉电保存、上电恢复。
     */
    UID_Storage_SetDefaults(uid_map);
    uid_storage_status = UID_Storage_Load(uid_map);

    DFPlayer_Init();
    RC522_Init();
    Motor_Init();
    LED_Init();
    OLED_Init();
    OLED_ShowString(1,1,"Mode:",OLED_6X8);
    OLED_ShowString(1,9,"UID:",OLED_6X8);
    OLED_ShowString(1,17,"RUID:",OLED_6X8);
    OLED_ShowString(1,25,"State:",OLED_6X8);
    OLED_ShowString(1,33,"Save:",OLED_6X8);
	OLED_Update();
    Key_Init();
    Timer_1_Init();

    while(1)
    {
        /* Flash 保存放在主循环中执行，避免长时间阻塞定时器中断。 */
        if (uid_map_save_pending != 0U)
        {
            uid_map_save_pending = 0U;
            uid_storage_status = UID_Storage_Save(uid_map);
        }

        /*
         * 电机输出直接跟随 State：
         *   Mode_Play + Start：持续输出 15% 占空比；
         *   其他情况（包括终点触发后的 Stop）：PWM 输出 0。
         *
         * 每次主循环都重新写一次，可以保证不再依赖按键处理里的旧 PWM 值。
         */
        if ((mode == Mode_play) && (State == Start))
        {
            Motor_SetPWM(UID_RUN_MOTOR_PWM);
        }
        else
        {
            Motor_Stop();

            /*
             * 离开 Start 后清零命中次数。下一次 Key4 重新进入 Start 时，
             * uid_map[1] 会重新从“第一次命中”开始计数。
             */
            start_finish_uid_hits = 0U;
        }

        OLED_ShowNum(31,1,mode,1,OLED_6X8);
        OLED_ShowNum(25,9,uid_map_index,2,OLED_6X8);
        OLED_ShowNum(37,25,State,1,OLED_6X8);
        if (uid_storage_status == UID_STORAGE_OK)
        {
            OLED_ShowString(31,33,"OK ",OLED_6X8);
        }
        else if (uid_storage_status == UID_STORAGE_EMPTY)
        {
            OLED_ShowString(31,33,"---",OLED_6X8);
        }
        else
        {
            OLED_ShowString(31,33,"ERR",OLED_6X8);
        }
        for(int i=0;i<4;i++)
        {
            OLED_ShowHexNum((int16_t)(31+i*12),17,uid[i],2,OLED_6X8);
            OLED_ShowHexNum((int16_t)(37+i*12),9,
                            uid_map[UID_SLOT_TO_INDEX(uid_map_index)].uid[i],
                            2,OLED_6X8);
        }
        OLED_Update();
        if(DFPlayer_IsBusy()==1)
        {

        }

    }

	
}


void TIM1_UP_IRQHandler(void)
{
	if(TIM_GetITStatus(TIM1,TIM_IT_Update)==SET)
    {
        uint8_t scan_uid[4];             /* 本次读取的 UID，失败时不覆盖旧数据 */
        uint8_t i;                       /* 播放模式下遍历 UID 映射表的索引 */

        Key_Debounce();

        /*
         * 新 UID 指示灯倒计时。这里不使用 Delay_ms()，避免在定时器中断中
         * 阻塞 500 ms；倒计时到 0 时关闭 LED。
         */
        if(uid_led_remaining_ticks>0U)
        {
            uid_led_remaining_ticks--;
            if(uid_led_remaining_ticks==0U)
            {
                LED_Off();
            }
        }

        /* 只有成功读到卡片时才认为 UID 有效，避免反复使用上一次的旧 UID。 */
        if(RC522_ReadUID(scan_uid)==MI_OK)
        {
            uid_absent_count=0U;
            UID_Copy(uid,scan_uid);

            /*
             * 同一 UID 持续放置时只产生一次 new_uid_event。
             * UID 改变时再产生一次，供下面的录入或播放逻辑处理。
             */
            if((card_present==0U)||(UID_Equal(scan_uid,last_uid)==0U))
            {
                UID_Copy(last_uid,scan_uid);
                card_present=1U;
                new_uid_event=1U;

                /* 检测到新卡或 UID 改变时点亮 LED，并重新开始 500 ms 倒计时。 */
                LED_On();
                uid_led_remaining_ticks=UID_LED_HOLD_TICKS;
            }
        }
        else
        {
            /*
             * 连续多次读不到卡后才确认卡片离开，避免偶尔一次读卡失败
             * 导致同一张卡被误判为新卡并重复播报。
             */
            if(uid_absent_count<UID_ABSENT_CONFIRM_COUNT)
            {
                uid_absent_count++;
            }

            if(uid_absent_count>=UID_ABSENT_CONFIRM_COUNT)
            {
                card_present=0U;
                new_uid_event=0U;
            }
        }

        if(mode==Mode_entry)
        {
            /* 录入模式：一个新 UID 只写入当前映射位置一次。 */
            if((State==Start)&&(new_uid_event!=0U))
            {
                uint8_t selected_index = UID_SLOT_TO_INDEX(uid_map_index);

                /*
                 * 当前槽位已经是该 UID 时不重复保存；其他槽位已有同一
                 * UID 时也拒绝录入，避免播放命中歧义。
                 */
                if ((UID_Equal(uid,uid_map[selected_index].uid) == 0U) &&
                    (UID_ExistsInOtherSlot(uid,selected_index) == 0U))
                {
                    UID_Copy(uid_map[selected_index].uid,uid);
                    uid_map_save_pending=1U;
                }
                new_uid_event=0U;
            }
        }
        else if(mode==Mode_play)
        {
            if(State==Start)
            {
                /*
                 * 只在新卡事件发生时查找并播放。处理完成后清除事件，
                 * 同一 UID 后续扫描不会重复发送播放命令。
                 */
                if(new_uid_event!=0U)
                {
                    uint8_t matched_index = UID_RESERVED_INDEX;

                    /*
                     * 从下标 1 开始查表。uid_map[0] 是保留项，永远不播放。
                     * matched_index 找到后保存命中的槽位，便于判断这是
                     * 普通途中 UID，还是第一次 UID 第二次出现。
                     */
                    for(i=UID_SLOT_DISPLAY_MIN;
                        i<UID_STORAGE_SLOT_COUNT;
                        i++)
                    {
                        if((UID_IsEmpty(uid_map[i].uid)==0U)&&
                           (UID_Equal(uid,uid_map[i].uid)!=0U))
                        {
                            matched_index = i;
                            break;  /* 命中第一条映射后停止查找。 */
                        }
                    }

                    /* 有匹配项时，无论是否终点都先正常播报对应音频。 */
                    if (matched_index != UID_RESERVED_INDEX)
                    {
                        DFPlayer_PlayFolder(uid_map[matched_index].folder,
                                            uid_map[matched_index].track);
                        PlayMusic_Num = uid_map[matched_index].track;

                        /*
                         * 只有 uid_map[1] 中固定录入的起点/终点 UID 才
                         * 参与计数。其他途中 UID 只播报，不影响终点判断。
                         */
                        if (matched_index == UID_START_FINISH_INDEX)
                        {
                            /*
                             * 第一次命中记为 1，第二次命中记为 2。
                             * 大于 2 后保持为 2，避免计数继续增加。
                             */
                            if (start_finish_uid_hits < 2U)
                            {
                                start_finish_uid_hits++;
                            }

                            if (start_finish_uid_hits == 2U)
                            {
                                /*
                                 * 第二次命中时，上面已经正常发送了对应
                                 * 音频的播放命令。这里立即切换 Stop 并
                                 * 将电机 PWM 清零，之后一直保持停止。
                                 */
                                State = Stop;
                                Motor_Stop();
                            }
                        }
                    }

                    new_uid_event=0U;
                }
            }
            else
            {
                /*
                 * State=Stop 只表示停止车辆，不在这里停止 DFPlayer。
                 * 这样终点第二次触发的音频仍能完整播放。
                 */
                Motor_Stop();
            }
        }
    }

    TIM_ClearITPendingBit(TIM1,TIM_IT_Update);
}

