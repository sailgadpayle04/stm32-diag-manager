#include "console.h"

#include <stdarg.h>
#include <stdio.h>

#include "board.h"
#include "uart.h"

#define ASCII_CTRL_C    0x03
#define ASCII_BS        0x08
#define ASCII_DEL       0x7F
#define ASCII_BEL       0x07

static char     s_line[CONSOLE_LINE_MAX + 1U];
static size_t   s_len;
static char     s_prev;
static uint32_t s_actual_baud;

void console_init(uint32_t baud)
{
    s_actual_baud = board_vcp_init(baud);
}

uint32_t console_actual_baud(void)
{
    return s_actual_baud;
}

void console_write(const char *buf, size_t len)
{
    uart_write(BOARD_VCP_UART, buf, len);
}

void console_puts(const char *s)
{
    uart_puts(BOARD_VCP_UART, s);
}

void console_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;

    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);

    if (n < 0) {
        return;
    }
    if ((size_t)n >= sizeof buf) {
        n = (int)(sizeof buf - 1U);     /* truncated */
    }
    console_write(buf, (size_t)n);
}

bool console_poll_line(const char **line)
{
    char c;

    while (uart_try_getc(BOARD_VCP_UART, &c) == UART_RX_OK) {
        char prev = s_prev;
        s_prev = c;

        if (c == '\n' && prev == '\r') {
            continue;                   /* second half of CRLF */
        }

        if (c == '\r' || c == '\n') {
            console_puts("\r\n");
            s_line[s_len] = '\0';
            s_len = 0U;
            *line = s_line;
            return true;
        }

        if (c == ASCII_CTRL_C) {
            console_puts("^C\r\n");
            s_len = 0U;
            s_line[0] = '\0';
            *line = s_line;
            return true;
        }

        if (c == ASCII_BS || c == ASCII_DEL) {
            if (s_len > 0U) {
                s_len--;
                console_puts("\b \b");  /* move back, blank, move back */
            }
            continue;
        }

        if (c >= 0x20 && c <= 0x7E) {
            if (s_len < CONSOLE_LINE_MAX) {
                s_line[s_len++] = c;
                uart_putc(BOARD_VCP_UART, c);   /* echo */
            } else {
                uart_putc(BOARD_VCP_UART, ASCII_BEL);
            }
        }
        /* other control characters and escape sequences are ignored */
    }

    return false;
}
