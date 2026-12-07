#ifndef CRITICAL_H
#define CRITICAL_H

/*
 * Short critical sections by masking interrupts via PRIMASK.
 *
 * The previous PRIMASK value is saved and restored, so these nest safely
 * and do not accidentally re-enable interrupts inside an outer section.
 * Keep the protected code to a few instructions: interrupt latency for the
 * whole system grows by however long the section takes.
 */

#include <stdint.h>
#include "stm32f4xx.h"

static inline uint32_t critical_enter(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static inline void critical_exit(uint32_t primask)
{
    __set_PRIMASK(primask);
}

#endif /* CRITICAL_H */
