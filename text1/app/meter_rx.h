/**
  ******************************************************************************
  * @file    meter_rx.h
  * @brief   电表回包接收模块（USART2 单字节中断接收 + 01 04 数据帧解析）
  *          参考 ver1111 bsp_UART.c / bsp_DLT645.c 的组包和解析规则
  ******************************************************************************
  */
#ifndef __METER_RX_H
#define __METER_RX_H

#include <stdint.h>
#include <stdbool.h>

#define METER_RX_PACKET_SIZE    27U      /* 电表回包长度 */
#define METER_RX_HEADER1        0x01U    /* 包头第 1 字节 */
#define METER_RX_HEADER2        0x04U    /* 包头第 2 字节 */
#define METER_RX_TIMEOUT_MS     300U     /* 帧超时：9600bps 下 27 字节约 28ms */

/* 解析后的电表数据（字段含义与 ver1111 bsp_DLT645_Energy_data 一致） */
typedef struct
{
    float    Voltage;        /* 电压 V */
    float    Current;        /* 电流 A */
    float    Power;          /* 功率 W */
    float    PowerFactor;    /* 功率因数 */
    float    Frequency;      /* 频率 Hz */
    float    Energy;         /* 电量 kWh */
    uint16_t SwitchState;    /* 开关状态 */
} MeterData_t;

typedef struct _MeterRx MeterRx_t;

/* 帧接收对象：Feed 在中断里调用，Take 在主循环里调用 */
struct _MeterRx
{
    uint8_t  State;                       /* 0=空闲 1=收到包头1 2=接收数据 */
    uint8_t  Index;                       /* raw 写入位置 */
    uint32_t LastByteTick;                /* 上一字节到达时刻，用于超时复位 */
    uint8_t  Raw[METER_RX_PACKET_SIZE];   /* 完整帧缓冲 */
    volatile uint8_t FrameReady;          /* 1=有一帧新数据待取 */
    MeterData_t Data;                     /* 解析结果 */

    void    (*Feed)(MeterRx_t *self, uint8_t byte);          /* ISR：喂一个字节 */
    uint8_t (*Take)(MeterRx_t *self, MeterData_t *out);      /* 主循环：取完整帧 */
    void    (*OnError)(MeterRx_t *self);                     /* ISR：串口错误恢复 */
};

/* 构造函数：绑定方法、复位状态并启动 USART2 单字节中断接收 */
bool MeterRx_Init(MeterRx_t *self);

#endif /* __METER_RX_H */
