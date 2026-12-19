/**
  ******************************************************************************
  * @file    ui_navigator.c
  * @brief   屏幕导航控制器实现
  ******************************************************************************
  */
#include "ui_navigator.h"

#define UI_NAV_STACK_MAX   8U   /* 最大页面嵌套深度 */

typedef struct
{
    lv_obj_t *stack[UI_NAV_STACK_MAX];  /* 被覆盖的屏幕栈顶=当前页的上一层 */
    uint8_t   depth;                    /* 已压栈数量 */
} UiNav_t;

static UiNav_t s_nav;

void UiNavigator_Init(void)
{
    s_nav.depth = 0U;
}

uint8_t UiNavigator_Push(lv_obj_t *page)
{
    lv_obj_t *cur;

    if (page == NULL || s_nav.depth >= UI_NAV_STACK_MAX)
    {
        return 0U;
    }

    cur = lv_scr_act();
    if (cur == page)
    {
        return 0U;
    }

    s_nav.stack[s_nav.depth++] = cur;
    lv_obj_add_flag(cur, LV_OBJ_FLAG_HIDDEN);
    lv_scr_load(page);

    return 1U;
}

uint8_t UiNavigator_Pop(void)
{
    lv_obj_t *page;
    lv_obj_t *prev;

    if (s_nav.depth == 0U)
    {
        return 0U;
    }

    page = lv_scr_act();
    prev = s_nav.stack[--s_nav.depth];

    lv_obj_clear_flag(prev, LV_OBJ_FLAG_HIDDEN);
    lv_scr_load(prev);
    lv_obj_del(page);               /* 详情页返回即销毁，避免对象只增不减 */

    return 1U;
}

uint8_t UiNavigator_Depth(void)
{
    return s_nav.depth;
}
