/*
 * NVIC access without the CMSIS NVIC_* helpers, to show the registers.
 *
 *   ISER[n] / ICER[n]   write 1 to enable / disable IRQ (32 per register)
 *   ISPR[n] / ICPR[n]   write 1 to set / clear pending
 *   IP[irq]             one byte per IRQ; STM32F4 implements the top 4 bits
 *   SCB->AIRCR.PRIGROUP split of those bits into pre-emption / sub-priority.
 *                       Writes to AIRCR need VECTKEY = 0x05FA or are ignored.
 *
 * Only peripheral IRQs (IRQn >= 0) are handled here. Core exceptions such
 * as SysTick have their priority in SCB->SHP instead.
 */

#include "nvic.h"

void nvic_set_priority_grouping(void)
{
    /* PRIGROUP = 3: bits [7:4] are all pre-emption priority (16 levels),
       no sub-priority. This is also what FreeRTOS requires on Cortex-M. */
    uint32_t aircr = SCB->AIRCR;
    aircr &= ~(SCB_AIRCR_VECTKEY_Msk | SCB_AIRCR_PRIGROUP_Msk);
    aircr |= (0x05FAUL << SCB_AIRCR_VECTKEY_Pos) | (3UL << SCB_AIRCR_PRIGROUP_Pos);
    SCB->AIRCR = aircr;
}

void nvic_set_priority(IRQn_Type irq, uint32_t prio)
{
    NVIC->IP[(uint32_t)irq] = (uint8_t)((prio << (8U - __NVIC_PRIO_BITS)) & 0xFFU);
}

void nvic_enable(IRQn_Type irq)
{
    NVIC->ISER[(uint32_t)irq >> 5] = 1UL << ((uint32_t)irq & 31U);
}

void nvic_disable(IRQn_Type irq)
{
    NVIC->ICER[(uint32_t)irq >> 5] = 1UL << ((uint32_t)irq & 31U);
    /* Make sure the disable has taken effect before we continue,
       e.g. before reconfiguring the peripheral the IRQ belongs to. */
    __DSB();
    __ISB();
}

void nvic_clear_pending(IRQn_Type irq)
{
    NVIC->ICPR[(uint32_t)irq >> 5] = 1UL << ((uint32_t)irq & 31U);
}

uint32_t nvic_is_enabled(IRQn_Type irq)
{
    return (NVIC->ISER[(uint32_t)irq >> 5] >> ((uint32_t)irq & 31U)) & 1U;
}

void nvic_system_reset(void)
{
    __DSB();                        /* finish outstanding memory accesses */
    SCB->AIRCR = (0x05FAUL << SCB_AIRCR_VECTKEY_Pos)    /* write key */
               | (SCB->AIRCR & SCB_AIRCR_PRIGROUP_Msk)  /* keep grouping */
               | SCB_AIRCR_SYSRESETREQ_Msk;
    __DSB();
    for (;;) {
        /* reset takes a few cycles to assert */
    }
}
