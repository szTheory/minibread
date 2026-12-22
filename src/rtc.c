#include "minibread/rtc.h"

#include <string.h>

/* The seconds counter is 24 bits wide and wraps at 0xFFFFFF. */
#define RTC_SECONDS_BYTES 3u
#define RTC_SECONDS_MASK 0xFFFFFFu

void mb_rtc_init(mb_rtc *rtc)
{
    memset(rtc, 0, sizeof(*rtc));
}

void mb_rtc_reset(mb_rtc *rtc)
{
    uint32_t seconds = rtc->seconds & RTC_SECONDS_MASK;

    memset(rtc, 0, sizeof(*rtc));
    rtc->seconds = seconds;
    rtc->ctrl = (uint8_t)MB_RTC_CTRL_RUN;
}

void mb_rtc_advance(mb_rtc *rtc, uint32_t cycles)
{
    if ((rtc->ctrl & MB_RTC_CTRL_RUN) == 0u) {
        return;
    }

    rtc->phase += (uint64_t)cycles;
    /*
     * A phase accumulator keeps the fractional bus cycles between seconds, so
     * one declared second is exactly MB_CYCLES_PER_SECOND cycles with no
     * integer drift. An instruction costs a few cycles, so the loop runs at
     * most a handful of times per call; there is no per-cycle scan.
     */
    while (rtc->phase >= (uint64_t)MB_CYCLES_PER_SECOND) {
        rtc->phase -= (uint64_t)MB_CYCLES_PER_SECOND;
        rtc->seconds = (rtc->seconds + 1u) & RTC_SECONDS_MASK;
    }
}

mb_dev_result mb_rtc_read(void *ctx, uint32_t addr, uint8_t *out)
{
    mb_rtc *rtc = ctx;
    uint32_t shift;

    if (addr == MB_RTC_CTRL_ADDR) {
        rtc->reads++;
        *out = rtc->ctrl;
        return MB_DEV_HANDLED;
    }
    if (addr >= MB_RTC_SECONDS_ADDR &&
        (addr - MB_RTC_SECONDS_ADDR) < RTC_SECONDS_BYTES) {
        shift = (addr - MB_RTC_SECONDS_ADDR) * 8u;
        rtc->reads++;
        *out = (uint8_t)((rtc->seconds >> shift) & 0xFFu);
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}

mb_dev_result mb_rtc_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_rtc *rtc = ctx;
    uint32_t shift;
    uint32_t mask;

    if (addr == MB_RTC_CTRL_ADDR) {
        uint8_t before = rtc->ctrl;

        rtc->writes++;
        rtc->ctrl = value;
        rtc->ctrl_last = value;
        /*
         * The reset bit is a write-1 strobe on the 0->1 edge only, so a
         * repeated $02 write cannot keep clearing a running counter. The
         * stored byte keeps bit 1 readable as written.
         */
        if ((before & MB_RTC_CTRL_RESET) == 0u &&
            (value & MB_RTC_CTRL_RESET) != 0u) {
            rtc->seconds = 0u;
            rtc->phase = 0u;
        }
        return MB_DEV_HANDLED;
    }
    if (addr >= MB_RTC_SECONDS_ADDR &&
        (addr - MB_RTC_SECONDS_ADDR) < RTC_SECONDS_BYTES) {
        shift = (addr - MB_RTC_SECONDS_ADDR) * 8u;
        mask = 0xFFu << shift;
        rtc->writes++;
        rtc->seconds = (rtc->seconds & ~mask) | ((uint32_t)value << shift);
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}
