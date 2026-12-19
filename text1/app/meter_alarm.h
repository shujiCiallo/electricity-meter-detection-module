/**
  ******************************************************************************
  * @file    meter_alarm.h
  * @brief   电表故障报警状态机（从 smart_meter.c 拆出的报警模块）
  *          1) 通讯故障：发出读命令后 10s 无回包 -> CommFault=1
  *             红灯 LED_R 慢闪(0.4s 翻转)，恢复收到有效帧后自动清除
  *          2) 过压/过流越限：由 meter_limit 检测后经 SetLimit() 传入
  *             红灯 LED_R 快闪(0.15s 翻转)，越限解除后自动清除
  *          红灯由报警状态机独占驱动；声音节拍由 sound 模块按标志输出
  ******************************************************************************
  */
#ifndef __METER_ALARM_H
#define __METER_ALARM_H

#include "LED.h"
#include <stdbool.h>
#include <stdint.h>

/* 报警时序参数（ms） */
#define METER_ALARM_TIMEOUT_MS        10000U   /* 发读指令后 10s 无回包即通讯故障 */
#define METER_ALARM_COMM_BLINK_MS       400U   /* 通讯故障：红灯每 0.4s 翻转（慢闪） */
#define METER_ALARM_LIMIT_BLINK_MS      150U   /* 过压/过流：红灯每 0.15s 翻转（快闪） */

/* 当前红灯/声音输出模式 */
typedef enum
{
    METER_ALARM_OUT_NONE = 0,      /* 正常，无报警 */
    METER_ALARM_OUT_COMM,          /* 通讯故障（优先） */
    METER_ALARM_OUT_LIMIT          /* 过压/过流越限 */
} MeterAlarmOutput_t;

/* Poll 返回事件：主控据此切换 UI 到报警页 */
typedef enum
{
    METER_ALARM_EVT_NONE = 0,      /* 无新事件 */
    METER_ALARM_EVT_PAGE           /* 通讯故障新成立，跳报警页 */
} MeterAlarmEvent_t;

typedef struct _MeterAlarm MeterAlarm_t;

/* 故障报警状态机对象（非阻塞，基于 HAL_GetTick 推进） */
struct _MeterAlarm
{
    Led_t   *LedR;             /* 报警红灯对象（可为 0） */
    uint8_t  Pending;          /* 1=已发读请求，等待电表回包 */
    uint8_t  CommFault;        /* 1=通讯超时故障成立，直到收到有效帧才清除 */
    uint8_t  LimitAlarm;       /* 1=过压/过流越限成立，由 SetLimit 更新 */
    uint8_t  OutputMode;       /* 当前输出模式 MeterAlarmOutput_t */
    uint8_t  LedOn;            /* 1=红灯当前点亮 */
    uint32_t RequestTick;      /* 最近一次未完成读请求的时刻 */
    uint32_t BlinkTick;        /* 红灯上次翻转时刻 */

    /* 方法（由 MeterAlarm_Init 绑定） */
    void              (*RequestSent)(MeterAlarm_t *self, uint32_t now);
    void              (*DataReceived)(MeterAlarm_t *self);
    void              (*SetLimit)(MeterAlarm_t *self, bool active);
    MeterAlarmEvent_t (*Poll)(MeterAlarm_t *self, uint32_t now);
    bool              (*IsCommFault)(const MeterAlarm_t *self);
    bool              (*IsLimitAlarm)(const MeterAlarm_t *self);
    bool              (*IsAlarmActive)(const MeterAlarm_t *self);
    MeterAlarmOutput_t (*GetOutput)(const MeterAlarm_t *self);
};

/* 构造函数：绑定报警红灯与状态机方法，初始正常 */
void MeterAlarm_Init(MeterAlarm_t *alarm, Led_t *led);

#endif /* __METER_ALARM_H */
