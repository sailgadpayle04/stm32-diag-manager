#ifndef SELFTEST_H
#define SELFTEST_H

#include <stdint.h>

/* Runs the built-in unit tests on the target and prints each failure.
   Returns the number of failed checks (0 = all passed). */
uint32_t selftest_run(void);

#endif /* SELFTEST_H */
