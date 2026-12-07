#ifndef MINI_RTOS_DWT_H
#define MINI_RTOS_DWT_H

#include "stm32f1xx.h"
#include <stdint.h>

void DWT_Init(void);

static inline uint32_t DWT_GetCycles(void)
{
    return DWT->CYCCNT;
}

uint32_t DWT_ElapsedCycles(uint32_t start,
                           uint32_t end);

float DWT_CyclesToUs(uint32_t cycles);

#endif
