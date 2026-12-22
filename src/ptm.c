#include "minibread/ptm.h"

#include <string.h>

/*
 * Declared prescaler dividers. The two community timer tables agree on the
 * rates but disagree on the bit positions; these are the declared profile
 * values for the chosen layout (see profile.h). Index is the PST field.
 */
static const uint32_t osc3_divider[8] = {
    2u, 8u, 32u, 64u, 128u, 256u, 1024u, 4096u
};
static const uint32_t osc1_divider[8] = {
    1u, 2u, 4u, 8u, 16u, 32u, 64u, 128u
};

/* Per-unit register addresses and raised-factor bits. */
static const uint32_t scale_addr[MB_PTM_UNIT_COUNT] = {
    MB_PTM_UNIT0_SCALE_ADDR, MB_PTM_UNIT1_SCALE_ADDR, MB_PTM_UNIT2_SCALE_ADDR
};
static const uint32_t osc_addr[MB_PTM_UNIT_COUNT] = {
    MB_PTM_UNIT0_OSC_ADDR, MB_PTM_UNIT1_OSC_ADDR, MB_PTM_UNIT2_OSC_ADDR
};
static const uint32_t block_addr[MB_PTM_UNIT_COUNT] = {
    MB_PTM_UNIT0_BLOCK, MB_PTM_UNIT1_BLOCK, MB_PTM_UNIT2_BLOCK
};
static const uint16_t underflow_bit[MB_PTM_UNIT_COUNT] = {
    MB_PTM_RAISE_A_UNDERFLOW, MB_PTM_RAISE_B_UNDERFLOW,
    MB_PTM_RAISE_C_UNDERFLOW
};
static const uint16_t compare_bit[MB_PTM_UNIT_COUNT] = {
    MB_PTM_RAISE_A_COMPARE, MB_PTM_RAISE_B_COMPARE, MB_PTM_RAISE_C_COMPARE
};

static uint16_t unit_preset(const mb_ptm_unit *u)
{
    return (uint16_t)((uint16_t)u->pre_l | ((uint16_t)u->pre_h << 8));
}

static uint16_t unit_pivot(const mb_ptm_unit *u)
{
    return (uint16_t)((uint16_t)u->pvt_l | ((uint16_t)u->pvt_h << 8));
}

static uint16_t unit_counter(const mb_ptm_unit *u)
{
    return (uint16_t)((uint16_t)u->cnt_l | ((uint16_t)u->cnt_h << 8));
}

static void set_counter(mb_ptm_unit *u, uint16_t value)
{
    u->cnt_l = (uint8_t)(value & 0xFFu);
    u->cnt_h = (uint8_t)((value >> 8) & 0xFFu);
}

/*
 * Tick rate from the OSC select and the PST prescaler. The chosen rate is a
 * declared profile value; callers branch on MB_CLK_32K / MB_CLK_4M, never an
 * oscillator number.
 */
static uint32_t unit_tick_rate(const mb_ptm_unit *u)
{
    uint32_t pst = (uint32_t)(u->scale & MB_PTM_SCALE_PST_MASK);

    if ((u->osc & MB_PTM_OSC_PRTF) != 0u) {
        return MB_CLK_32K / osc1_divider[pst];
    }
    return MB_CLK_4M / osc3_divider[pst];
}

/*
 * The global oscillator enables live in TMR1's OSC register. A unit whose
 * selected clock has no enabled oscillator does not advance.
 */
static bool clock_enabled(const mb_ptm *p, const mb_ptm_unit *u)
{
    const mb_ptm_unit *tmr1 = &p->unit[0];

    if ((u->osc & MB_PTM_OSC_PRTF) != 0u) {
        return (tmr1->osc & MB_PTM_OSC1_EN) != 0u;
    }
    return (tmr1->osc & MB_PTM_OSC3_EN) != 0u;
}

static void load_from_regs(mb_ptm_unit *u, const uint8_t *regs, size_t index)
{
    uint32_t base = block_addr[index];

    u->scale = regs[scale_addr[index] - MB_REG_BASE];
    u->osc = regs[osc_addr[index] - MB_REG_BASE];
    u->ctrl_l = regs[base + MB_PTM_CTRL_L_OFF - MB_REG_BASE];
    u->ctrl_h = regs[base + MB_PTM_CTRL_H_OFF - MB_REG_BASE];
    u->pre_l = regs[base + MB_PTM_PRE_L_OFF - MB_REG_BASE];
    u->pre_h = regs[base + MB_PTM_PRE_H_OFF - MB_REG_BASE];
    u->pvt_l = regs[base + MB_PTM_PVT_L_OFF - MB_REG_BASE];
    u->pvt_h = regs[base + MB_PTM_PVT_H_OFF - MB_REG_BASE];
    u->cnt_l = regs[base + MB_PTM_CNT_L_OFF - MB_REG_BASE];
    u->cnt_h = regs[base + MB_PTM_CNT_H_OFF - MB_REG_BASE];
    u->running_l = (u->ctrl_l & MB_PTM_CTRL_PTRUN) != 0u;
    u->running_h = (u->ctrl_h & MB_PTM_CTRL_PTRUN) != 0u;
    u->mode16 = (u->ctrl_l & MB_PTM_CTRL_MODE16) != 0u;
    u->phase_l = 0u;
    u->phase_h = 0u;
    u->raised = 0u;
}

void mb_ptm_init(mb_ptm *p, uint8_t *regs)
{
    size_t i;

    memset(p, 0, sizeof(*p));
    p->regs = regs;
    if (regs != NULL) {
        for (i = 0u; i < (size_t)MB_PTM_UNIT_COUNT; i++) {
            load_from_regs(&p->unit[i], regs, i);
        }
    }
}

void mb_ptm_reset(mb_ptm *p)
{
    uint8_t *regs = p->regs;

    memset(p, 0, sizeof(*p));
    p->regs = regs;
    if (regs != NULL) {
        memset(&regs[(size_t)(MB_PTM_BASE - MB_REG_BASE)], 0,
               (size_t)MB_PTM_REG_SIZE);
    }
}

static void advance_unit(mb_ptm *p, size_t index, uint32_t cycles,
                         uint16_t *raised)
{
    mb_ptm_unit *u = &p->unit[index];
    uint32_t rate;
    uint16_t preset;
    uint16_t pivot;
    uint16_t counter;

    if (!u->running_l || !clock_enabled(p, u)) {
        return;
    }
    rate = unit_tick_rate(u);
    preset = unit_preset(u);
    /* A zero preset has no period; the speaker requires a nonzero preset. */
    if (rate == 0u || preset == 0u) {
        return;
    }
    pivot = unit_pivot(u);
    counter = unit_counter(u);

    u->phase_l += (uint64_t)cycles * (uint64_t)rate;
    while (u->phase_l >= (uint64_t)MB_CYCLES_PER_SECOND) {
        u->phase_l -= (uint64_t)MB_CYCLES_PER_SECOND;

        /* A compare match does not reset the counter. */
        if (counter == pivot) {
            u->raised |= compare_bit[index];
            if (raised != NULL) {
                *raised |= compare_bit[index];
            }
        }
        /* Underflow reloads the preset and raises its factor. */
        if (counter == 0u) {
            counter = preset;
            u->raised |= underflow_bit[index];
            if (raised != NULL) {
                *raised |= underflow_bit[index];
            }
        } else {
            counter--;
        }
    }
    set_counter(u, counter);
}

void mb_ptm_advance(mb_ptm *p, uint32_t cycles, bool paused, uint16_t *raised)
{
    size_t i;

    if (paused || cycles == 0u) {
        return;
    }
    for (i = 0u; i < (size_t)MB_PTM_UNIT_COUNT; i++) {
        advance_unit(p, i, cycles, raised);
    }
}

bool mb_ptm_speaker(const mb_ptm *p)
{
    const mb_ptm_unit *u = &p->unit[2];

    if (!u->running_l || unit_preset(u) == 0u) {
        return false;
    }
    return unit_counter(u) <= unit_pivot(u);
}

/* Locate a unit by one of its three register addresses. */
static bool locate(const mb_ptm *p, uint32_t addr, size_t *index,
                   uint8_t *offset)
{
    size_t i;

    (void)p;
    for (i = 0u; i < (size_t)MB_PTM_UNIT_COUNT; i++) {
        if (addr == scale_addr[i] || addr == osc_addr[i]) {
            *index = i;
            *offset = 0xFFu; /* scale/osc sentinel */
            return true;
        }
        if (addr >= block_addr[i] && (addr - block_addr[i]) < 8u) {
            *index = i;
            *offset = (uint8_t)(addr - block_addr[i]);
            return true;
        }
    }
    return false;
}

static uint8_t read_register(const mb_ptm *p, size_t index, uint8_t offset,
                             uint32_t addr)
{
    const mb_ptm_unit *u = &p->unit[index];

    if (offset == 0xFFu) {
        if (p->regs != NULL) {
            return p->regs[addr - MB_REG_BASE];
        }
        return addr == scale_addr[index] ? u->scale : u->osc;
    }
    if (offset == MB_PTM_CNT_L_OFF) {
        return u->cnt_l;
    }
    if (offset == MB_PTM_CNT_H_OFF) {
        return u->cnt_h;
    }
    if (p->regs != NULL) {
        return p->regs[addr - MB_REG_BASE];
    }
    switch (offset) {
    case MB_PTM_CTRL_L_OFF:
        return u->ctrl_l;
    case MB_PTM_CTRL_H_OFF:
        return u->ctrl_h;
    case MB_PTM_PRE_L_OFF:
        return u->pre_l;
    case MB_PTM_PRE_H_OFF:
        return u->pre_h;
    case MB_PTM_PVT_L_OFF:
        return u->pvt_l;
    default:
        return u->pvt_h;
    }
}

mb_dev_result mb_ptm_read(void *ctx, uint32_t addr, uint8_t *out)
{
    mb_ptm *p = ctx;
    size_t index;
    uint8_t offset;

    if (addr < MB_PTM_BASE || (addr - MB_PTM_BASE) >= MB_PTM_REG_SIZE) {
        return MB_DEV_PASS;
    }
    if (!locate(p, addr, &index, &offset)) {
        /* $2020-$202A, $2040-$2041 and the unused gaps. */
        return MB_DEV_PASS;
    }
    *out = read_register(p, index, offset, addr);
    return MB_DEV_HANDLED;
}

mb_dev_result mb_ptm_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_ptm *p = ctx;
    mb_ptm_unit *u;
    size_t index;
    uint8_t offset;

    if (addr < MB_PTM_BASE || (addr - MB_PTM_BASE) >= MB_PTM_REG_SIZE) {
        return MB_DEV_PASS;
    }
    if (!locate(p, addr, &index, &offset)) {
        return MB_DEV_PASS;
    }
    u = &p->unit[index];

    if (offset == 0xFFu) {
        if (addr == scale_addr[index]) {
            u->scale = value;
        } else {
            u->osc = value;
        }
    } else {
        switch (offset) {
        case MB_PTM_CTRL_L_OFF:
            u->ctrl_l = value;
            u->running_l = (value & MB_PTM_CTRL_PTRUN) != 0u;
            u->mode16 = (value & MB_PTM_CTRL_MODE16) != 0u;
            break;
        case MB_PTM_CTRL_H_OFF:
            u->ctrl_h = value;
            u->running_h = (value & MB_PTM_CTRL_PTRUN) != 0u;
            break;
        case MB_PTM_PRE_L_OFF:
            u->pre_l = value;
            set_counter(u, unit_preset(u));
            break;
        case MB_PTM_PRE_H_OFF:
            u->pre_h = value;
            set_counter(u, unit_preset(u));
            break;
        case MB_PTM_PVT_L_OFF:
            u->pvt_l = value;
            break;
        case MB_PTM_PVT_H_OFF:
            u->pvt_h = value;
            break;
        case MB_PTM_CNT_L_OFF:
            u->cnt_l = value;
            break;
        case MB_PTM_CNT_H_OFF:
            u->cnt_h = value;
            break;
        default:
            break;
        }
    }
    if (p->regs != NULL) {
        p->regs[addr - MB_REG_BASE] = value;
    }
    return MB_DEV_HANDLED;
}
