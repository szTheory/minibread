; MiniBread authored BIOS IRQ dispatch-stub fixture
;
; Provenance: these are original, synthetic bytes authored for
; MiniBread. They contain no firmware, retail cartridge data, owner
; save or copied material. The image exists only to exercise the BIOS
; IRQ dispatch stub and the vector-0x16 cartridge slot; it is not a
; firmware image and makes no stock claim itself.
; 
; File: fixtures/bios_irq_stub.bin
; Size: 4096 bytes
; 
; Structural identity checks (declared profile):
;   0x0000-0x0001  little-endian word 0x009A (reset entry)
;   0x0016-0x0017  vector 0x16 -> 0x0200 (read-only image offset)
;   0x0E1A-0x0E21  header discriminator
; 
; Init sets EP=$12 and BR=$34 (the interrupted context), writes the
; expected values to RAM $1005/$1006, enables vector 0x16 in $2024
; bit 5, sets the clock group priority in $2021 bits 7-6 to 3, runs
; the 256 Hz timer at $2040 bit 0, clears I in SC, and waits.
; 
; The stub at 0x0200 is PUSH EP; PUSH BR; EP=0; BR=$20; read $2001;
; test bit 5; POP BR; POP EP; JRL $2138. The handler sets IX=$BEEF
; after restoring EP/BR; the wait loop then checks EP=$12/BR=$34 and
; writes a $5A pass marker (or $EE fail) to RAM $1FFF via the stack.
;
; Format: four uppercase hex digits, colon, then uppercase hex
; bytes separated by single spaces, then an optional comment.
; Padding is documented as a range on the first line of the range.

0000: 9A 00 ; reset vector -> 0x009A
0002: FF ; 0xFF fill to 0x0015 (20 bytes)
0016: 00 02 ; vector 0x16 -> 0x0200 (read-only image offset)
0018: FF ; 0xFF fill to 0x0099 (130 bytes)
009A: CE C5 00 ; LD EP,#$00  (EP=0 to write RAM and registers)
009D: B0 12 ; LD A,#$12
009F: CE D4 05 10 ; LD [$1005],A  (expected interrupted EP)
00A3: B0 34 ; LD A,#$34
00A5: CE D4 06 10 ; LD [$1006],A  (expected interrupted BR)
00A9: B4 20 ; LD BR,#$20
00AB: DD 24 20 ; LD [BR:0x24],#0x20  ($2024 bit 5 enables vector 0x16)
00AE: DD 21 C0 ; LD [BR:0x21],#0xC0  ($2021 bits 7-6 clock group priority 3)
00B1: DD 40 01 ; LD [BR:0x40],#0x01  ($2040 bit 0 runs the 256 Hz timer)
00B4: 9F 00 ; LD SC,#$00  (I=0)
00B6: CE C5 12 ; LD EP,#$12  (interrupted EP)
00B9: B4 34 ; LD BR,#$34  (interrupted BR)
00BB: CF 6E 00 20 ; LD SP,#$2000
00BF: FF ; wait: NOP
00C0: D6 EF BE ; CP IX,#$BEEF  (handler sets IX as the done flag)
00C3: E7 FB ; JRS NZ,wait
00C5: CE C9 ; LD A,EP
00C7: 32 12 ; CP A,#$12
00C9: E7 11 ; JRS NZ,fail
00CB: CE C0 ; LD A,BR
00CD: 32 34 ; CP A,#$34
00CF: E7 0B ; JRS NZ,fail
00D1: B0 5A ; LD A,#$5A  (pass marker)
00D3: CF B0 ; PUSH A
00D5: CF B4 ; POP A  (leaves $5A at $1FFF)
00D7: 43 ; LD A,H  (restore the handler's EP pass value)
00D8: 4A ; LD B,L  (restore the handler's BR pass value)
00D9: CE AE ; HALT
00DB: B0 EE ; fail: LD A,#$EE  (distinct fail marker)
00DD: CF B0 ; PUSH A
00DF: CF B4 ; POP A
00E1: B0 00 ; LD A,#$00  (fail pass value)
00E3: B1 00 ; LD B,#$00
00E5: CE AE ; HALT
00E7: FF ; 0xFF fill to 0x01FF (281 bytes)
0200: A5 ; stub: PUSH EP
0201: A4 ; PUSH BR
0202: CE C5 00 ; LD EP,#$00
0205: B4 20 ; LD BR,#$20
0207: 44 01 ; LD A,[BR:0x01]  (read $2001)
0209: 22 20 ; AND A,#$20  (test bit 5)
020B: E6 03 ; JRS Z,restore
020D: CE AE ; HALT  (bit 5 set is unexpected here)
020F: AC ; restore: POP BR
0210: AD ; POP EP
0211: F3 25 1F ; JRL $2138  (vector-0x16 cartridge slot)
0214: FF ; 0xFF fill to 0x0E19 (3078 bytes)
0E1A: 4E 49 4E 54 45 4E 44 4F ; header discriminator
0E22: FF ; 0xFF fill to 0x0FFF (478 bytes)
