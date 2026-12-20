/**
  ******************************************************************************
  * @file    lora_report.h
  * @brief   LoRa 平台上报应用模块：支持 210/220 两种协议帧并周期/触发发送
  *          统一对象接口（BuildFrame/SendFrame），协议可运行时切换，默认 220：
  *          210 协议（22 字节，沿用 Energy_Data_SendIOT-LG210-261214）：
  *            [0]     0x55 帧头1
  *            [1]     0xAA 帧头2
  *            [2]     0x00 固定
  *            [3]     节点地址（默认 0x0C，对应 energy 模板）
  *            [4..19] 电表原始回包 Raw[3..18]（电压/电流/功率/功率因数/频率/电量4B/开关2B）
  *            [20..21] CRC16-Modbus（高字节在前，覆盖 [0..19]）
  *          220 协议（23 字节，对应 energy bsp_DEV_Data_LORA）：
  *            [0]      从机地址 0x01
  *            [1]      功能码 0x46
  *            [2..6]   固定 00 00 00 07 0E
  *            [7..8]   电压 Raw[3..4]
  *            [9..10]  电流 Raw[5..6]
  *            [11..12] 有功功率 Raw[7..8]
  *            [13..14] 功率因数 Raw[9..10]
  *            [15..16] 频率 Raw[11..12]
  *            [17..18] 电量 Raw[15..16]（2 字节）
  *            [19..20] 开关状态 Raw[17..18]
  *            [21..22] CRC16-Modbus（低字节在前，覆盖 [0..20]）
  ******************************************************************************
  */
#ifndef __LORA_REPORT_H
#define __LORA_REPORT_H

#include "Lora.h"
#include "meter_rx.h"
#include <stdbool.h>
#include <stdint.h>

#define LORA_REPORT_FRAME_LEN_210   22U     /* 210 协议帧长度 */
#define LORA_REPORT_FRAME_LEN_220   23U     /* 220 协议帧长度 */
#define LORA_REPORT_FRAME_MAX_LEN   23U     /* 支持的最长帧（组帧缓存用） */
#define LORA_REPORT_NODE_ADDR       0x0CU   /* LG210 节点号（仅 210 协议使用） */
#define LORA_REPORT_METER_RAW_LEN   METER_RX_PACKET_SIZE  /* 输入电表原始帧长度 27 */


/* LoRa 上报协议类型 */
typedef enum
{
    LORA_REPORT_PROTOCOL_210 = 0U,  /* 210 模块：55 AA 00 节点 + Raw[3..18]，CRC 高字节在前 */
    LORA_REPORT_PROTOCOL_220 = 1U   /* 220 模块：01 46 固定头 + 各采样字段，CRC 低字节在前 */
} LoraReportProtocol_t;

/* 当前硬件选用的协议：芯片为 220 版本 */
#ifndef LORA_REPORT_DEFAULT_PROTOCOL
#define LORA_REPORT_DEFAULT_PROTOCOL LORA_REPORT_PROTOCOL_220
#endif

/* 默认协议帧长（日志打印用） */
#define LORA_REPORT_FRAME_LEN       ((LORA_REPORT_DEFAULT_PROTOCOL == LORA_REPORT_PROTOCOL_220) ? \
                                     LORA_REPORT_FRAME_LEN_220 : LORA_REPORT_FRAME_LEN_210)

typedef struct _LoraReport LoraReport_t;

/* LoRa 平台上报对象：协议组帧 + 调用硬件 LoRa 驱动发送 */
struct _LoraReport
{
    Lora_t              *Lora;      /* 底层 LoRa 驱动对象 */
    uint8_t              NodeAddr;  /* 210 帧节点地址，默认 LORA_REPORT_NODE_ADDR */
    LoraReportProtocol_t Protocol;  /* 当前协议（210/220），默认 LORA_REPORT_DEFAULT_PROTOCOL */

    /* 组帧：meterRaw 为 27 字节电表原始回包，outFrame 至少 LORA_REPORT_FRAME_MAX_LEN 字节，
       返回实际帧长（0=失败）；内部按 Protocol 分派 210/220 组帧实现 */
    uint8_t (*BuildFrame)(LoraReport_t *self, const uint8_t *meterRaw, uint8_t *outFrame);
    /* 组帧并经 LoRa 发送，true=发送成功（复用 BuildFrame，与协议无关） */
    bool (*SendFrame)(LoraReport_t *self, const uint8_t *meterRaw);
    /* 运行时切换协议（210/220） */
    void (*SetProtocol)(LoraReport_t *self, LoraReportProtocol_t protocol);
    /* 读取当前协议 */
    LoraReportProtocol_t (*GetProtocol)(LoraReport_t *self);
};

/* 构造函数：绑定 LoRa 驱动对象，协议默认使用 LORA_REPORT_DEFAULT_PROTOCOL（220） */
void LoraReport_Init(LoraReport_t *report, Lora_t *lora);

#endif /* __LORA_REPORT_H */
