#ifndef __LED_H
#define __LED_H

#include "stm32f10x.h"

#define GPIO_Port_LED GPIOB
#define GPIO_Pin_LED GPIO_Pin_13

void LED_Init(void);
void LED_On(void);
void LED_Off(void);  

#endif
