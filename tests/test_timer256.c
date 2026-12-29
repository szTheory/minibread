/*
 * 256 Hz clock timer tests.
 *
 * The timer is a pure guest-cycle device: $2040 stores the write-1 reset
 * strobe (bit 1) and run enable (bit 0), and $2041 is the 8-bit count. Exactly
 * 256 count increments occur per declared second, and the 0->1 edges of count
 * bits 7/6/4/2 raise the 1/2/8/32 Hz factors. No host clock is involved.
 */

#include <stdint.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/timer256.h"
#include "test.h"

typedef struct {
    uint32_t ticks;
    uint32_t one_hz;
    uint32_t two_hz;
    uint32_t eight_hz;
    uint32_t thirtytwo_hz;
} rate_counts;

/*
 * Advance exactly one declared second in 1000-cycle chunks and tally the ticks
 * and each raised rate. A chunk is shorter than one second of phase, so it can
 * trigger at most one tick and the per-tick raised mask is not merged.
 */
static void advance_one_second(mb_timer256 *t, rate_counts *c)
{
    uint64_t remaining = (uint64_t)MB_CYCLES_PER_SECOND;

    memset(c, 0, sizeof(*c));
    while (remaining > 0u) {
        uint32_t chunk = remaining > 1000u ? 1000u : (uint32_t)remaining;
        uint8_t before = t->count;
        uint8_t raised = 0u;

        mb_timer256_advance(t, chunk, &raised);
        /* A chunk is under one second of phase, so it ticks at most once. */
        if (t->count != before) {
            c->ticks++;
        }
        if ((raised & MB_TIMER256_RAISE_1HZ) != 0u) {
            c->one_hz++;
        }
        if ((raised & MB_TIMER256_RAISE_2HZ) != 0u) {
            c->two_hz++;
        }
        if ((raised & MB_TIMER256_RAISE_8HZ) != 0u) {
            c->eight_hz++;
        }
        if ((raised & MB_TIMER256_RAISE_32HZ) != 0u) {
            c->thirtytwo_hz++;
        }
        remaining -= chunk;
    }
}

/* Exactly 256 ticks per guest second, with the count and phase back at zero. */
static int test_256_ticks_per_second(void)
{
    mb_timer256 t;
    rate_counts c;

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    advance_one_second(&t, &c);
    TEST_ASSERT_EQ(256u, c.ticks);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, t.phase);
    return 0;
}

/* Ten guest seconds yield exactly 2,560 ticks with no integer drift. */
static int test_ten_seconds_no_drift(void)
{
    mb_timer256 t;
    rate_counts c;
    uint32_t total = 0u;
    int i;

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    for (i = 0; i < 10; i++) {
        advance_one_second(&t, &c);
        total += c.ticks;
    }
    TEST_ASSERT_EQ(2560u, total);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, t.phase);
    return 0;
}

/*
 * One tick over a chosen count edge raises exactly that factor bit. The phase
 * starts one tick short of a second, so a single bus cycle completes it.
 */
static int edge_case(uint8_t pre, uint8_t expected)
{
    mb_timer256 t;
    uint8_t raised = 0u;

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    t.count = pre;
    t.phase = (uint64_t)MB_CYCLES_PER_SECOND -
              (uint64_t)MB_TIMER256_TICKS_PER_SECOND;
    mb_timer256_advance(&t, 1u, &raised);
    TEST_ASSERT_EQ((uint8_t)(pre + 1u), t.count);
    TEST_ASSERT_EQ(expected, raised);
    return 0;
}

/* Count bits 7/6/4/2 raise 0x16/0x18/0x1A/0x1C (1/2/8/32 Hz). */
static int test_each_bit_edge_raises_its_vector(void)
{
    int failures = 0;

    failures += edge_case(0x7Fu, (uint8_t)MB_TIMER256_RAISE_1HZ);
    failures += edge_case(0x3Fu, (uint8_t)MB_TIMER256_RAISE_2HZ);
    failures += edge_case(0x0Fu, (uint8_t)MB_TIMER256_RAISE_8HZ);
    failures += edge_case(0x03u, (uint8_t)MB_TIMER256_RAISE_32HZ);
    return failures;
}

/* The four rates raise 1, 2, 8 and 32 times per declared second. */
static int test_four_rates(void)
{
    mb_timer256 t;
    rate_counts c;

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    advance_one_second(&t, &c);
    TEST_ASSERT_EQ(256u, c.ticks);
    TEST_ASSERT_EQ(1u, c.one_hz);
    TEST_ASSERT_EQ(2u, c.two_hz);
    TEST_ASSERT_EQ(8u, c.eight_hz);
    TEST_ASSERT_EQ(32u, c.thirtytwo_hz);
    return 0;
}

/* The 8-bit count wraps 0xFF to 0x00 and raises nothing on the wrap. */
static int test_count_wraps(void)
{
    mb_timer256 t;
    uint8_t raised = 0u;

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    t.count = 0xFFu;
    t.phase = (uint64_t)MB_CYCLES_PER_SECOND -
              (uint64_t)MB_TIMER256_TICKS_PER_SECOND;
    mb_timer256_advance(&t, 1u, &raised);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, raised);
    return 0;
}

/* Both the machine reset and the $2040 strobe clear the count and phase. */
static int test_reset_clears_count_and_phase(void)
{
    mb_timer256 t;
    uint8_t out = 0u;

    mb_timer256_init(&t);
    t.ctrl = 0x03u;
    t.count = 0x42u;
    t.phase = 12345u;
    mb_timer256_reset(&t);
    TEST_ASSERT_EQ(0u, t.ctrl);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, t.phase);

    mb_timer256_init(&t);
    t.ctrl = (uint8_t)MB_TIMER256_CTRL_RUN;
    t.count = 0x42u;
    t.phase = 12345u;
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_write(&t, MB_TIMER256_CTRL_ADDR, 0x02u));
    TEST_ASSERT_EQ(0x02u, t.ctrl);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, t.phase);

    /* Bit 1 reads back as written. */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_read(&t, MB_TIMER256_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(0x02u, out);
    return 0;
}

/* A disabled timer raises nothing and does not count. */
static int test_disabled_raises_nothing(void)
{
    mb_timer256 t;
    uint8_t raised = 0u;

    mb_timer256_init(&t); /* ctrl = 0: stopped */
    mb_timer256_advance(&t, MB_CYCLES_PER_SECOND, &raised);
    TEST_ASSERT_EQ(0u, raised);
    TEST_ASSERT_EQ(0u, t.count);
    TEST_ASSERT_EQ(0u, t.phase);

    /* Bit 1 set but bit 0 clear is still stopped. */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_write(&t, MB_TIMER256_CTRL_ADDR, 0x02u));
    mb_timer256_advance(&t, MB_CYCLES_PER_SECOND, &raised);
    TEST_ASSERT_EQ(0u, raised);
    TEST_ASSERT_EQ(0u, t.count);
    return 0;
}

/* The stock BIOS init writes $2040=0, so the boot path raises no factor. */
static int test_bios_zero_raises_nothing(void)
{
    mb_timer256 t;
    uint8_t raised = 0u;

    mb_timer256_init(&t);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_write(&t, MB_TIMER256_CTRL_ADDR, 0x00u));
    mb_timer256_advance(&t, MB_CYCLES_PER_SECOND * 2u, &raised);
    TEST_ASSERT_EQ(0u, raised);
    TEST_ASSERT_EQ(0u, t.count);
    return 0;
}

/* $2040/$2041 read and write; other bytes pass through. */
static int test_registers(void)
{
    mb_timer256 t;
    uint8_t out = 0u;

    mb_timer256_init(&t);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_write(&t, MB_TIMER256_CTRL_ADDR, 0x03u));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_read(&t, MB_TIMER256_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(0x03u, out);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_write(&t, MB_TIMER256_COUNT_ADDR, 0x77u));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_timer256_read(&t, MB_TIMER256_COUNT_ADDR, &out));
    TEST_ASSERT_EQ(0x77u, out);

    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_timer256_read(&t, MB_TIMER256_COUNT_ADDR + 1u, &out));
    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_timer256_write(&t, MB_TIMER256_CTRL_ADDR - 1u, 0u));
    return 0;
}

static uint8_t machine_bios[MB_BIOS_SIZE];
static uint8_t machine_cart[MB_CART_SIZE];

/*
 * The machine's boot path leaves the timer disabled: one declared second of
 * self-loop charges advance_devices but raises no factor. The same run proves
 * the RTC advanced exactly once through the shared helper.
 */
static int test_machine_boot_raises_nothing(void)
{
    mb_machine m;

    memset(machine_bios, 0, sizeof(machine_bios));
    memset(machine_cart, 0, sizeof(machine_cart));
    /* Reset vector $2102. */
    machine_bios[0] = 0x02u;
    machine_bios[1] = 0x21u;
    /* $2102: JRS -1, a self-loop that charges 2 bus cycles per instruction. */
    machine_cart[0x02] = 0xF1u;
    machine_cart[0x03] = 0xFFu;

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, machine_bios, MB_BIOS_SIZE,
                                           machine_cart, MB_CART_SIZE));
    mb_machine_reset(&m);
    m.budget = MB_CYCLES_PER_SECOND;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&m));

    TEST_ASSERT_EQ(0u, m.timer_raised);
    TEST_ASSERT_EQ(0u, m.timer256.count);
    TEST_ASSERT_EQ(1u, m.rtc.seconds);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_256_ticks_per_second();
    failures += test_ten_seconds_no_drift();
    failures += test_each_bit_edge_raises_its_vector();
    failures += test_four_rates();
    failures += test_count_wraps();
    failures += test_reset_clears_count_and_phase();
    failures += test_disabled_raises_nothing();
    failures += test_bios_zero_raises_nothing();
    failures += test_registers();
    failures += test_machine_boot_raises_nothing();

    if (failures != 0) {
        fprintf(stderr, "FAIL: timer256 suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: 256 Hz count, 1/2/8/32 Hz factors, reset, wrap and the "
           "disabled boot path\n");
    return 0;
}

TEST_MAIN(run_tests)
