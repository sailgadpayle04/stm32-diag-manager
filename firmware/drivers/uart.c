/*
 * Polling USART driver (RM0390 chapter 25).
 *
 * Baud rate, oversampling by 16 (OVER8 = 0):
 *
 *     baud = f_pclk / (16 * USARTDIV)
 *
 * BRR holds USARTDIV as 12.4 fixed point (mantissa[15:4], fraction[3:0]),
 * so BRR = 16 * USARTDIV = f_pclk / baud, rounded to nearest.
 *
 * Example: PCLK1 = 45 MHz, 115200 baud
 *     BRR = 45 000 000 / 115 200 = 390.625 -> 391 = 0x187
 *     mantissa = 24, fraction = 7  ->  USARTDIV = 24.4375
 *     actual baud = 45e6 / (16 * 24.4375) = 115 089  (-0.10 %)
 */

#include "uart.h"

/* Only one UART is in use for now; per-instance stats come later. */
static uart_err_stats_t s_err;

uint32_t uart_init(USART_TypeDef *u, uint32_t pclk_hz, uint32_t baud)
{
    uint32_t brr = (pclk_hz + (baud / 2U)) / baud;

    u->CR1 = 0U;                    /* UE = 0: allowed to change config */
    u->CR2 = 0U;                    /* 1 stop bit */
    u->CR3 = 0U;                    /* no flow control, no DMA */
    u->BRR = brr;
    u->CR1 = USART_CR1_TE | USART_CR1_RE;   /* 8 data bits, no parity, OVER8 = 0 */
    u->CR1 |= USART_CR1_UE;

    return pclk_hz / brr;
}

void uart_putc(USART_TypeDef *u, char c)
{
    /* TXE = 1 when the transmit data register has moved to the shift register */
    while ((u->SR & USART_SR_TXE) == 0U) {
    }
    u->DR = (uint8_t)c;
}

void uart_write(USART_TypeDef *u, const char *buf, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        uart_putc(u, buf[i]);
    }
}

void uart_puts(USART_TypeDef *u, const char *s)
{
    while (*s != '\0') {
        uart_putc(u, *s++);
    }
}

void uart_flush(USART_TypeDef *u)
{
    /* TC = 1 when the last frame (including stop bit) has left the pin.
       Needed before a reset or before disabling the USART. */
    while ((u->SR & USART_SR_TC) == 0U) {
    }
}

uart_rx_status_t uart_try_getc(USART_TypeDef *u, char *out)
{
    uint32_t sr = u->SR;

    if ((sr & (USART_SR_RXNE | USART_SR_ORE)) == 0U) {
        return UART_RX_NONE;
    }

    /* Reading SR then DR clears RXNE and the error flags ORE/NF/FE/PE. */
    uint8_t data = (uint8_t)u->DR;

    if (sr & USART_SR_ORE) { s_err.overrun++; }
    if (sr & USART_SR_FE)  { s_err.framing++; }
    if (sr & USART_SR_NE)  { s_err.noise++;   }
    if (sr & USART_SR_PE)  { s_err.parity++;  }

    if ((sr & USART_SR_RXNE) == 0U) {
        return UART_RX_NONE;        /* overrun flagged, no new byte */
    }

    *out = (char)data;
    return (sr & (USART_SR_FE | USART_SR_NE | USART_SR_PE)) ? UART_RX_ERROR : UART_RX_OK;
}

char uart_getc_blocking(USART_TypeDef *u)
{
    char c;
    while (uart_try_getc(u, &c) != UART_RX_OK) {
    }
    return c;
}

const uart_err_stats_t *uart_err_stats(void)
{
    return &s_err;
}
