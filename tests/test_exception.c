/*
 * CPU-level exception entry/return and the control-transfer forms (CPU-01,
 * CPU-03).
 *
 * The exception frame is checked byte by byte: CB, PC(H), PC(L), SC are
 * pushed in that order, so the four stack bytes from SP upward are SC, PC(L),
 * PC(H), CB. The vector low byte is read at 00kk and the high byte at 00kk+1;
 * acceptance sets CB from NB and loads I0/I1 from the accepted level.
 *
 * Return-form mapping (manual section 4.3.3 pp. 161-162, 108-109):
 *   RET (F8)  pops PC(L), PC(H), CB; NB <- CB
 *   RETE (F9) pops SC, PC(L), PC(H), CB; NB <- CB
 *   RETS (FA) pops PC, CB; PC <- PC + 2
 *   INT [kk] (FC kk) is the software interrupt entry (community CINT)
 *   JP [kk] (FD kk) is the indirect jump (community JINT)
 * The requirement's RETI is the manual's RETE; no separate opcode exists.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/cpu.h"
#include "minibread/irq.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t g_bios[MB_BIOS_SIZE];
static uint8_t g_cart[MB_CART_SIZE];
static uint8_t g_full_cart[MB_RETAIL_CART_SIZE];
static mb_machine g_machine;

static int setup(void)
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
    return 0;
}

/* The full layout makes the bank area and the 21-bit mirror reachable. */
static int setup_full(void)
{
    memset(g_bios, 0, sizeof(g_bios));
    memset(g_full_cart, 0, sizeof(g_full_cart));
    if (!mb_machine_init_cart(&g_machine, g_bios, sizeof(g_bios), g_full_cart,
                              sizeof(g_full_cart), MB_CART_LAYOUT_FULL)) {
        return 1;
    }
    mb_machine_reset(&g_machine);
    g_machine.cpu.pc = 0x1000u;
    g_machine.cpu.sp = 0x1FF0u;
    return 0;
}

static void poke(uint16_t addr, const uint8_t *bytes, size_t len)
{
    size_t offset = (size_t)((uint32_t)addr - MB_RAM_BASE);

    memcpy(&g_machine.ram[offset], bytes, len);
}

static uint8_t peek(uint16_t addr)
{
    size_t offset = (size_t)((uint32_t)addr - MB_RAM_BASE);

    return g_machine.ram[offset];
}

static mb_stop_reason step_one(mb_fault *fault, uint32_t *cost)
{
    memset(fault, 0, sizeof(*fault));
    g_machine.instr_pc = g_machine.cpu.pc;
    return mb_cpu_step(&g_machine.cpu, &g_machine.bus, fault, cost);
}

static void inject(uint16_t vector, uint8_t level)
{
    g_machine.cpu.irq_request.vector = vector;
    g_machine.cpu.irq_request.level = level;
    g_machine.cpu.irq_pending = true;
}

/* Push order, vector read, CB from NB and I0/I1. */
static int test_exception_entry_push_order(void)
{
    mb_fault fault;
    uint32_t cost = 0u;
    bool delivered = false;

    TEST_ASSERT_EQ(0, setup());
    g_bios[0x20] = 0x08u;
    g_bios[0x21] = 0x10u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x03u;
    g_machine.cpu.sc = 0xC0u;
    g_machine.cpu.irq_level = 3u;
    inject(0x20u, 0u); /* IRQ1 -> I1:I0 = 00 */

    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE,
                   mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus, &fault,
                                      &cost, &delivered));
    TEST_ASSERT_TRUE(delivered);
    TEST_ASSERT_EQ(MB_EXCEPTION_ENTRY_BUS_CYCLES, cost);

    /* SP = $1FF0 - 4; the bytes are SC, PC(L), PC(H), CB. */
    TEST_ASSERT_EQ(0x1FECu, g_machine.cpu.sp);
    TEST_ASSERT_EQ(0xC0u, peek(0x1FECu));
    TEST_ASSERT_EQ(0x00u, peek(0x1FEDu));
    TEST_ASSERT_EQ(0x10u, peek(0x1FEEu));
    TEST_ASSERT_EQ(0x02u, peek(0x1FEFu));

    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x03u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x03u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x00u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_EQ(0u, g_machine.cpu.irq_level);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_pending);
    return 0;
}

/* Vector-table addresses: reset 0000, zero division 0002, NMI 0004,
 * IRQ1 0006 (manual section 3.5.2, Table 3.5.2.1). */
static int test_vector_addresses(void)
{
    mb_fault fault;
    uint32_t cost = 0u;
    bool delivered = false;

    /* NMI vector at 0004/0005, level 3 (11). */
    TEST_ASSERT_EQ(0, setup());
    g_bios[0x04] = 0x08u;
    g_bios[0x05] = 0x10u;
    inject(0x04u, 3u);
    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE,
                   mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus, &fault,
                                      &cost, &delivered));
    TEST_ASSERT_TRUE(delivered);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0xC0u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_EQ(3u, g_machine.cpu.irq_level);

    /* IRQ1 vector at 0006/0007, level 0 (00). */
    TEST_ASSERT_EQ(0, setup());
    g_bios[0x06] = 0x18u;
    g_bios[0x07] = 0x10u;
    inject(0x06u, 0u);
    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE,
                   mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus, &fault,
                                      &cost, &delivered));
    TEST_ASSERT_TRUE(delivered);
    TEST_ASSERT_EQ(0x1018u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x00u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_EQ(0u, g_machine.cpu.irq_level);
    return 0;
}

/* Every accepted level loads I0/I1 and the pushed SC stays the old value. */
static int test_i0_i1_levels(void)
{
    static const uint8_t expected_bits[4] = { 0x00u, 0x40u, 0x80u, 0xC0u };
    uint8_t level;

    for (level = 0u; level < 4u; level++) {
        mb_fault fault;
        uint32_t cost = 0u;
        bool delivered = false;

        TEST_ASSERT_EQ(0, setup());
        g_bios[0x22] = 0x08u;
        g_bios[0x23] = 0x10u;
        g_machine.cpu.sc = 0xC0u;
        inject(0x22u, level);
        memset(&fault, 0, sizeof(fault));
        TEST_ASSERT_EQ(MB_STOP_NONE,
                       mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus,
                                          &fault, &cost, &delivered));
        TEST_ASSERT_TRUE(delivered);
        TEST_ASSERT_EQ(expected_bits[level], g_machine.cpu.sc & 0xC0u);
        TEST_ASSERT_EQ(level, g_machine.cpu.irq_level);
        TEST_ASSERT_EQ(0xC0u, peek(0x1FECu));
    }
    return 0;
}

/* RET (F8) pops PC(L), PC(H), CB and sets NB <- CB. */
static int test_ret_restore(void)
{
    static const uint8_t ret[] = { 0xF8u };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, ret, sizeof(ret));
    g_machine.ram[0x1FF0u - MB_RAM_BASE] = 0x08u;
    g_machine.ram[0x1FF1u - MB_RAM_BASE] = 0x10u;
    g_machine.ram[0x1FF2u - MB_RAM_BASE] = 0x05u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x04u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x1FF3u, g_machine.cpu.sp);
    return 0;
}

/* RETE (F9) pops SC, PC(L), PC(H), CB and sets NB <- CB. */
static int test_rete_restore(void)
{
    static const uint8_t rete[] = { 0xF9u };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, rete, sizeof(rete));
    g_machine.ram[0x1FF0u - MB_RAM_BASE] = 0x40u;
    g_machine.ram[0x1FF1u - MB_RAM_BASE] = 0x08u;
    g_machine.ram[0x1FF2u - MB_RAM_BASE] = 0x10u;
    g_machine.ram[0x1FF3u - MB_RAM_BASE] = 0x05u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x04u;
    g_machine.cpu.sc = 0xC0u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(5u, cost);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x1FF4u, g_machine.cpu.sp);
    return 0;
}

/* RETS (FA) pops PC and CB, then adds 2 to the popped PC. */
static int test_rets_restore(void)
{
    static const uint8_t rets[] = { 0xFAu };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, rets, sizeof(rets));
    g_machine.ram[0x1FF0u - MB_RAM_BASE] = 0x08u;
    g_machine.ram[0x1FF1u - MB_RAM_BASE] = 0x10u;
    g_machine.ram[0x1FF2u - MB_RAM_BASE] = 0x05u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x04u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(6u, cost);
    TEST_ASSERT_EQ(0x100Au, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x1FF3u, g_machine.cpu.sp);
    return 0;
}

/* CALL [hhll] reads the low byte at hhll and the high byte at hhll+1. */
static int test_call_indirect_high_byte(void)
{
    static const uint8_t call[] = { 0xFBu, 0x00u, 0x11u };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, call, sizeof(call));
    /* Low at $1100, high at $1101; a sentinel at $10FF catches hhll-1. */
    g_machine.ram[0x10FFu - MB_RAM_BASE] = 0xAAu;
    g_machine.ram[0x1100u - MB_RAM_BASE] = 0x08u;
    g_machine.ram[0x1101u - MB_RAM_BASE] = 0x10u;
    g_machine.cpu.ep = 0x00u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x05u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(8u, cost);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    /* The pushed return address is the PC after the three opcode bytes. */
    TEST_ASSERT_EQ(0x1FEDu, g_machine.cpu.sp);
    TEST_ASSERT_EQ(0x03u, peek(0x1FEDu));
    TEST_ASSERT_EQ(0x10u, peek(0x1FEEu));
    TEST_ASSERT_EQ(0x02u, peek(0x1FEFu));
    return 0;
}

/* JP [kk] (FD kk) reads the vector at 00kk/00kk+1 and sets CB <- NB. */
static int test_jp_indirect_bank(void)
{
    static const uint8_t jp[] = { 0xFDu, 0x30u };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, jp, sizeof(jp));
    g_bios[0x30] = 0x08u;
    g_bios[0x31] = 0x10u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x05u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(4u, cost);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x1FF0u, g_machine.cpu.sp);
    return 0;
}

/* JP HL (F4) jumps to HL and sets CB <- NB. */
static int test_jp_hl_bank(void)
{
    static const uint8_t jp_hl[] = { 0xF4u };
    mb_fault fault;
    uint32_t cost = 0u;

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, jp_hl, sizeof(jp_hl));
    g_machine.cpu.h = 0x10u;
    g_machine.cpu.l = 0x08u;
    g_machine.cpu.cb = 0x02u;
    g_machine.cpu.nb = 0x05u;

    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    return 0;
}

/* An unreadable exception stack records an illegal access, not a crash. */
static int test_exception_stack_fault(void)
{
    mb_fault fault;
    uint32_t cost = 0u;
    bool delivered = false;

    TEST_ASSERT_EQ(0, setup());
    g_machine.cpu.sp = 0x0000u; /* pre-decrement wraps to the unmapped $FFFF */
    inject(0x20u, 0u);

    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS,
                   mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus, &fault,
                                      &cost, &delivered));
    TEST_ASSERT_TRUE(!delivered);
    TEST_ASSERT_TRUE(fault.has_address);
    TEST_ASSERT_TRUE(!fault.is_fetch);
    TEST_ASSERT_EQ(0xFFFFu, fault.address);
    TEST_ASSERT_TRUE(g_machine.cpu.irq_pending);
    return 0;
}

/*
 * Protected interval after LD NB: a request latched after the write is
 * deferred until the following instruction completes, survives a budget stop
 * and then enters the handler in the NB bank. The handler is at PC $8000;
 * the old CB = 1 would fetch the undefined $7C at $8000, while CB = 5 fetches
 * the NOP at $28000.
 */
static int test_protected_after_ld_nb(void)
{
    static const uint8_t code[] = {
        0xCEu, 0xC4u, 0x05u, /* LD NB,#5 */
        0xFFu,               /* NOP (the following instruction) */
        0xFFu,               /* NOP */
        0xCEu, 0xAEu         /* HALT */
    };

    TEST_ASSERT_EQ(0, setup_full());
    poke(0x1000u, code, sizeof(code));
    g_bios[0x20] = 0x00u;
    g_bios[0x21] = 0x80u;         /* handler PC = $8000 */
    g_full_cart[0x8000] = 0x7Cu;  /* undefined in the old bank */
    g_full_cart[0x28000] = 0xFFu; /* NOP in bank 5 */
    g_machine.cpu.cb = 0x01u;
    g_machine.cpu.nb = 0x01u;
    g_machine.cpu.sc = 0xC0u;

    /* Step only LD NB; the protected flag is set. */
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(4u, g_machine.cpu.cycles);
    TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);

    /* The request arrives after the write. */
    mb_machine_inject_irq(&g_machine, 0x20u, 0u);

    /* One following instruction executes; the request is not accepted yet. */
    g_machine.budget = 6u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(6u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x1004u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);
    TEST_ASSERT_TRUE(g_machine.cpu.irq_pending);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_deferred);

    /* A later run accepts it and the handler runs in bank 5. */
    g_machine.budget = 14u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(14u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x8001u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x05u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x00u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_pending);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, g_machine.fault.reason);
    return 0;
}

/* The same one-boundary deferral after LD SC,#nn. */
static int test_protected_after_ld_sc(void)
{
    static const uint8_t code[] = {
        0x9Fu, 0x40u, /* LD SC,#$40 */
        0xFFu,        /* NOP (the following instruction) */
        0xCEu, 0xAEu  /* HALT */
    };
    static const uint8_t nop[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, code, sizeof(code));
    poke(0x1008u, nop, sizeof(nop));
    g_bios[0x20] = 0x08u;
    g_bios[0x21] = 0x10u; /* handler PC = $1008 */
    g_machine.cpu.cb = 0x01u;
    g_machine.cpu.nb = 0x03u;
    g_machine.cpu.sc = 0xC0u;

    g_machine.budget = 3u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc);

    mb_machine_inject_irq(&g_machine, 0x20u, 1u); /* IRQ2 -> 01 */

    g_machine.budget = 5u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1003u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);
    TEST_ASSERT_TRUE(g_machine.cpu.irq_pending);

    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(13u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x1009u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x03u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* Every documented NB/SC writer sets the protected flag. */
static int test_protected_sc_forms(void)
{
    static const struct {
        uint8_t op;
        uint8_t imm;
    } forms[] = {
        { 0x9Cu, 0x0Fu }, /* AND SC,#nn */
        { 0x9Du, 0x0Fu }, /* OR SC,#nn */
        { 0x9Eu, 0x0Fu }, /* XOR SC,#nn */
        { 0x9Fu, 0x40u }  /* LD SC,#nn */
    };
    static const uint8_t push_pop[] = { 0xA7u, 0xAFu }; /* PUSH SC; POP SC */
    static const uint8_t rete[] = { 0xF9u };
    size_t i;

    for (i = 0u; i < sizeof(forms) / sizeof(forms[0]); i++) {
        uint8_t code[2];
        mb_fault fault;
        uint32_t cost = 0u;

        TEST_ASSERT_EQ(0, setup());
        code[0] = forms[i].op;
        code[1] = forms[i].imm;
        poke(0x1000u, code, sizeof(code));
        g_machine.cpu.sc = 0xFFu;
        TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
        TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    }

    {
        mb_fault fault;
        uint32_t cost = 0u;

        TEST_ASSERT_EQ(0, setup());
        poke(0x1000u, push_pop, sizeof(push_pop));
        TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost)); /* PUSH SC */
        TEST_ASSERT_TRUE(!g_machine.cpu.irq_deferred);
        TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost)); /* POP SC */
        TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    }

    {
        mb_fault fault;
        uint32_t cost = 0u;

        TEST_ASSERT_EQ(0, setup());
        poke(0x1000u, rete, sizeof(rete));
        g_machine.ram[0x1FF0u - MB_RAM_BASE] = 0x40u;
        g_machine.ram[0x1FF1u - MB_RAM_BASE] = 0x08u;
        g_machine.ram[0x1FF2u - MB_RAM_BASE] = 0x10u;
        g_machine.ram[0x1FF3u - MB_RAM_BASE] = 0x05u;
        TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
        TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    }
    return 0;
}

/*
 * The declared acceptance cost excludes the handler's first fetch. The
 * service call charges exactly MB_EXCEPTION_ENTRY_BUS_CYCLES, then the
 * handler's first instruction adds its own documented cost (NOP = 2), so the
 * fetch is never double-counted.
 */
static int test_exception_cost_excludes_handler_fetch(void)
{
    static const uint8_t nop[] = { 0xFFu };
    mb_fault fault;
    uint32_t cost = 0u;
    bool delivered = false;

    TEST_ASSERT_EQ(6u, MB_EXCEPTION_ENTRY_BUS_CYCLES);
    TEST_ASSERT_EQ(0, setup());
    poke(0x1008u, nop, sizeof(nop));
    g_bios[0x20] = 0x08u;
    g_bios[0x21] = 0x10u; /* handler PC = $1008 */
    g_machine.cpu.sc = 0xC0u;
    inject(0x20u, 0u);

    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE,
                   mb_cpu_service_irq(&g_machine.cpu, &g_machine.bus, &fault,
                                      &cost, &delivered));
    TEST_ASSERT_TRUE(delivered);
    TEST_ASSERT_EQ(MB_EXCEPTION_ENTRY_BUS_CYCLES, cost);
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);

    /* The handler's first instruction pays its own documented 2 cycles. */
    TEST_ASSERT_EQ(MB_STOP_NONE, step_one(&fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x1009u, g_machine.cpu.pc);
    return 0;
}

/*
 * The protected interval after an SC ALU write (AND SC,#nn) defers a request
 * latched after that write until the following instruction has completed.
 */
static int test_protected_after_sc_alu(void)
{
    static const uint8_t code[] = {
        0x9Cu, 0x40u, /* AND SC,#$40 */
        0xFFu,        /* NOP (the following instruction) */
        0xCEu, 0xAEu  /* HALT */
    };
    static const uint8_t nop[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, code, sizeof(code));
    poke(0x1008u, nop, sizeof(nop));
    g_bios[0x20] = 0x08u;
    g_bios[0x21] = 0x10u; /* handler PC = $1008 */
    g_machine.cpu.cb = 0x01u;
    g_machine.cpu.nb = 0x03u;
    g_machine.cpu.sc = 0xC0u;

    /* Step only AND SC; the protected flag is set. */
    g_machine.budget = 3u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_TRUE(g_machine.cpu.irq_deferred);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc);

    /* The request arrives after the ALU write. */
    mb_machine_inject_irq(&g_machine, 0x20u, 1u); /* IRQ2 -> 01 */

    /* One following instruction executes; the request is not accepted yet. */
    g_machine.budget = 5u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1003u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);
    TEST_ASSERT_TRUE(g_machine.cpu.irq_pending);
    TEST_ASSERT_TRUE(!g_machine.cpu.irq_deferred);

    /* A later run accepts it in the NB bank. */
    g_machine.budget = 13u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(13u, g_machine.cpu.cycles);
    TEST_ASSERT_EQ(0x1009u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x03u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x40u, g_machine.cpu.sc & 0xC0u);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    return 0;
}

/* HALT idle advances by the documented cost until the budget stops it. */
static int test_halt_idle_advances(void)
{
    static const uint8_t code[] = { 0xCEu, 0xAEu }; /* HALT */

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, code, sizeof(code));
    g_machine.budget = 20u;

    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                   mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(21u, g_machine.cpu.cycles); /* 3 + 6 idle ticks of 3 */
    TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);
    TEST_ASSERT_TRUE(g_machine.cpu.halted);
    return 0;
}

/* HALT and SLP idle accept a pending interrupt and clear the idle state. */
static int test_halt_and_slp_wake(void)
{
    static const uint8_t halt[] = { 0xCEu, 0xAEu };
    static const uint8_t slp[] = { 0xCEu, 0xAFu };
    static const uint8_t nop[] = { 0xFFu };
    const uint8_t *code[2];
    size_t i;

    code[0] = halt;
    code[1] = slp;
    for (i = 0u; i < 2u; i++) {
        TEST_ASSERT_EQ(0, setup());
        poke(0x1000u, code[i], 2u);
        poke(0x1008u, nop, sizeof(nop));
        g_bios[0x20] = 0x08u;
        g_bios[0x21] = 0x10u;
        g_machine.cpu.cb = 0x01u;
        g_machine.cpu.nb = 0x02u;
        g_machine.cpu.sc = 0xC0u;

        g_machine.budget = 3u;
        TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                       mb_machine_run(&g_machine));
        TEST_ASSERT_TRUE(g_machine.cpu.halted);
        TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);

        mb_machine_inject_irq(&g_machine, 0x20u, 2u); /* IRQ3 -> 10 */
        g_machine.budget = 11u;
        TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED,
                       mb_machine_run(&g_machine));
        TEST_ASSERT_EQ(11u, g_machine.cpu.cycles);
        TEST_ASSERT_EQ(0x1009u, g_machine.cpu.pc);
        TEST_ASSERT_EQ(0x02u, g_machine.cpu.cb);
        TEST_ASSERT_EQ(0x80u, g_machine.cpu.sc & 0xC0u);
        TEST_ASSERT_EQ(2u, g_machine.cpu.irq_level);
        TEST_ASSERT_TRUE(!g_machine.cpu.halted);
    }
    return 0;
}

/*
 * The PM controller's CB == NB acceptance gate: a selected vector waits while
 * the banks differ, then a taken branch syncs CB <- NB and releases it at the
 * following boundary. This is the Phase 6 controller gate, not the CPU entry.
 */
static int test_controller_gate_until_branch(void)
{
    static const uint8_t code[] = { 0xFFu, 0xFFu, 0xF1u, 0x01u, 0xFFu };
    static const uint8_t nop[] = { 0xFFu };

    TEST_ASSERT_EQ(0, setup());
    poke(0x1000u, code, sizeof(code));
    poke(0x1008u, nop, sizeof(nop));
    g_bios[0x06] = 0x08u;
    g_bios[0x07] = 0x10u; /* vector 0x06 -> handler $1008 */
    g_machine.cpu.cb = 0x01u;
    g_machine.cpu.nb = 0x02u;
    g_machine.cpu.sc = 0x00u;
    g_machine.cpu.irq_level = 0u;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&g_machine.bus, MB_IRQ_PRIORITY_ADDR, 0x40u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&g_machine.bus, MB_IRQ_ENABLE_ADDR, 0x80u));
    mb_irq_raise(&g_machine.irq, 0x06u);

    /* CB != NB: two NOPs run and the factor stays latched. */
    g_machine.budget = 4u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1002u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x01u, g_machine.cpu.cb);
    TEST_ASSERT_TRUE(mb_irq_pending(&g_machine.irq, 0x06u));

    /* JRS +1 is taken at $1002; the next boundary accepts the vector. */
    g_machine.budget = 12u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));
    TEST_ASSERT_EQ(0x1008u, g_machine.cpu.pc);
    TEST_ASSERT_EQ(0x02u, g_machine.cpu.cb);
    TEST_ASSERT_EQ(0x02u, g_machine.cpu.nb);
    TEST_ASSERT_EQ(1u, g_machine.cpu.irq_level);
    TEST_ASSERT_EQ(12u, g_machine.cpu.cycles);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_exception_entry_push_order();
    failures += test_vector_addresses();
    failures += test_i0_i1_levels();
    failures += test_ret_restore();
    failures += test_rete_restore();
    failures += test_rets_restore();
    failures += test_call_indirect_high_byte();
    failures += test_jp_indirect_bank();
    failures += test_jp_hl_bank();
    failures += test_exception_stack_fault();
    failures += test_protected_after_ld_nb();
    failures += test_protected_after_ld_sc();
    failures += test_protected_sc_forms();
    failures += test_exception_cost_excludes_handler_fetch();
    failures += test_protected_after_sc_alu();
    failures += test_halt_idle_advances();
    failures += test_halt_and_slp_wake();
    failures += test_controller_gate_until_branch();

    if (failures != 0) {
        fprintf(stderr, "FAIL: exception suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: exception entry, vector, bank and return forms\n");
    return 0;
}

TEST_MAIN(run_tests)
