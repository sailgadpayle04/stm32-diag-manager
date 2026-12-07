/*
 * STM32 Embedded Diagnostic & Management System
 *
 * Stage: Module 2 - polling UART console (bare metal superloop)
 *
 * - Clock tree set to 180 MHz from HSI + PLL
 * - SysTick 1 ms time base
 * - LD2 blinks, B1 cycles the blink period (debounced)
 * - USART2 @ 115200 8N1 over the ST-LINK virtual COM port
 * - Temporary command handling; replaced by the CLI parser in Module 4
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "board.h"
#include "console.h"
#include "rcc.h"
#include "systick.h"
#include "uart.h"

#define FW_NAME         "STM32 DEVICE MANAGER"
#define FW_VERSION      "0.2.0"
#define CONSOLE_BAUD    115200UL
#define PROMPT          "STM32> "

static const uint32_t k_blink_periods[] = { 500U, 250U, 100U };
#define NUM_BLINK_PERIODS (sizeof k_blink_periods / sizeof k_blink_periods[0])

typedef enum {
    LED_MODE_BLINK,
    LED_MODE_MANUAL,
} led_mode_t;

static led_mode_t s_led_mode = LED_MODE_BLINK;
static uint32_t   s_blink_idx;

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
    console_printf("Console %lu baud requested, %lu actual\r\n",
                   (unsigned long)CONSOLE_BAUD, (unsigned long)console_actual_baud());
    console_puts("Type 'help' for the temporary command list.\r\n\r\n");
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
                     "  uart errors\r\n"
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
    } else if (strcmp(line, "uart errors") == 0) {
        const uart_err_stats_t *e = uart_err_stats();
        console_printf("overrun %lu  framing %lu  noise %lu  parity %lu\r\n",
                       (unsigned long)e->overrun, (unsigned long)e->framing,
                       (unsigned long)e->noise, (unsigned long)e->parity);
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
    }
}
