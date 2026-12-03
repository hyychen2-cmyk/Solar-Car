#include "stm32f10x.h"                  // Device header
#include "Key.h"
#include "Delay.h"

volatile uint8_t Key1_Time;
volatile uint8_t Key2_Time;

/**
  * @brief  按键触发外部中断初始化函数,stm32f103有16个EXTI线,其中0-4EXTI线有独立的中断入口,5-9，10-15分别共享一个中断入口。按键触发硬件结构：IO口->AFIO选择器->EXTI线->NVIC
  * @brief  因为需要映射EXTI线,所以也需要开启AFIO时钟,AFIO两大职责：1.引脚复用重映射 2.EXTI中的线映射
  * @param  
  * @retval 
  */
void Key_Init()
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA|RCC_APB2Periph_AFIO,ENABLE);//开启GPIOA和AFIO时钟
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode=GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_2|GPIO_Pin_3;
	GPIO_InitStructure.GPIO_Speed=GPIO_Speed_50MHz;
	GPIO_Init(GPIOA,&GPIO_InitStructure);
	
	//映射EXTI线到PA2、PA3,因为EXTI线只有16条，但是每个IO口都是可以用于外部触发中断的，所以需要通过映射来表明哪些IO口用于外部触发中断
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA,GPIO_PinSource2);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA,GPIO_PinSource3);
	
	//配置EXTI
	EXTI_InitTypeDef EXTI_InitStruct;
	EXTI_InitStruct.EXTI_Line=EXTI_Line2|EXTI_Line3;//中断线选择中断线2和3
	EXTI_InitStruct.EXTI_LineCmd=ENABLE;//使能中断线
	EXTI_InitStruct.EXTI_Mode=EXTI_Mode_Interrupt;//配置为中断模式
	EXTI_InitStruct.EXTI_Trigger=EXTI_Trigger_Falling;//下降沿触发，即按键按下时，电平被拉低，适用于IO口为上拉输入，且按键另一头接地
	EXTI_Init(&EXTI_InitStruct);
	
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);//设置NVIC优先级分组为组2，即2位抢占+2位响应

	//配置NVIC
	NVIC_InitTypeDef NVIC_InitStruct;
	NVIC_InitStruct.NVIC_IRQChannel=EXTI2_IRQn;
	NVIC_InitStruct.NVIC_IRQChannelCmd=ENABLE;
	NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority=0;//PA2的按键抢占优先级配置为0
	NVIC_InitStruct.NVIC_IRQChannelSubPriority=0;//响应优先级配置为0
	NVIC_Init(&NVIC_InitStruct);
	
	NVIC_InitStruct.NVIC_IRQChannel=EXTI3_IRQn;
	NVIC_InitStruct.NVIC_IRQChannelCmd=ENABLE;
	NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority=0;//PA3的按键抢占优先级配置为0
	NVIC_InitStruct.NVIC_IRQChannelSubPriority=0;//响应优先级配置为1
	NVIC_Init(&NVIC_InitStruct);
	
}

/**
  * @brief  按键消抖和置状态函数，可以放在TIM1中断中，每5ms检测一次
  * @param  无
  * @retval 无
  */
//void Key_Debounce(void)
//{
//	if(Key1_Time!=0)
//	{
//		if(GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_2)==0)
//		{
//			Key1_Time++;
//			if(Key1_Time==3)
//			{
//				EnableValue=!EnableValue;
//			}
//		}
//		else
//		{
//			Key1_Time=0;
//		}
//	}
//	
//	if(Key2_Time!=0)
//	{
//		if(GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_3)==0)
//		{
//			Key2_Time++;
//			if(Key2_Time==3)
//			{
//				TaskValue++;
//				EnableValue=0;  //切换任务时，先失能，避免切换任务，电机直接启动
//				StateValue=0;
//				if(TaskValue>5)
//				{
//					TaskValue=0;
//				}
//			}
//		}
//		else
//		{
//			Key2_Time=0;
//		}
//	}
//}

///**
//* @brief  PB2的按键1中断函数 IMR寄存器（中断屏蔽寄存器）：控制哪些EXIT线允许产生中断（不是事件模式）;PR寄存器（挂起寄存器）：记录哪些EXTI线触发了中断
//  * @param  无
//  * @retval 无
//  */
//void EXTI2_IRQHandler()
//{
//	if(EXTI_GetITStatus(EXTI_Line2)==SET)//EXIT_GetITStatus函数可以同时检测IMR中断屏蔽寄存器以及PR挂起寄存器的状态，只有当两者都满足，才会返回SET
//	{
//		Key1_Time=1;
//		EXTI_ClearITPendingBit(EXTI_Line2);
//	}
//}

///**
//  * @brief  PB3的按键2中断函数
//  * @param  无
//  * @retval 无
//  */
//void EXTI3_IRQHandler()
//{
//	if(EXTI_GetITStatus(EXTI_Line3)==SET)
//	{
//		Key2_Time=1;
//		EXTI_ClearITPendingBit(EXTI_Line3);
//	}
//}
