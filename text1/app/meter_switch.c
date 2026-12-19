/**
  ******************************************************************************
  * @file    meter_switch.c
  * @brief   电表开关实现，命令帧参考 ver1111 bsp_DLT645_ON_Cmd / OFF_Cmd
  *          ON : 01 10 00 10 00 01 02 55 55 5B AF
  *          OFF: 01 10 00 10 00 01 02 AA AA 5A 1F
  *          （CRC16-Modbus 已核对）
  ******************************************************************************
  */
#include "meter_switch.h"
#include "usart.h"        /* huart2: USART2, PA2=TX PA3=RX */
#include <string.h>

#define METER_FRAME_LEN  11U
#define METER_READ_FRAME_LEN  8U

/* 私有常量 ------------------------------------------------------------------*/
static const uint8_t s_onFrame[METER_FRAME_LEN]  = {0x01, 0x10, 0x00, 0x10, 0x00,
                                                     0x01, 0x02, 0x55, 0x55, 0x5B, 0xAF};
static const uint8_t s_offFrame[METER_FRAME_LEN] = {0x01, 0x10, 0x00, 0x10, 0x00,
                                                     0x01, 0x02, 0xAA, 0xAA, 0x5A, 0x1F};
/* 读输入寄存器命令：电表收到后回 27 字节数据帧 */
static const uint8_t s_readFrame[METER_READ_FRAME_LEN] = {0x01, 0x04, 0x01, 0x90,
                                                           0x00, 0x0B, 0xB0, 0x1C};

/* 私有方法实现 --------------------------------------------------------------*/
static uint8_t MeterSwitch_BuildOnFrame(uint8_t *buf)
{
    memcpy(buf, s_onFrame, METER_FRAME_LEN);
    return METER_FRAME_LEN;
}

static uint8_t MeterSwitch_BuildOffFrame(uint8_t *buf)
{
    memcpy(buf, s_offFrame, METER_FRAME_LEN);
    return METER_FRAME_LEN;
}

static uint8_t MeterSwitch_BuildReadFrame(uint8_t *buf)
{
    memcpy(buf, s_readFrame, METER_READ_FRAME_LEN);
    return METER_READ_FRAME_LEN;
}

/* 通过 USART2 发送一帧（9600-9E-1，配置见 Core/Src/usart.c） */
static bool MeterSwitch_SendFrame(MeterSwitch_t *self, const uint8_t *buf, uint8_t len)
{
    (void)self;

    if (buf == 0 || len == 0)
    {
        return false;
    }

    return (HAL_UART_Transmit(&huart2, (uint8_t *)buf, len, 200U) == HAL_OK);
}

static bool MeterSwitch_On(MeterSwitch_t *self)
{
    uint8_t buf[METER_FRAME_LEN];
    uint8_t len = self->BuildOnFrame(buf);

    if (!self->Send(self, buf, len))
    {
        return false;                 /* 发送失败不改变状态 */
    }

    self->IsOn = true;
    return true;
}

static bool MeterSwitch_Off(MeterSwitch_t *self)
{
    uint8_t buf[METER_FRAME_LEN];
    uint8_t len = self->BuildOffFrame(buf);

    if (!self->Send(self, buf, len))
    {
        return false;                 /* 发送失败不改变状态 */
    }

    self->IsOn = false;
    return true;
}

static bool MeterSwitch_Read(MeterSwitch_t *self)
{
    uint8_t buf[METER_READ_FRAME_LEN];
    uint8_t len = self->BuildReadFrame(buf);

    return self->Send(self, buf, len);   /* 读命令不改变开关状态 */
}

static bool MeterSwitch_Toggle(MeterSwitch_t *self)
{
    return self->IsOn ? self->Off(self) : self->On(self);
}

static bool MeterSwitch_Get(MeterSwitch_t *self)
{
    return self->IsOn;
}

/* 由电表回包同步实际开关状态：只更新记录，不发送命令 */
static void MeterSwitch_SyncState(MeterSwitch_t *self, bool on)
{
    self->IsOn = on;
}

/* 构造函数 ------------------------------------------------------------------*/
void MeterSwitch_Init(MeterSwitch_t *sw)
{
    sw->IsOn          = false;        /* 初始分闸，smart_meter 上电时合闸 */

    sw->BuildOnFrame  = MeterSwitch_BuildOnFrame;
    sw->BuildOffFrame = MeterSwitch_BuildOffFrame;
    sw->BuildReadFrame = MeterSwitch_BuildReadFrame;
    sw->Send          = MeterSwitch_SendFrame;

    sw->On            = MeterSwitch_On;
    sw->Off           = MeterSwitch_Off;
    sw->Read          = MeterSwitch_Read;
    sw->Toggle        = MeterSwitch_Toggle;
    sw->Get           = MeterSwitch_Get;
    sw->SyncState     = MeterSwitch_SyncState;
}
