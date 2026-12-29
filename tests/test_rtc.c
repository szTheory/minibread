/*
 * RTC device tests.
 *
 * The RTC is a pure guest-cycle counter: the $2008 control byte stores the
 * write-1 reset strobe (bit 1) and the run enable (bit 0), and $2009-$200B
 * read and write the little-endian 24-bit seconds counter. One declared
 * guest second is exactly MB_CYCLES_PER_SECOND bus cycles. No host clock is
 * involved.
 */

#include <stdint.h>
#include <string.h>

#include "minibread/profile.h"
#include "minibread/rtc.h"
#include "test.h"

/* Write the three little-endian seconds bytes, low byte first. */
static void write_seconds(mb_rtc *rtc, uint32_t seconds)
{
    (void)mb_rtc_write(rtc, MB_RTC_SECONDS_ADDR,
                       (uint8_t)(seconds & 0xFFu));
    (void)mb_rtc_write(rtc, MB_RTC_SECONDS_ADDR + 1u,
                       (uint8_t)((seconds >> 8) & 0xFFu));
    (void)mb_rtc_write(rtc, MB_RTC_SECONDS_ADDR + 2u,
                       (uint8_t)((seconds >> 16) & 0xFFu));
}

/* The 0->1 transition of $2008 bit 1 clears the counter and the phase. */
static int test_reset_strobe_clears(void)
{
    mb_rtc rtc;
    uint8_t out = 0u;

    mb_rtc_init(&rtc);
    write_seconds(&rtc, 0x123456u);
    TEST_ASSERT_EQ(0x123456u, rtc.seconds);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x02u));
    TEST_ASSERT_EQ(0u, rtc.seconds);
    TEST_ASSERT_EQ(0u, rtc.phase);

    /*
     * A repeated $02 write is not a new 0->1 edge, so it must not keep
     * clearing a counter that has since advanced.
     */
    write_seconds(&rtc, 7u);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x02u));
    TEST_ASSERT_EQ(7u, rtc.seconds);

    /* Bit 1 reads back as written (the declared stored-byte choice). */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(0x02u, out);
    return 0;
}

/* A stopped RTC does not tick, with or without the reset bit set. */
static int test_run_disabled_does_not_tick(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc); /* ctrl = 0: stopped */
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND * 2u);
    TEST_ASSERT_EQ(0u, rtc.seconds);
    TEST_ASSERT_EQ(0u, rtc.phase);

    /* Bit 1 set but bit 0 clear is still stopped. */
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x02u));
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    TEST_ASSERT_EQ(0u, rtc.seconds);
    return 0;
}

/* Exactly one increment per declared second, with the phase left at zero. */
static int test_one_second_advances_once(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc);
    rtc.ctrl = (uint8_t)MB_RTC_CTRL_RUN;
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND - 1u);
    TEST_ASSERT_EQ(0u, rtc.seconds);
    mb_rtc_advance(&rtc, 1u);
    TEST_ASSERT_EQ(1u, rtc.seconds);
    TEST_ASSERT_EQ(0u, rtc.phase);
    return 0;
}

/* Two seconds advance twice, whether supplied at once or in pieces. */
static int test_two_seconds_advance_twice(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc);
    rtc.ctrl = (uint8_t)MB_RTC_CTRL_RUN;
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    TEST_ASSERT_EQ(2u, rtc.seconds);

    /* One call for two seconds yields the same two increments. */
    mb_rtc_init(&rtc);
    rtc.ctrl = (uint8_t)MB_RTC_CTRL_RUN;
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND * 2u);
    TEST_ASSERT_EQ(2u, rtc.seconds);
    return 0;
}

/* A run that stops mid-second does not round up. */
static int test_mid_second_does_not_round_up(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc);
    rtc.ctrl = (uint8_t)MB_RTC_CTRL_RUN;
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND - 1u);
    TEST_ASSERT_EQ(0u, rtc.seconds);

    rtc.ctrl = 0u; /* stop just before the boundary */
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND * 5u);
    TEST_ASSERT_EQ(0u, rtc.seconds);
    return 0;
}

/* The 24-bit counter wraps at 0xFFFFFF. */
static int test_wraps_at_24_bits(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc);
    rtc.ctrl = (uint8_t)MB_RTC_CTRL_RUN;
    rtc.seconds = 0xFFFFFFu;
    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    TEST_ASSERT_EQ(0u, rtc.seconds);
    return 0;
}

/* An injected value survives the machine reset and keeps ticking. */
static int test_injected_survives_reset(void)
{
    mb_rtc rtc;

    mb_rtc_init(&rtc);
    rtc.seconds = 100u;
    rtc.phase = 12345u;
    mb_rtc_reset(&rtc);
    TEST_ASSERT_EQ(100u, rtc.seconds);
    TEST_ASSERT_EQ(0u, rtc.phase);
    TEST_ASSERT_TRUE((rtc.ctrl & MB_RTC_CTRL_RUN) != 0u);

    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    TEST_ASSERT_EQ(101u, rtc.seconds);
    return 0;
}

/* The BIOS sequence $2008=$02 then $2008|=01 clears and then runs. */
static int test_bios_reset_then_run(void)
{
    mb_rtc rtc;
    uint8_t out = 0u;

    mb_rtc_init(&rtc);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x02u));
    TEST_ASSERT_EQ(0x02u, rtc.ctrl);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(0x02u, out);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x03u));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(0x03u, out);

    mb_rtc_advance(&rtc, MB_CYCLES_PER_SECOND);
    TEST_ASSERT_EQ(1u, rtc.seconds);
    return 0;
}

/* $2009-$200B read and write the little-endian counter; other bytes pass. */
static int test_seconds_registers(void)
{
    mb_rtc rtc;
    uint8_t out = 0u;

    mb_rtc_init(&rtc);
    write_seconds(&rtc, 0x00ABCDu);
    TEST_ASSERT_EQ(0xABCDu, rtc.seconds);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR, &out));
    TEST_ASSERT_EQ(0xCDu, out);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 1u, &out));
    TEST_ASSERT_EQ(0xABu, out);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 2u, &out));
    TEST_ASSERT_EQ(0x00u, out);

    /* The device claims only $2008-$200B. */
    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 3u, &out));
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_rtc_write(&rtc, 0x200Cu, 0u));
    return 0;
}

/* The read/write counters and the last control byte are reported. */
static int test_counters_and_ctrl_last(void)
{
    mb_rtc rtc;
    uint8_t out = 0u;

    mb_rtc_init(&rtc);
    TEST_ASSERT_EQ(0u, rtc.writes);
    TEST_ASSERT_EQ(0u, rtc.reads);
    TEST_ASSERT_EQ(0u, rtc.ctrl_last);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_write(&rtc, MB_RTC_CTRL_ADDR, 0x02u));
    TEST_ASSERT_EQ(1u, rtc.writes);
    TEST_ASSERT_EQ(0x02u, rtc.ctrl_last);
    write_seconds(&rtc, 0x000102u);
    TEST_ASSERT_EQ(4u, rtc.writes);

    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_CTRL_ADDR, &out));
    TEST_ASSERT_EQ(1u, rtc.reads);
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR, &out));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 1u, &out));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 2u, &out));
    TEST_ASSERT_EQ(4u, rtc.reads);

    /* An unclaimed address is a PASS and increments nothing. */
    TEST_ASSERT_EQ(MB_DEV_PASS,
                   mb_rtc_read(&rtc, MB_RTC_SECONDS_ADDR + 3u, &out));
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_rtc_write(&rtc, 0x200Cu, 0u));
    TEST_ASSERT_EQ(4u, rtc.reads);
    TEST_ASSERT_EQ(4u, rtc.writes);

    /* The reset preserves seconds but clears the per-run evidence counters. */
    mb_rtc_reset(&rtc);
    TEST_ASSERT_EQ(0x000102u, rtc.seconds);
    TEST_ASSERT_EQ(0u, rtc.writes);
    TEST_ASSERT_EQ(0u, rtc.reads);
    TEST_ASSERT_EQ(0u, rtc.ctrl_last);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_reset_strobe_clears();
    failures += test_run_disabled_does_not_tick();
    failures += test_one_second_advances_once();
    failures += test_two_seconds_advance_twice();
    failures += test_mid_second_does_not_round_up();
    failures += test_wraps_at_24_bits();
    failures += test_injected_survives_reset();
    failures += test_bios_reset_then_run();
    failures += test_seconds_registers();
    failures += test_counters_and_ctrl_last();

    if (failures != 0) {
        fprintf(stderr, "FAIL: rtc suite had %d failing case(s)\n", failures);
        return 1;
    }
    printf("PASS: RTC reset strobe, run gate, exact one-second advance, "
           "24-bit wrap and register readback\n");
    return 0;
}

TEST_MAIN(run_tests)
