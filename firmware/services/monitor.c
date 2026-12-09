#include "monitor.h"

#include <stdbool.h>

#include "eventlog.h"
#include "memstat.h"
#include "perf.h"
#include "serial.h"
#include "tim.h"

typedef struct {
    uint32_t overrun, framing, noise, parity, rx_dropped, dma_errors;
    uint32_t timer_late;
} counters_t;

static counters_t s_prev;
static uint32_t   s_last_ms;
static uint32_t   s_checks;
static uint32_t   s_alerts;
static bool       s_stack_warned;

static void sample(counters_t *c)
{
    serial_stats_t ss;
    tim6_status_t  ts;

    serial_get_stats(&ss);
    tim6_get_status(&ts);

    c->overrun    = ss.overrun;
    c->framing    = ss.framing;
    c->noise      = ss.noise;
    c->parity     = ss.parity;
    c->rx_dropped = ss.rx_dropped;
    c->dma_errors = ss.dma_errors;
    c->timer_late = ts.late_ticks;
}

/* A counter going down means somebody reset the statistics; then the
   current value is all new. */
static void check(uint32_t now, uint32_t prev, ev_code_t code)
{
    uint32_t delta = (now >= prev) ? (now - prev) : now;
    if (delta != 0U) {
        eventlog_add(code, delta);
        s_alerts++;
    }
}

void monitor_init(uint32_t now_ms)
{
    sample(&s_prev);
    s_last_ms = now_ms;
}

void monitor_poll(uint32_t now_ms)
{
    if ((now_ms - s_last_ms) < MONITOR_PERIOD_MS) {
        return;
    }
    s_last_ms = now_ms;
    s_checks++;

    counters_t cur;
    sample(&cur);
    check(cur.overrun,    s_prev.overrun,    EV_UART_OVERRUN);
    check(cur.framing,    s_prev.framing,    EV_UART_FRAMING);
    check(cur.noise,      s_prev.noise,      EV_UART_NOISE);
    check(cur.parity,     s_prev.parity,     EV_UART_PARITY);
    check(cur.rx_dropped, s_prev.rx_dropped, EV_UART_RX_DROP);
    check(cur.dma_errors, s_prev.dma_errors, EV_DMA_ERROR);
    check(cur.timer_late, s_prev.timer_late, EV_TIMER_LATE);
    s_prev = cur;

    uint32_t loop_max = perf_take_loop_max_us();
    if (loop_max >= MONITOR_LOOP_STALL_US) {
        eventlog_add(EV_LOOP_STALL, loop_max);
        s_alerts++;
    }

    if (!s_stack_warned) {
        uint32_t peak = memstat_stack_peak();
        if (peak * 100U >= memstat_stack_usable() * MONITOR_STACK_WARN_PCT) {
            eventlog_add(EV_STACK_HIGH, peak);
            s_alerts++;
            s_stack_warned = true;
        }
    }
}

uint32_t monitor_checks(void)
{
    return s_checks;
}

uint32_t monitor_alerts(void)
{
    return s_alerts;
}
