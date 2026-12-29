#ifndef MB_PTM_H
#define MB_PTM_H

#include <stdbool.h>
#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * Declared programmable timer module (PTM), $2018-$204F.
 *
 * One pure guest-cycle device holds three units, each with a low and a high
 * 8-bit channel stored as the L/H bytes of one 8-byte block. The unit runs from
 * guest bus cycles: the tick rate is derived from the OSC select and the PST
 * prescaler, a 64-bit phase accumulator is charged against
 * MB_CYCLES_PER_SECOND exactly as the Phase 6 256 Hz timer does, and the
 * counter counts down from the preset. An underflow reloads the preset and
 * raises the underflow factor; a compare match at the pivot raises the compare
 * factor and does not reset the counter.
 *
 * In 8-bit mode the low and high halves are independent channels: each has
 * its own control run bit, preset, pivot, counter and phase accumulator, and
 * each raises its own underflow and compare factors. In 16-bit mode the pair
 * is one channel: the low control supplies the clock, the high control is
 * ignored, the preset reloads only on the full 16-bit underflow, the low
 * underflow interrupt is disabled and the high channel supplies the
 * underflow and compare factors.
 *
 * The PTM_C speaker line is high only while the channel is running, the
 * preset is nonzero and the counter is at or below the pivot. In 16-bit mode
 * the combined counter and pivot decide; otherwise the low channel does. A
 * pivot of 0 is therefore a one-tick pulse and a pivot at or above the preset
 * is a constant high level; both are inaudible under the audio window
 * criteria.
 *
 * Provenance: the register map, the prescaler table, the OSC/PRTF select and
 * the underflow/compare model are declared profile values derived from the
 * cited community timer documentation; the implementation is original project
 * code. No reference-emulator code was copied.
 */

typedef struct {
    uint8_t scale;
    uint8_t osc;
    uint8_t ctrl_l;
    uint8_t ctrl_h;
    uint8_t pre_l;
    uint8_t pre_h;
    uint8_t pvt_l;
    uint8_t pvt_h;
    uint8_t cnt_l;
    uint8_t cnt_h;
    uint64_t phase_l;
    uint64_t phase_h;
    bool running_l;
    bool running_h;
    bool mode16;
    uint16_t raised;
} mb_ptm_unit;

typedef struct {
    mb_ptm_unit unit[MB_PTM_UNIT_COUNT];
    /* The mapped register array; write-through keeps one register authority. */
    uint8_t *regs;
    /*
     * Schema 8 evidence counters: per-unit register writes and the total
     * underflow/compare raise events. Counts only; no register values that
     * could carry private content.
     */
    uint32_t writes[MB_PTM_UNIT_COUNT];
    uint32_t underflow_raises;
    uint32_t compare_raises;
} mb_ptm;

/*
 * Bind the machine register array and clear every unit. The pointer must
 * remain valid for the life of the device. A NULL regs pointer is allowed for
 * a pure unit test: reads then report the cached register bytes.
 */
void mb_ptm_init(mb_ptm *p, uint8_t *regs);

/*
 * Clear the runtime unit state to a stopped, zeroed state while keeping the
 * bound register array. The machine reset path clears the PTM register window
 * separately, so a reset-reuse consumer cannot inherit a stale run bit.
 */
void mb_ptm_reset(mb_ptm *p);

/*
 * Advance every running unit by guest bus cycles and OR the raised factor bits
 * into *raised. A paused device does not advance. A unit whose selected global
 * oscillator enable is clear does not advance. A NULL raised mask is allowed.
 */
void mb_ptm_advance(mb_ptm *p, uint32_t cycles, bool paused, uint16_t *raised);

/* PTM_C speaker line: true only when running, preset nonzero, counter <= pivot. */
bool mb_ptm_speaker(const mb_ptm *p);

/*
 * Bus device hooks for $2018-$204F. Scale/osc/ctrl/preset/pivot write through
 * to the mapped register array; the count bytes return the live counter.
 * Every other address in the range (including $2020-$202A and $2040-$2041)
 * returns MB_DEV_PASS.
 */
mb_dev_result mb_ptm_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_ptm_write(void *ctx, uint32_t addr, uint8_t value);

#endif /* MB_PTM_H */
