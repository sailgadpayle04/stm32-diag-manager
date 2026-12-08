#include "crc.h"

#include "stm32f4xx.h"

void crc32_begin(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    (void)RCC->AHB1ENR;
    CRC->CR = CRC_CR_RESET;             /* DR back to 0xFFFFFFFF */
}

void crc32_feed(const uint32_t *words, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        CRC->DR = words[i];             /* one word per 4 AHB clocks */
    }
}

uint32_t crc32_result(void)
{
    return CRC->DR;
}

uint32_t crc32_words(const uint32_t *words, uint32_t count)
{
    crc32_begin();
    crc32_feed(words, count);
    return crc32_result();
}
