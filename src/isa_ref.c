/*
 * Independent S1C88 reference model for the SYN conformance vectors.
 *
 * Provenance: the semantics are derived from documented facts in the Epson
 * S1C88 Core CPU Manual (MF658-05, 2001), the same cited source as the
 * fact table. This is a second, deliberately simple implementation. It does
 * not call src/cpu.c and shares no decoder helper with it, so a bug in one
 * implementation does not silently define the expected value for the other.
 *
 * This file is a development tool only. It is not linked into the shipped
 * runner, the static library or the libretro artifact.
 */

#include "isa_ref.h"

#include <stdbool.h>
#include <string.h>

/* Kept local so this model does not depend on a core header. */
#define REF_SC_FLAG_Z 0x01u
#define REF_SC_FLAG_C 0x02u
#define REF_SC_FLAG_V 0x04u
#define REF_SC_FLAG_N 0x08u
#define REF_FLAG_MASK \
    (REF_SC_FLAG_Z | REF_SC_FLAG_C | REF_SC_FLAG_V | REF_SC_FLAG_N)

static uint8_t read_reg8(const mb_ref_state *s, uint8_t code)
{
    switch (code) {
    case 0u:
        return s->a;
    case 1u:
        return s->b;
    case 2u:
        return s->l;
    default:
        return s->h;
    }
}

static void write_reg8(mb_ref_state *s, uint8_t code, uint8_t value)
{
    switch (code) {
    case 0u:
        s->a = value;
        break;
    case 1u:
        s->b = value;
        break;
    case 2u:
        s->l = value;
        break;
    default:
        s->h = value;
        break;
    }
}

static void apply_arith_flags(mb_ref_state *s, uint8_t flags)
{
    s->sc = (uint8_t)((s->sc & (uint8_t)~REF_FLAG_MASK) |
                      (flags & REF_FLAG_MASK));
}

static void apply_zn(mb_ref_state *s, uint8_t result)
{
    uint8_t sc = (uint8_t)(s->sc &
                           (uint8_t)~(REF_SC_FLAG_Z | REF_SC_FLAG_N));

    if (result == 0u) {
        sc |= REF_SC_FLAG_Z;
    }
    if ((result & 0x80u) != 0u) {
        sc |= REF_SC_FLAG_N;
    }
    s->sc = sc;
}

static void apply_z(mb_ref_state *s, uint8_t result)
{
    if (result == 0u) {
        s->sc |= REF_SC_FLAG_Z;
    } else {
        s->sc &= (uint8_t)~REF_SC_FLAG_Z;
    }
}

static uint8_t add_flags(uint8_t a, uint8_t b, uint8_t carry)
{
    uint16_t sum = (uint16_t)a + (uint16_t)b + (uint16_t)carry;
    uint8_t result = (uint8_t)sum;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= REF_SC_FLAG_Z;
    }
    if (sum > 0xFFu) {
        flags |= REF_SC_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= REF_SC_FLAG_N;
    }
    if (((a ^ result) & (b ^ result) & 0x80u) != 0u) {
        flags |= REF_SC_FLAG_V;
    }
    return flags;
}

static uint8_t sub_flags(uint8_t a, uint8_t b, uint8_t borrow)
{
    int difference = (int)a - (int)b - (int)borrow;
    uint8_t result = (uint8_t)difference;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= REF_SC_FLAG_Z;
    }
    if (difference < 0) {
        flags |= REF_SC_FLAG_C;
    }
    if ((result & 0x80u) != 0u) {
        flags |= REF_SC_FLAG_N;
    }
    if (((a ^ b) & (a ^ result) & 0x80u) != 0u) {
        flags |= REF_SC_FLAG_V;
    }
    return flags;
}

static void exec_alu(mb_ref_state *s, uint8_t family, uint8_t operand)
{
    uint8_t a = s->a;
    uint8_t carry = (uint8_t)(((s->sc & REF_SC_FLAG_C) != 0u) ? 1u : 0u);

    switch (family) {
    case 0x00u:
        apply_arith_flags(s, add_flags(a, operand, 0u));
        s->a = (uint8_t)(a + operand);
        break;
    case 0x08u:
        apply_arith_flags(s, add_flags(a, operand, carry));
        s->a = (uint8_t)((uint16_t)a + (uint16_t)operand + (uint16_t)carry);
        break;
    case 0x10u:
        apply_arith_flags(s, sub_flags(a, operand, 0u));
        s->a = (uint8_t)(a - operand);
        break;
    case 0x18u:
        apply_arith_flags(s, sub_flags(a, operand, carry));
        s->a = (uint8_t)((int)a - (int)operand - (int)carry);
        break;
    case 0x20u:
        s->a = (uint8_t)(a & operand);
        apply_zn(s, s->a);
        break;
    case 0x28u:
        s->a = (uint8_t)(a | operand);
        apply_zn(s, s->a);
        break;
    case 0x30u:
        apply_arith_flags(s, sub_flags(a, operand, 0u));
        break;
    default:
        s->a = (uint8_t)(a ^ operand);
        apply_zn(s, s->a);
        break;
    }
}

static uint32_t ref_addr_br_ll(const mb_ref_state *s, uint8_t ll)
{
    return ((uint32_t)s->ep << 16) | ((uint32_t)s->br << 8) | (uint32_t)ll;
}

static uint32_t ref_addr_hl(const mb_ref_state *s)
{
    return ((uint32_t)s->ep << 16) | ((uint32_t)s->h << 8) | (uint32_t)s->l;
}

static uint32_t ref_addr_ix(const mb_ref_state *s)
{
    return ((uint32_t)s->xp << 16) | (uint32_t)s->ix;
}

static uint32_t ref_addr_iy(const mb_ref_state *s)
{
    return ((uint32_t)s->yp << 16) | (uint32_t)s->iy;
}

static uint32_t ref_addr_ix_dd(const mb_ref_state *s, uint8_t dd)
{
    uint16_t base = (uint16_t)(s->ix + (uint16_t)(int8_t)dd);

    return ((uint32_t)s->xp << 16) | (uint32_t)base;
}

static uint32_t ref_addr_iy_dd(const mb_ref_state *s, uint8_t dd)
{
    uint16_t base = (uint16_t)(s->iy + (uint16_t)(int8_t)dd);

    return ((uint32_t)s->yp << 16) | (uint32_t)base;
}

static bool ref_read8(mb_ref_result *result, const mb_ref_state *s,
                      uint32_t addr, uint8_t *out)
{
    if (s->mem == NULL || addr >= s->mem_size) {
        result->stop = MB_REF_STOP_ILLEGAL;
        result->stop_addr = addr;
        return false;
    }
    *out = s->mem[addr];
    return true;
}

static bool ref_write8(mb_ref_result *result, mb_ref_state *s, uint32_t addr,
                       uint8_t value)
{
    if (s->mem == NULL || addr >= s->mem_size) {
        result->stop = MB_REF_STOP_ILLEGAL;
        result->stop_addr = addr;
        return false;
    }
    s->mem[addr] = value;
    if (result->diff_count < MB_REF_MAX_DIFF) {
        result->diff[result->diff_count].addr = addr;
        result->diff[result->diff_count].value = value;
        result->diff_count++;
    } else {
        result->diff_overflow = true;
    }
    return true;
}

static bool ref_push8(mb_ref_result *result, mb_ref_state *s, uint8_t value)
{
    s->sp--;
    return ref_write8(result, s, (uint32_t)s->sp, value);
}

static bool ref_push16(mb_ref_result *result, mb_ref_state *s, uint16_t value)
{
    if (!ref_push8(result, s, (uint8_t)(value >> 8))) {
        return false;
    }
    return ref_push8(result, s, (uint8_t)(value & 0xFFu));
}

static bool ref_pop8(mb_ref_result *result, mb_ref_state *s, uint8_t *out)
{
    if (!ref_read8(result, s, (uint32_t)s->sp, out)) {
        return false;
    }
    s->sp++;
    return true;
}

static bool ref_pop16(mb_ref_result *result, mb_ref_state *s, uint16_t *out)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    if (!ref_pop8(result, s, &lo)) {
        return false;
    }
    if (!ref_pop8(result, s, &hi)) {
        return false;
    }
    *out = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    return true;
}

static bool ref_condition(const mb_ref_state *s, uint8_t op)
{
    switch (op) {
    case 0xE4u:
    case 0xECu:
        return (s->sc & REF_SC_FLAG_C) != 0u;
    case 0xE5u:
    case 0xEDu:
        return (s->sc & REF_SC_FLAG_C) == 0u;
    case 0xE6u:
    case 0xEEu:
        return (s->sc & REF_SC_FLAG_Z) != 0u;
    default:
        return (s->sc & REF_SC_FLAG_Z) == 0u;
    }
}

static void ref_branch_taken(mb_ref_state *s, uint16_t target)
{
    s->pc = target;
    s->cb = s->nb;
}

static void ref_branch_not_taken(mb_ref_state *s)
{
    s->nb = s->cb;
}

static void finish(mb_ref_result *result, mb_ref_state *s, uint16_t start,
                   uint16_t length, uint32_t cycles)
{
    s->pc = (uint16_t)(start + length);
    result->cycles = cycles;
    result->state = *s;
}

mb_ref_result mb_ref_step(mb_ref_state *state, const uint8_t *code, size_t len,
                          uint32_t *cycles_out)
{
    mb_ref_result result;
    mb_ref_state *s = state;
    uint8_t op = 0u;
    uint16_t start = 0u;

    memset(&result, 0, sizeof(result));
    result.stop = MB_REF_STOP_NONE;
    if (cycles_out != NULL) {
        *cycles_out = 0u;
    }
    if (s == NULL || code == NULL || len == 0u) {
        result.stop = MB_REF_STOP_ILLEGAL;
        return result;
    }

    start = s->pc;
    op = code[0];

    /* Register-direct 8-bit transfers: 40..5B with a 3-bit source. */
    if (op >= 0x40u && op <= 0x5Bu && (op & 0x07u) <= 3u) {
        uint8_t dst = (uint8_t)((op >> 3) & 0x03u);
        uint8_t src = (uint8_t)(op & 0x03u);

        write_reg8(s, dst, read_reg8(s, src));
        finish(&result, s, start, 1u, 1u);
        goto done;
    }

    /* 8-bit ALU on A: families 00..38, operand forms A, B or #nn. */
    if (op <= 0x3Au && (op & 0x07u) <= 2u) {
        uint8_t family = (uint8_t)(op & 0xF8u);
        uint8_t sel = (uint8_t)(op & 0x07u);
        uint8_t operand = 0u;
        uint16_t length = 1u;

        if (sel == 0u) {
            operand = s->a;
        } else if (sel == 1u) {
            operand = s->b;
        } else {
            if (len < 2u) {
                result.stop = MB_REF_STOP_ILLEGAL;
                goto done;
            }
            operand = code[1];
            length = 2u;
        }
        exec_alu(s, family, operand);
        finish(&result, s, start, length, 2u);
        goto done;
    }

    switch (op) {
    case 0xB0u:
    case 0xB1u:
    case 0xB2u:
    case 0xB3u:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        write_reg8(s, (uint8_t)(op - 0xB0u), code[1]);
        finish(&result, s, start, 2u, 2u);
        break;
    case 0x44u: {
        uint8_t value = 0u;

        if (len < 2u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        s->a = value;
        finish(&result, s, start, 2u, 3u);
        break;
    }
    case 0x78u:
        if (len < 2u ||
            !ref_write8(&result, s, ref_addr_br_ll(s, code[1]), s->a)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        finish(&result, s, start, 2u, 3u);
        break;
    case 0x45u: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_hl(s), &value)) {
            break;
        }
        s->a = value;
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x68u:
        if (!ref_write8(&result, s, ref_addr_hl(s), s->a)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x46u: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_ix(s), &value)) {
            break;
        }
        s->a = value;
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x60u:
        if (!ref_write8(&result, s, ref_addr_ix(s), s->a)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x47u: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_iy(s), &value)) {
            break;
        }
        s->a = value;
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x70u:
        if (!ref_write8(&result, s, ref_addr_iy(s), s->a)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xC4u:
    case 0xC5u:
    case 0xC6u:
    case 0xC7u: {
        uint16_t value = 0u;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        value = (uint16_t)((uint16_t)code[1] |
                           ((uint16_t)code[2] << 8));
        if (op == 0xC4u) {
            s->a = (uint8_t)(value & 0xFFu);
            s->b = (uint8_t)(value >> 8);
        } else if (op == 0xC5u) {
            s->l = (uint8_t)(value & 0xFFu);
            s->h = (uint8_t)(value >> 8);
        } else if (op == 0xC6u) {
            s->ix = value;
        } else {
            s->iy = value;
        }
        finish(&result, s, start, 3u, 3u);
        break;
    }
    case 0xB4u:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        s->br = code[1];
        finish(&result, s, start, 2u, 2u);
        break;
    case 0xA0u:
    case 0xA1u:
    case 0xA2u:
    case 0xA3u: {
        uint16_t value;

        if (op == 0xA0u) {
            value = (uint16_t)(((uint16_t)s->b << 8) | (uint16_t)s->a);
        } else if (op == 0xA1u) {
            value = (uint16_t)(((uint16_t)s->h << 8) | (uint16_t)s->l);
        } else if (op == 0xA2u) {
            value = s->ix;
        } else {
            value = s->iy;
        }
        if (!ref_push16(&result, s, value)) {
            break;
        }
        finish(&result, s, start, 1u, 4u);
        break;
    }
    case 0xA8u:
    case 0xA9u:
    case 0xAAu:
    case 0xABu: {
        uint16_t value = 0u;

        if (!ref_pop16(&result, s, &value)) {
            break;
        }
        if (op == 0xA8u) {
            s->a = (uint8_t)(value & 0xFFu);
            s->b = (uint8_t)(value >> 8);
        } else if (op == 0xA9u) {
            s->l = (uint8_t)(value & 0xFFu);
            s->h = (uint8_t)(value >> 8);
        } else if (op == 0xAAu) {
            s->ix = value;
        } else {
            s->iy = value;
        }
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0x80u:
    case 0x81u:
    case 0x82u:
    case 0x83u: {
        uint8_t code_reg = (uint8_t)(op & 0x03u);
        uint8_t value = (uint8_t)(read_reg8(s, code_reg) + 1u);

        write_reg8(s, code_reg, value);
        apply_z(s, value);
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x88u:
    case 0x89u:
    case 0x8Au:
    case 0x8Bu: {
        uint8_t code_reg = (uint8_t)(op & 0x03u);
        uint8_t value = (uint8_t)(read_reg8(s, code_reg) - 1u);

        write_reg8(s, code_reg, value);
        apply_z(s, value);
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0xFFu:
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xF1u: {
        uint8_t rr;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        ref_branch_taken(s, (uint16_t)(start + 1u + (uint16_t)(int8_t)rr));
        finish(&result, s, s->pc, 0u, 2u);
        break;
    }
    case 0xE4u:
    case 0xE5u:
    case 0xE6u:
    case 0xE7u: {
        uint8_t rr;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        if (ref_condition(s, op)) {
            ref_branch_taken(s, (uint16_t)(start + 1u + (uint16_t)(int8_t)rr));
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 2u);
        }
        finish(&result, s, s->pc, 0u, 2u);
        break;
    }
    case 0xF3u: {
        uint16_t disp;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        disp = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        ref_branch_taken(s, (uint16_t)(start + 2u + disp));
        finish(&result, s, s->pc, 0u, 3u);
        break;
    }
    case 0xECu:
    case 0xEDu:
    case 0xEEu:
    case 0xEFu: {
        uint16_t disp;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        disp = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        if (ref_condition(s, op)) {
            ref_branch_taken(s, (uint16_t)(start + 2u + disp));
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 3u);
        }
        finish(&result, s, s->pc, 0u, 3u);
        break;
    }
    case 0xF0u: {
        uint8_t rr;
        uint16_t ret;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        ret = (uint16_t)(start + 2u);
        if (!ref_push8(&result, s, s->cb) ||
            !ref_push16(&result, s, ret)) {
            break;
        }
        ref_branch_taken(s, (uint16_t)(start + 1u + (uint16_t)(int8_t)rr));
        finish(&result, s, s->pc, 0u, 5u);
        break;
    }
    case 0xF8u: {
        uint16_t ret = 0u;
        uint8_t cb = 0u;

        if (!ref_pop16(&result, s, &ret) || !ref_pop8(&result, s, &cb)) {
            break;
        }
        s->pc = ret;
        s->cb = cb;
        s->nb = cb;
        finish(&result, s, s->pc, 0u, 4u);
        break;
    }
    case 0xCEu: {
        uint8_t sub;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        sub = code[1];
        switch (sub) {
        case 0xC4u:
            s->nb = code[2];
            finish(&result, s, start, 3u, 4u);
            break;
        case 0xC5u:
            s->ep = code[2];
            finish(&result, s, start, 3u, 3u);
            break;
        case 0xC6u:
            s->xp = code[2];
            finish(&result, s, start, 3u, 3u);
            break;
        case 0xC7u:
            s->yp = code[2];
            finish(&result, s, start, 3u, 3u);
            break;
        case 0x40u: {
            uint8_t value = 0u;

            if (!ref_read8(&result, s, ref_addr_ix_dd(s, code[2]),
                           &value)) {
                break;
            }
            s->a = value;
            finish(&result, s, start, 3u, 4u);
            break;
        }
        case 0x41u: {
            uint8_t value = 0u;

            if (!ref_read8(&result, s, ref_addr_iy_dd(s, code[2]),
                           &value)) {
                break;
            }
            s->a = value;
            finish(&result, s, start, 3u, 4u);
            break;
        }
        case 0x44u:
            if (!ref_write8(&result, s, ref_addr_ix_dd(s, code[2]), s->a)) {
                break;
            }
            finish(&result, s, start, 3u, 4u);
            break;
        case 0x45u:
            if (!ref_write8(&result, s, ref_addr_iy_dd(s, code[2]), s->a)) {
                break;
            }
            finish(&result, s, start, 3u, 4u);
            break;
        default:
            result.stop = MB_REF_STOP_UNSUPPORTED;
            break;
        }
        break;
    }
    case 0xCFu: {
        uint8_t sub;

        if (len < 4u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        sub = code[1];
        if (sub == 0x6Eu) {
            s->sp = (uint16_t)((uint16_t)code[2] |
                               ((uint16_t)code[3] << 8));
            finish(&result, s, start, 4u, 4u);
        } else {
            result.stop = MB_REF_STOP_UNSUPPORTED;
        }
        break;
    }
    case 0xD8u:
    case 0xD9u:
    case 0xDAu: {
        uint8_t value = 0u;
        uint8_t result_byte;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        if (!ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            break;
        }
        if (op == 0xD8u) {
            result_byte = (uint8_t)(value & code[2]);
        } else if (op == 0xD9u) {
            result_byte = (uint8_t)(value | code[2]);
        } else {
            result_byte = (uint8_t)(value ^ code[2]);
        }
        if (!ref_write8(&result, s, ref_addr_br_ll(s, code[1]),
                        result_byte)) {
            break;
        }
        apply_zn(s, result_byte);
        finish(&result, s, start, 3u, 5u);
        break;
    }
    case 0xDDu:
        if (len < 3u ||
            !ref_write8(&result, s, ref_addr_br_ll(s, code[1]), code[2])) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        finish(&result, s, start, 3u, 4u);
        break;
    default:
        result.stop = MB_REF_STOP_UNSUPPORTED;
        break;
    }

done:
    result.state = *s;
    if (cycles_out != NULL) {
        *cycles_out = result.cycles;
    }
    return result;
}
