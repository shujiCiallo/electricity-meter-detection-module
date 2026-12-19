/**
  ******************************************************************************
  * @file    OLED.c
  * @brief   0.96寸 OLED(SSD1306, 4针脚 I2C) 驱动
  *          - 全部绘图函数只写内存显存 OLED_DisplayBuf[8][128]
  *          - OLED_Update() 比较上一次已发送的页，只把变化页范围用水平寻址
  *            模式通过 I2C2 DMA 一次性发送，发送期间 CPU 不阻塞
  *          - I2C2: PB10=SCL, PB11=SDA @ 400kHz, TX DMA=DMA1_Channel4
  ******************************************************************************
  */

#include "OLED.h"
#include "i2c.h"


/*全局变量*********************/

/**
  * OLED显存数组
  * 所有的显示函数，都只是对此显存数组进行读写
  * 随后调用OLED_Update函数才会将显存变化的部分发送到OLED硬件
  */
uint8_t OLED_DisplayBuf[8][128];

/*********************全局变量*/


/*OLED硬件I2C底层（I2C2：PB10=SCL，PB11=SDA）****************/

#define OLED_I2C_ADDR       0x78U                 /* 7位地址0x3C左移1位，HAL要求8位格式 */
#define OLED_I2C_TIMEOUT    100U                  /* I2C超时时间（ms） */
#define OLED_PAGE_COUNT     8U                    /* 总页数（每页8行，共64行） */
#define OLED_WIDTH          128U                  /* 横向像素/字节数 */

/* 上一次成功发送到 OLED 的显存副本，用于计算脏页范围 */
static uint8_t s_oledShadow[OLED_PAGE_COUNT][OLED_WIDTH];
/* DMA 发送缓冲：第 0 字节控制字 0x40(数据)，后续为显存数据 */
static uint8_t s_oledTxBuf[1U + OLED_PAGE_COUNT * OLED_WIDTH];
static volatile uint8_t s_oledDirty = 1U;         /* 1=显存有修改待比较/发送 */
static volatile uint8_t s_oledBusy = 0U;          /* 1=DMA 发送进行中 */
static uint8_t s_oledSendFirst = 0U;              /* 本次发送起始页 */
static uint8_t s_oledSendLast = 0U;               /* 本次发送结束页 */

/**
  * @brief  阻塞写一个控制字节+数据字节（只用于初始化命令及窗口设置）
  * @retval 0：成功；1：失败
  */
static uint8_t OLED_WriteSingle(uint8_t Control, uint8_t Value)
{
    uint8_t Buffer[2];

    Buffer[0] = Control;
    Buffer[1] = Value;

    if (HAL_I2C_Master_Transmit(&hi2c2, OLED_I2C_ADDR, Buffer, 2U, OLED_I2C_TIMEOUT) != HAL_OK)
    {
        return 1U;
    }
    return 0U;
}

/**
  * @brief  向OLED写命令
  * @param  Command 要写入的命令
  */
void OLED_WriteCommand(uint8_t Command)
{
    (void)OLED_WriteSingle(0x00U, Command);
}

/**
  * @brief  向OLED写单个数据字节（原始直写，图形绘制请用显存函数）
  * @param  Data 要写入的数据
  */
void OLED_WriteData(uint8_t Data)
{
    (void)OLED_WriteSingle(0x40U, Data);
}

/**
  * @brief  OLED设置光标位置（原始直写，保留接口；显存绘制不使用）
  * @param  Y 页地址 0~7
  * @param  X 列地址 0~127
  */
void OLED_SetCursor(uint8_t Y, uint8_t X)
{
    OLED_WriteCommand(0xB0U | Y);
    OLED_WriteCommand(0x10U | ((X & 0xF0U) >> 4));
    OLED_WriteCommand(0x00U | (X & 0x0FU));
}

/**
  * @brief  OLED设备检测（硬件I2C探测从机应答）
  * @retval 1：检测到OLED设备；0：未检测到
  */
uint8_t OLED_Check(void)
{
    uint8_t retry;

    for (retry = 0; retry < 5; retry++)
    {
        if (HAL_I2C_IsDeviceReady(&hi2c2, OLED_I2C_ADDR, 2, OLED_I2C_TIMEOUT) == HAL_OK)
        {
            return 1U;
        }
    }
    return 0U;
}

/**
  * @brief  向内存显存写入一段数据（自动裁剪到列边界内）
  * @param  Page 起始页 0~7
  * @param  Col  起始列 0~127
  * @param  Data 数据指针
  * @param  Len  数据长度
  */
static void OLED_BufferWrite(uint8_t Page, uint8_t Col, const uint8_t *Data, uint16_t Len)
{
    uint16_t MaxLen;

    if (Data == NULL || Page >= OLED_PAGE_COUNT || Col >= OLED_WIDTH)
    {
        return;
    }

    MaxLen = (uint16_t)(OLED_WIDTH - Col);
    if (Len > MaxLen)
    {
        Len = MaxLen;
    }

    memcpy(&OLED_DisplayBuf[Page][Col], Data, Len);
    s_oledDirty = 1U;
}

/**
  * @brief  设置 SSD1306 水平寻址模式的列/页范围
  * @param  FirstPage 起始页 0~7
  * @param  LastPage  结束页 0~7
  * @retval 0：成功；1：失败
  */
static uint8_t OLED_SetWindow(uint8_t FirstPage, uint8_t LastPage)
{
    /* 列地址范围 0~127 */
    if (OLED_WriteSingle(0x00U, 0x21U) != 0U ||
        OLED_WriteSingle(0x00U, 0x00U) != 0U ||
        OLED_WriteSingle(0x00U, 0x7FU) != 0U)
    {
        return 1U;
    }

    /* 页地址范围 FirstPage~LastPage */
    if (OLED_WriteSingle(0x00U, 0x22U) != 0U ||
        OLED_WriteSingle(0x00U, FirstPage) != 0U ||
        OLED_WriteSingle(0x00U, LastPage) != 0U)
    {
        return 1U;
    }
    return 0U;
}

/**
  * @brief  OLED清屏（只清内存显存，调用 OLED_Update 后屏幕才更新）
  */
void OLED_Clear(void)
{
    memset(OLED_DisplayBuf, 0x00, sizeof(OLED_DisplayBuf));
    s_oledDirty = 1U;
}

/**
  * @brief  将显存中变化的连续页范围发送到 OLED（DMA 非阻塞）
  * @note   发送期间可继续绘图；若发送中调用则保留脏标志，稍后由 OLED_Update
  *         再次调用补发。上层可周期调用 OLED_Update() 推进挂起的刷新。
  */
void OLED_Update(void)
{
    uint8_t Page;
    uint8_t First = OLED_PAGE_COUNT;
    uint8_t Last = 0U;
    uint16_t DataLen;

    if ((s_oledDirty == 0U) || (s_oledBusy != 0U))
    {
        return;
    }

    if (hi2c2.State != HAL_I2C_STATE_READY)
    {
        return;
    }

    /* 找出与上次已发送内容不同的页范围 */
    for (Page = 0U; Page < OLED_PAGE_COUNT; Page++)
    {
        if (memcmp(OLED_DisplayBuf[Page], s_oledShadow[Page], OLED_WIDTH) != 0)
        {
            if (First == OLED_PAGE_COUNT)
            {
                First = Page;
            }
            Last = Page;
        }
    }

    if (First == OLED_PAGE_COUNT)
    {
        s_oledDirty = 0U;                 /* 无实际变化，无需传输 */
        return;
    }

    DataLen = (uint16_t)(Last - First + 1U) * OLED_WIDTH;
    s_oledTxBuf[0] = 0x40U;               /* 0x40 后续均为显存数据 */
    memcpy(&s_oledTxBuf[1], &OLED_DisplayBuf[First][0], DataLen);

    if (OLED_SetWindow(First, Last) != 0U)
    {
        s_oledDirty = 0U;                 /* I2C 异常时本帧放弃，下次绘制再重试 */
        return;
    }

    s_oledSendFirst = First;
    s_oledSendLast  = Last;
    s_oledDirty     = 0U;
    s_oledBusy      = 1U;

    if (HAL_I2C_Master_Transmit_DMA(&hi2c2, OLED_I2C_ADDR,
                                    s_oledTxBuf, (uint16_t)(DataLen + 1U)) != HAL_OK)
    {
        s_oledBusy  = 0U;
        s_oledDirty = 0U;
    }
}

/**
  * @brief  标记显存有变化（供 LVGL 等直接改写 OLED_DisplayBuf 的模块调用）
  */
void OLED_MarkDirty(void)
{
    s_oledDirty = 1U;
}

/**
  * @brief  发送显存变化并等待 DMA 完成（供 LVGL 同步刷新等场景使用）
  * @note   最多等待 100ms 防止 I2C 异常时卡死；若期间有新脏标志会补发一次
  */
void OLED_UpdateWait(void)
{
    uint32_t Start = HAL_GetTick();
    uint8_t Pass;

    for (Pass = 0U; Pass < 2U; Pass++)
    {
        OLED_Update();
        while (s_oledBusy != 0U)
        {
            if ((uint32_t)(HAL_GetTick() - Start) > 100U)
            {
                return;
            }
        }
        if (s_oledDirty == 0U)
        {
            break;
        }
    }
}

/**
  * @brief  I2C DMA 发送完成回调：同步影子显存并释放发送忙标志
  */
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    uint16_t Len;

    if (hi2c->Instance != I2C2 || s_oledBusy == 0U)
    {
        return;
    }

    Len = (uint16_t)(s_oledSendLast - s_oledSendFirst + 1U) * OLED_WIDTH;
    memcpy(&s_oledShadow[s_oledSendFirst][0], &s_oledTxBuf[1], Len);
    s_oledBusy = 0U;
}

/**
  * @brief  I2C 错误回调：释放忙标志并丢弃本帧脏标志，避免异常时反复重试
  */
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2)
    {
        s_oledBusy  = 0U;
        s_oledDirty = 0U;
    }
}

/**
  * @brief  OLED显示一个字符（写入显存）
  * @param  Line 行位置 1~4
  * @param  Column 列位置 1~16
  * @param  Char 要显示的字符
  */
void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
    uint8_t Page;
    uint8_t Col;
    uint8_t Index;

    if (Line < 1U || Line > 4U || Column < 1U || Column > 16U)
    {
        return;
    }
    if (Char < ' ' || Char > '~')
    {
        Char = ' ';
    }

    Page = (uint8_t)((Line - 1U) * 2U);
    Col  = (uint8_t)((Column - 1U) * 8U);
    Index = (uint8_t)(Char - ' ');

    OLED_BufferWrite(Page,        Col, &OLED_F8x16[Index][0], 8U);   /* 上半部分 */
    OLED_BufferWrite((uint8_t)(Page + 1U), Col, &OLED_F8x16[Index][8], 8U);  /* 下半部分 */
}

/**
  * @brief  OLED显示一个汉字（16x16，GBK双字节索引，写入显存）
  * @param  Line 行位置 1~4
  * @param  Column 列位置 1~16（汉字占两格）
  * @param  String 汉字首字节地址（GBK双字节）
  */
void OLED_ShowChinese(uint8_t Line, uint8_t Column, char *String)
{
    uint16_t j;
    int16_t Found = -1;
    uint8_t Page;
    uint8_t Col;

    if (Line < 1U || Line > 4U || Column < 1U || Column > 16U || String == NULL)
    {
        return;
    }

    for (j = 0; ; j++)
    {
        if (OLED_CF16x16[j].Index[0] == '\0' && OLED_CF16x16[j].Index[1] == '\0')
        {
            if (OLED_CF16x16[j].Data[0] == 0x00 && OLED_CF16x16[j].Data[1] == 0x00)
            {
                break;                            /* 空索引空数据：数组结束 */
            }
            continue;                             /* 空索引有数据：默认图形，跳过继续 */
        }
        if (String[0] == OLED_CF16x16[j].Index[0] && String[1] == OLED_CF16x16[j].Index[1])
        {
            Found = (int16_t)j;
            break;
        }
    }

    if (Found < 0)
    {
        Found = (int16_t)j;                       /* 未找到：显示默认图形（方框问号） */
    }

    Page = (uint8_t)((Line - 1U) * 2U);
    Col  = (uint8_t)((Column - 1U) * 8U);

    OLED_BufferWrite(Page,        Col, &OLED_CF16x16[Found].Data[0], 16U);   /* 上半部分 */
    OLED_BufferWrite((uint8_t)(Page + 1U), Col, &OLED_CF16x16[Found].Data[16], 16U); /* 下半部分 */
}

/**
  * @brief  OLED显示字符串（自动识别 ASCII 与 GBK 汉字混排，写入显存）
  * @param  Line 行位置 1~4
  * @param  Column 列位置 1~16
  * @param  String 字符串
  */
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String)
{
    uint8_t i;
    uint8_t ColNow = Column;

    if (String == NULL)
    {
        return;
    }

    for (i = 0; String[i] != '\0'; )
    {
        if ((uint8_t)String[i] >= 0x81U && (uint8_t)String[i] <= 0xFEU
            && String[i + 1] != '\0'
            && (uint8_t)String[i + 1] >= 0x40U && (uint8_t)String[i + 1] != 0x7FU)
        {
            OLED_ShowChinese(Line, ColNow, &String[i]);     /* GBK汉字，占两格 */
            i += 2;
            ColNow += 2;
        }
        else
        {
            OLED_ShowChar(Line, ColNow, String[i]);         /* ASCII字符，占一格 */
            i++;
            ColNow++;
        }
    }
}

/**
  * @brief  OLED次方函数
  * @retval 返回值等于X的Y次方
  */
uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
    uint32_t Result = 1;
    while (Y--)
    {
        Result *= X;
    }
    return Result;
}

/**
  * @brief  OLED显示数字（十进制，正数）
  */
void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i, Number / OLED_Pow(10, Length - i - 1) % 10 + '0');
    }
}

/**
  * @brief  OLED显示数字（十进制，带符号数）
  */
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
    uint8_t i;
    uint32_t Number1;
    if (Number >= 0)
    {
        OLED_ShowChar(Line, Column, '+');
        Number1 = (uint32_t)Number;
    }
    else
    {
        OLED_ShowChar(Line, Column, '-');
        Number1 = (uint32_t)(-Number);
    }
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i + 1, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0');
    }
}

/**
  * @brief  OLED显示数字（十六进制，正数）
  */
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i, SingleNumber;
    for (i = 0; i < Length; i++)
    {
        SingleNumber = (uint8_t)(Number / OLED_Pow(16, Length - i - 1) % 16);
        if (SingleNumber < 10)
        {
            OLED_ShowChar(Line, Column + i, SingleNumber + '0');
        }
        else
        {
            OLED_ShowChar(Line, Column + i, SingleNumber - 10 + 'A');
        }
    }
}

/**
  * @brief  OLED显示数字（二进制，正数）
  */
void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i, Number / OLED_Pow(2, Length - i - 1) % 2 + '0');
    }
}

/**
  * @brief  OLED初始化
  * @note   只发送 SSD1306 初始化命令并复位显存；不在此处做清屏传输，
  *         由上层绘制后调用 OLED_Update() 发送
  */
void OLED_Init(void)
{
    uint32_t i, j;

    for (i = 0; i < 1000; i++)            /* 上电延时 */
    {
        for (j = 0; j < 1000; j++);
    }

    /* I2C2已在 main 中由 MX_I2C2_Init() 初始化（PB10=SCL, PB11=SDA, 400kHz） */

    memset(OLED_DisplayBuf, 0x00, sizeof(OLED_DisplayBuf));
    memset(s_oledShadow, 0xFF, sizeof(s_oledShadow));  /* 强制首次刷新发送全部页 */
    s_oledDirty = 1U;
    s_oledBusy  = 0U;

    OLED_WriteCommand(0xAE);    /* 关闭显示 */

    OLED_WriteCommand(0xD5);    /* 设置显示时钟分频比/振荡器频率 */
    OLED_WriteCommand(0x80);

    OLED_WriteCommand(0xA8);    /* 设置多路复用率 */
    OLED_WriteCommand(0x3F);

    OLED_WriteCommand(0xD3);    /* 设置显示偏移 */
    OLED_WriteCommand(0x00);

    OLED_WriteCommand(0x40);    /* 设置显示开始行 */

    OLED_WriteCommand(0xA1);    /* 设置左右方向，0xA1正常 0xA0左右反置 */
    OLED_WriteCommand(0xC8);    /* 设置上下方向，0xC8正常 0xC0上下反置 */

    OLED_WriteCommand(0xDA);    /* 设置COM引脚硬件配置 */
    OLED_WriteCommand(0x12);

    OLED_WriteCommand(0x81);    /* 设置对比度控制 */
    OLED_WriteCommand(0xCF);

    OLED_WriteCommand(0xD9);    /* 设置预充电周期 */
    OLED_WriteCommand(0xF1);

    OLED_WriteCommand(0xDB);    /* 设置VCOMH取消选择级别 */
    OLED_WriteCommand(0x30);

    OLED_WriteCommand(0xA4);    /* 设置整个显示打开/关闭 */
    OLED_WriteCommand(0xA6);    /* 设置正常/倒转显示 */

    OLED_WriteCommand(0x20);    /* 设置内存寻址模式：水平寻址，更新时可跨页连续写 */
    OLED_WriteCommand(0x00);

    OLED_WriteCommand(0x8D);    /* 设置充电泵 */
    OLED_WriteCommand(0x14);

    OLED_WriteCommand(0xAF);    /* 开启显示 */
}
