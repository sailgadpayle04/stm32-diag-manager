#ifndef TIM_H
#define TIM_H

/*
 * Hardware timers used by the firmware.
 *
 *   TIM2  32-bit free-running microsecond counter (1 MHz). Used for
 *         timestamps and measuring short intervals; wraps every ~71.6 min.
 *   TIM6  16-bit basic timer, periodic update interrupt at a configurable
 *         rate. Drives periodic work (later: simulated sensor sampling) and
 *         measures its own interrupt jitter against TIM2.
 *
 * Both sit on APB1. Timer clock = PCLK1 when the APB1 prescaler is 1,
 * otherwise 2 x PCLK1 (RM0390 6.2, with RCC_DCKCFGR.TIMPRE = 0).
 * Here PCLK1 = 45 MHz with /4, so the timers run at 90 MHz.
 */

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx.h"

#define TIM6_RATE_MIN_HZ    1U
#define TIM6_RATE_MAX_HZ    10000U

typedef struct {
    uint32_t requested_hz;
    uint32_t psc;               /* register value (divider - 1) */
    uint32_t arr;               /* register value (period - 1) */
    uint32_t actual_mhz;        /* actual rate in milli-hertz */
    bool     running;
    uint32_t ticks;             /* update interrupts since start */
    uint32_t period_min_us;     /* measured interval between interrupts */
    uint32_t period_max_us;
    uint32_t late_ticks;        /* intervals > 1.5 x nominal */
    /* Interrupt latency: TIM6 counter value when the handler starts, i.e.
       timer ticks since the update event. One tick = (PSC+1) timer clocks. */
    uint32_t latency_min_ns;
    uint32_t latency_max_ns;
    uint32_t latency_res_ns;    /* resolution at the current PSC */
    uint32_t isr_max_cycles;    /* longest handler run (DWT) */
} tim6_status_t;

typedef void (*tim6_callback_t)(void);

uint32_t tim_apb1_clock_hz(void);

void     tim2_us_init(void);
static inline uint32_t tim2_us(void) { return TIM2->CNT; }

bool     tim6_start(uint32_t hz);
void     tim6_stop(void);
void     tim6_set_callback(tim6_callback_t cb);
void     tim6_get_status(tim6_status_t *out);
void     tim6_reset_stats(void);

#endif /* TIM_H */
