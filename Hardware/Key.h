#ifndef _KEY_H
#define _KEY_H

#include <stdint.h>
#include "UID_Storage.h"

#define GPIO_KEY_PORT GPIOA
#define GPIO_KEY1_PIN GPIO_Pin_0
#define GPIO_KEY2_PIN GPIO_Pin_1
#define GPIO_KEY3_PIN GPIO_Pin_2
#define GPIO_KEY4_PIN GPIO_Pin_3

enum MODE
{
    Mode_entry,
    Mode_play
};

enum STATE
{
    Stop,
    Start
};

extern enum MODE mode;
extern enum STATE State;
extern uint8_t uid_map_index;

void Key_Init(void);
void Key_Debounce(void);


#endif
