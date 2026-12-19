/**
  ******************************************************************************
  * @file    meter_limit.h
  * @brief   过压/过流越限检测模块（带迟滞回差，阈值编译期配置）
  *          正常阈值：过压 >250.0V 触发，<245.0V 恢复；过流 >5.00A 触发，<4.80A 恢复
  *          演示时可把 METER_LIMIT_TEST_MODE 改为 1，使用下方 TEST 阈值（可按现场
  *          实测值自行修改 TEST 宏后重新编译），无需增加运行时调试接口
  ******************************************************************************
  */
#ifndef __METER_LIMIT_H
#define __METER_LIMIT_H

#include <stdbool.h>
#include <stdint.h>

/* 0=正常考核阈值，1=测试/演示阈值（改这里后重新编译） */
#define METER_LIMIT_TEST_MODE       0U

#if (METER_LIMIT_TEST_MODE != 0U)
/* 测试阈值示例：220V 市电即触发过压；有 >0.1A 负载即触发过流 */
#define METER_LIMIT_OV_TRIP_V       210.0f
#define METER_LIMIT_OV_CLEAR_V      200.0f
#define METER_LIMIT_OC_TRIP_A       0.10f
#define METER_LIMIT_OC_CLEAR_A      0.05f
#else
#define METER_LIMIT_OV_TRIP_V       250.0f   /* 过压触发阈值：>250.0V */
#define METER_LIMIT_OV_CLEAR_V      245.0f   /* 过压恢复阈值：<245.0V（回差 5V） */
#define METER_LIMIT_OC_TRIP_A       5.00f    /* 过流触发阈值：>5.00A */
#define METER_LIMIT_OC_CLEAR_A      4.80f    /* 过流恢复阈值：<4.80A（回差 0.2A） */
#endif

#define METER_LIMIT_FLAG_OV         0x01U    /* bit0: 过压 */
#define METER_LIMIT_FLAG_OC         0x02U    /* bit1: 过流 */

typedef struct _MeterLimit MeterLimit_t;

/* 越限检测对象：阈值、迟滞状态与越限标志 */
struct _MeterLimit
{
    float   OverVoltageTrip;    /* 过压触发阈值 V */
    float   OverVoltageClear;   /* 过压恢复阈值 V */
    float   OverCurrentTrip;    /* 过流触发阈值 A */
    float   OverCurrentClear;   /* 过流恢复阈值 A */
    uint8_t Flags;              /* METER_LIMIT_FLAG_* 组合 */

    /* 方法（由 MeterLimit_Init 绑定） */
    void    (*Init)(MeterLimit_t *self);
    uint8_t (*Update)(MeterLimit_t *self, float voltage, float current); /* 返回当前越限标志位 */
    void    (*Reset)(MeterLimit_t *self);
    uint8_t (*GetFlags)(const MeterLimit_t *self);
    bool    (*IsAlarm)(const MeterLimit_t *self);
};

/* 构造函数：装载编译期阈值并绑定方法，初始无越限 */
void MeterLimit_Init(MeterLimit_t *limit);

#endif /* __METER_LIMIT_H */
