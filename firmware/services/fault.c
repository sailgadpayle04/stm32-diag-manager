/*
 * Fault capture (ARMv7-M ARM B1.5.6, B3.2.15; PM0214 4.4.x).
 *
 * On exception entry the core pushes r0-r3, r12, lr, pc, xPSR onto the
 * stack that was in use (MSP or PSP) and puts an EXC_RETURN value in LR.
 * Bit 2 of EXC_RETURN says which stack: 0 = MSP, 1 = PSP. The handlers
 * below are naked so no compiler prologue moves the stack before we look
 * at it; they pass the frame address on to fault_capture() in C.
 *
 * Fault status registers:
 *   CFSR  = UFSR[31:16] | BFSR[15:8] | MMFSR[7:0]   what went wrong
 *   HFSR  FORCED = a configurable fault escalated to HardFault
 *   MMFAR / BFAR  faulting data address, valid only if MMARVALID / BFARVALID
 */

#include "fault.h"

#include <stdio.h>
#include <string.h>

#include "eventlog.h"
#include "nvic.h"
#include "stm32f4xx.h"
#include "sysinfo.h"
#include "systick.h"
#include "uart.h"

#define FAULT_MAGIC 0xFA017C01UL

static fault_record_t s_rec __attribute__((section(".noinit")));

const char *const fault_test_names[FAULT_TEST_COUNT] = {
    [FAULT_TEST_DIV0]      = "div0",
    [FAULT_TEST_UNDEF]     = "undef",
    [FAULT_TEST_UNALIGNED] = "unaligned",
    [FAULT_TEST_BUS]       = "bus",
    [FAULT_TEST_NULL]      = "null",
    [FAULT_TEST_HARD]      = "hard",
};

/* ---- capture (runs in the fault handler) ------------------------------ */

void fault_capture(const uint32_t *frame, uint32_t exc_return, uint32_t type)
    __attribute__((noreturn, used));

#define FAULT_HANDLER(name, type)                       \
    __attribute__((naked)) void name(void)              \
    {                                                   \
        __asm volatile(                                 \
            "tst   lr, #4          \n"                  \
            "ite   eq              \n"                  \
            "mrseq r0, msp         \n"                  \
            "mrsne r0, psp         \n"                  \
            "mov   r1, lr          \n"                  \
            "movs  r2, %[t]        \n"                  \
            "b     fault_capture   \n"                  \
            :: [t] "i" (type));                         \
    }

FAULT_HANDLER(HardFault_Handler,  FAULT_HARD)
FAULT_HANDLER(MemManage_Handler,  FAULT_MEMMANAGE)
FAULT_HANDLER(BusFault_Handler,   FAULT_BUS)
FAULT_HANDLER(UsageFault_Handler, FAULT_USAGE)

static char *put_str(char *p, const char *s)
{
    while (*s != '\0') {
        *p++ = *s++;
    }
    return p;
}

static char *put_hex(char *p, uint32_t v)
{
    static const char k_hex[] = "0123456789ABCDEF";
    *p++ = '0';
    *p++ = 'x';
    for (int shift = 28; shift >= 0; shift -= 4) {
        *p++ = k_hex[(v >> shift) & 0xFU];
    }
    return p;
}

void fault_capture(const uint32_t *frame, uint32_t exc_return, uint32_t type)
{
    s_rec.type       = type;
    s_rec.r0         = frame[0];
    s_rec.r1         = frame[1];
    s_rec.r2         = frame[2];
    s_rec.r3         = frame[3];
    s_rec.r12        = frame[4];
    s_rec.lr         = frame[5];
    s_rec.pc         = frame[6];
    s_rec.xpsr       = frame[7];
    s_rec.exc_return = exc_return;
    s_rec.sp         = (uint32_t)frame;
    s_rec.cfsr       = SCB->CFSR;
    s_rec.hfsr       = SCB->HFSR;
    s_rec.mmfar      = SCB->MMFAR;
    s_rec.bfar       = SCB->BFAR;
    s_rec.time_ms    = systick_millis();
    s_rec.boot       = sysinfo_boot_count();
    s_rec.reported   = 0U;
    s_rec.count++;
    s_rec.magic      = FAULT_MAGIC;

    /* One line on the console. No printf (it may use the heap or a
       corrupted stack), no interrupts (we are above all of them): stop
       the USART's DMA and interrupt sources and write DR directly. */
    USART_TypeDef *u = USART2;
    if ((u->CR1 & USART_CR1_UE) != 0U) {
        u->CR3 &= ~(USART_CR3_DMAT | USART_CR3_DMAR);
        u->CR1 &= ~(USART_CR1_TXEIE | USART_CR1_TCIE);

        char line[96];
        char *p = line;
        p = put_str(p, "\r\n*** ");
        p = put_str(p, fault_type_name(type));
        p = put_str(p, " pc=");
        p = put_hex(p, s_rec.pc);
        p = put_str(p, " cfsr=");
        p = put_hex(p, s_rec.cfsr);
        p = put_str(p, " - resetting\r\n");
        uart_write(u, line, (size_t)(p - line));
        uart_flush(u);
    }

    nvic_system_reset();
}

/* ---- normal-context API ----------------------------------------------- */

void fault_init(bool cold)
{
    if (cold || s_rec.magic != FAULT_MAGIC) {
        memset(&s_rec, 0, sizeof s_rec);
    }

    /* Without these enables, every configurable fault escalates straight
       to HardFault and the specific cause is harder to read. */
    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk
                | SCB_SHCSR_BUSFAULTENA_Msk
                | SCB_SHCSR_USGFAULTENA_Msk;
    /* Integer divide by zero returns 0 by default; make it trap instead. */
    SCB->CCR |= SCB_CCR_DIV_0_TRP_Msk;
    __DSB();
    __ISB();
}

bool fault_get_last(fault_record_t *out)
{
    if (s_rec.magic != FAULT_MAGIC || s_rec.type == 0U) {
        return false;
    }
    *out = s_rec;
    return true;
}

void fault_clear(void)
{
    uint32_t count = (s_rec.magic == FAULT_MAGIC) ? s_rec.count : 0U;
    memset(&s_rec, 0, sizeof s_rec);
    s_rec.count = count;
    s_rec.magic = FAULT_MAGIC;
}

uint32_t fault_count(void)
{
    return (s_rec.magic == FAULT_MAGIC) ? s_rec.count : 0U;
}

const char *fault_type_name(uint32_t type)
{
    switch (type) {
    case FAULT_HARD:      return "HardFault";
    case FAULT_MEMMANAGE: return "MemManage";
    case FAULT_BUS:       return "BusFault";
    case FAULT_USAGE:     return "UsageFault";
    default:              return "none";
    }
}

typedef struct {
    uint32_t    mask;
    const char *text;
} bit_desc_t;

static const bit_desc_t k_cfsr_bits[] = {
    { 1UL << 0,  "MMFSR.IACCVIOL: instruction fetch from no-execute region" },
    { 1UL << 1,  "MMFSR.DACCVIOL: data access violation (MPU)" },
    { 1UL << 3,  "MMFSR.MUNSTKERR: MPU fault on exception return unstacking" },
    { 1UL << 4,  "MMFSR.MSTKERR: MPU fault while stacking (stack overflow?)" },
    { 1UL << 5,  "MMFSR.MLSPERR: MPU fault during lazy FP state save" },
    { 1UL << 8,  "BFSR.IBUSERR: bus error on instruction fetch" },
    { 1UL << 9,  "BFSR.PRECISERR: precise data bus error" },
    { 1UL << 10, "BFSR.IMPRECISERR: imprecise data bus error (PC is approximate)" },
    { 1UL << 11, "BFSR.UNSTKERR: bus error on exception return unstacking" },
    { 1UL << 12, "BFSR.STKERR: bus error while stacking (stack overflow?)" },
    { 1UL << 13, "BFSR.LSPERR: bus error during lazy FP state save" },
    { 1UL << 16, "UFSR.UNDEFINSTR: undefined instruction" },
    { 1UL << 17, "UFSR.INVSTATE: invalid state (ARM mode / bit0 of target clear)" },
    { 1UL << 18, "UFSR.INVPC: invalid EXC_RETURN on exception return" },
    { 1UL << 19, "UFSR.NOCP: coprocessor access while disabled (FPU off?)" },
    { 1UL << 24, "UFSR.UNALIGNED: unaligned access" },
    { 1UL << 25, "UFSR.DIVBYZERO: integer divide by zero" },
};

static const bit_desc_t k_hfsr_bits[] = {
    { 1UL << 1,  "HFSR.VECTTBL: bus fault reading the vector table" },
    { 1UL << 30, "HFSR.FORCED: configurable fault escalated (handler disabled or fault in fault)" },
    { 1UL << 31, "HFSR.DEBUGEVT: debug event" },
};

void fault_print_report(const fault_record_t *r, fault_print_t print)
{
    char buf[112];

    snprintf(buf, sizeof buf, "%s (fault #%lu, boot %lu, uptime %lu ms)\r\n",
             fault_type_name(r->type), (unsigned long)r->count,
             (unsigned long)r->boot, (unsigned long)r->time_ms);
    print(buf);
    snprintf(buf, sizeof buf, "  PC   0x%08lX  LR   0x%08lX  xPSR 0x%08lX\r\n",
             (unsigned long)r->pc, (unsigned long)r->lr, (unsigned long)r->xpsr);
    print(buf);
    snprintf(buf, sizeof buf, "  R0   0x%08lX  R1   0x%08lX  R2   0x%08lX  R3 0x%08lX\r\n",
             (unsigned long)r->r0, (unsigned long)r->r1,
             (unsigned long)r->r2, (unsigned long)r->r3);
    print(buf);
    snprintf(buf, sizeof buf, "  R12  0x%08lX  SP   0x%08lX (%s)  EXC_RETURN 0x%08lX\r\n",
             (unsigned long)r->r12, (unsigned long)r->sp,
             (r->exc_return & 4U) ? "PSP" : "MSP", (unsigned long)r->exc_return);
    print(buf);
    snprintf(buf, sizeof buf, "  CFSR 0x%08lX  HFSR 0x%08lX\r\n",
             (unsigned long)r->cfsr, (unsigned long)r->hfsr);
    print(buf);

    for (size_t i = 0; i < sizeof k_cfsr_bits / sizeof k_cfsr_bits[0]; i++) {
        if ((r->cfsr & k_cfsr_bits[i].mask) != 0U) {
            snprintf(buf, sizeof buf, "  -> %s\r\n", k_cfsr_bits[i].text);
            print(buf);
        }
    }
    for (size_t i = 0; i < sizeof k_hfsr_bits / sizeof k_hfsr_bits[0]; i++) {
        if ((r->hfsr & k_hfsr_bits[i].mask) != 0U) {
            snprintf(buf, sizeof buf, "  -> %s\r\n", k_hfsr_bits[i].text);
            print(buf);
        }
    }
    if ((r->cfsr & SCB_CFSR_MMARVALID_Msk) != 0U) {
        snprintf(buf, sizeof buf, "  MMFAR 0x%08lX (faulting address)\r\n", (unsigned long)r->mmfar);
        print(buf);
    }
    if ((r->cfsr & SCB_CFSR_BFARVALID_Msk) != 0U) {
        snprintf(buf, sizeof buf, "  BFAR  0x%08lX (faulting address)\r\n", (unsigned long)r->bfar);
        print(buf);
    }
    print("  Look up PC with: arm-none-eabi-addr2line -e <elf> <pc>\r\n");
}

bool fault_boot_report(fault_print_t print)
{
    fault_record_t r;
    if (!fault_get_last(&r) || r.reported != 0U) {
        return false;
    }
    s_rec.reported = 1U;

    print("\r\n*** Fault in previous run: ");
    fault_print_report(&r, print);
    eventlog_add(EV_FAULT, r.pc);

    /* The CFSR/HFSR bits are sticky (write 1 to clear). Clear them so the
       next fault starts from a clean state. */
    SCB->CFSR = SCB->CFSR;
    SCB->HFSR = SCB->HFSR;
    return true;
}

/* ---- deliberate faults ------------------------------------------------- */

void fault_trigger(fault_test_t which)
{
    switch (which) {
    case FAULT_TEST_DIV0: {
        volatile uint32_t a = 1U, b = 0U;
        volatile uint32_t c = a / b;            /* UDIV with DIV_0_TRP set */
        (void)c;
        break;
    }
    case FAULT_TEST_UNDEF:
        __asm volatile ("udf #0");              /* permanently undefined */
        break;
    case FAULT_TEST_UNALIGNED: {
        /* Plain LDR/STR may be unaligned on the M4, but LDM/STM/LDRD never. */
        static uint32_t buf[4];
        uint32_t addr = (uint32_t)&buf[0] + 1U;
        __asm volatile ("ldm %0, {r1, r2}" :: "r" (addr) : "r1", "r2", "memory");
        break;
    }
    case FAULT_TEST_BUS:
        /* 0x2003_0000 is past the end of SRAM: no slave answers there.
           A load is a precise bus error, so BFAR holds the address. */
        (void)*(volatile uint32_t *)0x20030000UL;
        break;
    case FAULT_TEST_NULL: {
        /* Calling through a NULL function pointer: BLX to an address with
           bit 0 clear asks for ARM state, which the M4 does not have. */
        void (*volatile fn)(void) = NULL;
        fn();
        break;
    }
    case FAULT_TEST_HARD:
        /* With the BusFault handler disabled, a bus error escalates to
           HardFault with HFSR.FORCED set. */
        SCB->SHCSR &= ~SCB_SHCSR_BUSFAULTENA_Msk;
        __DSB();
        __ISB();
        (void)*(volatile uint32_t *)0x20030000UL;
        break;
    default:
        break;
    }
}
