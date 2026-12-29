# Cycle Units

This page is the tracked authority for every time-valued constant in
`include/minibread/profile.h`. The values are a declared profile, not a
hardware-verified description of any retail system, so no hardware timing
accuracy is claimed.

## The canonical unit

The core uses the **bus cycle** as its one canonical time unit:

- 1 bus cycle = 4 states = 2 clocks.
- 27,778 bus cycles per frame at 72 frames per second is 2,000,016 bus cycles
  per second.
- The retired value `55,556` counted **clocks**, not bus cycles. It gave the
  guest twice the intended instruction budget and is not accepted anywhere in
  source or tests.

`MB_BUS_CYCLES_PER_FRAME` is the single frame unit. `MB_CYCLES_PER_SECOND` is
derived from it, so the two can never disagree. The name `MB_CYCLES_PER_FRAME`
is retired with no alias; the grep gate in the plan and the unit tests reject
it.

## Constant table

| Constant | Value | Unit | Source quality | Consumed by |
|----------|-------|------|----------------|-------------|
| `MB_BUS_CYCLES_PER_FRAME` | 27,778 (`27778u`) | bus cycles per frame | declared profile | `src/machine.c` frame tick, `src/main.c` budget derivation, `src/libretro.c` frame arm, `tests/test_display.c` |
| `MB_CYCLES_PER_SECOND` | `MB_BUS_CYCLES_PER_FRAME * MB_FPS` = 2,000,016 | bus cycles per second | derived | `src/rtc.c` one-second advance, `src/timer256.c` tick phase, `src/machine.c` `advance_devices` |
| `MB_FPS` | 72 (`72u`) | frames per second | declared profile | `src/audio.c` sample accumulator, `src/libretro.c` timing metadata |
| `MB_DEFAULT_CYCLE_BUDGET` | 1,000,000 (`1000000u`) | bus cycles | declared profile | `src/machine.c` default run bound, `src/main.c` usage and default budget |
| `MB_AUDIO_RATE` | 22,050 (`22050u`) | samples per second | declared profile | `src/audio.c` sampler, `src/main.c` WAV header, `src/report.c` |
| `MB_AUDIO_MAX_FRAMES` | 4,320 (`4320u`) | frames | declared profile | `src/main.c` `--audio-out` cap |
| `MB_AUDIO_MAX_SAMPLES` | `22050 * 4320 / 72 + 4320` = 1,327,320 | samples | derived | `src/main.c` sample buffer bound, `tests/test_audio.c` |
| `MB_AUDIO_WINDOW_FRAMES` | 72 (`72u`) | frames per window | declared profile | `src/machine.c` frame tick, `src/report.c` |
| `MB_AUDIO_WINDOW_CAP` | 64 (`64u`) | retained windows | declared profile | `src/audio.c`, `src/report.c` |
| `MB_EEPROM_WRITE_BUSY_BUS_CYCLES` | 4,096 (`4096u`) | bus cycles | declared profile (calibrated from the local title trace) | `src/eeprom.c` write window; `src/machine.c` `advance_devices` advances it per instruction |
| `MB_TIMER3_CLOCK_HZ` | 2,000,000 (`2000000u`) | clocks per second (not bus cycles) | declared profile | `src/ptm.c` OSC3/PST0 tick rate |
| PTM tick rate | OSC select + PST prescaler (OSC3/PST0 = 2 MHz; OSC1/PST0 = 32,768 Hz) | ticks per second | declared profile | `src/ptm.c` `unit_tick_rate` |
| PTM tick | 1 tick per `MB_CYCLES_PER_SECOND / tick_rate` bus cycles | bus cycles per tick | derived from the canonical second | `src/ptm.c` `mb_ptm_advance` |
| Timer 3 sound | `tick_rate / (preset + 1)`; high while `counter <= pivot` | Hz | declared profile | `src/ptm.c` `mb_ptm_speaker` |
| `MB_RTC_SECONDS_ADDR` | 24-bit counter at `0x2009` | seconds, advanced from bus cycles | declared profile | `src/rtc.c`, `src/machine.c` |
| RTC rate | 1 increment per `MB_CYCLES_PER_SECOND` = 2,000,016 bus cycles | bus cycles per second | declared profile | `src/rtc.c` `mb_rtc_advance`, `src/machine.c` `advance_devices` |
| `MB_TIMER256_TICKS_PER_SECOND` | 256 (`256u`) | count increments per second | declared profile (32,768 Hz / 128) | `src/timer256.c` `mb_timer256_advance` |
| 256 Hz timer tick | 1 increment per `MB_CYCLES_PER_SECOND / 256` bus cycles | bus cycles per tick | derived from the canonical second | `src/timer256.c`, `src/machine.c` `timer_raised` |

The EEPROM self-timed write window is the named
`MB_EEPROM_WRITE_BUSY_BUS_CYCLES` (4,096 bus cycles) in
`include/minibread/profile.h`. `advance_devices` in `src/machine.c` advances
it by each instruction's (and exception entry's) cost, so the title's
36-poll loop can complete inside one frame; the retired per-frame tick is
gone. The value is a declared profile value calibrated from the local title
trace and may only be shortened to fit the poll budget.

## Re-baseline record

The unit correction changed the frame boundary and every value derived from it
in one commit:

| Case | Old value (retired) | New value |
|------|---------------------|-----------|
| Frame boundary (`MB_CYCLES_PER_FRAME` → `MB_BUS_CYCLES_PER_FRAME`) | 55,556 clocks | 27,778 bus cycles |
| `MB_CYCLES_PER_SECOND` | 55,556 × 72 = 4,000,032 | 27,778 × 72 = 2,000,016 |
| EEPROM busy window (one frame) | 55,556 cycles | replaced by the named 4,096-bus-cycle window advanced per instruction |
| `tests/test_display.c` budget-precedence comment | 55,556 cycles | 27,778 bus cycles |
| `tests/test_display.c` RTC injection run (80 frames) | 80 × 55,556 = 4,444,480 cycles | 80 × 27,778 = 2,222,240 cycles |

Every test expectation that depends on the frame unit now reads the constant
rather than a literal, so a future change re-baselines through the macro. The
budgets in the RTC and budget-precedence cases still bound the runs correctly;
the frame-boundary assertion in `tests/test_display.c` pins one declared frame
to at least `MB_BUS_CYCLES_PER_FRAME` and less than two frames' worth.

## RTC and 256 Hz timer

Both devices are pure guest-cycle counters advanced by `advance_devices` after
every instruction (and, from plan 06-04, after an exception entry). Neither
reads a host clock or uses floating point.

**RTC ($2008-$200B).** `MB_RTC_CTRL_RESET` (bit 1) is a write-1 reset strobe:
the 0->1 edge clears the seconds counter and the phase accumulator, and the
written byte is stored, so bit 1 reads back as written. This is the declared
readback choice: the BIOS writes `$2008=$02` then `$2008|=01`, which clears and
then runs under this model. `MB_RTC_CTRL_RUN` (bit 0) gates the advance. A
machine reset preserves the injected seconds counter, clears the phase and
re-arms the run bit, so `mb_machine_set_rtc` survives reset.

**256 Hz timer ($2040-$2041).** The count increments `MB_TIMER256_TICKS_PER_SECOND`
(256) times per declared second: `phase += cycles * 256`, and one
`MB_CYCLES_PER_SECOND` of phase is subtracted per tick. The fractional
`2,000,016 / 256 = 7,812.5625` bus cycles per tick are carried in the 64-bit
phase, so one second yields exactly 256 ticks and ten seconds yield exactly
2,560 with the phase back at zero. Count bits 7/6/4/2 raise the 1/2/8/32 Hz
factors (vectors `0x16`/`0x18`/`0x1A`/`0x1C`); `$2040` bit 1 is a write-1 reset
strobe and bit 0 is the run enable. The device starts disabled, so the stock
BIOS init path (which writes `$2040=0`) raises no factor.

## PTM and audio

**PTM ($2018-$204F).** The programmable timer module is one bus device with
three units; each unit's scale/osc pair and 8-byte control/preset/pivot/count
block are declared in `include/minibread/profile.h`. The tick rate is derived
from the OSC select (`PRTF`) and the PST prescaler, and a unit advances only
while TMR1's global oscillator enable for the selected clock is set. The phase
accumulator uses the same `MB_CYCLES_PER_SECOND` relationship as the RTC and
256 Hz timer, so the PTM is deterministic and host-clock-free. The counter
counts down from the preset; an underflow reloads the preset and raises the
underflow factor, and a compare match at the pivot raises the compare factor
without resetting the counter. `MB_BUS_MAX_DEVICES` stays 8 because the whole
PTM range is one device.

**Timer 3 speaker.** The PTM_C speaker line is high while the unit runs, the
preset is nonzero and the counter is at or below the pivot. The declared sound
frequency is `tick_rate / (preset + 1)` and the duty is `pivot / preset`. The
authored 440 Hz, 50% tone is OSC3/PST0 (2 MHz) with preset 4544 and pivot 2272.

**Audio windows.** The sampler emits 22,050 Hz samples per instruction from the
speaker line; a window closes every 72 declared frames, so a 4,320-frame
session yields exactly 60 windows. Each window records its sample count, peak,
integer mean absolute amplitude, level-change (zero-crossing) count, clip count
and clip permille. A constant level has zero level changes, so a DC offset
cannot pass on peak or mean amplitude alone.
