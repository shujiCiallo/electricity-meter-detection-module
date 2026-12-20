/**
  ******************************************************************************
  * @file    smart_meter.c
  * @brief   智能电表应用层控制器（门面）
  *          - 协调各 app 子模块：meter_ui 显示 / meter_alarm 故障与越限报警 /
  *            meter_limit 过压过流检测 / meter_rx 接收 / meter_switch 开关控制 /
  *            lora_report 平台上报 / sound 提示音与节拍
  *          - 看门狗：IWDG 约 3s，主循环每次 PollMeterData 开头喂狗，防程序卡死
  *          - TIM1 10ms 中断：推进软件 PWM 蜂鸣器与节拍、扫描三路按键消抖
  *          - 主循环：SmartMeter_ProcessKeys() 处理 K1 上翻 / K2 下翻 / K3 拉合闸，
  *            SmartMeter_PollMeterData() 周期读表、报警、上报
  *          - USART2 收到一帧电表数据后自动刷新当前 OLED 页面
  *          - 每 10s 将最近一帧有效电表数据经 UART5 LoRa 模块按 210 协议上报平台
  ******************************************************************************
  */
#include "smart_meter.h"
#include "usart.h"
#include "tim.h"
#include "Button.h"
#include "LED.h"
#include "meter_switch.h"
#include "meter_rx.h"
#include "meter_ui.h"
#include "meter_alarm.h"
#include "meter_limit.h"
#include "sound.h"
#include "lora_report.h"
#include "Beeper.h"
#include "Watchdog.h"
#include <stdio.h>

/* 私有宏定义 ***************************************************************/
#define METER_POLL_PERIOD_MS     3000U   /* 电表读命令发送周期 */
#define LORA_REPORT_PERIOD_MS   10000U   /* LoRa 平台上报周期(有有效数据才发) */
#define WATCHDOG_TIMEOUT_MS      3000U   /* 独立看门狗标称超时(ms) */

/* 私有变量 *****************************************************************/
static MeterUi_t    meterUi;          /* OLED 页面显示对象 */
static Button_t     k1;               /* K1(PC13)：下一页 */
static Button_t     k3;               /* K3(PB8)：电表开关翻转 */
static Button_t     k2;               /* K2(PB9)：上一页 */
static volatile uint8_t s_keyEvents = 0;  /* 消抖确认后的按键事件位图 */
static Led_t        led_r;            /* LED_R(PB6)：报警红灯 */
static Led_t        led_g;            /* LED_G(PB5)：合闸状态绿灯(亮=合闸,灭=分闸) */
static MeterSwitch_t meterSwitch;     /* 电表开关对象，命令帧经 USART2 发送 */
static MeterRx_t    meterRx;          /* 电表回包接收对象，USART2 空闲中断+DMA 接收 */
static MeterAlarm_t meterAlarm;       /* 通讯故障/越限报警状态机对象 */
static MeterLimit_t meterLimit;       /* 过压/过流越限检测对象 */
static Sound_t      sound;            /* 提示音与报警节拍对象 */
static Watchdog_t   watchdog;         /* 独立看门狗对象 */
static Lora_t       lora;             /* LoRa 模块对象(UART5 PC12/PD2) */
static LoraReport_t loraReport;       /* LoRa 上报对象（支持 210/220 协议，默认 220） */
static MeterData_t  s_meterData;      /* 最新电表数据缓存（含原始帧，供上报） */
static uint8_t      s_meterDataValid = 0;  /* 1=已收到至少一帧有效数据 */
static Beeper_t     beep;             /* 蜂鸣器(PC0)，三极管低电平导通：静音电平=高 */
static uint32_t     s_lastReportTick = 0;  /* 上次 LoRa 上报时刻 */

/* 私有函数 *****************************************************************/

/* 报警是否成立（传入 UI 作为 error/normal 显示依据：通讯故障或过压/过流） */
static uint8_t SmartMeter_AlarmActive(void)
{
	return meterAlarm.IsAlarmActive(&meterAlarm) ? 1U : 0U;
}

/* 用当前缓存数据与报警状态刷新当前页 */
static void SmartMeter_ShowCurrentPage(void)
{
	meterUi.Show(&meterUi, &s_meterData, s_meterDataValid, SmartMeter_AlarmActive());
}

/* 公有函数 *****************************************************************/

/**
  * @brief  应用层初始化：看门狗/UI/按键/LED/蜂鸣器/电表收发/LoRa 上报/报警，启动 TIM1 10ms 中断
  */
void SmartMeter_Init(void)
{
	uint32_t primask;

	printf("System boot, USART1 115200 ready\r\n");

	/* 先启动看门狗：后级初始化异常也能自动复位恢复（标称 3s，主循环喂狗） */
	Watchdog_Init(&watchdog, WATCHDOG_TIMEOUT_MS);
	printf("IWDG enabled: timeout about %ums\r\n", (unsigned)WATCHDOG_TIMEOUT_MS);

	MeterUi_Init(&meterUi);               /* 构造 UI 对象：绑定方法并检测/初始化 OLED */

	/* 三路按键：使用 CubeMX 生成的宏，均为低电平有效（按下接地，内部上拉） */
	Button_Init(&k1, K1_GPIO_Port, K1_Pin, BUTTON_ACTIVE_LOW);
	Button_Init(&k3, K3_GPIO_Port, K3_Pin, BUTTON_ACTIVE_LOW);
	Button_Init(&k2, K2_GPIO_Port, K2_Pin, BUTTON_ACTIVE_LOW);

	/* 两路 LED：红灯=报警，绿灯=合闸指示，均为低电平点亮（共阳接法） */
	Led_Init(&led_r, LED_R_GPIO_Port, LED_R_Pin, LED_ACTIVE_LOW);
	led_r.Off(&led_r);                    /* 正常无报警时红灯灭 */
	Led_Init(&led_g, LED_G_GPIO_Port, LED_G_Pin, LED_ACTIVE_LOW);
	led_g.Off(&led_g);                    /* 初始分闸指示：绿灯灭 */

	Beeper_Init(&beep, BEEP_GPIO_Port, BEEP_Pin, BEEPER_ACTIVE_LOW);  /* 低电平导通(三极管)：鸣叫=低，静音=高 */
	Sound_Init(&sound, &beep);            /* 提示音模块：100% 占空比通断成节拍 */
	printf("Beeper: active-low rhythm mode, duty %u%%, boot/key/alarm ready\r\n",
	       (unsigned)beep.GetDuty(&beep));

	MeterSwitch_Init(&meterSwitch);       /* 构造函数：绑定帧生成与发送方法 */
	if (meterSwitch.On(&meterSwitch))     /* 上电默认合闸，参考 ver1111 */
	{
		led_g.On(&led_g);                 /* 合闸命令已发：绿灯先指示合闸，后续按回包同步 */
		printf("Meter switch: ON (power-up)\r\n");
	}
	else
	{
		printf("Meter switch ON command FAILED\r\n");
	}

	if (!MeterRx_Init(&meterRx))      /* 启动 USART2 空闲中断+DMA 接收 */
	{
		printf("Meter RX start FAILED\r\n");
	}
	else
	{
		printf("Meter RX started\r\n");
	}

	MeterAlarm_Init(&meterAlarm, &led_r);   /* 故障/越限报警状态机对象，绑定报警红灯 */
	MeterLimit_Init(&meterLimit);           /* 过压/过流(功率)检测对象（编译期阈值+回差） */
	{
		uint32_t ovt = (uint32_t)(METER_LIMIT_OV_TRIP_V * 10.0f + 0.5f);
		uint32_t ovc = (uint32_t)(METER_LIMIT_OV_CLEAR_V * 10.0f + 0.5f);
		uint32_t oct = (uint32_t)(METER_LIMIT_OC_TRIP_W * 10.0f + 0.5f);
		uint32_t occ = (uint32_t)(METER_LIMIT_OC_CLEAR_W * 10.0f + 0.5f);

		printf("Limit thresholds%s: OV >%u.%uV clear <%u.%uV, OC(power) >%u.%uW clear <%u.%uW\r\n",
		       (METER_LIMIT_TEST_MODE != 0U) ? " [TEST]" : "",
		       (unsigned)(ovt / 10U), (unsigned)(ovt % 10U),
		       (unsigned)(ovc / 10U), (unsigned)(ovc % 10U),
		       (unsigned)(oct / 10U), (unsigned)(oct % 10U),
		       (unsigned)(occ / 10U), (unsigned)(occ % 10U));
	}

	/* LoRa 上报：UART5 已由 main() 中 MX_UART5_Init() 初始化（115200-8-N-1） */
	Lora_Init(&lora, &huart5);
	LoraReport_Init(&loraReport, &lora);
	s_meterDataValid  = 0U;
	s_lastReportTick  = HAL_GetTick();
	printf("LoRa ready: UART5 115200-8N1, protocol %s, report %us\r\n",
	       (loraReport.Protocol == LORA_REPORT_PROTOCOL_220) ? "220" : "210",
	       (unsigned)(LORA_REPORT_PERIOD_MS / 1000U));

	meterUi.SetPage(&meterUi, 0U, &s_meterData, s_meterDataValid, SmartMeter_AlarmActive());

	HAL_TIM_Base_Start_IT(&htim1);        /* 启动 TIM1 更新中断：10ms 时隙，软件 PWM/提示音节拍由此推进 */

	/* 初始化期间屏蔽按键中断事件（避免上电噪声误触发），再启动开机提示音 */
	primask = __get_PRIMASK();
	__disable_irq();
	s_keyEvents = 0U;
	__set_PRIMASK(primask);
	sound.PlayBoot(&sound);               /* 上电提示音：三短一长节奏(有源蜂鸣器节拍) */
}

/**
  * @brief  读取并清除按键事件位图
  * @retval 位图：SM_KEY_K1 / SM_KEY_K2 / SM_KEY_K3
  */
uint8_t SmartMeter_GetKeys(void)
{
	uint8_t keys;
	uint32_t primask = __get_PRIMASK();

	__disable_irq();                      /* 读-清过程关中断，防止丢事件 */
	keys = s_keyEvents;
	s_keyEvents = 0;
	__set_PRIMASK(primask);

	return keys;
}

/**
  * @brief  处理按键事件：K1 下一页(上翻)、K2 上一页(下翻)、K3 拉合闸
  * @note   每次按下都有短提示音；K3 命令发送成功再补"短-短"确认音并同步绿灯
  */
void SmartMeter_ProcessKeys(void)
{
	uint8_t keys = SmartMeter_GetKeys();

	if ((keys & SM_KEY_K1) != 0U)
	{
		sound.PlayKey(&sound);            /* 翻页按键提示声 */
		SmartMeter_ChangePage(1);
		printf("SW1 pressed -> page %u\r\n", (unsigned)SmartMeter_GetPage());
	}

	if ((keys & SM_KEY_K2) != 0U)
	{
		sound.PlayKey(&sound);            /* 翻页按键提示声 */
		SmartMeter_ChangePage(-1);
		printf("SW2 pressed -> page %u\r\n", (unsigned)SmartMeter_GetPage());
	}

	if ((keys & SM_KEY_K3) != 0U)
	{
		sound.PlayKey(&sound);            /* 按键提示声 */
		if (SmartMeter_ToggleMeterSwitch())
		{
			bool on = SmartMeter_IsMeterSwitchOn();

			if (on)
			{
				led_g.On(&led_g);         /* 绿灯亮=合闸 */
			}
			else
			{
				led_g.Off(&led_g);        /* 绿灯灭=分闸 */
			}
			SmartMeter_ShowCurrentPage(); /* 绿灯变化后立即刷新 OLED 开关状态 */
			sound.PlaySwitchAck(&sound);  /* 拉合闸动作确认音：短-短两声 */
			printf("SW3 pressed -> meter switch %s\r\n", on ? "ON" : "OFF");
		}
		else
		{
			printf("SW3 pressed -> meter switch command FAILED\r\n");
		}
	}
}

/**
  * @brief  获取当前页面索引
  */
uint8_t SmartMeter_GetPage(void)
{
	return meterUi.GetPage(&meterUi);
}

/**
  * @brief  循环切换页面：delta=+1 下一页，delta=-1 上一页
  * @note   到达边界后回绕：最后一页的下一页回到第 0 页；第 0 页的上一页到最后一页
  */
void SmartMeter_ChangePage(int8_t delta)
{
	meterUi.ChangePage(&meterUi, delta, &s_meterData, s_meterDataValid, SmartMeter_AlarmActive());
}

/**
  * @brief  定时器更新中断回调（TIM1, 10ms 时隙）
  * @note   每次调用推进软件 PWM 与提示音节拍，并做一次按键状态机扫描；
  *         不切页、不在中断里 printf
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
	if (htim->Instance != TIM1)
	{
		return;
	}

	beep.Tick(&beep);                    /* 10ms 时隙：软件 PWM 步进（100% 占空比下保持稳定导通） */
	sound.Tick(&sound);                  /* 10ms 时隙：推进开机/按键/报警节拍 */

	/* 每 10ms 扫描一次；只在"确认按下"的那一瞬间置位，避免按住连发 */
	if (k1.Scan(&k1) == BUTTON_EVT_DOWN)
	{
		s_keyEvents |= SM_KEY_K1;
	}
	if (k2.Scan(&k2) == BUTTON_EVT_DOWN)
	{
		s_keyEvents |= SM_KEY_K2;
	}
	if (k3.Scan(&k3) == BUTTON_EVT_DOWN)
	{
		s_keyEvents |= SM_KEY_K3;
	}
}

/**
  * @brief  LED 控制：绿灯翻转
  */
void SmartMeter_ToggleGreenLed(void)
{
	led_g.Toggle(&led_g);
}

/**
  * @brief  LED 控制：红灯翻转（保留接口，报警输出由 meter_alarm 独占）
  */
void SmartMeter_ToggleRedLed(void)
{
	led_r.Toggle(&led_r);
}

/**
  * @brief  SW3：翻转电表开关（经 USART2 发合/分闸命令）
  * @retval true=命令发送成功 false=发送失败（状态不变）
  */
bool SmartMeter_ToggleMeterSwitch(void)
{
	return meterSwitch.Toggle(&meterSwitch);
}

/**
  * @brief  读取当前电表开关状态（由电表回包同步）
  * @retval true=合闸 false=分闸
  */
bool SmartMeter_IsMeterSwitchOn(void)
{
	return meterSwitch.Get(&meterSwitch);
}

bool SmartMeter_IsCommFault(void)
{
	return meterAlarm.IsCommFault(&meterAlarm);
}

bool SmartMeter_IsLimitAlarm(void)
{
	return meterAlarm.IsLimitAlarm(&meterAlarm);
}

bool SmartMeter_IsAlarmActive(void)
{
	return meterAlarm.IsAlarmActive(&meterAlarm);
}

/**
  * @brief  周期请求电表数据、越限/通讯报警、刷新显示、LoRa 上报并喂狗（主循环调用）
  * @note   每 3 秒发一次读寄存器命令，收到 27 字节帧后解析并更新；
  *         每 10 秒将最近一帧有效数据经 LoRa(UART5) 发往平台（无有效数据则跳过）
  */
void SmartMeter_PollMeterData(void)
{
	static uint32_t lastRequest = 0;
	uint32_t now = HAL_GetTick();
	MeterData_t data;
	MeterAlarmEvent_t alarmEvt;

	watchdog.Feed(&watchdog);            /* 主循环存活喂狗（IWDG 约 3s） */

	meterUi.Poll(&meterUi);              /* 推进 OLED DMA 刷新（发送完成后补发挂起帧） */

	/* 每 3 秒发一次读请求；只有当前没有未完成的请求时才重新起算 4s 超时 */
	if ((uint32_t)(now - lastRequest) >= METER_POLL_PERIOD_MS)
	{
		lastRequest = now;
		meterAlarm.RequestSent(&meterAlarm, now);
		if (!meterSwitch.Read(&meterSwitch))
		{
			printf("Meter read request FAILED\r\n");
		}
	}

	/* 收到完整帧：更新缓存、同步开关状态/绿灯、越限检测、解除通讯故障、刷新页面 */
	if (meterRx.Take(&meterRx, &data))
	{
		uint8_t prevComm  = meterAlarm.IsCommFault(&meterAlarm) ? 1U : 0U;
		uint8_t prevLimit = meterAlarm.IsLimitAlarm(&meterAlarm) ? 1U : 0U;
		uint8_t flags;

		s_meterData = data;               /* 缓存真实数据（含原始帧），供 OLED/上报读取 */
		s_meterDataValid = 1U;

		/* 用实际回包的拉合闸状态同步软件状态与绿灯，避免脱步 */
		meterSwitch.SyncState(&meterSwitch, (data.SwitchState != 0U));
		if (data.SwitchState != 0U)
		{
			led_g.On(&led_g);             /* 绿灯亮=合闸 */
		}
		else
		{
			led_g.Off(&led_g);            /* 绿灯灭=分闸 */
		}

		meterAlarm.DataReceived(&meterAlarm);   /* 收到有效帧：清除等待与通讯故障 */

		/* 过压/过流(功率>16W)越限检测（带迟滞），结果交给报警状态机统一驱动红灯/声音 */
		flags = meterLimit.Update(&meterLimit, data.Voltage, data.Power);
		meterAlarm.SetLimit(&meterAlarm, (flags != 0U) ? true : false);

		if ((prevComm != 0U) && !meterAlarm.IsCommFault(&meterAlarm))
		{
			printf("Meter communication recovered\r\n");
		}
		if ((flags != 0U) && (prevLimit == 0U))
		{
			printf("ALARM: over-limit (%s%s)\r\n",
			       ((flags & METER_LIMIT_FLAG_OV) != 0U) ? "OV" : "",
			       ((flags & METER_LIMIT_FLAG_OC) != 0U) ?
			       (((flags & METER_LIMIT_FLAG_OV) != 0U) ? "+OC" : "OC") : "");
		}
		else if ((flags == 0U) && (prevLimit != 0U))
		{
			printf("Alarm cleared: voltage/power back in range\r\n");
		}

		{
			uint32_t v = (uint32_t)(data.Voltage     * 10.0f  + 0.5f);
			uint32_t c = (uint32_t)(data.Current     * 100.0f + 0.5f);
			uint32_t w = (uint32_t)(data.Power       + 0.5f);
			uint32_t q = (uint32_t)(data.PowerFactor * 100.0f + 0.5f);
			uint32_t f = (uint32_t)(data.Frequency   * 100.0f + 0.5f);
			uint32_t e = (uint32_t)(data.Energy      * 100.0f + 0.5f);
			printf("voltage: %u.%uV, current: %u.%02uA, power: %uw, pf: %u.%02u, freq: %u.%02uHz, energy: %u.%02ukW/h, sw_status: %d\r\n",
			       (unsigned)(v / 10), (unsigned)(v % 10),
			       (unsigned)(c / 100), (unsigned)(c % 100), (unsigned)w,
			       (unsigned)(q / 100), (unsigned)(q % 100),
			       (unsigned)(f / 100), (unsigned)(f % 100),
			       (unsigned)(e / 100), (unsigned)(e % 100),
			       (int)data.SwitchState);
		}

		SmartMeter_ShowCurrentPage();     /* 数据更新后刷新当前 OLED 页面 */
	}

	/* LoRa 平台上报：固定每 10s 一个上报时隙；尚未收到有效数据则跳过本次 */
	if ((uint32_t)(now - s_lastReportTick) >= LORA_REPORT_PERIOD_MS)
	{
		s_lastReportTick = now;
		if (s_meterDataValid)
		{
			if (loraReport.SendFrame(&loraReport, s_meterData.Raw))
			{
				printf("LoRa report sent (%u bytes, protocol %s)\r\n",
				       (unsigned)((loraReport.Protocol == LORA_REPORT_PROTOCOL_220) ?
				                  LORA_REPORT_FRAME_LEN_220 : LORA_REPORT_FRAME_LEN_210),
				       (loraReport.Protocol == LORA_REPORT_PROTOCOL_220) ? "220" : "210");
			}
			else
			{
				printf("LoRa report FAILED\r\n");
			}
		}
	}

	/* 报警状态机：非阻塞推进（4s 超时、红灯闪烁）；通讯故障成立时强制跳报警页 */
	alarmEvt = meterAlarm.Poll(&meterAlarm, now);
	if (alarmEvt == METER_ALARM_EVT_PAGE)
	{
		printf("Meter timeout: no reply in %us -> communication fault\r\n",
		       (unsigned)(METER_ALARM_TIMEOUT_MS / 1000U));
		meterUi.SetPage(&meterUi, METER_UI_PAGE_ALARM,
		                &s_meterData, s_meterDataValid, SmartMeter_AlarmActive());
	}

	/* 声音模式同步：通讯故障慢滴 > 越限急促鸣 > 无背景报警音 */
	if (meterAlarm.IsCommFault(&meterAlarm))
	{
		sound.SetAlarm(&sound, SOUND_ALARM_COMM);
	}
	else if (meterAlarm.IsLimitAlarm(&meterAlarm))
	{
		sound.SetAlarm(&sound, SOUND_ALARM_LIMIT);
	}
	else
	{
		sound.SetAlarm(&sound, SOUND_ALARM_NONE);
	}
}
