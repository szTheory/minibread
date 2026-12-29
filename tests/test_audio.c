/*
 * Audio sampler properties: exact sample count, non-silence, bounded
 * amplitude, no clipping, mute/zero-volume/low-line silence, the three volume
 * steps, a mid-frame volume write, 72-frame window statistics, the 4,320-frame
 * window bound, the constant-level negative and determinism.
 *
 * The checks are property-based, never a golden waveform: a correct sampler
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
#define MB_TEST_HALF_FRAME_CYCLES (MB_BUS_CYCLES_PER_FRAME / 2u)

/* A whole 4,320-frame run at the declared sample rate. */
static int16_t big_buffer[MB_AUDIO_MAX_SAMPLES];

/* Drive a speaker-high sampler for one declared frame. */
static void run_frame(mb_audio *a, bool high, uint8_t volume)
{
    mb_audio_advance(a, MB_BUS_CYCLES_PER_FRAME, high, volume, 0x00u);
}

static int test_fractional_count(void)
{
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    /* 22,050/72 = 306.25, so four frames carry exactly 1,225 samples. */
    mb_audio_advance(&audio, 4u * MB_BUS_CYCLES_PER_FRAME, true, 3u, 0x00u);
    TEST_ASSERT_EQ(1225u, audio.generated);
    TEST_ASSERT_EQ(1225u, audio.count);
    return 0;
}

static int test_non_silence_and_bounds(void)
{
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    size_t i;
    int nonzero = 0;

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&audio, 4u * MB_BUS_CYCLES_PER_FRAME, true, 3u, 0x00u);

    TEST_ASSERT_EQ(1225u, audio.count);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.peak);
    TEST_ASSERT_TRUE(!audio.clipped);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_TRUE(buffer[i] >= 0);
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
    size_t i;

    /* Mute: any nonzero control bits 1..0 silence the channel. */
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&audio, 4u * MB_BUS_CYCLES_PER_FRAME, true, 3u, 0x01u);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);

    /* Zero volume. */
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&audio, 4u * MB_BUS_CYCLES_PER_FRAME, true, 0u, 0x00u);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);

    /* A low speaker line is silence, not a negative DC level. */
    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&audio, 4u * MB_BUS_CYCLES_PER_FRAME, false, 3u, 0x00u);
    for (i = 0u; i < audio.count; i++) {
        TEST_ASSERT_EQ(0, buffer[i]);
    }
    TEST_ASSERT_EQ(0, audio.peak);
    return 0;
}

static int test_volume_levels(void)
{
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    run_frame(&audio, true, 0u);
    TEST_ASSERT_EQ(0, audio.peak);

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    run_frame(&audio, true, 1u);
    TEST_ASSERT_EQ(8192, audio.peak);

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    run_frame(&audio, true, 2u);
    TEST_ASSERT_EQ(8192, audio.peak);

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    run_frame(&audio, true, 3u);
    TEST_ASSERT_EQ(16384, audio.peak);
    return 0;
}

/*
 * A mid-frame volume write must change the stream at the sample boundary it
 * falls on, not at the next frame. The same total cycles with volume 3 from
 * the start differs from a run that is silent for half a frame.
 */
static int test_mid_frame_volume_write(void)
{
    int16_t loud[MB_TEST_AUDIO_BUFFER];
    int16_t late[MB_TEST_AUDIO_BUFFER];
    mb_audio a;
    mb_audio b;
    size_t split;
    size_t i;

    mb_audio_init(&a, loud, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&a, MB_BUS_CYCLES_PER_FRAME, true, 3u, 0x00u);

    mb_audio_init(&b, late, MB_TEST_AUDIO_BUFFER);
    mb_audio_advance(&b, MB_TEST_HALF_FRAME_CYCLES, true, 0u, 0x00u);
    split = b.count;
    TEST_ASSERT_TRUE(split > 0u);
    mb_audio_advance(&b, MB_BUS_CYCLES_PER_FRAME - MB_TEST_HALF_FRAME_CYCLES,
                     true, 3u, 0x00u);

    TEST_ASSERT_EQ(a.count, b.count);
    for (i = 0u; i < split; i++) {
        TEST_ASSERT_EQ(0, late[i]);
    }
    TEST_ASSERT_TRUE(late[split] > 0);
    TEST_ASSERT_TRUE(memcmp(loud, late, split * sizeof(int16_t)) != 0);
    return 0;
}

/* Run a square wave (one frame high, one low) and close a window. */
static void run_window(mb_audio *a, uint32_t frames)
{
    uint32_t frame;

    for (frame = 0u; frame < frames; frame++) {
        run_frame(a, (frame % 2u) == 0u, 3u);
        if ((frame + 1u) % MB_AUDIO_WINDOW_FRAMES == 0u) {
            mb_audio_window_close(a);
        }
    }
}

static int test_window_72_frames(void)
{
    mb_audio audio;

    mb_audio_init(&audio, NULL, 0u);
    run_window(&audio, MB_AUDIO_WINDOW_FRAMES);

    TEST_ASSERT_EQ(1u, audio.window_count);
    TEST_ASSERT_EQ((uint64_t)MB_TEST_TONE_SAMPLES,
                   audio.windows[0].samples);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.windows[0].peak);
    TEST_ASSERT_TRUE(audio.windows[0].mean_abs >= MB_AUDIO_AUDIBLE_MEAN_ABS);
    TEST_ASSERT_TRUE(audio.windows[0].zcr > 0u);
    TEST_ASSERT_EQ(0u, audio.windows[0].clip_samples);
    return 0;
}

static int test_constant_high_not_audible(void)
{
    mb_audio audio;
    uint32_t frame;

    mb_audio_init(&audio, NULL, 0u);
    for (frame = 0u; frame < MB_AUDIO_WINDOW_FRAMES; frame++) {
        run_frame(&audio, true, 3u);
    }
    mb_audio_window_close(&audio);

    TEST_ASSERT_EQ(1u, audio.window_count);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.windows[0].peak);
    TEST_ASSERT_TRUE(audio.windows[0].mean_abs >= MB_AUDIO_AUDIBLE_MEAN_ABS);
    /* A constant level never crosses: it is a DC offset, not a tone. */
    TEST_ASSERT_EQ(0u, audio.windows[0].zcr);
    return 0;
}

/*
 * The 4,320-frame session bound: exactly 60 windows, every sample stored, and
 * the derived worst-case buffer is 1,327,320 samples.
 */
static int test_window_60_retained(void)
{
    mb_audio audio;
    uint32_t i;
    uint32_t audible = 0u;

    TEST_ASSERT_EQ(1327320u, MB_AUDIO_MAX_SAMPLES);

    mb_audio_init(&audio, big_buffer, MB_AUDIO_MAX_SAMPLES);
    run_window(&audio, MB_AUDIO_MAX_FRAMES);

    TEST_ASSERT_EQ(60u, audio.window_count);
    TEST_ASSERT_EQ(audio.generated, audio.count);
    TEST_ASSERT_EQ((uint64_t)MB_AUDIO_MAX_SAMPLES, audio.capacity);
    TEST_ASSERT_TRUE(audio.generated > 0u);
    for (i = 0u; i < audio.window_count; i++) {
        TEST_ASSERT_TRUE(audio.windows[i].samples > 0u);
        if (audio.windows[i].mean_abs >= MB_AUDIO_AUDIBLE_MEAN_ABS &&
            audio.windows[i].zcr > 0u) {
            audible++;
        }
    }
    TEST_ASSERT_TRUE(audible > 0u);
    return 0;
}

/*
 * The per-frame cursor verb clears only the per-frame output state: count,
 * peak and clipped. The sample clock, the cumulative generated count, the
 * bound buffer and the window evidence survive, so a consumer that emits one
 * frame per frontend callback keeps waveform continuity.
 */
static int test_frame_begin_continuity(void)
{
    int16_t buffer[MB_TEST_AUDIO_BUFFER];
    mb_audio audio;
    size_t first_count;
    uint64_t frac_acc;
    uint64_t generated;

    mb_audio_init(&audio, buffer, MB_TEST_AUDIO_BUFFER);
    run_frame(&audio, true, 3u);
    first_count = audio.count;
    TEST_ASSERT_EQ(306u, first_count);
    TEST_ASSERT_EQ(MB_AUDIO_AMP, audio.peak);

    frac_acc = audio.frac_acc;
    generated = audio.generated;

    mb_audio_frame_begin(&audio);
    TEST_ASSERT_EQ(0u, audio.count);
    TEST_ASSERT_EQ(0, audio.peak);
    TEST_ASSERT_TRUE(!audio.clipped);
    TEST_ASSERT_EQ(frac_acc, audio.frac_acc);
    TEST_ASSERT_EQ(generated, audio.generated);
    TEST_ASSERT_TRUE(audio.samples == buffer);
    TEST_ASSERT_EQ((size_t)MB_TEST_AUDIO_BUFFER, audio.capacity);

    run_frame(&audio, true, 3u);
    TEST_ASSERT_EQ(306u, audio.count);
    TEST_ASSERT_EQ(612u, audio.generated);
    return 0;
}

static int test_determinism(void)
{
    int16_t first[MB_TEST_AUDIO_BUFFER];
    int16_t second[MB_TEST_AUDIO_BUFFER];
    mb_audio a;
    mb_audio b;
    size_t i;

    mb_audio_init(&a, first, MB_TEST_AUDIO_BUFFER);
    mb_audio_init(&b, second, MB_TEST_AUDIO_BUFFER);
    for (i = 0u; i < 4u; i++) {
        run_frame(&a, (i % 2u) == 0u, 3u);
        run_frame(&b, (i % 2u) == 0u, 3u);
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
    failures += test_mid_frame_volume_write();
    failures += test_window_72_frames();
    failures += test_constant_high_not_audible();
    failures += test_window_60_retained();
    failures += test_frame_begin_continuity();
    failures += test_determinism();

    if (failures != 0) {
        fprintf(stderr, "FAIL: audio suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: audio sample count, non-silence, bounds, silence, volume, "
           "mid-frame write, windows, constant-level negative and "
           "determinism\n");
    return 0;
}

TEST_MAIN(run_tests)
