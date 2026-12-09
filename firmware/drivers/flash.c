#include "flash.h"

#include "stm32f4xx.h"

#define FLASH_KEY1          0x45670123UL
#define FLASH_KEY2          0xCDEF89ABUL
#define FLASH_SECTORS       8U
#define FLASH_BASE_ADDR     0x08000000UL
#define FLASH_END_ADDR      0x08080000UL
#define BUSY_LOOPS          50000000UL      /* > 2 s at 180 MHz, worst-case erase */

#define FLASH_SR_ERRORS (FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_PGPERR | \
                         FLASH_SR_PGSERR | FLASH_SR_OPERR | FLASH_SR_RDERR)

/* FLASH_CR is locked after reset. Writing the two keys in sequence unlocks
   it; any wrong write locks it until the next reset. */
static flash_status_t unlock(void)
{
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
    return (FLASH->CR & FLASH_CR_LOCK) ? FLASH_ERR_LOCKED : FLASH_OK;
}

static void lock(void)
{
    FLASH->CR |= FLASH_CR_LOCK;
}

static flash_status_t wait_idle(void)
{
    for (uint32_t i = 0; i < BUSY_LOOPS; i++) {
        if ((FLASH->SR & FLASH_SR_BSY) == 0U) {
            uint32_t sr = FLASH->SR;
            if (sr & FLASH_SR_WRPERR) return FLASH_ERR_WRP;
            if (sr & FLASH_SR_PGAERR) return FLASH_ERR_PGA;
            if (sr & FLASH_SR_PGPERR) return FLASH_ERR_PGP;
            if (sr & FLASH_SR_PGSERR) return FLASH_ERR_PGS;
            if (sr & (FLASH_SR_OPERR | FLASH_SR_RDERR)) return FLASH_ERR_OP;
            return FLASH_OK;
        }
    }
    return FLASH_ERR_BUSY;
}

/* The ART accelerator caches flash contents (instructions in the I-cache,
   constants in the D-cache). After changing flash those copies may be stale,
   so the caches are flushed: they can only be reset while disabled. */
static void reset_caches(void)
{
    uint32_t acr = FLASH->ACR;
    FLASH->ACR = acr & ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN);
    FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
    FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    FLASH->ACR = acr;
}

flash_status_t flash_erase_sector(uint32_t sector)
{
    if (sector >= FLASH_SECTORS) {
        return FLASH_ERR_PARAM;
    }
    flash_status_t st = unlock();
    if (st != FLASH_OK) {
        return st;
    }
    /* Proceed unless the controller is stuck busy; error flags left over
       from an earlier operation are cleared here (rc_w1). */
    st = wait_idle();
    if (st != FLASH_ERR_BUSY) {
        FLASH->SR = FLASH_SR_ERRORS | FLASH_SR_EOP;

        FLASH->CR = FLASH_CR_PSIZE_1                    /* x32 */
                  | FLASH_CR_SER
                  | (sector << FLASH_CR_SNB_Pos);
        FLASH->CR |= FLASH_CR_STRT;
        __DSB();
        st = wait_idle();
        FLASH->CR &= ~(FLASH_CR_SER | FLASH_CR_SNB);
    }
    lock();
    reset_caches();
    return st;
}

flash_status_t flash_program(uint32_t addr, const uint32_t *words, uint32_t count)
{
    if ((addr & 3U) != 0U || addr < FLASH_BASE_ADDR ||
        addr + count * 4U > FLASH_END_ADDR) {
        return FLASH_ERR_PARAM;
    }
    flash_status_t st = unlock();
    if (st != FLASH_OK) {
        return st;
    }
    st = wait_idle();
    if (st != FLASH_ERR_BUSY) {
        FLASH->SR = FLASH_SR_ERRORS | FLASH_SR_EOP;
        st = FLASH_OK;
        FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_PG;

        for (uint32_t i = 0; i < count && st == FLASH_OK; i++) {
            volatile uint32_t *dst = (volatile uint32_t *)(addr + i * 4U);
            *dst = words[i];
            __DSB();
            st = wait_idle();
        }
        FLASH->CR &= ~FLASH_CR_PG;
    }
    lock();
    reset_caches();

    /* Read back through the (now flushed) cache */
    for (uint32_t i = 0; i < count && st == FLASH_OK; i++) {
        if (*(volatile const uint32_t *)(addr + i * 4U) != words[i]) {
            st = FLASH_ERR_VERIFY;
        }
    }
    return st;
}

const char *flash_status_str(flash_status_t st)
{
    switch (st) {
    case FLASH_OK:         return "ok";
    case FLASH_ERR_LOCKED: return "unlock failed";
    case FLASH_ERR_BUSY:   return "timeout (BSY)";
    case FLASH_ERR_WRP:    return "write protected";
    case FLASH_ERR_PGA:    return "alignment error";
    case FLASH_ERR_PGP:    return "parallelism error";
    case FLASH_ERR_PGS:    return "sequence error";
    case FLASH_ERR_OP:     return "operation error";
    case FLASH_ERR_VERIFY: return "verify failed";
    case FLASH_ERR_PARAM:  return "bad parameter";
    default:               return "?";
    }
}

void flash_art_enable(bool on)
{
    const uint32_t art = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    if (on) {
        FLASH->ACR &= ~art;
        FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
        FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
        FLASH->ACR |= art;
    } else {
        FLASH->ACR &= ~art;
    }
    __DSB();
    __ISB();
}

bool flash_art_enabled(void)
{
    return (FLASH->ACR & FLASH_ACR_ICEN) != 0U;
}
