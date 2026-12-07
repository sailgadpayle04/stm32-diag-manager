#ifndef UART_H
#define UART_H

/*
 * Low-level USART register access, 8N1, no flow control.
 *
 * Buffered / interrupt / DMA operation lives in comm/serial.c. The blocking
 * functions here are kept for the polling mode and for paths where
 * interrupts cannot be relied on (e.g. a fault handler printing a report).
 */

#include <stddef.h>
#include <stdint.h>
#include "stm32f4xx.h"

/* Returns the actual baud rate achieved with the computed BRR. */
uint32_t uart_init(USART_TypeDef *u, uint32_t pclk_hz, uint32_t baud);

void uart_putc(USART_TypeDef *u, char c);
void uart_write(USART_TypeDef *u, const char *buf, size_t len);
void uart_puts(USART_TypeDef *u, const char *s);
void uart_flush(USART_TypeDef *u);

#endif /* UART_H */
