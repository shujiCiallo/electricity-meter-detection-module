/**
  ******************************************************************************
  * @file    meter_ui.h
  * @brief   电表 OLED 界面显示模块（从 smart_meter.c 拆出的页面渲染层）
  *          页面0: 电压/电流/功率（电表真实数据）
  *          页面1: 功率因素/频率/电量（电表真实数据）
  *          页面2: 开关/状态/数据（报警页，开关行带拨动开关）
  *          页面3: 个人信息页（郑锦康 / Ciallo，反色）
  ******************************************************************************/
#ifndef __METER_UI_H
#define __METER_UI_H

#include "meter_rx.h"
#include <stdint.h>

/* 1: LVGL 8.3 单色 1bpp 界面（meter_ui_lvgl.c）；0: 原自绘 OLED 界面（meter_ui.c） */
#ifndef METER_UI_USE_LVGL
#define METER_UI_USE_LVGL      1
#endif

#define METER_UI_PAGE_MAX      4U   /* 显示页面总数 */
#define METER_UI_PAGE_ALARM    2U   /* 报警页索引 */
#define METER_UI_PAGE_INFO     3U   /* 个人信息页索引 */

typedef struct _MeterUi MeterUi_t;

/* OLED 页面对象：持有当前页索引与 OLED 检测结果 */
struct _MeterUi
{
    uint8_t PageIndex;      /* 当前页面索引 0..METER_UI_PAGE_MAX-1 */
    uint8_t OledOk;         /* 1=检测到 OLED，0=未检测到 */

    /* 方法（由 MeterUi_Init 绑定） */
    void    (*Init)(MeterUi_t *self);
    void    (*Show)(MeterUi_t *self, const MeterData_t *data,
                    uint8_t dataValid, uint8_t alarmActive);
    void    (*Poll)(MeterUi_t *self);       /* 主循环调用：推进挂起的 OLED 刷新 */
    void    (*ChangePage)(MeterUi_t *self, int8_t delta, const MeterData_t *data,
                          uint8_t dataValid, uint8_t alarmActive);
    void    (*SetPage)(MeterUi_t *self, uint8_t page, const MeterData_t *data,
                       uint8_t dataValid, uint8_t alarmActive);
    uint8_t (*GetPage)(const MeterUi_t *self);
};

/* 构造函数：绑定方法并检测/初始化 OLED，默认第 0 页 */
void MeterUi_Init(MeterUi_t *ui);

#endif /* __METER_UI_H */
