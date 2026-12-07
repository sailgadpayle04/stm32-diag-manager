#ifndef BOARD_H
#define BOARD_H

/*
 * Nucleo-F446RE (MB1136) board support.
 *
 *   LD2  (green user LED)  PA5   active high
 *   B1   (blue user button) PC13 active low, external pull-up on board
 *   VCP  TX                PA2   USART2_TX  AF7
 *   VCP  RX                PA3   USART2_RX  AF7
 */

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx.h"

#define BOARD_LED_PORT      GPIOA
#define BOARD_LED_PIN       5U

#define BOARD_BTN_PORT      GPIOC
#define BOARD_BTN_PIN       13U

#define BOARD_VCP_UART      USART2
#define BOARD_VCP_PORT      GPIOA
#define BOARD_VCP_TX_PIN    2U
#define BOARD_VCP_RX_PIN    3U
#define BOARD_VCP_AF        7U

#define BOARD_BTN_DEBOUNCE_MS  20U

void board_init(void);

void board_led_set(bool on);
void board_led_toggle(void);
bool board_led_get(void);

bool board_button_raw(void);
void board_button_poll(uint32_t now_ms);
bool board_button_take_press(void);
bool board_button_is_pressed(void);

/* Returns the baud rate actually achieved by the BRR divider. */
uint32_t board_vcp_init(uint32_t baud);

#endif /* BOARD_H */
