#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/cpu.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

/* Byte-for-byte mirrors of the tracked fixtures, compiled without file I/O. */
extern const size_t mb_fixture_bios_reset_witness_size;
extern const size_t mb_fixture_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern uint8_t mb_fixture_reset_witness[];

/* Build a reset machine backed by the in-memory fixture mirror. */
static void prepare(mb_machine *m)
{
    mb_machine_init(m, mb_fixture_bios_reset_witness,
                    mb_fixture_reset_witness);
    mb_machine_reset(m);
}

/* Copy code bytes into the writable RAM window at addr. */
static void poke(mb_machine *m, uint16_t addr, const uint8_t *bytes,
                 size_t len)
{
    size_t offset = (size_t)((uint32_t)addr - MB_RAM_BASE);
    memcpy(&m->ram[offset], bytes, len);
}

static uint8_t peek(const mb_machine *m, uint16_t addr)
{
    size_t offset = (size_t)((uint32_t)addr - MB_RAM_BASE);
    return m->ram[offset];
}

static mb_stop_reason step_one(mb_machine *m, mb_fault *fault,
                               uint32_t *cost)
{
    memset(fault, 0, sizeof(*fault));
    m->instr_pc = m->cpu.pc;
    return mb_cpu_step(&m->cpu, &m->bus, fault, cost);
}

static int test_ld_sp_immediate(void)
{
    static const uint8_t code[] = { 0xCFu, 0x6Eu, 0x00u, 0x20u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, sizeof(code));
    m.cpu.pc = 0x1000u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x2000u, m.cpu.sp);
    TEST_ASSERT_EQ(0x1004u, m.cpu.pc);
    return 0;
}

static int test_cars_ret_round_trip(void)
{
    /* F0 02 branches to 0x1003; the return address is 0x1002. */
    static const uint8_t code[] = { 0xF0u, 0x02u, 0x00u, 0xF8u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, sizeof(code));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;

    /* CARS pushes CB, PC(H), PC(L) and branches to instruction + rr + 1. */
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x1003u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);
    TEST_ASSERT_EQ(0x1FEDu, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x10u, peek(&m, 0x1FEEu));
    TEST_ASSERT_EQ(0x02u, peek(&m, 0x1FEDu));

    /* RET pops PC(L), PC(H), CB and restores both bank registers. */
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x1002u, m.cpu.pc);
    TEST_ASSERT_EQ(0x01u, m.cpu.cb);
    TEST_ASSERT_EQ(0x01u, m.cpu.nb);
    TEST_ASSERT_EQ(0x1FF0u, m.cpu.sp);
    return 0;
}

static int test_jrl_target(void)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    /* Fixture cartridge: F3 C9 00 at 0x2105 is JRL 0x21D0. */
    m.cpu.pc = 0x2105u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x21D0u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);
    return 0;
}

static int test_cars_target_and_return_address(void)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    /* Fixture cartridge: F0 0F at 0x21D0 is CARS 0x21E0. */
    m.cpu.pc = 0x21D0u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x21E0u, m.cpu.pc);
    TEST_ASSERT_EQ(0x1FEDu, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x21u, peek(&m, 0x1FEEu));
    TEST_ASSERT_EQ(0xD2u, peek(&m, 0x1FEDu));
    return 0;
}

static int test_jrs_target_and_self_loop(void)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    /* Fixture cartridge: E7 05 at 0x21E6 is JRS NZ,0x21EC; Z=0 takes it. */
    m.cpu.pc = 0x21E6u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x21ECu, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);

    /* Fixture cartridge: F1 FF at 0x21D8 is an unconditional self-loop. */
    prepare(&m);
    m.cpu.pc = 0x21D8u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x21D8u, m.cpu.pc);
    return 0;
}

static int test_ld_br_ll_marker(void)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    /* Fixture cartridge: 78 FF at 0x21D6 is LD [BR:0xFF],A. */
    m.cpu.pc = 0x21D6u;
    m.cpu.a = 0x5Au;
    m.cpu.br = 0x21u;
    m.cpu.ep = 0x00u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_TRUE(m.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, m.bus.marker_addr);
    TEST_ASSERT_EQ(0x5Au, m.bus.marker_value);
    return 0;
}

static int test_witness_contract(void)
{
    mb_machine m;
    mb_stop_reason reason;

    prepare(&m);
    reason = mb_machine_run(&m);

    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, reason);
    TEST_ASSERT_TRUE(m.marker_written);
    TEST_ASSERT_EQ(44u, m.cpu.cycles);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);
    TEST_ASSERT_EQ(0x21D6u, m.fault.instr_pc);
    return 0;
}

static int test_unsupported_opcode(void)
{
    static const uint8_t code[] = { 0xFEu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, sizeof(code));
    m.cpu.pc = 0x1000u;

    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1000u, fault.instr_pc);
    TEST_ASSERT_EQ(1u, fault.opcode_len);
    TEST_ASSERT_EQ(0xFEu, fault.opcode[0]);
    TEST_ASSERT_EQ(0u, cost);
    return 0;
}

static int test_illegal_fetch(void)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    m.cpu.pc = 0x5000u;

    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, step_one(&m, &fault, &cost));
    TEST_ASSERT_TRUE(fault.has_address);
    TEST_ASSERT_EQ(0x5000u, fault.address);
    TEST_ASSERT_EQ(0x5000u, fault.instr_pc);
    return 0;
}

static int test_illegal_data_access(void)
{
    static const uint8_t code[] = { 0x78u, 0xFFu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, sizeof(code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x11u;
    m.cpu.br = 0x21u;
    m.cpu.ep = 0x01u; /* page 1 composes to 0x121FF, which is unmapped */

    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, step_one(&m, &fault, &cost));
    TEST_ASSERT_TRUE(fault.has_address);
    TEST_ASSERT_EQ(0x121FFu, fault.address);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_ld_sp_immediate();
    failures += test_cars_ret_round_trip();
    failures += test_jrl_target();
    failures += test_cars_target_and_return_address();
    failures += test_jrs_target_and_self_loop();
    failures += test_ld_br_ll_marker();
    failures += test_witness_contract();
    failures += test_unsupported_opcode();
    failures += test_illegal_fetch();
    failures += test_illegal_data_access();

    if (failures != 0) {
        fprintf(stderr, "FAIL: cpu suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: cpu reset witness, branches, stack, banks and faults\n");
    return 0;
}

TEST_MAIN(run_tests)
