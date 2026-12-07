/**
  ******************************************************************************
  * @file    meter_rx.c
  * @brief   电表回包接收与解析：USART2 单字节中断接收，01 04 包头 + 27 字节帧
  *          （帧结构参考 ver1111 bsp_UART.h / bsp_DLT645.c）
  ******************************************************************************
  */
#include "meter_rx.h"
#include "usart.h"
#include <string.h>

/* 接收状态 */
#define RX_STATE_IDLE      0U
#define RX_STATE_HEADER1   1U
#define RX_STATE_RECV      2U

/* 当前活动实例：HAL 回调为全局函数，通过它访问对象 */
static MeterRx_t *s_active = 0;
static uint8_t s_rxByte = 0;              /* 单字节中断接收缓冲 */

/* 私有函数 ------------------------------------------------------------------*/

/* 开关状态特征字节：合闸 0x55 / 分闸 0xAA，归一化为 1/0 状态量 */
static uint16_t MeterRx_DecodeSwitch(const uint8_t *src)
{
    uint8_t lo = src[18];
    uint8_t hi = src[17];

    if (lo == 0xAAU || hi == 0xAAU)
    {
        return 0U;                      /* 分闸 */
    }
    if (lo == 0x55U || hi == 0x55U)
    {
        return 1U;                      /* 合闸 */
    }
    return (((uint32_t)hi << 8) | lo) ? 1U : 0U;  /* 兼容其它编码：非零即合 */
}

/* 按 ver1111 bsp_DLT645_Energy_data 的偏移解析 27 字节帧 */
static void MeterRx_Parse(const uint8_t *src, MeterData_t *out)
{
    uint32_t temp;

    temp = ((uint32_t)src[3]  << 8) | src[4];
    out->Voltage = (float)temp * 0.1f;

    temp = ((uint32_t)src[5]  << 8) | src[6];
    out->Current = (float)temp * 0.01f;

    temp = ((uint32_t)src[7]  << 8) | src[8];
    out->Power = (float)temp;

    temp = ((uint32_t)src[9]  << 8) | src[10];
    out->PowerFactor = (float)temp * 0.001f;

    temp = ((uint32_t)src[11] << 8) | src[12];
    out->Frequency = (float)temp * 0.01f;

    temp = ((uint32_t)src[13] << 24) | ((uint32_t)src[14] << 16) |
           ((uint32_t)src[15] << 8)  | (uint32_t)src[16];
    out->Energy = (float)temp * 0.01f;

    out->SwitchState = MeterRx_DecodeSwitch(src);   /* 归一化状态量，不再暴露裸数值 */
}

/* 中断里喂入一个字节：状态机组包，收满后置 FrameReady */
static void MeterRx_Feed_Impl(MeterRx_t *self, uint8_t byte)
{
    uint32_t now = HAL_GetTick();

    /* 相邻字节间隔过长则丢弃当前帧，防止状态机卡死 */
    if (self->State != RX_STATE_IDLE &&
        (uint32_t)(now - self->LastByteTick) > METER_RX_TIMEOUT_MS)
    {
        self->State = RX_STATE_IDLE;
        self->Index = 0;
    }
    self->LastByteTick = now;

    switch (self->State)
    {
    case RX_STATE_IDLE:
        if (byte == METER_RX_HEADER1)
        {
            self->State = RX_STATE_HEADER1;  /* 收到 0x01，等 0x04 */
            self->Index = 0;
        }
        break;

    case RX_STATE_HEADER1:
        if (byte == METER_RX_HEADER2)
        {
            self->Raw[0] = METER_RX_HEADER1;
            self->Raw[1] = METER_RX_HEADER2;
            self->Index = 2;
            self->State = RX_STATE_RECV;
        }
        else if (byte != METER_RX_HEADER1)
        {
            self->State = RX_STATE_IDLE;     /* 包头不匹配，重新搜索 */
        }
        break;

    case RX_STATE_RECV:
        self->Raw[self->Index++] = byte;
        if (self->Index >= METER_RX_PACKET_SIZE)
        {
            MeterRx_Parse(self->Raw, &self->Data);
            self->State = RX_STATE_IDLE;
            self->Index = 0;
            self->FrameReady = 1;            /* 通知主循环取数 */
        }
        break;

    default:
        self->State = RX_STATE_IDLE;
        self->Index = 0;
        break;
    }
}

/* 主循环安全取帧：关中断临界区读取，避免与 ISR 竞争 */
static uint8_t MeterRx_Take_Impl(MeterRx_t *self, MeterData_t *out)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (!self->FrameReady)
    {
        __set_PRIMASK(primask);
        return 0;
    }

    self->FrameReady = 0;
    *out = self->Data;
    __set_PRIMASK(primask);
    return 1;
}

/* 串口错误（溢出/帧错/校验错）：清标志、复位状态机并重启接收 */
static void MeterRx_OnError_Impl(MeterRx_t *self)
{
    __HAL_UART_CLEAR_OREFLAG(&huart2);
    self->State = RX_STATE_IDLE;
    self->Index = 0;

    if (huart2.RxState == HAL_UART_STATE_READY)
    {
        (void)HAL_UART_Receive_IT(&huart2, &s_rxByte, 1);
    }
}

/* HAL 回调 ------------------------------------------------------------------*/

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        if (s_active != 0)
        {
            s_active->Feed(s_active, s_rxByte);
        }
        /* HAL 收满 1 字节后会自动关闭接收，必须重启才能继续收 */
        (void)HAL_UART_Receive_IT(huart, &s_rxByte, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2 && s_active != 0)
    {
        s_active->OnError(s_active);
    }
}

/* 构造函数 ------------------------------------------------------------------*/
bool MeterRx_Init(MeterRx_t *self)
{
    memset(self->Raw, 0, sizeof(self->Raw));
    memset(&self->Data, 0, sizeof(self->Data));
    self->State         = RX_STATE_IDLE;
    self->Index         = 0;
    self->LastByteTick  = HAL_GetTick();
    self->FrameReady    = 0;

    self->Feed          = MeterRx_Feed_Impl;
    self->Take          = MeterRx_Take_Impl;
    self->OnError       = MeterRx_OnError_Impl;

    s_active = self;

    /* 启动第一字节的中断接收 */
    return (HAL_UART_Receive_IT(&huart2, &s_rxByte, 1) == HAL_OK);
}
