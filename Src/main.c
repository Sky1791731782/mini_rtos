#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "main.h"
#include "dwt.h"
#include "uart.h"
#include "rtos.h"

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
/* Observables for debugger / OpenOCD verification */
volatile uint8_t  dwt_ready = 0;
volatile uint32_t dwt_100ms_cycles = 0;
volatile uint32_t dwt_100ms_us = 0;
volatile uint32_t loop_count = 0;

#define TASK_STACK_SIZE 128U

volatile uint32_t task_a_count = 0U;
volatile uint32_t task_b_count = 0U;

static uint32_t task_a_stack[TASK_STACK_SIZE]
    __attribute__((aligned(8)));

static uint32_t task_b_stack[TASK_STACK_SIZE]
    __attribute__((aligned(8)));

static rtos_tcb_t task_a_tcb;
static rtos_tcb_t task_b_tcb;

static void Task_A(void *arg)
{
    (void)arg;

    while (1)
    {
        task_a_count++;
        rtos_delay(1000);
    }
}

static void Task_B(void *arg)
{
    (void)arg;

    while (1)
    {
        task_b_count++;
        rtos_delay(500);
    }
}

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();
    UART1_StartReceive();

    /* 初始化 RTOS 内核 */
    rtos_init();

    /* 创建任务 A */
    if (rtos_task_create(
            &task_a_tcb,
            task_a_stack,
            TASK_STACK_SIZE,
            Task_A,
            NULL, 2) != 0)
    {
        Error_Handler();
    }

    /* 创建任务 B */
    if (rtos_task_create(
            &task_b_tcb,
            task_b_stack,
            TASK_STACK_SIZE,
            Task_B,
            NULL, 3) != 0)
    {
        Error_Handler();
    }

    /* 启动第一个任务 */
    rtos_start(&task_a_tcb);

    /* 正常情况下不应该执行到这里 */
    while (1)
    {
    }
}
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
    {
        Error_Handler();
    }
}

static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    gpio.Pin = GPIO_PIN_13;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);
}

void Error_Handler(void)
{
    __disable_irq();
    while (1)
    {
    }
}
