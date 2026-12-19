/**
  ******************************************************************************
  * @file    ui_styles.c
  * @brief   UI 全局样式实现
  ******************************************************************************
  */
#include "ui_styles.h"
#include "ui_colors.h"

lv_style_t ui_style_screen;
lv_style_t ui_style_text;

/**
  * @brief  初始化全局样式（幂等：只初始化一次即可）
  */
void UiStyles_Init(void)
{
    /* 屏幕基础样式：黑底铺满、无内边距/边框、默认白色 cn16 文字 */
    lv_style_init(&ui_style_screen);
    lv_style_set_bg_color(&ui_style_screen, UI_COLOR_BACKGROUND);
    lv_style_set_bg_opa(&ui_style_screen, LV_OPA_COVER);
    lv_style_set_pad_all(&ui_style_screen, 0);
    lv_style_set_border_width(&ui_style_screen, 0);
    lv_style_set_text_color(&ui_style_screen, UI_COLOR_TEXT_PRIMARY);
    lv_style_set_text_font(&ui_style_screen, &lv_font_cn16);
    lv_style_set_text_line_space(&ui_style_screen, -1);

    /* 文本基础样式：自定义标签可直接 lv_obj_add_style(label, &ui_style_text, 0) */
    lv_style_init(&ui_style_text);
    lv_style_set_text_color(&ui_style_text, UI_COLOR_TEXT_PRIMARY);
    lv_style_set_text_font(&ui_style_text, &lv_font_cn16);
    lv_style_set_text_line_space(&ui_style_text, -1);
    lv_style_set_pad_all(&ui_style_text, 0);
}
