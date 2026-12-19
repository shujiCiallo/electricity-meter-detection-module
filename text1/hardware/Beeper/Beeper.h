/**
  ******************************************************************************
  * @file    Beeper.h
  * @brief   软件 PWM 蜂鸣器对象（C 语言面向对象风格，与 Led_t / Button_t 一致）
  *          PC0 没有定时器复用功能，无法直接输出硬件 PWM：
  *          由 TIM1 更新中断（10ms 时隙）调用 Tick()，在中断里按占空比翻转 GPIO 产生 PWM 方波
  ******************************************************************************
  */
#ifndef __BEEPER_H
#define __BEEPER_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>

/* 蜂鸣器有效电平：决定 PWM 有效段输出高还是低 */
typedef enum
{
    BEEPER_ACTIVE_HIGH = 0,   /* 高电平鸣叫（高电平触发模块 / NPN 三极管驱动） */
    BEEPER_ACTIVE_LOW  = 1    /* 低电平鸣叫（低电平触发模块 / PNP 三极管驱动）；本板 Q1=SS8550 PNP 高边驱动：低电平导通，必须用 LOW */
} BeeperActiveLevel;

/* 软件 PWM 参数：一个 PWM 周期 = BEEPER_PWM_STEPS 个定时器时隙
   TIM1 时隙 10ms -> 周期 10 x 10ms = 100ms -> PWM 频率 10Hz，占空比步进 10%
   占空比 10% 时：每 100ms 内有效电平(响) 10ms、静音 90ms */
#define BEEPER_PWM_STEPS       10U
#define BEEPER_PWM_DUTY_MAX   100U   /* 占空比上限 100(%) */
#define BEEPER_PWM_DUTY_DEF    10U   /* 默认占空比 10(%) */

typedef struct _Beeper Beeper_t;

/* 软件 PWM 蜂鸣器对象 */
struct _Beeper
{
    GPIO_TypeDef     *GPIOx;         /* 端口，如 GPIOC */
    uint16_t          GPIO_Pin;      /* 引脚，如 GPIO_PIN_0 */
    BeeperActiveLevel ActiveLevel;   /* 有效电平 */
    uint8_t           Duty;          /* 占空比 0..100 (%) */
    uint8_t           OnTicks;       /* 一个 PWM 周期内有效电平的时隙数 */
    uint8_t           Phase;         /* 当前 PWM 相位 0..BEEPER_PWM_STEPS-1 */
    bool              Running;       /* true=正在输出 PWM */
    bool              State;         /* 逻辑状态：true=鸣叫中 */

    /* 方法（由 Beeper_Init 绑定） */
    void (*Init)(Beeper_t *self);                      /* 配置 GPIO 为推挽输出并静音 */
    void (*On)(Beeper_t *self);                        /* 以当前占空比启动 PWM 鸣叫 */
    void (*Off)(Beeper_t *self);                       /* 停止 PWM，输出静音电平 */
    void (*SetDuty)(Beeper_t *self, uint8_t duty);     /* 设置占空比 0..100(%)，运行中修改立即生效 */
    uint8_t (*GetDuty)(Beeper_t *self);                /* 读取当前占空比(%) */
    void (*Tick)(Beeper_t *self);                      /* 软件 PWM 步进：每个定时器时隙(10ms)调用一次 */
    bool (*Get)(Beeper_t *self);                       /* 读逻辑状态：true=鸣叫中 */
};

/* 构造函数：绑定属性与方法，默认占空比 10%，并配置 GPIO 为推挽输出、默认静音 */
void Beeper_Init(Beeper_t *beep, GPIO_TypeDef *port, uint16_t pin, BeeperActiveLevel level);

#endif /* __BEEPER_H */
