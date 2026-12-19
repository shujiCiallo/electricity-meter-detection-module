/**
  ******************************************************************************
  * @file    meter_ui.c
  * @brief   电表 OLED 界面显示模块实现
  *          所有页面渲染集中在 UI 层，smart_meter 只负责传入数据快照与报警标志
  ******************************************************************************/
#include "meter_ui.h"
#include "OLED.h"
#include <stdio.h>

#if !METER_UI_USE_LVGL

/**
  * @brief  页面0：电压 / 电流 / 总功率（电表真实数据）
  */
static void Page_Electric(const MeterData_t *data, uint8_t dataValid)
{
	char buf[22];
	uint32_t v, c, p;

	if (!dataValid || data == 0)
	{
		OLED_ShowString(1, 1, "电压:---.-V");
		OLED_ShowString(2, 1, "电流:--.--A");
		OLED_ShowString(3, 1, "功率:----W");
		return;
	}

	/* newlib-nano 不支持 %f，改为整数拆分：x10 / x100 后拆分显示 */
	v = (uint32_t)(data->Voltage * 10.0f + 0.5f);   /* 电压 x10 */
	c = (uint32_t)(data->Current * 100.0f + 0.5f);  /* 电流 x100 */
	p = (uint32_t)(data->Power + 0.5f);             /* 功率取整 */

	sprintf(buf, "电压:%u.%uV", (unsigned)(v / 10), (unsigned)(v % 10));
	OLED_ShowString(1, 1, buf);
	sprintf(buf, "电流:%u.%02uA", (unsigned)(c / 100), (unsigned)(c % 100));
	OLED_ShowString(2, 1, buf);
	sprintf(buf, "功率:%uW", (unsigned)p);
	OLED_ShowString(3, 1, buf);
}

/**
  * @brief  页面1：功率因素 / 频率 / 电量（电表真实数据；开关状态已移到报警页）
  */
static void Page_Param(const MeterData_t *data, uint8_t dataValid)
{
	char buf[22];
	uint32_t pf, f, e;

	if (!dataValid || data == 0)
	{
		OLED_ShowString(1, 1, "功率因素: ---");
		OLED_ShowString(2, 1, "频率:--.--Hz");
		OLED_ShowString(3, 1, "电量:--.--kWh");
		return;
	}

	/* 同样避开 %f：功率因数 x100（OLED 一行放不下 3 位小数），频率/电量 x100 */
	pf = (uint32_t)(data->PowerFactor * 100.0f + 0.5f);
	f  = (uint32_t)(data->Frequency  * 100.0f  + 0.5f);
	e  = (uint32_t)(data->Energy     * 100.0f  + 0.5f);

	sprintf(buf, "功率因素:%u.%02u", (unsigned)(pf / 100), (unsigned)(pf % 100));
	OLED_ShowString(1, 1, buf);
	sprintf(buf, "频率:%u.%02uHz", (unsigned)(f / 100), (unsigned)(f % 100));
	OLED_ShowString(2, 1, buf);
	sprintf(buf, "电量:%u.%02ukWh", (unsigned)(e / 100), (unsigned)(e % 100));
	OLED_ShowString(3, 1, buf);
}

/**
  * @brief  页面2：报警页（第二行显示报警状态，第四行显示开关状态）
  * @note   alarmActive=1 表示报警状态机非 IDLE
  */
static void Page_Alarm(const MeterData_t *data, uint8_t alarmActive)
{
	char buf[22];
	uint16_t sw = (data != 0) ? data->SwitchState : 0U;

	OLED_ShowString(1, 1, "Meter Status");
	if (alarmActive)
	{
		OLED_ShowString(2, 1, "error");      /* 10s 无回包报警 */
	}
	else
	{
		OLED_ShowString(2, 1, "normal");
	}

	/* 开关状态是状态量：显示 ON/OFF，避免把 0x55/0xAA 打印成 85/170 等多位数字 */
	sprintf(buf, "switch:%s", sw ? "ON" : "OFF");
	OLED_ShowString(4, 1, buf);
}

/**
  * @brief  页面3：个人信息页（LVGL 版显示中文郑锦康/Ciallo；自绘版字库仅 ASCII）
  */
static void Page_Info(void)
{
	OLED_ShowString(2, 1, "ZhengJinKang");
	OLED_ShowString(3, 1, "Ciallo");
}

/* 刷新当前页面：OLED 未接入则跳过 */
static void MeterUi_Show_Impl(MeterUi_t *self, const MeterData_t *data,
                              uint8_t dataValid, uint8_t alarmActive)
{
	if (!self->OledOk)
	{
		return;                       /* OLED 未接入，跳过显示 */
	}

	OLED_Clear();
	switch (self->PageIndex)
	{
	case 0: Page_Electric(data, dataValid);              break;
	case 1: Page_Param(data, dataValid);                 break;
	case 2: Page_Alarm(data, alarmActive);               break;
	case 3: Page_Info();                                 break;
	default: break;
	}

	OLED_Update();                       /* 只发送本帧变化的页范围（DMA 非阻塞） */
}

/* 循环切换页面：delta=+1 下一页，delta=-1 上一页，越界回绕 */
static void MeterUi_ChangePage_Impl(MeterUi_t *self, int8_t delta,
                                    const MeterData_t *data,
                                    uint8_t dataValid, uint8_t alarmActive)
{
	int16_t next = (int16_t)self->PageIndex + delta;

	if (next >= (int16_t)METER_UI_PAGE_MAX)
	{
		next = 0;                         /* 越过末页 -> 回到首页 */
	}
	else if (next < 0)
	{
		next = (int16_t)(METER_UI_PAGE_MAX - 1U);  /* 低于首页 -> 跳到末页 */
	}

	self->PageIndex = (uint8_t)next;
	self->Show(self, data, dataValid, alarmActive);
}

/* 跳到指定页面（报警成立时由控制器调用） */
static void MeterUi_SetPage_Impl(MeterUi_t *self, uint8_t page,
                                 const MeterData_t *data,
                                 uint8_t dataValid, uint8_t alarmActive)
{
	if (page >= METER_UI_PAGE_MAX)
	{
		return;
	}

	self->PageIndex = page;
	self->Show(self, data, dataValid, alarmActive);
}

static uint8_t MeterUi_GetPage_Impl(const MeterUi_t *self)
{
	return self->PageIndex;
}

/* 主循环推进显示：DMA 忙时挂起的刷新在发送完成后补发 */
static void MeterUi_Poll_Impl(MeterUi_t *self)
{
	if (self->OledOk)
	{
		OLED_Update();
	}
}

/* 检测并初始化 OLED（I2C 应答探测），失败时只打印提示不阻塞运行 */
static void MeterUi_Init_Impl(MeterUi_t *self)
{
	self->OledOk = OLED_Check();                /* 检测 OLED 设备（I2C 应答探测） */

	if (self->OledOk)
	{
		printf("OLED device detected\r\n");
		OLED_Init();
		OLED_Clear();                  /* 清显存，后续 SetPage/Show 时统一 DMA 发送 */
	}
	else
	{
		printf("OLED device NOT detected! Check wiring(SCL=PB10,SDA=PB11)\r\n");
	}

	self->PageIndex = 0U;
}

/* 构造函数 ------------------------------------------------------------------*/
void MeterUi_Init(MeterUi_t *ui)
{
	ui->PageIndex = 0U;
	ui->OledOk    = 0U;

	ui->Init       = MeterUi_Init_Impl;
	ui->Show       = MeterUi_Show_Impl;
	ui->Poll       = MeterUi_Poll_Impl;
	ui->ChangePage = MeterUi_ChangePage_Impl;
	ui->SetPage    = MeterUi_SetPage_Impl;
	ui->GetPage    = MeterUi_GetPage_Impl;

	ui->Init(ui);
}

#endif /* !METER_UI_USE_LVGL */
