/*
 * Audio generator properties: exact sample count, non-silence, bounded
 * amplitude, no clipping, mute/zero-volume/zero-preset silence, tone
 * frequency by sign changes and determinism.
 *
 * The checks are property-based, never a golden waveform: a correct generator
 * may change its exact sample sequence without failing these tests, but it
 * cannot lose the declared rate, drift the sample count, clip or go silent
 * while enabled.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/audio.h"
#include "minibread/profile.h"
#include "test.h"

#define MB_TEST_AUDIO_BUFFER 4096u
#define MB_TEST_TONE_SAMPLES 22050u

static void clear_regs(uint8_t *regs)
{
    memset(regs, 0, MB_REG_SIZE);
}

/* Set the declared 440 Hz, 50% duty, 100% volume, unmuted register set. */
static void set_440hz(uint8_t *regs)
{
    clear_regs(regs);
    regs[MB_AUD_CTRL_ADDR - MB_REG_BASE] = 0x00u;
    regs[MB_AUD_VOL_ADDR - MB_REG_BASE] = 0x03u;
    regs[MB_TMR3_PRESET_LO_ADDR - MB_REG_BASE] = 0xC0u; /* 4544 = 0x11C0 */
    regs[MB_TMR3_PRESET_HI_ADDR - MB_REG_BASE] = 0x11u;
    regs[MB_TMR3_PIVOT_LO_ADDR - MB_REG_BASE] = 0xE0u;  /* 2272 = 0x08E0 */
    regs[MB_TMR3_PIVOT_HI_ADDR - MB_REG_BASE] = 0x08u;
}

static int test_fractional_count(void)
{
    static const uint32_t expected[4] = { 306u, 612u, 918u, 1225u };
    uint8_t regs[MB_REG_SIZE];
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    size_t frame;

    clear_regs(regs);
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);

    for (frame = 0u; frame < 4u; frame++) {
        mb_audio_generate(&audio, regs);
        TEST_ASSERT_EQ(expected[frame], audio.generated);
    }
    /* 22,050/72 = 306.25, so four frames carry one extra sample. */
    TEST_ASSERT_EQ(1225u, audio.count);
    return 0;
}

static int test_non_silence_and_bounds(void)
{
    uint8_t regs[MB_REG_SIZE];
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    size_t i;
    int nonzero = 0;

    set_440hz(regs);
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    for (i = 0u; i < 4u; i++) {
        mb_audio_generate(&audio, regs);
    }

    TEST_ASSERT_EQ(1225u, audio.count);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.peak);
    TEST_ASSERT_TRUE(!audio.clipped);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_TRUE(buffer[i] >= -MB_AUDIO_AMP);
        TEST_ASSERT_TRUE(buffer[i] <= MB_AUDIO_AMP);
        TEST_ASSERT_TRUE(buffer[i] != INT16_MIN);
        TEST_ASSERT_TRUE(buffer[i] != INT16_MAX);
        if (buffer[i] != 0) {
            nonzero = 1;
        }
    }
    TEST_ASSERT_TRUE(nonzero);
    return 0;
}

static int test_silence_conditions(void)
{
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    uint8_t regs[MB_REG_SIZE];
    size_t i;

    /* Mute: any nonzero control bits 1..0 silence the channel. */
    set_440hz(regs);
    regs[MB_AUD_CTRL_ADDR - MB_REG_BASE] = 0x01u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);

    /* Zero volume. */
    set_440hz(regs);
    regs[MB_AUD_VOL_ADDR - MB_REG_BASE] = 0x00u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);

    /* Zero preset. */
    set_440hz(regs);
    regs[MB_TMR3_PRESET_LO_ADDR - MB_REG_BASE] = 0x00u;
    regs[MB_TMR3_PRESET_HI_ADDR - MB_REG_BASE] = 0x00u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);
    return 0;
}

static int test_volume_levels(void)
{
    uint8_t regs[MB_REG_SIZE];
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;

    set_440hz(regs);
    regs[MB_AUD_VOL_ADDR - MB_REG_BASE] = 0x01u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    TEST_ASSERT_EQ(8192, audio.peak);

    regs[MB_AUD_VOL_ADDR - MB_REG_BASE] = 0x02u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    TEST_ASSERT_EQ(8192, audio.peak);

    regs[MB_AUD_VOL_ADDR - MB_REG_BASE] = 0x03u;
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    TEST_ASSERT_EQ(16384, audio.peak);
    return 0;
}

static int test_tone_frequency(void)
{
    uint8_t regs[MB_REG_SIZE];
    int16_t buffer[MB_TEST_TONE_SAMPLES];
    mb_audio audio;
    uint32_t frame;
    size_t i;
    size_t changes = 0u;

    set_440hz(regs);
    mb_audio_init(&audio, buffer, MB_TEST_TONE_SAMPLES);
    /* 72 frames at 72 fps emit exactly 22,050 samples (one second). */
    for (frame = 0u; frame < MB_FPS; frame++) {
        mb_audio_generate(&audio, regs);
    }
    TEST_ASSERT_EQ(MB_TEST_TONE_SAMPLES, audio.count);

    for (i = 1u; i < audio.count; i++) {
        if ((buffer[i - 1] < 0) != (buffer[i] < 0)) {
            changes++;
        }
    }
    /* A 440 Hz square wave has two sign changes per cycle: 880 +/- 2. */
    TEST_ASSERT_TRUE(changes >= 878u);
    TEST_ASSERT_TRUE(changes <= 882u);
    return 0;
}

/*
 * The per-frame cursor verb clears only the per-frame output state: count,
 * peak and clipped. frac_acc, phase, generated, samples and capacity survive,
 * so two frames separated by frame_begin emit the same combined count as a
 * normal run and the waveform does not restart at a click.
 */
static int test_frame_begin_continuity(void)
{
    uint8_t regs[MB_REG_SIZE];
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    int16_t reference[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    mb_audio normal;
    size_t first_count;
    uint32_t frac_acc;
    uint32_t phase;
    uint64_t generated;

    set_440hz(regs);
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&audio, regs);
    first_count = audio.count;
    TEST_ASSERT_EQ(306u, first_count);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.peak);

    frac_acc = audio.frac_acc;
    phase = audio.phase;
    generated = audio.generated;

    mb_audio_frame_begin(&audio);
    TEST_ASSERT_EQ(0u, audio.count);
    TEST_ASSERT_EQ(0, audio.peak);
    TEST_ASSERT_TRUE(!audio.clipped);
    TEST_ASSERT_EQ(frac_acc, audio.frac_acc);
    TEST_ASSERT_EQ(phase, audio.phase);
    TEST_ASSERT_EQ(generated, audio.generated);
    TEST_ASSERT_TRUE(audio.samples == buffer);
    TEST_ASSERT_EQ((size_t)MB_TEST_AUDIO_BUFFER, audio.capacity);

    mb_audio_generate(&audio, regs);
    TEST_ASSERT_EQ(306u, audio.count);
    TEST_ASSERT_EQ(612u, audio.generated);

    /* A normal two-frame run emits the same combined sample count. */
    mb_audio_init(&normal, reference, MB_TEST_AUDIO_BUFFER);
    mb_audio_generate(&normal, regs);
    mb_audio_generate(&normal, regs);
    TEST_ASSERT_EQ(normal.count, first_count + audio.count);
    TEST_ASSERT_EQ(normal.generated, audio.generated);
    TEST_ASSERT_EQ(normal.frac_acc, audio.frac_acc);
    TEST_ASSERT_EQ(normal.phase, audio.phase);
    return 0;
}

static int test_determinism(void)
{
    uint8_t regs[MB_REG_SIZE];
    int16_t first[MB_TEST_AUDIO_BUFFER];
    int16_t second[MB_TEST_AUDIO_BUFFER];
    mb_audio a;
    mb_audio b;
    size_t i;

    set_440hz(regs);
    mb_audio_init(&a, first, MB_TEST_AUDIO_BUFFER);
    mb_audio_init(&b, second, MB_TEST_AUDIO_BUFFER);
    for (i = 0u; i < 4u; i++) {
        mb_audio_generate(&a, regs);
        mb_audio_generate(&b, regs);
    }
    TEST_ASSERT_EQ(a.count, b.count);
    TEST_ASSERT_MEM_EQ(first, second, a.count * sizeof(int16_t));
    TEST_ASSERT_EQ(a.peak, b.peak);
    TEST_ASSERT_EQ(a.generated, b.generated);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_fractional_count();
    failures += test_non_silence_and_bounds();
    failures += test_silence_conditions();
    failures += test_volume_levels();
    failures += test_tone_frequency();
    failures += test_frame_begin_continuity();
    failures += test_determinism();

    if (failures != 0) {
        fprintf(stderr, "FAIL: audio suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: audio sample count, non-silence, bounds, silence, tone, "
           "frame continuity and determinism\n");
    return 0;
}

TEST_MAIN(run_tests)
