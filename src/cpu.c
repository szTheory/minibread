/*
 * Provenance: instruction encodings and bus-cycle counts in this file are
 * derived from documented facts in the Epson S1C88 Core CPU Manual
 * (MF658-05, 2001). No manual text or tables were copied. PokeMini and
 * SameBoy were read for behavior and structure only; no code was copied.
 *
 * Facts are taken from the manual: the "Cycle" column of section 4.3.3 is
 * a bus-cycle count (section 3.1.1); every 16-bit operand is stored low
 * byte first; dd, rr and qqrr are signed displacements; a taken branch
 * copies NB into CB and a not-taken conditional branch copies CB into NB
 * (section 2.3.4); the stack pre-decrements on push and post-increments
 * on pop (section 2.4.3).
 *
 * Data-page naming: manual section 2.4.2 (p. 18, Fig. 2.4.2.1) assigns EP
 * to [HL], [BR:ll], [hhll] and the absolute forms, XP to IX and YP to IY.
 * The community "I" page is the EP register, not a separate register; there
 * is no `i` field. The alias table in include/minibread/profile.h records
 * the full mapping (BR = N, EP = I, IX = X, IY = Y, CB = V, NB = U, SC = F,
 * CC = E).
 *
 * The D (decimal) and U (unpack) flags are the 8-bit arithmetic modes of
 * section 2.2.5. D performs BCD correction; U performs one-digit base-10
 * arithmetic on the low nibble and zeroes the high nibble. Both apply to
 * ADD, ADC, SUB, SBC and NEG; CP does not carry the manual's decimal/unpack
 * marker, so it never adjusts. D and U are preserved by every instruction
 * that does not explicitly write SC.
 *
 * The decoder stays a switch/family decoder (CONTEXT decision D-02). Every
 * valid first-byte cell has an arm; a cell the fact table marks undefined,
 * or a valid cell whose family lands in a default arm, records
 * unsupported_opcode with the bytes fetched so far and the instruction PC.
 * The generated fact table supplies every cost; no cost literal is added
 * here.
 */

#include "minibread/cpu.h"
#include "minibread/bus.h"
#include "minibread/profile.h"

#include <string.h>

/*
 * The generated fact table. tools/gen-spec.c derives it from the original,
 * cited tools/isa/s1c88_spec.inc; the Makefile makes this object depend on the
 * generated file so a stale table cannot be compiled.
 */
#include "isa_spec.inc"

#define MB_FLAG_MASK                                                    \
    (MB_SC_FLAG_Z | MB_SC_FLAG_C | MB_SC_FLAG_V | MB_SC_FLAG_N)

/*
 * External exception acceptance cost. The declared profile constant
 * MB_EXCEPTION_ENTRY_BUS_CYCLES excludes the handler's first fetch, which is
 * charged as that instruction's own cost (include/minibread/profile.h, manual
 * section 3.5.4).
 */

typedef struct {
    mb_cpu *cpu;
    mb_bus *bus;
    mb_fault *fault;
    uint16_t instr;
    uint8_t opcode[4]; /* bytes fetched so far, for a fault record */
    uint8_t opcode_len;
} mb_exec_ctx;

/* --- Register helpers ------------------------------------------------- */

static uint8_t read_reg8(const mb_cpu *cpu, uint8_t code)
{
    switch (code) {
    case 0u:
        return cpu->a;
    case 1u:
        return cpu->b;
    case 2u:
        return cpu->l;
    default:
        return cpu->h;
    }
}

static void write_reg8(mb_cpu *cpu, uint8_t code, uint8_t value)
{
    switch (code) {
    case 0u:
        cpu->a = value;
        break;
    case 1u:
        cpu->b = value;
        break;
    case 2u:
        cpu->l = value;
        break;
    default:
        cpu->h = value;
        break;
    }
}

static uint16_t read_ba(const mb_cpu *cpu)
{
    return (uint16_t)(((uint16_t)cpu->b << 8) | (uint16_t)cpu->a);
}

static void write_ba(mb_cpu *cpu, uint16_t value)
{
    cpu->a = (uint8_t)(value & 0xFFu);
    cpu->b = (uint8_t)(value >> 8);
}

static uint16_t read_hl(const mb_cpu *cpu)
{
    return (uint16_t)(((uint16_t)cpu->h << 8) | (uint16_t)cpu->l);
}

static void write_hl(mb_cpu *cpu, uint16_t value)
{
    cpu->l = (uint8_t)(value & 0xFFu);
    cpu->h = (uint8_t)(value >> 8);
}

/* rr code: 0 BA, 1 HL, 2 IX, 3 IY. */
static uint16_t read_reg16(const mb_cpu *cpu, uint8_t code)
{
    switch (code) {
    case 0u:
        return read_ba(cpu);
    case 1u:
        return read_hl(cpu);
    case 2u:
        return cpu->ix;
    default:
        return cpu->iy;
    }
}

static void write_reg16(mb_cpu *cpu, uint8_t code, uint16_t value)
{
    switch (code) {
    case 0u:
        write_ba(cpu, value);
        break;
    case 1u:
        write_hl(cpu, value);
        break;
    case 2u:
        cpu->ix = value;
        break;
    default:
        cpu->iy = value;
        break;
    }
}

/* --- Fault recording -------------------------------------------------- */

static mb_stop_reason record_illegal(mb_exec_ctx *ctx, uint32_t addr,
                                     bool is_fetch, mb_fault_kind kind)
{
    ctx->fault->reason = MB_STOP_ILLEGAL_ACCESS;
    ctx->fault->kind = kind;
    ctx->fault->step_index = ctx->cpu->step_index;
    ctx->fault->instr_pc = ctx->instr;
    ctx->fault->opcode[0] = ctx->opcode[0];
    ctx->fault->opcode[1] = ctx->opcode[1];
    ctx->fault->opcode[2] = ctx->opcode[2];
    ctx->fault->opcode[3] = ctx->opcode[3];
    ctx->fault->opcode_len = ctx->opcode_len;
    ctx->fault->address = addr;
    ctx->fault->has_address = true;
    ctx->fault->is_fetch = is_fetch;
#ifdef MB_TEST_MUTATE_FAULT_BANK
    /* Test-only mutant: omit the code bank from the fault record. */
    ctx->fault->code_bank = 0u;
#else
    ctx->fault->code_bank = ctx->cpu->cb;
#endif
    return MB_STOP_ILLEGAL_ACCESS;
}

static mb_stop_reason record_unsupported(mb_exec_ctx *ctx)
{
    ctx->fault->reason = MB_STOP_UNSUPPORTED_OPCODE;
    ctx->fault->kind = MB_FAULT_UNSUPPORTED;
    ctx->fault->step_index = ctx->cpu->step_index;
    ctx->fault->instr_pc = ctx->instr;
    ctx->fault->opcode[0] = ctx->opcode[0];
    ctx->fault->opcode[1] = ctx->opcode[1];
    ctx->fault->opcode[2] = ctx->opcode[2];
    ctx->fault->opcode[3] = ctx->opcode[3];
    ctx->fault->opcode_len = ctx->opcode_len;
    /*
     * An undefined or unimplemented cell is still an instruction fetch at
     * the instruction PC, so it carries the same fetch effective address as
     * any other fetch fault (manual section 2.3.2).
     */
    ctx->fault->address = ctx->instr;
    ctx->fault->has_address = true;
    ctx->fault->is_fetch = true;
#ifdef MB_TEST_MUTATE_FAULT_BANK
    /* Test-only mutant: omit the code bank from the fault record. */
    ctx->fault->code_bank = 0u;
#else
    ctx->fault->code_bank = ctx->cpu->cb;
#endif
    return MB_STOP_UNSUPPORTED_OPCODE;
}

static mb_stop_reason record_zero_division(mb_exec_ctx *ctx)
{
    ctx->fault->reason = MB_STOP_ZERO_DIVISION;
    ctx->fault->kind = MB_FAULT_EXCEPTION;
    ctx->fault->step_index = ctx->cpu->step_index;
    ctx->fault->instr_pc = ctx->instr;
    ctx->fault->opcode[0] = ctx->opcode[0];
    ctx->fault->opcode[1] = ctx->opcode[1];
    ctx->fault->opcode[2] = ctx->opcode[2];
    ctx->fault->opcode[3] = ctx->opcode[3];
    ctx->fault->opcode_len = ctx->opcode_len;
    ctx->fault->address = ctx->instr;
    ctx->fault->has_address = true;
    ctx->fault->is_fetch = true;
#ifdef MB_TEST_MUTATE_FAULT_BANK
    /* Test-only mutant: omit the code bank from the fault record. */
    ctx->fault->code_bank = 0u;
#else
    ctx->fault->code_bank = ctx->cpu->cb;
#endif
    return MB_STOP_ZERO_DIVISION;
}

/* --- Bus helpers ------------------------------------------------------ */

static bool read8(mb_exec_ctx *ctx, uint32_t addr, uint8_t *out)
{
    if (mb_bus_read8(ctx->bus, addr, out) != MB_BUS_OK) {
        (void)record_illegal(ctx, addr, false, MB_FAULT_DATA_READ);
        return false;
    }
    return true;
}

static bool write8(mb_exec_ctx *ctx, uint32_t addr, uint8_t value)
{
    if (mb_bus_write8(ctx->bus, addr, value) != MB_BUS_OK) {
        (void)record_illegal(ctx, addr, false, MB_FAULT_DATA_WRITE);
        return false;
    }
    return true;
}

static bool read16(mb_exec_ctx *ctx, uint32_t addr, uint16_t *out)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    if (!read8(ctx, addr, &lo)) {
        return false;
    }
    if (!read8(ctx, addr + 1u, &hi)) {
        return false;
    }
    *out = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    return true;
}

static bool write16(mb_exec_ctx *ctx, uint32_t addr, uint16_t value)
{
    if (!write8(ctx, addr, (uint8_t)(value & 0xFFu))) {
        return false;
    }
    return write8(ctx, addr + 1u, (uint8_t)(value >> 8));
}

/*
 * Code-bank composition (manual section 2.3.2, Fig. 2.3.2.1). The common area
 * $0000-$7FFF is fixed to bank 0; only the bank area composes CB with the low
 * 15 PC bits.
 */
static uint32_t mb_cpu_code_addr(const mb_cpu *cpu)
{
    if (cpu->pc < MB_CODE_AREA_BASE) {
        return (uint32_t)cpu->pc;
    }
#ifdef MB_TEST_MUTATE_CODEBANK
    /* Test-only mutant: the pre-banking (CB << 16) | PC formula. */
    return ((uint32_t)cpu->cb << 16) | (uint32_t)cpu->pc;
#else
    return ((uint32_t)cpu->cb << MB_CODE_BANK_SHIFT) |
           ((uint32_t)cpu->pc & (MB_CODE_AREA_BASE - 1u));
#endif
}

/*
 * An instruction fetch records the byte in the fault context so a later
 * fault carries the full instruction. A fetch fault records is_fetch and
 * lets the report compose the code bank; every data access already passes a
 * 24-bit composed address.
 */
static bool fetch8(mb_exec_ctx *ctx, uint8_t *out)
{
    uint8_t value = 0u;

    if (mb_bus_read8(ctx->bus, mb_cpu_code_addr(ctx->cpu), &value) !=
        MB_BUS_OK) {
        (void)record_illegal(ctx, ctx->cpu->pc, true, MB_FAULT_FETCH);
        return false;
    }
    if (ctx->opcode_len < 4u) {
        ctx->opcode[ctx->opcode_len] = value;
    }
    ctx->opcode_len++;
    ctx->cpu->pc++;
    *out = value;
    return true;
}

/* Every 16-bit operand is low byte first. */
static bool fetch16(mb_exec_ctx *ctx, uint16_t *out)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    if (!fetch8(ctx, &lo)) {
        return false;
    }
    if (!fetch8(ctx, &hi)) {
        return false;
    }
    *out = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    return true;
}

/*
 * The declared stack page extends the 16-bit SP to the full bus address, the
 * same page-register pattern used for EP/XP/YP. MB_STACK_PAGE is zero in the
 * declared profile, so the composed address equals SP.
 */
static uint32_t stack_addr(const mb_cpu *cpu)
{
    return ((uint32_t)MB_STACK_PAGE << 16) | (uint32_t)cpu->sp;
}

/* The stack pre-decrements on push and post-increments on pop. */
static bool push8(mb_exec_ctx *ctx, uint8_t value)
{
#ifdef MB_TEST_MUTATE_STACK
    /* Test-only mutant: post-increment instead of pre-decrement. */
    ctx->cpu->sp++;
#else
    ctx->cpu->sp--;
#endif
    return write8(ctx, stack_addr(ctx->cpu), value);
}

/* Push high byte then low byte so a later pop16 yields low then high. */
static bool push16(mb_exec_ctx *ctx, uint16_t value)
{
    if (!push8(ctx, (uint8_t)(value >> 8))) {
        return false;
    }
    return push8(ctx, (uint8_t)(value & 0xFFu));
}

static bool pop8(mb_exec_ctx *ctx, uint8_t *out)
{
    if (!read8(ctx, stack_addr(ctx->cpu), out)) {
        return false;
    }
    ctx->cpu->sp++;
    return true;
}

static bool pop16(mb_exec_ctx *ctx, uint16_t *out)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    if (!pop8(ctx, &lo)) {
        return false;
    }
    if (!pop8(ctx, &hi)) {
        return false;
    }
    *out = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    return true;
}

/*
 * Exception frame push order (manual section 2.4.3 p. 19, Fig. 2.4.3.3):
 * CB, then PC(H), then PC(L), then SC. SP pre-decrements on every push, so
 * the final stack bytes from SP upward are SC, PC(L), PC(H), CB.
 */
static bool push_exception_frame(mb_exec_ctx *ctx)
{
    if (!push8(ctx, ctx->cpu->cb)) {
        return false;
    }
    if (!push16(ctx, ctx->cpu->pc)) {
        return false;
    }
#ifdef MB_TEST_MUTATE_IRQ_SC
    /* Test-only mutant: omit the SC push from the exception frame. */
    return true;
#else
    return push8(ctx, ctx->cpu->sc);
#endif
}

mb_stop_reason mb_cpu_service_irq(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                                  uint32_t *cost_out, bool *delivered)
{
    mb_exec_ctx ctx;
    uint16_t target = 0u;
    bool deferred;

    *cost_out = 0u;
    *delivered = false;
    if (!cpu->irq_pending && !cpu->irq_deferred) {
        return MB_STOP_NONE;
    }
    memset(fault, 0, sizeof(*fault));
    ctx.cpu = cpu;
    ctx.bus = bus;
    ctx.fault = fault;
    ctx.instr = cpu->pc;
    ctx.opcode[0] = 0u;
    ctx.opcode[1] = 0u;
    ctx.opcode[2] = 0u;
    ctx.opcode[3] = 0u;
    ctx.opcode_len = 0u;
    fault->instr_pc = ctx.instr;

    /*
     * Capture and clear the protected-interval flag at every boundary. An
     * instruction that wrote NB or SC set it; the interrupt generated during
     * that instruction is deferred until after the following instruction
     * (manual section 3.5.3 p. 27).
     */
    deferred = cpu->irq_deferred;
    cpu->irq_deferred = false;

    if (deferred || !cpu->irq_pending) {
        return MB_STOP_NONE;
    }

    if (!push_exception_frame(&ctx)) {
        /* The failing push is an exception-entry failure, not a data fault. */
        fault->kind = MB_FAULT_EXCEPTION;
        return MB_STOP_ILLEGAL_ACCESS;
    }
    if (!read16(&ctx, (uint32_t)cpu->irq_request.vector, &target)) {
        fault->kind = MB_FAULT_EXCEPTION;
        return MB_STOP_ILLEGAL_ACCESS;
    }

    cpu->pc = target;
    cpu->cb = cpu->nb;
    cpu->irq_level = (uint8_t)(cpu->irq_request.level & 0x03u);
    cpu->sc = (uint8_t)((cpu->sc & 0x3Fu) |
                        (uint8_t)(cpu->irq_level << 6));
    cpu->irq_pending = false;
    cpu->halted = false;
    cpu->sleeping = false;
    *cost_out = MB_EXCEPTION_ENTRY_BUS_CYCLES;
    *delivered = true;
    return MB_STOP_NONE;
}

/*
 * Address composition. In MODEL2/3 the page registers extend the 16-bit
 * pointer: EP for [HL], [BR:ll] and [hhll], XP for IX, YP for IY
 * (sections 2.4.2 and 4.1).
 */
static uint32_t addr_br_ll(const mb_cpu *cpu, uint8_t ll)
{
    return ((uint32_t)cpu->ep << 16) | ((uint32_t)cpu->br << 8) |
           (uint32_t)ll;
}

static uint32_t addr_hl(const mb_cpu *cpu)
{
    return ((uint32_t)cpu->ep << 16) | ((uint32_t)cpu->h << 8) |
           (uint32_t)cpu->l;
}

static uint32_t addr_hhll(const mb_cpu *cpu, uint16_t hhll)
{
    return ((uint32_t)cpu->ep << 16) | (uint32_t)hhll;
}

static uint32_t addr_ix_dd(const mb_cpu *cpu, uint8_t dd)
{
    uint16_t base = (uint16_t)(cpu->ix + (uint16_t)(int8_t)dd);
    return ((uint32_t)cpu->xp << 16) | (uint32_t)base;
}

static uint32_t addr_iy_dd(const mb_cpu *cpu, uint8_t dd)
{
    uint16_t base = (uint16_t)(cpu->iy + (uint16_t)(int8_t)dd);
    return ((uint32_t)cpu->yp << 16) | (uint32_t)base;
}

static uint32_t addr_ix(const mb_cpu *cpu)
{
    return ((uint32_t)cpu->xp << 16) | (uint32_t)cpu->ix;
}

static uint32_t addr_iy(const mb_cpu *cpu)
{
    return ((uint32_t)cpu->yp << 16) | (uint32_t)cpu->iy;
}

/* [IX+L] and [IY+L]: the low byte of HL is added to the index register. */
static uint32_t addr_ix_l(const mb_cpu *cpu)
{
    return ((uint32_t)cpu->xp << 16) | (uint32_t)(uint16_t)(cpu->ix + cpu->l);
}

static uint32_t addr_iy_l(const mb_cpu *cpu)
{
    return ((uint32_t)cpu->yp << 16) | (uint32_t)(uint16_t)(cpu->iy + cpu->l);
}

/* [SP+dd]: the stack page extends SP (MB_STACK_PAGE is zero in this profile). */
static uint32_t addr_sp_dd(const mb_cpu *cpu, uint8_t dd)
{
    uint16_t base = (uint16_t)(cpu->sp + (uint16_t)(int8_t)dd);

    return ((uint32_t)MB_STACK_PAGE << 16) | (uint32_t)base;
}

/* --- Flag helpers ----------------------------------------------------- */

/* Z, C, V and N are the arithmetic result flags; D, U and I0/I1 survive. */
static void apply_arith_flags(mb_cpu *cpu, uint8_t flags)
{
    cpu->sc = (uint8_t)((cpu->sc & (uint8_t)~MB_FLAG_MASK) |
                        (flags & MB_FLAG_MASK));
}

/* AND, OR, XOR, BIT, CPL and SWAP affect only Z and N (section 4.3.3). */
static void apply_zn(mb_cpu *cpu, uint8_t result)
{
    uint8_t sc = (uint8_t)(cpu->sc &
                           (uint8_t)~(MB_SC_FLAG_Z | MB_SC_FLAG_N));
    if (result == 0u) {
        sc |= MB_SC_FLAG_Z;
    }
    if ((result & 0x80u) != 0u) {
        sc |= MB_SC_FLAG_N;
    }
    cpu->sc = sc;
}

/* INC and DEC affect only Z (section 4.3.3). */
static void apply_z(mb_cpu *cpu, uint8_t result)
{
    if (result == 0u) {
        cpu->sc |= MB_SC_FLAG_Z;
    } else {
        cpu->sc &= (uint8_t)~MB_SC_FLAG_Z;
    }
}

/*
 * Shift and rotate flags: clear the flags named in clear_mask and set the
 * flags named in flags. Bits in neither are preserved, so V stays put for
 * SLL/SRL/RL/RLC/RR/RRC and D/U always survive.
 */
static void apply_shift_flags(mb_cpu *cpu, uint8_t flags, uint8_t clear_mask)
{
    uint8_t sc = (uint8_t)(cpu->sc & (uint8_t)~(clear_mask | flags));

    cpu->sc = (uint8_t)(sc | flags);
}

static uint8_t add_flags(uint8_t a, uint8_t b, uint8_t carry)
{
    uint16_t sum = (uint16_t)a + (uint16_t)b + (uint16_t)carry;
    uint8_t result = (uint8_t)sum;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= MB_SC_FLAG_Z;
    }
    if (sum > 0xFFu) {
        flags |= MB_SC_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= MB_SC_FLAG_N;
    }
    if (((a ^ result) & (b ^ result) & 0x80u) != 0u) {
        flags |= MB_SC_FLAG_V;
    }
    return flags;
}

static uint8_t sub_flags(uint8_t a, uint8_t b, uint8_t borrow)
{
    int difference = (int)a - (int)b - (int)borrow;
    uint8_t result = (uint8_t)difference;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= MB_SC_FLAG_Z;
    }
    if (difference < 0) {
        flags |= MB_SC_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= MB_SC_FLAG_N;
    }
    if (((a ^ b) & (a ^ result) & 0x80u) != 0u) {
        flags |= MB_SC_FLAG_V;
    }
    return flags;
}

static uint8_t add16_flags(uint16_t a, uint16_t b, uint8_t carry)
{
    uint32_t sum = (uint32_t)a + (uint32_t)b + (uint32_t)carry;
    uint16_t result = (uint16_t)sum;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= MB_SC_FLAG_Z;
    }
    if (sum > 0xFFFFu) {
        flags |= MB_SC_FLAG_C;
    }
    if ((result & 0x8000u) != 0u) {
        flags |= MB_SC_FLAG_N;
    }
    if (((a ^ result) & (b ^ result) & 0x8000u) != 0u) {
        flags |= MB_SC_FLAG_V;
    }
    return flags;
}

static uint8_t sub16_flags(uint16_t a, uint16_t b, uint8_t borrow)
{
    int32_t difference = (int32_t)a - (int32_t)b - (int32_t)borrow;
    uint16_t result = (uint16_t)difference;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= MB_SC_FLAG_Z;
    }
    if (difference < 0) {
        flags |= MB_SC_FLAG_C;
    }
    if ((result & 0x8000u) != 0u) {
        flags |= MB_SC_FLAG_N;
    }
    if (((a ^ b) & (a ^ result) & 0x8000u) != 0u) {
        flags |= MB_SC_FLAG_V;
    }
    return flags;
}

/*
 * 8-bit addition with the manual's D and U modes (section 2.2.5). U wins
 * when both are set: the manual's combined examples are one-digit base-10
 * arithmetic with the high nibble zeroed. Returns the result and updates
 * Z/C/V/N; D and U survive.
 */
static uint8_t alu8_add(mb_cpu *cpu, uint8_t a, uint8_t b, uint8_t carry)
{
    uint8_t flags = 0u;
    uint8_t result;
    bool u_mode = (cpu->sc & MB_SC_FLAG_U) != 0u;
    bool d_mode = (cpu->sc & MB_SC_FLAG_D) != 0u;

#ifdef MB_TEST_MUTATE_U
    u_mode = false;
#endif
#ifdef MB_TEST_MUTATE_D
    d_mode = false;
#endif
    if (u_mode) {
        unsigned a4 = (unsigned)(a & 0x0Fu);
        unsigned b4 = (unsigned)(b & 0x0Fu);
        unsigned sum = a4 + b4 + (unsigned)carry;
        unsigned raw = sum & 0x0Fu;

        result = (uint8_t)(sum % 10u);
        if (sum >= 10u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        /* The manual's U-mode examples leave N clear for digits 8/9;
         * the concrete instruction pages win over the prose bit-3 note. */
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        if ((((a4 ^ raw) & (b4 ^ raw)) & 0x08u) != 0u) {
            flags |= MB_SC_FLAG_V;
        }
    } else if (d_mode) {
        unsigned sum = (unsigned)a + (unsigned)b + (unsigned)carry;

        if (((unsigned)(a & 0x0Fu) + (unsigned)(b & 0x0Fu) +
             (unsigned)carry) > 9u) {
            sum += 6u;
        }
        if (sum > 0x9Fu) {
            sum += 0x60u;
        }
        result = (uint8_t)sum;
        if (sum > 0xFFu) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        /* N and V follow the adjusted BCD result, per the manual's row. */
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        if (((a ^ result) & (b ^ result) & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_V;
        }
    } else {
        flags = add_flags(a, b, carry);
        result = (uint8_t)((unsigned)a + (unsigned)b + (unsigned)carry);
    }
    apply_arith_flags(cpu, flags);
    return result;
}

/* 8-bit subtraction with the manual's D and U modes (section 2.2.5). */
static uint8_t alu8_sub(mb_cpu *cpu, uint8_t a, uint8_t b, uint8_t borrow)
{
    uint8_t flags = 0u;
    uint8_t result;
    bool u_mode = (cpu->sc & MB_SC_FLAG_U) != 0u;
    bool d_mode = (cpu->sc & MB_SC_FLAG_D) != 0u;

#ifdef MB_TEST_MUTATE_U
    u_mode = false;
#endif
#ifdef MB_TEST_MUTATE_D
    d_mode = false;
#endif
    if (u_mode) {
        int a4 = (int)(a & 0x0Fu);
        int b4 = (int)(b & 0x0Fu);
        int difference = a4 - b4 - (int)borrow;
        uint8_t raw = (uint8_t)(difference & 0x0F);
        int digit = difference;

        while (digit < 0) {
            digit += 10;
        }
        result = (uint8_t)digit;
        if (difference < 0) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        /* The manual's U-mode examples leave N clear for digits 8/9;
         * the concrete instruction pages win over the prose bit-3 note. */
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        if ((((a4 ^ b4) & (a4 ^ (int)raw)) & 0x08) != 0) {
            flags |= MB_SC_FLAG_V;
        }
    } else if (d_mode) {
        int difference = (int)a - (int)b - (int)borrow;

        if (((int)(a & 0x0Fu) - (int)(b & 0x0Fu) - (int)borrow) < 0) {
            difference -= 6;
        }
        if (difference < 0) {
            difference -= 0x60;
            flags |= MB_SC_FLAG_C;
        }
        result = (uint8_t)difference;
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        /* N and V follow the adjusted BCD result, per the manual's row. */
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        if (((a ^ b) & (a ^ result) & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_V;
        }
    } else {
        flags = sub_flags(a, b, borrow);
        result = (uint8_t)((int)a - (int)b - (int)borrow);
    }
    apply_arith_flags(cpu, flags);
    return result;
}

/*
 * Apply one 8-bit ALU family to a destination byte and an operand. The
 * first-byte forms use A as the destination; the CE subtable also uses this
 * for [HL],A / [HL],#nn / [HL],[IX] / [HL],[IY]. CP writes no result.
 * Family is the high five bits: 00 ADD, 08 ADC, ... 30 CP, 38 XOR.
 */
static uint8_t alu8_apply(mb_cpu *cpu, uint8_t family, uint8_t dest,
                          uint8_t operand)
{
    uint8_t carry = (uint8_t)(((cpu->sc & MB_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint8_t result = dest;

    switch (family) {
    case 0x00u: /* ADD */
        result = alu8_add(cpu, dest, operand, 0u);
        break;
    case 0x08u: /* ADC */
        result = alu8_add(cpu, dest, operand, carry);
        break;
    case 0x10u: /* SUB */
        result = alu8_sub(cpu, dest, operand, 0u);
        break;
    case 0x18u: /* SBC */
        result = alu8_sub(cpu, dest, operand, carry);
        break;
    case 0x20u: /* AND */
        result = (uint8_t)(dest & operand);
        apply_zn(cpu, result);
        break;
    case 0x28u: /* OR */
        result = (uint8_t)(dest | operand);
        apply_zn(cpu, result);
        break;
    case 0x30u: /* CP: flags only; CP has no D/U mode */
        apply_arith_flags(cpu, sub_flags(dest, operand, 0u));
        break;
    default: /* 0x38 XOR */
        result = (uint8_t)(dest ^ operand);
        apply_zn(cpu, result);
        break;
    }
    return result;
}

static void exec_alu(mb_cpu *cpu, uint8_t family, uint8_t operand)
{
    cpu->a = alu8_apply(cpu, family, cpu->a, operand);
}

static void exec_inc(mb_cpu *cpu, uint8_t code)
{
    uint8_t value = (uint8_t)(read_reg8(cpu, code) + 1u);

    write_reg8(cpu, code, value);
    apply_z(cpu, value);
}

static void exec_dec(mb_cpu *cpu, uint8_t code)
{
    uint8_t value = (uint8_t)(read_reg8(cpu, code) - 1u);

    write_reg8(cpu, code, value);
    apply_z(cpu, value);
}

static void exec_inc16(mb_cpu *cpu, uint8_t code)
{
    uint16_t value = (uint16_t)(read_reg16(cpu, code) + 1u);

    write_reg16(cpu, code, value);
    apply_z(cpu, (uint8_t)(value == 0u ? 0u : 1u));
}

static void exec_dec16(mb_cpu *cpu, uint8_t code)
{
    uint16_t value = (uint16_t)(read_reg16(cpu, code) - 1u);

    write_reg16(cpu, code, value);
    apply_z(cpu, (uint8_t)(value == 0u ? 0u : 1u));
}

/*
 * Relative-target composition (manual section 4.4, pp. 86-88 and 110-113).
 * The manual defines every relative branch as
 *   PC <- instruction top + (length - 1) + displacement,
 * so the displacement is based on the last byte of the instruction, not on
 * the post-instruction PC. The decoder has already fetched the operand, so
 * post_pc is instruction top + length; subtract one to recover the manual
 * base. The pushed return address for CARS/CARL stays post_pc (top + length)
 * and is deliberately not routed through this helper.
 */
static uint16_t relative_target(uint16_t post_pc, uint16_t disp)
{
#ifdef MB_TEST_MUTATE_BRANCH_BASE
    /* Test-only mutant: the retired post-instruction base. */
    return (uint16_t)(post_pc + disp);
#else
    return (uint16_t)(post_pc - 1u + disp);
#endif
}

static void branch_taken(mb_cpu *cpu, uint16_t target)
{
    cpu->pc = target;
    cpu->cb = cpu->nb;
}

static void branch_not_taken(mb_cpu *cpu)
{
#ifdef MB_TEST_MUTATE_BRANCH
    /* Test-only mutant: update CB instead of NB on a not-taken branch. */
    cpu->cb = cpu->nb;
#else
    cpu->nb = cpu->cb;
#endif
}

/* cc: 0 C, 1 NC, 2 Z, 3 NZ (the manual's cc1 set). */
static bool condition_true(const mb_cpu *cpu, uint8_t cc)
{
    switch (cc & 0x03u) {
    case 0u:
        return (cpu->sc & MB_SC_FLAG_C) != 0u;
    case 1u:
        return (cpu->sc & MB_SC_FLAG_C) == 0u;
    case 2u:
        return (cpu->sc & MB_SC_FLAG_Z) != 0u;
    default:
        return (cpu->sc & MB_SC_FLAG_Z) == 0u;
    }
}

/* --- Shift, rotate, multiply, divide and auxiliary helpers ------------- */

typedef enum {
    MB_SHIFT_SLA = 0,
    MB_SHIFT_SLL,
    MB_SHIFT_SRA,
    MB_SHIFT_SRL,
    MB_SHIFT_RL,
    MB_SHIFT_RLC,
    MB_SHIFT_RR,
    MB_SHIFT_RRC
} mb_shift_kind;

static uint8_t exec_shift(mb_cpu *cpu, mb_shift_kind kind, uint8_t value)
{
    uint8_t carry_in = (uint8_t)(((cpu->sc & MB_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint8_t flags = 0u;
    uint8_t result;

    switch (kind) {
    case MB_SHIFT_SLA:
        result = (uint8_t)(value << 1);
        if ((value & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        if (((value ^ result) & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_V;
        }
        apply_shift_flags(cpu, flags, (uint8_t)(MB_FLAG_MASK));
        break;
    case MB_SHIFT_SLL:
        result = (uint8_t)(value << 1);
        if ((value & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    case MB_SHIFT_SRA:
        result = (uint8_t)((value >> 1) | (value & 0x80u));
        if ((value & 0x01u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        /* The table lists N,C,Z for SRA: V is unaffected, not cleared. */
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    case MB_SHIFT_SRL:
        result = (uint8_t)(value >> 1);
        if ((value & 0x01u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        /* The table lists C,Z for SRL: N is unaffected, not cleared. */
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C));
        break;
    case MB_SHIFT_RL:
        result = (uint8_t)((value << 1) | carry_in);
        if ((value & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    case MB_SHIFT_RLC: {
        uint8_t carry_out = (uint8_t)(((value & 0x80u) != 0u) ? 1u : 0u);

        result = (uint8_t)((value << 1) | carry_out);
        if (carry_out != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    }
    case MB_SHIFT_RR:
        result = (uint8_t)((value >> 1) | (uint8_t)(carry_in << 7));
        if ((value & 0x01u) != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    default: /* MB_SHIFT_RRC */
    {
        uint8_t carry_out = (uint8_t)(((value & 0x01u) != 0u) ? 1u : 0u);

        result = (uint8_t)((value >> 1) | (uint8_t)(carry_out << 7));
        if (carry_out != 0u) {
            flags |= MB_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
        apply_shift_flags(cpu, flags,
                          (uint8_t)(MB_SC_FLAG_Z | MB_SC_FLAG_C |
                                    MB_SC_FLAG_N));
        break;
    }
    }
#ifdef MB_TEST_MUTATE_SHIFT
    /* Test-only mutant: corrupt one bit of every shift/rotate result. */
    result = (uint8_t)(result ^ 0x01u);
#endif
    return result;
}

static uint8_t exec_neg(mb_cpu *cpu, uint8_t value)
{
    uint8_t result = alu8_sub(cpu, 0u, value, 0u);

#ifdef MB_TEST_MUTATE_NEG
    /* Test-only mutant: corrupt the negated result. */
    result = (uint8_t)(result ^ 0x01u);
#endif
    return result;
}

static void exec_mlt(mb_cpu *cpu)
{
    uint16_t product = (uint16_t)((uint16_t)cpu->l * (uint16_t)cpu->a);
    uint8_t flags = 0u;

    write_hl(cpu, product);
#ifdef MB_TEST_MUTATE_MLT
    /* Test-only mutant: corrupt the high product byte. */
    cpu->h = (uint8_t)(cpu->h ^ 0x01u);
#endif
    if (product == 0u) {
        flags |= MB_SC_FLAG_Z;
    }
    if ((product & 0x8000u) != 0u) {
        flags |= MB_SC_FLAG_N;
    }
    apply_arith_flags(cpu, flags); /* V and C are cleared */
}

/*
 * DIV divides HL by A. A zero divisor raises the hardware's zero-division
 * exception, whose entry needs the Phase 6 interrupt controller; report a
 * named zero_division stop with the full context rather than classifying a
 * valid instruction as an unsupported opcode. A quotient wider than 8 bits
 * leaves HL untouched and sets V, per the manual.
 */
static mb_stop_reason exec_div(mb_exec_ctx *ctx)
{
    mb_cpu *cpu = ctx->cpu;
    uint16_t dividend = read_hl(cpu);
    uint32_t quotient;
    uint8_t remainder;
    uint8_t flags = 0u;

    if (cpu->a == 0u) {
        return record_zero_division(ctx);
    }
    quotient = (uint32_t)dividend / (uint32_t)cpu->a;
    remainder = (uint8_t)((uint32_t)dividend % (uint32_t)cpu->a);
#ifdef MB_TEST_MUTATE_DIV
    /* Test-only mutant: corrupt the remainder. */
    remainder = (uint8_t)(remainder ^ 0x01u);
#endif
    if (quotient > 0xFFu) {
        flags |= MB_SC_FLAG_V;
        if ((quotient & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
    } else {
        write_hl(cpu, (uint16_t)(((uint16_t)remainder << 8) |
                                 (uint16_t)quotient));
        if (quotient == 0u) {
            flags |= MB_SC_FLAG_Z;
        }
        if ((quotient & 0x80u) != 0u) {
            flags |= MB_SC_FLAG_N;
        }
    }
    apply_arith_flags(cpu, flags); /* C is always cleared */
    return MB_STOP_NONE;
}

/* --- Cost lookup ------------------------------------------------------ */

static uint32_t row_cost(const mb_isa_row *row)
{
    return row == NULL ? 0u : (uint32_t)row->cycles_max;
}

static uint32_t row_cost_cond(const mb_isa_row *row, bool taken)
{
    uint32_t cost;

    if (row == NULL) {
        return 0u;
    }
    cost = taken ? (uint32_t)row->cycles_taken
                 : (uint32_t)row->cycles_not_taken;
    return cost != 0u ? cost : (uint32_t)row->cycles_max;
}

/* --- CE/CF subtable helpers ------------------------------------------- */

/*
 * Extended branch condition codes, CE E0-FF. The low four codes are the
 * signed comparisons; 8-B read the customize condition flag bits F0-F3 and
 * C-F their complements (manual section 2.2.3, Fig. 2.2.3.2).
 */
static bool condition_ext(const mb_cpu *cpu, uint8_t cc)
{
    bool n = (cpu->sc & MB_SC_FLAG_N) != 0u;
    bool v = (cpu->sc & MB_SC_FLAG_V) != 0u;
    bool z = (cpu->sc & MB_SC_FLAG_Z) != 0u;
    bool nv = (n != v);

    switch (cc & 0x0Fu) {
    case 0x0u:
        return nv;            /* LT: N xor V = 1 */
    case 0x1u:
        return z || nv;       /* LE: Z or N xor V = 1 */
    case 0x2u:
        return !z && !nv;     /* GT: Z = 0 and N xor V = 0 */
    case 0x3u:
        return !nv;           /* GE: N xor V = 0 */
    case 0x4u:
        return v;             /* V */
    case 0x5u:
        return !v;            /* NV */
    case 0x6u:
        return !n;            /* P */
    case 0x7u:
        return n;             /* M */
    default: {
        bool set = ((cpu->cc >> (cc & 0x03u)) & 1u) != 0u;

        return (cc < 0x0Cu) ? set : !set; /* F0-F3 or NF0-NF3 */
    }
    }
}

/*
 * 16-bit ALU for the CF subtable. kind: 0 ADD, 1 ADC, 2 SUB, 3 SBC, 4 CP.
 * dest_code: 0 BA, 1 HL, 2 IX, 3 IY, 4 SP. CP writes no register.
 */
static void exec_alu16(mb_cpu *cpu, uint8_t kind, uint8_t dest_code,
                       uint16_t operand)
{
    uint16_t dest = (dest_code == 4u) ? cpu->sp
                                      : read_reg16(cpu, dest_code);
    uint8_t carry = (uint8_t)(((cpu->sc & MB_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint16_t result;

    switch (kind) {
    case 0u:
        apply_arith_flags(cpu, add16_flags(dest, operand, 0u));
        result = (uint16_t)(dest + operand);
        break;
    case 1u:
        apply_arith_flags(cpu, add16_flags(dest, operand, carry));
        result = (uint16_t)(dest + operand + carry);
        break;
    case 2u:
        apply_arith_flags(cpu, sub16_flags(dest, operand, 0u));
        result = (uint16_t)(dest - operand);
        break;
    case 3u:
        apply_arith_flags(cpu, sub16_flags(dest, operand, carry));
        result = (uint16_t)(dest - operand - carry);
        break;
    default: /* CP */
        apply_arith_flags(cpu, sub16_flags(dest, operand, 0u));
        return;
    }
    if (dest_code == 4u) {
        cpu->sp = result;
    } else {
        write_reg16(cpu, dest_code, result);
    }
}

/* The CE subtable. The prefix and second byte were already fetched. */
static mb_stop_reason exec_ce_sub(mb_exec_ctx *ctx, uint8_t sub,
                                  uint32_t *cost_out)
{
    mb_cpu *cpu = ctx->cpu;

    /* 00-3F: 8-bit ALU with indexed and [HL] destinations. */
    if (sub <= 0x3Fu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t family = (uint8_t)(sub & 0xF8u);
        uint8_t form = (uint8_t)(sub & 0x07u);
        uint8_t dd = 0u;
        uint8_t dest = 0u;
        uint8_t operand = 0u;
        uint8_t result = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (form <= 3u) {
            uint32_t addr;

            if (form <= 1u) {
                if (!fetch8(ctx, &dd)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                addr = (form == 0u) ? addr_ix_dd(cpu, dd)
                                    : addr_iy_dd(cpu, dd);
            } else {
                addr = (form == 2u) ? addr_ix_l(cpu) : addr_iy_l(cpu);
            }
            if (!read8(ctx, addr, &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->a = alu8_apply(cpu, family, cpu->a, operand);
        } else {
            uint32_t addr = addr_hl(cpu);

            if (form == 5u) {
                if (!fetch8(ctx, &operand)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
            } else if (form >= 6u) {
                uint32_t src = (form == 6u) ? addr_ix(cpu) : addr_iy(cpu);

                if (!read8(ctx, src, &operand)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
            } else {
                operand = cpu->a; /* [HL],A */
            }
            if (!read8(ctx, addr, &dest)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            result = alu8_apply(cpu, family, dest, operand);
            if (family != 0x30u && !write8(ctx, addr, result)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 40-5F: register <-> indexed memory transfers. */
    if (sub >= 0x40u && sub <= 0x5Fu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t reg = (uint8_t)((sub >> 3) & 0x03u);
        uint8_t mode = (uint8_t)(sub & 0x03u);
        bool store = (sub & 0x04u) != 0u;
        uint8_t dd = 0u;
        uint8_t value = 0u;
        uint32_t addr;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (mode <= 1u) {
            if (!fetch8(ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            addr = (mode == 0u) ? addr_ix_dd(cpu, dd) : addr_iy_dd(cpu, dd);
        } else {
            addr = (mode == 2u) ? addr_ix_l(cpu) : addr_iy_l(cpu);
        }
        if (store) {
            if (!write8(ctx, addr, read_reg8(cpu, reg))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            if (!read8(ctx, addr, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg8(cpu, reg, value);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 60-63, 68-6B, 78-7B: memory <-> indexed memory transfers. */
    if ((sub >= 0x60u && sub <= 0x63u) ||
        (sub >= 0x68u && sub <= 0x6Bu) ||
        (sub >= 0x78u && sub <= 0x7Bu)) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t mode = (uint8_t)(sub & 0x03u);
        uint8_t dd = 0u;
        uint8_t value = 0u;
        uint32_t dst;
        uint32_t src;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (sub < 0x68u) {
            dst = addr_hl(cpu);
        } else if (sub < 0x78u) {
            dst = addr_ix(cpu);
        } else {
            dst = addr_iy(cpu);
        }
        if (mode <= 1u) {
            if (!fetch8(ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            src = (mode == 0u) ? addr_ix_dd(cpu, dd) : addr_iy_dd(cpu, dd);
        } else {
            src = (mode == 2u) ? addr_ix_l(cpu) : addr_iy_l(cpu);
        }
        if (!read8(ctx, src, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write8(ctx, dst, value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 80-9F: shifts and rotates. */
    if (sub >= 0x80u && sub <= 0x9Fu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        mb_shift_kind kind = (mb_shift_kind)((sub - 0x80u) >> 2);
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (form == 0u) {
            cpu->a = exec_shift(cpu, kind, cpu->a);
        } else if (form == 1u) {
            cpu->b = exec_shift(cpu, kind, cpu->b);
        } else if (form == 2u) {
            uint8_t ll = 0u;

            if (!fetch8(ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(ctx, addr_br_ll(cpu, ll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = exec_shift(cpu, kind, value);
            if (!write8(ctx, addr_br_ll(cpu, ll), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            if (!read8(ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = exec_shift(cpu, kind, value);
            if (!write8(ctx, addr_hl(cpu), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* A0-A3: CPL. */
    if (sub >= 0xA0u && sub <= 0xA3u) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (form == 0u) {
            cpu->a = (uint8_t)~cpu->a;
            apply_zn(cpu, cpu->a);
        } else if (form == 1u) {
            cpu->b = (uint8_t)~cpu->b;
            apply_zn(cpu, cpu->b);
        } else if (form == 2u) {
            uint8_t ll = 0u;

            if (!fetch8(ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(ctx, addr_br_ll(cpu, ll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)~value;
            if (!write8(ctx, addr_br_ll(cpu, ll), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_zn(cpu, value);
        } else {
            if (!read8(ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)~value;
            if (!write8(ctx, addr_hl(cpu), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_zn(cpu, value);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* A4-A7: NEG. */
    if (sub >= 0xA4u && sub <= 0xA7u) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (form == 0u) {
            cpu->a = exec_neg(cpu, cpu->a);
        } else if (form == 1u) {
            cpu->b = exec_neg(cpu, cpu->b);
        } else if (form == 2u) {
            uint8_t ll = 0u;

            if (!fetch8(ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(ctx, addr_br_ll(cpu, ll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = exec_neg(cpu, value);
            if (!write8(ctx, addr_br_ll(cpu, ll), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            if (!read8(ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = exec_neg(cpu, value);
            if (!write8(ctx, addr_hl(cpu), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    if (sub == 0xA8u) { /* SEP: sign-extend A into B. */
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        cpu->b = (uint8_t)(((cpu->a & 0x80u) != 0u) ? 0xFFu : 0x00u);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /*
     * AE/AF: HALT and SLP. The standby transition belongs to the machine and
     * the Phase 6 interrupt controller; at the CPU level the instruction
     * retires with the documented cost, sets the idle state and changes no
     * register. A pending interrupt accepted at the next boundary clears the
     * idle state.
     */
    if (sub == 0xAEu || sub == 0xAFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        /*
         * HALT (AE) and SLP (AF) both enter the idle state, but only SLP
         * pauses the PTM. The machine reads sleeping when it advances the
         * devices, so the RTC keeps guest time in both states while the PTM
         * stops for SLP and resumes when an accepted interrupt clears it.
         */
        cpu->halted = true;
        cpu->sleeping = (sub == 0xAFu);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* B0-BF: immediate logic and compare on B/L/H, plus CP BR,#hh. */
    if (sub >= 0xB0u && sub <= 0xBFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t imm = 0u;
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch8(ctx, &imm)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (sub <= 0xB2u) {
            uint8_t reg = (uint8_t)(sub - 0xB0u + 1u);

            value = (uint8_t)(read_reg8(cpu, reg) & imm);
            write_reg8(cpu, reg, value);
            apply_zn(cpu, value);
        } else if (sub <= 0xB6u) {
            uint8_t reg = (uint8_t)(sub - 0xB4u + 1u);

            value = (uint8_t)(read_reg8(cpu, reg) | imm);
            write_reg8(cpu, reg, value);
            apply_zn(cpu, value);
        } else if (sub <= 0xBAu) {
            uint8_t reg = (uint8_t)(sub - 0xB8u + 1u);

            value = (uint8_t)(read_reg8(cpu, reg) ^ imm);
            write_reg8(cpu, reg, value);
            apply_zn(cpu, value);
        } else if (sub <= 0xBEu) {
            uint8_t reg = (uint8_t)(sub - 0xBCu + 1u);

            apply_arith_flags(cpu, sub_flags(read_reg8(cpu, reg), imm, 0u));
        } else { /* BF: CP BR,#hh */
            apply_arith_flags(cpu, sub_flags(cpu->br, imm, 0u));
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* C0-CF: BR/SC/NB/EP/XP/YP transfers. */
    if (sub >= 0xC0u && sub <= 0xCFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t imm = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        switch (sub) {
        case 0xC0u:
            cpu->a = cpu->br;
            break;
        case 0xC1u:
            cpu->a = cpu->sc;
            break;
        case 0xC2u:
            cpu->br = cpu->a;
            break;
        case 0xC3u:
            cpu->sc = cpu->a;
            /* Protected interval: defer an interrupt one boundary. */
            cpu->irq_deferred = true;
            break;
        case 0xC4u:
        case 0xC5u:
        case 0xC6u:
        case 0xC7u:
            if (!fetch8(ctx, &imm)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (sub == 0xC4u) {
                cpu->nb = imm;
                cpu->irq_deferred = true;
            } else if (sub == 0xC5u) {
                cpu->ep = imm;
            } else if (sub == 0xC6u) {
                cpu->xp = imm;
            } else {
                cpu->yp = imm;
            }
            break;
        case 0xC8u:
            cpu->a = cpu->nb;
            break;
        case 0xC9u:
            cpu->a = cpu->ep;
            break;
        case 0xCAu:
            cpu->a = cpu->xp;
            break;
        case 0xCBu:
            cpu->a = cpu->yp;
            break;
        case 0xCCu:
            cpu->nb = cpu->a;
            cpu->irq_deferred = true;
            break;
        case 0xCDu:
            cpu->ep = cpu->a;
            break;
        case 0xCEu:
            cpu->xp = cpu->a;
            break;
        default: /* CF: LD YP,A */
            cpu->yp = cpu->a;
            break;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /*
     * D0-D3: LD A/B/L/H,[hhll] (a load). D4-D7: LD [hhll],A/B/L/H (a store).
     * The fact table is explicit about the direction (manual 4.3.3 p.127-118).
     */
    if (sub >= 0xD0u && sub <= 0xD7u) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint16_t hhll = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch16(ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (sub <= 0xD3u) {
            uint8_t value = 0u;

            if (!read8(ctx, addr_hhll(cpu, hhll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg8(cpu, (uint8_t)(sub - 0xD0u), value);
        } else {
            if (!write8(ctx, addr_hhll(cpu, hhll),
                        read_reg8(cpu, (uint8_t)(sub - 0xD4u)))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    if (sub == 0xD8u) { /* MLT */
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_mlt(cpu);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    if (sub == 0xD9u) { /* DIV */
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        mb_stop_reason reason;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        reason = exec_div(ctx);
        if (reason != MB_STOP_NONE) {
            return reason;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* E0-EF: extended-condition relative jumps. */
    if (sub >= 0xE0u && sub <= 0xEFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t rr = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch8(ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_ext(cpu, (uint8_t)(sub & 0x0Fu));
        if (taken) {
            branch_taken(cpu,
                         relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }

    /* F0-FF: extended-condition relative subroutine calls. */
    if (sub >= 0xF0u && sub <= 0xFFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, sub);
        uint8_t rr = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch8(ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_ext(cpu, (uint8_t)(sub & 0x0Fu));
        if (taken) {
            uint16_t ret = cpu->pc;

            if (!push8(ctx, cpu->cb)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(ctx, ret)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            branch_taken(cpu,
                         relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }

    return record_unsupported(ctx);
}

/* The CF subtable. The prefix and second byte were already fetched. */
static mb_stop_reason exec_cf_sub(mb_exec_ctx *ctx, uint8_t sub,
                                  uint32_t *cost_out)
{
    mb_cpu *cpu = ctx->cpu;

    /* 00-0F: ADD/ADC/SUB/SBC BA,rr. */
    if (sub <= 0x0Fu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t kind = (uint8_t)((sub >> 2) & 0x03u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, kind, 0u, read_reg16(cpu, (uint8_t)(sub & 0x03u)));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 18-1B: CP BA,rr. */
    if (sub >= 0x18u && sub <= 0x1Bu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, 4u, 0u, read_reg16(cpu, (uint8_t)(sub & 0x03u)));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 20-2F: ADD/ADC/SUB/SBC HL,rr. */
    if (sub >= 0x20u && sub <= 0x2Fu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t kind = (uint8_t)((sub >> 2) & 0x03u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, kind, 1u, read_reg16(cpu, (uint8_t)(sub & 0x03u)));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 38-3B: CP HL,rr. */
    if (sub >= 0x38u && sub <= 0x3Bu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, 4u, 1u, read_reg16(cpu, (uint8_t)(sub & 0x03u)));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 40-45: ADD IX/IY/SP,BA/HL. */
    if (sub >= 0x40u && sub <= 0x45u) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t dest = (sub <= 0x41u) ? 2u : (sub <= 0x43u ? 3u : 4u);
        uint8_t src = (uint8_t)((sub & 0x01u) ? 1u : 0u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, 0u, dest, read_reg16(cpu, src));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 48-4D: SUB IX/IY/SP,BA/HL. */
    if (sub >= 0x48u && sub <= 0x4Du) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t dest = (sub <= 0x49u) ? 2u : (sub <= 0x4Bu ? 3u : 4u);
        uint8_t src = (uint8_t)((sub & 0x01u) ? 1u : 0u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, 2u, dest, read_reg16(cpu, src));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 5C-5D: CP SP,BA/HL. */
    if (sub == 0x5Cu || sub == 0x5Du) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        exec_alu16(cpu, 4u, 4u,
                   read_reg16(cpu, (uint8_t)((sub & 0x01u) ? 1u : 0u)));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 60-63: ADC/SBC BA/HL,#mmnn. */
    if (sub >= 0x60u && sub <= 0x63u) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint16_t operand = 0u;
        uint8_t kind = (sub <= 0x61u) ? 1u : 3u;
        uint8_t dest = (uint8_t)((sub & 0x01u) ? 1u : 0u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch16(ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        exec_alu16(cpu, kind, dest, operand);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 68/6A/6C/6E: SP immediate arithmetic and load. */
    if (sub == 0x68u || sub == 0x6Au || sub == 0x6Cu || sub == 0x6Eu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint16_t operand = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch16(ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (sub == 0x68u) {
            exec_alu16(cpu, 0u, 4u, operand);
        } else if (sub == 0x6Au) {
            exec_alu16(cpu, 2u, 4u, operand);
        } else if (sub == 0x6Cu) {
            exec_alu16(cpu, 4u, 4u, operand);
        } else {
            cpu->sp = operand;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* 70-77: 16-bit transfers through [SP+dd]. */
    if (sub >= 0x70u && sub <= 0x77u) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t code = (uint8_t)(sub & 0x03u);
        bool store = sub >= 0x74u;
        uint8_t dd = 0u;
        uint16_t value = 0u;
        uint32_t addr;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch8(ctx, &dd)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        addr = addr_sp_dd(cpu, dd);
        if (store) {
            if (!write16(ctx, addr, read_reg16(cpu, code))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            if (!read16(ctx, addr, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg16(cpu, code, value);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    if (sub == 0x78u) { /* LD SP,[hhll] */
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint16_t hhll = 0u;
        uint16_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch16(ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read16(ctx, addr_hhll(cpu, hhll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->sp = value;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    if (sub == 0x7Cu) { /* LD [hhll],SP */
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint16_t hhll = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (!fetch16(ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write16(ctx, addr_hhll(cpu, hhll), cpu->sp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* B0-BF: push and pop. */
    if (sub >= 0xB0u && sub <= 0xBFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        switch (sub) {
        case 0xB0u:
        case 0xB1u:
        case 0xB2u:
        case 0xB3u:
            if (!push8(ctx, read_reg8(cpu, (uint8_t)(sub - 0xB0u)))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xB4u:
        case 0xB5u:
        case 0xB6u:
        case 0xB7u: {
            uint8_t value = 0u;

            if (!pop8(ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg8(cpu, (uint8_t)(sub - 0xB4u), value);
            break;
        }
        case 0xB8u:
        case 0xB9u:
            if (!push16(ctx, read_ba(cpu))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(ctx, read_hl(cpu))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(ctx, cpu->ix)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(ctx, cpu->iy)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push8(ctx, cpu->br)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (sub == 0xB9u) {
                if (!push8(ctx, cpu->ep)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                if (!push16(ctx,
                            (uint16_t)(((uint16_t)cpu->xp << 8) |
                                       (uint16_t)cpu->yp))) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
            }
            break;
        default: /* 0xBC POP ALL, 0xBD POP ALE */
            if (sub == 0xBDu) {
                uint16_t ip = 0u;

                if (!pop16(ctx, &ip)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                cpu->yp = (uint8_t)(ip & 0xFFu);
                cpu->xp = (uint8_t)(ip >> 8);
                if (!pop8(ctx, &cpu->ep)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
            }
            if (!pop8(ctx, &cpu->br)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            {
                uint16_t value = 0u;

                if (!pop16(ctx, &value)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                cpu->iy = value;
                if (!pop16(ctx, &value)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                cpu->ix = value;
                if (!pop16(ctx, &value)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                write_hl(cpu, value);
                if (!pop16(ctx, &value)) {
                    return MB_STOP_ILLEGAL_ACCESS;
                }
                write_ba(cpu, value);
            }
            break;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* C0-C7, D0-D7, D8-DF: 16-bit transfers through [HL], [IX] and [IY]. */
    if (sub >= 0xC0u && sub <= 0xDFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t code = (uint8_t)(sub & 0x03u);
        bool store = (sub & 0x04u) != 0u;
        uint16_t value = 0u;
        uint32_t addr;

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (sub <= 0xC7u) {
            addr = addr_hl(cpu);
        } else if (sub <= 0xD7u) {
            addr = addr_ix(cpu);
        } else {
            addr = addr_iy(cpu);
        }
        if (store) {
            if (!write16(ctx, addr, read_reg16(cpu, code))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            if (!read16(ctx, addr, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg16(cpu, code, value);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* E0-EF: 16-bit register transfers. */
    if (sub >= 0xE0u && sub <= 0xEFu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);
        uint8_t dest = (uint8_t)((sub >> 2) & 0x03u);
        uint8_t src = (uint8_t)(sub & 0x03u);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        write_reg16(cpu, dest, read_reg16(cpu, src));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* F0-F3: LD SP,rr. */
    if (sub >= 0xF0u && sub <= 0xF3u) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        cpu->sp = read_reg16(cpu, (uint8_t)(sub & 0x03u));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /* F4/F5/F8/F9/FA/FE: SP and PC reads. */
    if (sub == 0xF4u || sub == 0xF5u || sub == 0xF8u || sub == 0xF9u ||
        sub == 0xFAu || sub == 0xFEu) {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, sub);

        if (row == NULL || !row->valid) {
            return record_unsupported(ctx);
        }
        if (sub == 0xF4u) {
            write_hl(cpu, cpu->sp);
        } else if (sub == 0xF5u) {
            write_hl(cpu, cpu->pc); /* PC+2: the fetched prefix and sub byte */
        } else if (sub == 0xF8u) {
            write_ba(cpu, cpu->sp);
        } else if (sub == 0xF9u) {
            write_ba(cpu, cpu->pc);
        } else if (sub == 0xFAu) {
            cpu->ix = cpu->sp;
        } else {
            cpu->iy = cpu->sp;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    return record_unsupported(ctx);
}

/* --- Reset ------------------------------------------------------------ */

void mb_cpu_reset(mb_cpu *cpu, uint16_t entry_pc)
{
    /*
     * Hardware leaves A/B/L/H/IX/IY/SP/BR undefined. The profile fills
     * them with zero for determinism and documents the difference.
     */
    cpu->a = 0u;
    cpu->b = 0u;
    cpu->l = 0u;
    cpu->h = 0u;
    cpu->ix = 0u;
    cpu->iy = 0u;
    cpu->sp = 0u;
    cpu->br = 0u;

    /* SC: Z=0 C=0 V=0 N=0 D=0 U=0 I0=1 I1=1 -> 0xC0. */
    cpu->sc = 0xC0u;
    cpu->cc = 0u;

    /* Manual reset state: NB=01H and CB is loaded from NB. */
    cpu->nb = 0x01u;
    cpu->cb = 0x01u;

    cpu->ep = 0u;
    cpu->xp = 0u;
    cpu->yp = 0u;
    cpu->cycles = 0u;
    cpu->step_index = 0u;
    cpu->pc = entry_pc;

    /* SC 0xC0 leaves I0 = I1 = 1; no request is latched at reset. */
    cpu->irq_level = 3u;
    cpu->irq_pending = false;
    cpu->irq_deferred = false;
    cpu->halted = false;
    cpu->sleeping = false;
    cpu->irq_request.vector = 0u;
    cpu->irq_request.level = 0u;
}

/* --- Step ------------------------------------------------------------- */

static mb_stop_reason cpu_execute(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                                  uint32_t *cost_out)
{
    mb_exec_ctx ctx;
    uint8_t op = 0u;

    *cost_out = 0u;
    if (cpu->halted) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, 0xAEu);

        /*
         * HALT/SLP idle: no fetch and no register change. The documented
         * cost keeps the cycle count deterministic; the machine's budget or
         * frame limit still terminates the run, and a pending interrupt is
         * accepted at the boundary before this call.
         */
        memset(fault, 0, sizeof(*fault));
        fault->instr_pc = cpu->pc;
        *cost_out = row != NULL ? row_cost(row) : 3u;
        return MB_STOP_NONE;
    }
    memset(fault, 0, sizeof(*fault));
    ctx.cpu = cpu;
    ctx.bus = bus;
    ctx.fault = fault;
    ctx.instr = cpu->pc;
    ctx.opcode[0] = 0u;
    ctx.opcode[1] = 0u;
    ctx.opcode[2] = 0u;
    ctx.opcode[3] = 0u;
    ctx.opcode_len = 0u;
    fault->instr_pc = ctx.instr;

    if (!fetch8(&ctx, &op)) {
        return MB_STOP_ILLEGAL_ACCESS;
    }

    /*
     * 8-bit ALU on A: families 00..38, operand forms A, B, #nn, [HL],
     * [BR:ll], [hhll], [IX] and [IY]. The fact table supplies the cost.
     */
    if (op <= 0x3Fu) {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t family = (uint8_t)(op & 0xF8u);
        uint8_t sel = (uint8_t)(op & 0x07u);
        uint8_t operand = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        switch (sel) {
        case 0u:
            operand = cpu->a;
            break;
        case 1u:
            operand = cpu->b;
            break;
        case 2u:
            if (!fetch8(&ctx, &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 3u:
            if (!read8(&ctx, addr_hl(cpu), &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 4u: {
            uint8_t ll = 0u;

            if (!fetch8(&ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_br_ll(cpu, ll), &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        }
        case 5u: {
            uint16_t hhll = 0u;

            if (!fetch16(&ctx, &hhll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_hhll(cpu, hhll), &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        }
        case 6u:
            if (!read8(&ctx, addr_ix(cpu), &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        default:
            if (!read8(&ctx, addr_iy(cpu), &operand)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        }
#ifdef MB_TEST_MUTATE_ADD
        /*
         * Test-only mutation (T-01-13): deliberately corrupt ADD A,#imm so
         * the planted-fault suite can prove the witness check is not vacuous.
         * The default build never defines MB_TEST_MUTATE_ADD; the mutant is
         * built only by the planted-fault-check target.
         */
        if (family == 0x00u && sel == 2u) {
            operand = (uint8_t)(operand + 1u);
        }
#endif
        exec_alu(cpu, family, operand);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /*
     * 8-bit transfers, 40..7F. 40..5F load a register from a register or a
     * memory operand; 60..7F store a register or memory operand into [IX],
     * [HL], [IY] or [BR:ll]. 0x7C is the undefined cell in this block.
     */
    if (op >= 0x40u && op <= 0x7Fu) {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t src_sel = (uint8_t)(op & 0x07u);
        uint8_t dst_sel = (uint8_t)((op >> 3) & 0x03u);
        bool dst_mem = op >= 0x60u;
        bool src_mem = src_sel >= 4u;
        bool have_ll = false;
        uint8_t ll = 0u;
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (src_mem && src_sel == 4u) {
            if (!fetch8(&ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            have_ll = true;
        } else if (dst_mem && dst_sel == 3u) {
            if (!fetch8(&ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            have_ll = true;
        }
        if (src_mem) {
            uint32_t addr = 0u;

            switch (src_sel) {
            case 4u:
                addr = addr_br_ll(cpu, ll);
                break;
            case 5u:
                addr = addr_hl(cpu);
                break;
            case 6u:
                addr = addr_ix(cpu);
                break;
            default:
                addr = addr_iy(cpu);
                break;
            }
            if (!read8(&ctx, addr, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        } else {
            value = read_reg8(cpu, src_sel);
        }
        if (!dst_mem) {
            write_reg8(cpu, dst_sel, value);
        } else {
            uint32_t addr = 0u;

            switch (dst_sel) {
            case 0u:
                addr = addr_ix(cpu);
                break;
            case 1u:
                addr = addr_hl(cpu);
                break;
            case 2u:
                addr = addr_iy(cpu);
                break;
            default:
                addr = addr_br_ll(cpu, ll);
                break;
            }
            (void)have_ll;
            if (!write8(&ctx, addr, value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /*
     * 80..8F: 8-bit increment and decrement, including BR, SP and the two
     * memory forms. 90..9F: 16-bit increment/decrement, BIT and the SC
     * register operations.
     */
    if (op >= 0x80u && op <= 0x8Fu) {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        switch (op) {
        case 0x80u:
        case 0x81u:
        case 0x82u:
        case 0x83u:
            exec_inc(cpu, (uint8_t)(op & 0x03u));
            break;
        case 0x84u:
            cpu->br = (uint8_t)(cpu->br + 1u);
            apply_z(cpu, cpu->br);
            break;
        case 0x85u: {
            uint8_t ll = 0u;

            if (!fetch8(&ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)(value + 1u);
            if (!write8(&ctx, addr_br_ll(cpu, ll), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_z(cpu, value);
            break;
        }
        case 0x86u:
            if (!read8(&ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)(value + 1u);
            if (!write8(&ctx, addr_hl(cpu), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_z(cpu, value);
            break;
        case 0x87u:
            cpu->sp = (uint16_t)(cpu->sp + 1u);
            apply_z(cpu, (uint8_t)(cpu->sp == 0u ? 0u : 1u));
            break;
        case 0x88u:
        case 0x89u:
        case 0x8Au:
        case 0x8Bu:
            exec_dec(cpu, (uint8_t)(op & 0x03u));
            break;
        case 0x8Cu:
            cpu->br = (uint8_t)(cpu->br - 1u);
            apply_z(cpu, cpu->br);
            break;
        case 0x8Du: {
            uint8_t ll = 0u;

            if (!fetch8(&ctx, &ll)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)(value - 1u);
            if (!write8(&ctx, addr_br_ll(cpu, ll), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_z(cpu, value);
            break;
        }
        case 0x8Eu:
            if (!read8(&ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            value = (uint8_t)(value - 1u);
            if (!write8(&ctx, addr_hl(cpu), value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_z(cpu, value);
            break;
        default: /* 0x8F DEC SP */
            cpu->sp = (uint16_t)(cpu->sp - 1u);
            apply_z(cpu, (uint8_t)(cpu->sp == 0u ? 0u : 1u));
            break;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    if (op >= 0x90u && op <= 0x9Fu) {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        switch (op) {
        case 0x90u:
        case 0x91u:
        case 0x92u:
        case 0x93u:
            exec_inc16(cpu, (uint8_t)(op - 0x90u));
            break;
        case 0x94u: { /* BIT A,B */
            uint8_t result = (uint8_t)(cpu->a & cpu->b);

#ifdef MB_TEST_MUTATE_BIT
            /* Test-only mutant: corrupt the tested bit. */
            result = (uint8_t)(result ^ 0x80u);
#endif
            apply_zn(cpu, result);
            break;
        }
        case 0x95u: { /* BIT [HL],#nn */
            uint8_t nn = 0u;
            uint8_t value = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_hl(cpu), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_zn(cpu, (uint8_t)(value & nn));
            break;
        }
        case 0x96u: { /* BIT A,#nn */
            uint8_t nn = 0u;
            uint8_t result;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            result = (uint8_t)(cpu->a & nn);
#ifdef MB_TEST_MUTATE_BIT
            /* Test-only mutant: corrupt the tested bit. */
            result = (uint8_t)(result ^ 0x80u);
#endif
            apply_zn(cpu, result);
            break;
        }
        case 0x97u: { /* BIT B,#nn */
            uint8_t nn = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            apply_zn(cpu, (uint8_t)(cpu->b & nn));
            break;
        }
        case 0x98u:
        case 0x99u:
        case 0x9Au:
        case 0x9Bu:
            exec_dec16(cpu, (uint8_t)(op - 0x98u));
            break;
        case 0x9Cu: { /* AND SC,#nn */
            uint8_t nn = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sc = (uint8_t)(cpu->sc & nn);
            cpu->irq_deferred = true;
            break;
        }
        case 0x9Du: { /* OR SC,#nn */
            uint8_t nn = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sc = (uint8_t)(cpu->sc | nn);
            cpu->irq_deferred = true;
            break;
        }
        case 0x9Eu: { /* XOR SC,#nn */
            uint8_t nn = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sc = (uint8_t)(cpu->sc ^ nn);
            cpu->irq_deferred = true;
            break;
        }
        default: { /* 0x9F LD SC,#nn */
            uint8_t nn = 0u;

            if (!fetch8(&ctx, &nn)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sc = nn;
            cpu->irq_deferred = true;
            break;
        }
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    /*
     * A0..AF: stack control. A0..A3 push BA/HL/IX/IY, A4..A7 push
     * BR/EP/IP/SC; A8..AB pop the 16-bit pairs and AC..AF pop BR/EP/IP/SC.
     */
    if (op >= 0xA0u && op <= 0xAFu) {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        switch (op) {
        case 0xA0u:
        case 0xA1u:
        case 0xA2u:
        case 0xA3u:
            if (!push16(&ctx, read_reg16(cpu, (uint8_t)(op - 0xA0u)))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xA4u:
            if (!push8(&ctx, cpu->br)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xA5u:
            if (!push8(&ctx, cpu->ep)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xA6u:
            if (!push16(&ctx, (uint16_t)(((uint16_t)cpu->xp << 8) |
                                         (uint16_t)cpu->yp))) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xA7u:
            if (!push8(&ctx, cpu->sc)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xA8u:
        case 0xA9u:
        case 0xAAu:
        case 0xABu: {
            uint16_t value = 0u;

            if (!pop16(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            write_reg16(cpu, (uint8_t)(op - 0xA8u), value);
            break;
        }
        case 0xACu:
            if (!pop8(&ctx, &cpu->br)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xADu:
            if (!pop8(&ctx, &cpu->ep)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            break;
        case 0xAEu: {
            uint16_t value = 0u;

            if (!pop16(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->yp = (uint8_t)(value & 0xFFu);
            cpu->xp = (uint8_t)(value >> 8);
            break;
        }
        default: /* 0xAF POP SC */
            if (!pop8(&ctx, &cpu->sc)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->irq_deferred = true;
            break;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }

    switch (op) {
    /* 8-bit immediate loads and memory-immediate stores. */
    case 0xB0u:
    case 0xB1u:
    case 0xB2u:
    case 0xB3u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t imm = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &imm)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        write_reg8(cpu, (uint8_t)(op - 0xB0u), imm);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xB4u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->br = value;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xB5u:
    case 0xB6u:
    case 0xB7u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t nn = 0u;
        uint32_t addr;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (op == 0xB5u) {
            addr = addr_hl(cpu);
        } else if (op == 0xB6u) {
            addr = addr_ix(cpu);
        } else {
            addr = addr_iy(cpu);
        }
        if (!write8(&ctx, addr, nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xB8u:
    case 0xB9u:
    case 0xBAu:
    case 0xBBu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t hhll = 0u;
        uint16_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read16(&ctx, addr_hhll(cpu, hhll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        write_reg16(cpu, (uint8_t)(op - 0xB8u), value);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xBCu:
    case 0xBDu:
    case 0xBEu:
    case 0xBFu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t hhll = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write16(&ctx, addr_hhll(cpu, hhll),
                     read_reg16(cpu, (uint8_t)(op - 0xBCu)))) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    /* 16-bit immediate arithmetic and loads. */
    case 0xC0u:
    case 0xC1u:
    case 0xC2u:
    case 0xC3u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t value = 0u;
        uint16_t operand = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        value = read_reg16(cpu, (uint8_t)(op - 0xC0u));
        apply_arith_flags(cpu, add16_flags(value, operand, 0u));
        write_reg16(cpu, (uint8_t)(op - 0xC0u),
                    (uint16_t)(value + operand));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xC4u:
    case 0xC5u:
    case 0xC6u:
    case 0xC7u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        write_reg16(cpu, (uint8_t)(op - 0xC4u), value);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xC8u:
    case 0xC9u:
    case 0xCAu:
    case 0xCBu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t ba = read_ba(cpu);
        uint16_t other;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (op == 0xC8u) {
            other = read_hl(cpu);
            write_hl(cpu, ba);
        } else if (op == 0xC9u) {
            other = cpu->ix;
            cpu->ix = ba;
        } else if (op == 0xCAu) {
            other = cpu->iy;
            cpu->iy = ba;
        } else {
            other = cpu->sp;
            cpu->sp = ba;
        }
        write_ba(cpu, other);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xCCu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t temp;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        temp = cpu->a;
        cpu->a = cpu->b;
        cpu->b = temp;
#ifdef MB_TEST_MUTATE_EX
        /* Test-only mutant: corrupt one exchanged byte. */
        cpu->a = (uint8_t)(cpu->a ^ 0x01u);
#endif
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xCDu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!read8(&ctx, addr_hl(cpu), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write8(&ctx, addr_hl(cpu), cpu->a)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xCEu: {
        uint8_t sub = 0u;

        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        return exec_ce_sub(&ctx, sub, cost_out);
    }
    case 0xCFu: {
        uint8_t sub = 0u;

        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        return exec_cf_sub(&ctx, sub, cost_out);
    }
    /* D0..DF: 16-bit immediate subtraction/compare, memory-immediate ALU,
     * PACK and UPCK. */
    case 0xD0u:
    case 0xD1u:
    case 0xD2u:
    case 0xD3u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t value = 0u;
        uint16_t operand = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        value = read_reg16(cpu, (uint8_t)(op - 0xD0u));
        apply_arith_flags(cpu, sub16_flags(value, operand, 0u));
        write_reg16(cpu, (uint8_t)(op - 0xD0u),
                    (uint16_t)(value - operand));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xD4u:
    case 0xD5u:
    case 0xD6u:
    case 0xD7u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t value = 0u;
        uint16_t operand = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        value = read_reg16(cpu, (uint8_t)(op - 0xD4u));
        apply_arith_flags(cpu, sub16_flags(value, operand, 0u));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xD8u:
    case 0xD9u:
    case 0xDAu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;
        uint8_t value = 0u;
        uint8_t result = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (op == 0xD8u) {
            result = (uint8_t)(value & nn);
        } else if (op == 0xD9u) {
            result = (uint8_t)(value | nn);
        } else {
            result = (uint8_t)(value ^ nn);
        }
        if (!write8(&ctx, addr_br_ll(cpu, ll), result)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        apply_zn(cpu, result);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xDBu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        apply_arith_flags(cpu, sub_flags(value, nn, 0u));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xDCu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        apply_zn(cpu, (uint8_t)(value & nn));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xDDu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write8(&ctx, addr_br_ll(cpu, ll), nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xDEu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        cpu->a = (uint8_t)(((cpu->b & 0x0Fu) << 4) | (cpu->a & 0x0Fu));
#ifdef MB_TEST_MUTATE_PACK
        /* Test-only mutant: corrupt the packed nibble pair. */
        cpu->a = (uint8_t)(cpu->a ^ 0x01u);
#endif
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xDFu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t high = (uint8_t)((cpu->a >> 4) & 0x0Fu);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        cpu->b = high;
        cpu->a = (uint8_t)(cpu->a & 0x0Fu);
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    /* Conditional and unconditional calls and relative jumps. */
    case 0xE0u:
    case 0xE1u:
    case 0xE2u:
    case 0xE3u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t rr = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_true(cpu, (uint8_t)(op & 0x03u));
        if (taken) {
            uint16_t ret = cpu->pc;

            if (!push8(&ctx, cpu->cb)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(&ctx, ret)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            branch_taken(cpu,
                         relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }
    case 0xE4u:
    case 0xE5u:
    case 0xE6u:
    case 0xE7u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t rr = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_true(cpu, (uint8_t)(op & 0x03u));
        if (taken) {
            branch_taken(cpu,
                         relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }
    case 0xE8u:
    case 0xE9u:
    case 0xEAu:
    case 0xEBu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t disp = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_true(cpu, (uint8_t)(op & 0x03u));
        if (taken) {
            uint16_t ret = cpu->pc;

            if (!push8(&ctx, cpu->cb)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!push16(&ctx, ret)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            branch_taken(cpu, relative_target(cpu->pc, disp));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }
    case 0xECu:
    case 0xEDu:
    case 0xEEu:
    case 0xEFu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t disp = 0u;
        bool taken;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        taken = condition_true(cpu, (uint8_t)(op & 0x03u));
        if (taken) {
            branch_taken(cpu, relative_target(cpu->pc, disp));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost_cond(row, taken);
        return MB_STOP_NONE;
    }
    case 0xF0u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t rr = 0u;
        uint16_t ret = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        branch_taken(cpu, relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF1u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t rr = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        branch_taken(cpu, relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF2u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t disp = 0u;
        uint16_t ret = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        branch_taken(cpu, relative_target(cpu->pc, disp));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF3u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t disp = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        branch_taken(cpu, relative_target(cpu->pc, disp));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF4u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        branch_taken(cpu, read_hl(cpu));
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF5u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t rr = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->b = (uint8_t)(cpu->b - 1u);
        apply_z(cpu, cpu->b);
        if (cpu->b != 0u) {
            branch_taken(cpu,
                         relative_target(cpu->pc, (uint16_t)(int8_t)rr));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF6u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        cpu->a = (uint8_t)((cpu->a << 4) | (cpu->a >> 4));
#ifdef MB_TEST_MUTATE_SWAP
        /* Test-only mutant: corrupt the swapped nibbles. */
        cpu->a = (uint8_t)(cpu->a ^ 0x01u);
#endif
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF7u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t value = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!read8(&ctx, addr_hl(cpu), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        value = (uint8_t)((value << 4) | (value >> 4));
#ifdef MB_TEST_MUTATE_SWAP
        /* Test-only mutant: corrupt the swapped nibbles. */
        value = (uint8_t)(value ^ 0x01u);
#endif
        if (!write8(&ctx, addr_hl(cpu), value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF8u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t ret = 0u;
        uint8_t cb = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!pop16(&ctx, &ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!pop8(&ctx, &cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = ret;
        cpu->cb = cb;
        cpu->nb = cb;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xF9u: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t ret = 0u;
        uint8_t cb = 0u;
        uint8_t sc = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!pop8(&ctx, &sc)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!pop16(&ctx, &ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!pop8(&ctx, &cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->sc = sc;
        cpu->pc = ret;
        cpu->cb = cb;
        cpu->nb = cb;
        cpu->irq_deferred = true;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xFAu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t ret = 0u;
        uint8_t cb = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!pop16(&ctx, &ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!pop8(&ctx, &cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = (uint16_t)(ret + 2u);
        cpu->cb = cb;
        cpu->nb = cb;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xFBu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint16_t hhll = 0u;
        uint16_t ret = 0u;
        uint16_t target = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch16(&ctx, &hhll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read16(&ctx, addr_hhll(cpu, hhll), &target)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = target;
        cpu->cb = cpu->nb;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xFCu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t kk = 0u;
        uint16_t ret = 0u;
        uint16_t target = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &kk)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push8(&ctx, cpu->sc)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read16(&ctx, (uint32_t)kk, &target)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = target;
        cpu->cb = cpu->nb;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xFDu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t kk = 0u;
        uint16_t target = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        if (!fetch8(&ctx, &kk)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read16(&ctx, (uint32_t)kk, &target)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = target;
        cpu->cb = cpu->nb;
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    case 0xFFu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx);
        }
        *cost_out = row_cost(row);
        return MB_STOP_NONE;
    }
    default:
        return record_unsupported(&ctx);
    }
}

/*
 * The public step keeps the I0/I1 mirror in sync with SC: any instruction
 * that writes SC (LD/AND/OR/XOR/POP/RETE) updates irq_level from bits 7-6.
 * Exception acceptance sets irq_level directly in mb_cpu_service_irq.
 */
mb_stop_reason mb_cpu_step(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                           uint32_t *cost_out)
{
    uint8_t sc_before = cpu->sc;
    mb_stop_reason reason;

    /*
     * Instruction boundary: advance the step index before execution so a
     * faulting instruction records its 1-based position. A HALT/SLP idle tick
     * retires no instruction, so it does not advance the counter.
     */
    if (!cpu->halted) {
        cpu->step_index++;
    }
    reason = cpu_execute(cpu, bus, fault, cost_out);

    if (cpu->sc != sc_before) {
        cpu->irq_level = (uint8_t)((cpu->sc >> 6) & 0x03u);
    }
    return reason;
}
