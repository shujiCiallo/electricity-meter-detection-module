/**
  ******************************************************************************
  * @file    watchdog.c
  * @brief   独立看门狗实现：直接写 IWDG/RCC/DBGMCU 寄存器
  ******************************************************************************
  */
#include "Watchdog.h"

#define WATCHDOG_LSI_HZ         40000U    /* LSI 标称频率 */
#define WATCHDOG_PRESCALER      64U       /* IWDG PR=0x04 -> 分频 /64 */
#define WATCHDOG_RELOAD_MAX     0x0FFFU   /* IWDG RLR 12 位 */

static void Watchdog_Init_Impl(Watchdog_t *self)
{
    uint32_t timeout;

    /* 调试器暂停内核时冻结 IWDG，避免在断点停留超过看门狗时间导致复位 */
    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP;

    /* 使能 LSI 并等待稳定（IWDG 时钟源） */
    RCC->CSR |= RCC_CSR_LSION;
    timeout = 0xFFFFFU;
    while (((RCC->CSR & RCC_CSR_LSIRDY) == 0U) && (timeout > 0U))
    {
        timeout--;
    }

    /* 解锁 PR/RLR，写分频与重装值，等待寄存器更新完成 */
    IWDG->KR = 0x5555U;
    IWDG->PR = 0x04U;                 /* /64: 40kHz/64 = 625Hz */
    IWDG->RLR = self->Reload;
    timeout = 0xFFFFFU;
    while (((IWDG->SR & 0x03U) != 0U) && (timeout > 0U))   /* 等 PVU/RVU 清零 */
    {
        timeout--;
    }

    /* 装载计数器并启动 IWDG（启动后不可停止） */
    IWDG->KR = 0xAAAAU;
    IWDG->KR = 0xCCCCU;
}

static void Watchdog_Feed_Impl(Watchdog_t *self)
{
    (void)self;
    IWDG->KR = 0xAAAAU;               /* 喂狗：重装计数器 */
}

/* 构造函数 ------------------------------------------------------------------*/
void Watchdog_Init(Watchdog_t *wd, uint32_t timeoutMs)
{
    uint32_t reload;

    /* reload = timeoutMs * (LSI / 分频) / 1000，限制在 12 位范围内 */
    reload = (timeoutMs * (WATCHDOG_LSI_HZ / WATCHDOG_PRESCALER)) / 1000U;
    if (reload < 1U)
    {
        reload = 1U;
    }
    if (reload > WATCHDOG_RELOAD_MAX)
    {
        reload = WATCHDOG_RELOAD_MAX;
    }

    wd->Reload = (uint16_t)reload;
    wd->Init   = Watchdog_Init_Impl;
    wd->Feed   = Watchdog_Feed_Impl;

    wd->Init(wd);
}
