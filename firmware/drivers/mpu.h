#ifndef MPU_H
#define MPU_H

/*
 * Memory protection unit (ARMv7-M PMSA, PM0214 4.5).
 *
 * Only one region is used: a no-access, no-execute guard at the bottom of
 * the main stack. A store into it raises MemManage (DACCVIOL or MSTKERR),
 * so a stack overflow stops at the guard instead of corrupting the heap
 * and .bss below it. PRIVDEFENA keeps the default memory map for
 * everything else.
 *
 * The guard only catches an overflow if some store lands inside it: a
 * function whose frame is larger than the guard can step over it.
 */

#include <stdbool.h>
#include <stdint.h>

#define MPU_GUARD_REGION    0U

/* base must be aligned to size; size a power of two, 32 B .. 4 GB. */
bool     mpu_guard_init(uint32_t base, uint32_t size);
void     mpu_disable(void);
bool     mpu_guard_enabled(void);

#endif /* MPU_H */
