#ifndef SYSINFO_H
#define SYSINFO_H

/*
 * Static facts about the chip and this boot: device and revision ID,
 * 96-bit unique ID, flash size, core ID, reset cause and a boot counter.
 *
 * The boot counter lives in .noinit RAM, so it counts soft/fault/watchdog
 * resets and starts again from 1 after a power-on or brown-out reset.
 */

#include <stdbool.h>
#include <stdint.h>

#include "rcc.h"

typedef struct {
    uint16_t dev_id;        /* DBGMCU_IDCODE[11:0], 0x421 for STM32F446 */
    uint16_t rev_id;        /* DBGMCU_IDCODE[31:16] */
    uint32_t uid[3];        /* factory-programmed unique ID */
    uint32_t flash_kb;
    uint32_t cpuid;         /* SCB->CPUID */
} sysinfo_chip_t;

/* Call once early in main() with the flags read from RCC_CSR. Returns true
   on a cold start (power-on/brown-out or first boot after programming),
   i.e. when RAM contents cannot be trusted. */
bool         sysinfo_init(uint32_t reset_flags, rcc_status_t clock_status);

bool         sysinfo_cold_start(void);
uint32_t     sysinfo_reset_flags(void);
rcc_status_t sysinfo_clock_status(void);
uint32_t     sysinfo_boot_count(void);

void         sysinfo_read_chip(sysinfo_chip_t *out);
const char  *sysinfo_dev_name(uint16_t dev_id);
const char  *sysinfo_rev_name(uint16_t dev_id, uint16_t rev_id);

#endif /* SYSINFO_H */
