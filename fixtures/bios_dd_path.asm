; MiniBread synthetic BIOS-path fixture
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image exists only to exercise the D0-DF decoder path and the
; first-fault contract; it is not a firmware image and makes no stock claim
; itself.
;
; File: fixtures/bios_dd_path.bin
; Size: 4096 bytes
;
; Structural identity checks (declared profile):
;   0x0000-0x0001  little-endian word 0x009A (reset entry)
;   0x009A         CE C5 00  LD EP,#0
;   0x009D         B4 20     LD BR,#0x20
;   0x009F         DD 08 02  LD [BR:ll],#nn
;   0x00A2         D9 08 03  OR [BR:ll],#nn
;   0x00A5         DD 08 04  LD [BR:ll],#nn
;   0x00A8         DD 08 05  LD [BR:ll],#nn
;   0x00AB         9F C0     LD SC,#nn -> first unsupported opcode
;   0x0E1A-0x0E21  header discriminator (8 bytes)
;   0xFF fill everywhere else
;
; The D0-DF stores target BR=$20, ll=$08, so the data address is the writable
; register window at 0x2008 and the fixture does not fault on a write. The
; first fault is 0x9F at PC 0x00AB with code bank 1, not 0xDD at 0x009F.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

0000: 9A 00 ; reset vector, little-endian word -> PC 0x009A
0002: FF ; 0xFF fill to 0x0099 (152 bytes)
009A: CE C5 00 ; LD EP,#0   3 bus cycles
009D: B4 20 ; LD BR,#0x20   2 bus cycles
009F: DD 08 02 ; LD [BR:0x08],#0x02   4 bus cycles
00A2: D9 08 03 ; OR [BR:0x08],#0x03   5 bus cycles
00A5: DD 08 04 ; LD [BR:0x08],#0x04   4 bus cycles
00A8: DD 08 05 ; LD [BR:0x08],#0x05   4 bus cycles
00AB: 9F C0 ; LD SC,#0xC0 -> first unsupported opcode (1 byte recorded)
00AD: FF ; 0xFF fill to 0x0E19 (3437 bytes)
0E1A: 4E 49 4E 54 45 4E 44 4F ; header discriminator
0E22: FF ; 0xFF fill to the end of the image (478 bytes)
