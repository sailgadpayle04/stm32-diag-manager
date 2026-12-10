#include "console.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "serial.h"

#define ASCII_CTRL_C    0x03
#define ASCII_BS        0x08
#define ASCII_DEL       0x7F
#define ASCII_BEL       0x07

static char     s_line[CONSOLE_LINE_MAX + 1U];
static size_t   s_len;
static char     s_prev;

void console_init(uint32_t baud)
{
    board_vcp_hw_init();
    serial_init(baud, SERIAL_MODE_DMA);
}

uint32_t console_actual_baud(void)
{
    return serial_actual_baud();
}

void console_write(const char *buf, size_t len)
{
    serial_write(buf, len);
}

void console_puts(const char *s)
{
    serial_write(s, strlen(s));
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

/* ---- Command history ------------------------------------------------------
 * The last HISTORY_DEPTH lines, recalled with the up/down arrow keys.
 * Terminals send arrows as escape sequences: ESC [ A (up), ESC [ B (down);
 * some use ESC O A / ESC O B. A three-state machine recognises them, so a
 * lone ESC or another sequence (left/right, F-keys) is swallowed instead of
 * being inserted into the line.
 */
#define HISTORY_DEPTH   8U

typedef enum {
    ESC_IDLE,       /* normal characters */
    ESC_GOT_ESC,    /* saw 0x1B */
    ESC_GOT_CSI,    /* saw ESC [ or ESC O, waiting for the final byte */
} esc_state_t;

static char        s_hist[HISTORY_DEPTH][CONSOLE_LINE_MAX + 1U];
static uint32_t    s_hist_count;    /* lines stored so far (free-running) */
static uint32_t    s_hist_nav;      /* 0 = editing a new line, n = n-th newest */
static esc_state_t s_esc;

static void history_add(const char *line)
{
    if (line[0] == '\0') {
        return;
    }
    if (s_hist_count > 0U &&
        strcmp(s_hist[(s_hist_count - 1U) % HISTORY_DEPTH], line) == 0) {
        return;                         /* don't store repeats */
    }
    strcpy(s_hist[s_hist_count % HISTORY_DEPTH], line);
    s_hist_count++;
}

/* Replace the line being edited (on screen and in the buffer). */
static void replace_line(const char *text)
{
    while (s_len > 0U) {
        console_puts("\b \b");
        s_len--;
    }
    size_t n = strlen(text);
    memcpy(s_line, text, n);
    s_len = n;
    console_write(s_line, s_len);
}

static void history_step(bool older)
{
    uint32_t available = (s_hist_count < HISTORY_DEPTH) ? s_hist_count : HISTORY_DEPTH;

    if (older) {
        if (s_hist_nav >= available) {
            console_write("\a", 1U);    /* nothing older */
            return;
        }
        s_hist_nav++;
    } else {
        if (s_hist_nav == 0U) {
            return;
        }
        s_hist_nav--;
    }

    if (s_hist_nav == 0U) {
        replace_line("");
    } else {
        replace_line(s_hist[(s_hist_count - s_hist_nav) % HISTORY_DEPTH]);
    }
}

/* Returns true if c was consumed as part of an escape sequence. */
static bool handle_escape(char c)
{
    switch (s_esc) {
    case ESC_IDLE:
        if (c == 0x1B) {
            s_esc = ESC_GOT_ESC;
            return true;
        }
        return false;

    case ESC_GOT_ESC:
        s_esc = (c == '[' || c == 'O') ? ESC_GOT_CSI : ESC_IDLE;
        return true;

    case ESC_GOT_CSI:
        if ((c >= '0' && c <= '9') || c == ';') {
            return true;                /* parameter bytes, e.g. ESC [ 1 ; 5 A */
        }
        if (c == 'A') {
            history_step(true);
        } else if (c == 'B') {
            history_step(false);
        }
        s_esc = ESC_IDLE;               /* final byte: sequence complete */
        return true;

    default:
        s_esc = ESC_IDLE;
        return false;
    }
}

bool console_poll_line(const char **line)
{
    char c;

    while (serial_getc(&c)) {
        if (handle_escape(c)) {
            continue;
        }

        char prev = s_prev;
        s_prev = c;

        if (c == '\n' && prev == '\r') {
            continue;                   /* second half of CRLF */
        }

        if (c == '\r' || c == '\n') {
            console_puts("\r\n");
            s_line[s_len] = '\0';
            s_len = 0U;
            s_hist_nav = 0U;
            history_add(s_line);
            *line = s_line;
            return true;
        }

        if (c == ASCII_CTRL_C) {
            console_puts("^C\r\n");
            s_len = 0U;
            s_hist_nav = 0U;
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
                console_write(&c, 1U);  /* echo */
            } else {
                console_write("\a", 1U);    /* bell: line full */
            }
        }
        /* other control characters are ignored */
    }

    return false;
}

bool console_line_empty(void)
{
    return s_len == 0U && s_esc == ESC_IDLE;
}
