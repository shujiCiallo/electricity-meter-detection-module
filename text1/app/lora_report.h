/**
  ******************************************************************************
  * @file    lora_report.h
  * @brief   LoRa 平台上报应用模块：复刻 energy 工程 210 协议帧并周期/触发发送
  *          帧格式（22 字节，沿用 Energy_Data_SendIOT-LG210-261214 bsp_DEV_Data_LORA_210）：
  *            [0]     0x55 帧头1
  *            [1]     0xAA 帧头2
  *            [2]     0x00 固定
  *            [3]     节点地址（默认 0x0C，对应 energy 模板）
  *            [4..19] 电表原始回包 Raw[3..18]（电压/电流/功率/功率因数/频率/电量4B/开关2B）
  *            [20..21] CRC16-Modbus（高字节在前，覆盖 [0..19]）
  ******************************************************************************/
#ifndef __LORA_REPORT_H
#define __LORA_REPORT_H

#include "Lora.h"
#include "meter_rx.h"
#include <stdbool.h>
#include <stdint.h>

#define LORA_REPORT_FRAME_LEN      22U     /* 210 协议帧长度 */
#define LORA_REPORT_NODE_ADDR      0x0CU   /* LG210 节点号（平台设备地址），沿用 energy 的 0x0C */
#define LORA_REPORT_METER_RAW_LEN  METER_RX_PACKET_SIZE  /* 输入电表原始帧长度 27 */

typedef struct _LoraReport LoraReport_t;

/* LoRa 平台上报对象：协议组帧 + 调用硬件 LoRa 驱动发送 */
struct _LoraReport
{
    Lora_t *Lora;      /* 底层 LoRa 驱动对象 */
    uint8_t NodeAddr;  /* 210 帧节点地址，默认 LORA_REPORT_NODE_ADDR */

    /* 组 210 帧：meterRaw 为 27 字节电表原始回包，outFrame 至少 22 字节，返回帧长(0=失败) */
    uint8_t (*BuildFrame)(LoraReport_t *self, const uint8_t *meterRaw, uint8_t *outFrame);
    /* 组帧并经 LoRa 发送，true=发送成功 */
    bool (*SendFrame)(LoraReport_t *self, const uint8_t *meterRaw);
};

/* 构造函数：绑定 LoRa 驱动对象，节点地址默认 0x0C */
void LoraReport_Init(LoraReport_t *report, Lora_t *lora);

#endif /* __LORA_REPORT_H */
