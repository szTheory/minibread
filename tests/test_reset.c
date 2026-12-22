#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/machine.h"
#include "test.h"

/* Byte-for-byte mirrors of the tracked fixtures, compiled without file I/O. */
extern const size_t mb_fixture_bios_reset_witness_size;
extern const size_t mb_fixture_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern uint8_t mb_fixture_reset_witness[];

static void prepare(mb_machine *m)
{
    mb_machine_init(m, mb_fixture_bios_reset_witness,
                    mb_fixture_reset_witness);
    mb_machine_reset(m);
}

static int test_fixture_sizes(void)
{
    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, mb_fixture_bios_reset_witness_size);
    TEST_ASSERT_EQ((size_t)MB_CART_SIZE, mb_fixture_reset_witness_size);
    return 0;
}

static int test_reset_state(void)
{
    mb_machine m;

    prepare(&m);

    TEST_ASSERT_EQ(MB_BIOS_ENTRY, m.cpu.pc);
    TEST_ASSERT_EQ(0x01u, m.cpu.cb);
    TEST_ASSERT_EQ(0x01u, m.cpu.nb);
    TEST_ASSERT_EQ(0xC0u, m.cpu.sc);
    TEST_ASSERT_EQ(0x0000u, m.cpu.sp);
    TEST_ASSERT_EQ(0x00u, m.cpu.ep);
    TEST_ASSERT_EQ(0x00u, m.cpu.xp);
    TEST_ASSERT_EQ(0x00u, m.cpu.yp);
    TEST_ASSERT_EQ(0x00u, m.cpu.a);
    TEST_ASSERT_EQ(0x00u, m.cpu.b);
    TEST_ASSERT_EQ(0x00u, m.cpu.l);
    TEST_ASSERT_EQ(0x00u, m.cpu.h);
    TEST_ASSERT_EQ(0x0000u, m.cpu.ix);
    TEST_ASSERT_EQ(0x0000u, m.cpu.iy);
    TEST_ASSERT_EQ(0x00u, m.cpu.br);
    TEST_ASSERT_EQ(0x00u, m.cpu.cc);
    TEST_ASSERT_EQ(0u, m.cpu.cycles);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    return 0;
}

static int test_reset_vector_word(void)
{
    mb_machine m;
    uint8_t lo = 0u;
    uint8_t hi = 0u;
    uint16_t word;

    prepare(&m);

    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, MB_RESET_VECTOR_ADDR, &lo) ==
                     MB_BUS_OK);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, MB_RESET_VECTOR_ADDR + 1u, &hi) ==
                     MB_BUS_OK);
    word = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));

    /* PC is the little-endian word at 0x0000, not 0x0000 itself. */
    TEST_ASSERT_EQ(0x0010u, word);
    TEST_ASSERT_EQ(word, m.cpu.pc);
    TEST_ASSERT_EQ(MB_BIOS_ENTRY, m.cpu.pc);
    TEST_ASSERT_TRUE(m.cpu.pc != MB_RESET_VECTOR_ADDR);
    return 0;
}

static int test_reset_clears_previous_state(void)
{
    mb_machine m;

    prepare(&m);
    m.cpu.a = 0xAAu;
    m.cpu.sp = 0x1234u;
    m.cpu.cb = 0x05u;
    m.bus.marker_written = true;
    m.bus.marker_value = 0x77u;

    mb_machine_reset(&m);

    TEST_ASSERT_EQ(0x00u, m.cpu.a);
    TEST_ASSERT_EQ(0x0000u, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, m.cpu.cb);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    TEST_ASSERT_EQ(0x00u, m.bus.marker_value);
    return 0;
}

/*
 * Reset clears the PRC register window and the latched origin. A previous run
 * can leave a mode, map base, sprite base and scroll origin behind; a
 * reset-reuse consumer (the libretro adapter resets in place) must not inherit
 * them. The witness BIOS and cartridge never write PRC, so a reset-then-run
 * frame must still be blank with a zero register window.
 */
static int test_reset_clears_prc_window(void)
{
    mb_machine m;
    mb_stop_reason reason;
    uint32_t i;

    prepare(&m);

    /* Stale state a previous run could leave in the PRC window. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_MODE_ADDR, 0x3Bu));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_MAP_ADDR, 0x56u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_MAP_ADDR + 1u, 0x34u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_MAP_ADDR + 2u, 0x12u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_SPR_ADDR, 0x78u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_SCROLL_X_ADDR, 0x20u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_PRC_SCROLL_Y_ADDR, 0x10u));
    TEST_ASSERT_EQ(0x20u, mb_prc_origin_x(&m.prc));
    TEST_ASSERT_EQ(0x10u, mb_prc_origin_y(&m.prc));

    mb_machine_reset(&m);

    for (i = 0u; i < MB_PRC_REG_SIZE; i++) {
        TEST_ASSERT_EQ(0u, m.regs[(size_t)(MB_PRC_BASE - MB_REG_BASE) + i]);
    }
    TEST_ASSERT_EQ(0u, mb_prc_origin_x(&m.prc));
    TEST_ASSERT_EQ(0u, mb_prc_origin_y(&m.prc));

    /*
     * Run one declared frame through the witness path. The marker stop does
     * not apply to step_frame, so the frame tick runs and renders the empty
     * state. A stale mode or map base would show here.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    /*
     * PRC_RATE is the declared frame counter and advances at the frame tick;
     * every other stale register must still read zero.
     */
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_MODE_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_MAP_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 1u]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 2u]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_SPR_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_SPR_ADDR - MB_REG_BASE + 1u]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_SPR_ADDR - MB_REG_BASE + 2u]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_SCROLL_X_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0u, m.regs[MB_PRC_SCROLL_Y_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0u, mb_prc_origin_x(&m.prc));
    TEST_ASSERT_EQ(0u, mb_prc_origin_y(&m.prc));
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    return 0;
}

/* An unreadable reset vector is a fault, not a silent entry at address 0. */
static int test_reset_faults_when_vector_unreadable(void)
{
    mb_machine m;

    TEST_ASSERT_TRUE(!mb_machine_init(&m, NULL, mb_fixture_reset_witness));
    mb_machine_reset(&m);

    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_EQ(MB_RESET_VECTOR_ADDR, m.fault.address);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, mb_machine_run(&m));
    return 0;
}

/*
 * The authored BIOS jumps to the declared cartridge vector, and that vector
 * begins with the executable handoff. Changing MB_CART_VECTOR_ADDR without
 * updating the fixture now fails here instead of being a silent no-op.
 */
static int test_cartridge_vector(void)
{
    mb_machine m;
    uint8_t rr = 0u;
    uint8_t qq = 0u;
    uint8_t op[3] = { 0u, 0u, 0u };
    uint16_t qqrr;
    uint16_t target;

    prepare(&m);

    /* 0x0019: F3 rr qq (JRL); target = instr_pc + qqrr + 2. */
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, 0x0019u, &op[0]) == MB_BUS_OK);
    TEST_ASSERT_EQ(0xF3u, op[0]);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, 0x001Au, &rr) == MB_BUS_OK);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, 0x001Bu, &qq) == MB_BUS_OK);
    qqrr = (uint16_t)((uint16_t)rr | ((uint16_t)qq << 8));
    target = (uint16_t)(0x0019u + qqrr + 2u);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, target);

    /* The declared vector lies in the cartridge window and holds CE C4 00. */
    TEST_ASSERT_TRUE(MB_CART_VECTOR_ADDR >= MB_CART_BASE);
    TEST_ASSERT_TRUE(MB_CART_VECTOR_ADDR < MB_CART_BASE + MB_CART_SIZE);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, MB_CART_VECTOR_ADDR, &op[0]) ==
                     MB_BUS_OK);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, MB_CART_VECTOR_ADDR + 1u, &op[1]) ==
                     MB_BUS_OK);
    TEST_ASSERT_TRUE(mb_bus_read8(&m.bus, MB_CART_VECTOR_ADDR + 2u, &op[2]) ==
                     MB_BUS_OK);
    TEST_ASSERT_EQ(0xCEu, op[0]);
    TEST_ASSERT_EQ(0xC4u, op[1]);
    TEST_ASSERT_EQ(0x00u, op[2]);
    return 0;
}

/*
 * The authored machine still maps exactly the 256-byte cartridge window, so
 * 0x2200 remains unmapped and the strict preview policy stays in force.
 */
static int test_authored_cartridge_window(void)
{
    mb_machine m;
    uint8_t value = 0xABu;

    prepare(&m);
    TEST_ASSERT_TRUE(m.bus.cart_writes_fault);
    TEST_ASSERT_TRUE(!m.bus.open_bus_zero);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&m.bus, MB_CART_BASE + MB_CART_SIZE - 1u,
                                &value));
    TEST_ASSERT_EQ(0u, value);
    value = 0xABu;
    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_read8(&m.bus, 0x2200u, &value));
    TEST_ASSERT_EQ(0xABu, value);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_fixture_sizes();
    failures += test_reset_state();
    failures += test_reset_vector_word();
    failures += test_reset_clears_previous_state();
    failures += test_reset_clears_prc_window();
    failures += test_reset_faults_when_vector_unreadable();
    failures += test_cartridge_vector();
    failures += test_authored_cartridge_window();

    if (failures != 0) {
        fprintf(stderr, "FAIL: reset suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: reset state, vector and fixture sizes\n");
    return 0;
}

TEST_MAIN(run_tests)
