#include "stm32f10x.h"
#include "LED.h"

void LED_Init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_LED;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIO_Port_LED, &GPIO_InitStructure);
    GPIO_ResetBits(GPIO_Port_LED, GPIO_Pin_LED); // 默认关闭LED
}

void LED_On(void)
{
    GPIO_SetBits(GPIO_Port_LED, GPIO_Pin_LED); // 打开LED，高电平触发
}

void LED_Off(void)
{
    GPIO_ResetBits(GPIO_Port_LED, GPIO_Pin_LED); // 关闭LED，低电平触发
}
