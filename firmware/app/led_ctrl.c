#include "led_ctrl.h"

#include "board.h"

static const uint32_t k_presets[] = { 500U, 250U, 100U };
#define NUM_PRESETS (sizeof k_presets / sizeof k_presets[0])

static bool     s_blinking = true;
static uint32_t s_period = 500U;
static uint32_t s_preset;
static uint32_t s_last_toggle;

void led_ctrl_poll(uint32_t now_ms)
{
    if (s_blinking && (now_ms - s_last_toggle) >= s_period) {
        s_last_toggle = now_ms;
        board_led_toggle();
    }
}

void led_ctrl_set(bool on)
{
    s_blinking = false;
    board_led_set(on);
}

void led_ctrl_toggle(void)
{
    s_blinking = false;
    board_led_toggle();
}

void led_ctrl_blink(uint32_t period_ms)
{
    if (period_ms < LED_PERIOD_MIN_MS) {
        period_ms = LED_PERIOD_MIN_MS;
    } else if (period_ms > LED_PERIOD_MAX_MS) {
        period_ms = LED_PERIOD_MAX_MS;
    }
    s_period = period_ms;
    s_blinking = true;
}

uint32_t led_ctrl_next_preset(void)
{
    s_preset = (s_preset + 1U) % NUM_PRESETS;
    led_ctrl_blink(k_presets[s_preset]);
    return s_period;
}

bool led_ctrl_is_blinking(void)
{
    return s_blinking;
}

uint32_t led_ctrl_period(void)
{
    return s_period;
}
