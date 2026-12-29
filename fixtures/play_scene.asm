; MiniBread authored play_scene cartridge (display, input, tone, EEPROM)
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
; The entry at 0x21D0 jumps to the PTM init trampoline at 0x2370, which
; enables the OSC3 global oscillator (TMR1 OSC $2019 bit 5), selects OSC3 and
; PST 0 for TMR3 ($201D/$201C), programs the 16-bit preset 4544 and pivot 2272
; ($204A/$204B and $204C/$204D), starts TMR3 ($2048 MODE16|PTRUN|PSET) and jumps to
; 0x2200. The scene then programs the audio control/volume registers
; (AUD_CTRL 0, AUD_VOL 3), sets PRC_MAP to 0x2400 and PRC_MODE to 0x0A,
; writes map entry 0 = 1, and polls PRC_RATE (0x2081) and the keypad register
; (0x2052). On each frame change it runs one EEPROM state action, then samples
; keypad bit 0 (A, active-low) and writes map entry 0 = 2 while A is held, or 1
; after release. Tile 0 is blank, tile 1 lights (0,0) and (1,0) and tile 2
; lights the 2x2 block (0,0)..(1,1).
;
; EEPROM state machine (general-purpose RAM, outside the framebuffer and
; the tile map): state 0x1500, attempt counter 0x1501, status 0x1502.
; States: 0 = write transaction, 1/2 = write-completion poll, 3 = read
; transaction, 4 = success, 5 = failure. The framebuffer renderer
; overwrites every byte of 0x1000-0x12FF each frame, so state above 0x12FF
; is required. The busy/NACK path is exercised by tests/test_eeprom.c; the
; machine advances the named EEPROM write window per instruction, so this
; scene observes an ACK within its bounded poll loop.
;
; The keypad register is read-only and active-low: a pressed A reads 0 on
; bit 0. `AND A,#0x01` and `CP A,#0x00` make the Z flag the pressed test.
; The CP immediate byte at cartridge offset 0x151 (address 0x2251) is the
; single controlling byte for the planted_input variant.
;
; The state-init immediate is at cartridge offset 0x103 (address 0x2203):
; the read-only fresh-instance variant sets it to 0x03 so the scene starts
; in the read state and never writes; tests/test_scenario.c uses that.
; The EEPROM data immediate is at cartridge offset 0x18E (address 0x228E);
; the planted_eeprom variant changes 0xA5 to 0x5A there. The AUD_VOL
; immediate is at cartridge offset 0x111 (address 0x2211); the
; planted_audio variant changes 0x03 to 0x00 there. The planted_display
; variant zeroes the eight tile-2 bytes at 0x2410 (cartridge offset 0x310).
;
; The tile bytes, the PRC_MAP address, the PRC_MODE bits, the Timer 3
; preset/pivot values and the EEPROM timing are declared profile values
; and original synthetic data. The tile format is the cited 8x8 1-bpp
; column-major layout (eight bytes, one per column, LSB = top pixel); it is
; a cited fact, not copied code. The audio preset/pivot relationship is the
; cited Timer 3 square-wave model. The frame-buffer layout is a declared
; profile value, not a hardware-verified claim. The keypad bit order is the
; register-table / MAME consensus; the active-low polarity is a cited fact.
; The EEPROM is a 24xx64-like 8 KiB device on PIO bits 2/3 with control
; bytes 0xA0/0xA1, a two-byte address, 32-byte pages and the named
; MB_EEPROM_WRITE_BUSY_BUS_CYCLES window advanced per instruction; every value
; is declared profile, not a hardware-verified timing claim.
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
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
2108: 00 ; zero fill: IRQ vectors and reserved header to 0x21A3 (156 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21CF (18 bytes)
21D0: F3 9E 01 ; JRL 0x2370 (PTM init trampoline)   3 bus cycles
21D3: 00 ; zero fill to 0x21FE (44 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Scene code: 0x2200-0x236F ---
2200: B4 15 ; _start: state page
2202: B0 00 ; state = 0 (idle)
2204: 78 00 ; [0x1500] = state
2206: CF 6E 00 1F ; stack in general-purpose RAM
220A: B4 20 ; register window
220C: B0 00 ; AUD_CTRL = 0 (unmuted)
220E: 78 70
2210: B0 03 ; AUD_VOL = 3 (100%)
2212: 78 71
2214: B0 C0 ; preset low = 0xC0
2216: 78 4A
2218: B0 11 ; preset high = 0x11 (4544)
221A: 78 4B
221C: B0 E0 ; pivot low = 0xE0
221E: 78 4C
2220: B0 08 ; pivot high = 0x08 (2272)
2222: 78 4D
2224: B0 00 ; PRC_MAP low = 0x00
2226: 78 82
2228: B0 24 ; PRC_MAP mid = 0x24
222A: 78 83
222C: B0 00 ; PRC_MAP high = 0x00
222E: 78 84
2230: B0 0A ; PRC_MODE = LCD | map enable
2232: 78 80
2234: B4 13 ; tile map page
2236: B0 01
2238: 78 60 ; map entry 0 = 1
223A: B0 FF ; sentinel last counter
223C: 58
223D: B4 20 ; _poll: poll loop
223F: 44 81 ; PRC_RATE frame counter
2241: 22 F0 ; high nibble changes each frame
2243: 4B
2244: 31
2245: E6 F7 ; unchanged: poll again
2247: 58
2248: F0 1D ; one EEPROM state action per frame
224A: B4 20
224C: 44 52 ; keypad status
224E: 22 01 ; isolate active-low A
2250: 32 00 ; Z when A is pressed
2252: E6 0A
2254: B4 13 ; released: map entry 0 = 1
2256: B0 01
2258: 78 60
225A: F3 E1 FF
225D: B4 13 ; _pressed: pressed: map entry 0 = 2
225F: B0 02
2261: 78 60
2263: F3 D8 FF
2266: B4 15 ; _eeprom_step: read state byte
2268: 44 00
226A: 32 00
226C: EE 11 00 ; state 0: write transaction
226F: 32 01
2271: EE 27 00 ; state 1: write-completion poll
2274: 32 02
2276: EE 22 00 ; state 2: retry poll
2279: 32 03
227B: EE BA 00 ; state 3: read transaction
227E: F8 ; states 4 and 5: terminal, no action
227F: F0 3E ; _st0
2281: B1 A0 ; control: write
2283: F0 4C
2285: B1 00 ; address high
2287: F0 48
2289: B1 00 ; address low
228B: F0 44
228D: B1 A5 ; data byte
228F: F0 40
2291: F0 71
2293: B4 15
2295: B0 01 ; state = 1
2297: 78 00
2299: F8
229A: F0 23 ; _st1
229C: B1 A0 ; control: write
229E: F0 31 ; A = ACK sample
22A0: B4 15
22A2: 32 00 ; 0 = ACK
22A4: E6 14
22A6: 44 01 ; attempt counter
22A8: 80
22A9: 78 01
22AB: 32 25 ; 37: exceeds the 36-attempt bound
22AD: E5 06
22AF: B0 02 ; state = 2 (retry)
22B1: 78 00
22B3: F8
22B4: B0 05 ; _st1_fail: state = 5 (failure)
22B6: 78 00
22B8: F8
22B9: B0 03 ; _st1_ok: state = 3 (read)
22BB: 78 00
22BD: F8
22BE: B4 20 ; _start_cond: I/O page
22C0: B0 0C ; both lines driven
22C2: 78 60
22C4: B0 0C ; SCL high, SDA high
22C6: 78 61
22C8: B0 08 ; SDA falls while SCL high -> START
22CA: 78 61
22CC: F8
22CD: F0 F0 ; _start_near: trampoline
22CF: F8
22D0: B4 20 ; _xfer_byte: I/O page
22D2: B0 0C ; both lines driven
22D4: 78 60
22D6: B2 08 ; 8 bits
22D8: 41 ; _xb_loop
22D9: 00
22DA: 48
22DB: E5 05 ; bit is zero
22DD: B0 04 ; SDA high
22DF: F1 03
22E1: B0 00 ; _xb_zero: SDA low
22E3: 78 61 ; _xb_clock: SCL low, SDA = bit
22E5: 2A 08 ; SCL high -> rising edge samples
22E7: 78 61
22E9: 8A
22EA: E7 ED
22EC: B0 00 ; SCL low -> target drives ACK
22EE: 78 61
22F0: B0 08 ; release SDA
22F2: 78 60
22F4: B0 08 ; SCL high -> sample ACK
22F6: 78 61
22F8: 44 61 ; read the mapped SDA line
22FA: 22 04 ; 0x00 ACK, 0x04 NACK
22FC: 50
22FD: B0 00 ; SCL low -> target advances
22FF: 78 61
2301: 42
2302: F8
2303: B4 20 ; _stop_cond: I/O page
2305: B0 0C ; both lines driven
2307: 78 60
2309: B0 00 ; SCL low, SDA low
230B: 78 61
230D: B0 08 ; SCL high
230F: 78 61
2311: B0 0C ; SDA rises while SCL high -> STOP
2313: 78 61
2315: F8
2316: B4 20 ; _read_byte: I/O page
2318: B1 00 ; accumulator
231A: B2 08 ; 8 bits
231C: B0 08 ; _rb_loop: SCL high
231E: 78 61
2320: 44 61 ; sample SDA
2322: 22 04
2324: E6 07 ; bit is zero
2326: 41
2327: 00
2328: 48
2329: 81
232A: F1 04
232C: 41 ; _rb_zero
232D: 00
232E: 48
232F: B0 00 ; _rb_after: SCL low
2331: 78 61
2333: 8A
2334: E7 E7
2336: F8
2337: F0 86 ; _st3
2339: B1 A0 ; control: write
233B: F0 94
233D: B1 00 ; address high
233F: F0 90
2341: B1 00 ; address low
2343: F0 8C
2345: F0 87 ; repeated START
2347: B1 A1 ; control: read
2349: F0 86
234B: F0 CA ; B = wire byte
234D: B0 08 ; ninth clock: SDA released
234F: 78 61 ; SCL high -> NACK
2351: B0 00 ; SCL low
2353: 78 61
2355: F0 AD
2357: 41
2358: 3A 00 ; preserve wire byte
235A: 32 A5
235C: E6 08
235E: B4 15 ; readback mismatch: failure
2360: B0 05 ; state = 5
2362: 78 00
2364: F8
2365: B4 15 ; _st3_ok
2367: B0 A5 ; status cell = 0xA5
2369: 78 02 ; [0x1502] = 0xA5
236B: B0 04 ; state = 4 (success)
236D: 78 00
236F: F8

; --- PTM init trampoline: 0x2370-0x2394 ---
; Programmed before the main scene so the existing scene offsets below the
; trampoline are unchanged. The 16-bit preset/pivot and OSC3/PST0 select give
; the declared 440 Hz, 50% duty tone; the main scene rewrites the same
; preset/pivot and the audio volume.
2370: B4 20 ; BR = register window
2372: B0 20 ; TMR1 OSC: enable the OSC3 global oscillator (bit 5)
2374: 78 19
2376: B0 08 ; TMR3 SCALE: enable, PST 0
2378: 78 1C
237A: B0 00 ; TMR3 OSC: OSC3 (PRTF = 0)
237C: 78 1D
237E: B0 C0 ; preset low
2380: 78 4A
2382: B0 11 ; preset high (4544)
2384: 78 4B
2386: B0 E0 ; pivot low
2388: 78 4C
238A: B0 08 ; pivot high (2272)
238C: 78 4D
238E: B0 86 ; CTRL: MODE16 | PTRUN | PSET
2390: 78 48
2392: F3 6C FE ; JRL 0x2200
2395: 00 ; zero fill to 0x23FF (107 bytes)

; --- Tile graphics: 0x2400-0x2417 (PRC_MAP = 0x2400) ---
2400: 00 00 00 00 00 00 00 00 ; tile 0: blank default for every zero entry
2408: 01 01 00 00 00 00 00 00 ; tile 1: 2 lit pixels at (0,0) and (1,0)
2410: 03 03 00 00 00 00 00 00 ; tile 2: 4 lit pixels at (0,0)..(1,1)
2418: 00 ; zero fill to 0x24FF (232 bytes)

; --- Planted variants (planted-variants) for the Phase 2 fault checks ---
;
; Each planted image is fixtures/play_scene.min with exactly the bytes below
; changed and every other byte identical; each image is exactly 1024 bytes.
; They are original, synthetic and redistributable and contain no firmware,
; retail cartridge data or owner save. The clean scene is the expectation;
; each variant changes one subsystem so that subsystem's field check fails
; while the other subsystems' reported values stay the same.
;
; planted_display.min: zero the eight tile-2 bytes at 0x2410 (cartridge
;   offset 0x310). The pressed frame renders tile 2 blank, so frame 6 reports
;   0 lit pixels instead of 4; audio and EEPROM are unchanged.
; planted_input.min: set the keypad CP immediate at 0x2251 (cartridge offset
;   0x151) from 0x00 to 0x02. The masked A bit (0 or 1) never equals 2, so Z
;   is never set, the pressed branch is never taken and the scene stays on
;   tile 1; frame 6 reports 2 lit pixels instead of 4; audio and EEPROM are
;   unchanged. Plans 02-04 and 02-07 pin that CP instruction, so the
;   controlling byte is a compare immediate and not an AND result.
; planted_audio.min: set the AUD_VOL immediate at 0x2211 (cartridge offset
;   0x111) from 0x03 to 0x00. The tone is silent, so frame 6 reports audio
;   peak 0 instead of 16384 (the sample count stays 1837); display and EEPROM
;   are unchanged.
; planted_eeprom.min: set the EEPROM data immediate at 0x228E (cartridge
;   offset 0x18E) from 0xA5 to 0x5A. The write/read readback is 0x5A (90)
;   instead of 0xA5 (165); display and audio are unchanged.
;
; The read-only fresh-instance variant used by tests/test_scenario.c sets the
; state-init immediate at 0x2203 (cartridge offset 0x103) from 0x00 to 0x03 so
; the scene starts in the read state and performs zero writes.
;
; Recorded byte offsets:
; state-init immediate    0x2203  cartridge offset 0x103  (0x00 -> 0x03 read-only)
; EEPROM data immediate   0x228E  cartridge offset 0x18E  (0xA5 -> 0x5A)
; AUD_VOL immediate       0x2211  cartridge offset 0x111  (0x03 -> 0x00)
; keypad CP immediate     0x2251  cartridge offset 0x151  (0x00 -> 0x02)
; tile 2 base             0x2410  cartridge offset 0x310  (zero the 8 bytes)
