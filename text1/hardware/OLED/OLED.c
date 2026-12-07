
/***************************************************************************************
  * 本程序由江协科技创建并免费开源共享
  * 你可以任意查看、使用和修改，并应用到自己的项目之中
  * 程序版权归江协科技所有，任何人或组织不得将其据为己有
  * 
  * 程序名称：				0.96寸OLED显示屏驱动程序（4针脚I2C接口）
  * 程序创建时间：			2023.10.24
  * 当前程序版本：			V1.2
  * 当前版本发布时间：		2024.4.24
  * 
  * 江协科技官方网站：		jiangxiekeji.com
  * 江协科技官方淘宝店：	jiangxiekeji.taobao.com
  * 程序介绍及更新动态：	jiangxiekeji.com/tutorial/oled.html
  * 
  * 如果你发现程序中的漏洞或者笔误，可通过邮件向我们反馈：feedback@jiangxiekeji.com
  * 发送邮件之前，你可以先到更新动态页面查看最新程序，如果此问题已经修改，则无需再发邮件
  ***************************************************************************************
  */


#include "OLED.h"
#include "i2c.h"          /* 硬件I2C2句柄 hi2c2 (PB10=SCL, PB11=SDA) */


/**
  * 数据存储格式：
  * 纵向8点，高位在下，先从左到右，再从上到下
  * 每一个Bit对应一个像素点
  * 
  *      B0 B0                  B0 B0
  *      B1 B1                  B1 B1
  *      B2 B2                  B2 B2
  *      B3 B3  ------------->  B3 B3 --
  *      B4 B4                  B4 B4  |
  *      B5 B5                  B5 B5  |
  *      B6 B6                  B6 B6  |
  *      B7 B7                  B7 B7  |
  *                                    |
  *  -----------------------------------
  *  |   
  *  |   B0 B0                  B0 B0
  *  |   B1 B1                  B1 B1
  *  |   B2 B2                  B2 B2
  *  --> B3 B3  ------------->  B3 B3
  *      B4 B4                  B4 B4
  *      B5 B5                  B5 B5
  *      B6 B6                  B6 B6
  *      B7 B7                  B7 B7
  * 
  * 坐标轴定义：
  * 左上角为(0, 0)点
  * 横向向右为X轴，取值范围：0~127
  * 纵向向下为Y轴，取值范围：0~63
  * 
  *       0             X轴           127 
  *      .------------------------------->
  *    0 |
  *      |
  *      |
  *      |
  *  Y轴 |
  *      |
  *      |
  *      |
  *   63 |
  *      v
  * 
  */


/*全局变量*********************/

/**
  * OLED显存数组
  * 所有的显示函数，都只是对此显存数组进行读写
  * 随后调用OLED_Update函数或OLED_UpdateArea函数
  * 才会将显存数组的数据发送到OLED硬件，进行显示
  */
uint8_t OLED_DisplayBuf[8][128];

/*********************全局变量*/


/*OLED硬件I2C底层（I2C2：PB10=SCL，PB11=SDA）****************/

#define OLED_I2C_ADDR      0x78U      /* 7位地址0x3C左移1位，HAL要求8位格式 */
#define OLED_I2C_TIMEOUT   100U       /* I2C超时时间（ms） */

/**
  * @brief  向OLED写一批数据（内部函数，减少START/STOP次数）
  * @param  Control 控制字节：0x00=命令，0x40=数据
  * @param  Data 数据缓冲区
  * @param  Length 数据长度（1~128）
  * @retval 0：成功；1：失败
  */
static uint8_t OLED_WriteBurst(uint8_t Control, const uint8_t *Data, uint16_t Length)
{
    uint8_t Buffer[129];

    if (Data == NULL || Length == 0 || Length > 128)
    {
        return 1;
    }

    Buffer[0] = Control;
    memcpy(&Buffer[1], Data, Length);

    if (HAL_I2C_Master_Transmit(&hi2c2, OLED_I2C_ADDR, Buffer, Length + 1, OLED_I2C_TIMEOUT) != HAL_OK)
    {
        return 1;
    }
    return 0;
}

/**
  * @brief  OLED设备检测（硬件I2C探测从机应答）
  * @param  无
  * @retval 1：检测到OLED设备；0：未检测到
  */
uint8_t OLED_Check(void)
{
    uint8_t retry;

    for (retry = 0; retry < 5; retry++)
    {
        if (HAL_I2C_IsDeviceReady(&hi2c2, OLED_I2C_ADDR, 2, OLED_I2C_TIMEOUT) == HAL_OK)
        {
            return 1;
        }
    }
    return 0;
}

/**
  * @brief  OLED写命令
  * @param  Command 要写入的命令
  * @retval 无
  */
void OLED_WriteCommand(uint8_t Command)
{
    (void)OLED_WriteBurst(0x00, &Command, 1);
}

/**
  * @brief  OLED写数据
  * @param  Data 要写入的数据
  * @retval 无
  */
void OLED_WriteData(uint8_t Data)
{
    (void)OLED_WriteBurst(0x40, &Data, 1);
}

/**
  * @brief  OLED设置光标位置
  * @param  Y 以左上角为原点，向下方向的坐标，范围：0~7
  * @param  X 以左上角为原点，向右方向的坐标，范围：0~127
  * @retval 无
  */
void OLED_SetCursor(uint8_t Y, uint8_t X)
{
	OLED_WriteCommand(0xB0 | Y);					//设置Y位置
	OLED_WriteCommand(0x10 | ((X & 0xF0) >> 4));	//设置X位置高4位
	OLED_WriteCommand(0x00 | (X & 0x0F));			//设置X位置低4位
}

/**
  * @brief  OLED清屏
  * @param  无
  * @retval 无
  */
void OLED_Clear(void)
{
	uint8_t i;
	uint8_t Zeros[128];

	memset(Zeros, 0x00, sizeof(Zeros));
	for (i = 0; i < 8; i++)
	{
		OLED_SetCursor(i, 0);
		(void)OLED_WriteBurst(0x40, Zeros, 128);
	}
}

/**
  * @brief  OLED显示一个字符
  * @param  Line 行位置，范围：1~4
  * @param  Column 列位置，范围：1~16
  * @param  Char 要显示的一个字符，范围：ASCII可见字符
  * @retval 无
  */
/**
  * @brief  OLED显示图像
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Width 图像宽度（像素，1~128）
  * @param  Height 图像高度（像素，8的倍数，1~64）
  * @param  Image 图像数据数组（每字节8个纵向像素，逐页逐列排列）
  * @retval 无
  */
void OLED_ShowImage(uint8_t Line, uint8_t Column, uint8_t Width, uint8_t Height, const uint8_t *Image)
{
	uint8_t j;
	uint8_t Page = (Line - 1) * 2;          //换算成页地址
	uint8_t Col  = (Column - 1) * 8;        //换算成列地址
	
	for (j = 0; j < Height / 8; j++)        //遍历所有页
	{
		OLED_SetCursor(Page + j, Col);      //设置本页起始光标
		(void)OLED_WriteBurst(0x40, &Image[j * Width], Width);
	}
}

void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
	OLED_SetCursor((Line - 1) * 2, (Column - 1) * 8);		//设置光标位置在上半部分
	(void)OLED_WriteBurst(0x40, &OLED_F8x16[Char - ' '][0], 8);   //显示上半部分内容
	OLED_SetCursor((Line - 1) * 2 + 1, (Column - 1) * 8);	//设置光标位置在下半部分
	(void)OLED_WriteBurst(0x40, &OLED_F8x16[Char - ' '][8], 8);   //显示下半部分内容
}

/**
  * @brief  OLED显示字符串
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  String 要显示的字符串，范围：ASCII可见字符
  * @retval 无
  */
/**
  * @brief  OLED显示一个汉字（16x16，GBK双字节索引）
  * @param  Line 行位置，范围：1~4
  * @param  Column 列位置，范围：1~16（汉字占两格）
  * @param  String 汉字首字节地址（GBK双字节）
  * @retval 无
  */
void OLED_ShowChinese(uint8_t Line, uint8_t Column, char *String)
{
	uint16_t j;
	int16_t Found = -1;
	
	for (j = 0; ; j++)
	{
		if (OLED_CF16x16[j].Index[0] == '\0' && OLED_CF16x16[j].Index[1] == '\0')
		{
			if (OLED_CF16x16[j].Data[0] == 0x00 && OLED_CF16x16[j].Data[1] == 0x00)
			{
				break;                            //空索引空数据：数组结束
			}
			continue;                             //空索引有数据：默认图形（方框问号），跳过继续
		}
		if (String[0] == OLED_CF16x16[j].Index[0] && String[1] == OLED_CF16x16[j].Index[1])
		{
			Found = j;
			break;
		}
	}
	
	if (Found < 0)
	{
		Found = j;                                //未找到汉字：显示默认图形（方框问号）
	}
	
	OLED_SetCursor((Line - 1) * 2, (Column - 1) * 8);       //设置上半部分光标
	(void)OLED_WriteBurst(0x40, &OLED_CF16x16[Found].Data[0], 16);   //显示上半部分
	OLED_SetCursor((Line - 1) * 2 + 1, (Column - 1) * 8);   //设置下半部分光标
	(void)OLED_WriteBurst(0x40, &OLED_CF16x16[Found].Data[16], 16);  //显示下半部分
}

/**
  * @brief  OLED显示字符串（自动识别ASCII与GBK汉字混排）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  String 要显示的字符串
  * @retval 无
  */
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String)
{
	uint8_t i;
	uint8_t ColNow = Column;
	for (i = 0; String[i] != '\0'; )
	{
		if ((uint8_t)String[i] >= 0x81 && (uint8_t)String[i] <= 0xFE
			&& String[i + 1] != '\0'
			&& (uint8_t)String[i + 1] >= 0x40 && (uint8_t)String[i + 1] != 0x7F)
		{
			OLED_ShowChinese(Line, ColNow, &String[i]);     //GBK汉字，占两格
			i += 2;
			ColNow += 2;
		}
		else
		{
			OLED_ShowChar(Line, ColNow, String[i]);         //ASCII字符，占一格
			i ++;
			ColNow ++;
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
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~4294967295
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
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
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：-2147483648~2147483647
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
  */
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
	uint8_t i;
	uint32_t Number1;
	if (Number >= 0)
	{
		OLED_ShowChar(Line, Column, '+');
		Number1 = Number;
	}
	else
	{
		OLED_ShowChar(Line, Column, '-');
		Number1 = -Number;
	}
	for (i = 0; i < Length; i++)							
	{
		OLED_ShowChar(Line, Column + i + 1, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0');
	}
}

/**
  * @brief  OLED显示数字（十六进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~0xFFFFFFFF
  * @param  Length 要显示数字的长度，范围：1~8
  * @retval 无
  */
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i, SingleNumber;
	for (i = 0; i < Length; i++)							
	{
		SingleNumber = Number / OLED_Pow(16, Length - i - 1) % 16;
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
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~1111 1111 1111 1111
  * @param  Length 要显示数字的长度，范围：1~16
  * @retval 无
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
  * @param  无
  * @retval 无
  */
void OLED_Init(void)
{
	uint32_t i, j;
	
	for (i = 0; i < 1000; i++)			//上电延时
	{
		for (j = 0; j < 1000; j++);
	}
	
	/* I2C2已在main中由MX_I2C2_Init()初始化（PB10=SCL, PB11=SDA） */
	
	OLED_WriteCommand(0xAE);	//关闭显示
	
	OLED_WriteCommand(0xD5);	//设置显示时钟分频比/振荡器频率
	OLED_WriteCommand(0x80);
	
	OLED_WriteCommand(0xA8);	//设置多路复用率
	OLED_WriteCommand(0x3F);
	
	OLED_WriteCommand(0xD3);	//设置显示偏移
	OLED_WriteCommand(0x00);
	
	OLED_WriteCommand(0x40);	//设置显示开始行
	
	OLED_WriteCommand(0xA1);	//设置左右方向，0xA1正常 0xA0左右反置
	
	OLED_WriteCommand(0xC8);	//设置上下方向，0xC8正常 0xC0上下反置

	OLED_WriteCommand(0xDA);	//设置COM引脚硬件配置
	OLED_WriteCommand(0x12);
	
	OLED_WriteCommand(0x81);	//设置对比度控制
	OLED_WriteCommand(0xCF);

	OLED_WriteCommand(0xD9);	//设置预充电周期
	OLED_WriteCommand(0xF1);

	OLED_WriteCommand(0xDB);	//设置VCOMH取消选择级别
	OLED_WriteCommand(0x30);

	OLED_WriteCommand(0xA4);	//设置整个显示打开/关闭

	OLED_WriteCommand(0xA6);	//设置正常/倒转显示

	OLED_WriteCommand(0x8D);	//设置充电泵
	OLED_WriteCommand(0x14);

	OLED_WriteCommand(0xAF);	//开启显示
		
	OLED_Clear();				//OLED清屏
}

/*********************功能函数*/


/*****************江协科技|版权所有****************/
/*****************jiangxiekeji.com*****************/
