#ifndef UART_H
#define UART_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

extern UART_HandleTypeDef huart1;

void MX_USART1_UART_Init(void);
void UART1_StartReceive(void);
uint8_t UART1_ReadLine(char *outBuf, uint16_t maxLen);
void UART1_SendString(const char *str);

#endif