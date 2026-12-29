#ifndef MB_AUDIO_H
#define MB_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "profile.h"

/*
 * Declared 22,050 Hz sampler of the PTM_C speaker line.
 *
 * The PTM (ptm.h) owns the Timer 3 timebase: it derives the tick rate from the
 * OSC select and the PST prescaler, counts down from the preset and drives the
 * PTM_C speaker line. This module samples that line as guest bus cycles are
 * charged, so a preset, pivot, volume or mute write from an IRQ handler changes
 * the waveform at the next instruction boundary, not at the next frame.
 *
 * The sample clock is a 64-bit accumulator: add cycles * MB_AUDIO_RATE and,
 * while the accumulator is at or above MB_CYCLES_PER_SECOND, subtract and emit
 * the current level. The emitted sample is zero when the control byte's low two
 * bits are nonzero (mute) or the volume is zero; otherwise it is the declared
 * volume-mapped amplitude (0/8192/8192/16384) when the speaker line is high and
 * silence when it is low. A low line is silence, so a 0% pulse and a stopped
 * timer cannot produce a DC offset that looks audible.
 *
 * Generation is deterministic and integer-only: it never allocates, reads a
 * host clock or uses floating point. The caller owns the sample buffer; when
 * the buffer is absent or full a sample is still counted and measured, so a
 * headless run reports the declared sample count and peak.
 *
 * Windows: a closed window records the sample count, peak, integer mean
 * absolute amplitude, zero-crossing count, clip count and clip permille. At
 * most MB_AUDIO_WINDOW_CAP windows are retained; window_count is the total
 * closed, so the report can name the retained count.
 */

typedef struct {
    uint64_t samples;      /* samples in the window */
    int16_t peak;          /* maximum absolute sample */
    uint32_t mean_abs;     /* integer mean absolute amplitude */
    uint32_t zcr;          /* zero-crossing (level-change) count */
    uint32_t clip_samples; /* samples at INT16_MIN or INT16_MAX */
    uint32_t clip_permille;/* clip_samples * 1000 / samples */
} mb_audio_window;

typedef struct {
    int16_t *samples;    /* caller-owned buffer, or NULL for a count-only run */
    size_t capacity;     /* samples the buffer can hold */
    size_t count;        /* samples stored since the last frame_begin */
    uint64_t frac_acc;   /* sample-clock accumulator, 0..MB_CYCLES_PER_SECOND-1 */
    uint64_t generated;  /* samples generated, stored or not; never wraps */
    int16_t peak;        /* maximum absolute sample emitted since frame_begin */
    bool clipped;        /* a sample reached INT16_MIN or INT16_MAX */
    /* Window accumulators. */
    uint64_t win_samples;
    int16_t win_peak;
    uint64_t win_abs_sum;
    uint32_t win_zcr;
    uint8_t win_prev_level; /* 0 low, 1 high */
    bool win_have_prev;
    uint32_t win_clip_samples;
    mb_audio_window windows[MB_AUDIO_WINDOW_CAP];
    uint32_t window_count;  /* total closed windows, retained or not */
} mb_audio;

/*
 * Bind a caller-owned sample buffer and clear the sampler. A NULL buffer or a
 * zero capacity makes every later generated sample count-only.
 */
void mb_audio_init(mb_audio *a, int16_t *samples, size_t capacity);

/*
 * Clear the run state (count, accumulator, generated, peak, clipped and every
 * window) but keep the bound sample buffer and capacity. This is a run reset:
 * do not call it per frame, because it also clears the sample clock and the
 * waveform clicks. Use mb_audio_frame_begin at a frame boundary instead.
 */
void mb_audio_reset(mb_audio *a);

/*
 * Begin a new output frame: clear the per-frame cursor (count), peak and
 * clipped, but preserve the sample-clock accumulator, the cumulative generated
 * count, the bound buffer and the window accumulators. Consecutive frames
 * therefore keep waveform continuity and the window evidence.
 */
void mb_audio_frame_begin(mb_audio *a);

/*
 * Advance the sampler by guest bus cycles at the current speaker level,
 * volume and control bytes. Emits one sample per 22,050 Hz boundary crossed.
 */
void mb_audio_advance(mb_audio *a, uint32_t cycles, bool speaker_high,
                      uint8_t volume, uint8_t ctrl);

/*
 * Close the current window: store its statistics at
 * windows[window_count % MB_AUDIO_WINDOW_CAP], increment window_count and clear
 * the accumulators. A full window array overwrites the oldest entry.
 */
void mb_audio_window_close(mb_audio *a);

#endif /* MB_AUDIO_H */
