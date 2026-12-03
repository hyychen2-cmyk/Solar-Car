#include "stm32f10x.h"                  // Device header
#include "Motor.h"
#include "PWM.h"
#include "Delay.h"

static volatile int16_t MotorTestPWM=-1000;

void Motor_Init()
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA,ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB,ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure_L;
	GPIO_InitStructure_L.GPIO_Mode=GPIO_Mode_Out_PP;
	GPIO_InitStructure_L.GPIO_Pin=GPIO_Pin_AIN1|GPIO_Pin_AIN2;
	GPIO_InitStructure_L.GPIO_Speed=GPIO_Speed_50MHz;
	GPIO_Init(GPIO_Port_AIN,&GPIO_InitStructure_L);//初始化两个控制方向的引脚
	
	PWM_Init();
}

void Motor_SetPWM(int16_t PWM)
{
	if(PWM>=0)
	{
		GPIO_SetBits(GPIO_Port_AIN,GPIO_Pin_AIN2);
		GPIO_ResetBits(GPIO_Port_AIN,GPIO_Pin_AIN1);
		PWM_SetCompare1(+PWM);
	}
	else
	{
		GPIO_SetBits(GPIO_Port_AIN,GPIO_Pin_AIN1);
		GPIO_ResetBits(GPIO_Port_AIN,GPIO_Pin_AIN2);
		PWM_SetCompare1(-PWM);
		
	}
}

void Motor_Stop(void)
{
	Motor_SetPWM(0);	
}
