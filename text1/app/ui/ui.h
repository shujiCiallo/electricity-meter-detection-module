/**
  ******************************************************************************
  * @file    ui.h
  * @brief   UI 基础层入口（参考 lvgl_watch 的 ui/ui.h）
  *          仅负责全局样式与导航栈的基础初始化；具体屏幕/控件显示
  *          由各屏幕模块自行创建。
  *          初始化顺序：OLED_Init -> LvPortDisp_Init(含 lv_init) -> Ui_Init
  ******************************************************************************
  */
#ifndef __UI_H
#define __UI_H

#include "lvgl.h"

/* 初始化 UI 基础层：全局样式 + 导航栈，并为当前活动屏幕套基础样式 */
void Ui_Init(void);

/* 创建一个带基础样式的全屏页面（lv_obj_create(NULL) + ui_style_screen）。
 * 用于 UiNavigator_Push 的详情页；主页面可直接使用 lv_scr_act()。 */
lv_obj_t *Ui_ScreenCreate(void);

#endif /* __UI_H */
