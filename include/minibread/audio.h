#ifndef MB_AUDIO_H
#define MB_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Declared single-channel square-wave generator.
 *
 * The source is Timer 3: the 16-bit preset at 0x204A/0x204B sets the tone
 * frequency and the 16-bit pivot at 0x204C/0x204D sets the duty cycle. The
 * volume register at 0x2071 selects the amplitude and a nonzero control
 * register at 0x2070 mutes the channel. These are declared profile values
 * (profile.h), not a hardware-verified description of any retail system.
 *
 * Generation is deterministic and integer-only: a fractional accumulator
 * emits exactly round(frames * MB_AUDIO_RATE / MB_FPS) samples over N frames,
 * and an unsigned 32-bit phase accumulator (Q32 cycles) drives the square
 * wave. The module never allocates, reads a host clock or uses floating point.
 *
 * The caller owns the sample buffer. When samples is NULL or the buffer is
 * full, a generated sample is counted and measured but not stored, so a
 * headless run still reports the declared sample count and peak.
 */

typedef struct {
    int16_t *samples;    /* caller-owned buffer, or NULL for a count-only run */
    size_t capacity;     /* samples the buffer can hold */
    size_t count;        /* samples actually stored */
    uint32_t frac_acc;   /* fractional sample accumulator, 0..MB_FPS-1 */
    uint32_t phase;      /* Q32 phase accumulator, 0..UINT32_MAX */
    uint64_t generated;  /* samples generated, stored or not; never wraps */
    int16_t peak;        /* maximum absolute sample emitted */
    bool clipped;        /* a sample reached INT16_MIN or INT16_MAX */
} mb_audio;

/*
 * Bind a caller-owned sample buffer and clear the generator. A NULL buffer or
 * a zero capacity makes every later generated sample count-only.
 */
void mb_audio_init(mb_audio *a, int16_t *samples, size_t capacity);

/*
 * Clear the run state (count, accumulators, generated, peak and clipped) but
 * keep the bound sample buffer and capacity, so a reset preserves the
 * caller's storage across runs. This is a run reset: do not call it per frame,
 * because it also clears frac_acc and phase and the waveform clicks. Use
 * mb_audio_frame_begin at a frame boundary instead.
 */
void mb_audio_reset(mb_audio *a);

/*
 * Begin a new output frame: clear the per-frame cursor (count), peak and
 * clipped, but preserve frac_acc, phase, generated, samples and capacity.
 * Consecutive frames therefore keep waveform continuity and the cumulative
 * generated count. This is the per-frame entry point the consumers share.
 */
void mb_audio_frame_begin(mb_audio *a);

/*
 * Generate one declared frame of samples from the register window. Reads the
 * mute control, volume, Timer 3 preset and pivot from regs. Mute, zero
 * volume or a zero preset emits silence; otherwise the channel emits a
 * square wave with the declared amplitude headroom. Always advances the
 * fractional sample accumulator and the generated count.
 */
void mb_audio_generate(mb_audio *a, const uint8_t *regs);

#endif /* MB_AUDIO_H */
