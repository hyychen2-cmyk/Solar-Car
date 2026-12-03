#include "stm32f10x.h"
#ifndef __SERIAL_H
#define __SERIAL_H

#define USART1_Port GPIOA
#define USART1_TX_Pin GPIO_Pin_9
#define USART1_RX_Pin GPIO_Pin_10
#define USART1_BaudRate 9600

void UART1_Init(void);


#endif
