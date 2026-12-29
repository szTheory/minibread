# MiniBread

[![CI](https://github.com/szTheory/minibread/actions/workflows/ci.yml/badge.svg)](https://github.com/szTheory/minibread/actions/workflows/ci.yml)
[![Release](https://github.com/szTheory/minibread/actions/workflows/release.yml/badge.svg)](https://github.com/szTheory/minibread/actions/workflows/release.yml)

MiniBread is an original portable C emulator project for the Nintendo
Pokémon Mini. **v0.2.0-alpha.1** is a pre-release: it boots a retail cartridge
with your own BIOS, with display, sound, input, EEPROM saves and a clock that
stays set. It ships a libretro core and a headless runner. See the
[release notes](docs/releases/v0.2.0-alpha.1.md) for what has and has not been
observed.

Build with `make`. Run the unit, integration and planted-fault suites with
`make check` and `make planted-fault-check`, the runner-level scenario with
`make play-scenario`, or everything, including the public-tree and
core-purity gates, with `tools/check.sh` from a full Git checkout. Releases are
cut with `tools/cut-release.sh`; see [RELEASING.md](RELEASING.md).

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
- `--input PATH` replays a frame-to-button input script (requires `--frames`,
  because frame ticks drive the script).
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

## License

MiniBread's original code is released under the MIT license; see `LICENSE`.
The vendored `vendor/libretro/libretro.h` is MIT-style and keeps its upstream
copyright and permission notice unmodified; its origin is recorded in
`PROVENANCE.md`.

## Trademark

MiniBread is an independent emulator project. It is not affiliated with Nintendo, Creatures, GAME FREAK or The Pokémon Company, and is not endorsed or sponsored by them. No BIOS, ROMs, commercial cartridge images or proprietary assets are included.

## Save story

Two save contracts exist and they are not interchangeable.

- The libretro core exposes the raw 8 KiB EEPROM through
  `RETRO_MEMORY_SAVE_RAM`. The frontend owns the `.srm` path and its lifecycle;
  MiniBread returns the live array and never parses or zeroes it after load.
- The headless runner keeps the versioned `MBSV` container described above,
  with an explicit `--save` path.

Converting between a raw `.srm` and an `MBSV` container is deferred; neither
consumer reads the other's format.

The libretro core draws the panel as the handheld shows it, black on white. The
runner's PPM is a dump of the logical framebuffer, where a lit bit is white.

## Unsupported

The following are unsupported and are not claimed: savestates, cheats,
runahead/rewind, multiplayer, shake input, a host-wall-clock RTC (the clock
pauses while the core is closed), and general cartridge compatibility. Running
a retail cartridge needs your own BIOS. Windows, macOS and Steam Deck support
are not claimed; those claims stay gated on exact release artifacts.

## Evidence

Published results use the closed evidence classes `SYN`, `REF`, `HW` and
`FRONTEND`. A harness pass is `SYN`; a skipped or unrun check is recorded as
`NOT RUN`, never as `PASS`. Every published sentence is tied to an artifact
hash, host, command, observed result and limit in `CLAIMS.md`.

## Determinism

The determinism claim is narrow: for a fixed frame count and input script,
guest state, delivered frames and sample counts are identical across runs.
Frontend pacing, resampling, presentation and input latency are frontend-owned
and unclaimed. The audio `clipped` flag cannot trip at the declared 16384
amplitude, so it is not used as a claim.
