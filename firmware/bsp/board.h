#ifndef BOARD_H
#define BOARD_H

/*
 * Nucleo-F446RE (MB1136) board support.
 *
 *   LD2  (green user LED)  PA5   active high
 *   B1   (blue user button) PC13 active low, external pull-up on board
 *   VCP  TX                PA2   USART2_TX  AF7
 *   VCP  RX                PA3   USART2_RX  AF7
 *   VCP  DMA               DMA1 Stream5 (RX) / Stream6 (TX), channel 4
 *                          (RM0390 table 28, DMA1 request mapping)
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
#define BOARD_VCP_IRQn      USART2_IRQn

#define BOARD_VCP_DMA               DMA1
#define BOARD_VCP_DMA_CHANNEL       4U
#define BOARD_VCP_DMA_RX_STREAM     DMA1_Stream5
#define BOARD_VCP_DMA_RX_STREAM_NUM 5U
#define BOARD_VCP_DMA_RX_IRQn       DMA1_Stream5_IRQn
#define BOARD_VCP_DMA_TX_STREAM     DMA1_Stream6
#define BOARD_VCP_DMA_TX_STREAM_NUM 6U
#define BOARD_VCP_DMA_TX_IRQn       DMA1_Stream6_IRQn

#define BOARD_BTN_DEBOUNCE_MS  20U

void board_init(void);

void board_led_set(bool on);
void board_led_toggle(void);
bool board_led_get(void);

bool board_button_raw(void);
void board_button_poll(uint32_t now_ms);
bool board_button_take_press(void);
bool board_button_is_pressed(void);

/* Pins, USART2 clock and DMA1 clock. The USART itself is configured by
   comm/serial.c. */
void board_vcp_hw_init(void);

#endif /* BOARD_H */
