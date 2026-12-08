/* Event log commands. */

#include "commands.h"

#include "cli.h"
#include "cli_args.h"
#include "eventlog.h"
#include "flash.h"
#include "serial.h"
#include "tim.h"

#define LOG_READ_DEFAULT    16U

static void print_header(void)
{
    cli_puts("  seq boot    time_ms lvl  source event          value\r\n");
}

static void print_entry(const ev_entry_t *e)
{
    cli_printf("%5u %4u %10lu %s %-6s %-14s 0x%08lX (%lu)\r\n",
               e->seq, e->boot, (unsigned long)e->time_ms,
               eventlog_level_name(e->level), eventlog_source_name(e->code),
               eventlog_code_name(e->code), (unsigned long)e->value,
               (unsigned long)e->value);
}

static cli_status_t log_read(int argc, char *argv[])
{
    uint32_t n = LOG_READ_DEFAULT;
    if (argc == 1) {
        cli_status_t st = cli_arg_u32("count", argv[0], 1U, EVENTLOG_CAPACITY, &n);
        if (st != CLI_OK) {
            return st;
        }
    }
    ev_stats_t s;
    eventlog_get_stats(&s);
    if (n > s.stored) {
        n = s.stored;
    }
    if (n == 0U) {
        cli_puts("log is empty\r\n");
        return CLI_OK;
    }
    /* Oldest of the requested window first, so it reads top to bottom. */
    print_header();
    for (uint32_t i = n; i > 0U; i--) {
        ev_entry_t e;
        if (eventlog_get_newest(i - 1U, &e)) {
            print_entry(&e);
        }
    }
    return CLI_OK;
}

static cli_status_t log_stats(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    ev_stats_t s;
    eventlog_get_stats(&s);
    cli_printf("entries %lu/%u, total %lu, overwritten %lu\r\n",
               (unsigned long)s.stored, EVENTLOG_CAPACITY,
               (unsigned long)s.total, (unsigned long)s.overwritten);
    cli_printf("info %lu, warn %lu, error %lu\r\n", (unsigned long)s.by_level[0],
               (unsigned long)s.by_level[1], (unsigned long)s.by_level[2]);
    cli_printf("kept across last reset: %s\r\n", s.survived_reset ? "yes" : "no");
    return CLI_OK;
}

static cli_status_t log_clear(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    eventlog_clear();
    cli_puts("log cleared\r\n");
    return CLI_OK;
}

static cli_status_t log_save(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    uint32_t count, stall_ms;

    /* The erase stalls the CPU, interrupts included. Let the echo and any
       queued output leave first, or it sits in the TX ring meanwhile. */
    serial_flush();

    /* Timed with TIM2: it counts in hardware through the stall. */
    uint32_t us0 = tim2_us();
    int st = eventlog_save(&count, &stall_ms);
    uint32_t us = tim2_us() - us0;
    if (st != 0) {
        return cli_error(CLI_ERR_EXEC, "flash write failed: %s",
                         flash_status_str((flash_status_t)st));
    }
    cli_printf("saved %lu entries to flash sector 7 in %lu ms (uptime corrected by %lu ms)\r\n",
               (unsigned long)count, (unsigned long)(us / 1000U), (unsigned long)stall_ms);
    return CLI_OK;
}

static cli_status_t log_saved(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    const ev_flash_header_t *h;
    const ev_entry_t *e;
    ev_saved_status_t st = eventlog_saved(&h, &e);
    if (st == EV_SAVED_EMPTY) {
        cli_puts("no saved log in flash\r\n");
        return CLI_OK;
    }
    if (st != EV_SAVED_OK) {
        return cli_error(CLI_ERR_EXEC, "saved log invalid: %s",
                         eventlog_saved_status_str(st));
    }
    cli_printf("saved at boot #%lu, uptime %lu ms, %u entries, CRC 0x%08lX ok\r\n",
               (unsigned long)h->boot, (unsigned long)h->time_ms, h->count,
               (unsigned long)h->crc);
    if (h->count != 0U) {
        print_header();
        for (uint32_t i = 0; i < h->count; i++) {
            print_entry(&e[i]);
        }
    }
    return CLI_OK;
}

static const cli_cmd_t k_cmds[] = {
    { "log read",  "[count]", "show the newest events (default 16)",   0U, 1U, log_read },
    { "log stats", "",        "event counts by level",                 0U, 0U, log_stats },
    { "log clear", "",        "empty the RAM log",                     0U, 0U, log_clear },
    { "log save",  "",        "copy the log to flash sector 7",        0U, 0U, log_save },
    { "log saved", "",        "show the copy stored in flash",         0U, 0U, log_saved },
};

void cmd_log_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
