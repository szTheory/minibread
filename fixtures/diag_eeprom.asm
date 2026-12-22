; MiniBread authored EEPROM write/poll and second-boot probe (diag_eeprom)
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
; The probe enters at 0x2102 (the declared reset vector), reads the first four
; bytes of slot 0 and compares them with the "GBMN" magic. On a blank
; (0xFF) device the comparison fails, so the first boot writes an 8-byte
; marker ("GBMNMB04"), the four settings bytes at 0x1FF2 and a synthetic
; 10-byte timestamp at 0x1FF6. Each write transaction ends with STOP and a
; bounded 0xA0 poll of up to 36 attempts, then the scene reads the marker back.
; On a second boot the magic matches, so the scene reads the stored marker
; byte at 0x0004 and writes a different PRC map entry, producing a distinct
; frame hash from the blank run.
;
; The EEPROM is a 24xx64-like 8 KiB device on PIO bits 2/3 with control bytes
; 0xA0/0xA1, a two-byte address, 32-byte pages and the named
; MB_EEPROM_WRITE_BUSY_BUS_CYCLES window advanced per instruction. The slot
; layout is the declared guest format: "GBMN" at 0x0000, six 18-byte headers
; at 0x0004 + i*18, six 1280-byte data blocks at 0x0082 + i*1280, settings at
; 0x1FF2 and the timestamp at 0x1FF6. The busy window, the poll bound and the
; slot offsets are declared profile values, not vendor timing claims.
;
; The write path sends a control byte, a two-byte address and the payload
; bytes in one page transaction; the page pointer wraps inside 32 bytes, so
; the marker (0x0000), settings (0x1FF2) and timestamp (0x1FF6) are three
; separate transactions. The read path selects the address with 0xA0, issues a
; repeated START and 0xA1, shifts out one byte and NACKs the ninth clock. The
; guest complements the wire byte, so the value it records is the stored byte.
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
2200: B4 20 ; I/O page
2202: B1 00 ; accumulator
2204: B2 08 ; eight bits
2206: B0 08 ; SCL high
2208: 78 61 ; IO_DATA
220A: 44 61 ; sample SDA
220C: 22 04 ; isolate the data bit
220E: E6 07 ; bit is zero
2210: 41 ; shift the accumulator left
2211: 00
2212: 48
2213: 81 ; set the low bit
2214: F1 04
2216: 41 ; shift the accumulator left
2217: 00
2218: 48
2219: B0 00 ; SCL low
221B: 78 61 ; IO_DATA
221D: 8A
221E: E7 E7
2220: F8
2221: B4 20 ; I/O page
2223: B0 0C ; both lines driven
2225: 78 60 ; IO_DIR
2227: B2 08 ; eight bits
2229: 41 ; shift the byte out MSB first
222A: 00 ; carry = old bit 7
222B: 48 ; store the shifted byte
222C: E5 05 ; bit is zero
222E: B0 04 ; SDA high
2230: F1 03
2232: B0 00 ; SDA low
2234: 78 61 ; IO_DATA = SCL low, SDA = bit
2236: 2A 08 ; SCL high -> rising edge samples
2238: 78 61 ; IO_DATA
223A: 8A
223B: E7 ED
223D: B0 00 ; SCL low -> target drives ACK
223F: 78 61 ; IO_DATA
2241: B0 08 ; release SDA
2243: 78 60 ; IO_DIR = SCL only
2245: B0 08 ; SCL high -> sample ACK
2247: 78 61 ; IO_DATA
2249: 44 61 ; read the mapped SDA line
224B: 22 04 ; 0x00 ACK, 0x04 NACK
224D: 50 ; hold the ACK sample in L
224E: B0 00 ; SCL low -> target advances
2250: 78 61 ; IO_DATA
2252: 42 ; restore the ACK sample
2253: F8
2254: B4 20 ; I/O page
2256: B0 0C ; both lines driven
2258: 78 60 ; IO_DIR
225A: B0 0C ; SCL high, SDA high
225C: 78 61 ; IO_DATA
225E: B0 08 ; SDA falls while SCL high -> START
2260: 78 61 ; IO_DATA
2262: F8
2263: B4 20 ; I/O page
2265: B0 0C ; both lines driven
2267: 78 60 ; IO_DIR
2269: B0 00 ; SCL low, SDA low
226B: 78 61 ; IO_DATA
226D: B0 08 ; SCL high
226F: 78 61 ; IO_DATA
2271: B0 0C ; SDA rises while SCL high -> STOP
2273: 78 61 ; IO_DATA
2275: F8
2276: F3 DC FF ; near trampoline
2279: F8
227A: F3 E7 FF ; near trampoline
227D: F8
227E: F3 A1 FF ; near trampoline
2281: F8
2282: F3 7C FF ; near trampoline
2285: F8
2286: F0 EF
2288: B1 A0 ; control: write
228A: F0 F3
228C: B4 15 ; RAM page
228E: 44 10 ; address high
2290: B4 20 ; I/O page
2292: 48
2293: F0 EA
2295: B4 15 ; RAM page
2297: 44 11 ; address low
2299: B4 20 ; I/O page
229B: 48
229C: F0 E1
229E: F0 B5 ; repeated START
22A0: B1 A1 ; control: read
22A2: F0 DB
22A4: F0 DD ; B = wire byte
22A6: B0 0C ; ninth clock: SDA released high -> NACK
22A8: 78 61 ; IO_DATA
22AA: B0 00 ; SCL low
22AC: 78 61 ; IO_DATA
22AE: F0 CB
22B0: 41 ; guest complement
22B1: 3A FF
22B3: F8
22B4: CF 6E 00 1F ; SP = 0x1F00
22B8: B4 15 ; RAM page
22BA: B0 00
22BC: 78 01 ; boot path = 0
22BE: 78 02 ; status = 0
22C0: B0 47
22C2: 78 40
22C4: B0 42
22C6: 78 41
22C8: B0 4D
22CA: 78 42
22CC: B0 4E
22CE: 78 43
22D0: B0 47
22D2: 78 50
22D4: B0 42
22D6: 78 51
22D8: B0 4D
22DA: 78 52
22DC: B0 4E
22DE: 78 53
22E0: B0 4D
22E2: 78 54
22E4: B0 42
22E6: 78 55
22E8: B0 30
22EA: 78 56
22EC: B0 34
22EE: 78 57
22F0: B0 01
22F2: 78 58
22F4: B0 03
22F6: 78 59
22F8: B0 03
22FA: 78 5A
22FC: B0 05
22FE: 78 5B
2300: B0 00
2302: 78 5C
2304: B0 00
2306: 78 5D
2308: B0 00
230A: 78 5E
230C: B0 1A
230E: 78 5F
2310: B0 0C
2312: 78 60
2314: B0 15
2316: 78 61
2318: B0 0A
231A: 78 62
231C: B0 1E
231E: 78 63
2320: B0 00
2322: 78 64
2324: B0 8C
2326: 78 65
2328: F3 05 00 ; skip the read trampoline
232B: F3 59 FF ; near trampoline for the main read call sites
232E: F8
232F: C6 40 15 ; expected magic table
2332: B0 00
2334: 78 13 ; index = 0
2336: B4 15 ; RAM page
2338: B0 00
233A: 78 10 ; address high = 0
233C: 44 13 ; index
233E: 78 11 ; address low = index
2340: F0 EA
2342: B4 15 ; RAM page
2344: 78 03 ; actual byte
2346: 46 ; expected byte
2347: 48
2348: 44 03 ; actual byte
234A: 31
234B: E7 0F
234D: 92
234E: 44 13 ; index
2350: 80
2351: 78 13
2353: 32 04
2355: E7 E0
2357: B0 01 ; magic present
2359: F1 03
235B: B0 00 ; blank
235D: 32 00
235F: EE EA 00
2362: B4 15 ; RAM page
2364: B0 01
2366: 78 01 ; boot path = 1
2368: B0 00
236A: 78 10 ; address high = 0
236C: B0 04
236E: 78 11 ; address low = 4
2370: F0 BA
2372: 32 4D ; stored marker byte 'M'
2374: EF 26 01
2377: B4 15 ; RAM page
2379: 78 00 ; record the read value
237B: B0 A5
237D: 78 02 ; status = success
237F: F3 3F 01
2382: B4 20 ; I/O page
2384: B0 0C ; both lines driven
2386: 78 60 ; IO_DIR
2388: B0 0C ; SCL high, SDA high
238A: 78 61 ; IO_DATA
238C: B0 08 ; SDA falls while SCL high -> START
238E: 78 61 ; IO_DATA
2390: F8
2391: B4 20 ; I/O page
2393: B0 0C ; both lines driven
2395: 78 60 ; IO_DIR
2397: B0 00 ; SCL low, SDA low
2399: 78 61 ; IO_DATA
239B: B0 08 ; SCL high
239D: 78 61 ; IO_DATA
239F: B0 0C ; SDA rises while SCL high -> STOP
23A1: 78 61 ; IO_DATA
23A3: F8
23A4: B4 20 ; I/O page
23A6: B0 0C ; both lines driven
23A8: 78 60 ; IO_DIR
23AA: B2 08 ; eight bits
23AC: 41 ; shift the byte out MSB first
23AD: 00 ; carry = old bit 7
23AE: 48 ; store the shifted byte
23AF: E5 05 ; bit is zero
23B1: B0 04 ; SDA high
23B3: F1 03
23B5: B0 00 ; SDA low
23B7: 78 61 ; IO_DATA = SCL low, SDA = bit
23B9: 2A 08 ; SCL high -> rising edge samples
23BB: 78 61 ; IO_DATA
23BD: 8A
23BE: E7 ED
23C0: B0 00 ; SCL low -> target drives ACK
23C2: 78 61 ; IO_DATA
23C4: B0 08 ; release SDA
23C6: 78 60 ; IO_DIR = SCL only
23C8: B0 08 ; SCL high -> sample ACK
23CA: 78 61 ; IO_DATA
23CC: 44 61 ; read the mapped SDA line
23CE: 22 04 ; 0x00 ACK, 0x04 NACK
23D0: 50 ; hold the ACK sample in L
23D1: B0 00 ; SCL low -> target advances
23D3: 78 61 ; IO_DATA
23D5: 42 ; restore the ACK sample
23D6: F8
23D7: F0 AA
23D9: B1 A0 ; control: write
23DB: F0 C8
23DD: B4 15 ; RAM page
23DF: 44 10 ; address high
23E1: B4 20 ; I/O page
23E3: 48
23E4: F0 BF
23E6: B4 15 ; RAM page
23E8: 44 11 ; address low
23EA: B4 20 ; I/O page
23EC: 48
23ED: F0 B6
23EF: F8
23F0: F3 90 FF ; near trampoline
23F3: F8
23F4: F3 9B FF ; near trampoline
23F7: F8
23F8: F3 AA FF ; near trampoline
23FB: F8
23FC: F0 F7
23FE: F0 02
2400: F8
2401: B4 15 ; RAM page
2403: B0 00
2405: 78 30 ; attempts = 0
2407: F0 E8
2409: B1 A0 ; control: write
240B: F0 EC
240D: 32 00 ; 0 = ACK
240F: E6 10
2411: F0 E2
2413: B4 15 ; RAM page
2415: 44 30 ; attempts
2417: 80
2418: 78 30
241A: 32 36 ; 36-attempt bound
241C: E6 06
241E: F1 E8
2420: F0 D3
2422: F8
2423: B4 15 ; RAM page
2425: B0 05
2427: 78 02 ; status = failure
2429: F8
242A: F0 AC
242C: B4 15 ; RAM page
242E: 44 12 ; remaining count
2430: 32 00
2432: E6 11
2434: 46 ; next payload byte
2435: B4 20 ; I/O page
2437: 48
2438: F0 BF
243A: 92
243B: B4 15 ; RAM page
243D: 44 12
243F: 88
2440: 78 12
2442: F1 E9
2444: F0 B7
2446: F8
2447: F3 3D FE ; near trampoline for the blank path
244A: F8
244B: B4 15 ; RAM page
244D: B0 00
244F: 78 10 ; marker address high = 0
2451: 78 11 ; marker address low = 0
2453: B0 08
2455: 78 12 ; 8-byte marker
2457: C6 50 15 ; payload base
245A: F0 CF
245C: B4 15 ; RAM page
245E: B0 1F
2460: 78 10 ; settings address high = 0x1F
2462: B0 F2
2464: 78 11 ; settings address low = 0xF2
2466: B0 04
2468: 78 12 ; 4-byte settings
246A: C6 58 15 ; settings in the payload
246D: F0 BC
246F: B4 15 ; RAM page
2471: B0 1F
2473: 78 10 ; timestamp address high = 0x1F
2475: B0 F6
2477: 78 11 ; timestamp address low = 0xF6
2479: B0 0A
247B: 78 12 ; 10-byte timestamp
247D: C6 5C 15 ; timestamp in the payload
2480: F0 A9
2482: B4 15 ; RAM page
2484: B0 00
2486: 78 10 ; readback address high = 0
2488: 78 11 ; readback address low = 0
248A: F0 BC
248C: 32 47 ; readback must be 'G'
248E: EF 0C 00
2491: B4 15 ; RAM page
2493: 78 00 ; record the read value
2495: B0 A5
2497: 78 02 ; status = success
2499: F3 0A 00
249C: B4 15 ; RAM page
249E: B0 05
24A0: 78 02 ; status = failure
24A2: F3 01 00
24A5: B4 20 ; register page
24A7: B0 E0
24A9: 78 82 ; PRC_MAP low = 0x24E0
24AB: B0 24
24AD: 78 83 ; PRC_MAP mid
24AF: B0 00
24B1: 78 84 ; PRC_MAP high
24B3: B0 0A ; LCD | map enable
24B5: 78 80 ; PRC_MODE
24B7: B4 13 ; tile-map page
24B9: B0 01
24BB: 78 60 ; map entry 0 = tile 1
24BD: F3 1C 00
24C0: B4 20 ; register page
24C2: B0 E0
24C4: 78 82 ; PRC_MAP low = 0x24E0
24C6: B0 24
24C8: 78 83 ; PRC_MAP mid
24CA: B0 00
24CC: 78 84 ; PRC_MAP high
24CE: B0 0A ; LCD | map enable
24D0: 78 80 ; PRC_MODE
24D2: B4 13 ; tile-map page
24D4: B0 02
24D6: 78 60 ; map entry 0 = tile 2
24D8: F3 01 00
24DB: F1 FF ; idle until the runner's frame limit
24E0: 00 00 00 00 00 00 00 00 01 01 00 00 00 00 00 00 03 03 00 00 00 00 00 00 ; tile 0 blank, tile 1 two pixels, tile 2 four pixels
24F8: 00 ; zero fill to 0x24FF
