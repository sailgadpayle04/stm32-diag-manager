/*
 * Chip identification registers (RM0390):
 *   DBGMCU_IDCODE  0xE004_2000  DEV_ID[11:0], REV_ID[31:16]   (33.6.1)
 *   Unique ID      0x1FFF_7A10  96 bits                        (34.1)
 *   Flash size     0x1FFF_7A22  16 bits, in KB                 (34.2)
 *
 * Errata ES0298: DBGMCU_IDCODE may read as 0 when no debugger has ever
 * been connected since power-up. That is reported as "unknown", not an
 * error.
 */

#include "sysinfo.h"

#include "stm32f4xx.h"

#define BOOT_MAGIC  0xB0075A1EUL

typedef struct {
    uint32_t magic;
    uint32_t count;
    uint32_t check;                 /* ~count, catches random RAM */
} boot_record_t;

static boot_record_t s_boot __attribute__((section(".noinit")));

static uint32_t     s_reset_flags;
static rcc_status_t s_clock_status;
static bool         s_cold;

bool sysinfo_init(uint32_t reset_flags, rcc_status_t clock_status)
{
    s_reset_flags  = reset_flags;
    s_clock_status = clock_status;

    bool power_reset = (reset_flags & (RCC_RST_POR | RCC_RST_BOR)) != 0U;
    bool valid = (s_boot.magic == BOOT_MAGIC) && (s_boot.check == ~s_boot.count);

    s_cold = power_reset || !valid;
    if (s_cold) {
        s_boot.count = 0U;
    }
    s_boot.count++;
    s_boot.check = ~s_boot.count;
    s_boot.magic = BOOT_MAGIC;
    return s_cold;
}

bool sysinfo_cold_start(void)
{
    return s_cold;
}

uint32_t sysinfo_reset_flags(void)
{
    return s_reset_flags;
}

rcc_status_t sysinfo_clock_status(void)
{
    return s_clock_status;
}

uint32_t sysinfo_boot_count(void)
{
    return s_boot.count;
}

void sysinfo_read_chip(sysinfo_chip_t *out)
{
    uint32_t idcode = DBGMCU->IDCODE;
    out->dev_id = (uint16_t)(idcode & DBGMCU_IDCODE_DEV_ID_Msk);
    out->rev_id = (uint16_t)(idcode >> DBGMCU_IDCODE_REV_ID_Pos);

    const volatile uint32_t *uid = (const volatile uint32_t *)UID_BASE;
    out->uid[0] = uid[0];
    out->uid[1] = uid[1];
    out->uid[2] = uid[2];

    out->flash_kb = *(const volatile uint16_t *)FLASHSIZE_BASE;
    out->cpuid    = SCB->CPUID;
}

const char *sysinfo_dev_name(uint16_t dev_id)
{
    switch (dev_id) {
    case 0x421U: return "STM32F446xx";
    case 0x000U: return "unknown (IDCODE reads 0 without debugger, ES0298)";
    default:     return "other STM32";
    }
}

const char *sysinfo_rev_name(uint16_t dev_id, uint16_t rev_id)
{
    if (dev_id != 0x421U) {
        return "?";
    }
    switch (rev_id) {
    case 0x1000U: return "A";
    default:      return "?";
    }
}
