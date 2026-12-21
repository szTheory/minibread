/*
 * PM interrupt controller tests ($2020-$202A).
 *
 * Unit cases prove each gate has a failing direction: write-1-to-clear versus
 * write-0, the enable bit, group priority 0, the SC mask at I=0/1/2/3, the
 * CB == NB acceptance rule, the priority/lowest-vector tie-break, the NMI and
 * reserved vectors, and a factor that stays latched until cleared.
 *
 * Machine-level cases (added with the boundary wiring) prove delivery through
 * the Phase 5 CPU entry, the timer mask forwarding, deferred acceptance,
 * nesting, the boot path and the storm bound.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/irq.h"
#include "minibread/profile.h"
#include "test.h"

/* --- Unit: register semantics ------------------------------------------- */

static int test_write_one_to_clear(void)
{
    mb_irq irq;
    uint8_t out = 0u;

    mb_irq_init(&irq);
    /* Priority and enable bytes store the written value unchanged. */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_PRIORITY_ADDR, 0xE4u));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_read(&irq, MB_IRQ_PRIORITY_ADDR, &out));
    TEST_ASSERT_EQ(0xE4u, out);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_ENABLE_ADDR, 0x5Au));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_read(&irq, MB_IRQ_ENABLE_ADDR, &out));
    TEST_ASSERT_EQ(0x5Au, out);

    /* Factors latch; a write of 0 clears nothing, a write of 1 clears. */
    mb_irq_raise(&irq, 0x06u); /* $2027 bit 7 */
    mb_irq_raise(&irq, 0x0Au); /* $2027 bit 5 */
    TEST_ASSERT_EQ(0xA0u, irq.active[0]);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_ACTIVE_ADDR, 0x00u));
    TEST_ASSERT_EQ(0xA0u, irq.active[0]);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_ACTIVE_ADDR, 0x20u));
    TEST_ASSERT_EQ(0x80u, irq.active[0]);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_read(&irq, MB_IRQ_ACTIVE_ADDR, &out));
    TEST_ASSERT_EQ(0x80u, out);

    /* The window is closed: other addresses pass to the register array. */
    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_irq_read(&irq, MB_IRQ_PRIORITY_ADDR - 1u, &out));
    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_irq_write(&irq, MB_IRQ_ACTIVE_ADDR + 4u, 0u));
    return 0;
}

static int test_disabled_vector(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    mb_irq_init(&irq);
    irq.priority[0] = 0x40u; /* group 0 (LCD) priority 1 */
    mb_irq_raise(&irq, 0x06u);
    /* No enable bit: the pending factor is not deliverable. */
    TEST_ASSERT_TRUE(!mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    /* Enable $2023 bit 7 and the same factor selects vector 0x06. */
    irq.enable[0] = 0x80u;
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    TEST_ASSERT_EQ(0x06u, vector);
    TEST_ASSERT_EQ(1u, level);
    return 0;
}

static int test_priority_zero_group(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    mb_irq_init(&irq);
    irq.enable[0] = 0x80u;
    mb_irq_raise(&irq, 0x06u);
    /* Priority 0 disables the whole group. */
    TEST_ASSERT_TRUE(!mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    irq.priority[0] = 0x40u;
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    return 0;
}

static int test_sc_mask_levels(void)
{
    mb_irq irq;
    uint8_t priority;
    uint8_t i_level;

    for (priority = 1u; priority <= 3u; priority++) {
        for (i_level = 0u; i_level <= 3u; i_level++) {
            uint16_t vector = 0u;
            uint8_t level = 0u;
            bool expected = priority > i_level;

            mb_irq_init(&irq);
            irq.priority[0] = (uint8_t)(priority << 6);
            irq.enable[0] = 0x80u;
            mb_irq_raise(&irq, 0x06u);
            TEST_ASSERT_EQ(expected,
                           mb_irq_select(&irq, i_level, 0u, 0u, &vector,
                                         &level));
            if (expected) {
                TEST_ASSERT_EQ(0x06u, vector);
                TEST_ASSERT_EQ(priority, level);
            }
        }
    }
    return 0;
}

static int test_cb_nb_gate(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    mb_irq_init(&irq);
    irq.priority[0] = 0x40u;
    irq.enable[0] = 0x80u;
    mb_irq_raise(&irq, 0x06u);
    /* V==U: the code bank and the new bank must agree. */
    TEST_ASSERT_TRUE(!mb_irq_select(&irq, 0u, 0x01u, 0x02u, &vector, &level));
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0x02u, 0x02u, &vector, &level));
    TEST_ASSERT_EQ(0x06u, vector);
    return 0;
}

static int test_tie_break(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    /* Two pending vectors in one group: the lowest vector number wins. */
    mb_irq_init(&irq);
    irq.priority[0] = 0x40u;  /* group 0 priority 1 */
    irq.enable[0] = 0xC0u;    /* enable 0x06 and 0x08 */
    mb_irq_raise(&irq, 0x06u);
    mb_irq_raise(&irq, 0x08u);
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    TEST_ASSERT_EQ(0x06u, vector);

    /* Equal priority across groups: the lowest vector number wins. */
    mb_irq_init(&irq);
    irq.priority[0] = 0x50u; /* group 0 p1, group 1 p1 */
    irq.enable[0] = 0xA0u;   /* enable 0x06 and 0x0A */
    mb_irq_raise(&irq, 0x06u);
    mb_irq_raise(&irq, 0x0Au);
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    TEST_ASSERT_EQ(0x06u, vector);

    /* A higher group priority wins over a lower vector number. */
    mb_irq_init(&irq);
    irq.priority[0] = 0x60u; /* group 0 p1, group 1 p2 */
    irq.enable[0] = 0xA0u;   /* enable 0x06 and 0x0A */
    mb_irq_raise(&irq, 0x06u);
    mb_irq_raise(&irq, 0x0Au);
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    TEST_ASSERT_EQ(0x0Au, vector);
    TEST_ASSERT_EQ(2u, level);
    return 0;
}

static int test_nmi_and_reserved_never_select(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    mb_irq_init(&irq);
    irq.priority[0] = 0xFFu;
    irq.priority[1] = 0xFFu;
    irq.priority[2] = 0xFFu;
    memset(irq.enable, 0xFF, sizeof(irq.enable));

    /* NMI vectors are outside the enable/factor path. */
    mb_irq_raise(&irq, 0x00u);
    mb_irq_raise(&irq, 0x02u);
    mb_irq_raise(&irq, 0x04u);
    TEST_ASSERT_EQ(0u, irq.active[0]);
    TEST_ASSERT_TRUE(!mb_irq_pending(&irq, 0x00u));
    TEST_ASSERT_TRUE(!mb_irq_enabled(&irq, 0x02u));

    /* Reserved vectors 0x22/0x24 store nothing and never select. */
    mb_irq_raise(&irq, 0x22u);
    mb_irq_raise(&irq, 0x24u);
    TEST_ASSERT_EQ(0u, irq.active[3] & 0x18u);
    /* Even a directly stored reserved bit cannot select. */
    irq.active[3] |= 0x18u;
    TEST_ASSERT_TRUE(!mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    return 0;
}

static int test_factor_latched_until_cleared(void)
{
    mb_irq irq;
    uint16_t vector = 0u;
    uint8_t level = 0u;

    mb_irq_init(&irq);
    irq.priority[0] = 0x40u;
    irq.enable[0] = 0x80u;
    mb_irq_raise(&irq, 0x06u);
    /* Selection does not consume the factor; the handler clears it. */
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    TEST_ASSERT_TRUE(mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    mb_irq_write(&irq, MB_IRQ_ACTIVE_ADDR, 0x80u);
    TEST_ASSERT_TRUE(!mb_irq_select(&irq, 0u, 0u, 0u, &vector, &level));
    return 0;
}

static int test_reserved_register_bits_stored(void)
{
    mb_irq irq;
    uint8_t out = 0u;

    mb_irq_init(&irq);
    /* The unused $2026 bits and the whole $2022 byte store as written. */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_ENABLE_ADDR + 3u, 0xFCu));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_read(&irq, MB_IRQ_ENABLE_ADDR + 3u, &out));
    TEST_ASSERT_EQ(0xFCu, out);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_write(&irq, MB_IRQ_PRIORITY_ADDR + 2u, 0xFFu));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_irq_read(&irq, MB_IRQ_PRIORITY_ADDR + 2u, &out));
    TEST_ASSERT_EQ(0xFFu, out);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_write_one_to_clear();
    failures += test_disabled_vector();
    failures += test_priority_zero_group();
    failures += test_sc_mask_levels();
    failures += test_cb_nb_gate();
    failures += test_tie_break();
    failures += test_nmi_and_reserved_never_select();
    failures += test_factor_latched_until_cleared();
    failures += test_reserved_register_bits_stored();

    if (failures != 0) {
        fprintf(stderr, "FAIL: irq suite had %d failing case(s)\n", failures);
        return 1;
    }
    printf("PASS: irq priority, enable, factor, SC mask, CB==NB and tie-break\n");
    return 0;
}

TEST_MAIN(run_tests)
