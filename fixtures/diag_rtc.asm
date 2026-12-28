; MiniBread authored RTC enable/reset, counter and saved-timestamp probe (diag_rtc)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; This image is original, synthetic bytes authored for MiniBread. It contains
; no firmware, retail cartridge data or owner save. It is synthetic evidence
; only; the declared cycle values are profile bus cycles, not a
; hardware-verified timing claim.
;
; The probe enters at 0x2102 (the declared reset vector). It writes $2008 = $02
; then $2008 = $03 to reset and run the guest-cycle RTC, burns more than
; 2,000,016 guest bus cycles so the 24-bit seconds counter advances, and reads
; $2009-$200B into a RAM payload. It then builds the ten-byte timestamp block
; at $1FF6-$1FFF: the three RTC seconds bytes, five synthetic date/time bytes
; and a sub-second byte, then a checksum at $1FFF. The declared checksum rule
; is (sum of the first nine bytes) & 0xFF. The block is written to the EEPROM
; through the $2060/$2061 I2C bit-bang (START, $A0, $1F, $F6, ten bytes, STOP)
; and the probe polls $A0 up to 36 times until ACK. The core does not validate
; the layout; the timestamp decode lives in tests/test_eeprom_slots.c.
;
; The I2C helper block at 0x2200-0x244A (read_byte, send_byte, START, STOP,
; read_at, write_page, poll_ready and write_payload) is byte-identical to the
; authored diag_eeprom scene. Only the top-level flow at 0x22B4 differs.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x24FF  read-only  1024 bytes (marker cell at 0x21FF)
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 1024 bytes, mapped at 0x2100-0x24FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: F3 B0 01 ; JRL start (0x22B4)
2105: 00 ; zero fill to 0x21A3 (159 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator at offset 0xA4
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21FE (65 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Code and data ---
2200: B4 20 ; LD BR,#hh
2202: B1 00 ; LD B,#nn
2204: B2 08 ; LD L,#nn
2206: B0 08 ; LD A,#nn
2208: 78 61 ; LD [BR:ll],A
220A: 44 61 ; LD A,[BR:ll]
220C: 22 04 ; AND A,#nn
220E: E6 07 ; JRS Z,rr
2210: 41 ; LD A,B
2211: 00 ; ADD A,A
2212: 48 ; LD B,A
2213: 81 ; INC B
2214: F1 04 ; JRS rr
2216: 41 ; LD A,B
2217: 00 ; ADD A,A
2218: 48 ; LD B,A
2219: B0 00 ; LD A,#nn
221B: 78 61 ; LD [BR:ll],A
221D: 8A ; DEC L
221E: E7 E7 ; JRS NZ,rr
2220: F8 ; RET -
2221: B4 20 ; LD BR,#hh
2223: B0 0C ; LD A,#nn
2225: 78 60 ; LD [BR:ll],A
2227: B2 08 ; LD L,#nn
2229: 41 ; LD A,B
222A: 00 ; ADD A,A
222B: 48 ; LD B,A
222C: E5 05 ; JRS NC,rr
222E: B0 04 ; LD A,#nn
2230: F1 03 ; JRS rr
2232: B0 00 ; LD A,#nn
2234: 78 61 ; LD [BR:ll],A
2236: 2A 08 ; OR A,#nn
2238: 78 61 ; LD [BR:ll],A
223A: 8A ; DEC L
223B: E7 ED ; JRS NZ,rr
223D: B0 00 ; LD A,#nn
223F: 78 61 ; LD [BR:ll],A
2241: B0 08 ; LD A,#nn
2243: 78 60 ; LD [BR:ll],A
2245: B0 08 ; LD A,#nn
2247: 78 61 ; LD [BR:ll],A
2249: 44 61 ; LD A,[BR:ll]
224B: 22 04 ; AND A,#nn
224D: 50 ; LD L,A
224E: B0 00 ; LD A,#nn
2250: 78 61 ; LD [BR:ll],A
2252: 42 ; LD A,L
2253: F8 ; RET -
2254: B4 20 ; LD BR,#hh
2256: B0 0C ; LD A,#nn
2258: 78 60 ; LD [BR:ll],A
225A: B0 0C ; LD A,#nn
225C: 78 61 ; LD [BR:ll],A
225E: B0 08 ; LD A,#nn
2260: 78 61 ; LD [BR:ll],A
2262: F8 ; RET -
2263: B4 20 ; LD BR,#hh
2265: B0 0C ; LD A,#nn
2267: 78 60 ; LD [BR:ll],A
2269: B0 00 ; LD A,#nn
226B: 78 61 ; LD [BR:ll],A
226D: B0 08 ; LD A,#nn
226F: 78 61 ; LD [BR:ll],A
2271: B0 0C ; LD A,#nn
2273: 78 61 ; LD [BR:ll],A
2275: F8 ; RET -
2276: F3 DC FF ; JRL qqrr
2279: F8 ; RET -
227A: F3 E7 FF ; JRL qqrr
227D: F8 ; RET -
227E: F3 A1 FF ; JRL qqrr
2281: F8 ; RET -
2282: F3 7C FF ; JRL qqrr
2285: F8 ; RET -
2286: F0 EF ; CARS rr
2288: B1 A0 ; LD B,#nn
228A: F0 F3 ; CARS rr
228C: B4 15 ; LD BR,#hh
228E: 44 10 ; LD A,[BR:ll]
2290: B4 20 ; LD BR,#hh
2292: 48 ; LD B,A
2293: F0 EA ; CARS rr
2295: B4 15 ; LD BR,#hh
2297: 44 11 ; LD A,[BR:ll]
2299: B4 20 ; LD BR,#hh
229B: 48 ; LD B,A
229C: F0 E1 ; CARS rr
229E: F0 B5 ; CARS rr
22A0: B1 A1 ; LD B,#nn
22A2: F0 DB ; CARS rr
22A4: F0 DD ; CARS rr
22A6: B0 0C ; LD A,#nn
22A8: 78 61 ; LD [BR:ll],A
22AA: B0 00 ; LD A,#nn
22AC: 78 61 ; LD [BR:ll],A
22AE: F0 CB ; CARS rr
22B0: 41 ; LD A,B
22B1: 3A 00 ; preserve wire byte
22B3: F8 ; RET -
22B4: CF 6E 00 1F ; LD SP,#mmnn SP = 0x1F00
22B8: B4 15 ; LD BR,#hh RAM page for the payload and the poll counter
22BA: B0 00 ; LD A,#nn
22BC: 78 01 ; LD [BR:ll],A boot path = 0
22BE: 78 02 ; LD [BR:ll],A status = 0
22C0: B4 20 ; LD BR,#hh RTC page
22C2: B0 02 ; LD A,#nn $2008 = $02 resets the counter and phase
22C4: 78 08 ; LD [BR:ll],A write the reset strobe
22C6: B0 03 ; LD A,#nn $2008 = $03 arms run after the reset edge
22C8: 78 08 ; LD [BR:ll],A write the run control byte
22CA: B1 08 ; LD B,#nn outer delay count: 8 x 255 x 255 x ~4 cycles > 2,000,016
22CC: B2 FF ; LD L,#nn mid delay count
22CE: B0 FF ; LD A,#nn inner delay count
22D0: 88 ; DEC A burn guest cycles so the RTC advances one second
22D1: E7 FE ; JRS NZ,rr
22D3: 8A ; DEC L
22D4: E7 F9 ; JRS NZ,rr
22D6: 89 ; DEC B
22D7: E7 F4 ; JRS NZ,rr
22D9: B4 20 ; LD BR,#hh RTC page
22DB: 44 09 ; LD A,[BR:ll] seconds low byte
22DD: B4 15 ; LD BR,#hh payload page
22DF: 78 50 ; LD [BR:ll],A timestamp seconds byte 0
22E1: B4 20 ; LD BR,#hh RTC page
22E3: 44 0A ; LD A,[BR:ll] seconds middle byte
22E5: B4 15 ; LD BR,#hh payload page
22E7: 78 51 ; LD [BR:ll],A timestamp seconds byte 1
22E9: B4 20 ; LD BR,#hh RTC page
22EB: 44 0B ; LD A,[BR:ll] seconds high byte
22ED: B4 15 ; LD BR,#hh payload page
22EF: 78 52 ; LD [BR:ll],A timestamp seconds byte 2
22F1: B0 1A ; LD A,#nn synthetic year (26)
22F3: 78 53 ; LD [BR:ll],A timestamp byte 3
22F5: B0 0C ; LD A,#nn synthetic month (12)
22F7: 78 54 ; LD [BR:ll],A timestamp byte 4
22F9: B0 15 ; LD A,#nn synthetic day (21)
22FB: 78 55 ; LD [BR:ll],A timestamp byte 5
22FD: B0 0A ; LD A,#nn synthetic hour (10)
22FF: 78 56 ; LD [BR:ll],A timestamp byte 6
2301: B0 1E ; LD A,#nn synthetic minute (30)
2303: 78 57 ; LD [BR:ll],A timestamp byte 7
2305: B0 00 ; LD A,#nn synthetic sub-second (0)
2307: 78 58 ; LD [BR:ll],A timestamp byte 8
2309: B0 00 ; LD A,#nn checksum accumulator
230B: 04 50 ; ADD A,[BR:ll] sum the nine timestamp bytes; ADD A wraps modulo 256
230D: 04 51 ; ADD A,[BR:ll]
230F: 04 52 ; ADD A,[BR:ll]
2311: 04 53 ; ADD A,[BR:ll]
2313: 04 54 ; ADD A,[BR:ll]
2315: 04 55 ; ADD A,[BR:ll]
2317: 04 56 ; ADD A,[BR:ll]
2319: 04 57 ; ADD A,[BR:ll]
231B: 04 58 ; ADD A,[BR:ll]
231D: 78 59 ; LD [BR:ll],A timestamp byte 9 = (sum of bytes 0-8) & 0xFF
231F: B0 1F ; LD A,#nn timestamp address high = $1F
2321: 78 10 ; LD [BR:ll],A store the high address
2323: B0 F6 ; LD A,#nn timestamp address low = $F6
2325: 78 11 ; LD [BR:ll],A store the low address
2327: B0 0A ; LD A,#nn ten timestamp bytes
2329: 78 12 ; LD [BR:ll],A store the count
232B: C6 50 15 ; LD IX,#mmnn payload base in RAM
232E: F0 11 ; CARS rr CARS to the write trampoline (8-bit range)
2330: F0 13 ; CARS rr CARS to the poll trampoline (8-bit range)
2332: B4 15 ; LD BR,#hh RAM page
2334: 44 02 ; LD A,[BR:ll] read the poll result
2336: 32 00 ; CP A,#nn 0 = ACK
2338: E7 05 ; JRS NZ,rr a timeout leaves status 5
233A: B0 A5 ; LD A,#nn status = success
233C: 78 02 ; LD [BR:ll],A record success
233E: F1 FF ; JRS rr idle until the runner's frame or cycle limit
2340: F3 E8 00 ; JRL qqrr trampoline: JRL write_payload (START, $A0, $1F, $F6, ten bytes, STOP)
2343: F8 ; RET -
2344: F3 BB 00 ; JRL qqrr trampoline: JRL poll_ready ($A0 up to 36 times until ACK)
2347: F8 ; RET -
2348: 00 ; zero fill to 2381 (58 bytes)
2382: B4 20 ; LD BR,#hh
2384: B0 0C ; LD A,#nn
2386: 78 60 ; LD [BR:ll],A
2388: B0 0C ; LD A,#nn
238A: 78 61 ; LD [BR:ll],A
238C: B0 08 ; LD A,#nn
238E: 78 61 ; LD [BR:ll],A
2390: F8 ; RET -
2391: B4 20 ; LD BR,#hh
2393: B0 0C ; LD A,#nn
2395: 78 60 ; LD [BR:ll],A
2397: B0 00 ; LD A,#nn
2399: 78 61 ; LD [BR:ll],A
239B: B0 08 ; LD A,#nn
239D: 78 61 ; LD [BR:ll],A
239F: B0 0C ; LD A,#nn
23A1: 78 61 ; LD [BR:ll],A
23A3: F8 ; RET -
23A4: B4 20 ; LD BR,#hh
23A6: B0 0C ; LD A,#nn
23A8: 78 60 ; LD [BR:ll],A
23AA: B2 08 ; LD L,#nn
23AC: 41 ; LD A,B
23AD: 00 ; ADD A,A
23AE: 48 ; LD B,A
23AF: E5 05 ; JRS NC,rr
23B1: B0 04 ; LD A,#nn
23B3: F1 03 ; JRS rr
23B5: B0 00 ; LD A,#nn
23B7: 78 61 ; LD [BR:ll],A
23B9: 2A 08 ; OR A,#nn
23BB: 78 61 ; LD [BR:ll],A
23BD: 8A ; DEC L
23BE: E7 ED ; JRS NZ,rr
23C0: B0 00 ; LD A,#nn
23C2: 78 61 ; LD [BR:ll],A
23C4: B0 08 ; LD A,#nn
23C6: 78 60 ; LD [BR:ll],A
23C8: B0 08 ; LD A,#nn
23CA: 78 61 ; LD [BR:ll],A
23CC: 44 61 ; LD A,[BR:ll]
23CE: 22 04 ; AND A,#nn
23D0: 50 ; LD L,A
23D1: B0 00 ; LD A,#nn
23D3: 78 61 ; LD [BR:ll],A
23D5: 42 ; LD A,L
23D6: F8 ; RET -
23D7: F0 AA ; CARS rr
23D9: B1 A0 ; LD B,#nn
23DB: F0 C8 ; CARS rr
23DD: B4 15 ; LD BR,#hh
23DF: 44 10 ; LD A,[BR:ll]
23E1: B4 20 ; LD BR,#hh
23E3: 48 ; LD B,A
23E4: F0 BF ; CARS rr
23E6: B4 15 ; LD BR,#hh
23E8: 44 11 ; LD A,[BR:ll]
23EA: B4 20 ; LD BR,#hh
23EC: 48 ; LD B,A
23ED: F0 B6 ; CARS rr
23EF: F8 ; RET -
23F0: F3 90 FF ; JRL qqrr
23F3: F8 ; RET -
23F4: F3 9B FF ; JRL qqrr
23F7: F8 ; RET -
23F8: F3 AA FF ; JRL qqrr
23FB: F8 ; RET -
23FC: F0 F7 ; CARS rr
23FE: F0 02 ; CARS rr
2400: F8 ; RET -
2401: B4 15 ; LD BR,#hh
2403: B0 00 ; LD A,#nn
2405: 78 30 ; LD [BR:ll],A
2407: F0 E8 ; CARS rr
2409: B1 A0 ; LD B,#nn
240B: F0 EC ; CARS rr
240D: 32 00 ; CP A,#nn
240F: E6 10 ; JRS Z,rr
2411: F0 E2 ; CARS rr
2413: B4 15 ; LD BR,#hh
2415: 44 30 ; LD A,[BR:ll]
2417: 80 ; INC A
2418: 78 30 ; LD [BR:ll],A
241A: 32 36 ; CP A,#nn
241C: E6 06 ; JRS Z,rr
241E: F1 E8 ; JRS rr
2420: F0 D3 ; CARS rr
2422: F8 ; RET -
2423: B4 15 ; LD BR,#hh
2425: B0 05 ; LD A,#nn
2427: 78 02 ; LD [BR:ll],A
2429: F8 ; RET -
242A: F0 AC ; CARS rr
242C: B4 15 ; LD BR,#hh
242E: 44 12 ; LD A,[BR:ll]
2430: 32 00 ; CP A,#nn
2432: E6 11 ; JRS Z,rr
2434: 46 ; LD A,[IX]
2435: B4 20 ; LD BR,#hh
2437: 48 ; LD B,A
2438: F0 BF ; CARS rr
243A: 92 ; INC IX
243B: B4 15 ; LD BR,#hh
243D: 44 12 ; LD A,[BR:ll]
243F: 88 ; DEC A
2440: 78 12 ; LD [BR:ll],A
2442: F1 E9 ; JRS rr
2444: F0 B7 ; CARS rr
2446: F8 ; RET -
2447: F3 3D FE ; JRL qqrr
244A: F8 ; RET -
244B: 00 ; zero fill to 24FF (181 bytes)
