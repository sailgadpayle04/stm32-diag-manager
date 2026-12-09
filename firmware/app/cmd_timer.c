/* Timer commands: TIM6 periodic interrupt control and jitter statistics. */

#include "commands.h"

#include "cli.h"
#include "cli_args.h"
#include "eventlog.h"
#include "tim.h"

static cli_status_t timer_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    tim6_status_t s;
    tim6_get_status(&s);

    cli_printf("TIM2  1 MHz free-running, now %lu us\r\n", (unsigned long)tim2_us());
    cli_printf("TIM6  %s, requested %lu Hz, actual %lu.%03lu Hz\r\n",
               s.running ? "running" : "stopped", (unsigned long)s.requested_hz,
               (unsigned long)(s.actual_mhz / 1000U), (unsigned long)(s.actual_mhz % 1000U));
    cli_printf("      timer clock %lu Hz, PSC %lu, ARR %lu\r\n",
               (unsigned long)tim_apb1_clock_hz(), (unsigned long)s.psc, (unsigned long)s.arr);
    uint32_t nominal = (s.requested_hz != 0U) ? 1000000U / s.requested_hz : 0U;
    cli_printf("      ticks %lu, period nominal %lu us, min %lu us, max %lu us, late %lu\r\n",
               (unsigned long)s.ticks, (unsigned long)nominal,
               (unsigned long)s.period_min_us, (unsigned long)s.period_max_us,
               (unsigned long)s.late_ticks);
    if (s.ticks > 0U) {
        cli_printf("      IRQ latency %lu..%lu ns (resolution %lu ns), handler max %lu cycles\r\n",
                   (unsigned long)s.latency_min_ns, (unsigned long)s.latency_max_ns,
                   (unsigned long)s.latency_res_ns, (unsigned long)s.isr_max_cycles);
    }
    return CLI_OK;
}

static cli_status_t start_at(uint32_t hz)
{
    if (!tim6_start(hz)) {
        return cli_error(CLI_ERR_EXEC, "could not start TIM6 at %lu Hz", (unsigned long)hz);
    }
    eventlog_add(EV_TIMER_RATE, hz);
    cli_printf("TIM6 running at %lu Hz\r\n", (unsigned long)hz);
    return CLI_OK;
}

static cli_status_t timer_start(int argc, char *argv[])
{
    uint32_t hz;
    if (argc == 1) {
        cli_status_t st = cli_arg_u32("hz", argv[0], TIM6_RATE_MIN_HZ, TIM6_RATE_MAX_HZ, &hz);
        if (st != CLI_OK) {
            return st;
        }
    } else {
        tim6_status_t s;
        tim6_get_status(&s);
        hz = (s.requested_hz != 0U) ? s.requested_hz : 100U;
    }
    return start_at(hz);
}

static cli_status_t timer_stop(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    tim6_stop();
    eventlog_add(EV_TIMER_RATE, 0U);
    cli_puts("TIM6 stopped\r\n");
    return CLI_OK;
}

static cli_status_t timer_reset(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    tim6_reset_stats();
    cli_puts("TIM6 statistics cleared\r\n");
    return CLI_OK;
}

static const cli_cmd_t k_cmds[] = {
    { "timer status", "",     "TIM2/TIM6 configuration and jitter",       0U, 0U, timer_status },
    { "timer start",  "[hz]", "start TIM6 interrupt (1..10000 Hz)",        0U, 1U, timer_start },
    { "timer stop",   "",     "stop the TIM6 interrupt",                   0U, 0U, timer_stop },
    { "timer reset",  "",     "clear TIM6 tick and jitter statistics",     0U, 0U, timer_reset },
};

void cmd_timer_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
