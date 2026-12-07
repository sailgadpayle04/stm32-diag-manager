/*
 * RCC / clock tree configuration for STM32F446RE.
 *
 * HSI (16 MHz) -> /M=8 -> 2 MHz VCO input
 *              -> xN=180 -> 360 MHz VCO output
 *              -> /P=2 -> 180 MHz SYSCLK
 *
 * 180 MHz needs voltage scale 1 + over-drive mode (RM0390 5.1.4) and
 * 5 flash wait states at 2.7-3.6 V (RM0390 table 5).
 * APB1 max is 45 MHz (/4), APB2 max is 90 MHz (/2).
 */

#include "rcc.h"
#include "stm32f4xx.h"

#define PLL_M   8U
#define PLL_N   180U
#define PLL_P   2U      /* encoded as (P/2 - 1) */
#define PLL_Q   8U      /* 45 MHz - USB/SDIO not used */
#define PLL_R   2U

#define WAIT_LOOPS  200000UL

uint32_t SystemCoreClock = RCC_HSI_HZ;   /* declared in system_stm32f4xx.h */

static const uint8_t s_ahb_shift[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9 };
static const uint8_t s_apb_shift[8]  = { 0, 0, 0, 0, 1, 2, 3, 4 };

/* Spin until (reg & mask) == expect or we run out of patience. */
static int wait_bits(volatile uint32_t *reg, uint32_t mask, uint32_t expect)
{
    for (uint32_t i = 0; i < WAIT_LOOPS; i++) {
        if ((*reg & mask) == expect) {
            return 1;
        }
    }
    return 0;
}

rcc_status_t rcc_clock_init_180mhz(void)
{
    /* 1. Run from HSI while we reconfigure (a debugger reset may leave
          the PLL selected from a previous run). */
    RCC->CR |= RCC_CR_HSION;
    if (!wait_bits(&RCC->CR, RCC_CR_HSIRDY, RCC_CR_HSIRDY)) {
        return RCC_ERR_HSI_TIMEOUT;
    }
    RCC->CFGR &= ~RCC_CFGR_SW;
    if (!wait_bits(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_HSI)) {
        return RCC_ERR_SWITCH_TIMEOUT;
    }
    /* PLLCFGR can only be written while the PLL is off */
    RCC->CR &= ~RCC_CR_PLLON;
    if (!wait_bits(&RCC->CR, RCC_CR_PLLRDY, 0U)) {
        return RCC_ERR_PLL_TIMEOUT;
    }

    /* 2. Power interface clock + regulator voltage scale 1 */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;                 /* ES0298: delay after RCC clock enable */
    PWR->CR |= PWR_CR_VOS;              /* VOS = 0b11 -> scale 1 */

    /* 3. Configure and start the main PLL */
    RCC->PLLCFGR = (PLL_M << RCC_PLLCFGR_PLLM_Pos)
                 | (PLL_N << RCC_PLLCFGR_PLLN_Pos)
                 | (((PLL_P / 2U) - 1U) << RCC_PLLCFGR_PLLP_Pos)
                 | RCC_PLLCFGR_PLLSRC_HSI
                 | (PLL_Q << RCC_PLLCFGR_PLLQ_Pos)
                 | (PLL_R << RCC_PLLCFGR_PLLR_Pos);
    RCC->CR |= RCC_CR_PLLON;

    /* 4. Over-drive: enable, then switch the regulator over */
    PWR->CR |= PWR_CR_ODEN;
    if (!wait_bits(&PWR->CSR, PWR_CSR_ODRDY, PWR_CSR_ODRDY)) {
        return RCC_ERR_OVERDRIVE_TIMEOUT;
    }
    PWR->CR |= PWR_CR_ODSWEN;
    if (!wait_bits(&PWR->CSR, PWR_CSR_ODSWRDY, PWR_CSR_ODSWRDY)) {
        return RCC_ERR_OVERDRIVE_TIMEOUT;
    }

    /* 5. Flash wait states BEFORE raising the clock, plus ART accelerator */
    FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    if ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_5WS) {
        return RCC_ERR_FLASH_LATENCY;
    }

    /* 6. Bus prescalers: AHB /1, APB1 /4, APB2 /2 */
    uint32_t cfgr = RCC->CFGR;
    cfgr &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    cfgr |= RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;
    RCC->CFGR = cfgr;

    /* 7. Wait for PLL lock, then switch SYSCLK to it */
    if (!wait_bits(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY)) {
        return RCC_ERR_PLL_TIMEOUT;
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    if (!wait_bits(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_PLL)) {
        return RCC_ERR_SWITCH_TIMEOUT;
    }

    SystemCoreClock = rcc_get_hclk();
    return RCC_OK;
}

/* The getters decode the live registers instead of returning constants,
   so they stay correct if the clock init failed half way. */
uint32_t rcc_get_sysclk(void)
{
    switch (RCC->CFGR & RCC_CFGR_SWS) {
    case RCC_CFGR_SWS_HSE:
        return RCC_HSE_HZ;
    case RCC_CFGR_SWS_PLL: {
        uint32_t pllcfgr = RCC->PLLCFGR;
        uint32_t src = (pllcfgr & RCC_PLLCFGR_PLLSRC) ? RCC_HSE_HZ : RCC_HSI_HZ;
        uint32_t m = (pllcfgr & RCC_PLLCFGR_PLLM) >> RCC_PLLCFGR_PLLM_Pos;
        uint32_t n = (pllcfgr & RCC_PLLCFGR_PLLN) >> RCC_PLLCFGR_PLLN_Pos;
        uint32_t p = ((((pllcfgr & RCC_PLLCFGR_PLLP) >> RCC_PLLCFGR_PLLP_Pos) + 1U) * 2U);
        if (m == 0U) {
            return 0U;
        }
        return ((src / m) * n) / p;
    }
    case RCC_CFGR_SWS_HSI:
    default:
        return RCC_HSI_HZ;
    }
}

uint32_t rcc_get_hclk(void)
{
    uint32_t hpre = (RCC->CFGR & RCC_CFGR_HPRE) >> RCC_CFGR_HPRE_Pos;
    return rcc_get_sysclk() >> s_ahb_shift[hpre];
}

uint32_t rcc_get_pclk1(void)
{
    uint32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;
    return rcc_get_hclk() >> s_apb_shift[ppre1];
}

uint32_t rcc_get_pclk2(void)
{
    uint32_t ppre2 = (RCC->CFGR & RCC_CFGR_PPRE2) >> RCC_CFGR_PPRE2_Pos;
    return rcc_get_hclk() >> s_apb_shift[ppre2];
}

const char *rcc_sysclk_source_str(void)
{
    switch (RCC->CFGR & RCC_CFGR_SWS) {
    case RCC_CFGR_SWS_HSI: return "HSI";
    case RCC_CFGR_SWS_HSE: return "HSE";
    case RCC_CFGR_SWS_PLL: return "PLL";
    default:               return "?";
    }
}

uint32_t rcc_reset_flags_read_and_clear(void)
{
    uint32_t flags = RCC->CSR & 0xFE000000UL;
    RCC->CSR |= RCC_CSR_RMVF;
    return flags;
}

const char *rcc_reset_cause_str(uint32_t flags)
{
    /* Order matters: a power-on reset also sets PIN and BOR. */
    if (flags & RCC_RST_IWDG) return "independent watchdog";
    if (flags & RCC_RST_WWDG) return "window watchdog";
    if (flags & RCC_RST_LPWR) return "low-power";
    if (flags & RCC_RST_SFT)  return "software";
    if (flags & RCC_RST_POR)  return "power-on";
    if (flags & RCC_RST_BOR)  return "brown-out";
    if (flags & RCC_RST_PIN)  return "reset pin";
    return "unknown";
}

const char *rcc_status_str(rcc_status_t st)
{
    switch (st) {
    case RCC_OK:                    return "ok";
    case RCC_ERR_HSI_TIMEOUT:       return "HSI not ready";
    case RCC_ERR_PLL_TIMEOUT:       return "PLL lock timeout";
    case RCC_ERR_OVERDRIVE_TIMEOUT: return "over-drive timeout";
    case RCC_ERR_FLASH_LATENCY:     return "flash latency not accepted";
    case RCC_ERR_SWITCH_TIMEOUT:    return "SYSCLK switch timeout";
    default:                        return "?";
    }
}
