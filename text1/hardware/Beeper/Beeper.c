/**
  ******************************************************************************
  * @file    Beeper.c
  * @brief   软件 PWM 蜂鸣器对象实现
  *          输出方波由 Tick() 推进：TIM1 更新中断每 10ms 调一次，
  *          一个 PWM 周期(10 个时隙 = 100ms = 10Hz)内前 OnTicks 个时隙输出有效电平，
  *          其余时隙输出静音电平；占空比 10% 即 100ms 内响 10ms，得到可设占空比的 PWM 触发信号
  ******************************************************************************
  */
#include "Beeper.h"

/* 输出有效电平(active=true)或静音电平(active=false) */
static void Beeper_Drive(Beeper_t *self, bool active)
{
    GPIO_PinState level;

    if (self->ActiveLevel == BEEPER_ACTIVE_HIGH)
    {
        level = active ? GPIO_PIN_SET : GPIO_PIN_RESET;
    }
    else
    {
        level = active ? GPIO_PIN_RESET : GPIO_PIN_SET;
    }
    HAL_GPIO_WritePin(self->GPIOx, self->GPIO_Pin, level);
}

/* 占空比(%) -> 一个周期内的有效时隙数(四舍五入) */
static uint8_t Beeper_DutyToTicks(uint8_t duty)
{
    return (uint8_t)(((uint16_t)duty * BEEPER_PWM_STEPS + (BEEPER_PWM_DUTY_MAX / 2U)) / BEEPER_PWM_DUTY_MAX);
}

static void Beeper_Init_Impl(Beeper_t *self)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    GPIO_InitStruct.Pin   = self->GPIO_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(self->GPIOx, &GPIO_InitStruct);

    self->State = false;
    self->Off(self);                 /* 默认静音 */
}

static void Beeper_On(Beeper_t *self)
{
    self->State = true;
    self->Phase = 0U;
    if (self->OnTicks > 0U)
    {
        Beeper_Drive(self, true);    /* 周期起点进入有效电平 */
    }
    else
    {
        Beeper_Drive(self, false);   /* 占空比 0%：保持静音 */
    }
    self->Running = true;            /* 最后置位，避免中断看到半初始化状态 */
}

static void Beeper_Off(Beeper_t *self)
{
    self->Running = false;
    self->State   = false;
    self->Phase   = 0U;
    Beeper_Drive(self, false);       /* 静音电平 */
}

static void Beeper_SetDuty(Beeper_t *self, uint8_t duty)
{
    if (duty > BEEPER_PWM_DUTY_MAX)
    {
        duty = BEEPER_PWM_DUTY_MAX;
    }
    self->Duty    = duty;
    self->OnTicks = Beeper_DutyToTicks(duty);

    if (self->Running)
    {
        /* 运行中修改占空比：按当前相位立即对齐输出，避免出现超长电平 */
        Beeper_Drive(self, (self->Phase < self->OnTicks) ? true : false);
    }
}

static uint8_t Beeper_GetDuty(Beeper_t *self)
{
    return self->Duty;
}

static void Beeper_Tick(Beeper_t *self)
{
    if (!self->Running)
    {
        return;
    }

    /* 先推进到下一个时隙，再只在电平翻转点写 GPIO：每个 PWM 周期最多写 2 次 */
    self->Phase++;
    if (self->Phase >= BEEPER_PWM_STEPS)
    {
        self->Phase = 0U;
    }

    if (self->Phase == 0U)
    {
        Beeper_Drive(self, (self->OnTicks > 0U) ? true : false);   /* 新周期起点 */
    }
    else if (self->Phase == self->OnTicks)
    {
        Beeper_Drive(self, false);                                  /* 有效段结束 */
    }
}

static bool Beeper_Get(Beeper_t *self)
{
    return self->State;
}

void Beeper_Init(Beeper_t *beep, GPIO_TypeDef *port, uint16_t pin, BeeperActiveLevel level)
{
    beep->GPIOx       = port;
    beep->GPIO_Pin    = pin;
    beep->ActiveLevel = level;
    beep->Duty        = BEEPER_PWM_DUTY_DEF;
    beep->OnTicks     = Beeper_DutyToTicks(BEEPER_PWM_DUTY_DEF);
    beep->Phase       = 0U;
    beep->Running     = false;
    beep->State       = false;

    beep->Init     = Beeper_Init_Impl;
    beep->On       = Beeper_On;
    beep->Off      = Beeper_Off;
    beep->SetDuty  = Beeper_SetDuty;
    beep->GetDuty  = Beeper_GetDuty;
    beep->Tick     = Beeper_Tick;
    beep->Get      = Beeper_Get;

    beep->Init(beep);
}
