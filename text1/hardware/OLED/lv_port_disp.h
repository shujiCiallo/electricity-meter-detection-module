/**
  ******************************************************************************
  * @file    lv_port_disp.h
  * @brief   LVGL 1bpp 显示移植层（SSD1306 128x64 -> OLED 显存 -> I2C2 DMA）
  ******************************************************************************
  */
#ifndef __LV_PORT_DISP_H
#define __LV_PORT_DISP_H

#include "lvgl.h"

/* 性能观测：DWT 周期计数（72MHz 下 cycles / 72 = us） */
extern volatile uint32_t g_lvgl_handler_last_cycles;   /* 最近一次 lv_timer_handler 耗时 */
extern volatile uint32_t g_lvgl_handler_max_cycles;    /* lv_timer_handler 历史最大耗时 */
extern volatile uint32_t g_lvgl_flush_last_cycles;     /* 最近一次 flush_cb 耗时 */
extern volatile uint32_t g_lvgl_flush_max_cycles;      /* flush_cb 历史最大耗时 */

/* 初始化 LVGL 与显示驱动（需在 OLED_Init 之后调用） */
void LvPortDisp_Init(void);

/* 主循环调用：处理 LVGL 定时器/刷新（含页面渲染） */
void LvPortDisp_Handler(void);

/* 返回 LVGL 是否已初始化 */
uint8_t LvPortDisp_IsReady(void);

#endif /* __LV_PORT_DISP_H */
