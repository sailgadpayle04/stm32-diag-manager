#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONSOLE_LINE_MAX    80U

void console_init(uint32_t baud);
uint32_t console_actual_baud(void);

void console_write(const char *buf, size_t len);
void console_puts(const char *s);
void console_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Non-blocking line editor. Call from the main loop; returns true and sets
   *line when the user presses Enter. The buffer stays valid until the next
   call. Handles backspace/DEL, CR, LF, CRLF, Ctrl-C and up/down arrow
   history (last 8 lines). */
bool console_poll_line(const char **line);

/* True when no partial input line is being edited. */
bool console_line_empty(void);

#endif /* CONSOLE_H */
