/**
  ******************************************************************************
  * @file    meter_switch.h
  * @brief   电表开关应用模块（采用与 Button_t / Led_t 一致的对象风格）
  *          通过 USART2(PA2/PA3) 发送参考 ver1111 的合闸/分闸命令帧
  ******************************************************************************
  */
#ifndef __METER_SWITCH_H
#define __METER_SWITCH_H

#include <stdbool.h>
#include <stdint.h>

typedef struct _MeterSwitch MeterSwitch_t;

/* 电表开关对象：帧构造与发送通过函数指针暴露，便于替换底层实现 */
struct _MeterSwitch
{
    bool IsOn;                                      /* 软件记录的开关状态 true=合闸 */

    uint8_t (*BuildOnFrame)(uint8_t *buf);           /* 生成合闸命令帧，返回字节数 */
    uint8_t (*BuildOffFrame)(uint8_t *buf);          /* 生成分闸命令帧，返回字节数 */
    uint8_t (*BuildReadFrame)(uint8_t *buf);         /* 生成读寄存器命令帧，返回字节数 */
    bool (*Send)(MeterSwitch_t *self, const uint8_t *buf, uint8_t len); /* USART2 发送 */

    bool (*On)(MeterSwitch_t *self);                 /* 合闸 */
    bool (*Off)(MeterSwitch_t *self);                /* 分闸 */
    bool (*Read)(MeterSwitch_t *self);               /* 请求电表上报数据 */
    bool (*Toggle)(MeterSwitch_t *self);             /* 开/关翻转 */
    bool (*Get)(MeterSwitch_t *self);                /* 读取当前状态 */
    void (*SyncState)(MeterSwitch_t *self, bool on); /* 由实际回包同步开关状态（不发命令） */
};

/* 构造函数：绑定方法并置初始状态为分闸，由 smart_meter 上电时合闸 */
void MeterSwitch_Init(MeterSwitch_t *sw);

#endif /* __METER_SWITCH_H */
