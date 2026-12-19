/**
  ******************************************************************************
  * @file    Lora.h
  * @brief   LG210 LoRa 模块驱动对象（C 语言面向对象风格，与 Led_t / Button_t 一致）
  *          挂载在 UART5：PC12=TX、PD2=RX，115200-8-N-1
  *          模块为串口透传：驱动只负责把协议帧通过 UART5 发出，组帧在 app 层
  ******************************************************************************/
#ifndef __LORA_H
#define __LORA_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

#define LORA_SEND_TIMEOUT_MS   100U   /* 阻塞发送超时(ms)，22 字节 @115200 约 2ms */

typedef struct _Lora Lora_t;

/* LoRa 透传模块对象 */
struct _Lora
{
    UART_HandleTypeDef *huart;     /* 绑定串口句柄，如 &huart5 */
    uint32_t            Timeout;   /* 阻塞发送超时(ms) */

    /* 方法（由 Lora_Init 绑定） */
    bool (*Send)(Lora_t *self, const uint8_t *buf, uint16_t len);  /* 发送一帧，true=成功 */
};

/* 构造函数：绑定串口句柄与超时；UART5 外设本身由 CubeMX 的 MX_UART5_Init() 初始化 */
void Lora_Init(Lora_t *lora, UART_HandleTypeDef *huart);

#endif /* __LORA_H */
