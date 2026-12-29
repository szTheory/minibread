/*
 * 22,050 Hz sampler of the PTM_C speaker line.
 *
 * Provenance: the register addresses (mute 0x2070, volume 0x2071, preset
 * 0x204A/0x204B, pivot 0x204C/0x204D), the 2,000,000 Hz Timer 3 clock and the
 * "Preset = (Timer_Frequency / Sound_Frequency) - 1; Pivot = Preset *
 * Pulse_Width" relationship are community reverse-engineering facts recorded
 * in the Phase 2 research (logicplace.com pm-dev-docs, pokemon-mini.net audio
 * documentation). The timebase itself is the Phase 8 PTM device. No code or
 * table was copied from a reference emulator; the sampler below is an original
 * implementation of the declared profile.
 *
 * The signal is a declared 22,050 Hz signed 16-bit mono square wave sampled
 * from the PTM_C speaker line. The sample clock is a 64-bit accumulator so the
 * per-instruction charge never drifts and no floating point is used.
 */

#include "minibread/audio.h"
#include "minibread/profile.h"

#include <string.h>

/*
 * Map the declared volume bits 1..0 to amplitude. Values 1 and 2 are both the
 * declared 50% step; the profile has no separate 25% or 75% step.
 */
static int16_t amplitude_for_volume(uint8_t volume)
{
    switch (volume & 0x03u) {
    case 1u:
    case 2u:
        return 8192;
    case 3u:
        return (int16_t)MB_AUDIO_AMP;
    default:
        return 0;
    }
}

void mb_audio_init(mb_audio *a, int16_t *samples, size_t capacity)
{
    a->samples = samples;
    a->capacity = capacity;
    mb_audio_reset(a);
}

void mb_audio_reset(mb_audio *a)
{
    a->count = 0u;
    a->frac_acc = 0u;
    a->generated = 0u;
    a->peak = 0;
    a->clipped = false;
    a->win_samples = 0u;
    a->win_peak = 0;
    a->win_abs_sum = 0u;
    a->win_zcr = 0u;
    a->win_prev_level = 0u;
    a->win_have_prev = false;
    a->win_clip_samples = 0u;
    a->window_count = 0u;
    memset(a->windows, 0, sizeof(a->windows));
}

/*
 * Begin a new output frame without restarting the waveform or the window. Only
 * the per-frame output cursor and its statistics are cleared; the sample-clock
 * accumulator, the cumulative generated count, the bound buffer and the window
 * accumulators survive so consecutive frames stay continuous.
 */
void mb_audio_frame_begin(mb_audio *a)
{
    a->count = 0u;
    a->peak = 0;
    a->clipped = false;
}

/*
 * Emit one sample into the bound buffer when there is room, then update the
 * generated count, the amplitude statistics and the current window. A sample is
 * measured even when the buffer is absent or full, so the report is
 * buffer-independent.
 */
static void emit_sample(mb_audio *a, int16_t sample)
{
    uint32_t magnitude;
    uint8_t level;

    if (a->samples != NULL && a->count < a->capacity) {
        a->samples[a->count] = sample;
        a->count++;
    }
    a->generated++;

    magnitude = sample < 0 ? (uint32_t)(-(int32_t)sample) : (uint32_t)sample;
    if (magnitude > (uint32_t)a->peak) {
        a->peak = (int16_t)magnitude;
    }
    if (sample == INT16_MIN || sample == INT16_MAX) {
        a->clipped = true;
    }

    a->win_samples++;
    a->win_abs_sum += magnitude;
    if (magnitude > (uint32_t)a->win_peak) {
        a->win_peak = (int16_t)magnitude;
    }
    if (sample == INT16_MIN || sample == INT16_MAX) {
        a->win_clip_samples++;
    }
    /*
     * Count a level change, not only a sign flip: a unipolar square wave that
     * alternates between the amplitude and silence changes level twice per
     * period, while a constant DC level (high or low) never changes. This is
     * the zero-crossing rate the Phase 9 audio predicate consumes.
     */
    level = sample != 0 ? 1u : 0u;
    if (a->win_have_prev && level != a->win_prev_level) {
        a->win_zcr++;
    }
    a->win_prev_level = level;
    a->win_have_prev = true;
}

void mb_audio_advance(mb_audio *a, uint32_t cycles, bool speaker_high,
                      uint8_t volume, uint8_t ctrl)
{
    int16_t amplitude;
    int16_t sample;

    /*
     * Mute (any low control bit) or zero volume is silence. Otherwise a high
     * speaker line carries the volume-mapped amplitude and a low line is
     * silence, so a stopped timer or a 0% pulse cannot look like a DC offset.
     */
    if ((ctrl & 0x03u) != 0u || (volume & 0x03u) == 0u) {
        amplitude = 0;
    } else {
        amplitude = amplitude_for_volume(volume);
    }
    sample = speaker_high ? amplitude : 0;

    a->frac_acc += (uint64_t)cycles * (uint64_t)MB_AUDIO_RATE;
    while (a->frac_acc >= (uint64_t)MB_CYCLES_PER_SECOND) {
        a->frac_acc -= (uint64_t)MB_CYCLES_PER_SECOND;
        emit_sample(a, sample);
    }
}

void mb_audio_window_close(mb_audio *a)
{
    mb_audio_window *w =
        &a->windows[a->window_count % MB_AUDIO_WINDOW_CAP];

    w->samples = a->win_samples;
    w->peak = a->win_peak;
    w->mean_abs = a->win_samples == 0u
                      ? 0u
                      : (uint32_t)(a->win_abs_sum / a->win_samples);
    w->zcr = a->win_zcr;
    w->clip_samples = a->win_clip_samples;
    w->clip_permille =
        a->win_samples == 0u
            ? 0u
            : (uint32_t)(((uint64_t)a->win_clip_samples * 1000u) /
                         a->win_samples);
    a->window_count++;

    a->win_samples = 0u;
    a->win_peak = 0;
    a->win_abs_sum = 0u;
    a->win_zcr = 0u;
    a->win_prev_level = 0u;
    a->win_have_prev = false;
    a->win_clip_samples = 0u;
}
