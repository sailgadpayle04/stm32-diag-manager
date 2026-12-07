/* Commands for the onboard LED and button. */

#include "commands.h"

#include "board.h"
#include "cli.h"
#include "cli_args.h"
#include "led_ctrl.h"

static cli_status_t led_on(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    led_ctrl_set(true);
    cli_puts("LED on\r\n");
    return CLI_OK;
}

static cli_status_t led_off(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    led_ctrl_set(false);
    cli_puts("LED off\r\n");
    return CLI_OK;
}

static cli_status_t led_toggle(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    led_ctrl_toggle();
    cli_printf("LED %s\r\n", board_led_get() ? "on" : "off");
    return CLI_OK;
}

static cli_status_t led_blink(int argc, char *argv[])
{
    uint32_t period = led_ctrl_period();

    if (argc == 1) {
        cli_status_t st = cli_arg_u32("period_ms", argv[0],
                                      LED_PERIOD_MIN_MS, LED_PERIOD_MAX_MS, &period);
        if (st != CLI_OK) {
            return st;
        }
    }
    led_ctrl_blink(period);
    cli_printf("LED blinking, toggle every %lu ms\r\n", (unsigned long)period);
    return CLI_OK;
}

static cli_status_t led_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    if (led_ctrl_is_blinking()) {
        cli_printf("LED blinking, toggle every %lu ms (currently %s)\r\n",
                   (unsigned long)led_ctrl_period(), board_led_get() ? "on" : "off");
    } else {
        cli_printf("LED %s (steady)\r\n", board_led_get() ? "on" : "off");
    }
    return CLI_OK;
}

static cli_status_t button(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    cli_printf("B1 is %s (debounced), raw input %s\r\n",
               board_button_is_pressed() ? "pressed" : "released",
               board_button_raw() ? "low (pressed)" : "high (released)");
    return CLI_OK;
}

static const cli_cmd_t k_cmds[] = {
    { "led on",     "",            "turn LD2 on",                       0U, 0U, led_on },
    { "led off",    "",            "turn LD2 off",                      0U, 0U, led_off },
    { "led toggle", "",            "toggle LD2",                        0U, 0U, led_toggle },
    { "led blink",  "[period_ms]", "blink LD2, toggle every 50..5000 ms", 0U, 1U, led_blink },
    { "led status", "",            "show LD2 state",                    0U, 0U, led_status },
    { "button",     "",            "show B1 state",                     0U, 0U, button },
};

void cmd_board_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
