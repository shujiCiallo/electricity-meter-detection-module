/**
  ******************************************************************************
  * @file    lora_report.c
  * @brief   LoRa 平台上报应用模块实现：210/220 双协议组帧，共用发送接口
  *          210 帧逐字节对齐 Energy_Data_SendIOT-LG210-261214 bsp_DEV_Data_LORA_210()
  *          220 帧逐字节对齐 Energy_Data_SendIOT-LG210-261214 bsp_DEV_Data_LORA()
  ******************************************************************************
  */
#include "lora_report.h"
#include <string.h>

/* 220 协议固定帧头及默认数据模板（21 字节，采样字段运行时覆盖） */
static const uint8_t s_loraTpl220[21] =
{
    0x01, 0x46, 0x00, 0x00, 0x00, 0x07, 0x0E, 0x08,
    0x98, 0x00, 0x45, 0x00, 0x0B, 0x0C, 0x0D, 0x00,
    0x0F, 0x10, 0x00, 0x00, 0x55
};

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

/* 210 协议组帧：55 AA 00 节点 + 电表 Raw[3..18] + CRC16(高字节在前)，共 22 字节 */
static uint8_t LoraReport_BuildFrame210(LoraReport_t *self,
                                        const uint8_t *meterRaw,
                                        uint8_t *outFrame)
{
    uint8_t crc[2];

    outFrame[0] = 0x55U;
    outFrame[1] = 0xAAU;
    outFrame[2] = 0x00U;
    outFrame[3] = self->NodeAddr;

    memcpy(&outFrame[4], &meterRaw[3], 16U);          /* 原样携带 16 字节采样数据 */

    LoraReport_Crc16(outFrame, 20U, crc);             /* CRC 覆盖帧头 + 数据区 */
    outFrame[20] = crc[1];                            /* 高字节在前，与 energy 一致 */
    outFrame[21] = crc[0];

    return LORA_REPORT_FRAME_LEN_210;
}

/* 220 协议组帧：01 46 固定头 + 各路采样数据（各 2 字节）+ CRC16(低字节在前)，共 23 字节 */
static uint8_t LoraReport_BuildFrame220(const uint8_t *meterRaw, uint8_t *outFrame)
{
    uint8_t crc[2];

    memcpy(outFrame, s_loraTpl220, sizeof(s_loraTpl220));  /* 先拷贝固定模板 */

    outFrame[7]  = meterRaw[3];       /* 电压（大端，高字节在前） */
    outFrame[8]  = meterRaw[4];
    outFrame[9]  = meterRaw[5];       /* 电流 */
    outFrame[10] = meterRaw[6];
    outFrame[11] = meterRaw[7];       /* 有功功率 */
    outFrame[12] = meterRaw[8];
    outFrame[13] = meterRaw[9];       /* 功率因数 */
    outFrame[14] = meterRaw[10];
    outFrame[15] = meterRaw[11];      /* 频率 */
    outFrame[16] = meterRaw[12];
    outFrame[17] = meterRaw[15];      /* 电量（2 字节） */
    outFrame[18] = meterRaw[16];
    outFrame[19] = meterRaw[17];      /* 开关状态 */
    outFrame[20] = meterRaw[18];

    LoraReport_Crc16(outFrame, 21U, crc);             /* CRC 覆盖 21 字节数据区 */
    outFrame[21] = crc[0];                            /* 小端：低字节在前 */
    outFrame[22] = crc[1];

    return LORA_REPORT_FRAME_LEN_220;
}

/* 统一组帧接口：按当前协议分派到 210/220 组帧实现（接口复用） */
static uint8_t LoraReport_BuildFrame_Impl(LoraReport_t *self,
                                          const uint8_t *meterRaw,
                                          uint8_t *outFrame)
{
    if (self == 0 || meterRaw == 0 || outFrame == 0)
    {
        return 0U;
    }

    if (self->Protocol == LORA_REPORT_PROTOCOL_220)
    {
        return LoraReport_BuildFrame220(meterRaw, outFrame);
    }

    return LoraReport_BuildFrame210(self, meterRaw, outFrame);
}

/* 发送流程与协议无关：组帧后经 Lora 驱动发出 */
static bool LoraReport_SendFrame_Impl(LoraReport_t *self, const uint8_t *meterRaw)
{
    uint8_t frame[LORA_REPORT_FRAME_MAX_LEN];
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

static void LoraReport_SetProtocol_Impl(LoraReport_t *self, LoraReportProtocol_t protocol)
{
    if (self == 0)
    {
        return;
    }

    if (protocol == LORA_REPORT_PROTOCOL_210 || protocol == LORA_REPORT_PROTOCOL_220)
    {
        self->Protocol = protocol;
    }
}

static LoraReportProtocol_t LoraReport_GetProtocol_Impl(LoraReport_t *self)
{
    if (self == 0)
    {
        return LORA_REPORT_DEFAULT_PROTOCOL;
    }

    return self->Protocol;
}

void LoraReport_Init(LoraReport_t *report, Lora_t *lora)
{
    report->Lora       = lora;
    report->NodeAddr   = LORA_REPORT_NODE_ADDR;
    report->Protocol   = LORA_REPORT_DEFAULT_PROTOCOL;

    report->BuildFrame  = LoraReport_BuildFrame_Impl;
    report->SendFrame   = LoraReport_SendFrame_Impl;
    report->SetProtocol = LoraReport_SetProtocol_Impl;
    report->GetProtocol = LoraReport_GetProtocol_Impl;
}
