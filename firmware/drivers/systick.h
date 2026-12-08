#ifndef SYSTICK_H
#define SYSTICK_H

#include <stdint.h>

void     systick_init(uint32_t hclk_hz, uint32_t tick_hz);
uint32_t systick_millis(void);
/* Milliseconds since boot without the 49.7-day wrap of systick_millis(). */
uint64_t systick_uptime_ms(void);
void     systick_delay_ms(uint32_t ms);
/* Add time the tick interrupt could not count, e.g. while the CPU was
   stalled by a flash erase (the handler itself lives in flash). */
void     systick_add_ms(uint32_t ms);

#endif /* SYSTICK_H */
