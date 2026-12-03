#include "stm32f10x.h"                  // Device header
#ifndef __MOTER_H 
#define __MOTER_H 

void Motor_Init(void);
void Motor_SetPWM(int16_t PWM);
void Motor_Stop(void);

#define GPIO_Port_AIN GPIOB
#define GPIO_Pin_AIN1 GPIO_Pin_0
#define GPIO_Pin_AIN2 GPIO_Pin_12

#endif

