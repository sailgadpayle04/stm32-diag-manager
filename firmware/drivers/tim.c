#include "tim.h"

#include <stddef.h>

#include "critical.h"
#include "dwt.h"
#include "nvic.h"
#include "rcc.h"

static volatile uint32_t s_ticks;
static volatile uint32_t s_last_us;
static volatile uint32_t s_min_us;
static volatile uint32_t s_max_us;
static volatile uint32_t s_late;
static volatile uint32_t s_lat_min;     /* in TIM6 counter ticks */
static volatile uint32_t s_lat_max;
static volatile uint32_t s_isr_max;     /* cycles */
static uint32_t          s_nominal_us;
static uint32_t          s_requested_hz;
static tim6_callback_t   s_callback;

uint32_t tim_apb1_clock_hz(void)
{
    uint32_t pclk1 = rcc_get_pclk1();
    bool div1 = (RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1;
    return div1 ? pclk1 : 2U * pclk1;
}

/* ---- TIM2: microsecond time base ------------------------------------------ */

void tim2_us_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;

    TIM2->CR1 = 0U;
    TIM2->PSC = (tim_apb1_clock_hz() / 1000000U) - 1U;     /* 90 MHz / 90 = 1 MHz */
    TIM2->ARR = 0xFFFFFFFFUL;                               /* full 32-bit range */
    TIM2->CNT = 0U;
    /* PSC is buffered: it only takes effect at the next update event.
       Force one with UG so the first count is already at 1 MHz. */
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0U;
    TIM2->CR1 = TIM_CR1_CEN;
}

/* ---- TIM6: periodic interrupt ---------------------------------------------- */

void TIM6_DAC_IRQHandler(void)
{
    /* Read first: counter ticks elapsed since the update event that raised
       this interrupt = entry latency (stacking, vector fetch, prologue). */
    uint32_t lat = TIM6->CNT;
    uint32_t c0  = dwt_cycles();

    if ((TIM6->SR & TIM_SR_UIF) == 0U) {
        return;                         /* shared with DAC underrun; not ours */
    }
    /* rc_w0 flag: write 0 to clear, 1 elsewhere leaves other flags alone.
       Clear early: the write needs a few cycles to reach the peripheral,
       and clearing at the very end can re-trigger the IRQ (tail-chaining
       on a flag that is still set). */
    TIM6->SR = ~TIM_SR_UIF;

    uint32_t now = tim2_us();
    if (s_ticks > 0U) {
        uint32_t dt = now - s_last_us;
        if (dt < s_min_us) { s_min_us = dt; }
        if (dt > s_max_us) { s_max_us = dt; }
        if (dt > s_nominal_us + s_nominal_us / 2U) { s_late++; }
    }
    s_last_us = now;
    s_ticks++;

    if (lat < s_lat_min) { s_lat_min = lat; }
    if (lat > s_lat_max) { s_lat_max = lat; }

    if (s_callback != NULL) {
        s_callback();
    }

    uint32_t dur = dwt_cycles() - c0;
    if (dur > s_isr_max) { s_isr_max = dur; }
}

/* Find PSC/ARR for the requested rate. The counter is only 16 bits, so for
   low rates the prescaler has to absorb most of the division:
       f_update = f_tim / ((PSC + 1) * (ARR + 1))                          */
static void compute_divider(uint32_t clk, uint32_t hz, uint32_t *psc, uint32_t *arr)
{
    uint32_t total = clk / hz;                      /* (PSC+1)*(ARR+1) */
    uint32_t div = (total + 65535U) / 65536U;       /* smallest PSC+1 that fits */
    if (div == 0U) {
        div = 1U;
    }
    *psc = div - 1U;
    *arr = (total / div) - 1U;
}

bool tim6_start(uint32_t hz)
{
    if (hz < TIM6_RATE_MIN_HZ || hz > TIM6_RATE_MAX_HZ) {
        return false;
    }

    RCC->APB1ENR |= RCC_APB1ENR_TIM6EN;
    (void)RCC->APB1ENR;

    nvic_disable(TIM6_DAC_IRQn);
    TIM6->CR1 = 0U;

    uint32_t psc, arr;
    compute_divider(tim_apb1_clock_hz(), hz, &psc, &arr);
    TIM6->PSC = psc;
    TIM6->ARR = arr;
    TIM6->CNT = 0U;
    TIM6->EGR = TIM_EGR_UG;             /* load PSC now */
    TIM6->SR = 0U;                      /* UG set UIF; clear it */
    TIM6->DIER = TIM_DIER_UIE;

    s_requested_hz = hz;
    s_nominal_us = 1000000U / hz;
    tim6_reset_stats();

    nvic_set_priority(TIM6_DAC_IRQn, IRQ_PRIO_TIMER);
    nvic_clear_pending(TIM6_DAC_IRQn);
    nvic_enable(TIM6_DAC_IRQn);
    TIM6->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
    return true;
}

void tim6_stop(void)
{
    TIM6->CR1 &= ~TIM_CR1_CEN;
    TIM6->DIER = 0U;
    nvic_disable(TIM6_DAC_IRQn);
}

void tim6_set_callback(tim6_callback_t cb)
{
    s_callback = cb;
}

void tim6_reset_stats(void)
{
    uint32_t pm = critical_enter();
    s_ticks = 0U;
    s_min_us = UINT32_MAX;
    s_max_us = 0U;
    s_late = 0U;
    s_lat_min = UINT32_MAX;
    s_lat_max = 0U;
    s_isr_max = 0U;
    critical_exit(pm);
}

void tim6_get_status(tim6_status_t *out)
{
    uint32_t clk = tim_apb1_clock_hz();

    out->requested_hz = s_requested_hz;
    out->psc = TIM6->PSC;
    out->arr = TIM6->ARR;
    uint64_t denom = (uint64_t)(out->psc + 1U) * (out->arr + 1U);
    out->actual_mhz = (denom != 0U) ? (uint32_t)(((uint64_t)clk * 1000U) / denom) : 0U;
    out->running = (TIM6->CR1 & TIM_CR1_CEN) != 0U;

    uint32_t pm = critical_enter();
    out->ticks = s_ticks;
    out->period_min_us = (s_min_us == UINT32_MAX) ? 0U : s_min_us;
    out->period_max_us = s_max_us;
    out->late_ticks = s_late;
    uint32_t lat_min = s_lat_min, lat_max = s_lat_max;
    out->isr_max_cycles = s_isr_max;
    critical_exit(pm);

    /* ns per counter tick = (PSC+1) * 1e9 / f_tim */
    uint64_t tick_ps = ((uint64_t)(out->psc + 1U) * 1000000000000ULL) / clk;
    out->latency_res_ns = (uint32_t)(tick_ps / 1000U);
    out->latency_min_ns = (lat_min == UINT32_MAX) ? 0U : (uint32_t)((lat_min * tick_ps) / 1000U);
    out->latency_max_ns = (uint32_t)((lat_max * tick_ps) / 1000U);
}
