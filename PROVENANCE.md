# Provenance

MiniBread is original code. This file records where documented facts came
from and confirms that no third-party implementation was copied.

## Documented facts

Instruction encodings and bus-cycle counts implemented by the core are
derived from documented facts in the Epson S1C88 Core CPU Manual
(MF658-05, 2001). The "Cycle" column of section 4.3.3 is treated as a
bus-cycle count (section 3.1.1). The declared profile and its register
aliases are recorded in `include/minibread/profile.h` and
`fixtures/reset_witness.asm`.

No manual text or tables were copied into the source. The opcode and cycle
table at the top of `src/cpu.c` is an original summary written for MiniBread,
citing the manual sections each implemented mnemonic comes from.

## Phase 2 documented facts

The Phase 2 display, input, audio, EEPROM, save and RTC models use documented
community facts only:

- **logicplace Pokémon mini Development Documentation** — the memory map and
  RAM layout, the register map, the LCD/PRC registers and tile format, the
  Timer 3 sound registers, the timer and interrupt registers, and the
  EEPROM/I²C transaction.
- **pokemon-mini.net documentation** — the RAM map, PRC behavior, audio
  formulas and volume, the RTC seconds counter, and the cartridge header
  layout.
- **MAME `src/mame/nintendo/pokemini.cpp`** — read only as a cross-check of
  the keypad bit layout; no code, table or implementation was copied.
- **Microchip 24AA64/24FC64/24LC64 datasheet (DS20001189)** — the 32-byte
  page and 5 ms maximum write-cycle facts for the 64 Kbit serial EEPROM.

Only facts were used. The display renderer, input latch, audio generator,
EEPROM target, save container and RTC model are original MiniBread
implementations, and the authored scene is original synthetic data. Where
sources disagree (the cartridge magic, the keypad A/B/C order, the PRC_MODE
enable bits, the tile bit-order wording, the EEPROM page size and the frame
cycle count), `include/minibread/profile.h` declares one value and records
the conflict; every such value is a declared profile assumption, not a
hardware-verified fact.

`fixtures/play_scene.asm` is the reviewed documentation of record for the
authored scene: every byte, address, mnemonic, planted-variant offset and
declared cycle value. The `MBSV` save container is a project file format, not
a hardware format; its layout and validation order are documented in
`include/minibread/save.h`.

## Vendored headers

`vendor/libretro/libretro.h` is the libretro ABI header, vendored unmodified:

- **URL:** https://raw.githubusercontent.com/libretro/libretro-common/0dba3604873f41c37cd166dfb700a335743cc343/include/libretro.h
- **Upstream repository:** https://github.com/libretro/libretro-common
- **Commit:** 0dba3604873f41c37cd166dfb700a335743cc343
- **Date:** 2026-12-16
- **SHA-256:** c514c89581056191046860cba32d5a2ec61d694c7d054f08041cf0720a3c55f9
- **License:** MIT-style; the upstream copyright and permission notice is
  retained unmodified.

The header is vendored byte-for-byte unmodified. No other file from
`libretro-common` is vendored. No implementation was copied: `src/libretro.c`
is an original adapter over the original MiniBread core.

## Phase 5 ISA fact table (clean-room record)

The Phase 5 fact table `tools/isa/s1c88_spec.inc` is an original,
line-oriented expression of functional facts from the Epson S1C88 Core CPU
Manual, MF658-05 (2001), the 226-page Epson manual. The sections used are
1.2, 2.3-2.4, 3.1, 3.3, 3.5, 4.1-4.4 and Appendix A. Section 4.3.3
(pp. 42-58) supplies the encodings, byte lengths, max-mode bus-cycle counts
and flag effects; Appendix A (pp. 195-197) supplies the operation code maps.
Every row carries a citation.

The repository contains no manual text, table layout, PDF, extracted text or
page image. The table is an original expression: it does not reproduce the
manual's page layout, prose, examples or table arrangement. The two
cross-reference disagreements found in the manual are recorded in the table:
`AND [BR:ll],#nn` is D8 in the map and detailed page but DB in the
instruction list (D8 is chosen), and `CALL [hhll]` reads the high byte at
hhll+1 in the table and detail but hhll-1 in the prose (hhll+1 is chosen).
The table header records that the manual's 608 is its type count and that
the cell count is derived by enumerating the 768 cells.

The manual PDF's SHA-256 and a distinctive manual text marker are enforced by
`tools/check-private-content.sh`; `tests/test_private_content.sh` proves the
failing direction with a planted marker. `docs/isa-fact-table-review.md` is
the durable two-reader spot-check record.

MAME and PokeMini were reviewed black-box only for this phase: no source was
read, no code was copied and no table was imported. Their shared lineage
(MAME's `minx` core derives from PokeMini) is recorded as one REF signal,
never as two independent confirmations.

## Behavior and structure review

For the Phase 2 display, input and audio review, PokeMini and SameBoy were
read for behavior and structure only. No code was copied from either project,
and no implementation is derived from them without a documented license and
provenance review.

## Fixtures

Every fixture in `fixtures/` is original, synthetic and redistributable. The
images were authored for MiniBread and contain no proprietary firmware,
retail cartridge image or owner save. `fixtures/reset_witness_bytes.c` and
`fixtures/play_scene_bytes.c` are byte-for-byte mirrors of the tracked
binaries. `fixtures/reset_witness.asm` and `fixtures/play_scene.asm` are the
reviewed documentation of record for every byte, address, mnemonic and cycle.
There are nine `fixtures/planted_*.min` images. Four are 1024-byte variants of
`play_scene.min` (`planted_audio`, `planted_display`, `planted_eeprom`,
`planted_input`) and five are 256-byte variants of `reset_witness.min`
(`planted_budget`, `planted_illegal_access`, `planted_marker_masked`,
`planted_unsupported`, `planted_wrong_marker`). Each variant changes only the
bytes described in its `.asm` documentation of record, and every other byte
matches its base image. `fixtures/planted_unsupported.asm` is the
documentation of record for the migrated 0x7C undefined-cell variant; the
other four 256-byte variants are documented in `fixtures/reset_witness.asm`.
For example, `planted_display.min` changes two bytes:
it zeroes the eight tile-2 bytes based at cartridge offset 0x310, and only the
two nonzero bytes at offsets 0x310 and 0x311 differ from `play_scene.min`.
`fixtures/malformed_save.bin` is an original bad-magic container used to
prove bounded refusal.
