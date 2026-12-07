#include "ringbuf.h"

#include <stddef.h>

/* Compiler + memory barrier. On a single-core Cortex-M4 the important part
   is stopping the compiler from moving the data store after the index
   store; DMB also covers the (theoretical) bus reordering case. */
#define RB_BARRIER()  __asm volatile ("dmb" ::: "memory")

bool rb_init(ringbuf_t *rb, uint8_t *storage, uint32_t size)
{
    if (storage == NULL || size == 0U || (size & (size - 1U)) != 0U) {
        return false;
    }
    rb->buf = storage;
    rb->size = size;
    rb->mask = size - 1U;
    rb_reset(rb);
    return true;
}

void rb_reset(ringbuf_t *rb)
{
    rb->head = 0U;
    rb->tail = 0U;
    rb->high_water = 0U;
}

uint32_t rb_count(const ringbuf_t *rb)
{
    return rb->head - rb->tail;
}

uint32_t rb_space(const ringbuf_t *rb)
{
    return rb->size - rb_count(rb);
}

bool rb_is_empty(const ringbuf_t *rb)
{
    return rb->head == rb->tail;
}

static void update_high_water(ringbuf_t *rb, uint32_t head)
{
    uint32_t used = head - rb->tail;
    if (used > rb->high_water) {
        rb->high_water = used;
    }
}

bool rb_put(ringbuf_t *rb, uint8_t byte)
{
    uint32_t head = rb->head;
    if ((head - rb->tail) >= rb->size) {
        return false;                       /* full */
    }
    rb->buf[head & rb->mask] = byte;
    RB_BARRIER();                           /* data visible before index */
    rb->head = head + 1U;
    update_high_water(rb, head + 1U);
    return true;
}

uint32_t rb_write(ringbuf_t *rb, const uint8_t *data, uint32_t len)
{
    uint32_t head = rb->head;
    uint32_t space = rb->size - (head - rb->tail);
    if (len > space) {
        len = space;
    }
    for (uint32_t i = 0; i < len; i++) {
        rb->buf[(head + i) & rb->mask] = data[i];
    }
    RB_BARRIER();
    rb->head = head + len;
    update_high_water(rb, head + len);
    return len;
}

bool rb_get(ringbuf_t *rb, uint8_t *byte)
{
    uint32_t tail = rb->tail;
    if (rb->head == tail) {
        return false;                       /* empty */
    }
    *byte = rb->buf[tail & rb->mask];
    RB_BARRIER();                           /* read data before freeing slot */
    rb->tail = tail + 1U;
    return true;
}

uint32_t rb_read(ringbuf_t *rb, uint8_t *data, uint32_t len)
{
    uint32_t tail = rb->tail;
    uint32_t avail = rb->head - tail;
    if (len > avail) {
        len = avail;
    }
    for (uint32_t i = 0; i < len; i++) {
        data[i] = rb->buf[(tail + i) & rb->mask];
    }
    RB_BARRIER();
    rb->tail = tail + len;
    return len;
}

uint32_t rb_peek_contig(const ringbuf_t *rb, const uint8_t **ptr)
{
    uint32_t tail = rb->tail;
    uint32_t avail = rb->head - tail;
    uint32_t idx = tail & rb->mask;
    uint32_t to_end = rb->size - idx;

    *ptr = &rb->buf[idx];
    return (avail < to_end) ? avail : to_end;
}

void rb_advance(ringbuf_t *rb, uint32_t len)
{
    uint32_t avail = rb->head - rb->tail;
    if (len > avail) {
        len = avail;
    }
    RB_BARRIER();
    rb->tail += len;
}
