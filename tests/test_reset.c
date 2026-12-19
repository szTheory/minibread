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
    TEST_ASSERT_TRUE(!m.marker_written);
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
    m.marker_written = true;
    m.bus.marker_written = true;
    m.bus.marker_value = 0x77u;

    mb_machine_reset(&m);

    TEST_ASSERT_EQ(0x00u, m.cpu.a);
    TEST_ASSERT_EQ(0x0000u, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, m.cpu.cb);
    TEST_ASSERT_TRUE(!m.marker_written);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    TEST_ASSERT_EQ(0x00u, m.bus.marker_value);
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

static int run_tests(void)
{
    int failures = 0;

    failures += test_fixture_sizes();
    failures += test_reset_state();
    failures += test_reset_vector_word();
    failures += test_reset_clears_previous_state();
    failures += test_reset_faults_when_vector_unreadable();

    if (failures != 0) {
        fprintf(stderr, "FAIL: reset suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: reset state, vector and fixture sizes\n");
    return 0;
}

TEST_MAIN(run_tests)
