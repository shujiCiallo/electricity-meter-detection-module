/**
  ******************************************************************************
  * @file    watchdog.h
  * @brief   独立看门狗（IWDG）对象（C 语言面向对象风格，与 Led_t / Button_t 一致）
  *          STM32F103 内部 LSI 约 40kHz，经 /64 分频后约 625Hz 计数；
  *          超时时间按 timeoutMs 计算重装值，主循环定期 Feed() 喂狗
  *          直接操作 IWDG 寄存器，不依赖 HAL IWDG 模块（无需改 CubeMX 配置）
  ******************************************************************************
  */
#ifndef __WATCHDOG_H
#define __WATCHDOG_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

typedef struct _Watchdog Watchdog_t;

/* 看门狗对象：保存重装值并暴露初始化/喂狗方法 */
struct _Watchdog
{
    uint16_t Reload;               /* IWDG 重装值 1..4095 */

    /* 方法（由 Watchdog_Init 绑定） */
    void (*Init)(Watchdog_t *self);    /* 使能 LSI、配置分频/重装值并启动 IWDG */
    void (*Feed)(Watchdog_t *self);    /* 喂狗：重装计数器 */
};

/* 构造函数：按 timeoutMs（标称值，LSI 偏差 30~60kHz 实际约 -25%~+50%）配置并启动看门狗 */
void Watchdog_Init(Watchdog_t *wd, uint32_t timeoutMs);

#endif /* __WATCHDOG_H */
