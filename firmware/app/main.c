/*
 * STM32 Embedded Diagnostic & Management System
 *
 * Stage: Module 3 - interrupt + DMA serial with ring buffers (superloop)
 *
 * - Clock tree 180 MHz (HSI + PLL), SysTick 1 ms
 * - NVIC priority grouping set for pre-emption only
 * - Console on USART2 through comm/serial: poll, irq or dma transport,
 *   switchable at run time for comparison (default: dma)
 * - LD2 blinks, B1 cycles the blink period (debounced)
 * - Temporary command handling; replaced by the CLI parser in Module 4
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "console.h"
#include "nvic.h"
#include "rcc.h"
#include "selftest.h"
#include "serial.h"
#include "systick.h"

#define FW_NAME         "STM32 DEVICE MANAGER"
#define FW_VERSION      "0.3.0"
#define CONSOLE_BAUD    115200UL
#define PROMPT          "STM32> "

#define LOOP_DELAY_MAX_MS   1000UL
#define TXTEST_MAX_BYTES    4096UL

static const uint32_t k_blink_periods[] = { 500U, 250U, 100U };
#define NUM_BLINK_PERIODS (sizeof k_blink_periods / sizeof k_blink_periods[0])

typedef enum {
    LED_MODE_BLINK,
    LED_MODE_MANUAL,
} led_mode_t;

static led_mode_t s_led_mode = LED_MODE_BLINK;
static uint32_t   s_blink_idx;
static uint32_t   s_loop_delay_ms;      /* artificial main loop load */

static uint32_t     s_reset_flags;
static rcc_status_t s_clock_status;

static void print_banner(void)
{
    console_puts("\r\n" FW_NAME " v" FW_VERSION "\r\n");
    console_puts("Build: " __DATE__ " " __TIME__ "\r\n");
    console_printf("Reset cause: %s (RCC_CSR flags 0x%08lX)\r\n",
                   rcc_reset_cause_str(s_reset_flags), (unsigned long)s_reset_flags);
    if (s_clock_status != RCC_OK) {
        console_printf("WARNING: clock init failed (%s), running on %s\r\n",
                       rcc_status_str(s_clock_status), rcc_sysclk_source_str());
    }
    console_printf("SYSCLK %lu Hz (%s), PCLK1 %lu Hz, PCLK2 %lu Hz\r\n",
                   (unsigned long)rcc_get_sysclk(), rcc_sysclk_source_str(),
                   (unsigned long)rcc_get_pclk1(), (unsigned long)rcc_get_pclk2());
    console_printf("Console %lu baud requested, %lu actual, transport %s\r\n",
                   (unsigned long)CONSOLE_BAUD, (unsigned long)console_actual_baud(),
                   serial_mode_name(serial_get_mode()));
    console_puts("Type 'help' for the temporary command list.\r\n\r\n");
}

static void cmd_serial_show(void)
{
    serial_stats_t st;
    serial_buffers_t bu;

    serial_get_stats(&st);
    serial_get_buffers(&bu);

    console_printf("mode        %s\r\n", serial_mode_name(serial_get_mode()));
    console_printf("rx bytes    %-10lu dropped  %lu\r\n",
                   (unsigned long)st.rx_bytes, (unsigned long)st.rx_dropped);
    console_printf("tx bytes    %-10lu waits    %lu\r\n",
                   (unsigned long)st.tx_bytes, (unsigned long)st.tx_full_waits);
    console_printf("irqs        usart %lu  dma-rx %lu  dma-tx %lu  idle %lu\r\n",
                   (unsigned long)st.uart_irqs, (unsigned long)st.dma_rx_irqs,
                   (unsigned long)st.dma_tx_irqs, (unsigned long)st.idle_events);
    console_printf("errors      overrun %lu  framing %lu  noise %lu  parity %lu  dma %lu\r\n",
                   (unsigned long)st.overrun, (unsigned long)st.framing,
                   (unsigned long)st.noise, (unsigned long)st.parity,
                   (unsigned long)st.dma_errors);
    console_printf("rx ring     %lu/%lu used, peak %lu   (dma buffer %lu)\r\n",
                   (unsigned long)bu.rx_used, (unsigned long)bu.rx_size,
                   (unsigned long)bu.rx_high_water, (unsigned long)bu.rx_dma_size);
    console_printf("tx ring     %lu/%lu used, peak %lu\r\n",
                   (unsigned long)bu.tx_used, (unsigned long)bu.tx_size,
                   (unsigned long)bu.tx_high_water);
    console_printf("loop delay  %lu ms\r\n", (unsigned long)s_loop_delay_ms);
}

static void cmd_serial_mode(const char *arg)
{
    serial_mode_t mode;

    if (strcmp(arg, "poll") == 0) {
        mode = SERIAL_MODE_POLL;
    } else if (strcmp(arg, "irq") == 0) {
        mode = SERIAL_MODE_IRQ;
    } else if (strcmp(arg, "dma") == 0) {
        mode = SERIAL_MODE_DMA;
    } else {
        console_puts("usage: serial mode poll|irq|dma\r\n");
        return;
    }
    serial_set_mode(mode);
    console_printf("serial transport: %s\r\n", serial_mode_name(mode));
}

/* Queue a block of text and measure how long the CPU is held up doing it.
   With DMA/IRQ the call returns as soon as the data is in the TX ring; in
   POLL mode it returns only after the last byte has been shifted out. */
static void cmd_txtest(const char *arg)
{
    static const char k_line[] =
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n";  /* 64 */
    const uint32_t line_len = sizeof k_line - 1U;

    unsigned long req = strtoul(arg, NULL, 10);
    if (req == 0UL || req > TXTEST_MAX_BYTES) {
        console_printf("usage: txtest <bytes 1..%lu>\r\n", (unsigned long)TXTEST_MAX_BYTES);
        return;
    }
    uint32_t lines = ((uint32_t)req + line_len - 1U) / line_len;
    uint32_t bytes = lines * line_len;

    serial_flush();                         /* start from an empty TX path */
    uint32_t t0 = systick_millis();
    for (uint32_t i = 0U; i < lines; i++) {
        console_write(k_line, line_len);
    }
    uint32_t queued_ms = systick_millis() - t0;
    serial_flush();
    uint32_t done_ms = systick_millis() - t0;

    uint32_t wire_ms = (bytes * 10U * 1000U) / serial_actual_baud();   /* 8N1 = 10 bits */
    console_printf("txtest: %lu bytes, CPU blocked %lu ms, on the wire %lu ms "
                   "(theory %lu ms), mode %s\r\n",
                   (unsigned long)bytes, (unsigned long)queued_ms,
                   (unsigned long)done_ms, (unsigned long)wire_ms,
                   serial_mode_name(serial_get_mode()));
}

static void cmd_loopdelay(const char *arg)
{
    unsigned long ms = strtoul(arg, NULL, 10);
    if (ms > LOOP_DELAY_MAX_MS) {
        console_printf("usage: loopdelay <0..%lu ms>\r\n", (unsigned long)LOOP_DELAY_MAX_MS);
        return;
    }
    s_loop_delay_ms = (uint32_t)ms;
    console_printf("main loop delay %lu ms\r\n", (unsigned long)s_loop_delay_ms);
}

/* Stopgap command handling until the parser/dispatcher in Module 4. */
static void handle_line(const char *line)
{
    if (line[0] == '\0') {
        return;
    }

    if (strcmp(line, "help") == 0) {
        console_puts("  led on | led off | led blink\r\n"
                     "  button\r\n"
                     "  clocks\r\n"
                     "  serial                    statistics and buffer usage\r\n"
                     "  serial mode poll|irq|dma  switch transport\r\n"
                     "  serial reset              clear statistics\r\n"
                     "  loopdelay <ms>            slow the main loop down (overrun demo)\r\n"
                     "  txtest <bytes>            measure TX blocking time\r\n"
                     "  selftest                  run on-target unit tests\r\n"
                     "  anything else is echoed back\r\n");
    } else if (strcmp(line, "led on") == 0) {
        s_led_mode = LED_MODE_MANUAL;
        board_led_set(true);
        console_puts("LED on\r\n");
    } else if (strcmp(line, "led off") == 0) {
        s_led_mode = LED_MODE_MANUAL;
        board_led_set(false);
        console_puts("LED off\r\n");
    } else if (strcmp(line, "led blink") == 0) {
        s_led_mode = LED_MODE_BLINK;
        console_printf("LED blinking, period %lu ms\r\n",
                       (unsigned long)k_blink_periods[s_blink_idx]);
    } else if (strcmp(line, "button") == 0) {
        console_printf("B1 is %s\r\n", board_button_is_pressed() ? "pressed" : "released");
    } else if (strcmp(line, "clocks") == 0) {
        console_printf("SYSCLK %lu  HCLK %lu  PCLK1 %lu  PCLK2 %lu  (source %s)\r\n",
                       (unsigned long)rcc_get_sysclk(), (unsigned long)rcc_get_hclk(),
                       (unsigned long)rcc_get_pclk1(), (unsigned long)rcc_get_pclk2(),
                       rcc_sysclk_source_str());
    } else if (strcmp(line, "serial") == 0) {
        cmd_serial_show();
    } else if (strncmp(line, "serial mode ", 12) == 0) {
        cmd_serial_mode(line + 12);
    } else if (strcmp(line, "serial reset") == 0) {
        serial_reset_stats();
        console_puts("serial statistics cleared\r\n");
    } else if (strncmp(line, "loopdelay ", 10) == 0) {
        cmd_loopdelay(line + 10);
    } else if (strncmp(line, "txtest ", 7) == 0) {
        cmd_txtest(line + 7);
    } else if (strcmp(line, "selftest") == 0) {
        (void)selftest_run();
    } else {
        console_printf("echo: \"%s\" (%u chars)\r\n", line, (unsigned)strlen(line));
    }
}

int main(void)
{
    /* Capture reset cause before anything else clears it */
    s_reset_flags = rcc_reset_flags_read_and_clear();

    /* If this fails we keep running on HSI so the failure can be reported */
    s_clock_status = rcc_clock_init_180mhz();

    nvic_set_priority_grouping();           /* before any IRQ is enabled */
    systick_init(rcc_get_hclk(), 1000U);
    board_init();
    console_init(CONSOLE_BAUD);

    print_banner();
    console_puts(PROMPT);

    uint32_t last_blink = systick_millis();

    for (;;) {
        uint32_t now = systick_millis();

        board_button_poll(now);
        if (board_button_take_press()) {
            s_blink_idx = (s_blink_idx + 1U) % NUM_BLINK_PERIODS;
            s_led_mode = LED_MODE_BLINK;
            console_printf("\r\n[B1] blink period %lu ms\r\n" PROMPT,
                           (unsigned long)k_blink_periods[s_blink_idx]);
        }

        if (s_led_mode == LED_MODE_BLINK &&
            (now - last_blink) >= k_blink_periods[s_blink_idx]) {
            last_blink = now;
            board_led_toggle();
        }

        const char *line;
        if (console_poll_line(&line)) {
            handle_line(line);
            console_puts(PROMPT);
        }

        if (s_loop_delay_ms != 0U) {
            systick_delay_ms(s_loop_delay_ms);  /* simulated busy work */
        }
    }
}
