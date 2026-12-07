/* Developer / test commands. */

#include "commands.h"

#include "cli.h"
#include "cli_args.h"
#include "console.h"
#include "selftest.h"
#include "serial.h"
#include "systick.h"

#define LOOP_DELAY_MAX_MS   1000UL
#define TXTEST_MAX_BYTES    4096UL

static uint32_t s_loop_delay_ms;

uint32_t cmd_debug_loop_delay_ms(void)
{
    return s_loop_delay_ms;
}

static cli_status_t debug_loopdelay(int argc, char *argv[])
{
    if (argc == 1) {
        cli_status_t st = cli_arg_u32("ms", argv[0], 0U, LOOP_DELAY_MAX_MS, &s_loop_delay_ms);
        if (st != CLI_OK) {
            return st;
        }
    }
    cli_printf("main loop delay %lu ms\r\n", (unsigned long)s_loop_delay_ms);
    return CLI_OK;
}

/* Queue a block of text and measure how long the caller is blocked.
   With DMA/IRQ the call returns once the data is in the TX ring; in POLL
   mode only after the last byte has been shifted out. */
static cli_status_t debug_txtest(int argc, char *argv[])
{
    static const char k_line[] =
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n";  /* 64 */
    const uint32_t line_len = sizeof k_line - 1U;
    uint32_t req;

    (void)argc;
    cli_status_t st = cli_arg_u32("bytes", argv[0], 1U, TXTEST_MAX_BYTES, &req);
    if (st != CLI_OK) {
        return st;
    }

    uint32_t lines = (req + line_len - 1U) / line_len;
    uint32_t bytes = lines * line_len;

    serial_flush();
    uint32_t t0 = systick_millis();
    for (uint32_t i = 0U; i < lines; i++) {
        console_write(k_line, line_len);
    }
    uint32_t queued_ms = systick_millis() - t0;
    serial_flush();
    uint32_t done_ms = systick_millis() - t0;
    uint32_t wire_ms = (bytes * 10U * 1000U) / serial_actual_baud();   /* 8N1 */

    cli_printf("txtest: %lu bytes, CPU blocked %lu ms, on the wire %lu ms "
               "(theory %lu ms), mode %s\r\n",
               (unsigned long)bytes, (unsigned long)queued_ms,
               (unsigned long)done_ms, (unsigned long)wire_ms,
               serial_mode_name(serial_get_mode()));
    return CLI_OK;
}

static cli_status_t debug_selftest(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    return (selftest_run() == 0U) ? CLI_OK
                                  : cli_error(CLI_ERR_EXEC, "selftest failed");
}

/* Shows how the tokenizer split the line - handy for checking quoting. */
static cli_status_t debug_echo(int argc, char *argv[])
{
    cli_printf("%d argument(s):", argc);
    for (int i = 0; i < argc; i++) {
        cli_printf(" [%s]", argv[i]);
    }
    cli_puts("\r\n");
    return CLI_OK;
}

static const cli_cmd_t k_cmds[] = {
    { "debug loopdelay", "[ms]",      "add a delay to every main loop pass (0..1000)", 0U, 1U, debug_loopdelay },
    { "debug txtest",    "<bytes>",   "measure how long sending blocks the CPU",       1U, 1U, debug_txtest },
    { "debug selftest",  "",          "run on-target unit tests",                      0U, 0U, debug_selftest },
    { "debug echo",      "[args...]", "print the arguments as tokenised",              0U, CLI_ARGS_ANY, debug_echo },
};

void cmd_debug_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
