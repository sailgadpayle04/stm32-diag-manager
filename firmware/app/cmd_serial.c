/* Commands for the serial transport (comm/serial.c). */

#include "commands.h"

#include "cli.h"
#include "cli_args.h"
#include "eventlog.h"
#include "serial.h"

static cli_status_t serial_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    serial_stats_t st;
    serial_buffers_t bu;

    serial_get_stats(&st);
    serial_get_buffers(&bu);

    cli_printf("mode        %s\r\n", serial_mode_name(serial_get_mode()));
    cli_printf("baud        %lu\r\n", (unsigned long)serial_actual_baud());
    cli_printf("rx bytes    %-10lu dropped  %lu\r\n",
               (unsigned long)st.rx_bytes, (unsigned long)st.rx_dropped);
    cli_printf("tx bytes    %-10lu waits    %lu\r\n",
               (unsigned long)st.tx_bytes, (unsigned long)st.tx_full_waits);
    cli_printf("irqs        usart %lu  dma-rx %lu  dma-tx %lu  idle %lu\r\n",
               (unsigned long)st.uart_irqs, (unsigned long)st.dma_rx_irqs,
               (unsigned long)st.dma_tx_irqs, (unsigned long)st.idle_events);
    cli_printf("errors      overrun %lu  framing %lu  noise %lu  parity %lu  dma %lu\r\n",
               (unsigned long)st.overrun, (unsigned long)st.framing,
               (unsigned long)st.noise, (unsigned long)st.parity,
               (unsigned long)st.dma_errors);
    cli_printf("rx ring     %lu/%lu used, peak %lu   (dma buffer %lu)\r\n",
               (unsigned long)bu.rx_used, (unsigned long)bu.rx_size,
               (unsigned long)bu.rx_high_water, (unsigned long)bu.rx_dma_size);
    cli_printf("tx ring     %lu/%lu used, peak %lu\r\n",
               (unsigned long)bu.tx_used, (unsigned long)bu.tx_size,
               (unsigned long)bu.tx_high_water);
    return CLI_OK;
}

static cli_status_t serial_mode(int argc, char *argv[])
{
    static const char *const k_modes[] = { "poll", "irq", "dma" };
    static const serial_mode_t k_map[] = { SERIAL_MODE_POLL, SERIAL_MODE_IRQ, SERIAL_MODE_DMA };
    size_t idx;

    (void)argc;
    cli_status_t st = cli_arg_choice("mode", argv[0], k_modes, 3U, &idx);
    if (st != CLI_OK) {
        return st;
    }
    serial_set_mode(k_map[idx]);
    eventlog_add(EV_SERIAL_MODE, (uint32_t)k_map[idx]);
    cli_printf("serial transport: %s\r\n", serial_mode_name(k_map[idx]));
    return CLI_OK;
}

static cli_status_t serial_reset(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    serial_reset_stats();
    cli_puts("serial statistics cleared\r\n");
    return CLI_OK;
}

static const cli_cmd_t k_cmds[] = {
    { "serial status", "",               "transport statistics and buffer usage", 0U, 0U, serial_status },
    { "serial mode",   "<poll|irq|dma>", "switch serial transport",               1U, 1U, serial_mode },
    { "serial reset",  "",               "clear serial statistics",               0U, 0U, serial_reset },
};

void cmd_serial_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
