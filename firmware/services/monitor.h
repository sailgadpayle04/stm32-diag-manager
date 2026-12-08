#ifndef MONITOR_H
#define MONITOR_H

/*
 * Health monitor. Polled from the main loop; every MONITOR_PERIOD_MS it
 * compares the error counters of the serial and timer drivers with the
 * previous sample and logs an event for anything that went up.
 *
 * Polling (rather than having the drivers log directly) keeps the drivers
 * free of any dependency on the event log, and turns a storm of errors
 * into one event per period carrying the count.
 */

#include <stdint.h>

#define MONITOR_PERIOD_MS   500U

void     monitor_init(uint32_t now_ms);
void     monitor_poll(uint32_t now_ms);
uint32_t monitor_checks(void);      /* number of periods evaluated */
uint32_t monitor_alerts(void);      /* events raised so far */

#endif /* MONITOR_H */
