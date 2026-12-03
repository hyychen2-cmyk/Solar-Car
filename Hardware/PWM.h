#include "stm32f10x.h"

#ifndef __PWM_H
#define __PWM_H

void PWM_Init(void);
void PWM_SetCompare1(uint16_t Compare);

#define GPIO_Port_PWM GPIOB
#define GPIO_Pin_PWMA GPIO_Pin_6

#endif
