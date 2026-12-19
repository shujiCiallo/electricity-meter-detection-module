#ifndef __OLED_H
#define __OLED_H

#include <stdint.h>
#include "main.h"
#include "OLED_Data.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include "gpio.h"


/*参数宏定义*********************/

/*FontSize参数取值*/
/*此参数值不仅用于判断，而且用于计算横向字符偏移，默认值为字体像素宽度*/
#define OLED_8X16				8
#define OLED_6X8				6

/*IsFilled参数数值*/
#define OLED_UNFILLED			0
#define OLED_FILLED				1

/*********************参数宏定义*/


extern uint8_t OLED_DisplayBuf[8][128];

/*函数声明*********************/

/*初始化函数*/
void OLED_Init(void);
uint8_t OLED_Check(void);
void OLED_Clear(void);
void OLED_Update(void);          /* 将显存中变化的页批量发送到 OLED（DMA 非阻塞） */
void OLED_UpdateWait(void);      /* 发送变化页并等待 DMA 完成（LVGL 同步刷新用） */
void OLED_MarkDirty(void);       /* 外部直接改写显存后标记有变化，配合 OLED_Update 发送 */
void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char);
void OLED_ShowChinese(uint8_t Line, uint8_t Column, char *String);
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String);
void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length);
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
/*********************函数声明*/

#endif /* __OLED_H */
