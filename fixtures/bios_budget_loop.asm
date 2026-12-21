; MiniBread synthetic budget-loop BIOS fixture
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image passes the structural identity check and then loops at
; its reset entry, so a stock run reaches cycle_budget_exhausted. It proves
; the budget-stop case that the title-nomination gate must reject.
;
; File: fixtures/bios_budget_loop.bin
; Size: 4096 bytes
;
; Structural identity checks (declared profile):
;   0x0000-0x0001  little-endian word 0x009A (reset entry)
;   0x009A         JRS self-loop
;   0x0E1A-0x0E21  header discriminator (8 bytes)
;   0xFF fill everywhere else
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

0000: 9A 00 ; reset vector, little-endian word -> PC 0x009A
0002: FF ; 0xFF fill to 0x0099 (152 bytes)
009A: F1 FE ; JRS self-loop, 2 bus cycles per iteration
009C: FF ; 0xFF fill to 0x0E19 (3454 bytes)
0E1A: 4E 49 4E 54 45 4E 44 4F ; header discriminator
0E22: FF ; 0xFF fill to the end of the image (478 bytes)
