/**
  ******************************************************************************
  * @file    smart_meter.h
  * @brief   智能电表应用层接口
  ******************************************************************************
  */
#ifndef __SMART_METER_H
#define __SMART_METER_H

#include <stdint.h>

/* 按键事件位（中断置位，main 里用 SmartMeter_GetKeys 读取并清除） */
#define SM_KEY_K1    0x01   /* SW1=PC13: next page  */
#define SM_KEY_K2    0x02   /* SW2=PB9: no function */
#define SM_KEY_K3    0x04   /* SW3=PB8: prev page */

void     SmartMeter_Init(void);
uint8_t  SmartMeter_GetKeys(void);        /* 读取并清除按键事件位图 */
uint8_t  SmartMeter_GetPage(void);        /* 获取当前页面索引 0..PAGE_MAX-1 */
void     SmartMeter_ChangePage(int8_t delta);  /* +1 下一页 / -1 上一页，循环切换 */
void     SmartMeter_ToggleGreenLed(void);    /* 绿灯翻转（低电平点亮） */
void     SmartMeter_ToggleRedLed(void);    /* red LED toggle (reserved) */

#endif
