#include "stm32f10x.h"
#include "Timer_1.h"
#include "OLED.h"
#include "Key.h"
#include "Motor.h"
#include "LED.h"
#include "Serial.h"
#include "RC522.h"


uint8_t uid[4]={0,0,0,0};
uint8_t UID_READ_FLAG=3;

int main()
{	
    OLED_Init();
    RC522_Init();
    OLED_ShowString(1,1,"RC522_Ver:",OLED_6X8);
    OLED_ShowHexNum(61,1,RC522_Version,2,OLED_6X8);
    OLED_ShowString(1,9,"UID:",OLED_6X8);
	OLED_Update();
    Timer_1_Init();

    while(1)
    {
        if(UID_READ_FLAG==MI_OK)
        {
            OLED_ClearArea(25,9,122,8);
            for(uint8_t i=25;i<62;i+=12)
            {
                OLED_ShowHexNum(i,9,uid[(i-25)/12],2,OLED_6X8);
            }
            OLED_Update();
//            for(uint8_t i=0;i<4;i++)
//            {
//                uid[i]=0;
//            }
        }
//        else if(UID_READ_FLAG==MI_NOTAGERR)
//        {
//            OLED_ShowString(25,9,"No Card",OLED_6X8);
//            OLED_Update();
//        }
//        else if(UID_READ_FLAG==MI_ERR)
//        {
//            OLED_ShowString(25,9,"Read Error",OLED_6X8);
//            OLED_Update();
//        }
    }

	
}


void TIM1_UP_IRQHandler(void)
{
	if(TIM_GetITStatus(TIM1,TIM_IT_Update)==SET)
    {
        UID_READ_FLAG = RC522_ReadUID(uid);
    }
        TIM_ClearITPendingBit(TIM1,TIM_IT_Update);
}

