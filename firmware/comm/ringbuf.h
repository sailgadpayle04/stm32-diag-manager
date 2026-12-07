#ifndef RINGBUF_H
#define RINGBUF_H

/*
 * Lock-free single-producer / single-consumer byte ring buffer.
 *
 * - Size must be a power of two, so wrap-around is a mask, not a modulo.
 * - head and tail are free-running 32-bit counters: count = head - tail
 *   works across wrap-around thanks to unsigned arithmetic, and the buffer
 *   can be completely full (no "one slot wasted" trick needed).
 * - Only the producer writes head, only the consumer writes tail. With one
 *   side in an ISR and the other in the main loop no locking is needed,
 *   as long as each side touches only its own index.
 */

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t          *buf;
    uint32_t          size;
    uint32_t          mask;
    volatile uint32_t head;         /* written by producer only */
    volatile uint32_t tail;         /* written by consumer only */
    uint32_t          high_water;   /* max fill level seen (producer side) */
} ringbuf_t;

/* Returns false if size is not a non-zero power of two. */
bool     rb_init(ringbuf_t *rb, uint8_t *storage, uint32_t size);
void     rb_reset(ringbuf_t *rb);

uint32_t rb_count(const ringbuf_t *rb);
uint32_t rb_space(const ringbuf_t *rb);
bool     rb_is_empty(const ringbuf_t *rb);

/* Producer side */
bool     rb_put(ringbuf_t *rb, uint8_t byte);
uint32_t rb_write(ringbuf_t *rb, const uint8_t *data, uint32_t len);

/* Consumer side */
bool     rb_get(ringbuf_t *rb, uint8_t *byte);
uint32_t rb_read(ringbuf_t *rb, uint8_t *data, uint32_t len);
/* Pointer to the oldest byte and the number of bytes readable without
   wrapping. Used to hand a contiguous block to DMA. */
uint32_t rb_peek_contig(const ringbuf_t *rb, const uint8_t **ptr);
void     rb_advance(ringbuf_t *rb, uint32_t len);

#endif /* RINGBUF_H */
