#ifndef DWT_H
#define DWT_H

/*
 * DWT cycle counter (ARMv7-M ARM C1.8). 32-bit count of core clock cycles:
 * 5.56 ns resolution at 180 MHz, wraps after 23.8 s. Reading it costs one
 * load, so it is cheap enough to bracket single functions or ISRs.
 *
 * It stops while the core sleeps (WFI), so it can't measure idle time;
 * TIM2 is used for that.
 */

#include <stdint.h>
#include "stm32f4xx.h"

static inline void dwt_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;     /* power up DWT/ITM */
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static inline uint32_t dwt_cycles(void)
{
    return DWT->CYCCNT;
}

#endif /* DWT_H */
