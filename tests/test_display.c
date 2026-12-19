/*
 * Display, frame-limit, budget-precedence and RTC assertions.
 *
 * The direct-write scene writes 0x01 to the hardware frame buffer bytes for
 * (0,0) and (1,0). The declared layout puts byte (y/8)*96 + x at 0x1000 with
 * bit (y%8) the pixel at row y, so the two writes must light exactly the two
 * top-left pixels of the 96x64 logical framebuffer.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/display.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart[MB_CART_SIZE];

static int test_direct_copy(void)
{
    uint8_t ram[MB_RAM_SIZE];
    uint8_t regs[MB_REG_SIZE];
    mb_bus bus;
    mb_display display;

    memset(ram, 0, sizeof(ram));
    memset(regs, 0, sizeof(regs));
    mb_bus_init(&bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_RAM_BASE, MB_RAM_SIZE, ram, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_REG_BASE, MB_REG_SIZE, regs, true));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 1u, 0x01u));

    mb_display_init(&display);
    mb_display_render(&display, &bus, regs, false);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, MB_DISPLAY_WIDTH, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, MB_DISPLAY_HEIGHT));
    TEST_ASSERT_EQ(1u, display.frames_rendered);
    return 0;
}

/*
 * Build a machine whose reset vector is 0x2102 and whose cartridge writes
 * 0x01 to 0x1000 and 0x1001, then self-loops. This is the same byte sequence
 * the authored play_scene fixture will carry.
 */
static int build_scene(mb_machine *m)
{
    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));

    /* Reset vector 0x2102, little-endian. */
    bios[0] = 0x02u;
    bios[1] = 0x21u;

    /* 0x2102: LD NB,#0; JRL 0x21D0. */
    cart[0x02] = 0xCEu;
    cart[0x03] = 0xC4u;
    cart[0x04] = 0x00u;
    cart[0x05] = 0xF3u;
    cart[0x06] = 0xC9u;
    cart[0x07] = 0x00u;

    /* 0x21D0: LD BR,#0x10; LD A,#1; LD [BR:0],A; repeat at +1; self-loop. */
    cart[0xD0] = 0xB4u;
    cart[0xD1] = 0x10u;
    cart[0xD2] = 0xB0u;
    cart[0xD3] = 0x01u;
    cart[0xD4] = 0x78u;
    cart[0xD5] = 0x00u;
    cart[0xD6] = 0xB0u;
    cart[0xD7] = 0x01u;
    cart[0xD8] = 0x78u;
    cart[0xD9] = 0x01u;
    cart[0xDA] = 0xF1u;
    cart[0xDB] = 0xFFu;

    if (!mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart, MB_CART_SIZE)) {
        return 1;
    }
    mb_machine_reset(m);
    return 0;
}

static int test_frame_limit(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /* Reset clears the run-boundary fields, so arm them afterwards. */
    m.frames_limited = true;
    m.frame_limit = 1u;
    m.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m.fault.reason);
    TEST_ASSERT_EQ(1u, m.frame_index);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    return 0;
}

static int test_two_frames(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    m.frames_limited = true;
    m.frame_limit = 2u;
    m.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(2u, m.frame_index);
    TEST_ASSERT_EQ(2u, m.display.frames_rendered);

    /* The guest does not change the scene, so the second frame matches. */
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    return 0;
}

static int test_budget_precedence(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /*
     * The budget (1000 cycles) expires long before the first declared frame
     * (55556 cycles), so the cycle budget must win and no frame is rendered.
     */
    m.budget = 1000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, reason);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    TEST_ASSERT_EQ(0u, m.frame_index);
    TEST_ASSERT_EQ(0u, m.display.frames_rendered);
    return 0;
}

static int test_rtc_injection(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /*
     * 80 declared frames exceed one declared second (72 frames), so the RTC
     * advances once from CPU cycles alone. No host clock is involved.
     */
    m.budget = 5000000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(80u, m.frame_index);
    TEST_ASSERT_EQ(1u, m.rtc_seconds);

    /* An injected start survives reset and advances once more from cycles. */
    mb_machine_set_rtc(&m, 100u);
    mb_machine_reset(&m);
    TEST_ASSERT_EQ(100u, m.rtc_seconds);

    m.budget = 5000000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(101u, m.rtc_seconds);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_direct_copy();
    failures += test_frame_limit();
    failures += test_two_frames();
    failures += test_budget_precedence();
    failures += test_rtc_injection();

    if (failures != 0) {
        fprintf(stderr, "FAIL: display suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: direct frame copy, frame limit, budget precedence and RTC\n");
    return 0;
}

TEST_MAIN(run_tests)
