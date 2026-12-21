#include "minibread/timer256.h"

#include <string.h>

/* Count-bit edges that raise a factor, in count-bit order. */
#define TIMER_BIT_1HZ 0x80u
#define TIMER_BIT_2HZ 0x40u
#define TIMER_BIT_8HZ 0x10u
#define TIMER_BIT_32HZ 0x04u

void mb_timer256_init(mb_timer256 *t)
{
    memset(t, 0, sizeof(*t));
}

void mb_timer256_reset(mb_timer256 *t)
{
    memset(t, 0, sizeof(*t));
}

/* Record a 0->1 edge of one count bit as its factor bit. */
static void note_edge(uint8_t before, uint8_t after, uint8_t mask,
                      uint8_t factor, uint8_t *raised)
{
    if (raised != NULL && (before & mask) == 0u && (after & mask) != 0u) {
        *raised |= factor;
    }
}

void mb_timer256_advance(mb_timer256 *t, uint32_t cycles, uint8_t *raised)
{
    if ((t->ctrl & MB_TIMER256_CTRL_RUN) == 0u) {
        return;
    }

    t->phase += (uint64_t)cycles * (uint64_t)MB_TIMER256_TICKS_PER_SECOND;
    /*
     * One declared second of phase is MB_CYCLES_PER_SECOND. Subtracting it
     * once per tick keeps the fractional cycles, so ten seconds yield exactly
     * 2,560 ticks with the phase back at zero.
     */
    while (t->phase >= (uint64_t)MB_CYCLES_PER_SECOND) {
        uint8_t before = t->count;

        t->phase -= (uint64_t)MB_CYCLES_PER_SECOND;
        t->count = (uint8_t)(t->count + 1u);

        note_edge(before, t->count, TIMER_BIT_1HZ,
                  (uint8_t)MB_TIMER256_RAISE_1HZ, raised);
        note_edge(before, t->count, TIMER_BIT_2HZ,
                  (uint8_t)MB_TIMER256_RAISE_2HZ, raised);
        note_edge(before, t->count, TIMER_BIT_8HZ,
                  (uint8_t)MB_TIMER256_RAISE_8HZ, raised);
        note_edge(before, t->count, TIMER_BIT_32HZ,
                  (uint8_t)MB_TIMER256_RAISE_32HZ, raised);
    }
}

mb_dev_result mb_timer256_read(void *ctx, uint32_t addr, uint8_t *out)
{
    const mb_timer256 *t = ctx;

    if (addr == MB_TIMER256_CTRL_ADDR) {
        *out = t->ctrl;
        return MB_DEV_HANDLED;
    }
    if (addr == MB_TIMER256_COUNT_ADDR) {
        *out = t->count;
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}

mb_dev_result mb_timer256_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_timer256 *t = ctx;

    if (addr == MB_TIMER256_CTRL_ADDR) {
        uint8_t before = t->ctrl;

        t->ctrl = value;
        /* Write-1 reset strobe on the 0->1 edge only. */
        if ((before & MB_TIMER256_CTRL_RESET) == 0u &&
            (value & MB_TIMER256_CTRL_RESET) != 0u) {
            t->count = 0u;
            t->phase = 0u;
        }
        return MB_DEV_HANDLED;
    }
    if (addr == MB_TIMER256_COUNT_ADDR) {
        t->count = value;
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}
