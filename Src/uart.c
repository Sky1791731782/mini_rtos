#include "uart.h"
#include "main.h"
#include <string.h>

#define UART_RX_BUF_SIZE 64U

UART_HandleTypeDef huart1;

static uint8_t rx_byte = 0;
static char rx_buf[UART_RX_BUF_SIZE];
static volatile uint16_t rx_len = 0;
static volatile uint8_t rx_line_ready = 0;

void UART1_StartReceive(void)
{
    rx_len = 0;
    rx_line_ready = 0;
    HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
}

void UART1_SendString(const char *str)
{
    if (str == NULL) return;
    HAL_UART_Transmit(&huart1, (uint8_t *)str, (uint16_t)strlen(str), 100);
}

/* 主循环非阻塞取一行：有完整一行返回 1，否则返回 0 */
uint8_t UART1_ReadLine(char *outBuf, uint16_t maxLen)
{
    if (outBuf == NULL || maxLen == 0 || !rx_line_ready)
    {
        return 0;
    }

    uint16_t copyLen = rx_len;
    if (copyLen >= maxLen)
    {
        copyLen = maxLen - 1U;
    }
    memcpy(outBuf, rx_buf, copyLen);
    outBuf[copyLen] = '\0';

    /* 拷完再清标志，防止中断和主循环同时读写 rx_buf（防撕裂） */
    rx_len = 0;
    rx_line_ready = 0;
    return 1;
}

/* 每收到 1 字节自动触发 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        /* 若上一行主循环还没取走，先忽略新字节，避免冲坏缓冲 */
        if (!rx_line_ready)
        {
            if (rx_byte == '\r')
            {
                /* 忽略 Windows 换行符里的 \r */
            }
            else if (rx_byte == '\n')
            {
                if (rx_len > 0)
                {
                    rx_buf[rx_len] = '\0';
                    rx_line_ready = 1;
                }
            }
            else if (rx_len < (UART_RX_BUF_SIZE - 1U))
            {
                rx_buf[rx_len++] = (char)rx_byte;
            }
            else
            {
                /* 超长异常行，清空重来 */
                rx_len = 0;
            }
        }

        /* 关键：重新挂上接收下一字节 */
        HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
    }
}

/* 收到毛刺/溢出错误后自动恢复接收 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        rx_len = 0;
        HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
    }
}

void MX_USART1_UART_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        Error_Handler();
    }
}