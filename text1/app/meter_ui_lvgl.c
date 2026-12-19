/**
  ******************************************************************************
  * @file    meter_ui_lvgl.c
  * @brief   电表 OLED 界面显示模块（LVGL 8.3 单色 1bpp 实现）
  *          与 meter_ui.c 提供相同的 MeterUi_t 接口，通过 meter_ui.h 中
  *          METER_UI_USE_LVGL 切换；字符串使用 UTF-8（中文以 \x 转义写入，
  *          不受编译器 GBK 执行字符集影响）
  ******************************************************************************
  */
#include "meter_ui.h"

#if METER_UI_USE_LVGL

#include "lv_port_disp.h"
#include "OLED.h"
#include <stdio.h>
#include <string.h>

/* 中文 UTF-8 字节（源码保持 GBK 也能正确生成 UTF-8 字符串） */
#define TXT_STUDENT_NAME  "\xE9\x83\x91\xE9\x94\xA6\xE5\xBA\xB7"   /* 郑锦康 */
#define TXT_VOLTAGE       "\xE7\x94\xB5\xE5\x8E\x8B"               /* 电压 */
#define TXT_CURRENT       "\xE7\x94\xB5\xE6\xB5\x81"               /* 电流 */
#define TXT_POWER         "\xE5\x8A\x9F\xE7\x8E\x87"               /* 功率 */
#define TXT_PF            "\xE5\x8A\x9F\xE7\x8E\x87\xE5\x9B\xA0\xE7\xB4\xA0" /* 功率因素 */
#define TXT_FREQ          "\xE9\xA2\x91\xE7\x8E\x87"               /* 频率 */
#define TXT_ENERGY        "\xE7\x94\xB5\xE9\x87\x8F"               /* 电量 */

static lv_obj_t *s_label = NULL;
static uint8_t s_lvglReady = 0U;

/* 根据页面与数据生成 UTF-8 文本（无 %f，整数拆分显示） */
static void MeterUi_BuildText(uint8_t page, const MeterData_t *data,
                              uint8_t dataValid, uint8_t alarmActive,
                              char *buf, size_t size)
{
    if (buf == NULL || size == 0U)
    {
        return;
    }
    buf[0] = '\0';

    switch (page)
    {
    case 0:
        snprintf(buf, size, TXT_STUDENT_NAME "\n202410088101");
        break;

    case 1:
        if (!dataValid || data == NULL)
        {
            snprintf(buf, size, TXT_VOLTAGE ":---.-V\n"
                         TXT_CURRENT ":--.--A\n"
                         TXT_POWER ":----W");
            break;
        }
        {
            uint32_t v = (uint32_t)(data->Voltage * 10.0f + 0.5f);
            uint32_t c = (uint32_t)(data->Current * 100.0f + 0.5f);
            uint32_t p = (uint32_t)(data->Power + 0.5f);

            snprintf(buf, size, TXT_VOLTAGE ":%u.%uV\n"
                         TXT_CURRENT ":%u.%02uA\n"
                         TXT_POWER ":%uW",
                     (unsigned)(v / 10U), (unsigned)(v % 10U),
                     (unsigned)(c / 100U), (unsigned)(c % 100U),
                     (unsigned)p);
        }
        break;

    case 2:
        if (!dataValid || data == NULL)
        {
            snprintf(buf, size, TXT_PF ": ---\n"
                         TXT_FREQ ":--.--Hz\n"
                         TXT_ENERGY ":--.--kWh");
            break;
        }
        {
            uint32_t pf = (uint32_t)(data->PowerFactor * 100.0f + 0.5f);
            uint32_t f  = (uint32_t)(data->Frequency * 100.0f + 0.5f);
            uint32_t e  = (uint32_t)(data->Energy * 100.0f + 0.5f);

            snprintf(buf, size, TXT_PF ":%u.%02u\n"
                         TXT_FREQ ":%u.%02uHz\n"
                         TXT_ENERGY ":%u.%02ukWh",
                     (unsigned)(pf / 100U), (unsigned)(pf % 100U),
                     (unsigned)(f / 100U), (unsigned)(f % 100U),
                     (unsigned)(e / 100U), (unsigned)(e % 100U));
        }
        break;

    case 3:
    {
        uint16_t sw = (data != NULL) ? data->SwitchState : 0U;

        snprintf(buf, size, "Meter Status\n%s\n\nswitch:%s",
                 alarmActive ? "error" : "normal",
                 sw ? "ON" : "OFF");
        break;
    }

    default:
        break;
    }
}

static void MeterUi_Show_Impl(MeterUi_t *self, const MeterData_t *data,
                              uint8_t dataValid, uint8_t alarmActive)
{
    char buf[160];
    const char *cur;

    if (!self->OledOk || s_lvglReady == 0U || s_label == NULL)
    {
        return;
    }

    MeterUi_BuildText(self->PageIndex, data, dataValid, alarmActive, buf, sizeof(buf));

    cur = lv_label_get_text(s_label);
    if (cur == NULL || strcmp(cur, buf) != 0)
    {
        lv_label_set_text(s_label, buf);
        lv_refr_now(NULL);               /* 立即渲染并经 DMA 刷新 */
    }
}

static void MeterUi_ChangePage_Impl(MeterUi_t *self, int8_t delta,
                                    const MeterData_t *data,
                                    uint8_t dataValid, uint8_t alarmActive)
{
    int16_t next = (int16_t)self->PageIndex + delta;

    if (next >= (int16_t)METER_UI_PAGE_MAX)
    {
        next = 0;
    }
    else if (next < 0)
    {
        next = (int16_t)(METER_UI_PAGE_MAX - 1U);
    }

    self->PageIndex = (uint8_t)next;
    self->Show(self, data, dataValid, alarmActive);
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

static void MeterUi_Poll_Impl(MeterUi_t *self)
{
    if (self->OledOk && s_lvglReady != 0U)
    {
        LvPortDisp_Handler();
    }
}

static void MeterUi_Init_Impl(MeterUi_t *self)
{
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
    LvPortDisp_Init();

    lv_obj_t *scr = lv_scr_act();

    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_label = lv_label_create(scr);
    if (s_label != NULL)
    {
        lv_obj_set_pos(s_label, 0, 0);
        lv_obj_set_width(s_label, 128);
        lv_obj_set_style_text_color(s_label, lv_color_white(), 0);
        lv_obj_set_style_text_font(s_label, &lv_font_cn16, 0);
        lv_obj_set_style_text_line_space(s_label, -1, 0);
        lv_obj_set_style_pad_all(s_label, 0, 0);
        lv_label_set_long_mode(s_label, LV_LABEL_LONG_CLIP);
        lv_label_set_text(s_label, "");
    }

    s_lvglReady = 1U;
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
typedef int meter_ui_lvgl_unused_t;   /* 禁用 LVGL 时避免空编译单元告警 */
#endif /* METER_UI_USE_LVGL */
