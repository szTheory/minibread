# MiniBread

MiniBread is an original portable C emulator project for the Nintendo
Pokémon Mini. The current milestone is the Phase 2 authored-playable preview:
one original cartridge scene renders a known 96x64 frame, changes it through
scripted input, plays a bounded non-silent tone, and writes and reads an
EEPROM value that survives a fresh process.

Build with `make`. Run the unit, integration and planted-fault suites with
`make check` and `make planted-fault-check`, the runner-level scenario with
`make play-scenario`, or everything, including the public-tree and
core-purity gates, with `tools/check.sh` from a full Git checkout.

## Runner

`build/minibread` runs one deterministic machine. The guest clock, bus, CPU
and devices are independent of host files, UI, audio devices and wall time.

```text
build/minibread [--bios PATH] [--cart PATH] [--cycles N] [--frames N]
                [--input PATH] [--save PATH] [--audio-out PATH]
                [--frame-out PATH] [--rtc SECONDS] [--json]
```

- `--bios PATH` loads a 4096-byte BIOS image (default
  `fixtures/bios_reset_witness.bin`).
- `--cart PATH` loads a cartridge image (default `fixtures/reset_witness.min`).
- `--cycles N` sets the cycle budget; the run stops when it is reached. When
  `--frames` is set without `--cycles`, the budget is derived from the frame
  limit (with one frame of headroom) so a long frame run is not cut short.
- `--frames N` stops after N declared frames as a success stop.
- `--input PATH` replays a frame-to-button input script.
- `--save PATH` loads the EEPROM payload before reset and stores it after a
  passing run. The path is always explicit; MiniBread never writes a save
  beside the cartridge or into a derived directory.
- `--frame-out PATH` writes the final 96x64 logical frame as a binary P6 PPM
  (requires `--frames`).
- `--audio-out PATH` writes the collected samples as a 22,050 Hz signed
  16-bit mono RIFF/PCM WAV (requires `--frames`).
- `--rtc SECONDS` injects the initial 24-bit RTC seconds counter.
- `--json` emits the fixed-schema JSON report instead of the human report.

Exit codes are `0` pass, `1` check failure, `2` usage or host-input refusal,
and `3` first guest fault.

## Input script

The input script is one event per line: `<frame> <BUTTON> <down|up>`. Frame
numbers are base-10 and must not decrease; the table holds at most 64 events.
Buttons are the exact uppercase names `A`, `B`, `C`, `UP`, `DOWN`, `LEFT`,
`RIGHT` and `POWER`. Blank lines and lines beginning with `#` are ignored. A
malformed line, unknown button, bad state, decreasing frame or oversized
script is refused with exit 2 before the guest runs. See
`fixtures/play_input.txt` for the authored scene's press/release sequence.

## Artifacts and save

- The PPM frame is the declared logical framebuffer, one RGB triple per pixel,
  top-to-bottom and left-to-right; a lit bit is white and a clear bit is
  black.
- The WAV is canonical little-endian RIFF/PCM, mono, 22,050 Hz, 16-bit.
- The save is the project's versioned `MBSV` container: magic, version,
  payload length, CRC32 and the 8 KiB EEPROM payload. The loader validates
  every field before using the payload; the writer uses a temporary file plus
  rename so an existing save is never truncated in place. A malformed or
  corrupt container is refused rather than repaired. `MBSV` is a MiniBread
  format, not a hardware format.

## Declared profile

All timing, display, audio, EEPROM and RTC values are a declared profile, not
a hardware-verified description of any retail system. The panel cadence is a
declared 72 frames per second, the audio rate is a declared 22,050 Hz, and the
EEPROM busy window, display layout and register bits are declared profile
values. Wall-clock and hardware accuracy are not claimed.

v0.1 is Linux-only; macOS, Windows and Steam Deck claims are gated on the
Phase 3 release artifacts.

No firmware, commercial cartridge images, or personal saves are included.
See `PROVENANCE.md` for the source of documented facts and the fixture
provenance statement.
