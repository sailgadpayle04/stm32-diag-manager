#ifndef MONITOR_H
#define MONITOR_H

/*
 * Health monitor. Polled from the main loop; every MONITOR_PERIOD_MS it
 * compares the error counters of the serial and timer drivers with the
 * previous sample and logs an event for anything that went up.
 *
 * It also logs a main loop pass longer than MONITOR_LOOP_STALL_US and,
 * once per boot, a stack high-water mark above MONITOR_STACK_WARN_PCT.
 *
 * Polling (rather than having the drivers log directly) keeps the drivers
 * free of any dependency on the event log, and turns a storm of errors
 * into one event per period carrying the count.
 */

#include <stdint.h>

#define MONITOR_PERIOD_MS       500U
#define MONITOR_LOOP_STALL_US   500000U     /* main loop blocked this long */
#define MONITOR_STACK_WARN_PCT  75U         /* of the usable stack */

void     monitor_init(uint32_t now_ms);
void     monitor_poll(uint32_t now_ms);
uint32_t monitor_checks(void);      /* number of periods evaluated */
uint32_t monitor_alerts(void);      /* events raised so far */

#endif /* MONITOR_H */
