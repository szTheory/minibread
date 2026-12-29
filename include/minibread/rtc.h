#ifndef MB_RTC_H
#define MB_RTC_H

#include <stdint.h>

#include "bus.h"
#include "profile.h"

/* A stored clock: one "is set" byte and 24-bit seconds. */
#define MB_CLOCK_RECORD_SIZE 4u
/* $2002 bit 1: the guest's own mark that the clock has been set. */
#define MB_SYS_CTRL3_ADDR 0x2002u
#define MB_SYS_CTRL3_CLOCK_SET 0x02u

/*
 * Declared guest-cycle real-time clock ($2008-$200B).
 *
 * The device is a pure counter driven by bus cycles. It never reads a host
 * clock and uses no floating point, so two runs of the same guest reach the
 * same seconds value.
 *
 * Register model (declared profile; see docs/cycle-units.md):
 *   - $2008 stores the written control byte as written.
 *   - Bit 1 is a write-1 reset strobe: a 0->1 transition clears the seconds
 *     counter and the phase accumulator. The bit remains readable as written.
 *   - Bit 0 is the run enable; a stopped RTC does not advance.
 *   - $2009-$200B read and write the little-endian 24-bit seconds counter.
 *
 * The counter advances once per MB_CYCLES_PER_SECOND bus cycles and keeps
 * counting through HALT and SLP, because the machine charges the idle cost and
 * advances the devices with it. The counter is the guest time authority; it
 * never pauses for a CPU standby state.
 *
 * Evidence counters: every handled control or seconds read increments
 * reads, every handled control or seconds write increments writes, and
 * ctrl_last stores the most recent control byte a guest wrote (a reset-armed
 * device that no guest has written reports 0). These are counts and a fixed
 * byte only; no host clock, path or identity is involved.
 *
 * Provenance: the register layout, the reset/run bits and the 1 Hz rate are
 * declared profile values derived from the cited community documentation
 * (logicplace.com PM dev docs, pokemon-mini.net); the implementation is
 * original project code.
 */
typedef struct {
    uint8_t ctrl;      /* $2008, stored as written */
    uint8_t ctrl_last; /* most recent control byte a guest wrote */
    uint32_t seconds;  /* 24-bit little-endian counter, masked on every add */
    uint64_t phase;    /* elapsed bus cycles toward the next second */
    uint32_t writes;   /* handled control/seconds writes */
    uint32_t reads;    /* handled control/seconds reads */
} mb_rtc;

/* Clear the device to a stopped, zeroed state. */
void mb_rtc_init(mb_rtc *rtc);

/*
 * Reset the device for a machine reset: preserve the seconds counter (an
 * injected start survives reset, as Phase 2 established), clear the phase
 * accumulator and arm the run bit. A guest may stop the RTC by clearing bit 0.
 */
void mb_rtc_reset(mb_rtc *rtc);

/* Advance by guest bus cycles. A stopped RTC does not tick. */
void mb_rtc_advance(mb_rtc *rtc, uint32_t cycles);

/* Bus device hooks for $2008-$200B; out-of-range addresses return PASS. */
mb_dev_result mb_rtc_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_rtc_write(void *ctx, uint32_t addr, uint8_t value);

#endif /* MB_RTC_H */
