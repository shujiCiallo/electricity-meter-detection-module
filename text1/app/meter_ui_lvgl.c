/**
  ******************************************************************************
  * @file    meter_ui_lvgl.c
  * @brief   电表 OLED 界面显示模块（LVGL 8.3 单色 1bpp）
  *          与 meter_ui.c 提供相同的 MeterUi_t 接口，通过 meter_ui.h 中
  *          METER_UI_USE_LVGL 切换。
  *          - 4 个页面对象（Ui_ScreenCreate 创建）：
  *            顶栏：左侧“智能电表”反色块，右侧 4 个方块指示当前页面；
  *            数据页下面三行：前缀反色块 + “:数字 单位”数值标签（半角冒号）
  *          - 第 0 页：电压 / 电流 / 功率
  *          - 第 1 页：功率因素 / 频率 / 电量
  *          - 第 2 页：开关 / 状态 / 数据（报警页，开关行最右为滑动拨动开关）
  *          - 第 3 页：个人信息页，反色显示“郑锦康”和“Ciallo”
  *          - 开机启动画面：中间闪电 logo，下方进度条，约 1.7s 后切回当前页
  *          - 按键翻页：ChangePage 向当前 page 对象发送自定义 LVGL 事件
  *            （PAGE_NEXT/PAGE_PREV），由各 page 注册的事件回调切换页面
  *          提示：源码为 GBK，中文以 UTF-8 的 \x 转义写入；
  *          显示小数用整数拆分 + %u/%02u，禁止 %f（newlib-nano 无浮点格式化）。
  ******************************************************************************
  */
#include "meter_ui.h"

#if METER_UI_USE_LVGL

#include "lv_port_disp.h"
#include "OLED.h"
#include "main.h"
#include "ui.h"
#include "ui_styles.h"
#include <stdio.h>
#include <string.h>

/* 启动画面闪电 logo（app/font/lv_img_lightning.c，24x28 1bpp） */
LV_IMG_DECLARE(lv_img_lightning);

/* 中文 UTF-8 字节（\x 转义，不受 GBK 执行字符集影响） */
#define TXT_TITLE    "\xE6\x99\xBA\xE8\x83\xBD\xE7\x94\xB5\xE8\xA1\xA8"
#define TXT_VOLTAGE  "\xE7\x94\xB5\xE5\x8E\x8B"
#define TXT_CURRENT  "\xE7\x94\xB5\xE6\xB5\x81"
#define TXT_POWER    "\xE5\x8A\x9F\xE7\x8E\x87"
#define TXT_PF       "\xE5\x8A\x9F\xE7\x8E\x87\xE5\x9B\xA0\xE7\xB4\xA0"
#define TXT_FREQ     "\xE9\xA2\x91\xE7\x8E\x87"
#define TXT_ENERGY   "\xE7\x94\xB5\xE9\x87\x8F"
#define TXT_SWITCH   "\xE5\xBC\x80\xE5\x85\xB3"
#define TXT_STATUS   "\xE7\x8A\xB6\xE6\x80\x81"
#define TXT_DATA     "\xE6\x95\xB0\xE6\x8D\xAE"
#define TXT_ALARM    "\xE6\x8A\xA5\xE8\xAD\xA6"
#define TXT_NORMAL   "\xE6\xAD\xA3\xE5\xB8\xB8"
#define TXT_VALID    "\xE6\x9C\x89\xE6\x95\x88"
#define TXT_INVALID  "\xE6\x97\xA0\xE6\x95\x88"
#define TXT_COLON    ":"                          /* 半角冒号，比全角少占 8px */
#define TXT_INFO_NAME  "\xE9\x83\x91\xE9\x94\xA6\xE5\xBA\xB7"   /* 郑锦康 */
#define TXT_INFO_ALIAS "Ciallo"

/* 页面布局参数（OLED 128x64，16px 字体每行 16px） */
#define PAGE_ROW_COUNT       3U
#define PAGE_ROW_Y(row)      ((lv_coord_t)(((row) + 1U) * 16))
#define PAGE_DOT_SIZE        8
#define PAGE_DOT_GAP         4
#define PAGE_DOT_Y           4
#define PAGE_PAD_X           2
#define PAGE_VALUE_GAP       1
#define PAGE_CN_W            16    /* 16px 字体中文/全角字符宽度 */
#define PAGE_SW_W            36    /* 开关拨动控件宽度 */
#define PAGE_SW_H            16    /* 开关拨动控件高度：与一行文字齐平 */
#define PAGE_INFO_X          39    /* 个人信息反色块 x：两行同宽 50px 居中 */

/* 开机启动画面参数：闪电 logo 居中，下方 96x8 进度条 */
#define BOOT_LOGO_W          24
#define BOOT_LOGO_H          28
#define BOOT_LOGO_X          52    /* (128 - 24) / 2 */
#define BOOT_LOGO_Y          8
#define BOOT_BAR_X           16    /* (128 - 96) / 2 */
#define BOOT_BAR_Y           48
#define BOOT_BAR_W           96
#define BOOT_BAR_H           8
#define BOOT_BAR_INNER_W     94    /* 96 - 2*1px 边框 */
#define BOOT_BAR_INNER_H     6     /* 8 - 2*1px 边框 */
#define BOOT_TIME_MS         1500U /* 0~100% 用时 */
#define BOOT_HOLD_MS         200U  /* 100% 停留时间 */

/* 每页三行的前缀文字（反色块内容） */
static const char *const s_prefix[METER_UI_PAGE_MAX][PAGE_ROW_COUNT] =
{
    { TXT_VOLTAGE, TXT_CURRENT, TXT_POWER  },   /* 页 0：电参数一 */
    { TXT_PF,      TXT_FREQ,    TXT_ENERGY },   /* 页 1：电参数二 */
    { TXT_SWITCH,  TXT_STATUS,  TXT_DATA   },   /* 页 2：状态/报警页 */
    { NULL,        NULL,        NULL       },   /* 页 3：个人信息页（无数据行） */
};

/* 页面对象：1 个全屏 page + 顶栏 4 行标签 + 4 个页面方块 */
typedef struct
{
    lv_obj_t *scr;                     /* 页面对象（全屏 screen） */
    lv_obj_t *title;                   /* 顶栏左侧“智能电表”反色标签 */
    lv_obj_t *dots[METER_UI_PAGE_MAX]; /* 顶栏右侧 4 个页面指示方块 */
    lv_obj_t *rowName[PAGE_ROW_COUNT]; /* 三行前缀标签（反色） */
    lv_obj_t *rowValue[PAGE_ROW_COUNT];/* 三行数值标签（“:数字 单位”） */
    lv_obj_t *switchSw;                /* 页 2“开关”行最右拨动开关 */
    int8_t    swShown;                 /* 开关已显示状态缓存（-1 未同步） */
} MeterUiPage_t;

static MeterUiPage_t s_pages[METER_UI_PAGE_MAX];
static lv_style_t    s_style_inv;      /* 反色块样式：白底黑字 */
static uint8_t       s_lvglReady = 0U;

/* 开机启动画面状态 */
static lv_obj_t     *s_splash = NULL;        /* 启动画面 screen */
static lv_obj_t     *s_splashBarFill = NULL; /* 进度条白色填充块 */
static uint8_t       s_booting = 0U;         /* 1=启动画面显示中 */
static uint32_t      s_bootStart = 0U;       /* 启动开始 tick(ms) */
static int16_t       s_bootShownPct = -1;    /* 已显示进度百分比缓存 */

/* 自定义 LVGL 事件码：按键翻页事件（Init 中注册） */
static lv_event_code_t s_evPageNext = _LV_EVENT_LAST;
static lv_event_code_t s_evPagePrev = _LV_EVENT_LAST;

/* 最近一次显示请求缓存：事件回调里切换页面时重新调用 Show 用 */
static const MeterData_t *s_lastData  = NULL;
static uint8_t            s_lastValid = 0U;
static uint8_t            s_lastAlarm = 0U;

/* 记录最近一次显示请求（供翻页事件回调使用） */
static void MeterUi_CacheState(const MeterData_t *data,
                               uint8_t dataValid, uint8_t alarmActive)
{
    s_lastData  = data;
    s_lastValid = dataValid;
    s_lastAlarm = alarmActive;
}

/* 计算循环翻页后的页号：delta=+1 下一页 / -1 上一页，越界回绕 */
static uint8_t MeterUi_WrapPage(uint8_t page, int8_t delta)
{
    int16_t next = (int16_t)page + delta;

    if (next >= (int16_t)METER_UI_PAGE_MAX)
    {
        next = 0;
    }
    else if (next < 0)
    {
        next = (int16_t)(METER_UI_PAGE_MAX - 1U);
    }
    return (uint8_t)next;
}

/*
 * page 对象事件回调：收到按键翻页事件后切换页面
 * 事件由 MeterUi_ChangePage 用 lv_event_send 发到当前活动 page。
 */
static void MeterPage_EventCb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    MeterUi_t *ui = (MeterUi_t *)lv_event_get_user_data(e);
    int8_t delta;

    if (ui == NULL)
    {
        return;
    }

    if (code == s_evPageNext)
    {
        delta = 1;
    }
    else if (code == s_evPagePrev)
    {
        delta = -1;
    }
    else
    {
        return;
    }

    ui->SetPage(ui, MeterUi_WrapPage(ui->PageIndex, delta),
                s_lastData, s_lastValid, s_lastAlarm);
}

/* 初始化反色块样式：白色背景 + 黑色文字 + 1px 左右留白 */
static void MeterUi_InitStyles(void)
{
    lv_style_init(&s_style_inv);
    lv_style_set_radius(&s_style_inv, 0);
    lv_style_set_bg_color(&s_style_inv, lv_color_white());
    lv_style_set_bg_opa(&s_style_inv, LV_OPA_COVER);
    lv_style_set_text_color(&s_style_inv, lv_color_black());
    lv_style_set_text_font(&s_style_inv, &lv_font_cn16);
    lv_style_set_pad_left(&s_style_inv, 1);
    lv_style_set_pad_right(&s_style_inv, 1);
    lv_style_set_pad_top(&s_style_inv, 0);
    lv_style_set_pad_bottom(&s_style_inv, 0);
}

/* 创建反色标签（白底黑字），用于顶栏标题与每行前缀 */
static lv_obj_t *MeterPage_CreateInvLabel(lv_obj_t *parent, const char *text,
                                          lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *label = lv_label_create(parent);

    if (label == NULL)
    {
        return NULL;
    }
    lv_obj_add_style(label, &s_style_inv, 0);
    lv_label_set_text(label, text);
    lv_obj_set_pos(label, x, y);
    return label;
}

/* 创建数值标签（黑底白字），初值空字符串，显示数据时再填 */
static lv_obj_t *MeterPage_CreateValueLabel(lv_obj_t *parent,
                                            lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *label = lv_label_create(parent);

    if (label == NULL)
    {
        return NULL;
    }
    lv_obj_add_style(label, &ui_style_text, 0);
    lv_label_set_text(label, "");
    lv_obj_set_pos(label, x, y);
    return label;
}

/* 创建页面指示方块：当前页实心白色，其余黑底白框 */
static lv_obj_t *MeterPage_CreateDot(lv_obj_t *parent,
                                     uint8_t dotIdx, uint8_t curIdx)
{
    lv_obj_t *dot = lv_obj_create(parent);
    lv_coord_t x;

    if (dot == NULL)
    {
        return NULL;
    }

    /* 右侧对齐：三个方块间距 4px，右边缘留 2px */
    x = (lv_coord_t)(128 - PAGE_PAD_X - PAGE_DOT_SIZE -
                     (METER_UI_PAGE_MAX - 1U - dotIdx) * (PAGE_DOT_SIZE + PAGE_DOT_GAP));

    lv_obj_set_size(dot, PAGE_DOT_SIZE, PAGE_DOT_SIZE);
    lv_obj_set_pos(dot, x, PAGE_DOT_Y);
    lv_obj_set_style_radius(dot, 0, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dot, (dotIdx == curIdx) ? lv_color_white() : lv_color_black(), 0);
    lv_obj_set_style_border_width(dot, 1, 0);
    lv_obj_set_style_border_color(dot, lv_color_white(), 0);
    lv_obj_set_style_border_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    return dot;
}

/* 创建开机启动画面：中间闪电 logo，下方进度条（外框 + 白色填充） */
static void MeterUi_CreateSplash(void)
{
    lv_obj_t *logo;
    lv_obj_t *bar;
    lv_obj_t *fill;

    s_splash = Ui_ScreenCreate();
    if (s_splash == NULL)
    {
        return;
    }

    logo = lv_img_create(s_splash);
    if (logo != NULL)
    {
        lv_img_set_src(logo, &lv_img_lightning);
        lv_obj_set_pos(logo, BOOT_LOGO_X, BOOT_LOGO_Y);
    }

    /* 进度条外框：黑底 + 1px 白框，位于闪电 logo 下方 */
    bar = lv_obj_create(s_splash);
    if (bar == NULL)
    {
        return;
    }
    lv_obj_set_size(bar, BOOT_BAR_W, BOOT_BAR_H);
    lv_obj_set_pos(bar, BOOT_BAR_X, BOOT_BAR_Y);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_color(bar, lv_color_white(), 0);
    lv_obj_set_style_border_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    /* 进度填充：白色实心块，随进度从左向右变宽 */
    fill = lv_obj_create(s_splash);
    if (fill == NULL)
    {
        return;
    }
    lv_obj_set_size(fill, 0, BOOT_BAR_INNER_H);
    lv_obj_set_pos(fill, (lv_coord_t)(BOOT_BAR_X + 1), (lv_coord_t)(BOOT_BAR_Y + 1));
    lv_obj_set_style_radius(fill, 0, 0);
    lv_obj_set_style_bg_color(fill, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(fill, 0, 0);
    lv_obj_set_style_pad_all(fill, 0, 0);
    lv_obj_clear_flag(fill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(fill, LV_OBJ_FLAG_HIDDEN);

    s_splashBarFill = fill;
    s_bootShownPct = -1;
}

/* 创建第 2 页“开关”行最右侧滑动拨动开关（36x16px，与一行文字齐高） */
static void MeterPage_CreateSwitchSw(MeterUiPage_t *pg)
{
    lv_obj_t *sw;

    if (pg == NULL || pg->scr == NULL)
    {
        return;
    }

    sw = lv_switch_create(pg->scr);
    if (sw == NULL)
    {
        return;
    }
    lv_obj_set_size(sw, PAGE_SW_W, PAGE_SW_H);
    lv_obj_set_pos(sw, (lv_coord_t)(128 - PAGE_PAD_X - PAGE_SW_W), PAGE_ROW_Y(0));
    lv_obj_clear_flag(sw, LV_OBJ_FLAG_SCROLLABLE);

    /* 轨道：黑底 + 1px 白框 */
    lv_obj_set_style_radius(sw, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(sw, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(sw, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(sw, 1, LV_PART_MAIN);

    /* 轨道内部：分闸黑底，合闸白底反色 */
    lv_obj_set_style_radius(sw, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, lv_color_black(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, lv_color_white(),
                              LV_PART_INDICATOR | LV_STATE_CHECKED);

    /* 拨块：分闸白块在左，合闸黑块滑到右 */
    lv_obj_set_style_radius(sw, 0, LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, lv_color_black(),
                              LV_PART_KNOB | LV_STATE_CHECKED);
    lv_obj_set_style_pad_all(sw, 0, LV_PART_KNOB);

    pg->switchSw = sw;
    pg->swShown = -1;
}

/* 创建第 3 页个人信息：两行反色块（郑锦康 / Ciallo），居中显示 */
static void MeterPage_CreateInfo(MeterUiPage_t *pg)
{
    if (pg == NULL || pg->scr == NULL)
    {
        return;
    }
    (void)MeterPage_CreateInvLabel(pg->scr, TXT_INFO_NAME, PAGE_INFO_X, PAGE_ROW_Y(0));
    (void)MeterPage_CreateInvLabel(pg->scr, TXT_INFO_ALIAS, PAGE_INFO_X, PAGE_ROW_Y(1));
}

/* 创建一个 page 对象：顶栏 + 三行数据标签，并注册按键翻页事件 */
static void MeterPage_Create(MeterUiPage_t *pg, MeterUi_t *ui, uint8_t pageIdx)
{
    uint8_t i;
    uint8_t row;

    if (pg == NULL)
    {
        return;
    }
    memset(pg, 0, sizeof(*pg));

    pg->scr = Ui_ScreenCreate();
    if (pg->scr == NULL)
    {
        return;
    }

    /* 注册按键翻页事件：由本页事件回调执行换页 */
    lv_obj_add_event_cb(pg->scr, MeterPage_EventCb, s_evPageNext, ui);
    lv_obj_add_event_cb(pg->scr, MeterPage_EventCb, s_evPagePrev, ui);

    /* 顶栏左侧固定“智能电表”反色块 */
    pg->title = MeterPage_CreateInvLabel(pg->scr, TXT_TITLE, PAGE_PAD_X, 0);

    /* 顶栏右侧三个页面方块，本页对应方块为实心 */
    for (i = 0U; i < METER_UI_PAGE_MAX; i++)
    {
        pg->dots[i] = MeterPage_CreateDot(pg->scr, i, pageIdx);
    }

    /* 第 3 页为个人信息页：只显示两行反色文字 */
    if (pageIdx == METER_UI_PAGE_INFO)
    {
        MeterPage_CreateInfo(pg);
        return;
    }

    /* 下面三行：反色前缀 + 数值标签 */
    for (row = 0U; row < PAGE_ROW_COUNT; row++)
    {
        const char *name = s_prefix[pageIdx][row];
        uint8_t nchars = (uint8_t)(strlen(name) / 3U);   /* UTF-8 汉字 3 字节 */
        lv_coord_t y = PAGE_ROW_Y(row);
        lv_coord_t valueX = (lv_coord_t)(PAGE_PAD_X + nchars * PAGE_CN_W + 2 + PAGE_VALUE_GAP);

        pg->rowName[row]  = MeterPage_CreateInvLabel(pg->scr, name, PAGE_PAD_X, y);
        pg->rowValue[row] = MeterPage_CreateValueLabel(pg->scr, valueX, y);
    }

    /* 第 2 页“开关”行最右侧创建滑动拨动开关 */
    if (pageIdx == METER_UI_PAGE_ALARM)
    {
        MeterPage_CreateSwitchSw(pg);
    }
}

static uint8_t MeterUi_LedGOn(void);   /* 读取合闸绿灯 LED_G 状态（1=亮/合闸） */

/* 生成某页某行的数值文本（以半角冒号开头，格式“:数字 单位”） */
static void MeterPage_FormatValue(uint8_t page, uint8_t row,
                                  const MeterData_t *data,
                                  uint8_t dataValid, uint8_t alarmActive,
                                  char *buf, size_t size)
{
    uint8_t valid = (dataValid && data != NULL) ? 1U : 0U;

    if (buf == NULL || size == 0U)
    {
        return;
    }
    buf[0] = '\0';

    switch (page)
    {
    case 0U:
        if (row == 0U)             /* 电压 x10 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "---.- V");
            }
            else
            {
                uint32_t v = (uint32_t)(data->Voltage * 10.0f + 0.5f);
                snprintf(buf, size, TXT_COLON "%u.%u V",
                         (unsigned)(v / 10U), (unsigned)(v % 10U));
            }
        }
        else if (row == 1U)        /* 电流 x100 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "--.-- A");
            }
            else
            {
                uint32_t c = (uint32_t)(data->Current * 100.0f + 0.5f);
                snprintf(buf, size, TXT_COLON "%u.%02u A",
                         (unsigned)(c / 100U), (unsigned)(c % 100U));
            }
        }
        else                       /* 功率 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "---- W");
            }
            else
            {
                uint32_t p = (uint32_t)(data->Power + 0.5f);
                snprintf(buf, size, TXT_COLON "%u W", (unsigned)p);
            }
        }
        break;

    case 1U:
        if (row == 0U)             /* 功率因素 x100 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "---");
            }
            else
            {
                uint32_t pf = (uint32_t)(data->PowerFactor * 100.0f + 0.5f);
                snprintf(buf, size, TXT_COLON "%u.%02u",
                         (unsigned)(pf / 100U), (unsigned)(pf % 100U));
            }
        }
        else if (row == 1U)        /* 频率 x100 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "--.-- Hz");
            }
            else
            {
                uint32_t f = (uint32_t)(data->Frequency * 100.0f + 0.5f);
                snprintf(buf, size, TXT_COLON "%u.%02u Hz",
                         (unsigned)(f / 100U), (unsigned)(f % 100U));
            }
        }
        else                       /* 电量 x100 */
        {
            if (!valid)
            {
                snprintf(buf, size, TXT_COLON "--.-- kWh");
            }
            else
            {
                uint32_t e = (uint32_t)(data->Energy * 100.0f + 0.5f);
                snprintf(buf, size, TXT_COLON "%u.%02u kWh",
                         (unsigned)(e / 100U), (unsigned)(e % 100U));
            }
        }
        break;

    case 2U:
        if (row == 0U)             /* 开关状态：跟随合闸指示绿灯（亮=ON，灭=OFF） */
        {
            uint8_t sw = MeterUi_LedGOn();
            snprintf(buf, size, TXT_COLON "%s", sw ? "ON" : "OFF");
        }
        else if (row == 1U)        /* 报警状态 */
        {
            snprintf(buf, size, TXT_COLON "%s", alarmActive ? TXT_ALARM : TXT_NORMAL);
        }
        else                       /* 数据有效性 */
        {
            snprintf(buf, size, TXT_COLON "%s", valid ? TXT_VALID : TXT_INVALID);
        }
        break;

    default:
        break;
    }
}

/* 更新一个数值标签，内容变化返回 1（避免无变化时重绘） */
static uint8_t MeterPage_SetValue(MeterUiPage_t *pg, uint8_t row, const char *text)
{
    lv_obj_t *label = pg->rowValue[row];
    const char *cur;

    if (label == NULL || text == NULL)
    {
        return 0U;
    }
    cur = lv_label_get_text(label);
    if (cur != NULL && strcmp(cur, text) == 0)
    {
        return 0U;
    }
    lv_label_set_text(label, text);
    return 1U;
}

/* 读取合闸指示绿灯状态：LED_G 低电平点亮，亮=合闸(1)、灭=分闸(0) */
static uint8_t MeterUi_LedGOn(void)
{
    return (HAL_GPIO_ReadPin(LED_G_GPIO_Port, LED_G_Pin) == GPIO_PIN_RESET) ? 1U : 0U;
}

/* 按合闸指示绿灯同步拨动开关：亮 CHECKED（拨块右移），灭回左 */
static uint8_t MeterPage_SetSwitchSw(MeterUiPage_t *pg)
{
    int8_t state;

    if (pg == NULL || pg->switchSw == NULL)
    {
        return 0U;
    }

    state = (MeterUi_LedGOn() != 0U) ? 1 : 0;
    if (state == pg->swShown)
    {
        return 0U;
    }
    pg->swShown = state;

    if (state != 0)
    {
        lv_obj_add_state(pg->switchSw, LV_STATE_CHECKED);
    }
    else
    {
        lv_obj_clear_state(pg->switchSw, LV_STATE_CHECKED);
    }
    return 1U;
}

static void MeterUi_Show_Impl(MeterUi_t *self, const MeterData_t *data,
                              uint8_t dataValid, uint8_t alarmActive)
{
    MeterUiPage_t *pg;
    uint8_t page;
    uint8_t row;
    uint8_t changed = 0U;
    char buf[40];

    MeterUi_CacheState(data, dataValid, alarmActive);

    if (!self->OledOk || s_lvglReady == 0U)
    {
        return;
    }

    if (s_booting != 0U)
    {
        return;                       /* 启动画面显示中：只缓存状态，不切页 */
    }

    page = self->PageIndex;
    if (page >= METER_UI_PAGE_MAX)
    {
        return;
    }
    pg = &s_pages[page];
    if (pg->scr == NULL)
    {
        return;
    }

    /* 更新本页三行数值（个人信息页无数据行） */
    if (page != METER_UI_PAGE_INFO)
    {
        for (row = 0U; row < PAGE_ROW_COUNT; row++)
        {
            MeterPage_FormatValue(page, row, data, dataValid, alarmActive, buf, sizeof(buf));
            if (MeterPage_SetValue(pg, row, buf))
            {
                changed = 1U;
            }
        }
    }

    /* 第 2 页：同步“开关”行最右侧拨动开关状态（跟随合闸指示绿灯） */
    if (page == METER_UI_PAGE_ALARM)
    {
        if (MeterPage_SetSwitchSw(pg))
        {
            changed = 1U;
        }
    }

    /* 切换到对应 page 对象 */
    if (lv_scr_act() != pg->scr)
    {
        lv_scr_load(pg->scr);
        changed = 1U;
    }

    if (changed)
    {
        lv_refr_now(NULL);             /* 立即渲染并经 DMA 刷新 */
    }
}

static void MeterUi_ChangePage_Impl(MeterUi_t *self, int8_t delta,
                                    const MeterData_t *data,
                                    uint8_t dataValid, uint8_t alarmActive)
{
    int8_t remain;
    lv_event_code_t code;

    if (self == NULL || delta == 0)
    {
        return;
    }

    MeterUi_CacheState(data, dataValid, alarmActive);

    if (!self->OledOk || s_lvglReady == 0U || lv_scr_act() == NULL)
    {
        /* OLED/LVGL 未就绪：仅更新页号 */
        self->PageIndex = MeterUi_WrapPage(self->PageIndex, delta);
        return;
    }

    if (s_booting != 0U)
    {
        /* 启动画面期间：只更新页号，启动完成后显示该页 */
        int8_t step = (delta > 0) ? 1 : -1;
        int16_t n = (delta > 0) ? (int16_t)delta : (int16_t)(-delta);

        while (n > 0)
        {
            self->PageIndex = MeterUi_WrapPage(self->PageIndex, step);
            n--;
        }
        return;
    }

    /* 按键翻页：向当前活动 page 对象发送 LVGL 事件，由其事件回调切页 */
    code = (delta > 0) ? s_evPageNext : s_evPagePrev;
    remain = (delta > 0) ? delta : (int8_t)(-delta);
    while (remain > 0)
    {
        lv_event_send(lv_scr_act(), code, NULL);
        remain--;
    }
}

static void MeterUi_SetPage_Impl(MeterUi_t *self, uint8_t page,
                                 const MeterData_t *data,
                                 uint8_t dataValid, uint8_t alarmActive)
{
    if (page >= METER_UI_PAGE_MAX)
    {
        return;
    }

    self->PageIndex = page;
    self->Show(self, data, dataValid, alarmActive);
}

static uint8_t MeterUi_GetPage_Impl(const MeterUi_t *self)
{
    return self->PageIndex;
}

/* 推进开机启动进度：按 lv_tick 计算百分比，完成后切到当前数据页 */
static void MeterUi_BootPoll(MeterUi_t *self)
{
    uint32_t elapsed;
    uint8_t pct;
    lv_coord_t w;

    elapsed = lv_tick_get() - s_bootStart;
    if (elapsed >= BOOT_TIME_MS)
    {
        pct = 100U;
    }
    else
    {
        pct = (uint8_t)((elapsed * 100U) / BOOT_TIME_MS);
    }

    if ((int16_t)pct != s_bootShownPct)
    {
        s_bootShownPct = (int16_t)pct;
        if (s_splashBarFill != NULL)
        {
            if (pct == 0U)
            {
                lv_obj_add_flag(s_splashBarFill, LV_OBJ_FLAG_HIDDEN);
            }
            else
            {
                w = (lv_coord_t)(((uint32_t)BOOT_BAR_INNER_W * (uint32_t)pct) / 100U);
                if (w < 1)
                {
                    w = 1;
                }
                lv_obj_clear_flag(s_splashBarFill, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_width(s_splashBarFill, w);
            }
            lv_refr_now(NULL);
        }
    }

    /* 进度满格后再停留一小段时间，随后切回当前数据页 */
    if (elapsed >= (BOOT_TIME_MS + BOOT_HOLD_MS))
    {
        s_booting = 0U;
        if (s_splash != NULL)
        {
            lv_obj_add_flag(s_splash, LV_OBJ_FLAG_HIDDEN);
        }
        MeterUi_Show_Impl(self, s_lastData, s_lastValid, s_lastAlarm);
    }
}

static void MeterUi_Poll_Impl(MeterUi_t *self)
{
    if (self->OledOk && s_lvglReady != 0U)
    {
        if (s_booting != 0U)
        {
            MeterUi_BootPoll(self);
        }
        LvPortDisp_Handler();          /* 处理 LVGL 定时器与刷新 */
    }
}

static void MeterUi_Init_Impl(MeterUi_t *self)
{
    uint8_t i;

    self->PageIndex = 0U;
    self->OledOk = OLED_Check();

    if (!self->OledOk)
    {
        printf("OLED device NOT detected! Check wiring(SCL=PB10,SDA=PB11)\r\n");
        return;
    }

    printf("OLED device detected, LVGL 1bpp init\r\n");
    OLED_Init();
    OLED_Clear();
    LvPortDisp_Init();                 /* lv_init + 显示驱动 */
    Ui_Init();                         /* 全局样式 + 导航栈 + 基础屏幕样式 */
    MeterUi_InitStyles();              /* 反色块样式 */

    /* 注册按键翻页自定义事件码（在创建 page 之前） */
    s_evPageNext = (lv_event_code_t)lv_event_register_id();
    s_evPagePrev = (lv_event_code_t)lv_event_register_id();
    MeterUi_CacheState(NULL, 0U, 0U);

    for (i = 0U; i < METER_UI_PAGE_MAX; i++)
    {
        MeterPage_Create(&s_pages[i], self, i);
    }

    MeterUi_CreateSplash();
    s_lvglReady = 1U;

    if (s_splash != NULL)
    {
        /* 先显示开机启动画面，由 Poll 推进进度后自动切回数据页 */
        s_booting = 1U;
        s_bootStart = lv_tick_get();
        s_bootShownPct = -1;
        lv_scr_load(s_splash);
        lv_refr_now(NULL);
    }
    else
    {
        s_booting = 0U;
        MeterUi_Show_Impl(self, NULL, 0U, 0U);  /* 显示第 0 页占位内容并刷新 */
    }
}

/* 构造函数 ------------------------------------------------------------------*/
void MeterUi_Init(MeterUi_t *ui)
{
    ui->PageIndex = 0U;
    ui->OledOk    = 0U;

    ui->Init       = MeterUi_Init_Impl;
    ui->Show       = MeterUi_Show_Impl;
    ui->Poll       = MeterUi_Poll_Impl;
    ui->ChangePage = MeterUi_ChangePage_Impl;
    ui->SetPage    = MeterUi_SetPage_Impl;
    ui->GetPage    = MeterUi_GetPage_Impl;

    ui->Init(ui);
}

#else
typedef int meter_ui_lvgl_unused_t;   /* 未启用 LVGL 时避免编译单元告警 */
#endif /* METER_UI_USE_LVGL */
