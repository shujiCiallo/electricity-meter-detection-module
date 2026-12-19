/**
  ******************************************************************************
  * @file    lv_port_disp.c
  * @brief   LVGL 1bpp 显示移植层
  *          - 绘制缓冲 128x16（1bpp：每像素 1 字节 = 2048B）
  *          - flush_cb 把 LVGL 1bpp 像素写入 OLED_DisplayBuf 页格式，
  *            再调用 OLED_UpdateWait() 经 I2C2 DMA 发送并等待完成
  *          - 附加 DWT 周期计数性能统计（观测变量，供调试器/串口读取）：
  *            g_lvgl_handler_*_cycles : lv_timer_handler 单次耗时（含渲染与 flush）
  *            g_lvgl_flush_*_cycles   : flush_cb 单次耗时（含 I2C DMA 等待）
  *          72MHz 下 cycles / 72 = us
  ******************************************************************************
  */
#include "lv_port_disp.h"
#include "OLED.h"
#include "stm32f1xx_hal.h"

#define LV_PORT_HOR_RES     128
#define LV_PORT_VER_RES     64
#define LV_PORT_BUF_LINES   16

volatile uint32_t g_lvgl_handler_last_cycles = 0U;
volatile uint32_t g_lvgl_handler_max_cycles  = 0U;
volatile uint32_t g_lvgl_flush_last_cycles   = 0U;
volatile uint32_t g_lvgl_flush_max_cycles    = 0U;

static lv_disp_draw_buf_t s_drawBuf;
static lv_color_t s_buf[LV_PORT_HOR_RES * LV_PORT_BUF_LINES];
static lv_disp_drv_t s_dispDrv;
static uint8_t s_ready = 0U;

/**
  * @brief  开启 DWT 周期计数器（Cortex-M3 性能测量）
  */
static void LvPortDisp_DwtInit(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
  * @brief  LVGL 刷新回调：1bpp 颜色 -> SSD1306 页/位格式 -> I2C2 DMA
  */
static void LvPortDisp_Flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    const lv_color_t *src = color_p;
    int32_t x, y;
    uint32_t t0 = DWT->CYCCNT;
    uint32_t cost;

    for (y = area->y1; y <= area->y2; y++)
    {
        uint8_t page;
        uint8_t mask;

        if (y < 0 || y >= LV_PORT_VER_RES)
        {
            src += (area->x2 - area->x1 + 1);
            continue;
        }
        page = (uint8_t)(y >> 3);
        mask = (uint8_t)(1U << (y & 7));

        for (x = area->x1; x <= area->x2; x++)
        {
            if (x >= 0 && x < LV_PORT_HOR_RES)
            {
                if (src->full != 0U)
                {
                    OLED_DisplayBuf[page][x] |= mask;
                }
                else
                {
                    OLED_DisplayBuf[page][x] &= (uint8_t)~mask;
                }
            }
            src++;
        }
    }

    OLED_MarkDirty();                    /* LVGL 直接写显存：置脏标志，否则更新会被跳过 */
    OLED_UpdateWait();                   /* 按脏页范围经 I2C2 DMA 发送并等待完成 */
    lv_disp_flush_ready(drv);

    cost = DWT->CYCCNT - t0;
    g_lvgl_flush_last_cycles = cost;
    if (cost > g_lvgl_flush_max_cycles)
    {
        g_lvgl_flush_max_cycles = cost;
    }
}

void LvPortDisp_Init(void)
{
    if (s_ready != 0U)
    {
        return;
    }

    LvPortDisp_DwtInit();
    lv_init();

    lv_disp_draw_buf_init(&s_drawBuf, s_buf, NULL,
                          (uint32_t)(LV_PORT_HOR_RES * LV_PORT_BUF_LINES));

    lv_disp_drv_init(&s_dispDrv);
    s_dispDrv.hor_res  = LV_PORT_HOR_RES;
    s_dispDrv.ver_res  = LV_PORT_VER_RES;
    s_dispDrv.flush_cb = LvPortDisp_Flush;
    s_dispDrv.draw_buf = &s_drawBuf;
    lv_disp_drv_register(&s_dispDrv);

    s_ready = 1U;
}

void LvPortDisp_Handler(void)
{
    uint32_t t0;
    uint32_t cost;

    if (s_ready != 0U)
    {
        t0 = DWT->CYCCNT;
        (void)lv_timer_handler();
        cost = DWT->CYCCNT - t0;
        g_lvgl_handler_last_cycles = cost;
        if (cost > g_lvgl_handler_max_cycles)
        {
            g_lvgl_handler_max_cycles = cost;
        }
    }
}

uint8_t LvPortDisp_IsReady(void)
{
    return s_ready;
}
