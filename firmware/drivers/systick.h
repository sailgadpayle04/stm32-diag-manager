#ifndef SYSTICK_H
#define SYSTICK_H

#include <stdint.h>

void     systick_init(uint32_t hclk_hz, uint32_t tick_hz);
uint32_t systick_millis(void);
void     systick_delay_ms(uint32_t ms);

#endif /* SYSTICK_H */
