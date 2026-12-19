; MiniBread authored play_scene cartridge (tile path, scripted input, tone)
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
; The scene uses the documented PRC tile path and the declared Timer 3 audio
; registers. The entry at 0x21D0 jumps to 0x2220, which first programs the
; audio channel (AUD_CTRL 0x2070 = 0, AUD_VOL 0x2071 = 3, preset 4544 at
; 0x204A/0x204B, pivot 2272 at 0x204C/0x204D), then sets PRC_MAP to 0x2280
; and PRC_MODE to 0x0A (LCD enable | map enable), writes map entry 0 = 1 at
; 0x1360, and polls PRC_RATE (0x2081) and the keypad register (0x2052). When
; the 4-bit frame counter changes it samples keypad bit 0 (A, active-low) and
; writes map entry 0 = 2 while A is held, or 1 after release. Tile 0 is
; blank, tile 1 lights (0,0) and (1,0) and tile 2 lights the 2x2 block
; (0,0)..(1,1).
;
; The keypad register is read-only and active-low: a pressed A reads 0 on bit
; 0. `AND A,#0x01` (22 01) and `CP A,#0x00` (32 00) make the Z flag the
; pressed test: a pressed A makes the AND result 0, so CP sets Z. The CP
; immediate byte 0x00 at cartridge offset 0x15E (address 0x225E) is the single
; controlling byte for the planted_input variant.
;
; The tile bytes, the PRC_MAP address, the PRC_MODE bits and the Timer 3
; preset/pivot values are declared profile values and original synthetic data.
; The tile format is the cited 8x8 1-bpp column-major layout (eight bytes, one
; per column, LSB = top pixel); it is a cited fact, not copied code. The
; audio preset/pivot relationship is the cited Timer 3 square-wave model
; (Preset = Timer_Frequency / Sound_Frequency - 1; Pivot = Preset *
; Pulse_Width). The frame-buffer layout is a declared profile value, not a
; hardware-verified claim. The keypad bit order is the register-table / MAME
; consensus; one community page disagrees on the A/B/C order, and the
; active-low polarity is a cited fact.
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
21D0: F3 4E 00 ; JRL 0x2220   3 bus cycles (0x21D0 + 0x004E + 2)
21D3: 00 ; zero fill to 0x21FE (44 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Scene code: 0x2220-0x226B ---
2220: B4 20 ; LD BR,#0x20   2 bus cycles (register window)
2222: B0 00 ; LD A,#0x00   2 bus cycles
2224: 78 70 ; LD [BR:0x70],A   3 bus cycles -> AUD_CTRL = 0 (unmuted)
2226: B0 03 ; LD A,#0x03   2 bus cycles
2228: 78 71 ; LD [BR:0x71],A   3 bus cycles -> AUD_VOL = 3 (100%)
222A: B0 C0 ; LD A,#0xC0   2 bus cycles
222C: 78 4A ; LD [BR:0x4A],A   3 bus cycles -> preset low = 0xC0
222E: B0 11 ; LD A,#0x11   2 bus cycles
2230: 78 4B ; LD [BR:0x4B],A   3 bus cycles -> preset high = 0x11 (4544)
2232: B0 E0 ; LD A,#0xE0   2 bus cycles
2234: 78 4C ; LD [BR:0x4C],A   3 bus cycles -> pivot low = 0xE0
2236: B0 08 ; LD A,#0x08   2 bus cycles
2238: 78 4D ; LD [BR:0x4D],A   3 bus cycles -> pivot high = 0x08 (2272)
223A: B0 80 ; LD A,#0x80   2 bus cycles
223C: 78 82 ; LD [BR:0x82],A   3 bus cycles -> PRC_MAP low byte 0x80
223E: B0 22 ; LD A,#0x22   2 bus cycles
2240: 78 83 ; LD [BR:0x83],A   3 bus cycles -> PRC_MAP mid byte 0x22
2242: B0 00 ; LD A,#0x00   2 bus cycles
2244: 78 84 ; LD [BR:0x84],A   3 bus cycles -> PRC_MAP high byte 0x00
2246: B0 0A ; LD A,#0x0A   2 bus cycles
2248: 78 80 ; LD [BR:0x80],A   3 bus cycles -> PRC_MODE = LCD | map enable
224A: B4 13 ; LD BR,#0x13   2 bus cycles (shared map-write block)
224C: B0 01 ; LD A,#0x01   2 bus cycles
224E: 78 60 ; LD [BR:0x60],A   3 bus cycles -> map entry 0 at 0x1360 = 1
2250: B4 20 ; LD BR,#0x20   2 bus cycles (poll loop)
2252: 44 81 ; LD A,[BR:0x81]   3 bus cycles -> PRC_RATE frame counter
2254: 22 F0 ; AND A,#0xF0   2 bus cycles
2256: 31 ; CP A,B   2 bus cycles (compare with the last counter)
2257: E6 F8 ; JRS Z,0x2250   2 bus cycles (unchanged: poll again)
2259: 48 ; LD B,A   1 bus cycle (remember the new counter)
225A: 44 52 ; LD A,[BR:0x52]   3 bus cycles -> keypad 0x2052
225C: 22 01 ; AND A,#0x01   2 bus cycles (isolate active-low A)
225E: 32 00 ; CP A,#0x00   2 bus cycles (Z when A is pressed)
2260: E6 03 ; JRS Z,0x2264   2 bus cycles (pressed path)
2262: F1 E7 ; JRS 0x224A   2 bus cycles (released: rewrite entry 0 = 1)
2264: B4 13 ; pressed: LD BR,#0x13   2 bus cycles
2266: B0 02 ; LD A,#0x02   2 bus cycles
2268: 78 60 ; LD [BR:0x60],A   3 bus cycles -> map entry 0 = 2
226A: F1 E5 ; JRS 0x2250   2 bus cycles (back to the poll loop)
226C: 00 ; zero fill to 0x227F (20 bytes)

; --- Tile graphics: 0x2280-0x2297 (PRC_MAP = 0x2280) ---
2280: 00 00 00 00 00 00 00 00 ; tile 0: blank default for every zero entry
2288: 01 01 00 00 00 00 00 00 ; tile 1: 2 lit pixels at (0,0) and (1,0)
2290: 03 03 00 00 00 00 00 00 ; tile 2: 4 lit pixels at (0,0)..(1,1)
2298: 00 ; zero fill to 0x22FF (104 bytes)

; --- Scene-path bus-cycle accounting ---
; header:      4 + 3 = 7
; entry:       3 (JRL 0x2220)
; audio setup: 2 + (2 + 3) * 6 = 32
; display:     (2 + 3) * 4 = 20
; map write:   2 + 2 + 3 = 7
; total:       7 + 3 + 32 + 20 + 7 = 69 declared bus cycles to the poll loop,
;              then 11 per unchanged poll and 21 + 7 (released) or 21 + 9
;              (pressed) per counter-change iteration until the declared
;              frame boundary renders.
