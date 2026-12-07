#ifndef LED_CTRL_H
#define LED_CTRL_H

/* LD2 behaviour: steady on/off or blinking with a period. Shared by the
   button (cycles presets) and the "led" commands. */

#include <stdbool.h>
#include <stdint.h>

#define LED_PERIOD_MIN_MS   50U
#define LED_PERIOD_MAX_MS   5000U

void     led_ctrl_poll(uint32_t now_ms);

void     led_ctrl_set(bool on);          /* stops blinking */
void     led_ctrl_toggle(void);          /* stops blinking */
void     led_ctrl_blink(uint32_t period_ms);
uint32_t led_ctrl_next_preset(void);     /* 500 -> 250 -> 100 -> 500 ... */

bool     led_ctrl_is_blinking(void);
uint32_t led_ctrl_period(void);

#endif /* LED_CTRL_H */
