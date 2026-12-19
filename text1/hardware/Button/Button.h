#ifndef __BUTTON_H
#define __BUTTON_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>

/* 按键有效电平 */
typedef enum
{
    BUTTON_ACTIVE_LOW  = 0,   /* 低电平有效：按下接地，未按下为高（内部上拉） */
    BUTTON_ACTIVE_HIGH = 1    /* 高电平有效：按下接VCC，未按下为低（内部下拉） */
} ButtonActiveLevel;

/* 按键状态机状态 */
typedef enum
{
    BUTTON_RELEASED = 0,   /* 稳定松开 */
    BUTTON_PRESS_SHAKE,    /* 按下抖动检测中 */
    BUTTON_PRESSED,        /* 稳定按下 */
    BUTTON_RELEASE_SHAKE   /* 松开抖动检测中 */
} ButtonState_t;

/* 按键事件（消抖扫描返回值） */
typedef enum
{
    BUTTON_EVT_NONE = 0,   /* 无事件 */
    BUTTON_EVT_DOWN,       /* 确认按下 */
    BUTTON_EVT_UP          /* 确认松开 */
} ButtonEvent_t;

#define BUTTON_SHAKE_SCANS 2   /* 消抖采样次数：10ms 扫描周期下连续 2 次稳定才确认(约 20~30ms) */

typedef struct _Button Button_t;   /* 前置声明，供方法指针使用 */

/* 通用 GPIO 按键对象（C 语言面向对象风格 + 状态机消抖） */
struct _Button
{
    GPIO_TypeDef      *GPIOx;        /* GPIO 端口，如 GPIOA */
    uint16_t           GPIO_Pin;     /* GPIO 引脚，如 GPIO_PIN_0 */
    ButtonActiveLevel  ActiveLevel;  /* 有效电平 */

    ButtonState_t  State;            /* 状态机当前状态 */
    uint16_t       ShakeCnt;         /* 消抖计数器（毫秒） */

    /* 方法（函数指针，由 Button_Init 绑定） */
    void (*Init)(Button_t *self);           /* 初始化 GPIO 为输入模式 */
    bool (*Get)(Button_t *self);            /* 读物理电平：true = 高 */
    bool (*IsPressed)(Button_t *self);      /* 读逻辑按键态：true = 按下 */
    ButtonEvent_t (*Scan)(Button_t *self);  /* 状态机消抖扫描，10ms 调用一次，返回事件 */
};

/* 构造函数：绑定端口/引脚/有效电平/方法，初始化 GPIO 与状态机 */
void Button_Init(Button_t *btn, GPIO_TypeDef *port, uint16_t pin, ButtonActiveLevel level);

#endif /* __BUTTON_H */
