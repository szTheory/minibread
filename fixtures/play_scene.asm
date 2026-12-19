; MiniBread authored play_scene cartridge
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
; The scene is a direct-write display fixture. It keeps the Phase 1 header at
; 0x2100-0x21CF and, from 0x21D0, sets BR to the 0x10 page and writes 0x01 to
; the hardware frame buffer bytes at 0x1000 and 0x1001. The declared profile
; frame-buffer layout is byte (y/8)*96 + x at 0x1000 with bit (y%8) the pixel
; at row y, so the two writes light exactly the pixels (0,0) and (1,0) of the
; 96x64 logical framebuffer. The frame-buffer layout is a declared profile
; value, not a hardware-verified claim. The marker cell at 0x21FF stays 0x00.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x21FF  read-only   256 bytes (marker cell at 0x21FF)
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 256 bytes, mapped at 0x2100-0x21FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
2108: 00 ; zero fill: IRQ vectors and reserved header to 0x21A3 (156 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21CF (18 bytes)
21D0: B4 10 ; LD BR,#0x10   2 bus cycles
21D2: B0 01 ; LD A,#0x01   2 bus cycles
21D4: 78 00 ; LD [BR:0x00],A   3 bus cycles -> hardware frame buffer 0x1000
21D6: B0 01 ; LD A,#0x01   2 bus cycles
21D8: 78 01 ; LD [BR:0x01],A   3 bus cycles -> hardware frame buffer 0x1001
21DA: F1 FF ; JRS self-loop   2 bus cycles
21DC: 00 ; zero fill to 0x21FF (36 bytes); marker cell 0x21FF stays 0x00

; --- Scene-path bus-cycle accounting ---
; header: 4 + 3 = 7
; scene:  2 + 2 + 3 + 2 + 3 = 12
; total:  7 + 12 = 19 declared bus cycles to the first self-loop
