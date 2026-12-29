#ifndef MB_TIMER256_H
#define MB_TIMER256_H

#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * Declared 256 Hz clock timer ($2040-$2041).
 *
 * The device is a pure guest-cycle counter. The control byte at $2040 stores
 * the written value: bit 1 is a write-1 reset strobe (a 0->1 transition clears
 * the 8-bit count and the phase accumulator) and bit 0 is the run enable. The
 * count at $2041 is 8 bits and wraps at 0xFF.
 *
 * The clock is the 32,768 Hz crystal divided by 128, so the count increments
 * 256 times per declared second. The advance uses a phase accumulator scaled
 * by 256: phase += cycles * 256, then one second of phase is subtracted per
 * tick. That yields exactly 256 ticks per MB_CYCLES_PER_SECOND bus cycles with
 * no integer drift, without a separate clock or any floating point.
 *
 * On each increment the 0->1 edges of count bits 7/6/4/2 raise the 1/2/8/32 Hz
 * factors. The output is a mask in MB_TIMER256_RAISE_* bit order (one bit per
 * rate); the machine ORs it into timer_raised, and plan 06-04 forwards each bit
 * to the interrupt controller as the vector in MB_TIMER256_VECTOR_* (0x16,
 * 0x18, 0x1A, 0x1C). The timer has no forward dependency on the controller.
 *
 * Provenance: the addresses, the reset/run bits, the 32,768/128 divider and
 * the count-bit rates are declared profile values derived from the cited
 * community documentation (logicplace.com PM dev docs, pokemon-mini.net); the
 * implementation is original project code.
 */
typedef struct {
    uint8_t ctrl;   /* $2040, stored as written */
    uint8_t count;  /* $2041, 8-bit count, wraps at 0xFF */
    uint64_t phase; /* elapsed cycles scaled by MB_TIMER256_TICKS_PER_SECOND */
} mb_timer256;

/* Clear the device to a stopped, zeroed state. */
void mb_timer256_init(mb_timer256 *t);

/* Clear the runtime state to the stopped, zeroed state (machine reset). */
void mb_timer256_reset(mb_timer256 *t);

/*
 * Advance by guest bus cycles and OR any raised factor bits into *raised.
 * A stopped timer does not tick. A NULL raised mask is allowed.
 */
void mb_timer256_advance(mb_timer256 *t, uint32_t cycles, uint8_t *raised);

/* Bus device hooks for $2040-$2041; out-of-range addresses return PASS. */
mb_dev_result mb_timer256_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_timer256_write(void *ctx, uint32_t addr, uint8_t value);

#endif /* MB_TIMER256_H */
