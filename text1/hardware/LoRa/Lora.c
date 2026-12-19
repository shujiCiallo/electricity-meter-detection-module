/**
  ******************************************************************************
  * @file    Lora.c
  * @brief   LG210 LoRa 模块驱动对象实现
  ******************************************************************************/
#include "Lora.h"

static bool Lora_Send_Impl(Lora_t *self, const uint8_t *buf, uint16_t len)
{
    if (self == 0 || self->huart == 0 || buf == 0 || len == 0U)
    {
        return false;
    }

    return (HAL_UART_Transmit(self->huart, (uint8_t *)buf, len, self->Timeout) == HAL_OK);
}

void Lora_Init(Lora_t *lora, UART_HandleTypeDef *huart)
{
    lora->huart   = huart;
    lora->Timeout = LORA_SEND_TIMEOUT_MS;

    lora->Send = Lora_Send_Impl;
}
