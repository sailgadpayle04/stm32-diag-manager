#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "stm32f4xx.h"

/* Polling USART driver, 8N1, no flow control. */

typedef enum {
    UART_RX_NONE = 0,       /* nothing received */
    UART_RX_OK,             /* byte received */
    UART_RX_ERROR,          /* byte received with framing/noise/parity error */
} uart_rx_status_t;

typedef struct {
    uint32_t overrun;       /* ORE: byte lost because DR was not read in time */
    uint32_t framing;       /* FE: stop bit not found (wrong baud, line break) */
    uint32_t noise;         /* NF: noise detected during sampling */
    uint32_t parity;        /* PE */
} uart_err_stats_t;

/* Returns the actual baud rate achieved with the computed BRR. */
uint32_t uart_init(USART_TypeDef *u, uint32_t pclk_hz, uint32_t baud);

void uart_putc(USART_TypeDef *u, char c);
void uart_write(USART_TypeDef *u, const char *buf, size_t len);
void uart_puts(USART_TypeDef *u, const char *s);
void uart_flush(USART_TypeDef *u);

uart_rx_status_t uart_try_getc(USART_TypeDef *u, char *out);
char uart_getc_blocking(USART_TypeDef *u);

const uart_err_stats_t *uart_err_stats(void);

#endif /* UART_H */
