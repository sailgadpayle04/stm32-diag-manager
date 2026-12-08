#ifndef CRC_H
#define CRC_H

/*
 * Hardware CRC unit (RM0390 chapter 4).
 *
 * Fixed algorithm: polynomial 0x04C11DB7, initial value 0xFFFFFFFF,
 * 32-bit words in, no bit reflection, no final XOR (= CRC-32/MPEG-2).
 * Note this differs from the "zip" CRC-32 most PC tools print by default.
 */

#include <stdint.h>

uint32_t crc32_words(const uint32_t *words, uint32_t count);

/* Incremental form for data that is not contiguous (e.g. a ring buffer):
   crc32_begin(); crc32_feed(a, n); crc32_feed(b, m); crc = crc32_result(); */
void     crc32_begin(void);
void     crc32_feed(const uint32_t *words, uint32_t count);
uint32_t crc32_result(void);

#endif /* CRC_H */
