/**
  ******************************************************************************
  * @file    lora_report.c
  * @brief   LoRa 平台上报应用模块实现
  *          210 帧字段与 CRC 顺序与 energy 工程 bsp_Control.c 中
  *          bsp_DEV_Data_LORA_210() 保持逐字节一致
  ******************************************************************************/
#include "lora_report.h"
#include <string.h>

/* Modbus CRC-16（多项式 0xA001，初始值 0xFFFF），crcOut[0]=低字节 crcOut[1]=高字节 */
static void LoraReport_Crc16(const uint8_t *data, uint16_t len, uint8_t crcOut[2])
{
    uint16_t crc = 0xFFFFU;
    uint16_t i;
    uint8_t  j;

    for (i = 0U; i < len; i++)
    {
        crc ^= data[i];
        for (j = 0U; j < 8U; j++)
        {
            if (crc & 0x0001U)
            {
                crc = (uint16_t)((crc >> 1) ^ 0xA001U);
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    crcOut[0] = (uint8_t)(crc & 0xFFU);
    crcOut[1] = (uint8_t)((crc >> 8) & 0xFFU);
}

/* 组 210 协议帧：55 AA 00 节点 + 电表 Raw[3..18] + CRC16(高字节在前) */
static uint8_t LoraReport_BuildFrame_Impl(LoraReport_t *self,
                                          const uint8_t *meterRaw,
                                          uint8_t *outFrame)
{
    uint8_t crc[2];

    if (self == 0 || meterRaw == 0 || outFrame == 0)
    {
        return 0U;
    }

    outFrame[0] = 0x55U;
    outFrame[1] = 0xAAU;
    outFrame[2] = 0x00U;
    outFrame[3] = self->NodeAddr;

    memcpy(&outFrame[4], &meterRaw[3], 16U);          /* 原样携带 16 字节采样数据 */

    LoraReport_Crc16(outFrame, 20U, crc);             /* CRC 覆盖帧头 + 数据区 */
    outFrame[20] = crc[1];                            /* 高字节在前，与 energy 一致 */
    outFrame[21] = crc[0];

    return LORA_REPORT_FRAME_LEN;
}

static bool LoraReport_SendFrame_Impl(LoraReport_t *self, const uint8_t *meterRaw)
{
    uint8_t frame[LORA_REPORT_FRAME_LEN];
    uint8_t len;

    if (self == 0 || self->Lora == 0)
    {
        return false;
    }

    len = self->BuildFrame(self, meterRaw, frame);
    if (len == 0U)
    {
        return false;
    }

    return self->Lora->Send(self->Lora, frame, len);
}

void LoraReport_Init(LoraReport_t *report, Lora_t *lora)
{
    report->Lora       = lora;
    report->NodeAddr   = LORA_REPORT_NODE_ADDR;

    report->BuildFrame = LoraReport_BuildFrame_Impl;
    report->SendFrame  = LoraReport_SendFrame_Impl;
}
