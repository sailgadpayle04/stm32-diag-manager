#ifndef FLASH_H
#define FLASH_H

/*
 * Internal flash erase / program (RM0390 chapter 3).
 *
 * The STM32F446RE has a single 512 KB bank in 8 sectors of unequal size:
 *   0-3: 16 KB   4: 64 KB   5-7: 128 KB
 * Erase works on whole sectors; programming writes 32-bit words here
 * (PSIZE = x32, valid for VDD 2.7-3.6 V) and can only clear bits, so a
 * location must be erased (0xFFFFFFFF) before it is written.
 *
 * While an erase/program runs, any read of the flash (including fetching
 * the next instruction) stalls the CPU until it completes. A 128 KB sector
 * erase takes around a second, during which interrupts are delayed too.
 */

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FLASH_OK = 0,
    FLASH_ERR_LOCKED,
    FLASH_ERR_BUSY,
    FLASH_ERR_WRP,          /* write protection */
    FLASH_ERR_PGA,          /* programming alignment */
    FLASH_ERR_PGP,          /* programming parallelism (PSIZE) */
    FLASH_ERR_PGS,          /* programming sequence */
    FLASH_ERR_OP,           /* operation error */
    FLASH_ERR_VERIFY,       /* read-back mismatch */
    FLASH_ERR_PARAM,
} flash_status_t;

flash_status_t flash_erase_sector(uint32_t sector);
flash_status_t flash_program(uint32_t addr, const uint32_t *words, uint32_t count);
const char    *flash_status_str(flash_status_t st);

/* ART accelerator (prefetch + instruction/data cache) on or off. Turning it
   on resets the caches first so no stale lines are used. */
void           flash_art_enable(bool on);
bool           flash_art_enabled(void);

#endif /* FLASH_H */
