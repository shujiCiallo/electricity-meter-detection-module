/**
  ******************************************************************************
  * @file    meter_alarm.c
  * @brief   电表故障报警状态机实现
  *          通讯故障保持声光报警直到收到有效电表帧；越限报警保持到数据恢复正常
  ******************************************************************************
  */
#include "meter_alarm.h"

/* 读请求发出：只有当前没有未完成等待时才重新起算 10s 超时 */
static void MeterAlarm_RequestSent_Impl(MeterAlarm_t *self, uint32_t now)
{
    if (!self->Pending)
    {
        self->Pending     = 1U;
        self->RequestTick = now;
    }
}

/* 收到完整电表帧：清除等待标志，并解除通讯故障（越限状态由 SetLimit 另行更新） */
static void MeterAlarm_DataReceived_Impl(MeterAlarm_t *self)
{
    self->Pending   = 0U;
    self->CommFault = 0U;
}

/* 更新过压/过流越限标志，实际 LED 模式由 Poll 统一切换 */
static void MeterAlarm_SetLimit_Impl(MeterAlarm_t *self, bool active)
{
    self->LimitAlarm = active ? 1U : 0U;
}

/* 非阻塞推进：10s 超时判定 + 红灯按当前报警模式闪烁/熄灭 */
static MeterAlarmEvent_t MeterAlarm_Poll_Impl(MeterAlarm_t *self, uint32_t now)
{
    MeterAlarmEvent_t evt = METER_ALARM_EVT_NONE;
    MeterAlarmOutput_t mode;
    uint32_t period;

    /* 1) 通讯超时：从第一次未回应的读请求起算 10s，成立后保持到收到有效帧 */
    if (!self->CommFault && self->Pending &&
        (uint32_t)(now - self->RequestTick) >= METER_ALARM_TIMEOUT_MS)
    {
        self->CommFault = 1U;
        evt = METER_ALARM_EVT_PAGE;
    }

    /* 2) 选择输出模式：通讯故障优先于越限 */
    if (self->CommFault)
    {
        mode = METER_ALARM_OUT_COMM;
    }
    else if (self->LimitAlarm)
    {
        mode = METER_ALARM_OUT_LIMIT;
    }
    else
    {
        mode = METER_ALARM_OUT_NONE;
    }

    /* 3) 模式变化：立即点亮/熄灭并重置闪烁计时 */
    if (self->OutputMode != (uint8_t)mode)
    {
        self->OutputMode = (uint8_t)mode;
        self->BlinkTick  = now;
        if (mode == METER_ALARM_OUT_NONE)
        {
            self->LedOn = 0U;
            if (self->LedR != 0)
            {
                self->LedR->Off(self->LedR);
            }
        }
        else
        {
            self->LedOn = 1U;
            if (self->LedR != 0)
            {
                self->LedR->On(self->LedR);
            }
        }
    }
    else if (mode != METER_ALARM_OUT_NONE)
    {
        /* 4) 报警保持期间按模式周期翻转红灯：通讯慢闪 / 越限快闪 */
        period = (mode == METER_ALARM_OUT_COMM) ? METER_ALARM_COMM_BLINK_MS
                                               : METER_ALARM_LIMIT_BLINK_MS;
        if ((uint32_t)(now - self->BlinkTick) >= period)
        {
            self->BlinkTick = now;
            if (self->LedR != 0)
            {
                self->LedR->Toggle(self->LedR);
                self->LedOn = self->LedR->Get(self->LedR) ? 1U : 0U;
            }
        }
    }

    return evt;
}

static bool MeterAlarm_IsCommFault_Impl(const MeterAlarm_t *self)
{
    return (self->CommFault != 0U);
}

static bool MeterAlarm_IsLimitAlarm_Impl(const MeterAlarm_t *self)
{
    return (self->LimitAlarm != 0U);
}

static bool MeterAlarm_IsAlarmActive_Impl(const MeterAlarm_t *self)
{
    return ((self->CommFault != 0U) || (self->LimitAlarm != 0U));
}

static MeterAlarmOutput_t MeterAlarm_GetOutput_Impl(const MeterAlarm_t *self)
{
    return (MeterAlarmOutput_t)self->OutputMode;
}

/* 构造函数 ------------------------------------------------------------------*/
void MeterAlarm_Init(MeterAlarm_t *alarm, Led_t *led)
{
    alarm->LedR        = led;
    alarm->Pending     = 0U;
    alarm->CommFault   = 0U;
    alarm->LimitAlarm  = 0U;
    alarm->OutputMode  = (uint8_t)METER_ALARM_OUT_NONE;
    alarm->LedOn       = 0U;
    alarm->RequestTick = 0U;
    alarm->BlinkTick   = 0U;

    alarm->RequestSent  = MeterAlarm_RequestSent_Impl;
    alarm->DataReceived = MeterAlarm_DataReceived_Impl;
    alarm->SetLimit     = MeterAlarm_SetLimit_Impl;
    alarm->Poll         = MeterAlarm_Poll_Impl;
    alarm->IsCommFault  = MeterAlarm_IsCommFault_Impl;
    alarm->IsLimitAlarm = MeterAlarm_IsLimitAlarm_Impl;
    alarm->IsAlarmActive = MeterAlarm_IsAlarmActive_Impl;
    alarm->GetOutput    = MeterAlarm_GetOutput_Impl;
}
