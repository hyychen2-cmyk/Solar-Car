#include "stm32f10x.h"

/*内核DWT周期计数器：本工程的core_cm3.h未定义DWT，这里直接按寄存器地址访问*/
#define DWT_CTRL_REG         (*(volatile uint32_t *)0xE0001000UL)
#define DWT_CYCCNT_REG       (*(volatile uint32_t *)0xE0001004UL)
#define DEMCR_REG            (*(volatile uint32_t *)0xE000EDFCUL)
#define DWT_CTRL_CYCCNTENA   (1UL << 0)
#define DEMCR_TRCENA         (1UL << 24)

/**
  * @brief  DWT周期计数器初始化（只执行一次）
  * @param  无
  * @retval 无
  * @note   延时基准改用内核DWT_CYCCNT，不再占用SysTick，
  *         因此中断里的延时不会破坏主循环的延时（反之亦然）
  */
static void Delay_DWT_Init(void)
{
	static uint8_t IsInit = 0;
	if (IsInit == 0)
	{
		DEMCR_REG |= DEMCR_TRCENA;					//使能跟踪
		DWT_CYCCNT_REG = 0;					//清空周期计数器
		DWT_CTRL_REG |= DWT_CTRL_CYCCNTENA;		//使能周期计数器
		IsInit = 1;
	}
}

/**
  * @brief  微秒级延时
  * @param  xus 延时时长
  * @retval 无
  */
void Delay_us(uint32_t xus)
{
	uint32_t start, ticks;
	
	Delay_DWT_Init();
	
	start = DWT_CYCCNT_REG;						//记录起始计数值
	ticks = (SystemCoreClock / 1000000U) * xus;	//需要等待的CPU周期数
	while ((DWT_CYCCNT_REG - start) < ticks);	//等待计数值之差达到指定周期
}

/**
  * @brief  毫秒级延时
  * @param  xms 延时时长，范围：0~4294967295
  * @retval 无
  */
void Delay_ms(uint32_t xms)
{
	while(xms--)
	{
		Delay_us(1000);
	}
}
 
/**
  * @brief  秒级延时
  * @param  xs 延时时长，范围：0~4294967295
  * @retval 无
  */
void Delay_s(uint32_t xs)
{
	while(xs--)
	{
		Delay_ms(1000);
	}
} 
