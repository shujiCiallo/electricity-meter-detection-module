/**
  ******************************************************************************
  * @file    Beeper.c
  * @brief   GPIO 蜂鸣器对象实现
  ******************************************************************************
  */
#include "Beeper.h"

static void Beeper_Init_Impl(Beeper_t *self)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    GPIO_InitStruct.Pin   = self->GPIO_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(self->GPIOx, &GPIO_InitStruct);

    self->State = true;              /* 先置为响，交给 Off 真正关掉并同步状态 */
    self->Off(self);                 /* 默认静音 */
}

static void Beeper_On(Beeper_t *self)
{
    GPIO_PinState level = (self->ActiveLevel == BEEPER_ACTIVE_HIGH) ? GPIO_PIN_SET
                                                                    : GPIO_PIN_RESET;
    HAL_GPIO_WritePin(self->GPIOx, self->GPIO_Pin, level);
    self->State = true;
}

static void Beeper_Off(Beeper_t *self)
{
    GPIO_PinState level = (self->ActiveLevel == BEEPER_ACTIVE_HIGH) ? GPIO_PIN_RESET
                                                                    : GPIO_PIN_SET;
    HAL_GPIO_WritePin(self->GPIOx, self->GPIO_Pin, level);
    self->State = false;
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
    beep->State       = false;

    beep->Init = Beeper_Init_Impl;
    beep->On   = Beeper_On;
    beep->Off  = Beeper_Off;
    beep->Get  = Beeper_Get;

    beep->Init(beep);
}
