#ifndef RCC_H
#define RCC_H

#include <stdint.h>

/* Target clock tree (HSI 16 MHz -> PLL):
 *   SYSCLK = HCLK = 180 MHz, PCLK1 = 45 MHz, PCLK2 = 90 MHz
 */
#define RCC_HSI_HZ      16000000UL
#define RCC_HSE_HZ       8000000UL   /* ST-LINK MCO on Nucleo (not used yet) */

typedef enum {
    RCC_OK = 0,
    RCC_ERR_HSI_TIMEOUT,
    RCC_ERR_PLL_TIMEOUT,
    RCC_ERR_OVERDRIVE_TIMEOUT,
    RCC_ERR_FLASH_LATENCY,
    RCC_ERR_SWITCH_TIMEOUT,
} rcc_status_t;

/* Reset flags as read from RCC_CSR (bits 25..31). */
#define RCC_RST_BOR    (1UL << 25)
#define RCC_RST_PIN    (1UL << 26)
#define RCC_RST_POR    (1UL << 27)
#define RCC_RST_SFT    (1UL << 28)
#define RCC_RST_IWDG   (1UL << 29)
#define RCC_RST_WWDG   (1UL << 30)
#define RCC_RST_LPWR   (1UL << 31)

rcc_status_t rcc_clock_init_180mhz(void);

uint32_t rcc_get_sysclk(void);
uint32_t rcc_get_hclk(void);
uint32_t rcc_get_pclk1(void);
uint32_t rcc_get_pclk2(void);
const char *rcc_sysclk_source_str(void);

/* Read reset flags and clear them (RMVF). Call once, early in main(). */
uint32_t rcc_reset_flags_read_and_clear(void);
const char *rcc_reset_cause_str(uint32_t flags);

const char *rcc_status_str(rcc_status_t st);

#endif /* RCC_H */
