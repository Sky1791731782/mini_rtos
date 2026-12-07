#include "dwt.h"
#include "stm32f1xx.h"

void DWT_Init(void)
{
    /* trace enable*/
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    /*ctrl disable*/
    DWT->CTRL |= ~DWT_CTRL_CYCCNTENA_Msk;

    /*cyccnt 清0*/
    DWT->CYCCNT = 0U;

    /*ctrl enable*/
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}


uint32_t DWT_ElapsedCycles(uint32_t start,
                           uint32_t end)
{
    return end - start;
}

float DWT_CyclesToUs(uint32_t cycles)
{
    return ((float)cycles * 1000000.0f) / (float) SystemCoreClock;
}