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
#define REF_SC_FLAG_D 0x10u
#define REF_SC_FLAG_U 0x20u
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

static uint16_t read_ba(const mb_ref_state *s)
{
    return (uint16_t)(((uint16_t)s->b << 8) | (uint16_t)s->a);
}

static void write_ba(mb_ref_state *s, uint16_t value)
{
    s->a = (uint8_t)(value & 0xFFu);
    s->b = (uint8_t)(value >> 8);
}

static uint16_t read_hl(const mb_ref_state *s)
{
    return (uint16_t)(((uint16_t)s->h << 8) | (uint16_t)s->l);
}

static void write_hl(mb_ref_state *s, uint16_t value)
{
    s->l = (uint8_t)(value & 0xFFu);
    s->h = (uint8_t)(value >> 8);
}

static uint16_t read_reg16(const mb_ref_state *s, uint8_t code)
{
    switch (code) {
    case 0u:
        return read_ba(s);
    case 1u:
        return read_hl(s);
    case 2u:
        return s->ix;
    default:
        return s->iy;
    }
}

static void write_reg16(mb_ref_state *s, uint8_t code, uint16_t value)
{
    switch (code) {
    case 0u:
        write_ba(s, value);
        break;
    case 1u:
        write_hl(s, value);
        break;
    case 2u:
        s->ix = value;
        break;
    default:
        s->iy = value;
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

static void apply_shift_flags(mb_ref_state *s, uint8_t flags,
                              uint8_t clear_mask)
{
    uint8_t sc = (uint8_t)(s->sc & (uint8_t)~(clear_mask | flags));

    s->sc = (uint8_t)(sc | flags);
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

static uint8_t add16_flags(uint16_t a, uint16_t b, uint8_t carry)
{
    uint32_t sum = (uint32_t)a + (uint32_t)b + (uint32_t)carry;
    uint16_t result = (uint16_t)sum;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= REF_SC_FLAG_Z;
    }
    if (sum > 0xFFFFu) {
        flags |= REF_SC_FLAG_C;
    }
    if ((result & 0x8000u) != 0u) {
        flags |= REF_SC_FLAG_N;
    }
    if (((a ^ result) & (b ^ result) & 0x8000u) != 0u) {
        flags |= REF_SC_FLAG_V;
    }
    return flags;
}

static uint8_t sub16_flags(uint16_t a, uint16_t b, uint8_t borrow)
{
    int32_t difference = (int32_t)a - (int32_t)b - (int32_t)borrow;
    uint16_t result = (uint16_t)difference;
    uint8_t flags = 0u;

    if (result == 0u) {
        flags |= REF_SC_FLAG_Z;
    }
    if (difference < 0) {
        flags |= REF_SC_FLAG_C;
    }
    if ((result & 0x8000u) != 0u) {
        flags |= REF_SC_FLAG_N;
    }
    if (((a ^ b) & (a ^ result) & 0x8000u) != 0u) {
        flags |= REF_SC_FLAG_V;
    }
    return flags;
}

static uint8_t alu8_add(mb_ref_state *s, uint8_t a, uint8_t b, uint8_t carry)
{
    uint8_t flags = 0u;
    uint8_t result;

    if ((s->sc & REF_SC_FLAG_U) != 0u) {
        unsigned a4 = (unsigned)(a & 0x0Fu);
        unsigned b4 = (unsigned)(b & 0x0Fu);
        unsigned sum = a4 + b4 + (unsigned)carry;
        unsigned raw = sum & 0x0Fu;

        result = (uint8_t)(sum % 10u);
        if (sum >= 10u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        /* The manual's U-mode examples leave N clear for digits 8/9;
         * the concrete instruction pages win over the prose bit-3 note. */
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        if ((((a4 ^ raw) & (b4 ^ raw)) & 0x08u) != 0u) {
            flags |= REF_SC_FLAG_V;
        }
    } else if ((s->sc & REF_SC_FLAG_D) != 0u) {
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
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        /* N and V follow the adjusted BCD result, per the manual's row. */
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        if (((a ^ result) & (b ^ result) & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_V;
        }
    } else {
        flags = add_flags(a, b, carry);
        result = (uint8_t)((unsigned)a + (unsigned)b + (unsigned)carry);
    }
    apply_arith_flags(s, flags);
    return result;
}

static uint8_t alu8_sub(mb_ref_state *s, uint8_t a, uint8_t b, uint8_t borrow)
{
    uint8_t flags = 0u;
    uint8_t result;

    if ((s->sc & REF_SC_FLAG_U) != 0u) {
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
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        /* The manual's U-mode examples leave N clear for digits 8/9;
         * the concrete instruction pages win over the prose bit-3 note. */
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        if ((((a4 ^ b4) & (a4 ^ (int)raw)) & 0x08) != 0) {
            flags |= REF_SC_FLAG_V;
        }
    } else if ((s->sc & REF_SC_FLAG_D) != 0u) {
        int difference = (int)a - (int)b - (int)borrow;

        if (((int)(a & 0x0Fu) - (int)(b & 0x0Fu) - (int)borrow) < 0) {
            difference -= 6;
        }
        if (difference < 0) {
            difference -= 0x60;
            flags |= REF_SC_FLAG_C;
        }
        result = (uint8_t)difference;
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        /* N and V follow the adjusted BCD result, per the manual's row. */
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        if (((a ^ b) & (a ^ result) & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_V;
        }
    } else {
        flags = sub_flags(a, b, borrow);
        result = (uint8_t)((int)a - (int)b - (int)borrow);
    }
    apply_arith_flags(s, flags);
    return result;
}

static uint8_t ref_alu_apply(mb_ref_state *s, uint8_t family, uint8_t dest,
                             uint8_t operand)
{
    uint8_t carry = (uint8_t)(((s->sc & REF_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint8_t result = dest;

    switch (family) {
    case 0x00u:
        result = alu8_add(s, dest, operand, 0u);
        break;
    case 0x08u:
        result = alu8_add(s, dest, operand, carry);
        break;
    case 0x10u:
        result = alu8_sub(s, dest, operand, 0u);
        break;
    case 0x18u:
        result = alu8_sub(s, dest, operand, carry);
        break;
    case 0x20u:
        result = (uint8_t)(dest & operand);
        apply_zn(s, result);
        break;
    case 0x28u:
        result = (uint8_t)(dest | operand);
        apply_zn(s, result);
        break;
    case 0x30u:
        apply_arith_flags(s, sub_flags(dest, operand, 0u));
        break;
    default:
        result = (uint8_t)(dest ^ operand);
        apply_zn(s, result);
        break;
    }
    return result;
}

static void exec_alu(mb_ref_state *s, uint8_t family, uint8_t operand)
{
    s->a = ref_alu_apply(s, family, s->a, operand);
}

typedef enum {
    REF_SHIFT_SLA = 0,
    REF_SHIFT_SLL,
    REF_SHIFT_SRA,
    REF_SHIFT_SRL,
    REF_SHIFT_RL,
    REF_SHIFT_RLC,
    REF_SHIFT_RR,
    REF_SHIFT_RRC
} ref_shift_kind;

static uint8_t exec_shift(mb_ref_state *s, ref_shift_kind kind, uint8_t value)
{
    uint8_t carry_in = (uint8_t)(((s->sc & REF_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint8_t flags = 0u;
    uint8_t result;

    switch (kind) {
    case REF_SHIFT_SLA:
        result = (uint8_t)(value << 1);
        if ((value & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        if (((value ^ result) & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_V;
        }
        apply_shift_flags(s, flags, (uint8_t)(REF_FLAG_MASK));
        break;
    case REF_SHIFT_SLL:
        result = (uint8_t)(value << 1);
        if ((value & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    case REF_SHIFT_SRA:
        result = (uint8_t)((value >> 1) | (value & 0x80u));
        if ((value & 0x01u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        /* The table lists N,C,Z for SRA: V is unaffected, not cleared. */
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    case REF_SHIFT_SRL:
        result = (uint8_t)(value >> 1);
        if ((value & 0x01u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        /* The table lists C,Z for SRL: N is unaffected, not cleared. */
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C));
        break;
    case REF_SHIFT_RL:
        result = (uint8_t)((value << 1) | carry_in);
        if ((value & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    case REF_SHIFT_RLC: {
        uint8_t carry_out = (uint8_t)(((value & 0x80u) != 0u) ? 1u : 0u);

        result = (uint8_t)((value << 1) | carry_out);
        if (carry_out != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    }
    case REF_SHIFT_RR:
        result = (uint8_t)((value >> 1) | (uint8_t)(carry_in << 7));
        if ((value & 0x01u) != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    default: /* REF_SHIFT_RRC */
    {
        uint8_t carry_out = (uint8_t)(((value & 0x01u) != 0u) ? 1u : 0u);

        result = (uint8_t)((value >> 1) | (uint8_t)(carry_out << 7));
        if (carry_out != 0u) {
            flags |= REF_SC_FLAG_C;
        }
        if (result == 0u) {
            flags |= REF_SC_FLAG_Z;
        }
        if ((result & 0x80u) != 0u) {
            flags |= REF_SC_FLAG_N;
        }
        apply_shift_flags(s, flags,
                          (uint8_t)(REF_SC_FLAG_Z | REF_SC_FLAG_C |
                                    REF_SC_FLAG_N));
        break;
    }
    }
    return result;
}

static uint8_t exec_neg(mb_ref_state *s, uint8_t value)
{
    return alu8_sub(s, 0u, value, 0u);
}

static void exec_mlt(mb_ref_state *s)
{
    uint16_t product = (uint16_t)((uint16_t)s->l * (uint16_t)s->a);
    uint8_t flags = 0u;

    write_hl(s, product);
    if (product == 0u) {
        flags |= REF_SC_FLAG_Z;
    }
    if ((product & 0x8000u) != 0u) {
        flags |= REF_SC_FLAG_N;
    }
    apply_arith_flags(s, flags);
}

static bool ref_condition(const mb_ref_state *s, uint8_t cc)
{
    switch (cc & 0x03u) {
    case 0u:
        return (s->sc & REF_SC_FLAG_C) != 0u;
    case 1u:
        return (s->sc & REF_SC_FLAG_C) == 0u;
    case 2u:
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

static uint32_t ref_addr_br_ll(const mb_ref_state *s, uint8_t ll)
{
    return ((uint32_t)s->ep << 16) | ((uint32_t)s->br << 8) | (uint32_t)ll;
}

static uint32_t ref_addr_hl(const mb_ref_state *s)
{
    return ((uint32_t)s->ep << 16) | ((uint32_t)s->h << 8) | (uint32_t)s->l;
}

static uint32_t ref_addr_hhll(const mb_ref_state *s, uint16_t hhll)
{
    return ((uint32_t)s->ep << 16) | (uint32_t)hhll;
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

static uint32_t ref_addr_ix_l(const mb_ref_state *s)
{
    return ((uint32_t)s->xp << 16) | (uint32_t)(uint16_t)(s->ix + s->l);
}

static uint32_t ref_addr_iy_l(const mb_ref_state *s)
{
    return ((uint32_t)s->yp << 16) | (uint32_t)(uint16_t)(s->iy + s->l);
}

/* MB_STACK_PAGE is zero in the declared profile, so the stack page is zero. */
static uint32_t ref_addr_sp_dd(const mb_ref_state *s, uint8_t dd)
{
    return (uint32_t)(uint16_t)(s->sp + (uint16_t)(int8_t)dd);
}

static bool ref_condition_ext(const mb_ref_state *s, uint8_t cc)
{
    bool n = (s->sc & REF_SC_FLAG_N) != 0u;
    bool v = (s->sc & REF_SC_FLAG_V) != 0u;
    bool z = (s->sc & REF_SC_FLAG_Z) != 0u;
    bool nv = (n != v);

    switch (cc & 0x0Fu) {
    case 0x0u:
        return nv;
    case 0x1u:
        return z || nv;
    case 0x2u:
        return !z && !nv;
    case 0x3u:
        return !nv;
    case 0x4u:
        return v;
    case 0x5u:
        return !v;
    case 0x6u:
        return !n;
    case 0x7u:
        return n;
    default: {
        bool set = ((s->cc >> (cc & 0x03u)) & 1u) != 0u;

        return (cc < 0x0Cu) ? set : !set;
    }
    }
}

static void ref_exec_alu16(mb_ref_state *s, uint8_t kind, uint8_t dest_code,
                           uint16_t operand)
{
    uint16_t dest = (dest_code == 4u) ? s->sp : read_reg16(s, dest_code);
    uint8_t carry = (uint8_t)(((s->sc & REF_SC_FLAG_C) != 0u) ? 1u : 0u);
    uint16_t result;

    switch (kind) {
    case 0u:
        apply_arith_flags(s, add16_flags(dest, operand, 0u));
        result = (uint16_t)(dest + operand);
        break;
    case 1u:
        apply_arith_flags(s, add16_flags(dest, operand, carry));
        result = (uint16_t)(dest + operand + carry);
        break;
    case 2u:
        apply_arith_flags(s, sub16_flags(dest, operand, 0u));
        result = (uint16_t)(dest - operand);
        break;
    case 3u:
        apply_arith_flags(s, sub16_flags(dest, operand, carry));
        result = (uint16_t)(dest - operand - carry);
        break;
    default:
        apply_arith_flags(s, sub16_flags(dest, operand, 0u));
        return;
    }
    if (dest_code == 4u) {
        s->sp = result;
    } else {
        write_reg16(s, dest_code, result);
    }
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

static bool ref_read16(mb_ref_result *result, const mb_ref_state *s,
                       uint32_t addr, uint16_t *out)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    if (!ref_read8(result, s, addr, &lo)) {
        return false;
    }
    if (!ref_read8(result, s, addr + 1u, &hi)) {
        return false;
    }
    *out = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    return true;
}

static bool ref_write16(mb_ref_result *result, mb_ref_state *s, uint32_t addr,
                        uint16_t value)
{
    if (!ref_write8(result, s, addr, (uint8_t)(value & 0xFFu))) {
        return false;
    }
    return ref_write8(result, s, addr + 1u, (uint8_t)(value >> 8));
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

static void finish(mb_ref_result *result, mb_ref_state *s, uint16_t start,
                   uint16_t length, uint32_t cycles)
{
    s->pc = (uint16_t)(start + length);
    result->cycles = cycles;
    result->state = *s;
}

/* CE subtable, independent of the decoder. */
static void ref_exec_ce(mb_ref_result *result, mb_ref_state *s,
                        const uint8_t *code, size_t len, uint16_t start)
{
    uint8_t sub = code[1];

    if (sub <= 0x3Fu) {
        uint8_t family = (uint8_t)(sub & 0xF8u);
        uint8_t form = (uint8_t)(sub & 0x07u);
        uint8_t dest = 0u;
        uint8_t operand = 0u;
        uint32_t addr;

        if (form <= 1u) {
            if (len < 3u) {
                result->stop = MB_REF_STOP_ILLEGAL;
                return;
            }
            addr = (form == 0u) ? ref_addr_ix_dd(s, code[2])
                                : ref_addr_iy_dd(s, code[2]);
            if (!ref_read8(result, s, addr, &operand)) {
                return;
            }
            s->a = ref_alu_apply(s, family, s->a, operand);
            finish(result, s, start, 3u, 4u);
        } else if (form <= 3u) {
            addr = (form == 2u) ? ref_addr_ix_l(s) : ref_addr_iy_l(s);
            if (!ref_read8(result, s, addr, &operand)) {
                return;
            }
            s->a = ref_alu_apply(s, family, s->a, operand);
            finish(result, s, start, 2u, 4u);
        } else {
            uint8_t result_byte;

            addr = ref_addr_hl(s);
            if (form == 5u) {
                if (len < 3u) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                    return;
                }
                operand = code[2];
            } else if (form >= 6u) {
                uint32_t src = (form == 6u) ? ref_addr_ix(s) : ref_addr_iy(s);

                if (!ref_read8(result, s, src, &operand)) {
                    return;
                }
            } else {
                operand = s->a;
            }
            if (!ref_read8(result, s, addr, &dest)) {
                return;
            }
            result_byte = ref_alu_apply(s, family, dest, operand);
            if (family != 0x30u &&
                !ref_write8(result, s, addr, result_byte)) {
                return;
            }
            {
                uint16_t length = (form == 5u) ? 3u : 2u;
                uint32_t cycles;

                if (family == 0x30u) {
                    cycles = (form == 4u) ? 3u : 4u;
                } else {
                    cycles = (form >= 5u) ? 5u : 4u;
                }
                finish(result, s, start, length, cycles);
            }
        }
        return;
    }

    if (sub >= 0x40u && sub <= 0x5Fu) {
        uint8_t reg = (uint8_t)((sub >> 3) & 0x03u);
        uint8_t mode = (uint8_t)(sub & 0x03u);
        bool store = (sub & 0x04u) != 0u;
        uint8_t value = 0u;
        uint32_t addr;
        uint16_t length = 2u;

        if (mode <= 1u) {
            if (len < 3u) {
                result->stop = MB_REF_STOP_ILLEGAL;
                return;
            }
            addr = (mode == 0u) ? ref_addr_ix_dd(s, code[2])
                                : ref_addr_iy_dd(s, code[2]);
            length = 3u;
        } else {
            addr = (mode == 2u) ? ref_addr_ix_l(s) : ref_addr_iy_l(s);
        }
        if (store) {
            if (!ref_write8(result, s, addr, read_reg8(s, reg))) {
                return;
            }
        } else {
            if (!ref_read8(result, s, addr, &value)) {
                return;
            }
            write_reg8(s, reg, value);
        }
        finish(result, s, start, length, 4u);
        return;
    }

    if ((sub >= 0x60u && sub <= 0x63u) ||
        (sub >= 0x68u && sub <= 0x6Bu) ||
        (sub >= 0x78u && sub <= 0x7Bu)) {
        uint8_t mode = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;
        uint32_t dst;
        uint32_t src;
        uint16_t length = 2u;

        if (sub < 0x68u) {
            dst = ref_addr_hl(s);
        } else if (sub < 0x78u) {
            dst = ref_addr_ix(s);
        } else {
            dst = ref_addr_iy(s);
        }
        if (mode <= 1u) {
            if (len < 3u) {
                result->stop = MB_REF_STOP_ILLEGAL;
                return;
            }
            src = (mode == 0u) ? ref_addr_ix_dd(s, code[2])
                               : ref_addr_iy_dd(s, code[2]);
            length = 3u;
        } else {
            src = (mode == 2u) ? ref_addr_ix_l(s) : ref_addr_iy_l(s);
        }
        if (!ref_read8(result, s, src, &value)) {
            return;
        }
        if (!ref_write8(result, s, dst, value)) {
            return;
        }
        finish(result, s, start, length, 5u);
        return;
    }

    if (sub >= 0x80u && sub <= 0x9Fu) {
        ref_shift_kind kind = (ref_shift_kind)((sub - 0x80u) >> 2);
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (form == 0u) {
            s->a = exec_shift(s, kind, s->a);
            finish(result, s, start, 2u, 3u);
        } else if (form == 1u) {
            s->b = exec_shift(s, kind, s->b);
            finish(result, s, start, 2u, 3u);
        } else if (form == 2u) {
            if (len < 3u ||
                !ref_read8(result, s, ref_addr_br_ll(s, code[2]), &value)) {
                if (result->stop == MB_REF_STOP_NONE) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                }
                return;
            }
            value = exec_shift(s, kind, value);
            if (!ref_write8(result, s, ref_addr_br_ll(s, code[2]), value)) {
                return;
            }
            finish(result, s, start, 3u, 5u);
        } else {
            if (!ref_read8(result, s, ref_addr_hl(s), &value)) {
                return;
            }
            value = exec_shift(s, kind, value);
            if (!ref_write8(result, s, ref_addr_hl(s), value)) {
                return;
            }
            finish(result, s, start, 2u, 4u);
        }
        return;
    }

    if (sub >= 0xA0u && sub <= 0xA3u) {
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (form == 0u) {
            s->a = (uint8_t)~s->a;
            apply_zn(s, s->a);
            finish(result, s, start, 2u, 3u);
        } else if (form == 1u) {
            s->b = (uint8_t)~s->b;
            apply_zn(s, s->b);
            finish(result, s, start, 2u, 3u);
        } else if (form == 2u) {
            if (len < 3u ||
                !ref_read8(result, s, ref_addr_br_ll(s, code[2]), &value)) {
                if (result->stop == MB_REF_STOP_NONE) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                }
                return;
            }
            value = (uint8_t)~value;
            if (!ref_write8(result, s, ref_addr_br_ll(s, code[2]), value)) {
                return;
            }
            apply_zn(s, value);
            finish(result, s, start, 3u, 5u);
        } else {
            if (!ref_read8(result, s, ref_addr_hl(s), &value)) {
                return;
            }
            value = (uint8_t)~value;
            if (!ref_write8(result, s, ref_addr_hl(s), value)) {
                return;
            }
            apply_zn(s, value);
            finish(result, s, start, 2u, 4u);
        }
        return;
    }

    if (sub >= 0xA4u && sub <= 0xA7u) {
        uint8_t form = (uint8_t)(sub & 0x03u);
        uint8_t value = 0u;

        if (form == 0u) {
            s->a = exec_neg(s, s->a);
            finish(result, s, start, 2u, 3u);
        } else if (form == 1u) {
            s->b = exec_neg(s, s->b);
            finish(result, s, start, 2u, 3u);
        } else if (form == 2u) {
            if (len < 3u ||
                !ref_read8(result, s, ref_addr_br_ll(s, code[2]), &value)) {
                if (result->stop == MB_REF_STOP_NONE) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                }
                return;
            }
            value = exec_neg(s, value);
            if (!ref_write8(result, s, ref_addr_br_ll(s, code[2]), value)) {
                return;
            }
            finish(result, s, start, 3u, 5u);
        } else {
            if (!ref_read8(result, s, ref_addr_hl(s), &value)) {
                return;
            }
            value = exec_neg(s, value);
            if (!ref_write8(result, s, ref_addr_hl(s), value)) {
                return;
            }
            finish(result, s, start, 2u, 4u);
        }
        return;
    }

    if (sub == 0xA8u) {
        s->b = (uint8_t)(((s->a & 0x80u) != 0u) ? 0xFFu : 0x00u);
        finish(result, s, start, 2u, 3u);
        return;
    }
    if (sub == 0xAEu || sub == 0xAFu) {
        /* HALT/SLP: the standby transition is outside the CPU register model. */
        finish(result, s, start, 2u, 3u);
        return;
    }

    if ((sub >= 0xB0u && sub <= 0xB2u) || (sub >= 0xB4u && sub <= 0xB6u) ||
        (sub >= 0xB8u && sub <= 0xBAu) || (sub >= 0xBCu && sub <= 0xBFu)) {
        uint8_t imm;

        if (len < 3u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        imm = code[2];
        if (sub <= 0xB2u) {
            uint8_t reg = (uint8_t)(sub - 0xB0u + 1u);
            uint8_t value = (uint8_t)(read_reg8(s, reg) & imm);

            write_reg8(s, reg, value);
            apply_zn(s, value);
        } else if (sub <= 0xB6u) {
            uint8_t reg = (uint8_t)(sub - 0xB4u + 1u);
            uint8_t value = (uint8_t)(read_reg8(s, reg) | imm);

            write_reg8(s, reg, value);
            apply_zn(s, value);
        } else if (sub <= 0xBAu) {
            uint8_t reg = (uint8_t)(sub - 0xB8u + 1u);
            uint8_t value = (uint8_t)(read_reg8(s, reg) ^ imm);

            write_reg8(s, reg, value);
            apply_zn(s, value);
        } else if (sub <= 0xBEu) {
            uint8_t reg = (uint8_t)(sub - 0xBCu + 1u);

            apply_arith_flags(s, sub_flags(read_reg8(s, reg), imm, 0u));
        } else {
            apply_arith_flags(s, sub_flags(s->br, imm, 0u));
        }
        finish(result, s, start, 3u, 3u);
        return;
    }

    if (sub >= 0xC0u && sub <= 0xCFu) {
        switch (sub) {
        case 0xC0u:
            s->a = s->br;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xC1u:
            s->a = s->sc;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xC2u:
            s->br = s->a;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xC3u:
            s->sc = s->a;
            finish(result, s, start, 2u, 3u);
            break;
        case 0xC4u:
        case 0xC5u:
        case 0xC6u:
        case 0xC7u:
            if (len < 3u) {
                result->stop = MB_REF_STOP_ILLEGAL;
                break;
            }
            if (sub == 0xC4u) {
                s->nb = code[2];
            } else if (sub == 0xC5u) {
                s->ep = code[2];
            } else if (sub == 0xC6u) {
                s->xp = code[2];
            } else {
                s->yp = code[2];
            }
            finish(result, s, start, 3u, sub == 0xC4u ? 4u : 3u);
            break;
        case 0xC8u:
            s->a = s->nb;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xC9u:
            s->a = s->ep;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xCAu:
            s->a = s->xp;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xCBu:
            s->a = s->yp;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xCCu:
            s->nb = s->a;
            finish(result, s, start, 2u, 3u);
            break;
        case 0xCDu:
            s->ep = s->a;
            finish(result, s, start, 2u, 2u);
            break;
        case 0xCEu:
            s->xp = s->a;
            finish(result, s, start, 2u, 2u);
            break;
        default:
            s->yp = s->a;
            finish(result, s, start, 2u, 2u);
            break;
        }
        return;
    }

    if (sub >= 0xD0u && sub <= 0xD7u) {
        uint32_t addr = ref_addr_hhll(s, (uint16_t)((uint16_t)code[2] |
                                                   ((uint16_t)code[3] << 8)));

        if (sub <= 0xD3u) {
            uint8_t value = 0u;

            if (len < 4u || !ref_read8(result, s, addr, &value)) {
                if (result->stop == MB_REF_STOP_NONE) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                }
                return;
            }
            write_reg8(s, (uint8_t)(sub - 0xD0u), value);
        } else {
            if (len < 4u ||
                !ref_write8(result, s, addr,
                            read_reg8(s, (uint8_t)(sub - 0xD4u)))) {
                if (result->stop == MB_REF_STOP_NONE) {
                    result->stop = MB_REF_STOP_ILLEGAL;
                }
                return;
            }
        }
        finish(result, s, start, 4u, 5u);
        return;
    }

    if (sub == 0xD8u) {
        exec_mlt(s);
        finish(result, s, start, 2u, 12u);
        return;
    }
    if (sub == 0xD9u) {
        uint16_t dividend = read_hl(s);
        uint32_t quotient;
        uint8_t remainder;
        uint8_t flags = 0u;

        if (s->a == 0u) {
            result->stop = MB_REF_STOP_UNSUPPORTED;
            return;
        }
        quotient = (uint32_t)dividend / (uint32_t)s->a;
        remainder = (uint8_t)((uint32_t)dividend % (uint32_t)s->a);
        if (quotient > 0xFFu) {
            flags |= REF_SC_FLAG_V;
            if ((quotient & 0x80u) != 0u) {
                flags |= REF_SC_FLAG_N;
            }
        } else {
            write_hl(s, (uint16_t)(((uint16_t)remainder << 8) |
                                   (uint16_t)quotient));
            if (quotient == 0u) {
                flags |= REF_SC_FLAG_Z;
            }
            if ((quotient & 0x80u) != 0u) {
                flags |= REF_SC_FLAG_N;
            }
        }
        apply_arith_flags(s, flags);
        finish(result, s, start, 2u, 13u);
        return;
    }

    if (sub >= 0xE0u && sub <= 0xEFu) {
        uint8_t rr;
        bool taken;

        if (len < 3u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        rr = code[2];
        taken = ref_condition_ext(s, (uint8_t)(sub & 0x0Fu));
        if (taken) {
            ref_branch_taken(s,
                             (uint16_t)(start + 2u + (uint16_t)(int8_t)rr));
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 3u);
        }
        finish(result, s, s->pc, 0u, 3u);
        return;
    }

    if (sub >= 0xF0u && sub <= 0xFFu) {
        uint8_t rr;
        bool taken;

        if (len < 3u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        rr = code[2];
        taken = ref_condition_ext(s, (uint8_t)(sub & 0x0Fu));
        if (taken) {
            uint16_t ret = (uint16_t)(start + 3u);

            if (!ref_push8(result, s, s->cb) ||
                !ref_push16(result, s, ret)) {
                return;
            }
            ref_branch_taken(s,
                             (uint16_t)(start + 2u + (uint16_t)(int8_t)rr));
            finish(result, s, s->pc, 0u, 6u);
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 3u);
            finish(result, s, s->pc, 0u, 3u);
        }
        return;
    }

    result->stop = MB_REF_STOP_UNSUPPORTED;
}

/* CF subtable, independent of the decoder. */
static void ref_exec_cf(mb_ref_result *result, mb_ref_state *s,
                        const uint8_t *code, size_t len, uint16_t start)
{
    uint8_t sub = code[1];

    if (sub <= 0x0Fu) {
        uint8_t kind = (uint8_t)((sub >> 2) & 0x03u);

        ref_exec_alu16(s, kind, 0u, read_reg16(s, (uint8_t)(sub & 0x03u)));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x18u && sub <= 0x1Bu) {
        ref_exec_alu16(s, 4u, 0u, read_reg16(s, (uint8_t)(sub & 0x03u)));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x20u && sub <= 0x2Fu) {
        uint8_t kind = (uint8_t)((sub >> 2) & 0x03u);

        ref_exec_alu16(s, kind, 1u, read_reg16(s, (uint8_t)(sub & 0x03u)));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x38u && sub <= 0x3Bu) {
        ref_exec_alu16(s, 4u, 1u, read_reg16(s, (uint8_t)(sub & 0x03u)));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x40u && sub <= 0x45u) {
        uint8_t dest = (sub <= 0x41u) ? 2u : (sub <= 0x43u ? 3u : 4u);
        uint8_t src = (uint8_t)((sub & 0x01u) ? 1u : 0u);

        ref_exec_alu16(s, 0u, dest, read_reg16(s, src));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x48u && sub <= 0x4Du) {
        uint8_t dest = (sub <= 0x49u) ? 2u : (sub <= 0x4Bu ? 3u : 4u);
        uint8_t src = (uint8_t)((sub & 0x01u) ? 1u : 0u);

        ref_exec_alu16(s, 2u, dest, read_reg16(s, src));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub == 0x5Cu || sub == 0x5Du) {
        ref_exec_alu16(s, 4u, 4u,
                       read_reg16(s, (uint8_t)((sub & 0x01u) ? 1u : 0u)));
        finish(result, s, start, 2u, 4u);
        return;
    }
    if (sub >= 0x60u && sub <= 0x63u) {
        uint8_t kind = (sub <= 0x61u) ? 1u : 3u;
        uint8_t dest = (uint8_t)((sub & 0x01u) ? 1u : 0u);
        uint16_t operand;

        if (len < 4u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        operand = (uint16_t)((uint16_t)code[2] |
                             ((uint16_t)code[3] << 8));
        ref_exec_alu16(s, kind, dest, operand);
        finish(result, s, start, 4u, 4u);
        return;
    }
    if (sub == 0x68u || sub == 0x6Au || sub == 0x6Cu || sub == 0x6Eu) {
        uint16_t operand;

        if (len < 4u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        operand = (uint16_t)((uint16_t)code[2] |
                             ((uint16_t)code[3] << 8));
        if (sub == 0x68u) {
            ref_exec_alu16(s, 0u, 4u, operand);
        } else if (sub == 0x6Au) {
            ref_exec_alu16(s, 2u, 4u, operand);
        } else if (sub == 0x6Cu) {
            ref_exec_alu16(s, 4u, 4u, operand);
        } else {
            s->sp = operand;
        }
        finish(result, s, start, 4u, 4u);
        return;
    }
    if (sub >= 0x70u && sub <= 0x77u) {
        uint8_t code_reg = (uint8_t)(sub & 0x03u);
        bool store = sub >= 0x74u;
        uint32_t addr;
        uint16_t value = 0u;

        if (len < 3u) {
            result->stop = MB_REF_STOP_ILLEGAL;
            return;
        }
        addr = ref_addr_sp_dd(s, code[2]);
        if (store) {
            if (!ref_write16(result, s, addr, read_reg16(s, code_reg))) {
                return;
            }
        } else {
            if (!ref_read16(result, s, addr, &value)) {
                return;
            }
            write_reg16(s, code_reg, value);
        }
        finish(result, s, start, 3u, 6u);
        return;
    }
    if (sub == 0x78u) {
        uint16_t value = 0u;

        if (len < 4u ||
            !ref_read16(result, s,
                        ref_addr_hhll(s, (uint16_t)((uint16_t)code[2] |
                                                    ((uint16_t)code[3] << 8))),
                        &value)) {
            if (result->stop == MB_REF_STOP_NONE) {
                result->stop = MB_REF_STOP_ILLEGAL;
            }
            return;
        }
        s->sp = value;
        finish(result, s, start, 4u, 6u);
        return;
    }
    if (sub == 0x7Cu) {
        if (len < 4u ||
            !ref_write16(result, s,
                         ref_addr_hhll(s, (uint16_t)((uint16_t)code[2] |
                                                     ((uint16_t)code[3] << 8))),
                         s->sp)) {
            if (result->stop == MB_REF_STOP_NONE) {
                result->stop = MB_REF_STOP_ILLEGAL;
            }
            return;
        }
        finish(result, s, start, 4u, 6u);
        return;
    }

    if ((sub >= 0xB0u && sub <= 0xB9u) ||
        (sub >= 0xBCu && sub <= 0xBDu)) {
        switch (sub) {
        case 0xB0u:
        case 0xB1u:
        case 0xB2u:
        case 0xB3u:
            if (!ref_push8(result, s,
                           read_reg8(s, (uint8_t)(sub - 0xB0u)))) {
                return;
            }
            finish(result, s, start, 2u, 3u);
            break;
        case 0xB4u:
        case 0xB5u:
        case 0xB6u:
        case 0xB7u: {
            uint8_t value = 0u;

            if (!ref_pop8(result, s, &value)) {
                return;
            }
            write_reg8(s, (uint8_t)(sub - 0xB4u), value);
            finish(result, s, start, 2u, 3u);
            break;
        }
        case 0xB8u:
        case 0xB9u:
            if (!ref_push16(result, s, read_ba(s)) ||
                !ref_push16(result, s, read_hl(s)) ||
                !ref_push16(result, s, s->ix) ||
                !ref_push16(result, s, s->iy) ||
                !ref_push8(result, s, s->br)) {
                return;
            }
            if (sub == 0xB9u) {
                if (!ref_push8(result, s, s->ep) ||
                    !ref_push16(result, s,
                                (uint16_t)(((uint16_t)s->xp << 8) |
                                           (uint16_t)s->yp))) {
                    return;
                }
            }
            finish(result, s, start, 2u, sub == 0xB9u ? 15u : 12u);
            break;
        default: /* 0xBC POP ALL, 0xBD POP ALE */
            if (sub == 0xBDu) {
                uint16_t ip = 0u;

                if (!ref_pop16(result, s, &ip)) {
                    return;
                }
                s->yp = (uint8_t)(ip & 0xFFu);
                s->xp = (uint8_t)(ip >> 8);
                if (!ref_pop8(result, s, &s->ep)) {
                    return;
                }
            }
            if (!ref_pop8(result, s, &s->br)) {
                return;
            }
            {
                uint16_t value = 0u;

                if (!ref_pop16(result, s, &value)) {
                    return;
                }
                s->iy = value;
                if (!ref_pop16(result, s, &value)) {
                    return;
                }
                s->ix = value;
                if (!ref_pop16(result, s, &value)) {
                    return;
                }
                write_hl(s, value);
                if (!ref_pop16(result, s, &value)) {
                    return;
                }
                write_ba(s, value);
            }
            finish(result, s, start, 2u, sub == 0xBDu ? 14u : 11u);
            break;
        }
        return;
    }

    if ((sub >= 0xC0u && sub <= 0xC7u) || (sub >= 0xD0u && sub <= 0xDFu)) {
        uint8_t code_reg = (uint8_t)(sub & 0x03u);
        bool store = (sub & 0x04u) != 0u;
        uint32_t addr;
        uint16_t value = 0u;

        if (sub <= 0xC7u) {
            addr = ref_addr_hl(s);
        } else if (sub <= 0xD7u) {
            addr = ref_addr_ix(s);
        } else {
            addr = ref_addr_iy(s);
        }
        if (store) {
            if (!ref_write16(result, s, addr, read_reg16(s, code_reg))) {
                return;
            }
        } else {
            if (!ref_read16(result, s, addr, &value)) {
                return;
            }
            write_reg16(s, code_reg, value);
        }
        finish(result, s, start, 2u, 5u);
        return;
    }

    if (sub >= 0xE0u && sub <= 0xEFu) {
        uint8_t dest = (uint8_t)((sub >> 2) & 0x03u);
        uint8_t src = (uint8_t)(sub & 0x03u);

        write_reg16(s, dest, read_reg16(s, src));
        finish(result, s, start, 2u, 2u);
        return;
    }
    if (sub >= 0xF0u && sub <= 0xF3u) {
        s->sp = read_reg16(s, (uint8_t)(sub & 0x03u));
        finish(result, s, start, 2u, 2u);
        return;
    }
    if (sub == 0xF4u || sub == 0xF5u || sub == 0xF8u || sub == 0xF9u ||
        sub == 0xFAu || sub == 0xFEu) {
        if (sub == 0xF4u) {
            write_hl(s, s->sp);
        } else if (sub == 0xF5u) {
            write_hl(s, (uint16_t)(start + 2u));
        } else if (sub == 0xF8u) {
            write_ba(s, s->sp);
        } else if (sub == 0xF9u) {
            write_ba(s, (uint16_t)(start + 2u));
        } else if (sub == 0xFAu) {
            s->ix = s->sp;
        } else {
            s->iy = s->sp;
        }
        finish(result, s, start, 2u, 2u);
        return;
    }

    result->stop = MB_REF_STOP_UNSUPPORTED;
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

    if (op <= 0x3Fu) {
        uint8_t family = (uint8_t)(op & 0xF8u);
        uint8_t sel = (uint8_t)(op & 0x07u);
        uint8_t operand = 0u;
        uint16_t length = 1u;

        switch (sel) {
        case 0u:
            operand = s->a;
            break;
        case 1u:
            operand = s->b;
            break;
        case 2u:
            if (len < 2u) {
                result.stop = MB_REF_STOP_ILLEGAL;
                goto done;
            }
            operand = code[1];
            length = 2u;
            break;
        case 3u:
            if (!ref_read8(&result, s, ref_addr_hl(s), &operand)) {
                goto done;
            }
            break;
        case 4u:
            if (len < 2u ||
                !ref_read8(&result, s, ref_addr_br_ll(s, code[1]),
                           &operand)) {
                if (result.stop == MB_REF_STOP_NONE) {
                    result.stop = MB_REF_STOP_ILLEGAL;
                }
                goto done;
            }
            length = 2u;
            break;
        case 5u: {
            uint16_t hhll;

            if (len < 3u) {
                result.stop = MB_REF_STOP_ILLEGAL;
                goto done;
            }
            hhll = (uint16_t)((uint16_t)code[1] |
                              ((uint16_t)code[2] << 8));
            if (!ref_read8(&result, s, ref_addr_hhll(s, hhll), &operand)) {
                goto done;
            }
            length = 3u;
            break;
        }
        case 6u:
            if (!ref_read8(&result, s, ref_addr_ix(s), &operand)) {
                goto done;
            }
            break;
        default:
            if (!ref_read8(&result, s, ref_addr_iy(s), &operand)) {
                goto done;
            }
            break;
        }
        exec_alu(s, family, operand);
        finish(&result, s, start, length,
               sel == 4u ? 3u : (sel == 5u ? 4u : 2u));
        goto done;
    }

    if (op >= 0x40u && op <= 0x7Fu) {
        uint8_t src_sel = (uint8_t)(op & 0x07u);
        uint8_t dst_sel = (uint8_t)((op >> 3) & 0x03u);
        bool dst_mem = op >= 0x60u;
        bool src_mem = src_sel >= 4u;
        uint8_t ll = 0u;
        uint8_t value = 0u;
        uint16_t length = 1u;
        uint32_t cycles;

        if ((src_mem && src_sel == 4u) || (dst_mem && dst_sel == 3u)) {
            if (len < 2u) {
                result.stop = MB_REF_STOP_ILLEGAL;
                goto done;
            }
            ll = code[1];
            length = 2u;
        }
        if (src_mem) {
            uint32_t addr = 0u;

            switch (src_sel) {
            case 4u:
                addr = ref_addr_br_ll(s, ll);
                break;
            case 5u:
                addr = ref_addr_hl(s);
                break;
            case 6u:
                addr = ref_addr_ix(s);
                break;
            default:
                addr = ref_addr_iy(s);
                break;
            }
            if (!ref_read8(&result, s, addr, &value)) {
                goto done;
            }
        } else {
            value = read_reg8(s, src_sel);
        }
        if (!dst_mem) {
            write_reg8(s, dst_sel, value);
        } else {
            uint32_t addr = 0u;

            switch (dst_sel) {
            case 0u:
                addr = ref_addr_ix(s);
                break;
            case 1u:
                addr = ref_addr_hl(s);
                break;
            case 2u:
                addr = ref_addr_iy(s);
                break;
            default:
                addr = ref_addr_br_ll(s, ll);
                break;
            }
            if (!ref_write8(&result, s, addr, value)) {
                goto done;
            }
        }
        if (!dst_mem) {
            cycles = (src_sel == 4u) ? 3u
                                     : (src_sel >= 5u ? 2u : 1u);
        } else if (src_sel <= 3u) {
            cycles = (dst_sel == 3u) ? 3u : 2u;
        } else {
            cycles = (src_sel == 4u || dst_sel == 3u) ? 4u : 3u;
        }
        finish(&result, s, start, length, cycles);
        goto done;
    }

    switch (op) {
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
    case 0x84u:
        s->br = (uint8_t)(s->br + 1u);
        apply_z(s, s->br);
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x85u: {
        uint8_t value = 0u;

        if (len < 2u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        value = (uint8_t)(value + 1u);
        if (!ref_write8(&result, s, ref_addr_br_ll(s, code[1]), value)) {
            break;
        }
        apply_z(s, value);
        finish(&result, s, start, 2u, 4u);
        break;
    }
    case 0x86u: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_hl(s), &value)) {
            break;
        }
        value = (uint8_t)(value + 1u);
        if (!ref_write8(&result, s, ref_addr_hl(s), value)) {
            break;
        }
        apply_z(s, value);
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0x87u:
        s->sp = (uint16_t)(s->sp + 1u);
        apply_z(s, (uint8_t)(s->sp == 0u ? 0u : 1u));
        finish(&result, s, start, 1u, 2u);
        break;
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
    case 0x8Cu:
        s->br = (uint8_t)(s->br - 1u);
        apply_z(s, s->br);
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x8Du: {
        uint8_t value = 0u;

        if (len < 2u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        value = (uint8_t)(value - 1u);
        if (!ref_write8(&result, s, ref_addr_br_ll(s, code[1]), value)) {
            break;
        }
        apply_z(s, value);
        finish(&result, s, start, 2u, 4u);
        break;
    }
    case 0x8Eu: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_hl(s), &value)) {
            break;
        }
        value = (uint8_t)(value - 1u);
        if (!ref_write8(&result, s, ref_addr_hl(s), value)) {
            break;
        }
        apply_z(s, value);
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0x8Fu:
        s->sp = (uint16_t)(s->sp - 1u);
        apply_z(s, (uint8_t)(s->sp == 0u ? 0u : 1u));
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x90u:
    case 0x91u:
    case 0x92u:
    case 0x93u: {
        uint8_t code_reg = (uint8_t)(op - 0x90u);
        uint16_t value = (uint16_t)(read_reg16(s, code_reg) + 1u);

        write_reg16(s, code_reg, value);
        apply_z(s, (uint8_t)(value == 0u ? 0u : 1u));
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x94u:
        apply_zn(s, (uint8_t)(s->a & s->b));
        finish(&result, s, start, 1u, 2u);
        break;
    case 0x95u: {
        uint8_t value = 0u;

        if (len < 2u ||
            !ref_read8(&result, s, ref_addr_hl(s), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        apply_zn(s, (uint8_t)(value & code[1]));
        finish(&result, s, start, 2u, 3u);
        break;
    }
    case 0x96u:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        apply_zn(s, (uint8_t)(s->a & code[1]));
        finish(&result, s, start, 2u, 2u);
        break;
    case 0x97u:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        apply_zn(s, (uint8_t)(s->b & code[1]));
        finish(&result, s, start, 2u, 2u);
        break;
    case 0x98u:
    case 0x99u:
    case 0x9Au:
    case 0x9Bu: {
        uint8_t code_reg = (uint8_t)(op - 0x98u);
        uint16_t value = (uint16_t)(read_reg16(s, code_reg) - 1u);

        write_reg16(s, code_reg, value);
        apply_z(s, (uint8_t)(value == 0u ? 0u : 1u));
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0x9Cu:
    case 0x9Du:
    case 0x9Eu:
    case 0x9Fu:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        if (op == 0x9Cu) {
            s->sc = (uint8_t)(s->sc & code[1]);
        } else if (op == 0x9Du) {
            s->sc = (uint8_t)(s->sc | code[1]);
        } else if (op == 0x9Eu) {
            s->sc = (uint8_t)(s->sc ^ code[1]);
        } else {
            s->sc = code[1];
        }
        finish(&result, s, start, 2u, 3u);
        break;
    case 0xA0u:
    case 0xA1u:
    case 0xA2u:
    case 0xA3u:
        if (!ref_push16(&result, s,
                        read_reg16(s, (uint8_t)(op - 0xA0u)))) {
            break;
        }
        finish(&result, s, start, 1u, 4u);
        break;
    case 0xA4u:
        if (!ref_push8(&result, s, s->br)) {
            break;
        }
        finish(&result, s, start, 1u, 3u);
        break;
    case 0xA5u:
        if (!ref_push8(&result, s, s->ep)) {
            break;
        }
        finish(&result, s, start, 1u, 3u);
        break;
    case 0xA6u:
        if (!ref_push16(&result, s,
                        (uint16_t)(((uint16_t)s->xp << 8) |
                                   (uint16_t)s->yp))) {
            break;
        }
        finish(&result, s, start, 1u, 4u);
        break;
    case 0xA7u:
        if (!ref_push8(&result, s, s->sc)) {
            break;
        }
        finish(&result, s, start, 1u, 3u);
        break;
    case 0xA8u:
    case 0xA9u:
    case 0xAAu:
    case 0xABu: {
        uint16_t value = 0u;

        if (!ref_pop16(&result, s, &value)) {
            break;
        }
        write_reg16(s, (uint8_t)(op - 0xA8u), value);
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0xACu:
        if (!ref_pop8(&result, s, &s->br)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xADu:
        if (!ref_pop8(&result, s, &s->ep)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xAEu: {
        uint16_t value = 0u;

        if (!ref_pop16(&result, s, &value)) {
            break;
        }
        s->yp = (uint8_t)(value & 0xFFu);
        s->xp = (uint8_t)(value >> 8);
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0xAFu:
        if (!ref_pop8(&result, s, &s->sc)) {
            break;
        }
        finish(&result, s, start, 1u, 2u);
        break;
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
    case 0xB4u:
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        s->br = code[1];
        finish(&result, s, start, 2u, 2u);
        break;
    case 0xB5u:
    case 0xB6u:
    case 0xB7u: {
        uint32_t addr;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        if (op == 0xB5u) {
            addr = ref_addr_hl(s);
        } else if (op == 0xB6u) {
            addr = ref_addr_ix(s);
        } else {
            addr = ref_addr_iy(s);
        }
        if (!ref_write8(&result, s, addr, code[1])) {
            break;
        }
        finish(&result, s, start, 2u, 3u);
        break;
    }
    case 0xB8u:
    case 0xB9u:
    case 0xBAu:
    case 0xBBu: {
        uint16_t hhll;
        uint16_t value = 0u;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        hhll = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        if (!ref_read16(&result, s, ref_addr_hhll(s, hhll), &value)) {
            break;
        }
        write_reg16(s, (uint8_t)(op - 0xB8u), value);
        finish(&result, s, start, 3u, 5u);
        break;
    }
    case 0xBCu:
    case 0xBDu:
    case 0xBEu:
    case 0xBFu: {
        uint16_t hhll;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        hhll = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        if (!ref_write16(&result, s, ref_addr_hhll(s, hhll),
                         read_reg16(s, (uint8_t)(op - 0xBCu)))) {
            break;
        }
        finish(&result, s, start, 3u, 5u);
        break;
    }
    case 0xC0u:
    case 0xC1u:
    case 0xC2u:
    case 0xC3u: {
        uint16_t value;
        uint16_t operand;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        operand = (uint16_t)((uint16_t)code[1] |
                             ((uint16_t)code[2] << 8));
        value = read_reg16(s, (uint8_t)(op - 0xC0u));
        apply_arith_flags(s, add16_flags(value, operand, 0u));
        write_reg16(s, (uint8_t)(op - 0xC0u),
                    (uint16_t)(value + operand));
        finish(&result, s, start, 3u, 3u);
        break;
    }
    case 0xC4u:
    case 0xC5u:
    case 0xC6u:
    case 0xC7u: {
        uint16_t value;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        value = (uint16_t)((uint16_t)code[1] |
                           ((uint16_t)code[2] << 8));
        write_reg16(s, (uint8_t)(op - 0xC4u), value);
        finish(&result, s, start, 3u, 3u);
        break;
    }
    case 0xC8u:
    case 0xC9u:
    case 0xCAu:
    case 0xCBu: {
        uint16_t ba = read_ba(s);
        uint16_t other;

        if (op == 0xC8u) {
            other = read_hl(s);
            write_hl(s, ba);
        } else if (op == 0xC9u) {
            other = s->ix;
            s->ix = ba;
        } else if (op == 0xCAu) {
            other = s->iy;
            s->iy = ba;
        } else {
            other = s->sp;
            s->sp = ba;
        }
        write_ba(s, other);
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0xCCu: {
        uint8_t temp = s->a;

        s->a = s->b;
        s->b = temp;
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0xCDu: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_hl(s), &value)) {
            break;
        }
        if (!ref_write8(&result, s, ref_addr_hl(s), s->a)) {
            break;
        }
        s->a = value;
        finish(&result, s, start, 1u, 3u);
        break;
    }
    case 0xCEu: {
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        ref_exec_ce(&result, s, code, len, start);
        break;
    }
    case 0xCFu: {
        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        ref_exec_cf(&result, s, code, len, start);
        break;
    }
    case 0xD0u:
    case 0xD1u:
    case 0xD2u:
    case 0xD3u: {
        uint16_t value;
        uint16_t operand;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        operand = (uint16_t)((uint16_t)code[1] |
                             ((uint16_t)code[2] << 8));
        value = read_reg16(s, (uint8_t)(op - 0xD0u));
        apply_arith_flags(s, sub16_flags(value, operand, 0u));
        write_reg16(s, (uint8_t)(op - 0xD0u),
                    (uint16_t)(value - operand));
        finish(&result, s, start, 3u, 3u);
        break;
    }
    case 0xD4u:
    case 0xD5u:
    case 0xD6u:
    case 0xD7u: {
        uint16_t value;
        uint16_t operand;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        operand = (uint16_t)((uint16_t)code[1] |
                             ((uint16_t)code[2] << 8));
        value = read_reg16(s, (uint8_t)(op - 0xD4u));
        apply_arith_flags(s, sub16_flags(value, operand, 0u));
        finish(&result, s, start, 3u, 3u);
        break;
    }
    case 0xD8u:
    case 0xD9u:
    case 0xDAu: {
        uint8_t value = 0u;
        uint8_t result_byte;

        if (len < 3u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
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
    case 0xDBu: {
        uint8_t value = 0u;

        if (len < 3u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        apply_arith_flags(s, sub_flags(value, code[2], 0u));
        finish(&result, s, start, 3u, 4u);
        break;
    }
    case 0xDCu: {
        uint8_t value = 0u;

        if (len < 3u ||
            !ref_read8(&result, s, ref_addr_br_ll(s, code[1]), &value)) {
            if (result.stop == MB_REF_STOP_NONE) {
                result.stop = MB_REF_STOP_ILLEGAL;
            }
            break;
        }
        apply_zn(s, (uint8_t)(value & code[2]));
        finish(&result, s, start, 3u, 4u);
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
    case 0xDEu:
        s->a = (uint8_t)(((s->b & 0x0Fu) << 4) | (s->a & 0x0Fu));
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xDFu: {
        uint8_t high = (uint8_t)((s->a >> 4) & 0x0Fu);

        s->b = high;
        s->a = (uint8_t)(s->a & 0x0Fu);
        finish(&result, s, start, 1u, 2u);
        break;
    }
    case 0xE0u:
    case 0xE1u:
    case 0xE2u:
    case 0xE3u: {
        uint8_t rr;
        bool taken;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        taken = ref_condition(s, (uint8_t)(op & 0x03u));
        if (taken) {
            uint16_t ret = (uint16_t)(start + 2u);

            if (!ref_push8(&result, s, s->cb) ||
                !ref_push16(&result, s, ret)) {
                break;
            }
            ref_branch_taken(s,
                             (uint16_t)(start + 1u +
                                        (uint16_t)(int8_t)rr));
            finish(&result, s, s->pc, 0u, 5u);
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 2u);
            finish(&result, s, s->pc, 0u, 2u);
        }
        break;
    }
    case 0xE4u:
    case 0xE5u:
    case 0xE6u:
    case 0xE7u: {
        uint8_t rr;
        bool taken;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        taken = ref_condition(s, (uint8_t)(op & 0x03u));
        if (taken) {
            ref_branch_taken(s,
                             (uint16_t)(start + 1u +
                                        (uint16_t)(int8_t)rr));
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 2u);
        }
        finish(&result, s, s->pc, 0u, 2u);
        break;
    }
    case 0xE8u:
    case 0xE9u:
    case 0xEAu:
    case 0xEBu: {
        uint16_t disp;
        bool taken;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        disp = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        taken = ref_condition(s, (uint8_t)(op & 0x03u));
        if (taken) {
            uint16_t ret = (uint16_t)(start + 3u);

            if (!ref_push8(&result, s, s->cb) ||
                !ref_push16(&result, s, ret)) {
                break;
            }
            ref_branch_taken(s, (uint16_t)(start + 2u + disp));
            finish(&result, s, s->pc, 0u, 6u);
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 3u);
            finish(&result, s, s->pc, 0u, 3u);
        }
        break;
    }
    case 0xECu:
    case 0xEDu:
    case 0xEEu:
    case 0xEFu: {
        uint16_t disp;
        bool taken;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        disp = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        taken = ref_condition(s, (uint8_t)(op & 0x03u));
        if (taken) {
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
    case 0xF2u: {
        uint16_t disp;
        uint16_t ret;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        disp = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        ret = (uint16_t)(start + 3u);
        if (!ref_push8(&result, s, s->cb) ||
            !ref_push16(&result, s, ret)) {
            break;
        }
        ref_branch_taken(s, (uint16_t)(start + 2u + disp));
        finish(&result, s, s->pc, 0u, 6u);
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
    case 0xF4u:
        ref_branch_taken(s, read_hl(s));
        finish(&result, s, s->pc, 0u, 2u);
        break;
    case 0xF5u: {
        uint8_t rr;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        rr = code[1];
        s->b = (uint8_t)(s->b - 1u);
        apply_z(s, s->b);
        if (s->b != 0u) {
            ref_branch_taken(s,
                             (uint16_t)(start + 1u +
                                        (uint16_t)(int8_t)rr));
        } else {
            ref_branch_not_taken(s);
            s->pc = (uint16_t)(start + 2u);
        }
        finish(&result, s, s->pc, 0u, 4u);
        break;
    }
    case 0xF6u:
        s->a = (uint8_t)((s->a << 4) | (s->a >> 4));
        finish(&result, s, start, 1u, 2u);
        break;
    case 0xF7u: {
        uint8_t value = 0u;

        if (!ref_read8(&result, s, ref_addr_hl(s), &value)) {
            break;
        }
        value = (uint8_t)((value << 4) | (value >> 4));
        if (!ref_write8(&result, s, ref_addr_hl(s), value)) {
            break;
        }
        finish(&result, s, start, 1u, 3u);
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
    case 0xF9u: {
        uint8_t sc = 0u;
        uint16_t ret = 0u;
        uint8_t cb = 0u;

        if (!ref_pop8(&result, s, &sc) ||
            !ref_pop16(&result, s, &ret) ||
            !ref_pop8(&result, s, &cb)) {
            break;
        }
        s->sc = sc;
        s->pc = ret;
        s->cb = cb;
        s->nb = cb;
        finish(&result, s, s->pc, 0u, 5u);
        break;
    }
    case 0xFAu: {
        uint16_t ret = 0u;
        uint8_t cb = 0u;

        if (!ref_pop16(&result, s, &ret) || !ref_pop8(&result, s, &cb)) {
            break;
        }
        s->pc = (uint16_t)(ret + 2u);
        s->cb = cb;
        s->nb = cb;
        finish(&result, s, s->pc, 0u, 6u);
        break;
    }
    case 0xFBu: {
        uint16_t hhll;
        uint16_t ret;
        uint16_t target = 0u;

        if (len < 3u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        hhll = (uint16_t)((uint16_t)code[1] | ((uint16_t)code[2] << 8));
        ret = (uint16_t)(start + 3u);
        if (!ref_push8(&result, s, s->cb) ||
            !ref_push16(&result, s, ret)) {
            break;
        }
        if (!ref_read16(&result, s, ref_addr_hhll(s, hhll), &target)) {
            break;
        }
        s->pc = target;
        s->cb = s->nb;
        finish(&result, s, s->pc, 0u, 8u);
        break;
    }
    case 0xFCu: {
        uint8_t kk;
        uint16_t ret;
        uint16_t target = 0u;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        kk = code[1];
        ret = (uint16_t)(start + 2u);
        if (!ref_push8(&result, s, s->cb) ||
            !ref_push16(&result, s, ret) ||
            !ref_push8(&result, s, s->sc)) {
            break;
        }
        if (!ref_read16(&result, s, (uint32_t)kk, &target)) {
            break;
        }
        s->pc = target;
        s->cb = s->nb;
        finish(&result, s, s->pc, 0u, 8u);
        break;
    }
    case 0xFDu: {
        uint8_t kk;
        uint16_t target = 0u;

        if (len < 2u) {
            result.stop = MB_REF_STOP_ILLEGAL;
            break;
        }
        kk = code[1];
        if (!ref_read16(&result, s, (uint32_t)kk, &target)) {
            break;
        }
        s->pc = target;
        s->cb = s->nb;
        finish(&result, s, s->pc, 0u, 4u);
        break;
    }
    case 0xFFu:
        finish(&result, s, start, 1u, 2u);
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
