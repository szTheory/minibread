/*
 * Provenance: instruction encodings and bus-cycle counts in this file are
 * derived from documented facts in the Epson S1C88 Core CPU Manual
 * (MF658-05, 2001). No manual text or tables were copied. PokeMini and
 * SameBoy were read for behavior and structure only; no code was copied.
 *
 * Phase 1 implements only the opcodes the authored witness needs. Every
 * other opcode reports unsupported_opcode with its first one or two bytes.
 */

#include "minibread/cpu.h"
#include "minibread/bus.h"

#include <string.h>

/* SC flag bits: Z=0x01, C=0x02, V=0x04, N=0x08, D=0x10, U=0x20,
 * I0=0x40, I1=0x80. Reset value 0xC0 has I0 and I1 set. */
#define MB_FLAG_Z 0x01u
#define MB_FLAG_C 0x02u
#define MB_FLAG_V 0x04u
#define MB_FLAG_N 0x08u
#define MB_FLAG_MASK (MB_FLAG_Z | MB_FLAG_C | MB_FLAG_V | MB_FLAG_N)

typedef struct {
    mb_cpu *cpu;
    mb_bus *bus;
    mb_fault *fault;
} mb_exec_ctx;

static void record_illegal(mb_exec_ctx *ctx, uint32_t addr)
{
    ctx->fault->reason = MB_STOP_ILLEGAL_ACCESS;
    ctx->fault->address = addr;
    ctx->fault->has_address = true;
}

static void record_unsupported(mb_exec_ctx *ctx, uint8_t first, uint8_t second,
                               uint8_t len)
{
    ctx->fault->reason = MB_STOP_UNSUPPORTED_OPCODE;
    ctx->fault->opcode[0] = first;
    ctx->fault->opcode[1] = second;
    ctx->fault->opcode_len = len;
}

static bool fetch8(mb_exec_ctx *ctx, uint8_t *out)
{
    if (mb_bus_read8(ctx->bus, ctx->cpu->pc, out) != MB_BUS_OK) {
        record_illegal(ctx, ctx->cpu->pc);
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

/* The stack pre-decrements on push and post-increments on pop. */
static bool push8(mb_exec_ctx *ctx, uint8_t value)
{
    ctx->cpu->sp--;
    if (mb_bus_write8(ctx->bus, ctx->cpu->sp, value) != MB_BUS_OK) {
        record_illegal(ctx, ctx->cpu->sp);
        return false;
    }
    return true;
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
    if (mb_bus_read8(ctx->bus, ctx->cpu->sp, out) != MB_BUS_OK) {
        record_illegal(ctx, ctx->cpu->sp);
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

static mb_stop_reason exec_add_a_imm(mb_exec_ctx *ctx, uint8_t imm)
{
    uint8_t a = ctx->cpu->a;
    uint16_t sum = (uint16_t)a + (uint16_t)imm;
    uint8_t result = (uint8_t)sum;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= MB_FLAG_Z;
    }
    if (sum > 0xFFu) {
        flags |= MB_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= MB_FLAG_N;
    }
    if (((a ^ result) & (imm ^ result) & 0x80u) != 0u) {
        flags |= MB_FLAG_V;
    }
    ctx->cpu->sc = (uint8_t)((ctx->cpu->sc & (uint8_t)~MB_FLAG_MASK) | flags);
    ctx->cpu->a = result;
    return MB_STOP_NONE;
}

static mb_stop_reason exec_cp_a_imm(mb_exec_ctx *ctx, uint8_t imm)
{
    uint8_t a = ctx->cpu->a;
    uint8_t result = (uint8_t)(a - imm);
    uint8_t flags = 0u;

    if (a == imm) {
        flags |= MB_FLAG_Z;
    }
    if (a < imm) {
        flags |= MB_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= MB_FLAG_N;
    }
    if (((a ^ imm) & (a ^ result) & 0x80u) != 0u) {
        flags |= MB_FLAG_V;
    }
    ctx->cpu->sc = (uint8_t)((ctx->cpu->sc & (uint8_t)~MB_FLAG_MASK) | flags);
    return MB_STOP_NONE;
}

mb_stop_reason mb_cpu_step(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                           uint32_t *cost_out)
{
    mb_exec_ctx ctx;
    uint16_t instr;
    uint8_t op = 0u;

    *cost_out = 0u;
    memset(fault, 0, sizeof(*fault));
    ctx.cpu = cpu;
    ctx.bus = bus;
    ctx.fault = fault;

    instr = cpu->pc;
    fault->instr_pc = instr;

    if (!fetch8(&ctx, &op)) {
        return MB_STOP_ILLEGAL_ACCESS;
    }

    switch (op) {
    case 0xCF: { /* prefix: LD r,#imm16 */
        uint8_t sub = 0u;
        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (sub == 0x6E) { /* LD SP,#imm16 */
            uint16_t value = 0u;
            if (!fetch16(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->sp = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        record_unsupported(&ctx, op, sub, 2u);
        return MB_STOP_UNSUPPORTED_OPCODE;
    }
    case 0xCE: { /* prefix: LD r,#imm8 */
        uint8_t sub = 0u;
        if (!fetch8(&ctx, &sub)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (sub == 0xC4) { /* LD NB,#imm8 */
            uint8_t value = 0u;
            if (!fetch8(&ctx, &value)) {
                return MB_STOP_ILLEGAL_ACCESS;
            }
            cpu->nb = value;
            *cost_out = 4u;
            return MB_STOP_NONE;
        }
        record_unsupported(&ctx, op, sub, 2u);
        return MB_STOP_UNSUPPORTED_OPCODE;
    }
    case 0xB4: { /* LD BR,#imm8 */
        uint8_t value = 0u;
        if (!fetch8(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->br = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0xB0: { /* LD A,#imm8 */
        uint8_t value = 0u;
        if (!fetch8(&ctx, &value)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->a = value;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0xF3: { /* JRL qqrr: target = instruction + qqrr + 2; CB <- NB */
        uint16_t disp = 0u;
        if (!fetch16(&ctx, &disp)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 3. */
        cpu->pc = (uint16_t)(cpu->pc + disp - 1u);
        cpu->cb = cpu->nb;
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0xF1: { /* JRS rr: target = instruction + rr + 1; CB <- NB */
        uint8_t rr = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 2. */
        cpu->pc = (uint16_t)(cpu->pc + (int8_t)rr - 1);
        cpu->cb = cpu->nb;
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0xF0: { /* CARS rr: push CB,PC; target = instruction + rr + 1 */
        uint8_t rr = 0u;
        uint16_t ret = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        /* After the operand fetch PC = instruction + 2 (the return address). */
        ret = cpu->pc;
        if (!push8(&ctx, cpu->cb)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if (!push16(&ctx, ret)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        cpu->pc = (uint16_t)(cpu->pc + (int8_t)rr - 1);
        cpu->cb = cpu->nb;
        *cost_out = 5u;
        return MB_STOP_NONE;
    }
    case 0xF8: { /* RET: pop PC then CB; NB <- CB */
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
    case 0x78: { /* LD [BR:ll],A; address = (EP<<16)|(BR<<8)|ll */
        uint8_t ll = 0u;
        uint32_t addr;
        if (!fetch8(&ctx, &ll)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        addr = ((uint32_t)cpu->ep << 16) | ((uint32_t)cpu->br << 8) |
               (uint32_t)ll;
        if (mb_bus_write8(bus, addr, cpu->a) != MB_BUS_OK) {
            record_illegal(&ctx, addr);
            return MB_STOP_ILLEGAL_ACCESS;
        }
        *cost_out = 3u;
        return MB_STOP_NONE;
    }
    case 0x02: { /* ADD A,#imm8 */
        uint8_t imm = 0u;
        if (!fetch8(&ctx, &imm)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        (void)exec_add_a_imm(&ctx, imm);
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0x32: { /* CP A,#imm8 */
        uint8_t imm = 0u;
        if (!fetch8(&ctx, &imm)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        (void)exec_cp_a_imm(&ctx, imm);
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    case 0xE7: { /* JRS NZ,rr */
        uint8_t rr = 0u;
        if (!fetch8(&ctx, &rr)) {
            return MB_STOP_ILLEGAL_ACCESS;
        }
        if ((cpu->sc & MB_FLAG_Z) == 0u) {
            /* Taken: target = instruction + rr + 1; CB <- NB. */
            cpu->pc = (uint16_t)(cpu->pc + (int8_t)rr - 1);
            cpu->cb = cpu->nb;
        } else {
            /* Not taken: NB <- CB. */
            cpu->nb = cpu->cb;
        }
        *cost_out = 2u;
        return MB_STOP_NONE;
    }
    default:
        record_unsupported(&ctx, op, 0u, 1u);
        return MB_STOP_UNSUPPORTED_OPCODE;
    }
}
