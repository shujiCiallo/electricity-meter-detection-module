/**
  ******************************************************************************
  * @file    ui_colors.h
  * @brief   UI 基础配色（单色 1bpp OLED：仅黑/白两种像素状态）
  *          参考 lvgl_watch 的 style/app_colors.h，按单色屏映射颜色语义；
  *          后续所有界面统一从这里取色，避免在屏幕代码中硬编码颜色。
  ******************************************************************************
  */
#ifndef __UI_COLORS_H
#define __UI_COLORS_H

#include "lvgl.h"

#define UI_COLOR_BACKGROUND      lv_color_black()   /* 屏幕/控件底色 */
#define UI_COLOR_SURFACE         lv_color_black()   /* 卡片/面板底色 */
#define UI_COLOR_TEXT_PRIMARY    lv_color_white()   /* 主要文字/图案 */
#define UI_COLOR_TEXT_SECONDARY  lv_color_white()   /* 次要文字 */
#define UI_COLOR_PRIMARY         lv_color_white()   /* 主强调色 */
#define UI_COLOR_ERROR           lv_color_white()   /* 错误/报警强调 */
#define UI_COLOR_SUCCESS         lv_color_white()   /* 正常/成功强调 */

#endif /* __UI_COLORS_H */
