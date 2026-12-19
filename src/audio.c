/*
 * Timer 3 square-wave sample generator.
 *
 * Provenance: the register addresses (mute 0x2070, volume 0x2071, preset
 * 0x204A/0x204B, pivot 0x204C/0x204D), the 2,000,000 Hz timer clock and the
 * "Preset = (Timer_Frequency / Sound_Frequency) - 1; Pivot = Preset *
 * Pulse_Width" relationship are community reverse-engineering facts recorded
 * in the Phase 2 research (logicplace.com pm-dev-docs, pokemon-mini.net audio
 * documentation). No code or table was copied from a reference emulator; the
 * generator below is an original implementation of the declared profile.
 *
 * The signal is a declared 22,050 Hz signed 16-bit mono square wave. The
 * per-frame sample count is exact via a fractional accumulator, and the phase
 * is an unsigned Q32 accumulator so the waveform is deterministic and
 * independent of the host clock.
 */

#include "minibread/audio.h"
#include "minibread/profile.h"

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
    a->phase = 0u;
    a->generated = 0u;
    a->peak = 0;
    a->clipped = false;
}

/*
 * Begin a new output frame without restarting the waveform. Only the
 * per-frame output cursor and its statistics are cleared; the fractional
 * accumulator, the Q32 phase, the cumulative generated count and the bound
 * buffer survive so consecutive frames stay continuous.
 */
void mb_audio_frame_begin(mb_audio *a)
{
    a->count = 0u;
    a->peak = 0;
    a->clipped = false;
    /* frac_acc, phase, generated, samples and capacity are preserved. */
}

/*
 * Emit one sample into the bound buffer when there is room, then update the
 * generated count and the amplitude statistics. A sample is measured even
 * when the buffer is absent or full, so the report is buffer-independent.
 */
static void emit_sample(mb_audio *a, int16_t sample)
{
    uint32_t magnitude;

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
}

void mb_audio_generate(mb_audio *a, const uint8_t *regs)
{
    uint8_t ctrl = regs[MB_AUD_CTRL_ADDR - MB_REG_BASE];
    uint8_t volume = regs[MB_AUD_VOL_ADDR - MB_REG_BASE];
    uint16_t preset =
        (uint16_t)((uint16_t)regs[MB_TMR3_PRESET_LO_ADDR - MB_REG_BASE] |
                   ((uint16_t)regs[MB_TMR3_PRESET_HI_ADDR - MB_REG_BASE]
                    << 8));
    uint16_t pivot =
        (uint16_t)((uint16_t)regs[MB_TMR3_PIVOT_LO_ADDR - MB_REG_BASE] |
                   ((uint16_t)regs[MB_TMR3_PIVOT_HI_ADDR - MB_REG_BASE]
                    << 8));
    int16_t amplitude;
    uint32_t frames;
    uint32_t i;

    /*
     * Exact per-frame sample count: 22,050/72 is not an integer, so carry the
     * remainder forward. N frames therefore emit exactly round(N * 22050/72)
     * samples.
     */
    a->frac_acc += MB_AUDIO_RATE;
    frames = a->frac_acc / MB_FPS;
    a->frac_acc %= MB_FPS;

    if ((ctrl & 0x03u) != 0u || preset == 0u) {
        amplitude = 0;
    } else {
        amplitude = amplitude_for_volume(volume);
    }

    if (amplitude == 0) {
        for (i = 0u; i < frames; i++) {
            emit_sample(a, 0);
        }
        return;
    }

    {
        uint32_t frequency = MB_TIMER3_CLOCK_HZ / ((uint32_t)preset + 1u);
        uint32_t step;
        uint32_t duty_q32;

        /* Clamp to Nyquist so the phase step cannot alias. */
        if (frequency > MB_AUDIO_RATE / 2u) {
            frequency = MB_AUDIO_RATE / 2u;
        }
        step = (uint32_t)(((uint64_t)frequency << 32) / MB_AUDIO_RATE);

        /*
         * Duty is pivot/preset as a Q32 fraction. A pivot at or above the
         * preset is a fully high period; a zero preset never reaches here.
         */
        if (pivot >= preset) {
            duty_q32 = 0xFFFFFFFFu;
        } else {
            duty_q32 =
                (uint32_t)(((uint64_t)pivot << 32) / (uint64_t)preset);
        }

        for (i = 0u; i < frames; i++) {
            int16_t sample =
                (a->phase < duty_q32) ? amplitude : (int16_t)-amplitude;
            emit_sample(a, sample);
            a->phase += step; /* unsigned wrap is the declared phase modulo */
        }
    }
}
