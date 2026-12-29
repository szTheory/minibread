; MiniBread authored BIOS handoff fixture
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. These images are original, synthetic
; bytes authored for MiniBread. They contain no firmware, retail cartridge
; data or owner save.
;
; File: fixtures/bios_handoff.bin
; Size: 4096 bytes
;
; Purpose: prove the authored BIOS path reaches the $2102 cartridge handoff
; from reset. The relative-branch base is the manual rule
; instruction top + (length - 1) + displacement: the delay loop's JRS NZ
; must branch back to DEC IX, not to itself. The JRL then composes $2102.
;
; Structural identity checks (declared profile):
;   0x0000-0x0001  little-endian word 0x009A (reset entry)
;   0x0E1A-0x0E21  header discriminator (8 bytes, "NINTENDO")
;
;  0x009A  C6 02 00     LD IX,#0x0002   3 bus cycles
;  0x009D  9A           DEC IX          2 bus cycles
;  0x009E  E7 FE        JRS NZ,0x009D   2 bus cycles (top + 1 + 0xFE)
;  0x00A0  F3 60 20     JRL 0x2102      3 bus cycles (top + 2 + 0x2060)
;
; The loop decrements IX twice: the first DEC leaves Z=0 and the JRS is
; taken; the second leaves Z=1 and the JRS falls through to the JRL. Under
; the retired post-instruction base the JRS would target itself (0x009E) and
; the run would never reach $2102. Under the manual base it targets 0x009D.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

0000: 9A 00 ; reset vector, little-endian word -> PC 0x009A
0002: FF ; 0xFF fill to 0x0099 (152 bytes)
009A: C6 02 00 ; LD IX,#0x0002   3 bus cycles
009D: 9A ; DEC IX   2 bus cycles
009E: E7 FE ; JRS NZ,0x009D   2 bus cycles (top + 1 + 0xFE)
00A0: F3 60 20 ; JRL 0x2102   3 bus cycles (top + 2 + 0x2060)
00A3: FF ; 0xFF fill to 0x0E19 (3447 bytes)
0E1A: 4E 49 4E 54 45 4E 44 4F ; header discriminator
0E22: FF ; 0xFF fill to the end of the image (478 bytes)
