/*
 * Banked code and data addressing (CPU-02).
 *
 * The code-address matrix uses a full 512 KiB retail layout so the bank area
 * and the 21-bit mirror are both reachable: the common area below $8000 is
 * fixed to bank 0, and the bank area composes (CB << 15) | PC[14:0]. Each
 * "wrong" address carries an undefined opcode, so a regression that applies
 * the old (CB << 16) | PC formula faults instead of silently executing.
 *
 * The data matrix loads one distinctive byte per page register: EP for
 * [BR:ll], [HL] and [hhll]; XP for [IX] and [IX+dd]; YP for [IY] and [IY+dd].
 * The 21-bit external mirror is checked directly on the bus.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/cpu.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t g_bios[MB_BIOS_SIZE];
static uint8_t g_cart[MB_RETAIL_CART_SIZE];
static mb_machine g_machine;

static int setup_full(void)
{
    memset(g_bios, 0, sizeof(g_bios));
    memset(g_cart, 0, sizeof(g_cart));
    if (!mb_machine_init_cart(&g_machine, g_bios, sizeof(g_bios), g_cart,
                              sizeof(g_cart), MB_CART_LAYOUT_FULL)) {
        return 1;
    }
    mb_machine_reset(&g_machine);
    g_machine.cpu.pc = 0x1000u;
    return 0;
}

static void poke_code(uint16_t addr, const uint8_t *bytes, size_t len)
{
    size_t offset = (size_t)((uint32_t)addr - MB_RAM_BASE);

    memcpy(&g_machine.ram[offset], bytes, len);
}

static mb_stop_reason step_one(mb_fault *fault, uint32_t *cost)
{
    memset(fault, 0, sizeof(*fault));
    return mb_cpu_step(&g_machine.cpu, &g_machine.bus, fault, cost);
}

/*
 * Code address = PC below $8000; (CB << 15) | (PC & $7FFF) at or above.
 * CB is 8 bits, so bank 1 is $8000-$FFFF, bank 3 is $18000-$1FFFF.
 */
static int test_code_address_matrix(void)
{
    static const uint8_t nop = 0xFFu;
    static const uint8_t undefined = 0x7Cu;
    mb_fault fault;
    uint32_t cost = 0u;

    /* Common area: PC is the address even with CB = 3. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x3000] = nop;
    g_cart[0x1B000] = undefined; /* (CB << 15) | PC for CB = 3 */
    g_machine.cpu.pc = 0x3000u;
    g_machine.cpu.cb = 0x03u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x3001u, g_machine.cpu.pc);

    /* Bank area, CB = 1: $8000 composes to $8000. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x8000] = nop;
    g_cart[0x18000] = undefined; /* the old (CB << 16) | PC formula */
    g_machine.cpu.pc = 0x8000u;
    g_machine.cpu.cb = 0x01u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x8001u, g_machine.cpu.pc);

    /* Bank area, CB = 3: $8000 composes to $18000. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x18000] = nop;
    g_cart[0x38000] = undefined; /* the old (CB << 16) | PC formula */
    g_machine.cpu.pc = 0x8000u;
    g_machine.cpu.cb = 0x03u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x8001u, g_machine.cpu.pc);

    /* A $FFFF -> $0000 wrap does not update CB. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0xFFFF] = nop;        /* (CB = 1 << 15) | $7FFF */
    g_cart[0x1FFFF] = undefined; /* the old (CB << 16) | PC formula */
    g_machine.cpu.pc = 0xFFFFu;
    g_machine.cpu.cb = 0x01u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x0000u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);
    return 0;
}

/* One page-register load per documented data form. */
static int test_data_page_matrix(void)
{
    static const uint8_t ld_br_ll[] = { 0x44u, 0x00u };       /* [BR:ll] */
    static const uint8_t ld_hl[] = { 0x45u };                 /* [HL] */
    static const uint8_t ld_ix[] = { 0x46u };                 /* [IX] */
    static const uint8_t ld_ix_dd[] = { 0xCEu, 0x40u, 0x10u };/* [IX+dd] */
    static const uint8_t ld_iy[] = { 0x47u };                 /* [IY] */
    static const uint8_t ld_iy_dd[] = { 0xCEu, 0x41u, 0xF0u };/* [IY+dd] */
    static const uint8_t ld_hhll[] = { 0xCEu, 0xD0u, 0x00u, 0x22u };
    mb_fault fault;
    uint32_t cost = 0u;

    /* EP extends [BR:ll]: $02:$21:$00 -> $022100. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x022100] = 0x5Au;
    poke_code(0x1000u, ld_br_ll, sizeof(ld_br_ll));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.ep = 0x02u;
    g_machine.cpu.br = 0x21u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(3u, cost);
    TEST_ASSERT_EQ(0x5Au, g_machine.cpu.a);

    /* EP extends [HL]: $03:$2100 -> $032100. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x032100] = 0x6Bu;
    poke_code(0x1000u, ld_hl, sizeof(ld_hl));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.ep = 0x03u;
    g_machine.cpu.h = 0x21u;
    g_machine.cpu.l = 0x00u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x6Bu, g_machine.cpu.a);

    /* XP extends [IX]: $04:$2100 -> $042100. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x042100] = 0x7Du;
    poke_code(0x1000u, ld_ix, sizeof(ld_ix));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.xp = 0x04u;
    g_machine.cpu.ix = 0x2100u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x7Du, g_machine.cpu.a);

    /* XP extends [IX+dd]: $05:($2100 + $10) -> $052110. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x052110] = 0x11u;
    poke_code(0x1000u, ld_ix_dd, sizeof(ld_ix_dd));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.xp = 0x05u;
    g_machine.cpu.ix = 0x2100u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x11u, g_machine.cpu.a);

    /* YP extends [IY]: $06:$2100 -> $062100. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x062100] = 0x22u;
    poke_code(0x1000u, ld_iy, sizeof(ld_iy));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.yp = 0x06u;
    g_machine.cpu.iy = 0x2100u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x22u, g_machine.cpu.a);

    /* YP extends [IY+dd]: $07:($2100 - $10) -> $0720F0. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x0720F0] = 0x33u;
    poke_code(0x1000u, ld_iy_dd, sizeof(ld_iy_dd));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.yp = 0x07u;
    g_machine.cpu.iy = 0x2100u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x33u, g_machine.cpu.a);

    /* EP extends [hhll]: $02:$2200 -> $022200. */
    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x022200] = 0x44u;
    poke_code(0x1000u, ld_hhll, sizeof(ld_hhll));
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.ep = 0x02u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x44u, g_machine.cpu.a);
    return 0;
}

/* 0x202100 aliases 0x2100; 0x200000 is cartridge byte 0. */
static int test_mirror_alias(void)
{
    uint8_t mirrored = 0u;
    uint8_t linear = 0u;
    uint64_t before;

    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x0000] = 0x11u;
    g_cart[0x2100] = 0x33u;

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&g_machine.bus, MB_CART_MIRROR_BASE,
                                &mirrored));
    TEST_ASSERT_EQ(0x11u, mirrored);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&g_machine.bus,
                                MB_CART_MIRROR_BASE + MB_CART_HEADER_OFFSET,
                                &mirrored));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&g_machine.bus, MB_CART_BASE, &linear));
    TEST_ASSERT_EQ(0x33u, mirrored);
    TEST_ASSERT_EQ(mirrored, linear);

    /* Masked address == cart_len is open bus, never the next cartridge byte. */
    before = g_machine.unmodeled_reads;
    mirrored = 0xABu;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&g_machine.bus,
                                MB_CART_MIRROR_BASE + MB_RETAIL_CART_SIZE,
                                &mirrored));
    TEST_ASSERT_EQ(0x00u, mirrored);
    TEST_ASSERT_EQ(before + 1u, g_machine.unmodeled_reads);
    return 0;
}

/*
 * A banked fetch whose composed address is at or above MB_CART_MIRROR_BASE is
 * served through the 21-bit mirror. CB = $40 and PC = $8000 compose to
 * $200000, which aliases cartridge byte 0. XOR A,A proves the fetched byte was
 * the cartridge's, not the retail open-bus 0x00 (ADD A,A).
 */
static int test_banked_fetch_through_mirror(void)
{
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup_full());
    g_cart[0x0000] = 0x38u; /* XOR A,A */
    g_machine.cpu.pc = 0x8000u;
    g_machine.cpu.cb = 0x40u;
    g_machine.cpu.a = 0x55u;
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x00u, g_machine.cpu.a);
    TEST_ASSERT_EQ(0x8001u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0u, g_machine.unmodeled_reads);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_code_address_matrix();
    failures += test_data_page_matrix();
    failures += test_mirror_alias();
    failures += test_banked_fetch_through_mirror();

    if (failures != 0) {
        fprintf(stderr, "FAIL: bank suite had %d failing case(s)\n", failures);
        return 1;
    }
    printf("PASS: code and data page composition and the 21-bit mirror\n");
    return 0;
}

TEST_MAIN(run_tests)
