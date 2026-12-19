; MiniBread authored play_scene cartridge (tile path, scripted input)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The scene is
; synthetic evidence only; the declared cycle values are profile bus cycles,
; not a hardware-verified timing claim.
;
; The scene uses the documented PRC tile path. It keeps the Phase 1 header at
; 0x2100-0x21CF and, from 0x21D0, sets PRC_MAP to 0x2200, sets PRC_MODE to
; 0x0A (LCD enable | map enable), writes map entry 0 = 1 at 0x1360, then
; polls PRC_RATE (0x2081) and the keypad register (0x2052). When the 4-bit
; frame counter changes it samples keypad bit 0 (A, active-low) and writes
; map entry 0 = 2 while A is held, or 1 after release. Tile 0 is blank, tile
; 1 lights (0,0) and (1,0) and tile 2 lights the 2x2 block (0,0)..(1,1).
;
; The keypad register is read-only and active-low: a pressed A reads 0 on bit
; 0. `AND A,#0x01` (22 01) and `CP A,#0x00` (32 00) make the Z flag the
; pressed test: a pressed A makes the AND result 0, so CP sets Z. The CP
; immediate byte 0x00 at cartridge offset 0xF7 (address 0x21F7) is the single
; controlling byte for the planted_input variant.
;
; The tile bytes, the PRC_MAP address and the PRC_MODE bits are declared
; profile values and original synthetic data. The tile format is the cited
; 8x8 1-bpp column-major layout (eight bytes, one per column, LSB = top
; pixel); it is a cited fact, not copied code. The frame-buffer layout is a
; declared profile value, not a hardware-verified claim. The keypad bit order
; is the register-table / MAME consensus; one community page disagrees on the
; A/B/C order, and the active-low polarity is a cited fact.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x22FF  read-only   512 bytes (marker cell at 0x21FF)
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 512 bytes, mapped at 0x2100-0x22FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
2108: 00 ; zero fill: IRQ vectors and reserved header to 0x21A3 (156 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21CF (18 bytes)
21D0: B4 20 ; LD BR,#0x20   2 bus cycles
21D2: B0 00 ; LD A,#0x00   2 bus cycles
21D4: 78 82 ; LD [BR:0x82],A   3 bus cycles -> PRC_MAP low byte 0x00
21D6: B0 22 ; LD A,#0x22   2 bus cycles
21D8: 78 83 ; LD [BR:0x83],A   3 bus cycles -> PRC_MAP mid byte 0x22
21DA: B0 00 ; LD A,#0x00   2 bus cycles
21DC: 78 84 ; LD [BR:0x84],A   3 bus cycles -> PRC_MAP high byte 0x00
21DE: B0 0A ; LD A,#0x0A   2 bus cycles
21E0: 78 80 ; LD [BR:0x80],A   3 bus cycles -> PRC_MODE = LCD | map enable
21E2: B4 13 ; LD BR,#0x13   2 bus cycles (shared map-write block)
21E4: B0 01 ; LD A,#0x01   2 bus cycles
21E6: 78 60 ; LD [BR:0x60],A   3 bus cycles -> map entry 0 at 0x1360 = 1
21E8: B4 20 ; LD BR,#0x20   2 bus cycles (poll loop)
21EA: 44 81 ; LD A,[BR:0x81]   3 bus cycles -> PRC_RATE frame counter
21EC: 22 F0 ; AND A,#0xF0   2 bus cycles
21EE: 31 ; CP A,B   2 bus cycles (compare with the last counter)
21EF: E6 F8 ; JRS Z,0x21E8   2 bus cycles (unchanged: poll again)
21F1: 48 ; LD B,A   1 bus cycle (remember the new counter)
21F2: 44 52 ; LD A,[BR:0x52]   3 bus cycles -> keypad 0x2052
21F4: 22 01 ; AND A,#0x01   2 bus cycles (isolate active-low A)
21F6: 32 00 ; CP A,#0x00   2 bus cycles (Z when A is pressed)
21F8: E6 1F ; JRS Z,0x2218   2 bus cycles (pressed path)
21FA: F1 E7 ; JRS 0x21E2   2 bus cycles (released: rewrite entry 0 = 1)
21FC: 00 ; zero fill to 0x21FE (3 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)
2200: 00 00 00 00 00 00 00 00 ; tile 0: blank default for every zero entry
2208: 01 01 00 00 00 00 00 00 ; tile 1: 2 lit pixels at (0,0) and (1,0)
2210: 03 03 00 00 00 00 00 00 ; tile 2: 4 lit pixels at (0,0)..(1,1)
2218: B4 13 ; pressed: LD BR,#0x13   2 bus cycles
221A: B0 02 ; LD A,#0x02   2 bus cycles
221C: 78 60 ; LD [BR:0x60],A   3 bus cycles -> map entry 0 = 2
221E: F1 C9 ; JRS 0x21E8   2 bus cycles (back to the poll loop)
2220: 00 ; zero fill to 0x22FF (224 bytes)

; --- Scene-path bus-cycle accounting ---
; header:      4 + 3 = 7
; scene setup: 2 + 2 + 3 + 2 + 3 + 2 + 3 + 2 + 3 + 2 + 2 + 3 = 29
; total:       7 + 29 = 36 declared bus cycles to the poll loop, then 9 per
;              unchanged poll and 23 per counter-change iteration until the
;              declared frame boundary renders.
