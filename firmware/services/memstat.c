#include "memstat.h"

#include <stddef.h>

#include "mpu.h"
#include "stm32f4xx.h"

/* Linker symbols: only their addresses mean anything. */
extern uint32_t _sidata[], _sdata[], _edata[], _sbss[], _ebss[];
extern uint32_t _snoinit[], _enoinit[], end[], _stack_limit[], _estack[];

void *_sbrk(ptrdiff_t incr);

#define FLASH_CODE_BASE     0x08000000UL
#define FLASH_CODE_SIZE     (384UL * 1024UL)    /* sectors 0-6, see .ld */

static uint32_t s_paint_bottom;     /* lowest painted word (above guard) */

uint32_t memstat_guard_base(void)
{
    return (uint32_t)_stack_limit;
}

uint32_t memstat_stack_top(void)
{
    return (uint32_t)_estack;
}

uint32_t memstat_stack_usable(void)
{
    return (uint32_t)_estack - (uint32_t)_stack_limit - MEMSTAT_STACK_GUARD_SIZE;
}

/* Must not be inlined into a big caller: it writes below its own frame,
   so the frame has to be small and fixed. */
__attribute__((noinline)) static void paint_stack(void)
{
    uint32_t *p = (uint32_t *)((uint32_t)_stack_limit + MEMSTAT_STACK_GUARD_SIZE);
    /* Leave 64 bytes below the current SP for this function itself. */
    uint32_t *stop = (uint32_t *)((__get_MSP() - 64U) & ~3UL);
    s_paint_bottom = (uint32_t)p;
    while (p < stop) {
        *p++ = MEMSTAT_STACK_PATTERN;
    }
}

void memstat_init(void)
{
    paint_stack();
    (void)mpu_guard_init((uint32_t)_stack_limit, MEMSTAT_STACK_GUARD_SIZE);
}

uint32_t memstat_stack_peak(void)
{
    const uint32_t *p   = (const uint32_t *)s_paint_bottom;
    const uint32_t *top = _estack;
    while (p < top && *p == MEMSTAT_STACK_PATTERN) {
        p++;
    }
    return (uint32_t)top - (uint32_t)p;
}

void memstat_get(mem_usage_t *out)
{
    out->flash_used = ((uint32_t)_sidata - FLASH_CODE_BASE)
                    + ((uint32_t)_edata - (uint32_t)_sdata);
    out->flash_size = FLASH_CODE_SIZE;
    out->data   = (uint32_t)_edata - (uint32_t)_sdata;
    out->bss    = (uint32_t)_ebss - (uint32_t)_sbss;
    out->noinit = (uint32_t)_enoinit - (uint32_t)_snoinit;

    out->heap_start = (uint32_t)end;
    out->heap_break = (uint32_t)_sbrk(0);
    out->heap_limit = (uint32_t)_stack_limit;

    out->stack_top     = (uint32_t)_estack;
    out->stack_limit   = (uint32_t)_stack_limit;
    out->guard_base    = (uint32_t)_stack_limit;
    out->guard_size    = MEMSTAT_STACK_GUARD_SIZE;
    out->guard_enabled = mpu_guard_enabled();
    out->stack_usable  = memstat_stack_usable();
    out->stack_peak    = memstat_stack_peak();
    out->sp            = __get_MSP();
    out->ram_free      = out->heap_limit - out->heap_break;
}

typedef struct {
    uint32_t start, end;        /* [start, end) */
} range_t;

static const range_t k_readable[] = {
    { 0x08000000UL, 0x08080000UL },     /* main flash */
    { 0x1FFF0000UL, 0x1FFF7A24UL },     /* system memory, OTP, UID, flash size */
    { 0x1FFFC000UL, 0x1FFFC010UL },     /* option bytes */
    { 0x20000000UL, 0x20020000UL },     /* SRAM1 + SRAM2 */
};

const char *memstat_check_read(uint32_t addr, uint32_t bytes)
{
    if ((addr & 3U) != 0U) {
        return "address must be 4-byte aligned";
    }
    uint32_t last = addr + bytes;
    if (last < addr) {
        return "range wraps around";
    }
    bool ok = false;
    for (size_t i = 0; i < sizeof k_readable / sizeof k_readable[0]; i++) {
        if (addr >= k_readable[i].start && last <= k_readable[i].end) {
            ok = true;
            break;
        }
    }
    if (!ok) {
        return "outside flash/SRAM/system memory (peripheral reads can have side effects)";
    }
    uint32_t g0 = (uint32_t)_stack_limit;
    uint32_t g1 = g0 + MEMSTAT_STACK_GUARD_SIZE;
    if (addr < g1 && last > g0) {
        return "overlaps the stack guard (MPU no-access)";
    }
    return NULL;
}
