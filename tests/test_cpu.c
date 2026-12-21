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
    /* F0 02 branches to 0x1003 (top 0x1000 + 1 + 2); RET returns. */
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

    /* CARS pushes CB, PC(H), PC(L) and branches to top + 1 + rr. */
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
    /* Fixture cartridge: F3 C9 00 at 0x2105 is JRL 0x21D0 (top + 2 + C9). */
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
    /* Fixture cartridge: F0 0F at 0x21D0 is CARS 0x21E0 (top + 1 + 0x0F). */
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
    TEST_ASSERT_TRUE(m.bus.marker_written);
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
    /* The undefined cell is an instruction fetch at the instruction PC. */
    TEST_ASSERT_TRUE(fault.has_address);
    TEST_ASSERT_TRUE(fault.is_fetch);
    TEST_ASSERT_EQ(0x1000u, fault.address);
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
    /* The full instruction is recorded: LD [BR:ll],A is 78 FF here. */
    TEST_ASSERT_EQ(2u, fault.opcode_len);
    TEST_ASSERT_EQ(0x78u, fault.opcode[0]);
    TEST_ASSERT_EQ(0xFFu, fault.opcode[1]);

    /* A CE-prefixed store records both fetched opcode bytes. */
    {
        static const uint8_t code_ce[] = { 0xCEu, 0x44u, 0xFEu };
        prepare(&m);
        poke(&m, 0x1000u, code_ce, sizeof(code_ce));
        m.cpu.pc = 0x1000u;
        m.cpu.a = 0x11u;
        m.cpu.ix = 0x1000u;
        m.cpu.xp = 0x01u; /* page 1 composes to 0x10FFE, which is unmapped */
        TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, step_one(&m, &fault, &cost));
        TEST_ASSERT_EQ(3u, fault.opcode_len);
        TEST_ASSERT_EQ(0xCEu, fault.opcode[0]);
        TEST_ASSERT_EQ(0x44u, fault.opcode[1]);
        TEST_ASSERT_EQ(0xFEu, fault.opcode[2]);
    }
    return 0;
}

/*
 * Documented broad-subset opcode/cycle cases. Each entry is the machine
 * code, its length and its Epson-manual bus-cycle cost; the same entries
 * appear in the table at the top of src/cpu.c.
 */
typedef struct {
    const char *name;
    uint8_t bytes[4];
    uint8_t len;
    uint32_t cost;
} opcode_case;

static const opcode_case opcode_cases[] = {
    /* 8-bit register-direct transfers (section 4.3.3, p.42). */
    { "LD A,A", { 0x40u }, 1u, 1u },
    { "LD A,B", { 0x41u }, 1u, 1u },
    { "LD A,L", { 0x42u }, 1u, 1u },
    { "LD A,H", { 0x43u }, 1u, 1u },
    { "LD B,A", { 0x48u }, 1u, 1u },
    { "LD B,B", { 0x49u }, 1u, 1u },
    { "LD B,L", { 0x4Au }, 1u, 1u },
    { "LD B,H", { 0x4Bu }, 1u, 1u },
    { "LD L,A", { 0x50u }, 1u, 1u },
    { "LD L,B", { 0x51u }, 1u, 1u },
    { "LD L,L", { 0x52u }, 1u, 1u },
    { "LD L,H", { 0x53u }, 1u, 1u },
    { "LD H,A", { 0x58u }, 1u, 1u },
    { "LD H,B", { 0x59u }, 1u, 1u },
    { "LD H,L", { 0x5Au }, 1u, 1u },
    { "LD H,H", { 0x5Bu }, 1u, 1u },
    /* 8-bit immediate loads (section 4.3.3, pp.42-43). */
    { "LD A,#nn", { 0xB0u, 0x11u }, 2u, 2u },
    { "LD B,#nn", { 0xB1u, 0x22u }, 2u, 2u },
    { "LD L,#nn", { 0xB2u, 0x33u }, 2u, 2u },
    { "LD H,#nn", { 0xB3u, 0x44u }, 2u, 2u },
    /* 8-bit absolute addressing (section 4.1.6, p.37). */
    { "LD A,[BR:ll]", { 0x44u, 0x00u }, 2u, 3u },
    { "LD [BR:ll],A", { 0x78u, 0x00u }, 2u, 3u },
    /* Register indirect addressing (section 4.1.3, p.36). */
    { "LD A,[HL]", { 0x45u }, 1u, 2u },
    { "LD [HL],A", { 0x68u }, 1u, 2u },
    { "LD A,[IX]", { 0x46u }, 1u, 2u },
    { "LD [IX],A", { 0x60u }, 1u, 2u },
    { "LD A,[IY]", { 0x47u }, 1u, 2u },
    { "LD [IY],A", { 0x70u }, 1u, 2u },
    /* Register indirect with displacement (section 4.1.4, p.36). */
    { "LD A,[IX+dd]", { 0xCEu, 0x40u, 0x00u }, 3u, 4u },
    { "LD A,[IY+dd]", { 0xCEu, 0x41u, 0x00u }, 3u, 4u },
    { "LD [IX+dd],A", { 0xCEu, 0x44u, 0x00u }, 3u, 4u },
    { "LD [IY+dd],A", { 0xCEu, 0x45u, 0x00u }, 3u, 4u },
    /* 16-bit immediate loads (section 4.3.3, pp.45-46). */
    { "LD BA,#mmnn", { 0xC4u, 0x34u, 0x12u }, 3u, 3u },
    { "LD HL,#mmnn", { 0xC5u, 0x78u, 0x56u }, 3u, 3u },
    { "LD IX,#mmnn", { 0xC6u, 0x00u, 0x30u }, 3u, 3u },
    { "LD IY,#mmnn", { 0xC7u, 0xFFu, 0x3Fu }, 3u, 3u },
    /* CF 6E is the only implemented CF form (stack pointer). */
    { "LD SP,#mmnn", { 0xCFu, 0x6Eu, 0x34u, 0x12u }, 4u, 4u },
    /* Page and bank loads (section 4.3.3, pp.43-44). */
    { "LD BR,#nn", { 0xB4u, 0x21u }, 2u, 2u },
    { "LD NB,#nn", { 0xCEu, 0xC4u, 0x03u }, 3u, 4u },
    { "LD EP,#nn", { 0xCEu, 0xC5u, 0x01u }, 3u, 3u },
    { "LD XP,#nn", { 0xCEu, 0xC6u, 0x02u }, 3u, 3u },
    { "LD YP,#nn", { 0xCEu, 0xC7u, 0x03u }, 3u, 3u },
    /* Stack control (section 4.3.3, p.54). */
    { "PUSH BA", { 0xA0u }, 1u, 4u },
    { "PUSH HL", { 0xA1u }, 1u, 4u },
    { "PUSH IX", { 0xA2u }, 1u, 4u },
    { "PUSH IY", { 0xA3u }, 1u, 4u },
    { "POP BA", { 0xA8u }, 1u, 3u },
    { "POP HL", { 0xA9u }, 1u, 3u },
    { "POP IX", { 0xAAu }, 1u, 3u },
    { "POP IY", { 0xABu }, 1u, 3u },
    { "CARS rr", { 0xF0u, 0x00u }, 2u, 5u },
    { "RET", { 0xF8u }, 1u, 4u },
    /* 8-bit arithmetic and logic (section 4.3.3, pp.47-50). */
    { "ADD A,A", { 0x00u }, 1u, 2u },
    { "ADD A,B", { 0x01u }, 1u, 2u },
    { "ADD A,#nn", { 0x02u, 0x00u }, 2u, 2u },
    { "ADC A,A", { 0x08u }, 1u, 2u },
    { "ADC A,B", { 0x09u }, 1u, 2u },
    { "ADC A,#nn", { 0x0Au, 0x00u }, 2u, 2u },
    { "SUB A,A", { 0x10u }, 1u, 2u },
    { "SUB A,B", { 0x11u }, 1u, 2u },
    { "SUB A,#nn", { 0x12u, 0x00u }, 2u, 2u },
    { "SBC A,A", { 0x18u }, 1u, 2u },
    { "SBC A,B", { 0x19u }, 1u, 2u },
    { "SBC A,#nn", { 0x1Au, 0x00u }, 2u, 2u },
    { "AND A,A", { 0x20u }, 1u, 2u },
    { "AND A,B", { 0x21u }, 1u, 2u },
    { "AND A,#nn", { 0x22u, 0x00u }, 2u, 2u },
    { "OR A,A", { 0x28u }, 1u, 2u },
    { "OR A,B", { 0x29u }, 1u, 2u },
    { "OR A,#nn", { 0x2Au, 0x00u }, 2u, 2u },
    { "CP A,A", { 0x30u }, 1u, 2u },
    { "CP A,B", { 0x31u }, 1u, 2u },
    { "CP A,#nn", { 0x32u, 0x00u }, 2u, 2u },
    { "XOR A,A", { 0x38u }, 1u, 2u },
    { "XOR A,B", { 0x39u }, 1u, 2u },
    { "XOR A,#nn", { 0x3Au, 0x00u }, 2u, 2u },
    /* Increment and decrement (section 4.3.3, p.50). */
    { "INC A", { 0x80u }, 1u, 2u },
    { "INC B", { 0x81u }, 1u, 2u },
    { "INC L", { 0x82u }, 1u, 2u },
    { "INC H", { 0x83u }, 1u, 2u },
    { "DEC A", { 0x88u }, 1u, 2u },
    { "DEC B", { 0x89u }, 1u, 2u },
    { "DEC L", { 0x8Au }, 1u, 2u },
    { "DEC H", { 0x8Bu }, 1u, 2u },
    /* Branch instructions and NOP (section 4.3.3, pp.55-57, 159). */
    { "NOP", { 0xFFu }, 1u, 2u },
    { "JRS rr", { 0xF1u, 0x00u }, 2u, 2u },
    { "JRS C,rr", { 0xE4u, 0x00u }, 2u, 2u },
    { "JRS NC,rr", { 0xE5u, 0x00u }, 2u, 2u },
    { "JRS Z,rr", { 0xE6u, 0x00u }, 2u, 2u },
    { "JRS NZ,rr", { 0xE7u, 0x00u }, 2u, 2u },
    { "JRL qqrr", { 0xF3u, 0x00u, 0x00u }, 3u, 3u },
    { "JRL C,qqrr", { 0xECu, 0x00u, 0x00u }, 3u, 3u },
    { "JRL NC,qqrr", { 0xEDu, 0x00u, 0x00u }, 3u, 3u },
    { "JRL Z,qqrr", { 0xEEu, 0x00u, 0x00u }, 3u, 3u },
    { "JRL NZ,qqrr", { 0xEFu, 0x00u, 0x00u }, 3u, 3u }
};

static int check_opcode_case(const opcode_case *c)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x11u;
    m.cpu.b = 0x22u;
    m.cpu.l = 0x00u;
    m.cpu.h = 0x10u;
    m.cpu.ix = 0x1000u;
    m.cpu.iy = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.br = 0x10u;
    m.cpu.ep = 0x00u;
    m.cpu.xp = 0x00u;
    m.cpu.yp = 0x00u;
    m.cpu.sc = 0x00u;
    poke(&m, 0x1000u, c->bytes, (size_t)c->len);

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(c->cost, cost);
    return 0;
}

static int test_opcode_table(void)
{
    size_t i;

    for (i = 0u; i < sizeof(opcode_cases) / sizeof(opcode_cases[0]); i++) {
        const opcode_case *c = &opcode_cases[i];
        if (check_opcode_case(c) != 0) {
            fprintf(stderr, "FAIL: opcode case %s\n", c->name);
            return 1;
        }
    }
    return 0;
}

static int test_ld_r_r(void)
{
    static const uint8_t code_a[] = { 0x41u }; /* LD A,B */
    static const uint8_t code_b[] = { 0x4Bu }; /* LD B,H */
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code_a, sizeof(code_a));
    m.cpu.pc = 0x1000u;
    m.cpu.b = 0x7Eu;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(1u, cost);
    TEST_ASSERT_EQ(0x7Eu, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1000u, code_b, sizeof(code_b));
    m.cpu.pc = 0x1000u;
    m.cpu.h = 0x9Au;
    m.cpu.b = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x9Au, m.cpu.b);
    return 0;
}

static int test_ld_16bit_immediates(void)
{
    static const uint8_t code_ba[] = { 0xC4u, 0x34u, 0x12u };
    static const uint8_t code_hl[] = { 0xC5u, 0x78u, 0x56u };
    static const uint8_t code_ix[] = { 0xC6u, 0x00u, 0x30u };
    static const uint8_t code_iy[] = { 0xC7u, 0xFFu, 0x3Fu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code_ba, sizeof(code_ba));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x34u, m.cpu.a);
    TEST_ASSERT_EQ(0x12u, m.cpu.b);

    prepare(&m);
    poke(&m, 0x1000u, code_hl, sizeof(code_hl));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x78u, m.cpu.l);
    TEST_ASSERT_EQ(0x56u, m.cpu.h);

    prepare(&m);
    poke(&m, 0x1000u, code_ix, sizeof(code_ix));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x3000u, m.cpu.ix);

    prepare(&m);
    poke(&m, 0x1000u, code_iy, sizeof(code_iy));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x3FFFu, m.cpu.iy);
    return 0;
}

static int test_page_bank_loads(void)
{
    static const uint8_t code_br[] = { 0xB4u, 0x21u };
    static const uint8_t code_nb[] = { 0xCEu, 0xC4u, 0x03u };
    static const uint8_t code_ep[] = { 0xCEu, 0xC5u, 0x01u };
    static const uint8_t code_xp[] = { 0xCEu, 0xC6u, 0x02u };
    static const uint8_t code_yp[] = { 0xCEu, 0xC7u, 0x03u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code_br, sizeof(code_br));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x21u, m.cpu.br);

    prepare(&m);
    poke(&m, 0x1000u, code_nb, sizeof(code_nb));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x03u, m.cpu.nb);

    prepare(&m);
    poke(&m, 0x1000u, code_ep, sizeof(code_ep));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x01u, m.cpu.ep);

    prepare(&m);
    poke(&m, 0x1000u, code_xp, sizeof(code_xp));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x02u, m.cpu.xp);

    prepare(&m);
    poke(&m, 0x1000u, code_yp, sizeof(code_yp));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x03u, m.cpu.yp);
    return 0;
}

static int test_register_indirect_memory(void)
{
    static const uint8_t code_ld_hl[] = { 0x45u };
    static const uint8_t code_st_hl[] = { 0x68u };
    static const uint8_t code_ld_ix[] = { 0x46u };
    static const uint8_t code_st_ix[] = { 0x60u };
    static const uint8_t code_ld_iy[] = { 0x47u };
    static const uint8_t code_st_iy[] = { 0x70u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    m.ram[0x0000u] = 0x5Au; /* 0x1000 */
    poke(&m, 0x1010u, code_ld_hl, sizeof(code_ld_hl));
    m.cpu.pc = 0x1010u;
    m.cpu.h = 0x10u;
    m.cpu.l = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x5Au, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1010u, code_st_hl, sizeof(code_st_hl));
    m.cpu.pc = 0x1010u;
    m.cpu.h = 0x10u;
    m.cpu.l = 0x00u;
    m.cpu.a = 0x3Cu;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x3Cu, peek(&m, 0x1000u));

    prepare(&m);
    m.ram[0x0000u] = 0x5Au;
    poke(&m, 0x1010u, code_ld_ix, sizeof(code_ld_ix));
    m.cpu.pc = 0x1010u;
    m.cpu.ix = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x5Au, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1010u, code_st_ix, sizeof(code_st_ix));
    m.cpu.pc = 0x1010u;
    m.cpu.ix = 0x1000u;
    m.cpu.a = 0x3Cu;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x3Cu, peek(&m, 0x1000u));

    prepare(&m);
    m.ram[0x0000u] = 0x5Au;
    poke(&m, 0x1010u, code_ld_iy, sizeof(code_ld_iy));
    m.cpu.pc = 0x1010u;
    m.cpu.iy = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x5Au, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1010u, code_st_iy, sizeof(code_st_iy));
    m.cpu.pc = 0x1010u;
    m.cpu.iy = 0x1000u;
    m.cpu.a = 0x3Cu;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x3Cu, peek(&m, 0x1000u));
    return 0;
}

static int test_indexed_displacement(void)
{
    static const uint8_t code_ld_ix[] = { 0xCEu, 0x40u, 0xFEu }; /* -2 */
    static const uint8_t code_st_ix[] = { 0xCEu, 0x44u, 0x02u };
    static const uint8_t code_ld_iy[] = { 0xCEu, 0x41u, 0x01u };
    static const uint8_t code_st_iy[] = { 0xCEu, 0x45u, 0x03u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    m.ram[0x0000u] = 0x77u; /* 0x1000 */
    poke(&m, 0x1010u, code_ld_ix, sizeof(code_ld_ix));
    m.cpu.pc = 0x1010u;
    m.cpu.ix = 0x1002u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x77u, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1010u, code_st_ix, sizeof(code_st_ix));
    m.cpu.pc = 0x1010u;
    m.cpu.ix = 0x1000u;
    m.cpu.a = 0x66u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x66u, peek(&m, 0x1002u));

    prepare(&m);
    m.ram[0x0001u] = 0x88u; /* 0x1001 */
    poke(&m, 0x1010u, code_ld_iy, sizeof(code_ld_iy));
    m.cpu.pc = 0x1010u;
    m.cpu.iy = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x88u, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1010u, code_st_iy, sizeof(code_st_iy));
    m.cpu.pc = 0x1010u;
    m.cpu.iy = 0x1000u;
    m.cpu.a = 0x99u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x99u, peek(&m, 0x1003u));
    return 0;
}

static int test_push_pop_order(void)
{
    static const uint8_t code_ba[] = { 0xA0u, 0xA8u };
    static const uint8_t code_hl[] = { 0xA1u, 0xA9u };
    static const uint8_t code_ix[] = { 0xA2u, 0xAAu };
    static const uint8_t code_iy[] = { 0xA3u, 0xABu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code_ba, sizeof(code_ba));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.a = 0x12u;
    m.cpu.b = 0x34u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x1FEEu, m.cpu.sp);
    TEST_ASSERT_EQ(0x34u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x12u, peek(&m, 0x1FEEu));
    m.cpu.a = 0x00u;
    m.cpu.b = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x12u, m.cpu.a);
    TEST_ASSERT_EQ(0x34u, m.cpu.b);
    TEST_ASSERT_EQ(0x1FF0u, m.cpu.sp);

    prepare(&m);
    poke(&m, 0x1000u, code_hl, sizeof(code_hl));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.l = 0x56u;
    m.cpu.h = 0x78u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x78u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x56u, peek(&m, 0x1FEEu));
    m.cpu.l = 0x00u;
    m.cpu.h = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x56u, m.cpu.l);
    TEST_ASSERT_EQ(0x78u, m.cpu.h);

    prepare(&m);
    poke(&m, 0x1000u, code_ix, sizeof(code_ix));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.ix = 0x1234u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x12u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x34u, peek(&m, 0x1FEEu));
    m.cpu.ix = 0x0000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1234u, m.cpu.ix);

    prepare(&m);
    poke(&m, 0x1000u, code_iy, sizeof(code_iy));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.iy = 0x5678u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x56u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x78u, peek(&m, 0x1FEEu));
    m.cpu.iy = 0x0000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x5678u, m.cpu.iy);
    return 0;
}

static int test_branch_bank_updates(void)
{
    static const uint8_t code_jrs[] = { 0xF1u, 0x00u };
    static const uint8_t code_jnz[] = { 0xE7u, 0x00u };
    static const uint8_t code_jrl_nz[] = { 0xEFu, 0x00u, 0x00u };
    static const uint8_t code_jrl_c[] = { 0xECu, 0x00u, 0x00u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* A taken unconditional branch copies NB into CB. */
    prepare(&m);
    poke(&m, 0x1000u, code_jrs, sizeof(code_jrs));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1001u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);

    /* A not-taken conditional branch copies CB into NB. */
    prepare(&m);
    poke(&m, 0x1000u, code_jnz, sizeof(code_jnz));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    m.cpu.sc = MB_SC_FLAG_Z;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1002u, m.cpu.pc);
    TEST_ASSERT_EQ(0x01u, m.cpu.nb);
    TEST_ASSERT_EQ(0x01u, m.cpu.cb);

    /* A taken conditional branch copies NB into CB. */
    prepare(&m);
    poke(&m, 0x1000u, code_jnz, sizeof(code_jnz));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1001u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);

    /* A not-taken long conditional branch also copies CB into NB. */
    prepare(&m);
    poke(&m, 0x1000u, code_jrl_nz, sizeof(code_jrl_nz));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    m.cpu.sc = MB_SC_FLAG_Z;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1003u, m.cpu.pc);
    TEST_ASSERT_EQ(0x01u, m.cpu.nb);

    /* A taken long conditional branch uses top + 2 + qqrr. */
    prepare(&m);
    poke(&m, 0x1000u, code_jrl_c, sizeof(code_jrl_c));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    m.cpu.sc = MB_SC_FLAG_C;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1002u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);
    return 0;
}

static int check_alu(const uint8_t *code, size_t len, uint8_t a0, uint8_t b0,
                     uint8_t sc0, uint8_t expect_a, uint8_t expect_flags)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, len);
    m.cpu.pc = 0x1000u;
    m.cpu.a = a0;
    m.cpu.b = b0;
    m.cpu.sc = sc0;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(expect_a, m.cpu.a);
    TEST_ASSERT_EQ(expect_flags,
                   (uint8_t)(m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                         MB_SC_FLAG_V | MB_SC_FLAG_N)));
    return 0;
}

static int test_alu_flags(void)
{
    static const uint8_t add_b[] = { 0x01u };
    static const uint8_t add_imm[] = { 0x02u, 0x01u };
    static const uint8_t adc_imm[] = { 0x0Au, 0x00u };
    static const uint8_t sub_b[] = { 0x11u };
    static const uint8_t sbc_imm[] = { 0x1Au, 0x00u };
    static const uint8_t and_imm[] = { 0x22u, 0x0Fu };
    static const uint8_t or_imm[] = { 0x2Au, 0x80u };
    static const uint8_t xor_a[] = { 0x38u };
    static const uint8_t cp_imm[] = { 0x32u, 0x10u };
    static const uint8_t inc_a[] = { 0x80u };
    static const uint8_t dec_a[] = { 0x88u };

    /* ADD A,B: 0x50 + 0x30 = 0x80, N and V set, Z and C clear. */
    if (check_alu(add_b, sizeof(add_b), 0x50u, 0x30u, 0x00u, 0x80u,
                  MB_SC_FLAG_N | MB_SC_FLAG_V) != 0) {
        fprintf(stderr, "FAIL: ALU case ADD A,B\n");
        return 1;
    }
    /* ADD A,#1: 0xFF + 1 wraps to 0 with Z and C set. */
    if (check_alu(add_imm, sizeof(add_imm), 0xFFu, 0x00u, 0x00u, 0x00u,
                  MB_SC_FLAG_Z | MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: ALU case ADD A,#nn\n");
        return 1;
    }
    /* ADC A,#0 with carry in: 0xFF + 0 + 1 wraps with Z and C set. */
    if (check_alu(adc_imm, sizeof(adc_imm), 0xFFu, 0x00u, MB_SC_FLAG_C, 0x00u,
                  MB_SC_FLAG_Z | MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: ALU case ADC A,#nn\n");
        return 1;
    }
    /* SUB A,B: 0x10 - 0x20 borrows; C and N set, Z and V clear. */
    if (check_alu(sub_b, sizeof(sub_b), 0x10u, 0x20u, 0x00u, 0xF0u,
                  MB_SC_FLAG_C | MB_SC_FLAG_N) != 0) {
        fprintf(stderr, "FAIL: ALU case SUB A,B\n");
        return 1;
    }
    /* SBC A,#0 with borrow: 0x00 - 0 - 1 = 0xFF; C and N set. */
    if (check_alu(sbc_imm, sizeof(sbc_imm), 0x00u, 0x00u, MB_SC_FLAG_C, 0xFFu,
                  MB_SC_FLAG_C | MB_SC_FLAG_N) != 0) {
        fprintf(stderr, "FAIL: ALU case SBC A,#nn\n");
        return 1;
    }
    /* AND affects only Z and N; the incoming carry is preserved. */
    if (check_alu(and_imm, sizeof(and_imm), 0xF3u, 0x00u, MB_SC_FLAG_C, 0x03u,
                  MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: ALU case AND A,#nn\n");
        return 1;
    }
    /* OR sets N for a negative result. */
    if (check_alu(or_imm, sizeof(or_imm), 0x01u, 0x00u, 0x00u, 0x81u,
                  MB_SC_FLAG_N) != 0) {
        fprintf(stderr, "FAIL: ALU case OR A,#nn\n");
        return 1;
    }
    /* XOR A,A clears A and sets Z. */
    if (check_alu(xor_a, sizeof(xor_a), 0x55u, 0x00u, 0x00u, 0x00u,
                  MB_SC_FLAG_Z) != 0) {
        fprintf(stderr, "FAIL: ALU case XOR A,A\n");
        return 1;
    }
    /* CP leaves A unchanged and sets Z for equal operands. */
    if (check_alu(cp_imm, sizeof(cp_imm), 0x10u, 0x00u, 0x00u, 0x10u,
                  MB_SC_FLAG_Z) != 0) {
        fprintf(stderr, "FAIL: ALU case CP A,#nn\n");
        return 1;
    }
    /* INC affects only Z; the incoming carry is preserved. */
    if (check_alu(inc_a, sizeof(inc_a), 0xFFu, 0x00u, MB_SC_FLAG_C, 0x00u,
                  MB_SC_FLAG_Z | MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: ALU case INC A\n");
        return 1;
    }
    /* DEC affects only Z; the incoming carry is preserved. */
    if (check_alu(dec_a, sizeof(dec_a), 0x01u, 0x00u, MB_SC_FLAG_C, 0x00u,
                  MB_SC_FLAG_Z | MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: ALU case DEC A\n");
        return 1;
    }
    return 0;
}

/*
 * Hand-computed KAT cases for the D0-DF memory-immediate family, so the
 * independent reference model is not the only oracle. The data address is
 * EP:BR:ll = 0x001100, inside the writable RAM window.
 */
static int test_d0_df_family(void)
{
    static const uint8_t and_code[] = { 0xD8u, 0x00u, 0x0Fu };
    static const uint8_t and_zero_code[] = { 0xD8u, 0x00u, 0x00u };
    static const uint8_t or_code[] = { 0xD9u, 0x00u, 0x80u };
    static const uint8_t xor_code[] = { 0xDAu, 0x00u, 0xFFu };
    static const uint8_t ld_code[] = { 0xDDu, 0x00u, 0x5Au };
    static const uint8_t undefined_code[] = { 0x7Cu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* AND [BR:ll],#0x0F: 0xF3 & 0x0F = 0x03, Z and N clear. */
    prepare(&m);
    poke(&m, 0x1000u, and_code, sizeof(and_code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0xF3u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.br = 0x11u;
    m.cpu.ep = 0x00u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x1003u, m.cpu.pc);
    TEST_ASSERT_EQ(0x03u, peek(&m, 0x1100u));
    TEST_ASSERT_EQ(0x00u, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_N));

    /* AND with a zero immediate sets Z and clears N. */
    prepare(&m);
    poke(&m, 0x1000u, and_zero_code, sizeof(and_zero_code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0xF3u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.br = 0x11u;
    m.cpu.ep = 0x00u;
    m.cpu.sc = MB_SC_FLAG_N;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x00u, peek(&m, 0x1100u));
    TEST_ASSERT_EQ(MB_SC_FLAG_Z, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_N));

    /* OR [BR:ll],#0x80: 0x10 | 0x80 = 0x90, N set. */
    prepare(&m);
    poke(&m, 0x1000u, or_code, sizeof(or_code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0x10u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.br = 0x11u;
    m.cpu.ep = 0x00u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x90u, peek(&m, 0x1100u));
    TEST_ASSERT_EQ(MB_SC_FLAG_N, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_N));

    /* XOR [BR:ll],#0xFF: 0x55 ^ 0xFF = 0xAA, N set. */
    prepare(&m);
    poke(&m, 0x1000u, xor_code, sizeof(xor_code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0x55u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.br = 0x11u;
    m.cpu.ep = 0x00u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0xAAu, peek(&m, 0x1100u));
    TEST_ASSERT_EQ(MB_SC_FLAG_N, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_N));

    /* LD [BR:ll],#nn stores the immediate. */
    prepare(&m);
    poke(&m, 0x1000u, ld_code, sizeof(ld_code));
    m.cpu.pc = 0x1000u;
    m.cpu.br = 0x11u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x1003u, m.cpu.pc);
    TEST_ASSERT_EQ(0x5Au, peek(&m, 0x1100u));

    /* 0x7C is an undefined first-byte cell: fault with the fetched byte. */
    prepare(&m);
    poke(&m, 0x1000u, undefined_code, sizeof(undefined_code));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0u, cost);
    TEST_ASSERT_EQ(1u, fault.opcode_len);
    TEST_ASSERT_EQ(0x7Cu, fault.opcode[0]);
    return 0;
}

static int test_nop(void)
{
    static const uint8_t code[] = { 0xFFu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, sizeof(code));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1001u, m.cpu.pc);
    return 0;
}

/*
 * Undefined cells fault with the full context in every prefix space. 0x7C
 * and 0xFE are the manual's two undefined first-byte cells; CE 64 and CF 10
 * are undefined subtable cells.
 */
static int test_unimplemented_opcodes_fault(void)
{
    static const uint8_t code_7c[] = { 0x7Cu };
    static const uint8_t code_fe[] = { 0xFEu };
    static const uint8_t code_ce_undefined[] = { 0xCEu, 0x64u };
    static const uint8_t code_cf_undefined[] = { 0xCFu, 0x10u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code_7c, sizeof(code_7c));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x1000u, fault.instr_pc);
    TEST_ASSERT_EQ(1u, fault.opcode_len);
    TEST_ASSERT_EQ(0x7Cu, fault.opcode[0]);

    prepare(&m);
    poke(&m, 0x1000u, code_fe, sizeof(code_fe));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(1u, fault.opcode_len);
    TEST_ASSERT_EQ(0xFEu, fault.opcode[0]);

    prepare(&m);
    poke(&m, 0x1000u, code_ce_undefined, sizeof(code_ce_undefined));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, fault.opcode_len);
    TEST_ASSERT_EQ(0xCEu, fault.opcode[0]);
    TEST_ASSERT_EQ(0x64u, fault.opcode[1]);

    prepare(&m);
    poke(&m, 0x1000u, code_cf_undefined, sizeof(code_cf_undefined));
    m.cpu.pc = 0x1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, fault.opcode_len);
    TEST_ASSERT_EQ(0xCFu, fault.opcode[0]);
    TEST_ASSERT_EQ(0x10u, fault.opcode[1]);
    return 0;
}

/*
 * Hand-computed KATs for the expanded first-byte and special families.
 * Expected values come from the manual's instruction pages, not from the
 * decoder.
 */
static int test_alu_memory_form(void)
{
    static const uint8_t code[] = { 0x03u }; /* ADD A,[HL] */
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1010u, code, sizeof(code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0x30u }, 1u);
    m.cpu.pc = 0x1010u;
    m.cpu.a = 0x50u;
    m.cpu.h = 0x11u;
    m.cpu.l = 0x00u;
    m.cpu.sc = 0x00u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x80u, m.cpu.a);
    TEST_ASSERT_EQ(MB_SC_FLAG_N | MB_SC_FLAG_V,
                   m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                               MB_SC_FLAG_V | MB_SC_FLAG_N));
    return 0;
}

static int test_16bit_alu_and_transfer(void)
{
    static const uint8_t add_code[] = { 0xC1u, 0x34u, 0x12u }; /* ADD HL */
    static const uint8_t ld_code[] = { 0xB8u, 0x00u, 0x11u };  /* LD BA,[ ] */
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1010u, add_code, sizeof(add_code));
    m.cpu.pc = 0x1010u;
    m.cpu.h = 0x10u;
    m.cpu.l = 0x00u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x22u, m.cpu.h);
    TEST_ASSERT_EQ(0x34u, m.cpu.l);
    TEST_ASSERT_EQ(0x00u, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                      MB_SC_FLAG_V | MB_SC_FLAG_N));

    prepare(&m);
    poke(&m, 0x1010u, ld_code, sizeof(ld_code));
    poke(&m, 0x1100u, (const uint8_t[]){ 0xCDu, 0xABu }, 2u);
    m.cpu.pc = 0x1010u;
    m.cpu.a = 0x00u;
    m.cpu.b = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0xCDu, m.cpu.a);
    TEST_ASSERT_EQ(0xABu, m.cpu.b);
    return 0;
}

static int check_du_pair(const uint8_t *code, size_t len, uint8_t a0,
                         uint8_t b0, uint8_t mode, uint8_t expect_a,
                         uint8_t expect_flags)
{
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, code, len);
    m.cpu.pc = 0x1000u;
    m.cpu.a = a0;
    m.cpu.b = b0;
    m.cpu.sc = (uint8_t)(mode | MB_SC_FLAG_C);
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(expect_a, m.cpu.a);
    TEST_ASSERT_EQ(expect_flags,
                   m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                               MB_SC_FLAG_V | MB_SC_FLAG_N));
    /* The mode flags are not result flags and survive the operation. */
    TEST_ASSERT_EQ(mode, m.cpu.sc & (MB_SC_FLAG_D | MB_SC_FLAG_U));
    return 0;
}

static int test_decimal_and_unpack_modes(void)
{
    static const uint8_t add_b[] = { 0x01u }; /* ADD A,B */
    static const uint8_t sub_b[] = { 0x11u }; /* SUB A,B */

    /* D=1: 18 + 24 = 42 (no result flags); 88 - 39 = 49 sets V. */
    if (check_du_pair(add_b, sizeof(add_b), 0x18u, 0x24u, MB_SC_FLAG_D,
                      0x42u, 0x00u) != 0) {
        fprintf(stderr, "FAIL: D-mode ADD A,B\n");
        return 1;
    }
    if (check_du_pair(sub_b, sizeof(sub_b), 0x88u, 0x39u, MB_SC_FLAG_D,
                      0x49u, MB_SC_FLAG_V) != 0) {
        fprintf(stderr, "FAIL: D-mode SUB A,B\n");
        return 1;
    }
    /* D=1: 00 - 01 = 99 sets N and C, not V. */
    if (check_du_pair(sub_b, sizeof(sub_b), 0x00u, 0x01u, MB_SC_FLAG_D,
                      0x99u, (uint8_t)(MB_SC_FLAG_N | MB_SC_FLAG_C)) != 0) {
        fprintf(stderr, "FAIL: D-mode SUB borrow N\n");
        return 1;
    }
    /* D=1: 50 + 40 = 90 sets N and V. */
    if (check_du_pair(add_b, sizeof(add_b), 0x50u, 0x40u, MB_SC_FLAG_D,
                      0x90u, (uint8_t)(MB_SC_FLAG_N | MB_SC_FLAG_V)) != 0) {
        fprintf(stderr, "FAIL: D-mode ADD overflow N/V\n");
        return 1;
    }
    /* U=1: one-digit base-10 arithmetic; 18 + 24 = 02 carry, 88 - 39 = 09
     * borrow. N and V stay clear for these digits. */
    if (check_du_pair(add_b, sizeof(add_b), 0x18u, 0x24u, MB_SC_FLAG_U,
                      0x02u, MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: U-mode ADD A,B\n");
        return 1;
    }
    if (check_du_pair(sub_b, sizeof(sub_b), 0x88u, 0x39u, MB_SC_FLAG_U,
                      0x09u, MB_SC_FLAG_C) != 0) {
        fprintf(stderr, "FAIL: U-mode SUB A,B\n");
        return 1;
    }
    return 0;
}

static int test_special_families(void)
{
    static const uint8_t mlt_code[] = { 0xCEu, 0xD8u };
    static const uint8_t div_code[] = { 0xCEu, 0xD9u };
    static const uint8_t sla_code[] = { 0xCEu, 0x80u };
    static const uint8_t pack_code[] = { 0xDEu };
    static const uint8_t upck_code[] = { 0xDFu };
    static const uint8_t swap_code[] = { 0xF6u };
    static const uint8_t bit_code[] = { 0x96u, 0x80u };
    static const uint8_t push_br_code[] = { 0xA4u };
    static const uint8_t neg_code[] = { 0xCEu, 0xA4u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* MLT: L=0x64 * A=0x58 = 0x2260 in HL. */
    prepare(&m);
    poke(&m, 0x1000u, mlt_code, sizeof(mlt_code));
    m.cpu.pc = 0x1000u;
    m.cpu.l = 0x64u;
    m.cpu.a = 0x58u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(12u, cost);
    TEST_ASSERT_EQ(0x22u, m.cpu.h);
    TEST_ASSERT_EQ(0x60u, m.cpu.l);
    TEST_ASSERT_EQ(0x00u, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                      MB_SC_FLAG_V | MB_SC_FLAG_N));

    /* DIV: 0x1A16 / 0x64 = 0x42 remainder 0x4E. */
    prepare(&m);
    poke(&m, 0x1000u, div_code, sizeof(div_code));
    m.cpu.pc = 0x1000u;
    m.cpu.h = 0x1Au;
    m.cpu.l = 0x16u;
    m.cpu.a = 0x64u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(13u, cost);
    TEST_ASSERT_EQ(0x4Eu, m.cpu.h);
    TEST_ASSERT_EQ(0x42u, m.cpu.l);

    /* SLA: 0x90 << 1 = 0x20 with C and V set. */
    prepare(&m);
    poke(&m, 0x1000u, sla_code, sizeof(sla_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x90u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x20u, m.cpu.a);
    TEST_ASSERT_EQ(MB_SC_FLAG_C | MB_SC_FLAG_V,
                   m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                               MB_SC_FLAG_V | MB_SC_FLAG_N));

    /* PACK: BA=0x38C4 -> A=0x84; UPCK: A=0x84 -> BA=0x0804. */
    prepare(&m);
    poke(&m, 0x1000u, pack_code, sizeof(pack_code));
    m.cpu.pc = 0x1000u;
    m.cpu.b = 0x38u;
    m.cpu.a = 0xC4u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x84u, m.cpu.a);

    prepare(&m);
    poke(&m, 0x1000u, upck_code, sizeof(upck_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x84u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x08u, m.cpu.b);
    TEST_ASSERT_EQ(0x04u, m.cpu.a);

    /* SWAP A: 0xAB -> 0xBA. */
    prepare(&m);
    poke(&m, 0x1000u, swap_code, sizeof(swap_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0xABu;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0xBAu, m.cpu.a);

    /* BIT A,#0x80: the tested bit sets N and leaves Z clear. */
    prepare(&m);
    poke(&m, 0x1000u, bit_code, sizeof(bit_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x80u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(MB_SC_FLAG_N, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_N));

    /* PUSH BR: SP pre-decrements and the byte lands at the new SP. */
    prepare(&m);
    poke(&m, 0x1000u, push_br_code, sizeof(push_br_code));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.br = 0x21u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x1FEFu, m.cpu.sp);
    TEST_ASSERT_EQ(0x21u, peek(&m, 0x1FEFu));

    /* NEG in D mode: 0 - 57 BCD = 43 with borrow; in U mode 03. */
    prepare(&m);
    poke(&m, 0x1000u, neg_code, sizeof(neg_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x57u;
    m.cpu.sc = MB_SC_FLAG_D;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x43u, m.cpu.a);
    TEST_ASSERT_EQ(MB_SC_FLAG_C, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                             MB_SC_FLAG_V | MB_SC_FLAG_N));

    prepare(&m);
    poke(&m, 0x1000u, neg_code, sizeof(neg_code));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x57u;
    m.cpu.sc = MB_SC_FLAG_U;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x03u, m.cpu.a);
    TEST_ASSERT_EQ(MB_SC_FLAG_C, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                             MB_SC_FLAG_V | MB_SC_FLAG_N));
    return 0;
}

/*
 * CE subtable KATs: the three page-register loads, one [HL]-destination ALU
 * form and one indexed transfer. Expected values are hand-computed from the
 * manual's instruction pages.
 */
static int test_ce_subtable(void)
{
    static const uint8_t code_ep[] = { 0xCEu, 0xCDu }; /* LD EP,A */
    static const uint8_t code_xp[] = { 0xCEu, 0xCEu }; /* LD XP,A */
    static const uint8_t code_yp[] = { 0xCEu, 0xCFu }; /* LD YP,A */
    static const uint8_t code_add_hl[] = { 0xCEu, 0x04u }; /* ADD [HL],A */
    static const uint8_t code_ld_ix_dd[] = { 0xCEu, 0x40u, 0x02u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* CE CD: EP <- A. */
    prepare(&m);
    poke(&m, 0x1000u, code_ep, sizeof(code_ep));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x12u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x12u, m.cpu.ep);
    TEST_ASSERT_EQ(0x1002u, m.cpu.pc);

    /* CE CE: XP <- A. */
    prepare(&m);
    poke(&m, 0x1000u, code_xp, sizeof(code_xp));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x34u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x34u, m.cpu.xp);

    /* CE CF: YP <- A. */
    prepare(&m);
    poke(&m, 0x1000u, code_yp, sizeof(code_yp));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x56u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x56u, m.cpu.yp);

    /* CE 04: [HL] <- [HL] + A. 0x30 + 0x50 = 0x80; N set, C/V/Z clear. */
    prepare(&m);
    poke(&m, 0x1000u, code_add_hl, sizeof(code_add_hl));
    poke(&m, 0x1100u, (const uint8_t[]){ 0x30u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x50u;
    m.cpu.h = 0x11u;
    m.cpu.l = 0x00u;
    m.cpu.ep = 0x00u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x80u, peek(&m, 0x1100u));
    /* 0x30 + 0x50 = 0x80 also overflows signed 8-bit, so N and V are set. */
    TEST_ASSERT_EQ(MB_SC_FLAG_N | MB_SC_FLAG_V,
                   m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                               MB_SC_FLAG_V | MB_SC_FLAG_N));

    /* CE 40: A <- [IX+2]. */
    prepare(&m);
    poke(&m, 0x1000u, code_ld_ix_dd, sizeof(code_ld_ix_dd));
    poke(&m, 0x1202u, (const uint8_t[]){ 0x5Au }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.ix = 0x1200u;
    m.cpu.xp = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x5Au, m.cpu.a);
    TEST_ASSERT_EQ(0x1003u, m.cpu.pc);
    return 0;
}

/*
 * CF subtable KATs: the three 16-bit loads the BIOS uses, one 16-bit ALU
 * form, LD SC,#nn and CARL with its pushed frame and return address.
 */
static int test_cf_subtable(void)
{
    static const uint8_t code_hl_ba[] = { 0xCFu, 0xE4u }; /* LD HL,BA */
    static const uint8_t code_ix_ba[] = { 0xCFu, 0xE8u }; /* LD IX,BA */
    static const uint8_t code_iy_ba[] = { 0xCFu, 0xECu }; /* LD IY,BA */
    static const uint8_t code_add_ba_hl[] = { 0xCFu, 0x01u }; /* ADD BA,HL */
    static const uint8_t code_ld_sc[] = { 0x9Fu, 0xC0u };
    static const uint8_t code_carl[] = { 0xF2u, 0x00u, 0x01u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* CF E4/E8/EC: HL/IX/IY <- BA. */
    prepare(&m);
    poke(&m, 0x1000u, code_hl_ba, sizeof(code_hl_ba));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x34u;
    m.cpu.b = 0x12u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1234u, ((uint16_t)m.cpu.h << 8) | m.cpu.l);

    prepare(&m);
    poke(&m, 0x1000u, code_ix_ba, sizeof(code_ix_ba));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x34u;
    m.cpu.b = 0x12u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1234u, m.cpu.ix);

    prepare(&m);
    poke(&m, 0x1000u, code_iy_ba, sizeof(code_iy_ba));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x34u;
    m.cpu.b = 0x12u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1234u, m.cpu.iy);

    /* CF 01: BA <- BA + HL. 0x1000 + 0x0234 = 0x1234; every flag clear. */
    prepare(&m);
    poke(&m, 0x1000u, code_add_ba_hl, sizeof(code_add_ba_hl));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x00u;
    m.cpu.b = 0x10u;
    m.cpu.l = 0x34u;
    m.cpu.h = 0x02u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x34u, m.cpu.a);
    TEST_ASSERT_EQ(0x12u, m.cpu.b);
    TEST_ASSERT_EQ(0u, m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                   MB_SC_FLAG_V | MB_SC_FLAG_N));

    /* 9F: SC <- #nn. */
    prepare(&m);
    poke(&m, 0x1000u, code_ld_sc, sizeof(code_ld_sc));
    m.cpu.pc = 0x1000u;
    m.cpu.sc = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0xC0u, m.cpu.sc);

    /*
     * F2 CARL: start 0x1000, qqrr = 0x0100 -> PC = 0x1000 + 0x0100 + 2 =
     * 0x1102. The frame is CB, PC(H)=0x10, PC(L)=0x03 at 0x1FEF..0x1FED.
     */
    prepare(&m);
    poke(&m, 0x1000u, code_carl, sizeof(code_carl));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(6u, cost);
    TEST_ASSERT_EQ(0x1102u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);
    TEST_ASSERT_EQ(0x1FEDu, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x10u, peek(&m, 0x1FEEu));
    TEST_ASSERT_EQ(0x03u, peek(&m, 0x1FEDu));
    return 0;
}

/*
 * A zero divisor is a named zero_division stop, not an unsupported opcode.
 * The dividend and divisor are left in place because the Phase 6 controller
 * owns the exception entry.
 */
static int test_div_zero_reason(void)
{
    static const uint8_t div_code[] = { 0xCEu, 0xD9u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    prepare(&m);
    poke(&m, 0x1000u, div_code, sizeof(div_code));
    m.cpu.pc = 0x1000u;
    m.cpu.h = 0x12u;
    m.cpu.l = 0x34u;
    m.cpu.a = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_ZERO_DIVISION, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(MB_FAULT_EXCEPTION, fault.kind);
    TEST_ASSERT_EQ(0x1000u, fault.instr_pc);
    TEST_ASSERT_EQ(2u, fault.opcode_len);
    TEST_ASSERT_EQ(0xCEu, fault.opcode[0]);
    TEST_ASSERT_EQ(0xD9u, fault.opcode[1]);
    TEST_ASSERT_TRUE(fault.has_address);
    TEST_ASSERT_TRUE(fault.is_fetch);
    TEST_ASSERT_EQ(0x12u, m.cpu.h);
    TEST_ASSERT_EQ(0x34u, m.cpu.l);
    return 0;
}

/*
 * Fact-table flag KATs for the shifts whose rows do not list V (SRA) or N
 * (SRL). Those flags are unaffected, so an incoming value must survive.
 */
static int test_shift_unaffected_flags(void)
{
    static const uint8_t sra_a[] = { 0xCEu, 0x88u };
    static const uint8_t srl_a[] = { 0xCEu, 0x8Cu };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* SRA A: 0x80 -> 0xC0 sets N; an incoming V must survive. */
    prepare(&m);
    poke(&m, 0x1000u, sra_a, sizeof(sra_a));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x80u;
    m.cpu.sc = MB_SC_FLAG_V;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0xC0u, m.cpu.a);
    TEST_ASSERT_EQ((uint8_t)(MB_SC_FLAG_V | MB_SC_FLAG_N),
                   (uint8_t)(m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                         MB_SC_FLAG_V | MB_SC_FLAG_N)));

    /* SRL A: 0x80 -> 0x40; an incoming N must survive. */
    prepare(&m);
    poke(&m, 0x1000u, srl_a, sizeof(srl_a));
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x80u;
    m.cpu.sc = MB_SC_FLAG_N;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x40u, m.cpu.a);
    TEST_ASSERT_EQ((uint8_t)(MB_SC_FLAG_N),
                   (uint8_t)(m.cpu.sc & (MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                         MB_SC_FLAG_V | MB_SC_FLAG_N)));
    return 0;
}

/*
 * Hand-computed KAT for CE D0-D7, derived from the manual's operand
 * direction, not from the reference model: D0-D3 load a register from
 * [hhll], D4-D7 store a register to [hhll]. The store case is the one the
 * shared decoder/reference bug turned into a load, so it must fail if the
 * direction regresses.
 */
static int test_ce_hhll_load_store_direction(void)
{
    static const uint8_t load_a[] = { 0xCEu, 0xD0u, 0x10u, 0x10u };
    static const uint8_t store_a[] = { 0xCEu, 0xD4u, 0x10u, 0x10u };
    static const uint8_t store_b[] = { 0xCEu, 0xD5u, 0x10u, 0x10u };
    static const uint8_t store_l[] = { 0xCEu, 0xD6u, 0x10u, 0x10u };
    static const uint8_t store_h[] = { 0xCEu, 0xD7u, 0x10u, 0x10u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* D0: A <- [0x1010]; the store direction would leave A untouched. */
    prepare(&m);
    poke(&m, 0x1000u, load_a, sizeof(load_a));
    poke(&m, 0x1010u, (const uint8_t[]){ 0x5Au }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x00u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x1004u, m.cpu.pc);
    TEST_ASSERT_EQ(0x5Au, m.cpu.a);
    TEST_ASSERT_EQ(0x5Au, peek(&m, 0x1010u));

    /* D4: [0x1010] <- A. The old load direction read zero and wrote H. */
    prepare(&m);
    poke(&m, 0x1000u, store_a, sizeof(store_a));
    poke(&m, 0x1010u, (const uint8_t[]){ 0x00u }, 1u);
    m.cpu.pc = 0x1000u;
    m.cpu.a = 0x56u;
    m.cpu.h = 0x99u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x1004u, m.cpu.pc);
    TEST_ASSERT_EQ(0x56u, peek(&m, 0x1010u));
    TEST_ASSERT_EQ(0x56u, m.cpu.a);
    TEST_ASSERT_EQ(0x99u, m.cpu.h);

    /* D5: [0x1010] <- B. */
    prepare(&m);
    poke(&m, 0x1000u, store_b, sizeof(store_b));
    m.cpu.pc = 0x1000u;
    m.cpu.b = 0x78u;
    m.cpu.h = 0x99u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x78u, peek(&m, 0x1010u));
    TEST_ASSERT_EQ(0x99u, m.cpu.h);

    /* D6: [0x1010] <- L. */
    prepare(&m);
    poke(&m, 0x1000u, store_l, sizeof(store_l));
    m.cpu.pc = 0x1000u;
    m.cpu.l = 0x34u;
    m.cpu.h = 0x99u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x34u, peek(&m, 0x1010u));
    TEST_ASSERT_EQ(0x99u, m.cpu.h);

    /* D7: [0x1010] <- H. */
    prepare(&m);
    poke(&m, 0x1000u, store_h, sizeof(store_h));
    m.cpu.pc = 0x1000u;
    m.cpu.h = 0x99u;
    m.cpu.l = 0x34u;
    m.cpu.ep = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(0x99u, peek(&m, 0x1010u));
    TEST_ASSERT_EQ(0x34u, m.cpu.l);
    return 0;
}

/*
 * Hand-computed KAT for the relative-branch displacement base. The manual
 * defines a relative branch as instruction top + (length - 1) + displacement
 * (section 4.4, pp. 86-88 and 110-113), not the post-instruction PC:
 * JRS 0 from 0x1000 lands on 0x1001, CARS 0 pushes return 0x1002 and calls
 * 0x1001, and CARL 0 pushes 0x1003 and calls 0x1002. The old post-instruction
 * base landed one byte high on each; a top-1 base lands one byte low.
 */
static int test_relative_branch_base(void)
{
    static const uint8_t jrs_zero[] = { 0xF1u, 0x00u };
    static const uint8_t cars_zero[] = { 0xF0u, 0x00u };
    static const uint8_t carl_zero[] = { 0xF2u, 0x00u, 0x00u };
    mb_machine m;
    mb_fault fault;
    uint32_t cost = 0u;

    /* JRS 0: top + 1 + 0 = 0x1001; a taken branch copies NB into CB. */
    prepare(&m);
    poke(&m, 0x1000u, jrs_zero, sizeof(jrs_zero));
    m.cpu.pc = 0x1000u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1001u, m.cpu.pc);
    TEST_ASSERT_EQ(0x02u, m.cpu.cb);

    /* CARS 0: target 0x1001; the pushed return is top + 2 = 0x1002. */
    prepare(&m);
    poke(&m, 0x1000u, cars_zero, sizeof(cars_zero));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x1001u, m.cpu.pc);
    TEST_ASSERT_EQ(0x1FEDu, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x10u, peek(&m, 0x1FEEu));
    TEST_ASSERT_EQ(0x02u, peek(&m, 0x1FEDu));

    /* CARL 0: target 0x1002; the pushed return is top + 3 = 0x1003. */
    prepare(&m);
    poke(&m, 0x1000u, carl_zero, sizeof(carl_zero));
    m.cpu.pc = 0x1000u;
    m.cpu.sp = 0x1FF0u;
    m.cpu.cb = 0x01u;
    m.cpu.nb = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&m, &fault, &cost));
    TEST_ASSERT_EQ(6u, cost);
    TEST_ASSERT_EQ(0x1002u, m.cpu.pc);
    TEST_ASSERT_EQ(0x1FEDu, m.cpu.sp);
    TEST_ASSERT_EQ(0x01u, peek(&m, 0x1FEFu));
    TEST_ASSERT_EQ(0x10u, peek(&m, 0x1FEEu));
    TEST_ASSERT_EQ(0x03u, peek(&m, 0x1FEDu));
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
    failures += test_opcode_table();
    failures += test_ld_r_r();
    failures += test_ld_16bit_immediates();
    failures += test_page_bank_loads();
    failures += test_register_indirect_memory();
    failures += test_indexed_displacement();
    failures += test_push_pop_order();
    failures += test_branch_bank_updates();
    failures += test_alu_flags();
    failures += test_d0_df_family();
    failures += test_alu_memory_form();
    failures += test_16bit_alu_and_transfer();
    failures += test_decimal_and_unpack_modes();
    failures += test_special_families();
    failures += test_ce_subtable();
    failures += test_cf_subtable();
    failures += test_ce_hhll_load_store_direction();
    failures += test_shift_unaffected_flags();
    failures += test_div_zero_reason();
    failures += test_relative_branch_base();
    failures += test_nop();
    failures += test_unimplemented_opcodes_fault();

    if (failures != 0) {
        fprintf(stderr, "FAIL: cpu suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: cpu reset witness, branches, stack, banks, ALU and faults\n");
    return 0;
}

TEST_MAIN(run_tests)
