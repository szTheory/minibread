#ifndef MB_IRQ_H
#define MB_IRQ_H

#include <stdbool.h>
#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * Declared PM interrupt controller ($2020-$202A).
 *
 * The controller is a pure C99 module: no host I/O, no allocation and no
 * clock. It owns the priority, enable and factor registers, the 32 even
 * vectors in nine priority groups, the write-1-to-clear factor latch and the
 * SC mask rule. The CPU keeps its entry/return state (irq_pending,
 * irq_deferred, irq_level) and performs the exception push/vector sequence;
 * the controller only decides which vector, if any, is deliverable.
 *
 * Register model (see profile.h for the cited map):
 *   - $2020-$2022 store the three priority bytes; each group is a 2-bit
 *     field and priority 0 disables the whole group.
 *   - $2023-$2026 store one enable bit per vector.
 *   - $2027-$202A latch one factor bit per vector. A write clears only the
 *     bits written as a logical 1; a write of 0 leaves the factor latched.
 *   - Vectors 0x00/0x02/0x04 are NMI and are not selectable here.
 *     Vectors 0x22/0x24 are reserved: their register bits are stored but
 *     they are never selected.
 *
 * Selection: a vector is deliverable when its group priority is nonzero and
 * greater than the current I1:I0 value, its enable and factor bits are set,
 * and CB == NB. The highest group priority wins; the lowest vector number
 * breaks a tie. The accepted level is the group priority (1..3), which the
 * CPU loads into I1:I0.
 *
 * Provenance: the register layout, group map and bit positions are declared
 * profile values derived from the cited community documentation
 * (logicplace.com PM dev docs, pokemon-mini.net); the implementation is
 * original project code.
 */
typedef struct {
    uint8_t priority[3]; /* $2020-$2022, stored as written */
    uint8_t enable[4];   /* $2023-$2026, one bit per vector */
    uint8_t active[4];   /* $2027-$202A, factor latch, write 1 to clear */
} mb_irq;

/* Clear every priority, enable and factor byte. */
void mb_irq_init(mb_irq *irq);

/* Clear the controller for a machine reset (same state as init). */
void mb_irq_reset(mb_irq *irq);

/* Bus device hooks for $2020-$202A; out-of-range addresses return PASS. */
mb_dev_result mb_irq_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_irq_write(void *ctx, uint32_t addr, uint8_t value);

/*
 * Latch the factor for one vector. An NMI or reserved vector is ignored, so
 * a guest/device cannot manufacture a deliverable NMI through this path.
 */
void mb_irq_raise(mb_irq *irq, uint8_t vector);

/* True when the vector's factor is latched (an NMI/reserved vector is false). */
bool mb_irq_pending(const mb_irq *irq, uint8_t vector);

/* True when the vector's enable bit is set (an NMI/reserved vector is false). */
bool mb_irq_enabled(const mb_irq *irq, uint8_t vector);

/*
 * Select the deliverable vector at an instruction boundary. Returns false
 * when CB differs from NB, when no group outranks i_level, or when no
 * enabled factor is pending. On success writes the vector-table address
 * 0x00kk and the accepted level (1..3) and returns true.
 */
bool mb_irq_select(const mb_irq *irq, uint8_t i_level, uint8_t cb, uint8_t nb,
                   uint16_t *vector_addr, uint8_t *level);

#endif /* MB_IRQ_H */
