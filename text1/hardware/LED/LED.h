#ifndef __LED_H
#define __LED_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>

/* LED 有效电平：决定 On() 时输出高还是低 */
typedef enum
{
    LED_ACTIVE_HIGH = 0,   /* 高电平点亮 */
    LED_ACTIVE_LOW  = 1    /* 低电平点亮（共阳接法） */
} LedActiveLevel;

typedef struct _Led Led_t;

/* 通用 GPIO LED 对象（C 语言面向对象风格） */
struct _Led
{
    GPIO_TypeDef     *GPIOx;        /* 端口，如 GPIOB */
    uint16_t          GPIO_Pin;     /* 引脚，如 GPIO_PIN_5 */
    LedActiveLevel    ActiveLevel;  /* 有效电平 */
    bool              State;        /* 当前逻辑状态：true=亮 */

    /* 方法（由 Led_Init 绑定） */
    void (*Init)(Led_t *self);
    void (*On)(Led_t *self);
    void (*Off)(Led_t *self);
    void (*Toggle)(Led_t *self);
    bool (*Get)(Led_t *self);       /* 读逻辑状态：true=亮 */
};

/* 构造函数：绑定属性与方法，配置 GPIO 为推挽输出并默认熄灭 */
void Led_Init(Led_t *led, GPIO_TypeDef *port, uint16_t pin, LedActiveLevel level);

#endif /* __LED_H */
