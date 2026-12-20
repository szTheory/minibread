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
| `MB_BUS_CYCLES_PER_FRAME` | 27,778 (`27778u`) | bus cycles per frame | declared profile | `src/machine.c` frame tick, `src/main.c` budget derivation, `src/libretro.c` frame arm, `src/eeprom.c` busy window, `tests/test_display.c` |
| `MB_CYCLES_PER_SECOND` | `MB_BUS_CYCLES_PER_FRAME * MB_FPS` = 2,000,016 | bus cycles per second | derived | `src/machine.c` RTC advance |
| `MB_FPS` | 72 (`72u`) | frames per second | declared profile | `src/audio.c` sample accumulator, `src/libretro.c` timing metadata |
| `MB_DEFAULT_CYCLE_BUDGET` | 1,000,000 (`1000000u`) | bus cycles | declared profile | `src/machine.c` default run bound, `src/main.c` usage and default budget |
| `MB_AUDIO_RATE` | 22,050 (`22050u`) | samples per second | declared profile | `src/audio.c` sample generation, `src/main.c` WAV header, `src/report.c` |
| `MB_AUDIO_MAX_FRAMES` | 3,600 (`3600u`) | frames | declared profile | `src/main.c` `--audio-out` cap |
| `MB_AUDIO_MAX_SAMPLES` | derived | samples | derived | `src/main.c` sample buffer bound |
| `MB_TIMER3_CLOCK_HZ` | 2,000,000 (`2000000u`) | clocks per second (not bus cycles) | declared profile | `src/audio.c` Timer 3 tone frequency |
| `MB_RTC_SECONDS_ADDR` | 24-bit counter at `0x2009` | seconds, advanced from bus cycles | declared profile | `src/machine.c` RTC advance |

The EEPROM self-timed write window is one declared frame, so it is
`MB_BUS_CYCLES_PER_FRAME` (27,778) bus cycles in `src/eeprom.c`; it is not a
separate profile constant.

## Re-baseline record

The unit correction changed the frame boundary and every value derived from it
in one commit:

| Case | Old value (retired) | New value |
|------|---------------------|-----------|
| Frame boundary (`MB_CYCLES_PER_FRAME` → `MB_BUS_CYCLES_PER_FRAME`) | 55,556 clocks | 27,778 bus cycles |
| `MB_CYCLES_PER_SECOND` | 55,556 × 72 = 4,000,032 | 27,778 × 72 = 2,000,016 |
| EEPROM busy window (one frame) | 55,556 cycles | 27,778 bus cycles |
| `tests/test_display.c` budget-precedence comment | 55,556 cycles | 27,778 bus cycles |
| `tests/test_display.c` RTC injection run (80 frames) | 80 × 55,556 = 4,444,480 cycles | 80 × 27,778 = 2,222,240 cycles |

Every test expectation that depends on the frame unit now reads the constant
rather than a literal, so a future change re-baselines through the macro. The
budgets in the RTC and budget-precedence cases still bound the runs correctly;
the frame-boundary assertion in `tests/test_display.c` pins one declared frame
to at least `MB_BUS_CYCLES_PER_FRAME` and less than two frames' worth.
