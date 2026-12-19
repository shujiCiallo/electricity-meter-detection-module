/**
  ******************************************************************************
  * @file    sound.h
  * @brief   蜂鸣器提示音与报警节拍模块（非阻塞，TIM1 10ms 时隙驱动）
  *          有源蜂鸣器音高固定，用 100% 占空比通断形成节拍：
  *            - 开机提示：三短一长节奏（约 860ms）
  *            - 按键提示：40ms 短鸣
  *            - 拉合闸确认：短-短两声（约 180ms）
  *            - 通讯故障：慢速"滴...滴..."（周期 1.2s，响 150ms）
  *            - 过压/过流：急促"滴滴滴"（周期 300ms，响 100ms）
  ******************************************************************************
  */
#ifndef __SOUND_H
#define __SOUND_H

#include "Beeper.h"
#include <stdint.h>

/* 蜂鸣器输出总开关：1=正常提示音/报警声；0=暂时静音（状态机照常运行但不驱动引脚） */
#ifndef SOUND_ENABLE
#define SOUND_ENABLE            0
#endif

#define SOUND_KEY_TICKS         4U    /* 按键短鸣 : 4 x 10ms = 40ms */

typedef enum
{
    SOUND_ALARM_NONE = 0,             /* 无报警背景音 */
    SOUND_ALARM_COMM,                 /* 通讯故障：慢速提示 */
    SOUND_ALARM_LIMIT                 /* 过压/过流：急促报警 */
} SoundAlarmMode_t;

typedef struct _Sound Sound_t;

/* 提示音对象：一个单音序列播放器 + 按键叠加短鸣 + 背景报警节拍 */
struct _Sound
{
    Beeper_t                *Beep;          /* 蜂鸣器对象 */
    volatile SoundAlarmMode_t AlarmMode;    /* 背景报警模式（主循环写，中断读） */
    volatile uint8_t         BgTick;        /* 背景节拍计数 0..119（10ms/拍） */
    volatile uint8_t         KeyBeepTicks;  /* 按键叠加短鸣剩余拍数 */
    const uint8_t           * volatile SeqPattern; /* 当前单音序列 [发声,间隔,...] 0=结束 */
    volatile uint8_t         SeqIndex;      /* 当前段下标：偶数=发声，奇数=间隔 */
    volatile uint8_t         SeqTicks;      /* 当前段剩余 10ms 拍数 */
    bool                     OutputOn;      /* 当前蜂鸣器驱动状态 */

    /* 方法（由 Sound_Init 绑定） */
    void (*Init)(Sound_t *self, Beeper_t *beep);
    void (*PlayBoot)(Sound_t *self);                 /* 开机三短一长提示音 */
    void (*PlayKey)(Sound_t *self);                  /* 按键短鸣 */
    void (*PlaySwitchAck)(Sound_t *self);            /* 拉合闸动作确认短-短音 */
    void (*SetAlarm)(Sound_t *self, SoundAlarmMode_t mode); /* 设置报警背景音 */
    void (*Tick)(Sound_t *self);                     /* TIM1 10ms 回调调用 */
};

/* 构造函数：绑定蜂鸣器对象，占空比设为 100% 以便通断成节拍 */
void Sound_Init(Sound_t *sound, Beeper_t *beep);

#endif /* __SOUND_H */
