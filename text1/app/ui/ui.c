/**
  ******************************************************************************
  * @file    ui.c
  * @brief   UI 基础层入口实现
  ******************************************************************************
  */
#include "ui.h"
#include "ui_styles.h"
#include "ui_navigator.h"

/* 给屏幕对象应用基础样式并关闭滚动 */
static void Ui_ScreenApplyBase(lv_obj_t *scr)
{
    if (scr == NULL)
    {
        return;
    }
    lv_obj_add_style(scr, &ui_style_screen, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
}

void Ui_Init(void)
{
    UiStyles_Init();
    UiNavigator_Init();

    /* 默认活动屏幕由 LVGL 创建，这里为它套上基础样式 */
    Ui_ScreenApplyBase(lv_scr_act());
}

lv_obj_t *Ui_ScreenCreate(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);

    Ui_ScreenApplyBase(scr);
    return scr;
}
