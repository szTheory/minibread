; MiniBread synthetic BIOS delay-loop fixture
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image exists only to exercise the CE/CF subtable, the
; BIOS-path first-byte forms and the first-fault contract; it is not a
; firmware image and makes no stock claim itself.
;
; File: fixtures/bios_delay_loop.bin
; Size: 4096 bytes
;
; The path mirrors the researched stock-BIOS first-fault sequence with
; original operand values. Every store targets the writable register window
; at 0x2008 or the stack page (MB_STACK_PAGE is zero, so the stack is SP).
;
; Structural identity checks (declared profile):
;   0x0000-0x0001  little-endian word 0x009A (reset entry)
;   0x0E1A-0x0E21  header discriminator (8 bytes)
;
;  0x009A  CE C5 00     LD EP,#0
;  0x009D  B4 20        LD BR,#0x20
;  0x009F  DD 08 02     LD [BR:0x08],#0x02
;  0x00A2  D9 08 03     OR [BR:0x08],#0x03
;  0x00A5  DD 08 04     LD [BR:0x08],#0x04
;  0x00A8  DD 08 05     LD [BR:0x08],#0x05
;  0x00AB  9F C0        LD SC,#0xC0
;  0x00AD  CF 6E F0 1F  LD SP,#0x1FF0
;  0x00B1  F2 C5 00     CARL 0x0178 (top + 2 + disp; return address 0x00B4)
;  0x00B4  78 08        LD [BR:0x08],A
;  0x00B6  F2 FA 09     CARL 0x0AB2 (top + 2 + disp; return address 0x00B9)
;
; Subroutine at 0x0178: the CE page-register loads and the CF 16-bit
; transfers the BIOS uses, then RET back to 0x00B4.
;
;  0x0178  B4 20        LD BR,#0x20
;  0x017A  38           XOR A,A
;  0x017B  48           LD B,A
;  0x017C  CE CD        LD EP,A
;  0x017E  CE CE        LD XP,A
;  0x0180  CE CF        LD YP,A
;  0x0182  CF E4        LD HL,BA
;  0x0184  CF E8        LD IX,BA
;  0x0186  CF EC        LD IY,BA
;  0x0188  F8           RET
;
; Delay loop at 0x0AB9/0x0ABA: PUSH IX, AND [BR:0x08],#0x0F, then a long
; DEC IX / JRS NZ loop. IX starts at 0x8000, so a small cycle budget stops
; inside the loop (a device/IRQ wait), never on an unsupported opcode.
;
;  0x0AB2  A2           PUSH IX
;  0x0AB3  D8 08 0F     AND [BR:0x08],#0x0F
;  0x0AB6  C6 00 80     LD IX,#0x8000
;  0x0AB9  9A           DEC IX
;  0x0ABA  E7 FE        JRS NZ,0x0AB9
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
00AB: 9F C0 ; LD SC,#0xC0   3 bus cycles
00AD: CF 6E F0 1F ; LD SP,#0x1FF0   4 bus cycles
00B1: F2 C5 00 ; CARL 0x0178   6 bus cycles
00B4: 78 08 ; LD [BR:0x08],A   3 bus cycles
00B6: F2 FA 09 ; CARL 0x0AB2   6 bus cycles
00B9: FF ; 0xFF fill to 0x0177 (191 bytes)
0178: B4 20 ; LD BR,#0x20   2 bus cycles
017A: 38 ; XOR A,A   2 bus cycles
017B: 48 ; LD B,A   1 bus cycle
017C: CE CD ; LD EP,A   2 bus cycles
017E: CE CE ; LD XP,A   2 bus cycles
0180: CE CF ; LD YP,A   2 bus cycles
0182: CF E4 ; LD HL,BA   2 bus cycles
0184: CF E8 ; LD IX,BA   2 bus cycles
0186: CF EC ; LD IY,BA   2 bus cycles
0188: F8 ; RET   4 bus cycles
0189: FF ; 0xFF fill to 0x0AB1 (2345 bytes)
0AB2: A2 ; PUSH IX   4 bus cycles
0AB3: D8 08 0F ; AND [BR:0x08],#0x0F   5 bus cycles
0AB6: C6 00 80 ; LD IX,#0x8000   3 bus cycles
0AB9: 9A ; DEC IX   2 bus cycles
0ABA: E7 FE ; JRS NZ,0x0AB9   2 bus cycles
0ABC: FF ; 0xFF fill to 0x0E19 (862 bytes)
0E1A: 4E 49 4E 54 45 4E 44 4F ; header discriminator
0E22: FF ; 0xFF fill to the end of the image (478 bytes)
