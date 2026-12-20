/**
  ******************************************************************************
  * @file    meter_limit.c
  * @brief   过压/过流越限检测实现（迟滞比较，避免阈值附近频繁抖动）
  *          过流按有功功率判定：>16.0W 触发，<15.0W 恢复
  ******************************************************************************
  */
#include "meter_limit.h"

static void MeterLimit_Reset_Impl(MeterLimit_t *self)
{
    self->Flags = 0U;
}

/* 装载编译期阈值，等价于恢复默认配置 */
static void MeterLimit_Init_Impl(MeterLimit_t *self)
{
    self->OverVoltageTrip  = METER_LIMIT_OV_TRIP_V;
    self->OverVoltageClear = METER_LIMIT_OV_CLEAR_V;
    self->OverPowerTrip    = METER_LIMIT_OC_TRIP_W;
    self->OverPowerClear   = METER_LIMIT_OC_CLEAR_W;
    self->Flags = 0U;
}

/* 输入一帧有效电表数据，按"触发阈值"与"恢复回差"更新越限状态
   先把电压/功率按显示分辨率取整（0.1V / 0.1W）再做整数比较，
   避免 float 乘法误差导致 250.0V / 16.0W 等边界值误触发或漏触发 */
static uint8_t MeterLimit_Update_Impl(MeterLimit_t *self, float voltage, float power)
{
    uint32_t v10  = (uint32_t)(voltage * 10.0f + 0.5f);   /* 电压 0.1V 单位 */
    uint32_t w10  = (uint32_t)(power   * 10.0f + 0.5f);   /* 功率 0.1W 单位 */
    uint32_t ovt  = (uint32_t)(self->OverVoltageTrip * 10.0f + 0.5f);
    uint32_t ovc  = (uint32_t)(self->OverVoltageClear * 10.0f + 0.5f);
    uint32_t oct  = (uint32_t)(self->OverPowerTrip   * 10.0f + 0.5f);
    uint32_t occ  = (uint32_t)(self->OverPowerClear  * 10.0f + 0.5f);
    bool overVoltage = ((self->Flags & METER_LIMIT_FLAG_OV) != 0U) ? true : false;
    bool overCurrent = ((self->Flags & METER_LIMIT_FLAG_OC) != 0U) ? true : false;

    if (!overVoltage)
    {
        if (v10 > ovt)
        {
            overVoltage = true;              /* 超过触发阈值：进入过压报警 */
        }
    }
    else
    {
        if (v10 < ovc)
        {
            overVoltage = false;             /* 低于恢复阈值：解除过压报警 */
        }
    }

    if (!overCurrent)
    {
        if (w10 > oct)
        {
            overCurrent = true;              /* 超过 16.0W：进入过流报警阶段 */
        }
    }
    else
    {
        if (w10 < occ)
        {
            overCurrent = false;             /* 低于恢复阈值：解除过流报警 */
        }
    }

    self->Flags = 0U;
    if (overVoltage)
    {
        self->Flags |= METER_LIMIT_FLAG_OV;
    }
    if (overCurrent)
    {
        self->Flags |= METER_LIMIT_FLAG_OC;
    }
    return self->Flags;
}

static uint8_t MeterLimit_GetFlags_Impl(const MeterLimit_t *self)
{
    return self->Flags;
}

static bool MeterLimit_IsAlarm_Impl(const MeterLimit_t *self)
{
    return (self->Flags != 0U);
}

/* 构造函数 ------------------------------------------------------------------*/
void MeterLimit_Init(MeterLimit_t *limit)
{
    limit->OverVoltageTrip  = METER_LIMIT_OV_TRIP_V;
    limit->OverVoltageClear = METER_LIMIT_OV_CLEAR_V;
    limit->OverPowerTrip    = METER_LIMIT_OC_TRIP_W;
    limit->OverPowerClear   = METER_LIMIT_OC_CLEAR_W;
    limit->Flags            = 0U;

    limit->Init     = MeterLimit_Init_Impl;
    limit->Update   = MeterLimit_Update_Impl;
    limit->Reset    = MeterLimit_Reset_Impl;
    limit->GetFlags = MeterLimit_GetFlags_Impl;
    limit->IsAlarm  = MeterLimit_IsAlarm_Impl;

    limit->Init(limit);
}
