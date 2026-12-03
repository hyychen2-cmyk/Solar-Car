#include "stm32f10x.h"                  // Device header
#include "PWM.h"

void PWM_Init()
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB,ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4,ENABLE);
	
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode=GPIO_Mode_AF_PP;//设为复用推挽输出模式，将IO口控制权移交给片上外设
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_PWMA;
	GPIO_InitStructure.GPIO_Speed=GPIO_Speed_50MHz;
	GPIO_Init(GPIO_Port_PWM, &GPIO_InitStructure);
	
	TIM_InternalClockConfig(TIM4);//选择TIM4的内部时钟来驱动TIM4的时基单元
	
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStruct;//配置时基单元
	TIM_TimeBaseInitStruct.TIM_ClockDivision=TIM_CKD_DIV1;
	TIM_TimeBaseInitStruct.TIM_CounterMode=TIM_CounterMode_Up;
	TIM_TimeBaseInitStruct.TIM_Period=1000-1;
	TIM_TimeBaseInitStruct.TIM_Prescaler=72-1;
	TIM_TimeBaseInitStruct.TIM_RepetitionCounter=0;
	TIM_TimeBaseInit(TIM4,&TIM_TimeBaseInitStruct);
	
	TIM_OCInitTypeDef TIM_OCInitStructure;
	TIM_OCStructInit(&TIM_OCInitStructure);//先给所以成员赋初始值，避免由使用通用定时器转到使用高级定时器时，之前因为没有用到而未赋值的成员导致程序不稳定
	TIM_OCInitStructure.TIM_OCMode=TIM_OCMode_PWM1;//输出比较模式,PWM1和PWM2不是通道1，通道2的意思，而是控制输出有效电平的占比还是无效电平占比
	TIM_OCInitStructure.TIM_OCPolarity=TIM_OCPolarity_High;
	TIM_OCInitStructure.TIM_OutputState=TIM_OutputState_Enable;//输出使能
	TIM_OCInitStructure.TIM_Pulse=0;//设置CCR
	
	TIM_OC1Init(TIM4,&TIM_OCInitStructure);
	
	TIM_Cmd(TIM4,ENABLE);
	
}

void PWM_SetCompare1(uint16_t Compare)//独立设置CCR的值的函数
{
	TIM_SetCompare1(TIM4,Compare);
}
