/*
 * SysTick time base (Cortex-M4 core peripheral, ARMv7-M ARM B3.3).
 *
 * 24-bit down counter clocked from HCLK (CLKSOURCE = 1). It reloads from
 * LOAD when it reaches 0 and raises the SysTick exception if TICKINT = 1.
 * At 180 MHz, 1 ms = 180 000 counts, well inside the 24-bit limit.
 */

#include "systick.h"
#include "stm32f4xx.h"

static volatile uint32_t s_ticks;

void systick_init(uint32_t hclk_hz, uint32_t tick_hz)
{
    uint32_t reload = (hclk_hz / tick_hz) - 1U;

    SysTick->CTRL = 0U;                         /* stop while configuring */
    SysTick->LOAD = reload & SysTick_LOAD_RELOAD_Msk;
    SysTick->VAL  = 0U;                         /* any write clears it */
    NVIC_SetPriority(SysTick_IRQn, (1UL << __NVIC_PRIO_BITS) - 1UL);  /* lowest */
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk
                  | SysTick_CTRL_TICKINT_Msk
                  | SysTick_CTRL_ENABLE_Msk;
}

void SysTick_Handler(void)
{
    s_ticks++;
}

uint32_t systick_millis(void)
{
    /* 32-bit aligned read is atomic on Cortex-M, no need to mask IRQs */
    return s_ticks;
}

void systick_delay_ms(uint32_t ms)
{
    uint32_t start = s_ticks;
    /* Unsigned subtraction handles the 49.7-day wrap-around */
    while ((s_ticks - start) < ms) {
    }
}
