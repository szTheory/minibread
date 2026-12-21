; MiniBread authored full-cartridge IRQ slot fixture
;
; Provenance: these are original, synthetic bytes authored for
; MiniBread. They contain no firmware, retail cartridge data, owner
; save or copied material. The image is mostly zero padding and exists
; only to carry a vector-0x16 cartridge slot handler and a reset-slot
; wait routine; it is not a retail image.
; 
; File: fixtures/cart_irq_stub.min
; Size: 524288 bytes (full layout, file offset == cartridge address)
; 
; Header: magic at 0x2100, reset slot at 0x2102, 26 six-byte IRQ slots
; from 0x2108, discriminator at 0x21A4, code/title/2P fields follow.
; The vector-0x16 handler starts at 0x2138 and records the observed
; EP/BR in RAM $1000/$1001, increments a run counter at $1004, writes
; the handler pass byte $A5 at $1002, clears the vector-0x16 factor by
; writing 1 to $2028 bit 5, compares the observed EP/BR with the
; expected values at RAM $1005/$1006, sets A=$A5 / B=$5A when each is
; preserved, restores EP/BR, sets IX=$BEEF and executes RETE.
; 
; The reset slot at 0x2102 jumps to 0x2200, which enables vector 0x16,
; sets the clock group priority, runs the 256 Hz timer, writes the
; expected interrupted EP/BR to RAM $1005/$1006, sets the interrupted
; context to EP=$12/BR=$34 and waits. The expected pair differs from the
; dispatch stub's temporary EP=$00/BR=$20, so a stub that failed to
; restore EP/BR cannot pass. The stock BIOS reaches this slot through its
; own handoff.
;
; Format: four uppercase hex digits, colon, then uppercase hex
; bytes separated by single spaces, then an optional comment.
; Padding is documented as a range on the first line of the range.

0000: 00 ; 0x00 fill to 0x20FF (8448 bytes)
2100: 4D 4E ; magic
2102: CE C4 00 ; reset slot: LD NB,#$00
2105: F3 F9 00 ; JRL $2200  (wait routine)
2108: 00 ; 0x00 fill to 0x2137 (48 bytes)
2138: A5 ; handler: PUSH EP
2139: A4 ; PUSH BR
213A: CE C5 00 ; LD EP,#$00
213D: B4 20 ; LD BR,#$20
213F: CF B4 ; POP A  (A = observed BR)
2141: CF B5 ; POP B  (B = observed EP)
2143: CE D4 01 10 ; LD [$1001],A  (record observed BR)
2147: CE D5 00 10 ; LD [$1000],B  (record observed EP)
214B: CE D0 04 10 ; LD A,[$1004]
214F: 02 01 ; ADD A,#1
2151: CE D4 04 10 ; LD [$1004],A  (run counter)
2155: B0 A5 ; LD A,#$A5
2157: CE D4 02 10 ; LD [$1002],A  (handler pass byte)
215B: DD 28 20 ; LD [BR:0x28],#0x20  (clear vector 0x16 factor)
215E: CE D0 00 10 ; LD A,[$1000]  (observed EP)
2162: 35 05 10 ; CP A,[$1005]  (expected EP)
2165: E7 05 ; JRS NZ,ep_fail
2167: B3 A5 ; LD H,#$A5  (EP preserved)
2169: F1 03 ; JRS ep_done
216B: B3 00 ; ep_fail: LD H,#$00
216D: CE D0 01 10 ; LD A,[$1001]  (observed BR)
2171: 35 06 10 ; CP A,[$1006]  (expected BR)
2174: E7 05 ; JRS NZ,br_fail
2176: B2 5A ; LD L,#$5A  (BR preserved)
2178: F1 03 ; JRS br_done
217A: B2 00 ; br_fail: LD L,#$00
217C: CE D0 01 10 ; LD A,[$1001]
2180: CE C2 ; LD BR,A  (restore BR)
2182: CE D0 00 10 ; LD A,[$1000]
2186: CE CD ; LD EP,A  (restore EP)
2188: 43 ; LD A,H  (EP pass value)
2189: 4A ; LD B,L  (BR pass value)
218A: C6 EF BE ; LD IX,#$BEEF  (done flag)
218D: F9 ; RETE
218E: 00 ; 0x00 fill to 0x21A3 (22 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; header discriminator
21AC: 48 4D 42 45 ; game code
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title
21BC: 32 50 ; 2P
21BE: 00 ; 0x00 fill to 0x21FF (66 bytes)
2200: CE C5 00 ; wait: LD EP,#$00  (page for the RAM writes)
2203: B4 20 ; LD BR,#$20  (register window)
2205: DD 24 20 ; LD [BR:0x24],#0x20  ($2024 bit 5)
2208: DD 21 C0 ; LD [BR:0x21],#0xC0  ($2021 clock group priority 3)
220B: DD 40 01 ; LD [BR:0x40],#0x01  ($2040 run timer)
220E: B0 12 ; LD A,#$12
2210: CE D4 05 10 ; LD [$1005],A  (expected EP = $12)
2214: B0 34 ; LD A,#$34
2216: CE D4 06 10 ; LD [$1006],A  (expected BR = $34)
221A: CE C5 12 ; LD EP,#$12  (interrupted EP)
221D: B4 34 ; LD BR,#$34  (interrupted BR)
221F: 9F 00 ; LD SC,#$00  (I=0)
2221: FF ; wait_loop: NOP
2222: F1 FE ; JRS wait_loop
2224: 00 ; 0x00 fill to 0x7FFFF (515548 bytes)
