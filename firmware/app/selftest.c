/*
 * On-target unit tests.
 *
 * The ring buffer is pure logic, so it could be tested on the PC as well;
 * running it on the MCU checks it with the real compiler, flags and memory
 * barriers that ship in the firmware. Triggered by the "selftest" command.
 */

#include "selftest.h"

#include <stdbool.h>
#include <string.h>

#include "console.h"
#include "ringbuf.h"

static uint32_t s_checks;
static uint32_t s_failures;

#define CHECK(cond)                                                         \
    do {                                                                    \
        s_checks++;                                                         \
        if (!(cond)) {                                                      \
            s_failures++;                                                   \
            console_printf("  FAIL %s:%d: %s\r\n", __func__, __LINE__, #cond); \
        }                                                                   \
    } while (0)

static void test_init(void)
{
    ringbuf_t rb;
    uint8_t mem[16];

    CHECK(rb_init(&rb, mem, 16U));
    CHECK(!rb_init(&rb, mem, 0U));
    CHECK(!rb_init(&rb, mem, 12U));         /* not a power of two */
    CHECK(!rb_init(&rb, NULL, 16U));
    CHECK(rb_init(&rb, mem, 1U));           /* 2^0 is valid */
}

static void test_fifo_order_and_full(void)
{
    ringbuf_t rb;
    uint8_t mem[8];
    uint8_t b = 0U;

    (void)rb_init(&rb, mem, 8U);
    CHECK(rb_is_empty(&rb));
    CHECK(rb_space(&rb) == 8U);
    CHECK(!rb_get(&rb, &b));                /* empty */

    for (uint8_t i = 0U; i < 8U; i++) {
        CHECK(rb_put(&rb, (uint8_t)(i + 10U)));
    }
    CHECK(rb_count(&rb) == 8U);             /* all 8 slots usable */
    CHECK(!rb_put(&rb, 99U));               /* full */

    for (uint8_t i = 0U; i < 8U; i++) {
        CHECK(rb_get(&rb, &b) && b == (uint8_t)(i + 10U));
    }
    CHECK(rb_is_empty(&rb));
}

static void test_index_wraparound(void)
{
    ringbuf_t rb;
    uint8_t mem[8];
    uint8_t b = 0U;

    (void)rb_init(&rb, mem, 8U);
    /* Start the free-running counters just below 2^32 */
    rb.head = 0xFFFFFFFCUL;
    rb.tail = 0xFFFFFFFCUL;

    for (uint8_t i = 0U; i < 8U; i++) {
        CHECK(rb_put(&rb, i));
    }
    CHECK(rb.head == 4U);                   /* counter wrapped */
    CHECK(rb_count(&rb) == 8U);
    CHECK(!rb_put(&rb, 0xAAU));

    for (uint8_t i = 0U; i < 8U; i++) {
        CHECK(rb_get(&rb, &b) && b == i);
    }
    CHECK(rb_count(&rb) == 0U);
}

static void test_block_io_and_contig(void)
{
    ringbuf_t rb;
    uint8_t mem[8];
    uint8_t out[8];
    const uint8_t *p = NULL;
    static const uint8_t data[6] = { 1, 2, 3, 4, 5, 6 };

    (void)rb_init(&rb, mem, 8U);
    CHECK(rb_write(&rb, data, 6U) == 6U);
    CHECK(rb_read(&rb, out, 4U) == 4U);     /* tail now at index 4 */
    CHECK(memcmp(out, data, 4U) == 0);

    CHECK(rb_write(&rb, data, 6U) == 6U);   /* wraps: idx 6,7,0,1,2,3 */
    CHECK(rb_write(&rb, data, 6U) == 0U);   /* full (2 + 6 = 8) */

    uint32_t n = rb_peek_contig(&rb, &p);
    CHECK(n == 4U);                         /* idx 4..7 before the wrap */
    CHECK(p == &mem[4] && p[0] == 5U && p[1] == 6U);
    rb_advance(&rb, n);

    n = rb_peek_contig(&rb, &p);
    CHECK(n == 4U && p == &mem[0]);         /* remainder after wrap */
    CHECK(p[0] == 3U && p[3] == 6U);
    rb_advance(&rb, 100U);                  /* clamps to what is there */
    CHECK(rb_is_empty(&rb));
}

static void test_high_water(void)
{
    ringbuf_t rb;
    uint8_t mem[16];
    uint8_t b;

    (void)rb_init(&rb, mem, 16U);
    for (uint8_t i = 0U; i < 5U; i++) {
        (void)rb_put(&rb, i);
    }
    (void)rb_get(&rb, &b);
    (void)rb_get(&rb, &b);
    (void)rb_put(&rb, 0U);
    CHECK(rb.high_water == 5U);
}

uint32_t selftest_run(void)
{
    s_checks = 0U;
    s_failures = 0U;

    test_init();
    test_fifo_order_and_full();
    test_index_wraparound();
    test_block_io_and_contig();
    test_high_water();

    console_printf("ringbuf: %lu checks, %lu failed -> %s\r\n",
                   (unsigned long)s_checks, (unsigned long)s_failures,
                   s_failures == 0U ? "PASS" : "FAIL");
    return s_failures;
}
