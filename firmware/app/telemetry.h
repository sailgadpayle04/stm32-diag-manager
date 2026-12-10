#ifndef TELEMETRY_H
#define TELEMETRY_H

/*
 * Periodic machine-readable status line for the PC monitor (Module 7).
 *
 *   $TLM,<ver>,<seq>,<fields...>*<XX>\r\n
 *
 * XX is the XOR of every byte between '$' and '*' in two hex digits
 * (NMEA-0183 style). The field list is documented in docs/protocol.md;
 * fields are only ever appended, and <ver> changes if their meaning does.
 *
 * A line is only sent while the console input line is empty, so it never
 * lands in the middle of a command being typed or its response.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TELEMETRY_VERSION       1U
#define TELEMETRY_PERIOD_MIN_MS 100U
#define TELEMETRY_PERIOD_MAX_MS 60000U

void     telemetry_start(uint32_t period_ms);
void     telemetry_stop(void);
bool     telemetry_running(void);
uint32_t telemetry_period(void);
uint32_t telemetry_sent(void);

/* Build one line into buf (with checksum and CRLF). Returns its length. */
size_t   telemetry_format(char *buf, size_t size);

/* Main loop: send a line when due. prompt is re-printed after it. */
void     telemetry_poll(uint32_t now_ms, const char *prompt);

#endif /* TELEMETRY_H */
