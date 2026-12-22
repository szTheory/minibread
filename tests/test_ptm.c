/*
 * PTM timebase properties: register write-through, live count read, prescaler
 * tick rate (proved end to end through the 22,050 Hz sampler), underflow
 * reload, compare without reset, PTM_C speaker polarity, device PASS ranges,
 * the eight-device bound, and the inaudible pulse-0 / pulse-100 negatives.
 *
 * The tests are property-based and white-box where the counter must be stepped
 * exactly one tick: the unit struct is public, so a test sets phase_l to the
 * last cycle before a tick.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/audio.h"
#include "minibread/bus.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/ptm.h"
#include "test.h"

#define MB_TEST_BIOS_SIZE MB_BIOS_SIZE
#define MB_TEST_CART_SIZE 1024u
#define MB_TEST_TONE_SAMPLES 22050u

static uint8_t test_bios[MB_TEST_BIOS_SIZE];
static uint8_t test_cart[MB_TEST_CART_SIZE];

/* The byte-for-byte C mirror of fixtures/diag_audio_t3.min. */
extern const size_t mb_fixture_diag_audio_t3_size;
extern uint8_t mb_fixture_diag_audio_t3[];

/* The OSC3/PST0 tick rate is 2,000,000 Hz; one tick is one cycle short. */
#define MB_TEST_TICK_PHASE \
    ((uint64_t)MB_CYCLES_PER_SECOND - (uint64_t)MB_CLK_4M / 2u)

static void setup(uint8_t *regs, mb_ptm *p)
{
    memset(regs, 0, MB_REG_SIZE);
    mb_ptm_init(p, regs);
}

/*
 * Configure PTM_C for OSC3 / PST 0, a 16-bit preset and pivot, and run. The
 * TMR1 OSC register carries the OSC3 global enable.
 */
static void config_ptm_c(mb_ptm *p, uint16_t preset, uint16_t pivot)
{
    mb_ptm_write(p, MB_PTM_UNIT0_OSC_ADDR, MB_PTM_OSC3_EN);
    mb_ptm_write(p, MB_PTM_UNIT2_SCALE_ADDR, 0x00u);
    mb_ptm_write(p, MB_PTM_UNIT2_OSC_ADDR, 0x00u);
    mb_ptm_write(p, MB_PTM_UNIT2_BLOCK + MB_PTM_PRE_L_OFF,
                 (uint8_t)(preset & 0xFFu));
    mb_ptm_write(p, MB_PTM_UNIT2_BLOCK + MB_PTM_PRE_H_OFF,
                 (uint8_t)(preset >> 8));
    mb_ptm_write(p, MB_PTM_UNIT2_BLOCK + MB_PTM_PVT_L_OFF,
                 (uint8_t)(pivot & 0xFFu));
    mb_ptm_write(p, MB_PTM_UNIT2_BLOCK + MB_PTM_PVT_H_OFF,
                 (uint8_t)(pivot >> 8));
    mb_ptm_write(p, MB_PTM_UNIT2_BLOCK + MB_PTM_CTRL_L_OFF,
                 (uint8_t)(MB_PTM_CTRL_MODE16 | MB_PTM_CTRL_PTRUN));
}

/* Advance PTM_C exactly one 2 MHz tick. */
static void step_tick(mb_ptm *p, uint16_t *raised)
{
    p->unit[2].phase_l = MB_TEST_TICK_PHASE;
    mb_ptm_advance(p, 1u, false, raised);
}

static uint16_t read_counter(const mb_ptm *p)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;

    (void)mb_ptm_read((void *)p,
                      MB_PTM_UNIT2_BLOCK + MB_PTM_CNT_L_OFF, &lo);
    (void)mb_ptm_read((void *)p,
                      MB_PTM_UNIT2_BLOCK + MB_PTM_CNT_H_OFF, &hi);
    return (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
}

static int test_register_write_through_and_live_count(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    uint16_t raised = 0u;
    uint8_t value = 0u;

    setup(regs, &p);
    config_ptm_c(&p, 10u, 5u);

    /* The mapped register array is the one authority for scale/osc/ctrl/pre. */
    TEST_ASSERT_EQ(MB_PTM_OSC3_EN,
                   regs[MB_PTM_UNIT0_OSC_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(0x00u, regs[MB_PTM_UNIT2_SCALE_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ((MB_PTM_CTRL_MODE16 | MB_PTM_CTRL_PTRUN),
                   regs[MB_PTM_UNIT2_BLOCK + MB_PTM_CTRL_L_OFF - MB_REG_BASE]);
    TEST_ASSERT_EQ(10u, regs[MB_PTM_UNIT2_BLOCK + MB_PTM_PRE_L_OFF -
                            MB_REG_BASE]);
    TEST_ASSERT_EQ(5u, regs[MB_PTM_UNIT2_BLOCK + MB_PTM_PVT_L_OFF -
                            MB_REG_BASE]);
    TEST_ASSERT_EQ(10u, read_counter(&p));

    /* The count bytes read live, not the stale register copy. */
    step_tick(&p, &raised);
    TEST_ASSERT_EQ(9u, read_counter(&p));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_ptm_read(&p, MB_PTM_UNIT2_BLOCK + MB_PTM_CNT_L_OFF,
                               &value));
    TEST_ASSERT_EQ(9u, value);
    return 0;
}

/*
 * Prescaler tick rate: a 440 Hz, 50% duty tone (preset 4544, pivot 2272) at
 * OSC3/PST0 yields about 88 level changes in 0.1 s through the sampler.
 */
static int test_prescaler_tick_rate(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    mb_audio audio;
    int16_t buffer[MB_TEST_TONE_SAMPLES];
    uint32_t i;
    uint32_t changes = 0u;
    uint32_t last_level;

    setup(regs, &p);
    config_ptm_c(&p, 4544u, 2272u);
    mb_audio_init(&audio, buffer, MB_TEST_TONE_SAMPLES);

    for (i = 0u; i < MB_CYCLES_PER_SECOND / 10u; i++) {
        mb_ptm_advance(&p, 1u, false, NULL);
        mb_audio_advance(&audio, 1u, mb_ptm_speaker(&p), 3u, 0x00u);
    }

    last_level = (uint32_t)(buffer[0] != 0);
    for (i = 1u; i < audio.count; i++) {
        uint32_t level = (uint32_t)(buffer[i] != 0);

        if (level != last_level) {
            changes++;
        }
        last_level = level;
    }
    /* 440 Hz for 0.1 s is 44 periods and 88 level changes. */
    TEST_ASSERT_TRUE(changes >= 80u);
    TEST_ASSERT_TRUE(changes <= 96u);
    return 0;
}

static int test_underflow_and_compare(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    uint16_t raised = 0u;
    int i;

    setup(regs, &p);
    config_ptm_c(&p, 10u, 5u);
    TEST_ASSERT_EQ(10u, read_counter(&p));

    /* Five ticks reach the pivot; the compare fires on the next tick. */
    for (i = 0; i < 5; i++) {
        step_tick(&p, &raised);
    }
    TEST_ASSERT_EQ(5u, read_counter(&p));
    TEST_ASSERT_TRUE(raised == 0u);

    /* The tick that starts at the pivot raises compare and does not reset. */
    step_tick(&p, &raised);
    TEST_ASSERT_EQ(4u, read_counter(&p));
    TEST_ASSERT_TRUE((raised & MB_PTM_RAISE_C_COMPARE) != 0u);
    TEST_ASSERT_TRUE((raised & MB_PTM_RAISE_C_UNDERFLOW) == 0u);

    /* Count to zero, then one more tick underflows and reloads the preset. */
    raised = 0u;
    for (i = 0; i < 4; i++) {
        step_tick(&p, &raised);
    }
    TEST_ASSERT_EQ(0u, read_counter(&p));
    raised = 0u;
    step_tick(&p, &raised);
    TEST_ASSERT_EQ(10u, read_counter(&p));
    TEST_ASSERT_TRUE((raised & MB_PTM_RAISE_C_UNDERFLOW) != 0u);
    TEST_ASSERT_TRUE((raised & MB_PTM_RAISE_C_COMPARE) == 0u);
    return 0;
}

static int test_speaker_polarity(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    uint16_t raised = 0u;
    int i;
    int high_ticks = 0;

    /* pivot 0: high for exactly one tick per period, otherwise low. */
    setup(regs, &p);
    config_ptm_c(&p, 10u, 0u);
    TEST_ASSERT_TRUE(!mb_ptm_speaker(&p));
    for (i = 0; i < 10; i++) {
        step_tick(&p, &raised);
        if (mb_ptm_speaker(&p)) {
            high_ticks++;
        }
    }
    /* After ten ticks the counter is 0: the one-tick pulse. */
    TEST_ASSERT_EQ(0u, read_counter(&p));
    TEST_ASSERT_TRUE(mb_ptm_speaker(&p));
    step_tick(&p, &raised);
    TEST_ASSERT_TRUE(!mb_ptm_speaker(&p));
    TEST_ASSERT_EQ(1, high_ticks);

    /* pivot at or above the preset: constant high. */
    setup(regs, &p);
    config_ptm_c(&p, 10u, 10u);
    TEST_ASSERT_TRUE(mb_ptm_speaker(&p));
    for (i = 0; i < 12; i++) {
        step_tick(&p, &raised);
        TEST_ASSERT_TRUE(mb_ptm_speaker(&p));
    }

    /* A zero preset is never high. */
    setup(regs, &p);
    config_ptm_c(&p, 0u, 0u);
    TEST_ASSERT_TRUE(!mb_ptm_speaker(&p));

    /* A stopped unit is never high. */
    setup(regs, &p);
    TEST_ASSERT_TRUE(!mb_ptm_speaker(&p));
    return 0;
}

static int test_device_pass_ranges(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    uint8_t value = 0u;
    uint32_t addr;

    setup(regs, &p);
    for (addr = MB_IRQ_PRIORITY_ADDR; addr <= 0x202Au; addr++) {
        TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_read(&p, addr, &value));
        TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_write(&p, addr, 0x00u));
    }
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_read(&p, MB_TIMER256_CTRL_ADDR,
                                            &value));
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_read(&p, MB_TIMER256_COUNT_ADDR,
                                            &value));
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_read(&p, MB_PTM_BASE - 1u, &value));
    TEST_ASSERT_EQ(MB_DEV_PASS, mb_ptm_read(&p, MB_PTM_BASE + MB_PTM_REG_SIZE,
                                            &value));
    TEST_ASSERT_EQ(MB_DEV_HANDLED,
                   mb_ptm_read(&p, MB_PTM_UNIT2_SCALE_ADDR, &value));
    return 0;
}

static int test_machine_device_bound(void)
{
    mb_machine m;
    mb_device extra;
    size_t i;
    int found_ptm = 0;

    memset(test_bios, 0, sizeof(test_bios));
    test_bios[0] = 0x02u; /* reset vector 0x2102 */
    test_bios[1] = 0x21u;
    memset(test_cart, 0, sizeof(test_cart));

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, test_bios, MB_TEST_BIOS_SIZE,
                                           test_cart, MB_TEST_CART_SIZE));
    TEST_ASSERT_EQ(8u, m.bus.device_count);
    for (i = 0u; i < m.bus.device_count; i++) {
        if (m.bus.devices[i].base == MB_PTM_BASE) {
            found_ptm = 1;
        }
    }
    TEST_ASSERT_TRUE(found_ptm);

    memset(&extra, 0, sizeof(extra));
    extra.base = 0x3000u;
    extra.size = 1u;
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_add_device(&m.bus, &extra));
    TEST_ASSERT_EQ(8u, m.bus.device_count);
    return 0;
}

/*
 * Run PTM_C into the sampler for one declared second (72 frames) in one-cycle
 * steps and close one window. Used by the two inaudible negatives.
 */
static void run_ptm_window(uint16_t preset, uint16_t pivot, mb_audio *audio)
{
    uint8_t regs[MB_REG_SIZE];
    mb_ptm p;
    uint32_t i;

    setup(regs, &p);
    config_ptm_c(&p, preset, pivot);
    mb_audio_init(audio, NULL, 0u);
    for (i = 0u; i < (uint32_t)MB_AUDIO_WINDOW_FRAMES *
                            (uint32_t)MB_BUS_CYCLES_PER_FRAME; i++) {
        mb_ptm_advance(&p, 1u, false, NULL);
        mb_audio_advance(audio, 1u, mb_ptm_speaker(&p), 3u, 0x00u);
    }
    mb_audio_window_close(audio);
}

static int test_inaudible_pulse_negatives(void)
{
    mb_audio pulse0;
    mb_audio pulse100;

    /* 0% pulse: one tick high in 32,768, so the mean energy is negligible. */
    run_ptm_window(32767u, 0u, &pulse0);
    TEST_ASSERT_EQ(1u, pulse0.window_count);
    TEST_ASSERT_TRUE(pulse0.windows[0].mean_abs <
                     MB_AUDIO_ACTIVE_MEAN_ABS);

    /* 100% pulse: a constant high line has no level change at all. */
    run_ptm_window(4544u, 4544u, &pulse100);
    TEST_ASSERT_EQ(1u, pulse100.window_count);
    TEST_ASSERT_EQ(0u, pulse100.windows[0].zcr);
    TEST_ASSERT_TRUE(pulse100.windows[0].mean_abs >=
                     MB_AUDIO_AUDIBLE_MEAN_ABS);
    return 0;
}

/*
 * The authored diag_audio_t3 scene loads as a trimmed image, programs TMR3 and
 * produces one audible 72-frame window with a nonzero zero-crossing count.
 */
static int test_authored_tone_fixture(void)
{
    mb_machine m;

    TEST_ASSERT_EQ(MB_TEST_CART_SIZE, mb_fixture_diag_audio_t3_size);
    memset(test_bios, 0, sizeof(test_bios));
    test_bios[0] = 0x02u; /* reset vector 0x2102 */
    test_bios[1] = 0x21u;
    memcpy(test_cart, mb_fixture_diag_audio_t3, MB_TEST_CART_SIZE);

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, test_bios, MB_TEST_BIOS_SIZE,
                                           test_cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);
    m.frames_limited = true;
    m.frame_limit = MB_AUDIO_WINDOW_FRAMES;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    m.budget = (uint64_t)(MB_AUDIO_WINDOW_FRAMES + 1u) *
               (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    (void)mb_machine_run(&m);

    TEST_ASSERT_EQ(MB_AUDIO_WINDOW_FRAMES, m.frame_index);
    TEST_ASSERT_EQ(1u, m.audio.window_count);
    TEST_ASSERT_TRUE(m.audio.windows[0].samples > 0u);
    TEST_ASSERT_TRUE(m.audio.windows[0].peak > 0);
    TEST_ASSERT_TRUE(m.audio.windows[0].mean_abs >=
                     MB_AUDIO_AUDIBLE_MEAN_ABS);
    TEST_ASSERT_TRUE(m.audio.windows[0].zcr > 0u);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_register_write_through_and_live_count();
    failures += test_prescaler_tick_rate();
    failures += test_underflow_and_compare();
    failures += test_speaker_polarity();
    failures += test_device_pass_ranges();
    failures += test_machine_device_bound();
    failures += test_inaudible_pulse_negatives();
    failures += test_authored_tone_fixture();

    if (failures != 0) {
        fprintf(stderr, "FAIL: PTM suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: PTM write-through, live count, tick rate, underflow, "
           "compare, speaker polarity, PASS ranges, device bound, "
           "inaudible-pulse negatives and the authored tone fixture\n");
    return 0;
}

TEST_MAIN(run_tests)
