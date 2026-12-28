/*
 * HALT/SLP and RTC machine tests.
 *
 * The RTC is the guest time authority: it keeps counting through both HALT and
 * SLP. The PTM is a device clock: HALT leaves it running and SLP pauses it
 * until an accepted interrupt clears the idle state. These tests drive a tiny
 * authored cart (HALT or SLP plus an idle loop) and inspect the embedded RTC
 * and PTM counters after a bounded run, so the failing direction is visible:
 * a stopped RTC does not tick and SLP does not advance the PTM.
 *
 * The cart bytes are original, synthetic test data. No firmware, retail
 * cartridge or owner save is read.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/ptm.h"
#include "test.h"

#define MB_TEST_CART_SIZE 1024u
#define MB_TEST_RUN_CYCLES 2100000u

/* Cart offsets: the reset vector points at 0x2102, so cart[2] is code. */
#define MB_TEST_ENTRY_OFF 0x02u
#define MB_TEST_HANDLER_OFF 0x80u  /* cart address 0x2180 */
#define MB_TEST_VECTOR_ADDR 0x0100u
#define MB_TEST_HANDLER_ADDR 0x2180u

static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart[MB_TEST_CART_SIZE];

/*
 * Build a cart that executes HALT (0xAE) or SLP (0xAF) at the entry and then
 * idles. The handler at 0x2180 also idles, so an accepted interrupt resumes
 * the PTM without returning to the standby instruction.
 */
static void build_standby_cart(uint8_t sub_opcode)
{
    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    /* Reset vector: entry 0x2102. */
    bios[0] = 0x02u;
    bios[1] = 0x21u;
    /* Interrupt vector table entry at 0x0100 -> handler 0x2180. */
    bios[MB_TEST_VECTOR_ADDR] = (uint8_t)(MB_TEST_HANDLER_ADDR & 0xFFu);
    bios[MB_TEST_VECTOR_ADDR + 1u] =
        (uint8_t)((MB_TEST_HANDLER_ADDR >> 8) & 0xFFu);
    /*
     * The synthetic cart runs before any BIOS, so it must set its own stack
     * pointer (SP = 0x1F00) before the standby instruction; an exception frame
     * pushes to the stack, and the reset SP of 0 would fault on an unmapped
     * page. Then CE AE (HALT) or CE AF (SLP), then a two-byte self-jump.
     */
    cart[MB_TEST_ENTRY_OFF] = 0xCFu;      /* LD SP,#0x1F00 */
    cart[MB_TEST_ENTRY_OFF + 1u] = 0x6Eu;
    cart[MB_TEST_ENTRY_OFF + 2u] = 0x00u;
    cart[MB_TEST_ENTRY_OFF + 3u] = 0x1Fu;
    cart[MB_TEST_ENTRY_OFF + 4u] = 0xCEu;
    cart[MB_TEST_ENTRY_OFF + 5u] = sub_opcode;
    cart[MB_TEST_ENTRY_OFF + 6u] = 0xF1u; /* JRS */
    cart[MB_TEST_ENTRY_OFF + 7u] = 0xFFu; /* to itself */
    /* Handler: an idle self-jump. */
    cart[MB_TEST_HANDLER_OFF] = 0xF1u;
    cart[MB_TEST_HANDLER_OFF + 1u] = 0xFFu;
}

/*
 * Configure PTM_C for the 32.768 kHz crystal at PST 7 (256 Hz), a 16-bit
 * preset of 0xFFFF and a zero pivot, and run. The slow rate keeps the counter
 * far from underflow across the ~1.05 s test window, so a changed counter
 * proves the unit advanced and an unchanged counter proves it paused.
 */
static void config_slow_ptm_c(mb_machine *m)
{
    /* Enter 16-bit mode first so the preset writes load the counter. */
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT0_OSC_ADDR, MB_PTM_OSC1_EN);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_SCALE_ADDR, 0x0Fu);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_OSC_ADDR, MB_PTM_OSC_SEL_LO);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_CTRL_L_OFF,
                       MB_PTM_CTRL_MODE16);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_PRE_L_OFF, 0xFFu);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_PRE_H_OFF, 0xFFu);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_PVT_L_OFF, 0x00u);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_PVT_H_OFF, 0x00u);
    (void)mb_ptm_write(&m->ptm, MB_PTM_UNIT2_BLOCK + MB_PTM_CTRL_L_OFF,
                       (uint8_t)(MB_PTM_CTRL_MODE16 | MB_PTM_CTRL_PTRUN));
}

static uint16_t ptm_c_counter(const mb_machine *m)
{
    return (uint16_t)((uint16_t)m->ptm.unit[2].cnt_l |
                      ((uint16_t)m->ptm.unit[2].cnt_h << 8));
}

/* HALT advances both the RTC and the PTM. */
static int test_halt_advances_rtc_and_ptm(void)
{
    mb_machine m;

    build_standby_cart(0xAEu);
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, MB_BIOS_SIZE,
                                           cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);
    config_slow_ptm_c(&m);
    TEST_ASSERT_EQ(0xFFFFu, ptm_c_counter(&m));

    m.budget = MB_TEST_RUN_CYCLES;
    (void)mb_machine_run(&m);

    TEST_ASSERT_TRUE(m.cpu.halted);
    TEST_ASSERT_TRUE(!m.cpu.sleeping);
    TEST_ASSERT_TRUE(m.rtc.seconds >= 1u);
    TEST_ASSERT_TRUE(ptm_c_counter(&m) != 0xFFFFu);
    return 0;
}

/* SLP advances the RTC but pauses the PTM. */
static int test_slp_pauses_ptm_but_not_rtc(void)
{
    mb_machine m;

    build_standby_cart(0xAFu);
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, MB_BIOS_SIZE,
                                           cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);
    config_slow_ptm_c(&m);

    m.budget = MB_TEST_RUN_CYCLES;
    (void)mb_machine_run(&m);

    TEST_ASSERT_TRUE(m.cpu.halted);
    TEST_ASSERT_TRUE(m.cpu.sleeping);
    TEST_ASSERT_TRUE(m.rtc.seconds >= 1u);
    TEST_ASSERT_EQ(0xFFFFu, ptm_c_counter(&m));
    return 0;
}

/*
 * A pending interrupt clears sleeping and the PTM resumes. The first run
 * enters SLP; the injected request is accepted at the next boundary, the
 * handler idles, and the PTM advances while the RTC keeps counting.
 */
static int test_interrupt_clears_sleeping_and_resumes_ptm(void)
{
    mb_machine m;
    uint32_t after_slp;

    build_standby_cart(0xAFu);
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, MB_BIOS_SIZE,
                                           cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);
    config_slow_ptm_c(&m);

    m.budget = 300u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_TRUE(m.cpu.sleeping);
    TEST_ASSERT_EQ(0xFFFFu, ptm_c_counter(&m));
    after_slp = (uint32_t)m.cpu.cycles;

    mb_machine_inject_irq(&m, MB_TEST_VECTOR_ADDR, 1u);
    m.budget = (uint64_t)after_slp + 200000u;
    (void)mb_machine_run(&m);

    TEST_ASSERT_TRUE(!m.cpu.sleeping);
    TEST_ASSERT_TRUE(m.cpu.cycles > after_slp);
    TEST_ASSERT_TRUE(ptm_c_counter(&m) != 0xFFFFu);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_halt_advances_rtc_and_ptm();
    failures += test_slp_pauses_ptm_but_not_rtc();
    failures += test_interrupt_clears_sleeping_and_resumes_ptm();

    if (failures != 0) {
        fprintf(stderr, "FAIL: rtc halt suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: RTC advances through HALT and SLP, PTM pauses on SLP and "
           "resumes after an accepted interrupt\n");
    return 0;
}

TEST_MAIN(run_tests)
