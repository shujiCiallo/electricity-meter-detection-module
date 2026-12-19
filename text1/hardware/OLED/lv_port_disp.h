/**
  ******************************************************************************
  * @file    lv_port_disp.h
  * @brief   LVGL 1bpp 显示移植层（SSD1306 128x64 -> OLED 显存 -> I2C2 DMA）
  ******************************************************************************
  */
#ifndef __LV_PORT_DISP_H
#define __LV_PORT_DISP_H

#include "lvgl.h"

/* 初始化 LVGL 与显示驱动（需在 OLED_Init 之后调用） */
void LvPortDisp_Init(void);

/* 主循环调用：运行 LVGL 定时器/刷新（非阻塞） */
void LvPortDisp_Handler(void);

/* 返回 LVGL 是否已初始化 */
uint8_t LvPortDisp_IsReady(void);

#endif /* __LV_PORT_DISP_H */
