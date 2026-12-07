#include "LED.h"

/* ---------- 私有方法实现 ---------- */

static void Led_EnableClock(GPIO_TypeDef *port)
{
    if      (port == GPIOA) __HAL_RCC_GPIOA_CLK_ENABLE();
    else if (port == GPIOB) __HAL_RCC_GPIOB_CLK_ENABLE();
    else if (port == GPIOC) __HAL_RCC_GPIOC_CLK_ENABLE();
    else if (port == GPIOD) __HAL_RCC_GPIOD_CLK_ENABLE();
    else if (port == GPIOE) __HAL_RCC_GPIOE_CLK_ENABLE();
}

/* 写物理电平 */
static void Led_Write(Led_t *self, bool on)
{
    GPIO_PinState level;

    if (self->ActiveLevel == LED_ACTIVE_HIGH)
        level = on ? GPIO_PIN_SET : GPIO_PIN_RESET;
    else
        level = on ? GPIO_PIN_RESET : GPIO_PIN_SET;

    HAL_GPIO_WritePin(self->GPIOx, self->GPIO_Pin, level);
    self->State = on;
}

static void Led_InitPin(Led_t *self)
{
    GPIO_InitTypeDef gpio = {0};

    Led_EnableClock(self->GPIOx);

    gpio.Pin   = self->GPIO_Pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(self->GPIOx, &gpio);

    Led_Write(self, false);          /* 默认熄灭 */
}

static void Led_On(Led_t *self)     { Led_Write(self, true); }
static void Led_Off(Led_t *self)    { Led_Write(self, false); }
static void Led_Toggle(Led_t *self) { Led_Write(self, !self->State); }
static bool Led_Get(Led_t *self)    { return self->State; }

/* ---------- 构造函数 ---------- */
void Led_Init(Led_t *led, GPIO_TypeDef *port, uint16_t pin, LedActiveLevel level)
{
    led->GPIOx       = port;
    led->GPIO_Pin    = pin;
    led->ActiveLevel = level;
    led->State       = false;

    led->Init    = Led_InitPin;
    led->On      = Led_On;
    led->Off     = Led_Off;
    led->Toggle  = Led_Toggle;
    led->Get     = Led_Get;

    led->Init(led);
}
