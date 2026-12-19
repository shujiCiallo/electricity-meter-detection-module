/**
  ******************************************************************************
  * @file    ui_styles.h
  * @brief   UI 全局样式（参考 lvgl_watch 的 style/app_styles）
  *          统一提供基础屏幕样式与基础文字样式，界面模块优先复用，
  *          不要各自重复初始化同类样式。
  ******************************************************************************
  */
#ifndef __UI_STYLES_H
#define __UI_STYLES_H

#include "lvgl.h"

/* 全局共享样式：由 UiStyles_Init() 初始化一次 */
extern lv_style_t ui_style_screen;   /* 屏幕根对象：黑底、无内边距/边框，默认文字样式 */
extern lv_style_t ui_style_text;     /* 文本标签：白字、lv_font_cn16、紧凑行距 */

/* 初始化全局样式（Ui_Init 内部调用，也可单独调用） */
void UiStyles_Init(void);

#endif /* __UI_STYLES_H */
