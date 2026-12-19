/**
  ******************************************************************************
  * @file    smart_meter.h
  * @brief   智能电表应用层接口
  ******************************************************************************
  */
#ifndef __SMART_METER_H
#define __SMART_METER_H

#include <stdint.h>
#include <stdbool.h>

/* 按键事件位（中断置位，main 里用 SmartMeter_GetKeys 读取并清除） */
#define SM_KEY_K1    0x01   /* SW1=PC13: 下一页(上翻) */
#define SM_KEY_K2    0x02   /* SW2=PB9 : 上一页(下翻) */
#define SM_KEY_K3    0x04   /* SW3=PB8 : 拉合闸翻转 */

void     SmartMeter_Init(void);
uint8_t  SmartMeter_GetKeys(void);           /* 读取并清除按键事件位图 */
void     SmartMeter_ProcessKeys(void);       /* 处理按键：翻页/提示音/拉合闸及反馈 */
uint8_t  SmartMeter_GetPage(void);           /* 获取当前页面索引 */
void     SmartMeter_ChangePage(int8_t delta); /* +1 下一页 / -1 上一页，循环切换 */
void     SmartMeter_ToggleGreenLed(void);    /* 绿灯翻转（低电平点亮） */
void     SmartMeter_ToggleRedLed(void);      /* 红灯翻转（保留接口） */
bool     SmartMeter_ToggleMeterSwitch(void); /* SW3 翻转电表开关，返回命令发送是否成功 */
bool     SmartMeter_IsMeterSwitchOn(void);   /* 读取电表开关状态 true=合闸 */
bool     SmartMeter_IsCommFault(void);       /* 通讯超时故障是否成立 */
bool     SmartMeter_IsLimitAlarm(void);      /* 过压/过流越限报警是否成立 */
bool     SmartMeter_IsAlarmActive(void);     /* 任意报警是否成立 */
void     SmartMeter_PollMeterData(void);     /* 周期读数据、报警处理、LoRa 上报并喂狗 */

#endif /* __SMART_METER_H */
