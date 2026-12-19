/**
  ******************************************************************************
  * @file    smart_meter.c
  * @brief   智能电表应用层程序
  *          - TIM1 50us 中断：推进软件 PWM(1kHz) 蜂鸣器；每 20 个时隙(1ms)做一次三路按键消抖
  *          - main 循环：读取事件、printf 按键信息、K1(下一页) / K2(上一页)，K3(电表开关翻转)
  *          - 页面0: 学生信息   页面1: 电压/电流/总功率（电表真实数据）
  *            页面2: 功率因素/频率/电量（电表真实数据）
  *            页面3: 报警页（第二行 error / 正常提示，第四行开关状态）   页面4: image_miyan 图片
  *          - USART2 收到一帧电表数据后自动刷新当前 OLED 页面
  *          - 发读指令后 10s 无回包：LED_R 闪 2s(每 0.4s 翻转) -> 蜂鸣一次 -> 强制跳报警页
  ******************************************************************************
  */
#include "smart_meter.h"
#include "tim.h"
#include "OLED.h"
#include "Button.h"
#include "LED.h"
#include "meter_switch.h"
#include "meter_rx.h"
#include "Beeper.h"
#include <stdlib.h>
#include <stdio.h>


/* 私有宏定义 ***************************************************************/
#define PAGE_MAX        5             /* 显示页面总数 */
#define PAGE_ALARM      3             /* 报警页索引 */

/* 报警状态机 */
#define ALARM_IDLE      0             /* 正常 */
#define ALARM_BLINK     1             /* LED_R 闪烁中 */
#define ALARM_BEEP      2             /* 蜂鸣中 */
#define ALARM_DONE      3             /* 已报警，停留在报警页 */

/* 报警时序参数（ms） */
#define METER_REPLY_TIMEOUT_MS   10000U   /* 发读指令后 10s 无回包即报警 */
#define ALARM_BLINK_TOTAL_MS      2000U   /* 红灯闪烁总时长 */
#define ALARM_BLINK_STEP_MS        400U   /* 红灯翻转间隔（亮/灭各 0.4s） */
#define ALARM_BEEP_MS              500U   /* 蜂鸣时长 */
#define BEEPER_BOOT_BEEP_MS         80U   /* 上电自检鸣叫时长(ms)，置 0 关闭 */
#define BEEPER_DUTY_PERCENT         10U   /* 蜂鸣器 PWM 占空比(%)：10% */
#define TIM1_TICK_DIV_1MS           20U   /* 20 x 50us = 1ms：按键扫描节拍分频 */


/* 私有变量 *****************************************************************/
static uint8_t  PageIndex  = 0;       /* 当前页面索引 0..PAGE_MAX-1 */
static uint8_t  OledOk     = 0;       /* OLED 检测结果：1=检测到 0=未检测到 */
static Button_t k1;                   /* K1(PC13)：下一页 */
static Button_t k3;                   /* K3(PB8)：示例按键（仅打印） */
static Button_t k2;                   /* K2(PB9)：上一页 */
static volatile uint8_t s_keyEvents = 0;  /* 消抖确认后的按键事件位图 */
static Led_t led_r;                  /* LED_R(PB6) */
static Led_t led_g;                  /* LED_G(PB5) */
static MeterSwitch_t meterSwitch;    /* 电表开关对象，命令帧经 USART2 发送 */
static MeterRx_t meterRx;            /* 电表回包接收对象，USART2 中断接收 */
static MeterData_t s_meterData;      /* 最新电表数据缓存（主循环 Take 后更新） */
static uint8_t s_meterDataValid = 0; /* 1=已收到至少一帧有效数据 */
static Beeper_t beep;                /* 蜂鸣器(PC0)，报警时鸣叫一次 */
static volatile uint8_t s_alarmState = ALARM_IDLE;   /* 报警状态机，TIM 中断也会读取 */
static uint32_t s_alarmStart = 0;    /* 当前报警阶段起始时刻 */
static uint32_t s_alarmTick  = 0;    /* 红灯翻转时刻 */
static uint8_t  s_readPending = 0;   /* 1=已发读请求，等待回包 */
static uint32_t s_readRequestTick = 0;/* 读请求发出时刻，用于 10s 超时 */


/* 私有函数 *****************************************************************/

/**
  * @brief  页面0：学生信息
  */
static void Page_Student(void)
{
	OLED_ShowString(1, 1, "郑锦康");
	OLED_ShowString(2, 1, "202410088101");
}

/**
  * @brief  页面1：电压 / 电流 / 总功率（电表真实数据）
  */
static void Page_Electric(void)
{
	char buf[22];
	uint32_t v, c, p;

	if (!s_meterDataValid)
	{
		OLED_ShowString(1, 1, "电压:---.-V");
		OLED_ShowString(2, 1, "电流:--.--A");
		OLED_ShowString(3, 1, "功率:----W");
		return;
	}

	/* newlib-nano 不支持 %f，改为整数拆分：x10 / x100 后拆分显示 */
	v = (uint32_t)(s_meterData.Voltage * 10.0f + 0.5f);   /* 电压 x10 */
	c = (uint32_t)(s_meterData.Current * 100.0f + 0.5f);  /* 电流 x100 */
	p = (uint32_t)(s_meterData.Power + 0.5f);             /* 功率取整 */

	sprintf(buf, "电压:%u.%uV", (unsigned)(v / 10), (unsigned)(v % 10));
	OLED_ShowString(1, 1, buf);
	sprintf(buf, "电流:%u.%02uA", (unsigned)(c / 100), (unsigned)(c % 100));
	OLED_ShowString(2, 1, buf);
	sprintf(buf, "功率:%uW", (unsigned)p);
	OLED_ShowString(3, 1, buf);
}

/**
  * @brief  页面2：功率因素 / 频率 / 电量（电表真实数据；开关状态已移到报警页）
  */
static void Page_Param(void)
{
	char buf[22];
	uint32_t pf, f, e;

	if (!s_meterDataValid)
	{
		OLED_ShowString(1, 1, "功率因素: ---");
		OLED_ShowString(2, 1, "频率:--.--Hz");
		OLED_ShowString(3, 1, "电量:--.--kWh");
		return;
	}

	/* 同样避开 %f：功率因数 x100（OLED 一行放不下 3 位小数），频率/电量 x100 */
	pf = (uint32_t)(s_meterData.PowerFactor * 100.0f + 0.5f);
	f  = (uint32_t)(s_meterData.Frequency  * 100.0f  + 0.5f);
	e  = (uint32_t)(s_meterData.Energy     * 100.0f  + 0.5f);

	sprintf(buf, "功率因素:%u.%02u", (unsigned)(pf / 100), (unsigned)(pf % 100));
	OLED_ShowString(1, 1, buf);
	sprintf(buf, "频率:%u.%02uHz", (unsigned)(f / 100), (unsigned)(f % 100));
	OLED_ShowString(2, 1, buf);
	sprintf(buf, "电量:%u.%02ukWh", (unsigned)(e / 100), (unsigned)(e % 100));
	OLED_ShowString(3, 1, buf);
}

/**
  * @brief  页面3：报警页（第二行显示报警状态，第四行显示开关状态）
  * @note   报警时由 SmartMeter_PollMeterData 强制跳转到本页
  */
static void Page_Alarm(void)
{
	char buf[22];

	OLED_ShowString(1, 1, "Meter Status");
	if (s_alarmState != ALARM_IDLE)
	{
		OLED_ShowString(2, 1, "error");      /* 10s 无回包报警 */
	}
	else
	{
		OLED_ShowString(2, 1, "normal");
	}

	/* 开关状态是状态量：显示 ON/OFF，避免把 0x55/0xAA 打印成 85/170 等多位数字 */
	sprintf(buf, "switch:%s", s_meterData.SwitchState ? "ON" : "OFF");
	OLED_ShowString(4, 1, buf);
}

/**
  * @brief  页面4：image_miyan
  */
static void Page_Image(void)
{
	OLED_ShowImage(1, 1, 128, 64, image_miyan[0]);
}

/**
  * @brief  刷新当前页面（由 main 循环调用，避免在中断里做 I2C 操作）
  */
static void SmartMeter_ShowPage(void)
{
	if (!OledOk)
	{
		return;                       /* OLED 未接入，跳过显示 */
	}

	OLED_Clear();
	switch (PageIndex)
	{
	case 0: Page_Student();  break;
	case 1: Page_Electric(); break;
	case 2: Page_Param();    break;
	case 3: Page_Alarm();    break;
	case 4: Page_Image();    break;
	default: break;
	}
}


/* 公有函数 *****************************************************************/

/**
  * @brief  应用层初始化：OLED 检测、三路按键、蜂鸣器软件 PWM、启动 TIM1 50us 中断
  */
void SmartMeter_Init(void)
{
	/* USART1 已由 main() 中 MX_USART1_UART_Init() 初始化，printf 可直接使用 */
	printf("System boot, USART1 115200 ready\r\n");

	OledOk = OLED_Check();                /* 检测 OLED 设备（I2C 应答探测） */
	srand(HAL_GetTick() ^ 0x20241008);   /* 随机种子 */

	if (OledOk)
	{
		printf("OLED device detected\r\n");
		OLED_Init();
		OLED_Clear();
	}
	else
	{
		printf("OLED device NOT detected! Check wiring(SCL=PB10,SDA=PB11)\r\n");
	}

	/* 三路按键：使用 CubeMX 生成的宏，均为低电平有效（按下接地，内部上拉） */
	Button_Init(&k1, K1_GPIO_Port, K1_Pin, BUTTON_ACTIVE_LOW);
	Button_Init(&k3, K3_GPIO_Port, K3_Pin, BUTTON_ACTIVE_LOW);
	Button_Init(&k2, K2_GPIO_Port, K2_Pin, BUTTON_ACTIVE_LOW);

	/* 两路 LED：使用 CubeMX 生成的宏，均为低电平点亮（共阳接法） */
	Led_Init(&led_r, LED_R_GPIO_Port, LED_R_Pin, LED_ACTIVE_LOW);
	led_r.On(&led_r);                   /* LED_R default ON at power-up */
	Led_Init(&led_g, LED_G_GPIO_Port, LED_G_Pin, LED_ACTIVE_LOW);
	led_g.On(&led_g);                   /* LED_G default ON at power-up */
	Beeper_Init(&beep, BEEP_GPIO_Port, BEEP_Pin, BEEPER_ACTIVE_HIGH);  /* PWM 有效电平=高；低电平触发改 BEEPER_ACTIVE_LOW */
	beep.SetDuty(&beep, BEEPER_DUTY_PERCENT);    /* 设置 PWM 占空比 10% */
	printf("Beeper: soft-PWM 1kHz, duty %u%%\r\n", (unsigned)beep.GetDuty(&beep));  /* 读取占空比回显 */

	MeterSwitch_Init(&meterSwitch);       /* 构造函数：绑定帧生成与发送方法 */
	if (meterSwitch.On(&meterSwitch))     /* 上电默认合闸，参考 ver1111 */
	{
		printf("Meter switch: ON (power-up)\r\n");
	}
	else
	{
		printf("Meter switch ON command FAILED\r\n");
	}

	if (!MeterRx_Init(&meterRx))      /* 启动 USART2 单字节中断接收 */
	{
		printf("Meter RX start FAILED\r\n");
	}
	else
	{
		printf("Meter RX started\r\n");
	}

	PageIndex = 0;
	SmartMeter_ShowPage();                /* 上电显示第 0 页 */

	HAL_TIM_Base_Start_IT(&htim1);        /* 启动 TIM1 更新中断：50us 时隙，软件 PWM 由此推进 */

	if (BEEPER_BOOT_BEEP_MS > 0U)
	{
		beep.On(&beep);                    /* 上电自检：按 10% 占空比 PWM 鸣叫，确认蜂鸣器硬件可用 */
		HAL_Delay(BEEPER_BOOT_BEEP_MS);
		beep.Off(&beep);
	}
}

/**
  * @brief  读取并清除按键事件位图（main 循环调用）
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
  * @brief  获取当前页面索引
  */
uint8_t SmartMeter_GetPage(void)
{
	return PageIndex;
}

/**
  * @brief  循环切换页面：delta=+1 下一页，delta=-1 上一页
  * @note   到达边界后回绕：最后一页的下一页回到第 0 页；第 0 页的上一页到最后一页
  */
void SmartMeter_ChangePage(int8_t delta)
{
	int16_t next = (int16_t)PageIndex + delta;

	if (next >= PAGE_MAX)
	{
		next = 0;                         /* 越过末页 -> 回到首页 */
	}
	else if (next < 0)
	{
		next = PAGE_MAX - 1;              /* 低于首页 -> 跳到末页 */
	}

	PageIndex = (uint8_t)next;
	SmartMeter_ShowPage();
}

/**
  * @brief  定时器更新中断回调（TIM1, 50us 时隙）
  * @note   每个时隙调用 beep.Tick() 推进软件 PWM(1kHz) 蜂鸣器；
  *         每 TIM1_TICK_DIV_1MS 个时隙(1ms)做一次按键状态机扫描；
  *         不切页、不在中断里 printf
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
	uint8_t anyPressed;
	static uint8_t lastAnyPressed = 0;
	static uint8_t slotCount = 0;

	if (htim->Instance != TIM1)
	{
		return;
	}

	beep.Tick(&beep);                    /* 50us 时隙：软件 PWM 步进（1kHz，占空比 10%） */

	slotCount++;
	if (slotCount < TIM1_TICK_DIV_1MS)   /* 1ms 节拍未到，继续返回 */
	{
		return;
	}
	slotCount = 0;

	/* 每 1ms 扫描一次；只在"确认按下"的那一瞬间置位，避免按住连发 */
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

	/* 任意按键按下 -> LED_R 熄灭；松开 -> LED_R 点亮（读实时电平，带缓存避免频繁写 GPIO）
	   报警闪烁期间 LED_R 由报警状态机独占，跳过按键联动，避免打断闪烁 */
	if (s_alarmState == ALARM_IDLE)
	{
		anyPressed = (k1.IsPressed(&k1) || k2.IsPressed(&k2) || k3.IsPressed(&k3)) ? 1 : 0;
		if (anyPressed != lastAnyPressed)
		{
			lastAnyPressed = anyPressed;
			if (anyPressed)
			{
				led_r.Off(&led_r);
			}
			else
			{
				led_r.On(&led_r);
			}
		}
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
  * @brief  LED 控制：红灯翻转（保留接口，当前未使用）
  */
void SmartMeter_ToggleRedLed(void)
{
	led_r.Toggle(&led_r);
}

/**
  * @brief  SW3：翻转电表开关（经 USART2 发分/合闸命令）
  * @retval true=命令发送成功 false=发送失败（状态不变）
  */
bool SmartMeter_ToggleMeterSwitch(void)
{
	return meterSwitch.Toggle(&meterSwitch);
}

/**
  * @brief  读取当前电表开关状态
  * @retval true=合闸 false=分闸
  */
bool SmartMeter_IsMeterSwitchOn(void)
{
	return meterSwitch.Get(&meterSwitch);
}

/**
  * @brief  周期请求电表数据并打印解析结果（主循环调用）
  * @note   每 3 秒发一次读寄存器命令，收到完整 27 字节帧后 printf
  */
void SmartMeter_PollMeterData(void)
{
	static uint32_t lastRequest = 0;
	uint32_t now = HAL_GetTick();
	MeterData_t data;

	/* 每 3 秒发一次读请求；只有当前没有未完成的请求时才重新起算 10s 超时 */
	if ((uint32_t)(now - lastRequest) >= 3000U)
	{
		lastRequest = now;
		if (!s_readPending)
		{
			s_readPending = 1;
			s_readRequestTick = now;         /* 本次等待的 10s 超时基准 */
		}
		if (!meterSwitch.Read(&meterSwitch))
		{
			printf("Meter read request FAILED\r\n");
		}
	}

	/* 收到完整帧：更新缓存、清除等待标志、刷新当前页 */
	if (meterRx.Take(&meterRx, &data))
	{
		s_meterData = data;               /* 缓存真实数据，供 OLED 页面读取 */
		s_meterDataValid = 1;
		s_readPending = 0;                /* 已回包，结束本次等待 */
		if (s_alarmState == ALARM_DONE)
		{
			s_alarmState = ALARM_IDLE;     /* 数据恢复：解除报警，允许下次再报 */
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

		SmartMeter_ShowPage();            /* 数据更新后刷新当前 OLED 页面 */
	}

	/* 报警状态机：非阻塞，基于 1ms 系统定时器推进 */
	switch (s_alarmState)
	{
	case ALARM_IDLE:
		if (s_readPending && (uint32_t)(now - s_readRequestTick) >= METER_REPLY_TIMEOUT_MS)
		{
			printf("Meter timeout: no reply in 10s\r\n");
			s_alarmState = ALARM_BLINK;
			s_alarmStart = now;
			s_alarmTick  = now;
			led_r.On(&led_r);              /* 从点亮开始闪烁 */
		}
		break;

	case ALARM_BLINK:
		if ((uint32_t)(now - s_alarmTick) >= ALARM_BLINK_STEP_MS)
		{
			s_alarmTick = now;
			led_r.Toggle(&led_r);          /* 每 0.4s 翻转一次 */
		}
		if ((uint32_t)(now - s_alarmStart) >= ALARM_BLINK_TOTAL_MS)
		{
			led_r.Off(&led_r);
			beep.On(&beep);                /* 闪烁结束，蜂鸣一次 */
			s_alarmState = ALARM_BEEP;
			s_alarmStart = now;
		}
		break;

	case ALARM_BEEP:
		if ((uint32_t)(now - s_alarmStart) >= ALARM_BEEP_MS)
		{
			beep.Off(&beep);
			PageIndex = PAGE_ALARM;        /* 强制跳转到报警页 */
			SmartMeter_ShowPage();
			s_alarmState = ALARM_DONE;
		}
		break;

	case ALARM_DONE:
	default:
		break;                           /* 停留在报警页，直到数据恢复 */
	}
}
