/**
  ******************************************************************************
  * @file    ui_navigator.h
  * @brief   屏幕导航控制器（参考 lvgl_watch 的 navigation/screen_navigator）
  *          统一管理全屏页面的进入/返回：push 压入并显示新屏幕，
  *          pop 销毁当前屏幕并恢复上一层；详情页进入创建、返回销毁。
  *          按键/业务层只调用这两个入口，不要在界面中直接 lv_scr_load。
  ******************************************************************************
  */
#ifndef __UI_NAVIGATOR_H
#define __UI_NAVIGATOR_H

#include "lvgl.h"

/* 初始化导航栈（Ui_Init 内部调用） */
void UiNavigator_Init(void);

/* 压入一个全屏页面（由调用者创建，如 Ui_ScreenCreate()）并显示
 * 成功返回 1，栈满/参数无效返回 0 */
uint8_t UiNavigator_Push(lv_obj_t *page);

/* 销毁当前页面并返回上一层；栈空返回 0 */
uint8_t UiNavigator_Pop(void);

/* 当前导航栈深度 */
uint8_t UiNavigator_Depth(void);

#endif /* __UI_NAVIGATOR_H */
