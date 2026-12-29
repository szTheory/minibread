#include "minibread/irq.h"

#include <string.h>

/*
 * One row per even vector 0x00-0x3E, indexed by vector / 2. group is the
 * priority-group index or MB_IRQ_NO_GROUP for an NMI or reserved vector.
 * reg/bit name the enable/active byte and bit; they are unused (0) when the
 * vector is not maskable.
 *
 * Enable/active bit map (logicplace majority map):
 *   $2023: 06->7 08->6 0A->5 0C->4 0E->3 10->2 12->1 14->0
 *   $2024: 16->5 18->4 1A->3 1C->2 26->1 28->0
 *   $2025: 2A->7 2C->6 2E->5 30->4 32->3 34->2 36->1 38->0
 *   $2026: 1E->7 20->6 3A->2 3C->1 3E->0
 */
#define MB_IRQ_NO_GROUP ((int8_t)-1)

typedef struct {
    uint8_t vector;
    int8_t group;
    uint8_t reg;
    uint8_t bit;
} mb_irq_vector;

static const mb_irq_vector mb_irq_vectors[MB_IRQ_VECTOR_COUNT] = {
    { 0x00u, MB_IRQ_NO_GROUP, 0u, 0u }, /* NMI */
    { 0x02u, MB_IRQ_NO_GROUP, 0u, 0u }, /* NMI */
    { 0x04u, MB_IRQ_NO_GROUP, 0u, 0u }, /* NMI */
    { 0x06u, 0, 0u, 7u },               /* LCD */
    { 0x08u, 0, 0u, 6u },               /* LCD */
    { 0x0Au, 1, 0u, 5u },               /* PTM_B */
    { 0x0Cu, 1, 0u, 4u },               /* PTM_B */
    { 0x0Eu, 2, 0u, 3u },               /* PTM_A */
    { 0x10u, 2, 0u, 2u },               /* PTM_A */
    { 0x12u, 3, 0u, 1u },               /* PTM_C */
    { 0x14u, 3, 0u, 0u },               /* PTM_C */
    { 0x16u, 4, 1u, 5u },               /* clock timer */
    { 0x18u, 4, 1u, 4u },               /* clock timer */
    { 0x1Au, 4, 1u, 3u },               /* clock timer */
    { 0x1Cu, 4, 1u, 2u },               /* clock timer */
    { 0x1Eu, 8, 3u, 7u },               /* I/O */
    { 0x20u, 8, 3u, 6u },               /* I/O */
    { 0x22u, MB_IRQ_NO_GROUP, 0u, 0u }, /* reserved */
    { 0x24u, MB_IRQ_NO_GROUP, 0u, 0u }, /* reserved */
    { 0x26u, 5, 1u, 1u },               /* cart */
    { 0x28u, 5, 1u, 0u },               /* cart */
    { 0x2Au, 6, 2u, 7u },               /* keypad */
    { 0x2Cu, 6, 2u, 6u },               /* keypad */
    { 0x2Eu, 6, 2u, 5u },               /* keypad */
    { 0x30u, 6, 2u, 4u },               /* keypad */
    { 0x32u, 6, 2u, 3u },               /* keypad */
    { 0x34u, 6, 2u, 2u },               /* keypad */
    { 0x36u, 6, 2u, 1u },               /* keypad */
    { 0x38u, 6, 2u, 0u },               /* keypad */
    { 0x3Au, 7, 3u, 2u },               /* unknown */
    { 0x3Cu, 7, 3u, 1u },               /* unknown */
    { 0x3Eu, 7, 3u, 0u }                /* unknown */
};

/* Map a vector number to its table row; odd or out-of-range returns NULL. */
static const mb_irq_vector *find_vector(uint8_t vector)
{
    if ((vector & 1u) != 0u || vector > MB_IRQ_VECTOR_LAST) {
        return NULL;
    }
    return &mb_irq_vectors[vector >> 1];
}

/* Extract the 2-bit priority field for one group (0 disables the group). */
static uint8_t group_priority(const mb_irq *irq, uint8_t group)
{
    if (group < 4u) {
        return (uint8_t)((irq->priority[0] >> (6u - 2u * group)) & 0x03u);
    }
    if (group < 8u) {
        return (uint8_t)((irq->priority[1] >> (6u - 2u * (group - 4u))) &
                         0x03u);
    }
    return (uint8_t)(irq->priority[2] & 0x03u);
}

void mb_irq_init(mb_irq *irq)
{
    memset(irq, 0, sizeof(*irq));
}

void mb_irq_reset(mb_irq *irq)
{
    memset(irq, 0, sizeof(*irq));
}

mb_dev_result mb_irq_read(void *ctx, uint32_t addr, uint8_t *out)
{
    const mb_irq *irq = ctx;

    if (addr < MB_IRQ_PRIORITY_ADDR ||
        addr >= MB_IRQ_PRIORITY_ADDR + MB_IRQ_REG_SIZE) {
        return MB_DEV_PASS;
    }
    if (addr < MB_IRQ_ENABLE_ADDR) {
        *out = irq->priority[addr - MB_IRQ_PRIORITY_ADDR];
    } else if (addr < MB_IRQ_ACTIVE_ADDR) {
        *out = irq->enable[addr - MB_IRQ_ENABLE_ADDR];
    } else {
        *out = irq->active[addr - MB_IRQ_ACTIVE_ADDR];
    }
    return MB_DEV_HANDLED;
}

mb_dev_result mb_irq_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_irq *irq = ctx;

    if (addr < MB_IRQ_PRIORITY_ADDR ||
        addr >= MB_IRQ_PRIORITY_ADDR + MB_IRQ_REG_SIZE) {
        return MB_DEV_PASS;
    }
    if (addr < MB_IRQ_ENABLE_ADDR) {
        irq->priority[addr - MB_IRQ_PRIORITY_ADDR] = value;
    } else if (addr < MB_IRQ_ACTIVE_ADDR) {
        irq->enable[addr - MB_IRQ_ENABLE_ADDR] = value;
    } else {
        /* Write 1 to clear; a write of 0 leaves the factor latched. */
        irq->active[addr - MB_IRQ_ACTIVE_ADDR] &= (uint8_t)~value;
    }
    return MB_DEV_HANDLED;
}

void mb_irq_raise(mb_irq *irq, uint8_t vector)
{
    const mb_irq_vector *row = find_vector(vector);

    if (row == NULL || row->group == MB_IRQ_NO_GROUP) {
        return;
    }
    irq->active[row->reg] |= (uint8_t)(1u << row->bit);
}

bool mb_irq_pending(const mb_irq *irq, uint8_t vector)
{
    const mb_irq_vector *row = find_vector(vector);

    if (row == NULL || row->group == MB_IRQ_NO_GROUP) {
        return false;
    }
    return (irq->active[row->reg] & (uint8_t)(1u << row->bit)) != 0u;
}

bool mb_irq_enabled(const mb_irq *irq, uint8_t vector)
{
    const mb_irq_vector *row = find_vector(vector);

    if (row == NULL || row->group == MB_IRQ_NO_GROUP) {
        return false;
    }
    return (irq->enable[row->reg] & (uint8_t)(1u << row->bit)) != 0u;
}

bool mb_irq_select(const mb_irq *irq, uint8_t i_level, uint8_t cb, uint8_t nb,
                   uint16_t *vector_addr, uint8_t *level)
{
    int best_vector = -1;
    uint8_t best_priority = 0u;
    size_t i;

    /* The V==U acceptance rule: the code bank and the new bank must agree. */
    if (cb != nb) {
        return false;
    }

    for (i = 0u; i < (size_t)MB_IRQ_VECTOR_COUNT; i++) {
        const mb_irq_vector *row = &mb_irq_vectors[i];
        uint8_t priority;

        if (row->group == MB_IRQ_NO_GROUP) {
            continue;
        }
        priority = group_priority(irq, (uint8_t)row->group);
        /* Priority 0 disables the group; the SC mask is priority > I1:I0. */
        if (priority == 0u || priority <= (i_level & 0x03u)) {
            continue;
        }
        if (!mb_irq_pending(irq, row->vector) ||
            !mb_irq_enabled(irq, row->vector)) {
            continue;
        }
        if (priority > best_priority ||
            (priority == best_priority && (int)row->vector < best_vector)) {
            best_priority = priority;
            best_vector = (int)row->vector;
        }
    }

    if (best_vector < 0) {
        return false;
    }
    if (vector_addr != NULL) {
        *vector_addr = (uint16_t)best_vector;
    }
    if (level != NULL) {
        *level = best_priority;
    }
    return true;
}
