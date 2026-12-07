/**
  ******************************************************************************
  * @file    serial.c
  * @brief   printf retarget over USART1 (huart1, initialized by CubeMX)
  *          115200-8-N-1, TX=PA9 RX=PA10
  ******************************************************************************
  */
#include "serial.h"
#include <stdio.h>

/**
  * @brief  printf retarget for ARMCC (microlib)
  *         All printf() output goes to USART1 via huart1 (usart.c)
  */
int fputc(int ch, FILE *f)
{
	uint8_t c = (uint8_t)ch;
	HAL_UART_Transmit(&huart1, &c, 1, 0xFFFF);
	return ch;
}

/* ---------------------------------------------------------------------------
 * GNU ARM (newlib) printf retarget
 * CubeMX syscalls.c provides a weak _write() that calls __io_putchar().
 * Defining a strong __io_putchar() here routes printf to USART1 under GCC.
 * Keil AC5 builds do not use this (they use fputc above).
 * --------------------------------------------------------------------------- */
#if defined(__GNUC__) && !defined(__ARMCC_VERSION)
int __io_putchar(int ch)
{
	uint8_t c = (uint8_t)ch;
	HAL_UART_Transmit(&huart1, &c, 1, 0xFFFF);
	return ch;
}
#endif
