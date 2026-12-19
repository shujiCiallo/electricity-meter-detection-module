/**
  ******************************************************************************
  * @file    sound.c
  * @brief   提示音与报警节拍实现
  *          所有输出都经 Beeper_t 的 On/Off 控制（100% 占空比=持续导通/断开）
  ******************************************************************************
  */
#include "sound.h"
#include "Beeper.h"

/* 单音序列：[发声拍数, 间隔拍数, ... , 0 结束]，每拍 10ms
   偶数下标=发声段，奇数下标=间隔段，末尾 0 结束序列 */
static const uint8_t s_bootPattern[] = { 10U, 8U, 10U, 8U, 10U, 10U, 30U, 0U };
static const uint8_t s_ackPattern[]  = { 4U, 4U, 8U, 0U };

/* 启动一个新单音序列（主循环调用，需与 TIM1 中断互斥） */
static void Sound_StartSeq(Sound_t *self, const uint8_t *pattern)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    self->SeqPattern = pattern;
    self->SeqIndex   = 0U;
    self->SeqTicks   = pattern[0];
    __set_PRIMASK(primask);
}

static void Sound_Init_Impl(Sound_t *self, Beeper_t *beep)
{
    self->Beep         = beep;
    self->AlarmMode    = SOUND_ALARM_NONE;
    self->BgTick       = 0U;
    self->KeyBeepTicks = 0U;
    self->SeqPattern   = 0;
    self->SeqIndex     = 0U;
    self->SeqTicks     = 0U;
    self->OutputOn     = false;

    if (beep != 0)
    {
        beep->SetDuty(beep, BEEPER_PWM_DUTY_MAX);   /* 100% 占空比：On 低电平持续鸣叫，Off 高电平静音 */
        beep->Off(beep);
    }
}

static void Sound_PlayBoot_Impl(Sound_t *self)
{
    Sound_StartSeq(self, s_bootPattern);
}

static void Sound_PlayKey_Impl(Sound_t *self)
{
    self->KeyBeepTicks = SOUND_KEY_TICKS;
}

static void Sound_PlaySwitchAck_Impl(Sound_t *self)
{
    Sound_StartSeq(self, s_ackPattern);
}

/* 设置背景报警音：模式变化时归零节拍计数，让提示音从"响"开始 */
static void Sound_SetAlarm_Impl(Sound_t *self, SoundAlarmMode_t mode)
{
    if (self->AlarmMode != mode)
    {
        self->AlarmMode = mode;
        self->BgTick    = 0U;
    }
}

/* 10ms 节拍推进：计算单音序列/按键短鸣/背景报警三路叠加输出 */
static void Sound_Tick_Impl(Sound_t *self)
{
    uint8_t seqOn = 0U;
    uint8_t bgOn  = 0U;
    uint8_t keyOn;
    uint8_t wantOn;

    /* 1) 单音序列推进（开机提示 / 拉合闸确认） */
    if (self->SeqPattern != 0)
    {
        if (self->SeqTicks == 0U)
        {
            uint8_t next;

            self->SeqIndex++;
            next = self->SeqPattern[self->SeqIndex];
            if (next == 0U)
            {
                self->SeqPattern = 0;       /* 序列结束 */
                self->SeqIndex   = 0U;
            }
            else
            {
                self->SeqTicks = next;
            }
        }
        if (self->SeqPattern != 0)
        {
            seqOn = ((self->SeqIndex & 1U) == 0U) ? 1U : 0U;   /* 偶数段发声 */
            self->SeqTicks--;
        }
    }

    /* 2) 背景报警节拍（120 拍 = 1.2s 循环） */
    if (self->AlarmMode == SOUND_ALARM_COMM)
    {
        if (self->BgTick < 15U)                 /* 响 150ms */
        {
            bgOn = 1U;
        }
    }
    else if (self->AlarmMode == SOUND_ALARM_LIMIT)
    {
        if ((self->BgTick % 30U) < 10U)         /* 每 300ms 响 100ms */
        {
            bgOn = 1U;
        }
    }

    if (self->AlarmMode != SOUND_ALARM_NONE)
    {
        self->BgTick++;
        if (self->BgTick >= 120U)
        {
            self->BgTick = 0U;
        }
    }
    else
    {
        self->BgTick = 0U;
    }

    /* 3) 按键短鸣叠加（不打断开机/确认序列） */
    keyOn = (self->KeyBeepTicks > 0U) ? 1U : 0U;
    if (self->KeyBeepTicks > 0U)
    {
        self->KeyBeepTicks--;
    }

    /* 4) 三路合并后驱动蜂鸣器，只在状态变化时写 GPIO */
    wantOn = ((seqOn != 0U) || (keyOn != 0U) || (bgOn != 0U)) ? 1U : 0U;
#if (SOUND_ENABLE == 0U)
    wantOn = 0U;                       /* 暂时关闭蜂鸣器输出：保持静音电平 */
#endif
    if ((wantOn != 0U) != self->OutputOn)
    {
        self->OutputOn = (wantOn != 0U);
        if (self->Beep != 0)
        {
            if (self->OutputOn)
            {
                self->Beep->On(self->Beep);
            }
            else
            {
                self->Beep->Off(self->Beep);
            }
        }
    }
}

/* 构造函数 ------------------------------------------------------------------*/
void Sound_Init(Sound_t *sound, Beeper_t *beep)
{
    sound->Beep         = beep;
    sound->AlarmMode    = SOUND_ALARM_NONE;
    sound->BgTick       = 0U;
    sound->KeyBeepTicks = 0U;
    sound->SeqPattern   = 0;
    sound->SeqIndex     = 0U;
    sound->SeqTicks     = 0U;
    sound->OutputOn     = false;

    sound->Init          = Sound_Init_Impl;
    sound->PlayBoot      = Sound_PlayBoot_Impl;
    sound->PlayKey       = Sound_PlayKey_Impl;
    sound->PlaySwitchAck = Sound_PlaySwitchAck_Impl;
    sound->SetAlarm      = Sound_SetAlarm_Impl;
    sound->Tick          = Sound_Tick_Impl;

    sound->Init(sound, beep);
}
