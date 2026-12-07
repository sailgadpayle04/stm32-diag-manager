/*
 * STM32 Embedded Diagnostic & Management System
 *
 * Stage: Module 4 - command-line interface (bare-metal superloop)
 *
 * main() only brings the system up and runs the loop. Commands live in
 * app/cmd_*.c and are dispatched by the CLI engine in cli/.
 */

#include <stdint.h>

#include "board.h"
#include "cli.h"
#include "commands.h"
#include "console.h"
#include "led_ctrl.h"
#include "nvic.h"
#include "rcc.h"
#include "serial.h"
#include "systick.h"
#include "version.h"

#define CONSOLE_BAUD    115200UL
#define PROMPT          "STM32> "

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
    console_puts("Type 'help' for the command list.\r\n\r\n");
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

    cli_init(console_write);
    cmd_board_register();
    cmd_system_register();
    cmd_serial_register();
    cmd_debug_register();

    print_banner();
    console_puts(PROMPT);

    for (;;) {
        uint32_t now = systick_millis();

        board_button_poll(now);
        if (board_button_take_press()) {
            uint32_t period = led_ctrl_next_preset();
            console_printf("\r\n[B1] blink period %lu ms\r\n" PROMPT, (unsigned long)period);
        }
        led_ctrl_poll(now);

        const char *line;
        if (console_poll_line(&line)) {
            (void)cli_execute(line);
            console_puts(PROMPT);
        }

        uint32_t delay = cmd_debug_loop_delay_ms();
        if (delay != 0U) {
            systick_delay_ms(delay);        /* simulated busy work */
        }
    }
}
