/*
 * Provenance: instruction encodings and bus-cycle counts in this file are
 * derived from documented facts in the Epson S1C88 Core CPU Manual
 * (MF658-05, 2001). No manual text or tables were copied. PokeMini and
 * SameBoy were read for behavior and structure only; no code was copied.
 *
 * Implemented opcode and bus-cycle table (original summary).
 *
 * Facts are taken from the manual: the "Cycle" column of section 4.3.3 is
 * a bus-cycle count (section 3.1.1); every 16-bit operand is stored low
 * byte first; dd, rr and qqrr are signed displacements; a taken branch
 * copies NB into CB and a not-taken conditional branch copies CB into NB
 * (section 2.3.4); the stack pre-decrements on push and post-increments
 * on pop (section 2.4.3).
 *
 *   machine code   mnemonic        bytes  bus cycles  citation
 *   ------------------------------------------------------------------
 *   40..5B         LD r,r'           1       1        4.3.3 8-bit transfer
 *                  op = 0x40 | (dst << 3) | src; dst/src: A=0 B=1 L=2 H=3
 *   B0 nn          LD A,#nn          2       2
 *   B1 nn          LD B,#nn          2       2
 *   B2 nn          LD L,#nn          2       2
 *   B3 nn          LD H,#nn          2       2
 *   44 ll          LD A,[BR:ll]      2       3        4.1.6, 4.3.3
 *   78 ll          LD [BR:ll],A      2       3
 *   45             LD A,[HL]         1       2        4.1.3, 4.3.3
 *   68             LD [HL],A         1       2
 *   46             LD A,[IX]         1       2
 *   60             LD [IX],A         1       2
 *   47             LD A,[IY]         1       2
 *   70             LD [IY],A         1       2
 *   CE 40 dd       LD A,[IX+dd]      3       4        4.1.4, 4.3.3
 *   CE 41 dd       LD A,[IY+dd]      3       4
 *   CE 44 dd       LD [IX+dd],A      3       4
 *   CE 45 dd       LD [IY+dd],A      3       4
 *   C4 nn mm       LD BA,#mmnn       3       3        4.3.3 16-bit transfer
 *   C5 nn mm       LD HL,#mmnn       3       3
 *   C6 nn mm       LD IX,#mmnn       3       3
 *   C7 nn mm       LD IY,#mmnn       3       3
 *   B4 nn          LD BR,#nn         2       2        4.3.3 page/bank
 *   CE C4 nn       LD NB,#nn         3       4
 *   CE C5 nn       LD EP,#nn         3       3
 *   CE C6 nn       LD XP,#nn         3       3
 *   CE C7 nn       LD YP,#nn         3       3
 *   CF 6E nn mm    LD SP,#mmnn       4       4
 *   A0             PUSH BA           1       4        4.3.3 stack control
 *   A1             PUSH HL           1       4
 *   A2             PUSH IX           1       4
 *   A3             PUSH IY           1       4
 *   A8             POP BA            1       3
 *   A9             POP HL            1       3
 *   AA             POP IX            1       3
 *   AB             POP IY            1       3
 *   F0 rr          CARS rr           2       5        4.3.3 branch, max mode
 *   F8             RET               1       4        4.3.3, max mode
 *   00             ADD A,A           1       2        4.3.3 8-bit arithmetic
 *   01             ADD A,B           1       2
 *   02 nn          ADD A,#nn         2       2
 *   08             ADC A,A           1       2
 *   09             ADC A,B           1       2
 *   0A nn          ADC A,#nn         2       2
 *   10             SUB A,A           1       2
 *   11             SUB A,B           1       2
 *   12 nn          SUB A,#nn         2       2
 *   18             SBC A,A           1       2
 *   19             SBC A,B           1       2
 *   1A nn          SBC A,#nn         2       2
 *   20             AND A,A           1       2
 *   21             AND A,B           1       2
 *   22 nn          AND A,#nn         2       2
 *   28             OR A,A            1       2
 *   29             OR A,B            1       2
 *   2A nn          OR A,#nn          2       2
 *   30             CP A,A            1       2
 *   31             CP A,B            1       2
 *   32 nn          CP A,#nn          2       2
 *   38             XOR A,A           1       2
 *   39             XOR A,B           1       2
 *   3A nn          XOR A,#nn         2       2
 *   80..83         INC r             1       2        r = A,B,L,H
 *   88..8B         DEC r             1       2
 *   FF             NOP               1       2        4.3.3 system
 *   F1 rr          JRS rr            2       2        4.3.3 branch
 *   E4 rr          JRS C,rr          2       2
 *   E5 rr          JRS NC,rr         2       2
 *   E6 rr          JRS Z,rr          2       2
 *   E7 rr          JRS NZ,rr         2       2
 *   F3 rr qq       JRL qqrr          3       3
 *   EC rr qq       JRL C,qqrr        3       3
 *   ED rr qq       JRL NC,qqrr       3       3
 *   EE rr qq       JRL Z,qqrr        3       3
 *   EF rr qq       JRL NZ,qqrr       3       3
 *
 * Not implemented: every other first byte, and every CE/CF second byte not
 * listed above. CF 6E (LD SP,#mmnn) is the only implemented CF form; CE D8
 * (MLT) and the 16-bit ALU forms such as CF 00 stay unsupported. They are
 * reported as unsupported_opcode with their bytes rather than guessed or
 * executed as a NOP.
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

typedef struct {
    mb_cpu *cpu;
    mb_bus *bus;
    mb_fault *fault;
    uint16_t instr;
    uint8_t opcode[2]; /* bytes fetched so far, for an illegal-access fault */
    uint8_t opcode_len;
} mb_exec_ctx;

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

static mb_stop_reason record_illegal(mb_exec_ctx *ctx, uint32_t addr,
                                     bool is_fetch)
{
    ctx->fault->reason = MB_STOP_ILLEGAL_ACCESS;
    ctx->fault->instr_pc = ctx->instr;
    ctx->fault->opcode[0] = ctx->opcode[0];
    ctx->fault->opcode[1] = ctx->opcode[1];
    ctx->fault->opcode[2] = 0u;
    ctx->fault->opcode[3] = 0u;
    ctx->fault->opcode_len = ctx->opcode_len;
    ctx->fault->address = addr;
    ctx->fault->has_address = true;
    ctx->fault->is_fetch = is_fetch;
    ctx->fault->code_bank = ctx->cpu->cb;
    return MB_STOP_ILLEGAL_ACCESS;
}

static mb_stop_reason record_unsupported(mb_exec_ctx *ctx, uint8_t first,
                                         uint8_t second, uint8_t len)
{
    ctx->fault->reason = MB_STOP_UNSUPPORTED_OPCODE;
    ctx->fault->instr_pc = ctx->instr;
    ctx->fault->opcode[0] = first;
    ctx->fault->opcode[1] = second;
    ctx->fault->opcode[2] = 0u;
    ctx->fault->opcode[3] = 0u;
    ctx->fault->opcode_len = len;
    ctx->fault->code_bank = ctx->cpu->cb;
    return MB_STOP_UNSUPPORTED_OPCODE;
}

static bool read8(mb_exec_ctx *ctx, uint32_t addr, uint8_t *out)
{
    if (mb_bus_read8(ctx->bus, addr, out) != MB_BUS_OK) {
        (void)record_illegal(ctx, addr, false);
        return false;
    }
    return true;
}

static bool write8(mb_exec_ctx *ctx, uint32_t addr, uint8_t value)
{
    if (mb_bus_write8(ctx->bus, addr, value) != MB_BUS_OK) {
        (void)record_illegal(ctx, addr, false);
        return false;
    }
    return true;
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
    return ((uint32_t)cpu->cb << MB_CODE_BANK_SHIFT) |
           ((uint32_t)cpu->pc & (MB_CODE_AREA_BASE - 1u));
}

/*
 * An instruction fetch is the one access whose address is a 16-bit PC, so it
 * records is_fetch and lets the report compose the code bank. Every data
 * access already passes a 24-bit composed address.
 */
static bool fetch8(mb_exec_ctx *ctx, uint8_t *out)
{
    if (mb_bus_read8(ctx->bus, mb_cpu_code_addr(ctx->cpu), out) != MB_BUS_OK) {
        (void)record_illegal(ctx, ctx->cpu->pc, true);
        return false;
    }
    ctx->cpu->pc++;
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
 * declared profile, so the composed address equals SP; changing the declared
 * page now moves stack traffic instead of being a silent no-op.
 */
static uint32_t stack_addr(const mb_cpu *cpu)
{
    return ((uint32_t)MB_STACK_PAGE << 16) | (uint32_t)cpu->sp;
}

/* The stack pre-decrements on push and post-increments on pop. */
static bool push8(mb_exec_ctx *ctx, uint8_t value)
{
    ctx->cpu->sp--;
    return write8(ctx, stack_addr(ctx->cpu), value);
}

/* Push high byte then low byte so a later pop16 yields low then high. */
static bool push16(mb_exec_ctx *ctx, uint16_t value)
{
    if (!push8(ctx, (uint8_t)(value >> 8))) {
        return false;
    }
    if (!push8(ctx, (uint8_t)(value & 0xFFu))) {
        return false;
    }
    return true;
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
 * Address composition. In MODEL2/3 the page registers extend the 16-bit
 * pointer: EP for [HL] and [BR:ll], XP for IX, YP for IY (section 4.1).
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

static void apply_arith_flags(mb_cpu *cpu, uint8_t flags)
{
    cpu->sc = (uint8_t)((cpu->sc & (uint8_t)~MB_FLAG_MASK) |
                        (flags & MB_FLAG_MASK));
}

/* AND, OR, XOR and shifts affect only Z and N (section 4.3.3). */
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

/* Family is the high five bits: 00 ADD, 08 ADC, ... 30 CP, 38 XOR. */
static void exec_alu(mb_cpu *cpu, uint8_t family, uint8_t operand)
{
    uint8_t a = cpu->a;
    uint8_t carry = (uint8_t)(((cpu->sc & MB_SC_FLAG_C) != 0u) ? 1u : 0u);

    switch (family) {
    case 0x00u: /* ADD */
        apply_arith_flags(cpu, add_flags(a, operand, 0u));
        cpu->a = (uint8_t)(a + operand);
        break;
    case 0x08u: /* ADC */
        apply_arith_flags(cpu, add_flags(a, operand, carry));
        cpu->a = (uint8_t)((uint16_t)a + (uint16_t)operand +
                           (uint16_t)carry);
        break;
    case 0x10u: /* SUB */
        apply_arith_flags(cpu, sub_flags(a, operand, 0u));
        cpu->a = (uint8_t)(a - operand);
        break;
    case 0x18u: /* SBC */
        apply_arith_flags(cpu, sub_flags(a, operand, carry));
        cpu->a = (uint8_t)((int)a - (int)operand - (int)carry);
        break;
    case 0x20u: /* AND */
        cpu->a = (uint8_t)(a & operand);
        apply_zn(cpu, cpu->a);
        break;
    case 0x28u: /* OR */
        cpu->a = (uint8_t)(a | operand);
        apply_zn(cpu, cpu->a);
        break;
    case 0x30u: /* CP: flags only, A is unchanged */
        apply_arith_flags(cpu, sub_flags(a, operand, 0u));
        break;
    default: /* 0x38 XOR */
        cpu->a = (uint8_t)(a ^ operand);
        apply_zn(cpu, cpu->a);
        break;
    }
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

static void branch_taken(mb_cpu *cpu, uint16_t target)
{
    cpu->pc = target;
    cpu->cb = cpu->nb;
}

static void branch_not_taken(mb_cpu *cpu)
{
    cpu->nb = cpu->cb;
}

static bool condition_true(const mb_cpu *cpu, uint8_t opcode)
{
    switch (opcode) {
    case 0xE4u:
    case 0xECu:
        return (cpu->sc & MB_SC_FLAG_C) != 0u;
    case 0xE5u:
    case 0xEDu:
        return (cpu->sc & MB_SC_FLAG_C) == 0u;
    case 0xE6u:
    case 0xEEu:
        return (cpu->sc & MB_SC_FLAG_Z) != 0u;
    default: /* 0xE7, 0xEF: NZ */
        return (cpu->sc & MB_SC_FLAG_Z) == 0u;
    }
}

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
    cpu->pc = entry_pc;
}

mb_stop_reason mb_cpu_step(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                           uint32_t *cost_out)
{
    mb_exec_ctx ctx;
    uint8_t op = 0u;

    *cost_out = 0u;
    memset(fault, 0, sizeof(*fault));
    ctx.cpu = cpu;
    ctx.bus = bus;
    ctx.fault = fault;
    ctx.instr = cpu->pc;
    ctx.opcode[0] = 0u;
    ctx.opcode[1] = 0u;
    ctx.opcode_len = 0u;
    fault->instr_pc = ctx.instr;

    if (!fetch8(&ctx, &op)) {
        return MB_STOP_ILLEGAL_ACCESS;
    }
    ctx.opcode[0] = op;
    ctx.opcode_len = 1u;

    /* Register-direct 8-bit transfers: 40..5B with a 3-bit source. */
    if (op >= 0x40u && op <= 0x5Bu && (op & 0x07u) <= 3u) {
        uint8_t dst = (uint8_t)((op >> 3) & 0x03u);
        uint8_t src = (uint8_t)(op & 0x03u);
        write_reg8(cpu, dst, read_reg8(cpu, src));
        *cost_out = 1u;
        return MB_STOP_NONE;
    }

    /* 8-bit ALU on A: families 00..38, operand forms A, B or #nn. */
    if (op <= 0x3Au && (op & 0x07u) <= 2u) {
        uint8_t family = (uint8_t)(op & 0xF8u);
        uint8_t sel = (uint8_t)(op & 0x07u);
        uint8_t operand = 0u;

        if (sel == 0u) {
            operand = cpu->a;
        } else if (sel == 1u) {
            operand = cpu->b;
        } else if (!fetch8(&ctx, &operand)) {
            return MB_STOP_ILLEGAL_ACCESS;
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
        *cost_out = 2u;
        return MB_STOP_NONE;
    }

    switch (op) {
    /* 8-bit immediate loads. */
    case 0xB0u:
    case 0xB1u:
    case 0xB2u:
    case 0xB3u: {
        uint8_t imm = 0u;
        if (!fetch8(&ctx, &imm)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        write_reg8(cpu, (uint8_t)(op - 0xB0u), imm);
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    /* 8-bit absolute addressing: [BR:ll]. */
    case 0x44u: {
        uint8_t ll = 0u;
        uint8_t value = 0u;
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!read8(&ctx, addr_br_ll(cpu, ll), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0x78u: {
        uint8_t ll = 0u;
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!write8(&ctx, addr_br_ll(cpu, ll), cpu->a)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    /* Register indirect addressing: [HL], [IX], [IY]. */
    case 0x45u: {
        uint8_t value = 0u;
        if (!read8(&ctx, addr_hl(cpu), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0x68u:
        if (!write8(&ctx, addr_hl(cpu), cpu->a)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 2u;
        return MB_STOP_NONE;
    case 0x46u: {
        uint8_t value = 0u;
        if (!read8(&ctx, addr_ix(cpu), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0x60u:
        if (!write8(&ctx, addr_ix(cpu), cpu->a)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 2u;
        return MB_STOP_NONE;
    case 0x47u: {
        uint8_t value = 0u;
        if (!read8(&ctx, addr_iy(cpu), &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0x70u:
        if (!write8(&ctx, addr_iy(cpu), cpu->a)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 2u;
        return MB_STOP_NONE;
    /* 16-bit immediate loads. */
    case 0xC4u: {
        uint16_t value = 0u;
        if (!fetch16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = (uint8_t)(value & 0xFFu);
        cpu->b = (uint8_t)(value >> 8);
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xC5u: {
        uint16_t value = 0u;
        if (!fetch16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->l = (uint8_t)(value & 0xFFu);
        cpu->h = (uint8_t)(value >> 8);
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xC6u: {
        uint16_t value = 0u;
        if (!fetch16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->ix = value;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xC7u: {
        uint16_t value = 0u;
        if (!fetch16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->iy = value;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    /* Base register load. */
    case 0xB4u: {
        uint8_t value = 0u;
        if (!fetch8(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->br = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    /* Stack control. */
    case 0xA0u:
        if (!push16(&ctx, (uint16_t)(((uint16_t)cpu->b << 8) |
                                     (uint16_t)cpu->a))) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 4u;
        return MB_STOP_NONE;
    case 0xA1u:
        if (!push16(&ctx, (uint16_t)(((uint16_t)cpu->h << 8) |
                                     (uint16_t)cpu->l))) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 4u;
        return MB_STOP_NONE;
    case 0xA2u:
        if (!push16(&ctx, cpu->ix)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 4u;
        return MB_STOP_NONE;
    case 0xA3u:
        if (!push16(&ctx, cpu->iy)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 4u;
        return MB_STOP_NONE;
    case 0xA8u: {
        uint16_t value = 0u;
        if (!pop16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = (uint8_t)(value & 0xFFu);
        cpu->b = (uint8_t)(value >> 8);
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xA9u: {
        uint16_t value = 0u;
        if (!pop16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->l = (uint8_t)(value & 0xFFu);
        cpu->h = (uint8_t)(value >> 8);
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xAAu: {
        uint16_t value = 0u;
        if (!pop16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->ix = value;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xABu: {
        uint16_t value = 0u;
        if (!pop16(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->iy = value;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    /* Increment and decrement. */
    case 0x80u:
    case 0x81u:
    case 0x82u:
    case 0x83u:
        exec_inc(cpu, (uint8_t)(op & 0x03u));
        *cost_out = 2u;
        return MB_STOP_NONE;
    case 0x88u:
    case 0x89u:
    case 0x8Au:
    case 0x8Bu:
        exec_dec(cpu, (uint8_t)(op & 0x03u));
        *cost_out = 2u;
        return MB_STOP_NONE;
    /* NOP. */
    case 0xFFu:
        *cost_out = 2u;
        return MB_STOP_NONE;
    /* Short relative branches. */
    case 0xF1u: {
        uint8_t rr = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 2. */
        branch_taken(cpu, (uint16_t)(cpu->pc + (uint16_t)(int8_t)rr - 1u));
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0xE4u:
    case 0xE5u:
    case 0xE6u:
    case 0xE7u: {
        uint8_t rr = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (condition_true(cpu, op)) {
            branch_taken(cpu,
                         (uint16_t)(cpu->pc + (uint16_t)(int8_t)rr - 1u));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    /* Long relative branches. */
    case 0xF3u: {
        uint16_t disp = 0u;
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 3. */
        branch_taken(cpu, (uint16_t)(cpu->pc + disp - 1u));
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xECu:
    case 0xEDu:
    case 0xEEu:
    case 0xEFu: {
        uint16_t disp = 0u;
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (condition_true(cpu, op)) {
            branch_taken(cpu, (uint16_t)(cpu->pc + disp - 1u));
        } else {
            branch_not_taken(cpu);
        }
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    /* Call and return. */
    case 0xF0u: {
        uint8_t rr = 0u;
        uint16_t ret = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 2 (return address). */
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        branch_taken(cpu, (uint16_t)(cpu->pc + (uint16_t)(int8_t)rr - 1u));
        *cost_out = 5u;
        return MB_STOP_NONE;
    }
    case 0xF8u: {
        uint16_t ret = 0u;
        uint8_t cb = 0u;
        if (!pop16(&ctx, &ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!pop8(&ctx, &cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = ret;
        cpu->cb = cb;
        cpu->nb = cb;
        *cost_out = 4u;
        return MB_STOP_NONE;
    }
    /*
     * D0-DF memory-immediate group. D8 AND, D9 OR and DA XOR read, modify and
     * write [BR:ll] with the following immediate byte; DD stores it. The
     * bus-cycle cost and validity come from the generated fact table (D-02).
     * Every other cell in the block is undefined in this seed and falls
     * through to the unsupported-opcode default.
     */
    case 0xD8u:
    case 0xD9u:
    case 0xDAu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;
        uint8_t value = 0u;
        uint8_t result = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx, op, 0u, 1u);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ctx.opcode[1] = ll;
        ctx.opcode_len = 2u;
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
        *cost_out = (uint32_t)row->cycles_max;
        return MB_STOP_NONE;
    }
    case 0xDDu: {
        const mb_isa_row *row = mb_isa_lookup(0u, op);
        uint8_t ll = 0u;
        uint8_t nn = 0u;

        if (row == NULL || !row->valid) {
            return record_unsupported(&ctx, op, 0u, 1u);
        }
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!fetch8(&ctx, &nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ctx.opcode[1] = ll;
        ctx.opcode_len = 2u;
        if (!write8(&ctx, addr_br_ll(cpu, ll), nn)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = (uint32_t)row->cycles_max;
        return MB_STOP_NONE;
    }
    /* CE prefix: register-indirect with displacement and page/bank loads. */
    case 0xCEu: {
        uint8_t sub = 0u;
        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ctx.opcode[1] = sub;
        ctx.opcode_len = 2u;
        switch (sub) {
        case 0xC4u: {
            uint8_t value = 0u;
            if (!fetch8(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->nb = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        case 0xC5u: {
            uint8_t value = 0u;
            if (!fetch8(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->ep = value;
            *cost_out = 3u;
            return MB_STOP_NONE;
        }
        case 0xC6u: {
            uint8_t value = 0u;
            if (!fetch8(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->xp = value;
            *cost_out = 3u;
            return MB_STOP_NONE;
        }
        case 0xC7u: {
            uint8_t value = 0u;
            if (!fetch8(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->yp = value;
            *cost_out = 3u;
            return MB_STOP_NONE;
        }
        case 0x40u: {
            uint8_t dd = 0u;
            uint8_t value = 0u;
            if (!fetch8(&ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_ix_dd(cpu, dd), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->a = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        case 0x41u: {
            uint8_t dd = 0u;
            uint8_t value = 0u;
            if (!fetch8(&ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!read8(&ctx, addr_iy_dd(cpu, dd), &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->a = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        case 0x44u: {
            uint8_t dd = 0u;
            if (!fetch8(&ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!write8(&ctx, addr_ix_dd(cpu, dd), cpu->a)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        case 0x45u: {
            uint8_t dd = 0u;
            if (!fetch8(&ctx, &dd)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            if (!write8(&ctx, addr_iy_dd(cpu, dd), cpu->a)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        default:
            return record_unsupported(&ctx, op, sub, 2u);
        }
    }
    /* CF prefix: LD SP,#mmnn; every other second byte faults. */
    case 0xCFu: {
        uint8_t sub = 0u;
        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        ctx.opcode[1] = sub;
        ctx.opcode_len = 2u;
        if (sub == 0x6Eu) {
            uint16_t value = 0u;
            if (!fetch16(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sp = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        return record_unsupported(&ctx, op, sub, 2u);
    }
    default:
        return record_unsupported(&ctx, op, 0u, 1u);
    }
}
