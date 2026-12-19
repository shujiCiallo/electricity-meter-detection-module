/**
  ******************************************************************************
  * @file    meter_rx.c
  * @brief   电表回包接收与解析：USART2 空闲中断 + DMA 接收，01 04 包头 + 27 字节帧
  *          （帧结构参考 ver1111 bsp_UART.h / bsp_DLT645.c）
  ******************************************************************************/
#include "meter_rx.h"
#include "usart.h"
#include <string.h>

/* 接收状态 */
#define RX_STATE_IDLE      0U
#define RX_STATE_HEADER1   1U
#define RX_STATE_RECV      2U

/* 当前活动实例：HAL 回调为全局函数，通过它访问对象 */
static MeterRx_t *s_active = 0;
static uint8_t s_rxDmaBuf[METER_RX_DMA_BUF_SIZE];   /* DMA 接收缓冲 */

/* 私有函数 ------------------------------------------------------------------*/

/* 启动/重启 USART2 空闲中断 + DMA 接收（普通模式，一次收到 IDLE/满缓冲后重启） */
static HAL_StatusTypeDef MeterRx_StartDma(void)
{
    return HAL_UARTEx_ReceiveToIdle_DMA(&huart2, s_rxDmaBuf, METER_RX_DMA_BUF_SIZE);
}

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

/* 喂入一个字节：状态机组包，收满后置 FrameReady */
static void MeterRx_FeedByte(MeterRx_t *self, uint8_t byte)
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
            memcpy(self->Data.Raw, self->Raw, METER_RX_PACKET_SIZE);  /* 保存原始帧供 LoRa 上报 */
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

/* 串口回调里喂入一段 DMA 数据（空闲中断或满缓冲时调用） */
static void MeterRx_OnReceive_Impl(MeterRx_t *self, const uint8_t *data, uint16_t len)
{
    uint16_t i;

    if (data == 0)
    {
        return;
    }

    for (i = 0; i < len; i++)
    {
        MeterRx_FeedByte(self, data[i]);
    }
}

/* 主循环安全取帧：关中断临界区读取，避免与回调竞争 */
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

/* 串口错误（溢出/帧错/校验错）：清标志、复位状态机并重启 DMA 接收 */
static void MeterRx_OnError_Impl(MeterRx_t *self)
{
    __HAL_UART_CLEAR_OREFLAG(&huart2);
    self->State = RX_STATE_IDLE;
    self->Index = 0;

    if (huart2.RxState == HAL_UART_STATE_READY)
    {
        (void)MeterRx_StartDma();
    }
}

/* HAL 回调 ------------------------------------------------------------------*/

/* 空闲中断/DMA 满缓冲事件：取走本次数据后立即重启接收 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2)
    {
        /* 半传输事件仍在 DMA 接收过程中，不处理、不重启 */
        if (huart->RxEventType == HAL_UART_RXEVENT_HT)
        {
            return;
        }

        if (s_active != 0)
        {
            s_active->OnReceive(s_active, s_rxDmaBuf, Size);
        }

        /* 普通模式下 IDLE/TC 后 HAL 已结束本次接收，必须重启才能收下一帧 */
        (void)MeterRx_StartDma();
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

    self->OnReceive     = MeterRx_OnReceive_Impl;
    self->Take          = MeterRx_Take_Impl;
    self->OnError       = MeterRx_OnError_Impl;

    s_active = self;

    /* 启动 USART2 空闲中断 + DMA 接收 */
    return (MeterRx_StartDma() == HAL_OK);
}
