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
#include <stdio.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/irq.h"
#include "minibread/machine.h"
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

/* --- Machine boundary integration --------------------------------------- */

static uint8_t g_bios[MB_BIOS_SIZE];
static uint8_t g_cart[MB_CART_SIZE];
static mb_machine g_machine;

#define MB_HANDOFF_BIOS_FIXTURE "fixtures/bios_handoff.bin"

/* Fresh trimmed machine with a RAM program at $1000 and I=0. */
static int setup_machine(void)
{
    memset(g_bios, 0, sizeof(g_bios));
    memset(g_cart, 0, sizeof(g_cart));
    if (!mb_machine_init_sized(&g_machine, g_bios, sizeof(g_bios), g_cart,
                               sizeof(g_cart))) {
        return 1;
    }
    mb_machine_reset(&g_machine);
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.sp = 0x1FF0u;
    g_machine.cpu.cb = 1u;
    g_machine.cpu.nb = 1u;
    g_machine.cpu.sc = 0x00u;
    g_machine.cpu.irq_level = 0u;
    return 0;
}

static void poke(uint16_t addr, const uint8_t *bytes, size_t len)
{
    memcpy(&g_machine.ram[(size_t)(addr - MB_RAM_BASE)], bytes, len);
}

static int ctrl_write(uint32_t addr, uint8_t value)
{
    return mb_bus_write8(&g_machine.bus, addr, value) == MB_BUS_OK ? 0 : 1;
}

/* A factor configured through register writes is delivered at the boundary
 * and the handler's write of 1 clears it. */
static int test_machine_delivery_and_ack(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu, 0xFFu, 0xFFu };
    /* LD A,#$80; LD BR,#$20; LD [BR:$27],A; RETE */
    static const uint8_t handler[] = { 0xB0u, 0x80u, 0xB4u, 0x20u,
                                       0x78u, 0x27u, 0xF9u };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u; /* vector 0x06 -> handler $1008 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));
    mb_irq_raise(&g_machine.irq, 0x06u);

    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(6u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x06u));

    /* The handler's $2027 write of 1 clears the latched factor. */
    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(13u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x100Eu, g_machine.cpu.pc);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq, 0x06u));
    return 0;
}

/* The timer's raised mask is forwarded once, cleared, and delivered. */
static int test_timer_mask_forwarded_once(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    /* LD A,#$20; LD BR,#$20; LD [BR:$28],A; RETE */
    static const uint8_t handler[] = { 0xB0u, 0x20u, 0xB4u, 0x20u,
                                       0x78u, 0x28u, 0xF9u };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x16] = 0x08u;
    g_bios[0x17] = 0x10u; /* vector 0x16 (1 Hz) -> $1008 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 1u, 0x20u));

    g_machine.timer_raised = (uint8_t)MB_TIMER256_RAISE_1HZ;
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.timer_raised);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq,
                                    (uint8_t)MB_TIMER256_VECTOR_1HZ));

    /* Forwarding twice cannot double a latch; the handler clears it. */
    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x100Eu, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0u, g_machine.timer_raised);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_TIMER256_VECTOR_1HZ));
    return 0;
}

/* A real timer tick raised by the $2040/$2041 device reaches the controller. */
static int test_timer_register_raises_delivery(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xF9u }; /* RETE */

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x16] = 0x08u;
    g_bios[0x17] = 0x10u;
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 1u, 0x20u));

    /* One tick completes during the NOP's 2 bus cycles. */
    TEST_ASSERT_EQ(0, ctrl_write(MB_TIMER256_CTRL_ADDR,
                                 (uint8_t)MB_TIMER256_CTRL_RUN));
    g_machine.timer256.count = 0x7Fu;
    g_machine.timer256.phase =
        (uint64_t)MB_CYCLES_PER_SECOND -
        (uint64_t)MB_TIMER256_TICKS_PER_SECOND;

    g_machine.budget = 8u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(8u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0u, g_machine.timer_raised);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* A PTM raised bit is forwarded once, cleared, and delivered as its vector. */
static int test_ptm_mask_forwarded_once(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    /* LD A,#$08; LD BR,#$20; LD [BR:$27],A; RETE */
    static const uint8_t handler[] = { 0xB0u, 0x08u, 0xB4u, 0x20u,
                                       0x78u, 0x27u, 0xF9u };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x0E] = 0x08u;
    g_bios[0x0F] = 0x10u; /* vector 0x0E (PTM_A upper underflow) -> $1008 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x04u)); /* group 2 p1 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x08u));   /* 0x0E */

    g_machine.ptm_raised = (uint16_t)MB_PTM_RAISE_A_HI_UNDERFLOW;
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.ptm_raised);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq,
                                    (uint8_t)MB_PTM_VECTOR_A_HI_UNDERFLOW));

    /* The handler's $2027 write of 1 clears the latched factor. */
    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x100Eu, g_machine.cpu.pc);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_PTM_VECTOR_A_HI_UNDERFLOW));

    /*
     * Re-forwarding the same bit re-latches exactly one factor bit. The
     * boundary is reached by the RETE, before the handler can clear it again.
     */
    g_machine.ptm_raised = (uint16_t)MB_PTM_RAISE_A_HI_UNDERFLOW;
    g_machine.budget = 16u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x08u, g_machine.irq.active[0] & 0x08u);
    TEST_ASSERT_EQ(0u, g_machine.ptm_raised);

    /* The handler then clears the one-bit factor. */
    g_machine.budget = 100u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_PTM_VECTOR_A_HI_UNDERFLOW));
    return 0;
}

/* Every PTM unit and channel bit maps to its declared underflow/compare vector. */
static int test_ptm_all_unit_vectors(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xF9u }; /* RETE, factor stays latched */

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1200u, handler, sizeof(handler));
    g_bios[0x0A] = 0x00u;
    g_bios[0x0B] = 0x12u;
    g_bios[0x0C] = 0x00u;
    g_bios[0x0D] = 0x12u;
    g_bios[0x0E] = 0x00u;
    g_bios[0x0F] = 0x12u;
    g_bios[0x10] = 0x00u;
    g_bios[0x11] = 0x12u;
    g_bios[0x12] = 0x00u;
    g_bios[0x13] = 0x12u;
    g_bios[0x14] = 0x00u;
    g_bios[0x15] = 0x12u;
    /* Groups 1, 2 and 3 all priority 1; enable all six PTM vectors. */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x15u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x3Fu));

    /* Bits without a hardware vector latch nothing. */
    g_machine.ptm_raised = (uint16_t)(MB_PTM_RAISE_A_COMPARE |
                                      MB_PTM_RAISE_A_HI_COMPARE |
                                      MB_PTM_RAISE_B_COMPARE |
                                      MB_PTM_RAISE_B_HI_COMPARE |
                                      MB_PTM_RAISE_C_UNDERFLOW |
                                      MB_PTM_RAISE_C_COMPARE);
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.irq.active[0]);

    /* Each remaining bit latches its own vector, given here in literals. */
    g_machine.ptm_raised = (uint16_t)(MB_PTM_RAISE_A_UNDERFLOW |
                                      MB_PTM_RAISE_A_HI_UNDERFLOW |
                                      MB_PTM_RAISE_B_UNDERFLOW |
                                      MB_PTM_RAISE_B_HI_UNDERFLOW |
                                      MB_PTM_RAISE_C_HI_UNDERFLOW |
                                      MB_PTM_RAISE_C_HI_COMPARE);
    g_machine.budget = 8u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.ptm_raised);
    /* $2027 bits 5..0: 0x0A, 0x0C, 0x0E, 0x10, 0x12, 0x14. */
    TEST_ASSERT_EQ(0x3Fu, g_machine.irq.active[0]);
    return 0;
}

/* A stopped PTM advances no counter and raises no factor. */
static int test_ptm_disabled_raises_nothing(void)
{
    TEST_ASSERT_EQ(0, setup_machine());
    TEST_ASSERT_EQ(0, ctrl_write(MB_PTM_UNIT0_BLOCK + MB_PTM_CTRL_L_OFF, 0u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_PTM_UNIT0_BLOCK + MB_PTM_PRE_L_OFF, 3u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_PTM_UNIT0_BLOCK + MB_PTM_PVT_L_OFF, 1u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_PTM_UNIT0_OSC_ADDR,
                                 (uint8_t)MB_PTM_OSC3_EN));

    mb_ptm_advance(&g_machine.ptm, MB_BUS_CYCLES_PER_FRAME, false,
                   &g_machine.ptm_raised);
    TEST_ASSERT_EQ(0u, g_machine.ptm_raised);
    TEST_ASSERT_EQ(3u, g_machine.ptm.unit[0].cnt_l);

    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.irq.active[0] | g_machine.irq.active[1] |
                           g_machine.irq.active[2] | g_machine.irq.active[3]);
    return 0;
}

/*
 * A per-key raised bit is forwarded once, cleared, and delivered as its
 * declared vector. The power key is bit 7 and maps to $2A; the handler's
 * $2029 write of 1 clears the latched factor.
 */
static int test_input_mask_forwarded_once(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    /* LD A,#$80; LD BR,#$20; LD [BR:$29],A; RETE */
    static const uint8_t handler[] = { 0xB0u, 0x80u, 0xB4u, 0x20u,
                                       0x78u, 0x29u, 0xF9u };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x2A] = 0x08u;
    g_bios[0x2B] = 0x10u; /* vector 0x2A (Power) -> $1008 */
    /* The keypad is group 6: $2021 bits 3-2, priority 1 = 0x04. */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0x04u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 2u, 0x80u)); /* $2025 */

    g_machine.input.raised = 0x80u;
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.input.raised);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq,
                                    (uint8_t)MB_KEYPAD_VECTOR_POWER));

    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x100Eu, g_machine.cpu.pc);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_KEYPAD_VECTOR_POWER));
    return 0;
}

/* Every key bit maps to its declared keypad vector. */
static int test_input_all_key_vectors(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xF9u }; /* RETE, factor stays latched */
    static const struct {
        uint8_t bit;
        uint8_t vector;
    } keys[] = {
        { 0x80u, MB_KEYPAD_VECTOR_POWER }, { 0x40u, MB_KEYPAD_VECTOR_RIGHT },
        { 0x20u, MB_KEYPAD_VECTOR_LEFT },  { 0x10u, MB_KEYPAD_VECTOR_DOWN },
        { 0x08u, MB_KEYPAD_VECTOR_UP },    { 0x04u, MB_KEYPAD_VECTOR_C },
        { 0x02u, MB_KEYPAD_VECTOR_B },     { 0x01u, MB_KEYPAD_VECTOR_A }
    };
    size_t i;

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1200u, handler, sizeof(handler));
    for (i = 0u; i < sizeof(keys) / sizeof(keys[0]); i++) {
        g_bios[keys[i].vector] = 0x00u;
        g_bios[keys[i].vector + 1u] = 0x12u;
    }
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0x04u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 2u, 0xFFu));

    g_machine.input.raised = 0xFFu;
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.input.raised);
    for (i = 0u; i < sizeof(keys) / sizeof(keys[0]); i++) {
        TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, keys[i].vector));
    }
    return 0;
}

/* A held key raises once: latching the same state again raises nothing. */
static int test_input_held_key_raises_once(void)
{
    TEST_ASSERT_EQ(0, setup_machine());

    /* A press raises A and the boundary forwards and clears the mask. */
    mb_machine_set_buttons(&g_machine, (uint8_t)(1u << MB_BTN_A));
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.input.raised);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq,
                                    (uint8_t)MB_KEYPAD_VECTOR_A));

    /* Clear the factor, then latch the same held key: no new raise. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&g_machine.bus, MB_IRQ_ACTIVE_ADDR + 2u,
                                 0xFFu));
    mb_machine_set_buttons(&g_machine, (uint8_t)(1u << MB_BTN_A));
    g_machine.budget = 8u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.input.raised);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_KEYPAD_VECTOR_A));
    return 0;
}

/* A no-event script raises no keypad factor. */
static int test_input_no_event_raises_nothing(void)
{
    TEST_ASSERT_EQ(0, setup_machine());
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0x04u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 2u, 0xFFu));

    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0u, g_machine.input.raised);
    TEST_ASSERT_EQ(0u, g_machine.irq.active[2]);
    return 0;
}

/* Priority 0 and the I1:I0 mask each block delivery. */
static int test_priority_zero_and_i_mask_block(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu, 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u;
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));
    mb_irq_raise(&g_machine.irq, 0x06u);

    /* Group priority 0 disables the group. */
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(4u, g_machine.cpu.cycles);

    /* Priority 1 is masked by I=2. */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    g_machine.cpu.irq_level = 2u;
    g_machine.cpu.sc = 0x80u;
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1003u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(6u, g_machine.cpu.cycles);

    /* Lowering I to 0 releases the same pending factor. */
    g_machine.cpu.irq_level = 0u;
    g_machine.cpu.sc = 0x00u;
    g_machine.budget = 12u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(12u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* CB != NB blocks delivery; a taken branch syncs the banks and releases it. */
static int test_cb_nb_gate_until_branch(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu, 0xF1u, 0x01u, 0xFFu };
    static const uint8_t handler[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u;
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));
    mb_irq_raise(&g_machine.irq, 0x06u);

    g_machine.cpu.cb = 1u;
    g_machine.cpu.nb = 2u;
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(1u, g_machine.cpu.cb);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x06u));

    /* JRS +1 at $1002 is taken, so CB <- NB at $1004. */
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1004u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(2u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(2u, g_machine.cpu.nb);

    g_machine.budget = 12u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(12u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* An SC-writing instruction defers acceptance exactly one instruction. */
static int test_deferred_acceptance(void)
{
    static const uint8_t main_code[] = { 0x9Fu, 0x00u, 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u;
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));

    /* LD SC,#$00 runs first and arms the protected interval. */
    g_machine.budget = 3u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);

    mb_irq_raise(&g_machine.irq, 0x06u);

    /* The next boundary clears the interval but does not deliver. */
    g_machine.budget = 5u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1003u, g_machine.cpu.pc);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_deferred);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x06u));

    g_machine.budget = 11u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(11u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* A level-2 factor waits while I=3 and nests after the handler lowers I. */
static int test_nesting_after_handler_lowers_i(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    /* Clear the 1 Hz factor, then lower I: LD A,#$20; LD BR,#$20;
     * LD [BR:$28],A; AND SC,#$00. */
    static const uint8_t handler_high[] = { 0xB0u, 0x20u, 0xB4u, 0x20u,
                                            0x78u, 0x28u, 0x9Cu, 0x00u,
                                            0xFFu, 0xFFu };
    static const uint8_t handler_low[] = { 0xCEu, 0xAEu }; /* HALT */

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler_high, sizeof(handler_high));
    poke(0x1020u, handler_low, sizeof(handler_low));
    g_bios[0x16] = 0x08u;
    g_bios[0x17] = 0x10u; /* vector 0x16 -> $1008 */
    g_bios[0x0A] = 0x20u;
    g_bios[0x0B] = 0x10u; /* vector 0x0A -> $1020 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x20u));   /* group 1 p2 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR + 1u, 0xC0u)); /* group 4 p3 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x20u));     /* 0x0A */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR + 1u, 0x20u)); /* 0x16 */

    mb_irq_raise(&g_machine.irq, 0x16u);
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(3u, g_machine.cpu.irq_level);

    /* The level-2 factor is masked by I=3 while the handler runs. */
    mb_irq_raise(&g_machine.irq, 0x0Au);
    g_machine.budget = 11u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(13u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x100Eu, g_machine.cpu.pc);
    TEST_ASSERT_EQ(3u, g_machine.cpu.irq_level);
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq, 0x16u));
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x0Au));

    /* AND SC,#$00 lowers I; the deferred boundary then releases level 2. */
    g_machine.budget = 17u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(18u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x1011u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0u, g_machine.cpu.irq_level);

    g_machine.budget = 24u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1020u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(24u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(2u, g_machine.cpu.irq_level);
    return 0;
}

/* A latched factor that the handler never clears re-enters, but the cycle
 * budget bounds the storm and the loop keeps making progress. */
static int test_storm_terminates_under_budget(void)
{
    static const uint8_t main_code[16] = {
        0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu,
        0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu
    };
    static const uint8_t handler[] = { 0xF9u }; /* RETE, factor stays latched */

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1200u, handler, sizeof(handler));
    g_bios[0x06] = 0x00u;
    g_bios[0x07] = 0x12u; /* vector 0x06 -> $1200 */
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));
    mb_irq_raise(&g_machine.irq, 0x06u);

    g_machine.budget = 100u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_TRUE(g_machine.cpu.cycles >= 100u);
    TEST_ASSERT_TRUE(g_machine.cpu.cycles <= 120u);
    TEST_ASSERT_TRUE(g_machine.cpu.step_index >= 10u);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x06u));
    return 0;
}

/* The exception entry advances the RTC and the running timer by its cost. */
static int test_exception_advances_devices(void)
{
    static const uint8_t main_code[] = { 0xFFu, 0xFFu };
    static const uint8_t handler[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup_machine());
    poke(0x1000u, main_code, sizeof(main_code));
    poke(0x1008u, handler, sizeof(handler));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u;
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_IRQ_ENABLE_ADDR, 0x80u));
    TEST_ASSERT_EQ(0, ctrl_write(MB_TIMER256_CTRL_ADDR,
                                 (uint8_t)MB_TIMER256_CTRL_RUN));
    mb_irq_raise(&g_machine.irq, 0x06u);

    g_machine.budget = MB_EXCEPTION_ENTRY_BUS_CYCLES;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(MB_EXCEPTION_ENTRY_BUS_CYCLES, g_machine.cpu.cycles);
    /*
     * Device time must equal the CPU-charged exception cost. Comparing the
     * device phase to cpu.cycles (not to the macro a second time) catches a
     * divergence if mb_cpu_service_irq ever returns a cost other than the
     * value the device advance used.
     */
    TEST_ASSERT_EQ(g_machine.cpu.cycles, g_machine.rtc.phase);
    TEST_ASSERT_EQ(g_machine.cpu.cycles *
                       (uint64_t)MB_TIMER256_TICKS_PER_SECOND,
                   g_machine.timer256.phase);
    return 0;
}

/* Load the authored handoff fixture into the BIOS buffer. */
static int load_handoff_bios(void)
{
    FILE *file = fopen(MB_HANDOFF_BIOS_FIXTURE, "rb");
    size_t count;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", MB_HANDOFF_BIOS_FIXTURE);
        return 1;
    }
    count = fread(g_bios, 1u, sizeof(g_bios), file);
    fclose(file);
    if (count != sizeof(g_bios)) {
        fprintf(stderr, "FAIL: cannot read %s\n", MB_HANDOFF_BIOS_FIXTURE);
        return 1;
    }
    return 0;
}

/* The authored BIOS reaches $2102 in 14 cycles with no IRQ delivered. */
static int test_boot_path_delivers_no_irq(void)
{
    TEST_ASSERT_EQ(0, load_handoff_bios());
    memset(g_cart, 0, sizeof(g_cart));
    TEST_ASSERT_TRUE(mb_machine_init_sized(&g_machine, g_bios, sizeof(g_bios),
                                           g_cart, sizeof(g_cart)));
    mb_machine_reset(&g_machine);
    g_machine.budget = 20u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));

    TEST_ASSERT_TRUE(g_machine.handoff.reached);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, g_machine.handoff.instr_pc);
    TEST_ASSERT_EQ(14u, g_machine.handoff.cycles);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_pending);
    TEST_ASSERT_EQ(0u, g_machine.irq.active[0] | g_machine.irq.active[1] |
                           g_machine.irq.active[2] | g_machine.irq.active[3]);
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
    failures += test_machine_delivery_and_ack();
    failures += test_timer_mask_forwarded_once();
    failures += test_timer_register_raises_delivery();
    failures += test_ptm_mask_forwarded_once();
    failures += test_ptm_all_unit_vectors();
    failures += test_ptm_disabled_raises_nothing();
    failures += test_input_mask_forwarded_once();
    failures += test_input_all_key_vectors();
    failures += test_input_held_key_raises_once();
    failures += test_input_no_event_raises_nothing();
    failures += test_priority_zero_and_i_mask_block();
    failures += test_cb_nb_gate_until_branch();
    failures += test_deferred_acceptance();
    failures += test_nesting_after_handler_lowers_i();
    failures += test_storm_terminates_under_budget();
    failures += test_exception_advances_devices();
    failures += test_boot_path_delivers_no_irq();

    if (failures != 0) {
        fprintf(stderr, "FAIL: irq suite had %d failing case(s)\n", failures);
        return 1;
    }
    printf("PASS: irq controller unit gates and machine boundary delivery\n");
    return 0;
}

TEST_MAIN(run_tests)
