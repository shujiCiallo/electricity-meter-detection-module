/**
  ******************************************************************************
  * @file    Beeper.h
  * @brief   通用 GPIO 蜂鸣器对象（C 语言面向对象风格，与 Led_t / Button_t 一致）
  ******************************************************************************
  */
#ifndef __BEEPER_H
#define __BEEPER_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>

/* 蜂鸣器有效电平：决定 On() 时输出高还是低 */
typedef enum
{
    BEEPER_ACTIVE_HIGH = 0,   /* 高电平鸣叫（多数裸蜂鸣器 / 高电平触发模块） */
    BEEPER_ACTIVE_LOW  = 1    /* 低电平鸣叫（低电平触发的有源模块） */
} BeeperActiveLevel;

typedef struct _Beeper Beeper_t;

/* 通用 GPIO 蜂鸣器对象 */
struct _Beeper
{
    GPIO_TypeDef     *GPIOx;         /* 端口，如 GPIOC */
    uint16_t          GPIO_Pin;      /* 引脚，如 GPIO_PIN_0 */
    BeeperActiveLevel ActiveLevel;   /* 有效电平 */
    bool              State;         /* 当前逻辑状态：true=鸣叫 */

    /* 方法（由 Beeper_Init 绑定） */
    void (*Init)(Beeper_t *self);
    void (*On)(Beeper_t *self);
    void (*Off)(Beeper_t *self);
    bool (*Get)(Beeper_t *self);     /* 读逻辑状态：true=鸣叫 */
};

/* 构造函数：绑定属性与方法，配置 GPIO 为推挽输出并默认静音 */
void Beeper_Init(Beeper_t *beep, GPIO_TypeDef *port, uint16_t pin, BeeperActiveLevel level);

#endif /* __BEEPER_H */
