; MiniBread authored prc_probe cartridge (PRC map and sprite oracle)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The PRC map
; base, the PRC_MODE bits, the four map sizes, the 7-bit clamped scroll
; rule, the row-major map, the 8x8 1-bpp column-major tile format and the
; OAM flag bits are declared profile values derived from the cited
; community documentation; they are not a hardware-verified claim.
;
; The scene polls the PRC_RATE high nibble at $2081 and advances one scene
; on each change. Frame 0 renders S2; frames 1-14 render S3, S6, S7, S8,
; S9, S4, S5, S16, S10, S11, S12, S13, S14 and S15 in order. The visible
; results are documented in the scene comments below;
; tests/test_prc_probe.c asserts the per-frame CRC32 and the targeted
; pixels. Never update an expected hash without a second signal.
;
;   S2  mode 0, entry 0 = tile 1: two lit pixels at (0,0) and (1,0)
;   S3  mode 0 inverted: 6142 lit pixels
;   S6  mode 1 16x12, X scroll 8: tile 3's 2x2 block at (0,0)..(1,1)
;   S7  mode 2 24x8, X scroll 96: tile 4 at (0,0), tile 5 at (95,7)
;   S8  mode 3 24x16, X 96 and Y 64: tile 4 at (0,0), tile 5 at (95,63)
;   S9  mode 1, X 200 (masked 72 > 32) rejected: identical to S6
;   S4  sprite only at raw (16,16): tile 0 lights (0,0), (1,0), (15,15)
;   S5  map plus sprite: the sprite clears the map pixel at (0,0) and
;       lights (1,0) and (2,0), so the sprite composites over the map
;   S16 two sprites at (16,16), indices 0 and 1: sprite 0 wins
;   S10 sprite H-flip (flag $09): (0,0) moves to (15,0), not (7,0)
;   S11 sprite V-flip (flag $0A): (0,0) moves to (0,15), not (0,7)
;   S12 sprite invert (flag $0C): the three lit pixels become 253
;   S13 sprite bit 6 only (flag $40): no sprite, identical to blank
;   S14 sprite at raw X 0: fully off the left edge, blank
;   S15 sprite at raw X 96: the box at x 80..95, three lit pixels
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x28FF  read-only  2048 bytes (marker cell at 0x21FF)
;
; The image is mapped at 0x2100 upward. The "MN" marker is at file offset 0
; and the eight-byte NINTENDO discriminator is at file offset 0xA4, so the
; loader accepts the image with --cart-layout trimmed. Tile graphics live
; at PRC_MAP = 0x2700, sprite groups at PRC_SPR = 0x2600, the blank map
; region at 0x2800, and the map is written at $1360 in RAM.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 2048 bytes, mapped at 0x2100-0x28FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: F3 FC 00 ; JRL 0x2200   3 bus cycles
2105: 00 ; zero fill to 0x21A3 (159 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator
21AC: 00 ; zero fill to 0x21FF (84 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Scene code: 0x2200-0x2487 ---

2200: B4 20 ; LD BR,#0x20 (register page)
2202: B0 00 ; LD A,#0x00
2204: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2206: B0 27 ; LD A,#0x27
2208: 78 83 ; [0x2083] = 0x27 (PRC_MAP mid -> 0x2700)
220A: B0 00 ; LD A,#0x00
220C: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
220E: B0 00 ; LD A,#0x00
2210: 78 87 ; [0x2087] = 0x00 (PRC_SPR low)
2212: B0 26 ; LD A,#0x26
2214: 78 88 ; [0x2088] = 0x26 (PRC_SPR mid -> 0x2600)
2216: B0 00 ; LD A,#0x00
2218: 78 89 ; [0x2089] = 0x00 (PRC_SPR high)
221A: B4 13 ; LD BR,#0x13 (map page)
221C: B0 01 ; LD A,#0x01 (tile 1)
221E: 78 60 ; [0x1360] = 1 (S2: map row 0, col 0)
2220: B4 20 ; LD BR,#0x20 (register page)
2222: B0 0A ; LD A,#0x0A (LCD | map, mode 0)
2224: 78 80 ; [0x2080] = 0x0A (S2)
2226: B0 00 ; LD A,#0x00 (initial PRC_RATE high nibble)
2228: 58 ; LD H,A (last frame counter)
2229: B2 00 ; LD L,#0x00 (scene index)
222B: B4 20 ; LD BR,#0x20 (register page)
222D: 44 81 ; LD A,[0x2081] (PRC_RATE)
222F: 22 F0 ; AND A,#0xF0 (high nibble)
2231: 4B ; LD B,H (last counter)
2232: 31 ; CP A,B
2233: E6 F7 ; JRS Z,_poll (no frame change)
2235: 58 ; LD H,A (record the new counter)
2236: 42 ; LD A,L (scene index)
2237: 80 ; INC A
2238: 50 ; LD L,A
2239: 32 01 ; CP A,#1
223B: EE 45 00 ; JRL Z,_s3
223E: 32 02 ; CP A,#2
2240: EE 49 00 ; JRL Z,_s6
2243: 32 03 ; CP A,#3
2245: EE 5B 00 ; JRL Z,_s7
2248: 32 04 ; CP A,#4
224A: EE 71 00 ; JRL Z,_s8
224D: 32 05 ; CP A,#5
224F: EE 87 00 ; JRL Z,_s9
2252: 32 06 ; CP A,#6
2254: EE A3 00 ; JRL Z,_s4
2257: 32 07 ; CP A,#7
2259: EE C5 00 ; JRL Z,_s5
225C: 32 08 ; CP A,#8
225E: EE EF 00 ; JRL Z,_s16
2261: 32 09 ; CP A,#9
2263: EE 21 01 ; JRL Z,_s10
2266: 32 0A ; CP A,#10
2268: EE 47 01 ; JRL Z,_s11
226B: 32 0B ; CP A,#11
226D: EE 6D 01 ; JRL Z,_s12
2270: 32 0C ; CP A,#12
2272: EE 93 01 ; JRL Z,_s13
2275: 32 0D ; CP A,#13
2277: EE B9 01 ; JRL Z,_s14
227A: 32 0E ; CP A,#14
227C: EE DF 01 ; JRL Z,_s15
227F: F3 AA FF ; JRL _poll (no scene left)
2282: B4 20 ; LD BR,#0x20 (register page)
2284: B0 0B ; LD A,#0x0B (LCD | map | invert, mode 0)
2286: 78 80 ; [0x2080] = 0x0B (S3: same map inverted)
2288: F3 A1 FF ; JRL _poll
228B: B4 13 ; LD BR,#0x13 (map page)
228D: B0 03 ; LD A,#0x03 (tile 3)
228F: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
2291: B4 20 ; LD BR,#0x20 (register page)
2293: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
2295: 78 80 ; [0x2080] = 0x1A (S6)
2297: B0 00 ; LD A,#0x00
2299: 78 85 ; [0x2085] = 0 (Y scroll)
229B: B0 08 ; LD A,#0x08
229D: 78 86 ; [0x2086] = 8 (X scroll, max 32)
229F: F3 8A FF ; JRL _poll
22A2: B4 13 ; LD BR,#0x13 (map page)
22A4: B0 04 ; LD A,#0x04 (tile 4)
22A6: 78 6C ; [0x136C] = 4 (mode 2 row 0, col 12)
22A8: B0 05 ; LD A,#0x05 (tile 5)
22AA: 78 77 ; [0x1377] = 5 (mode 2 row 0, col 23)
22AC: B4 20 ; LD BR,#0x20 (register page)
22AE: B0 2A ; LD A,#0x2A (LCD | map, mode 2 24x8)
22B0: 78 80 ; [0x2080] = 0x2A (S7)
22B2: B0 00 ; LD A,#0x00
22B4: 78 85 ; [0x2085] = 0 (Y scroll, max 0)
22B6: B0 60 ; LD A,#0x60
22B8: 78 86 ; [0x2086] = 96 (X scroll, max 96)
22BA: F3 6F FF ; JRL _poll
22BD: B4 14 ; LD BR,#0x14 (map page for row 8)
22BF: B0 04 ; LD A,#0x04 (tile 4)
22C1: 78 2C ; [0x142C] = 4 (mode 3 row 8, col 12)
22C3: B0 05 ; LD A,#0x05 (tile 5)
22C5: 78 DF ; [0x14DF] = 5 (mode 3 row 15, col 23)
22C7: B4 20 ; LD BR,#0x20 (register page)
22C9: B0 3A ; LD A,#0x3A (LCD | map, mode 3 24x16)
22CB: 78 80 ; [0x2080] = 0x3A (S8)
22CD: B0 60 ; LD A,#0x60
22CF: 78 86 ; [0x2086] = 96 (X scroll, max 96)
22D1: B0 40 ; LD A,#0x40
22D3: 78 85 ; [0x2085] = 64 (Y scroll, max 64)
22D5: F3 54 FF ; JRL _poll
22D8: B4 13 ; LD BR,#0x13 (map page)
22DA: B0 00 ; LD A,#0x00
22DC: 78 6C ; [0x136C] = 0 (clear S7 mode-1 col 12)
22DE: 78 77 ; [0x1377] = 0 (clear S7 mode-1 row 1 col 7)
22E0: B0 03 ; LD A,#0x03 (tile 3, the S6 baseline)
22E2: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
22E4: B4 20 ; LD BR,#0x20 (register page)
22E6: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
22E8: 78 80 ; [0x2080] = 0x1A (S9)
22EA: B0 00 ; LD A,#0x00
22EC: 78 85 ; [0x2085] = 0 (restore Y scroll)
22EE: B0 08 ; LD A,#0x08
22F0: 78 86 ; [0x2086] = 8 (restore the S6 X origin)
22F2: B0 C8 ; LD A,#0xC8
22F4: 78 86 ; [0x2086] = 200 -> masked 72 > max 32, rejected
22F6: F3 33 FF ; JRL _poll
22F9: B4 20 ; LD BR,#0x20 (register page)
22FB: B0 00 ; LD A,#0x00
22FD: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
22FF: B0 28 ; LD A,#0x28
2301: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2303: B0 00 ; LD A,#0x00
2305: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2307: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2309: 78 80 ; [0x2080] = 0x0E (S4: sprite only)
230B: B4 13 ; LD BR,#0x13 (OAM page)
230D: B0 10 ; LD A,#16
230F: 78 00 ; [0x1300] = 16 (sprite 0 X)
2311: B0 10 ; LD A,#16
2313: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2315: B0 00 ; LD A,#0
2317: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2319: B0 08 ; LD A,#0x08
231B: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
231D: F3 0C FF ; JRL _poll
2320: B4 13 ; LD BR,#0x13 (map page)
2322: B0 01 ; LD A,#0x01 (tile 1)
2324: 78 60 ; [0x1360] = 1 (S5 map row 0, col 0)
2326: B0 00 ; LD A,#0x00
2328: 78 61 ; [0x1361] = 0 (clear S6's entry 1)
232A: B4 20 ; LD BR,#0x20 (register page)
232C: B0 00 ; LD A,#0x00
232E: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2330: B0 27 ; LD A,#0x27
2332: 78 83 ; [0x2083] = 0x27 (PRC_MAP mid -> 0x2700)
2334: B0 00 ; LD A,#0x00
2336: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2338: B0 0E ; LD A,#0x0E (LCD | map | sprites)
233A: 78 80 ; [0x2080] = 0x0E (S5: map plus sprite)
233C: B4 13 ; LD BR,#0x13 (OAM page)
233E: B0 10 ; LD A,#16
2340: 78 00 ; [0x1300] = 16 (sprite 0 X)
2342: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2344: B0 01 ; LD A,#1
2346: 78 02 ; [0x1302] = 1 (sprite 0 tile)
2348: B0 08 ; LD A,#0x08
234A: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
234C: F3 DD FE ; JRL _poll
234F: B4 20 ; LD BR,#0x20 (register page)
2351: B0 00 ; LD A,#0x00
2353: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2355: B0 28 ; LD A,#0x28
2357: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2359: B0 00 ; LD A,#0x00
235B: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
235D: B0 0E ; LD A,#0x0E (LCD | map | sprites)
235F: 78 80 ; [0x2080] = 0x0E (S16: sprite 0 wins)
2361: B4 13 ; LD BR,#0x13 (OAM page)
2363: B0 10 ; LD A,#16
2365: 78 00 ; [0x1300] = 16 (sprite 0 X)
2367: B0 10 ; LD A,#16
2369: 78 01 ; [0x1301] = 16 (sprite 0 Y)
236B: B0 00 ; LD A,#0
236D: 78 02 ; [0x1302] = 0 (sprite 0 tile)
236F: B0 08 ; LD A,#0x08
2371: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2373: B0 10 ; LD A,#16
2375: 78 04 ; [0x1304] = 16 (sprite 1 X)
2377: B0 10 ; LD A,#16
2379: 78 05 ; [0x1305] = 16 (sprite 1 Y)
237B: B0 01 ; LD A,#1
237D: 78 06 ; [0x1306] = 1 (sprite 1 tile)
237F: B0 08 ; LD A,#0x08
2381: 78 07 ; [0x1307] = 0x08 (sprite 1 flags)
2383: F3 A6 FE ; JRL _poll
2386: B4 20 ; LD BR,#0x20 (register page)
2388: B0 00 ; LD A,#0x00
238A: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
238C: B0 28 ; LD A,#0x28
238E: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2390: B0 00 ; LD A,#0x00
2392: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2394: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2396: 78 80 ; [0x2080] = 0x0E (S10: H-flip)
2398: B4 13 ; LD BR,#0x13 (OAM page)
239A: B0 10 ; LD A,#16
239C: 78 00 ; [0x1300] = 16 (sprite 0 X)
239E: B0 10 ; LD A,#16
23A0: 78 01 ; [0x1301] = 16 (sprite 0 Y)
23A2: B0 00 ; LD A,#0
23A4: 78 02 ; [0x1302] = 0 (sprite 0 tile)
23A6: B0 09 ; LD A,#0x09
23A8: 78 03 ; [0x1303] = 0x09 (sprite 0 flags)
23AA: B0 00 ; LD A,#0x00
23AC: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
23AE: F3 7B FE ; JRL _poll
23B1: B4 20 ; LD BR,#0x20 (register page)
23B3: B0 00 ; LD A,#0x00
23B5: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
23B7: B0 28 ; LD A,#0x28
23B9: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
23BB: B0 00 ; LD A,#0x00
23BD: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
23BF: B0 0E ; LD A,#0x0E (LCD | map | sprites)
23C1: 78 80 ; [0x2080] = 0x0E (S11: V-flip)
23C3: B4 13 ; LD BR,#0x13 (OAM page)
23C5: B0 10 ; LD A,#16
23C7: 78 00 ; [0x1300] = 16 (sprite 0 X)
23C9: B0 10 ; LD A,#16
23CB: 78 01 ; [0x1301] = 16 (sprite 0 Y)
23CD: B0 00 ; LD A,#0
23CF: 78 02 ; [0x1302] = 0 (sprite 0 tile)
23D1: B0 0A ; LD A,#0x0A
23D3: 78 03 ; [0x1303] = 0x0A (sprite 0 flags)
23D5: B0 00 ; LD A,#0x00
23D7: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
23D9: F3 50 FE ; JRL _poll
23DC: B4 20 ; LD BR,#0x20 (register page)
23DE: B0 00 ; LD A,#0x00
23E0: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
23E2: B0 28 ; LD A,#0x28
23E4: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
23E6: B0 00 ; LD A,#0x00
23E8: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
23EA: B0 0E ; LD A,#0x0E (LCD | map | sprites)
23EC: 78 80 ; [0x2080] = 0x0E (S12: invert)
23EE: B4 13 ; LD BR,#0x13 (OAM page)
23F0: B0 10 ; LD A,#16
23F2: 78 00 ; [0x1300] = 16 (sprite 0 X)
23F4: B0 10 ; LD A,#16
23F6: 78 01 ; [0x1301] = 16 (sprite 0 Y)
23F8: B0 00 ; LD A,#0
23FA: 78 02 ; [0x1302] = 0 (sprite 0 tile)
23FC: B0 0C ; LD A,#0x0C
23FE: 78 03 ; [0x1303] = 0x0C (sprite 0 flags)
2400: B0 00 ; LD A,#0x00
2402: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
2404: F3 25 FE ; JRL _poll
2407: B4 20 ; LD BR,#0x20 (register page)
2409: B0 00 ; LD A,#0x00
240B: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
240D: B0 28 ; LD A,#0x28
240F: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2411: B0 00 ; LD A,#0x00
2413: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2415: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2417: 78 80 ; [0x2080] = 0x0E (S13: bit 6 only, no sprite)
2419: B4 13 ; LD BR,#0x13 (OAM page)
241B: B0 10 ; LD A,#16
241D: 78 00 ; [0x1300] = 16 (sprite 0 X)
241F: B0 10 ; LD A,#16
2421: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2423: B0 00 ; LD A,#0
2425: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2427: B0 40 ; LD A,#0x40
2429: 78 03 ; [0x1303] = 0x40 (sprite 0 flags)
242B: B0 00 ; LD A,#0x00
242D: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
242F: F3 FA FD ; JRL _poll
2432: B4 20 ; LD BR,#0x20 (register page)
2434: B0 00 ; LD A,#0x00
2436: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2438: B0 28 ; LD A,#0x28
243A: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
243C: B0 00 ; LD A,#0x00
243E: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2440: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2442: 78 80 ; [0x2080] = 0x0E (S14: raw X 0)
2444: B4 13 ; LD BR,#0x13 (OAM page)
2446: B0 00 ; LD A,#0
2448: 78 00 ; [0x1300] = 0 (sprite 0 X)
244A: B0 10 ; LD A,#16
244C: 78 01 ; [0x1301] = 16 (sprite 0 Y)
244E: B0 00 ; LD A,#0
2450: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2452: B0 08 ; LD A,#0x08
2454: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2456: B0 00 ; LD A,#0x00
2458: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
245A: F3 CF FD ; JRL _poll
245D: B4 20 ; LD BR,#0x20 (register page)
245F: B0 00 ; LD A,#0x00
2461: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2463: B0 28 ; LD A,#0x28
2465: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2467: B0 00 ; LD A,#0x00
2469: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
246B: B0 0E ; LD A,#0x0E (LCD | map | sprites)
246D: 78 80 ; [0x2080] = 0x0E (S15: raw X 96)
246F: B4 13 ; LD BR,#0x13 (OAM page)
2471: B0 60 ; LD A,#96
2473: 78 00 ; [0x1300] = 96 (sprite 0 X)
2475: B0 10 ; LD A,#16
2477: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2479: B0 00 ; LD A,#0
247B: 78 02 ; [0x1302] = 0 (sprite 0 tile)
247D: B0 08 ; LD A,#0x08
247F: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2481: B0 00 ; LD A,#0x00
2483: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
2485: F3 A4 FD ; JRL _poll
2488: 00 ; zero fill to 0x25FF (376 bytes)

; --- Sprite groups: 0x2600-0x267F (PRC_SPR = 0x2600) ---
; Each group is eight 8-byte tiles: mask/data top-left, mask/data
; bottom-left, then the same for the right half. Mask bit 1 is
; transparent; data bit 1 is lit. Tile 0 lights (0,0), (1,0), (15,15);
; tile 1 lights (1,0) and (2,0).

; tile 0
2600: 00 00 00 00 00 00 00 00
2608: 00 00 00 00 00 00 00 00
2610: 01 01 00 00 00 00 00 00
2618: 00 00 00 00 00 00 00 00
2620: 00 00 00 00 00 00 00 00
2628: 00 00 00 00 00 00 00 00
2630: 00 00 00 00 00 00 00 00
2638: 00 00 00 00 00 00 00 80
; tile 1
2640: 00 00 00 00 00 00 00 00
2648: 00 00 00 00 00 00 00 00
2650: 00 01 01 00 00 00 00 00
2658: 00 00 00 00 00 00 00 00
2660: 00 00 00 00 00 00 00 00
2668: 00 00 00 00 00 00 00 00
2670: 00 00 00 00 00 00 00 00
2678: 00 00 00 00 00 00 00 00
2680: 00 ; zero fill to 0x26FF (128 bytes)

; --- Map tile graphics: 0x2700-0x272F (PRC_MAP = 0x2700) ---
; tile 1 lights (0,0),(1,0); tile 3 lights a 2x2 block; tile 4 lights
; (0,0); tile 5 lights the bottom-right pixel (7,7).

2700: 00 00 00 00 00 00 00 00
2708: 01 01 00 00 00 00 00 00
2710: 00 00 00 00 00 00 00 00
2718: 03 03 00 00 00 00 00 00
2720: 01 00 00 00 00 00 00 00
2728: 00 00 00 00 00 00 00 80
2730: 00 ; zero fill to 0x27FF (208 bytes)

; --- Blank map region: 0x2800-0x28FF ---
; Sprite-only scenes point PRC_MAP here so the map stage clears the
; hardware frame buffer before the sprite stage composites.
2800: 00 ; zero fill to 0x28FF (256 bytes)
