; MiniBread authored play_scene cartridge (tile path)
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
; 0x0A (LCD enable | map enable) and writes map entry 0 = 1 at 0x1360. Tile 0
; at 0x2200 is blank, so the zeroed map selects it for every unwritten entry
; and contributes no lit pixels; the single written entry selects tile 1,
; whose first two column bytes are 0x01, lighting exactly (0,0) and (1,0) of
; the 96x64 logical framebuffer.
;
; The tile bytes, the PRC_MAP address and the PRC_MODE bits are declared
; profile values and original synthetic data. The tile format is the cited
; 8x8 1-bpp column-major layout (eight bytes, one per column, LSB = top
; pixel); it is a cited fact, not copied code. The frame-buffer layout is a
; declared profile value, not a hardware-verified claim.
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
21E2: B4 13 ; LD BR,#0x13   2 bus cycles
21E4: B0 01 ; LD A,#0x01   2 bus cycles
21E6: 78 60 ; LD [BR:0x60],A   3 bus cycles -> map entry 0 at 0x1360 = 1
21E8: F1 FF ; JRS self-loop   2 bus cycles
21EA: 00 ; zero fill to 0x21FE (21 bytes); marker cell 0x21FF stays 0x00

; --- Tile graphics: 24 bytes at 0x2200-0x2217, zero-filled to 0x22FF ---
; A tile is eight bytes, one per column, LSB = the top pixel.
2200: 00 00 00 00 00 00 00 00 ; tile 0: blank default for every zero entry
2208: 01 01 00 00 00 00 00 00 ; tile 1: 2 lit pixels at (0,0) and (1,0)
2210: 03 03 00 00 00 00 00 00 ; tile 2: 4 lit pixels at (0,0)..(1,1)
2218: 00 ; zero fill to 0x22FF (232 bytes)

; --- Scene-path bus-cycle accounting ---
; header:      4 + 3 = 7
; scene setup: 2 + 2 + 3 + 2 + 3 + 2 + 3 + 2 + 3 + 2 + 2 + 3 = 29
; total:       7 + 29 = 36 declared bus cycles to the self-loop, then 2 per
;              self-loop iteration until the declared frame boundary renders.
