#include "Button.h"

/* ---------- 私有方法实现 ---------- */

/* 使能 GPIO 端口时钟 */
static void Button_EnableClock(GPIO_TypeDef *port)
{
    if      (port == GPIOA) __HAL_RCC_GPIOA_CLK_ENABLE();
    else if (port == GPIOB) __HAL_RCC_GPIOB_CLK_ENABLE();
    else if (port == GPIOC) __HAL_RCC_GPIOC_CLK_ENABLE();
    else if (port == GPIOD) __HAL_RCC_GPIOD_CLK_ENABLE();
    else if (port == GPIOE) __HAL_RCC_GPIOE_CLK_ENABLE();
}

/* 初始化 GPIO 为输入模式：按有效电平选择上拉或下拉 */
static void Button_InitPin(Button_t *self)
{
    GPIO_InitTypeDef gpio = {0};

    Button_EnableClock(self->GPIOx);

    gpio.Pin   = self->GPIO_Pin;
    gpio.Mode  = GPIO_MODE_INPUT;
    gpio.Pull  = (self->ActiveLevel == BUTTON_ACTIVE_LOW) ? GPIO_PULLUP : GPIO_PULLDOWN;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(self->GPIOx, &gpio);
}

/* 读物理电平：true = 高电平 */
static bool Button_Get_Impl(Button_t *self)
{
    return (HAL_GPIO_ReadPin(self->GPIOx, self->GPIO_Pin) == GPIO_PIN_SET);
}

/* 读逻辑按键态：考虑有效电平，true = 按下 */
static bool Button_IsPressed_Impl(Button_t *self)
{
    GPIO_PinState level = HAL_GPIO_ReadPin(self->GPIOx, self->GPIO_Pin);

    if (self->ActiveLevel == BUTTON_ACTIVE_LOW)
        return (level == GPIO_PIN_RESET);   /* 低电平有效：读到低 = 按下 */
    else
        return (level == GPIO_PIN_SET);     /* 高电平有效：读到高 = 按下 */
}

/* 状态机消抖扫描：由 10ms 定时中断调用一次 */
static ButtonEvent_t Button_Scan_Impl(Button_t *self)
{
    bool pressed = self->IsPressed(self);   /* 读当前逻辑按键态 */

    switch (self->State)
    {
    case BUTTON_RELEASED:                    /* 稳定松开：检测到按下 -> 进入抖动检测 */
        if (pressed) { self->State = BUTTON_PRESS_SHAKE; self->ShakeCnt = 0; }
        break;

    case BUTTON_PRESS_SHAKE:                 /* 按下抖动：连续稳定 BUTTON_SHAKE_SCANS 次才确认 */
        if (pressed) {
            if (++self->ShakeCnt >= BUTTON_SHAKE_SCANS) {
                self->State = BUTTON_PRESSED;
                return BUTTON_EVT_DOWN;      /* 确认按下，产生事件 */
            }
        } else {                             /* 中途弹回：判定为抖动，回到松开 */
            self->State = BUTTON_RELEASED;
            self->ShakeCnt = 0;
        }
        break;

    case BUTTON_PRESSED:                     /* 稳定按下：检测到松开 -> 进入抖动检测 */
        if (!pressed) { self->State = BUTTON_RELEASE_SHAKE; self->ShakeCnt = 0; }
        break;

    case BUTTON_RELEASE_SHAKE:               /* 松开抖动：连续稳定 BUTTON_SHAKE_SCANS 次才确认松开 */
        if (!pressed) {
            if (++self->ShakeCnt >= BUTTON_SHAKE_SCANS) {
                self->State = BUTTON_RELEASED;
                return BUTTON_EVT_UP;        /* 确认松开，产生事件 */
            }
        } else {
            self->State = BUTTON_PRESSED;    /* 弹回：抖动，回到按下 */
            self->ShakeCnt = 0;
        }
        break;

    default:
        self->State = BUTTON_RELEASED;
        self->ShakeCnt = 0;
        break;
    }
    return BUTTON_EVT_NONE;
}

/* ---------- 构造函数 ---------- */
void Button_Init(Button_t *btn, GPIO_TypeDef *port, uint16_t pin, ButtonActiveLevel level)
{
    /* 绑定属性 */
    btn->GPIOx       = port;
    btn->GPIO_Pin    = pin;
    btn->ActiveLevel = level;

    /* 初始化状态机 */
    btn->State    = BUTTON_RELEASED;
    btn->ShakeCnt = 0;

    /* 绑定方法 */
    btn->Init      = Button_InitPin;
    btn->Get       = Button_Get_Impl;
    btn->IsPressed = Button_IsPressed_Impl;
    btn->Scan      = Button_Scan_Impl;

    /* 初始化 GPIO */
    btn->Init(btn);
}
