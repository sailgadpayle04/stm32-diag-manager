#ifndef MEMSTAT_H
#define MEMSTAT_H

/*
 * Memory usage: section sizes from the linker symbols, heap break, and the
 * main stack's high-water mark.
 *
 * Stack watermark ("stack painting"): at boot every unused word of the
 * stack is filled with a known pattern. The deepest word that no longer
 * holds the pattern shows how far the stack has ever grown. This is cheap
 * and needs no instrumentation, but only sees what has actually run; a
 * deeper call path that has not happened yet is not counted.
 */

#include <stdbool.h>
#include <stdint.h>

#define MEMSTAT_STACK_GUARD_SIZE    256U
#define MEMSTAT_STACK_PATTERN       0xA5A5A5A5UL

typedef struct {
    uint32_t flash_used;        /* code + rodata + .data init values */
    uint32_t flash_size;        /* code region (excludes storage sector) */
    uint32_t data, bss, noinit; /* RAM sections in bytes */
    uint32_t heap_start, heap_break, heap_limit;
    uint32_t stack_top, stack_limit;    /* reservation [limit, top) */
    uint32_t guard_base, guard_size;
    bool     guard_enabled;
    uint32_t stack_usable;      /* top - (limit + guard) */
    uint32_t stack_peak;        /* high-water mark, bytes */
    uint32_t sp;                /* current MSP */
    uint32_t ram_free;          /* between heap break and stack guard */
} mem_usage_t;

/* Fill the unused stack with the pattern and arm the MPU guard. Call first
   thing in main(). */
void     memstat_init(void);

void     memstat_get(mem_usage_t *out);
uint32_t memstat_stack_peak(void);
uint32_t memstat_stack_usable(void);

/* Address ranges "mem read" may access. Returns NULL if allowed, otherwise
   the reason it is refused. */
const char *memstat_check_read(uint32_t addr, uint32_t bytes);

/* Stack guard placement, also used by the fault handler. */
uint32_t memstat_guard_base(void);
uint32_t memstat_stack_top(void);

#endif /* MEMSTAT_H */
