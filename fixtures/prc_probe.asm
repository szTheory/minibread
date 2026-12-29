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
; on each change. Frame 0 renders S0; frames 1-16 render S1, S2, S3, S6, S7,
; S8, S9, S4, S5, S16, S10, S11, S12, S13, S14 and S15 in order. The visible
; results are documented in the scene comments below;
; tests/test_prc_probe.c asserts the per-frame CRC32 and the targeted
; pixels. Never update an expected hash without a second signal.
;
;   S0  PRC_MODE 0 with a marker at $1000: copy gate closed, blank frame
;   S1  PRC_MODE $08 (copy only): the marker appears at (0,0)
;   S2  mode 0, entry 0 = tile 1: two lit pixels at (0,0) and (1,0)
;   S3  mode 0 inverted: 6142 lit pixels
;   S6  mode 1 16x12, X scroll 8: tile 3's 2x2 block at (0,0)..(1,1)
;   S7  mode 2 24x8, X scroll 96: tile 4 at (0,0), tile 5 at (95,7)
;   S8  mode 3 24x16, X 96 and Y 64: tile 4 at (0,0), tile 5 at (95,63)
;   S9  mode 1, X 200 (masked 72 > 32) rejected: identical to S6
;   S4  sprite only at raw (16,16): tile 0 lights (0,0), (1,0), (15,15)
;   S5  map plus sprite using its own map/tile base at 0x2740: the sprite
;       clears the map pixel at (0,0) and lights (1,0) and (2,0), so the
;       sprite composites over the map; the planted variant cannot touch it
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

; --- Scene code: 0x2200-0x24A9 ---

; _init at 0x2200: common bases, the S0 marker and scene 0.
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
221A: B4 10 ; LD BR,#0x10 (frame buffer page)
221C: B0 01 ; LD A,#0x01 (marker byte)
221E: 78 00 ; [0x1000] = 1 (S0 marker)
2220: B4 20 ; LD BR,#0x20 (register page)
2222: B0 00 ; LD A,#0x00
2224: 78 80 ; [0x2080] = 0x00 (S0: copy gate closed)
2226: B0 00 ; LD A,#0x00 (initial PRC_RATE high nibble)
2228: 58 ; LD H,A (last frame counter)
2229: B2 00 ; LD L,#0x00 (scene index)

; _poll at 0x222B: wait for a PRC_RATE high-nibble change.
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

; Dispatch at 0x2239: increment the scene index, then branch.
2239: 32 01 ; CP A,#1
223B: EE 4F 00 ; JRL Z,_s1
223E: 32 02 ; CP A,#2
2240: EE 53 00 ; JRL Z,_s2
2243: 32 03 ; CP A,#3
2245: EE 5D 00 ; JRL Z,_s3
2248: 32 04 ; CP A,#4
224A: EE 61 00 ; JRL Z,_s6
224D: 32 05 ; CP A,#5
224F: EE 73 00 ; JRL Z,_s7
2252: 32 06 ; CP A,#6
2254: EE 89 00 ; JRL Z,_s8
2257: 32 07 ; CP A,#7
2259: EE 9F 00 ; JRL Z,_s9
225C: 32 08 ; CP A,#8
225E: EE BB 00 ; JRL Z,_s4
2261: 32 09 ; CP A,#9
2263: EE DD 00 ; JRL Z,_s5
2266: 32 0A ; CP A,#10
2268: EE 07 01 ; JRL Z,_s16
226B: 32 0B ; CP A,#11
226D: EE 39 01 ; JRL Z,_s10
2270: 32 0C ; CP A,#12
2272: EE 5F 01 ; JRL Z,_s11
2275: 32 0D ; CP A,#13
2277: EE 85 01 ; JRL Z,_s12
227A: 32 0E ; CP A,#14
227C: EE AB 01 ; JRL Z,_s13
227F: 32 0F ; CP A,#15
2281: EE D1 01 ; JRL Z,_s14
2284: 32 10 ; CP A,#16
2286: EE F7 01 ; JRL Z,_s15
2289: F3 A0 FF ; JRL _poll (no scene left)

; Scene blocks.
228C: B4 20 ; LD BR,#0x20 (register page)
228E: B0 08 ; LD A,#0x08 (copy only)
2290: 78 80 ; [0x2080] = 0x08 (S1: copy only)
2292: F3 97 FF ; JRL _poll

2295: B4 13 ; LD BR,#0x13 (map page)
2297: B0 01 ; LD A,#0x01 (tile 1)
2299: 78 60 ; [0x1360] = 1 (S2: map row 0, col 0)
229B: B4 20 ; LD BR,#0x20 (register page)
229D: B0 0A ; LD A,#0x0A (LCD | map, mode 0)
229F: 78 80 ; [0x2080] = 0x0A (S2)
22A1: F3 88 FF ; JRL _poll

22A4: B4 20 ; LD BR,#0x20 (register page)
22A6: B0 0B ; LD A,#0x0B (LCD | map | invert, mode 0)
22A8: 78 80 ; [0x2080] = 0x0B (S3: same map inverted)
22AA: F3 7F FF ; JRL _poll

22AD: B4 13 ; LD BR,#0x13 (map page)
22AF: B0 03 ; LD A,#0x03 (tile 3)
22B1: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
22B3: B4 20 ; LD BR,#0x20 (register page)
22B5: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
22B7: 78 80 ; [0x2080] = 0x1A (S6)
22B9: B0 00 ; LD A,#0x00
22BB: 78 85 ; [0x2085] = 0 (Y scroll)
22BD: B0 08 ; LD A,#0x08
22BF: 78 86 ; [0x2086] = 8 (X scroll, max 32)
22C1: F3 68 FF ; JRL _poll

22C4: B4 13 ; LD BR,#0x13 (map page)
22C6: B0 04 ; LD A,#0x04 (tile 4)
22C8: 78 6C ; [0x136C] = 4 (mode 2 row 0, col 12)
22CA: B0 05 ; LD A,#0x05 (tile 5)
22CC: 78 77 ; [0x1377] = 5 (mode 2 row 0, col 23)
22CE: B4 20 ; LD BR,#0x20 (register page)
22D0: B0 2A ; LD A,#0x2A (LCD | map, mode 2 24x8)
22D2: 78 80 ; [0x2080] = 0x2A (S7)
22D4: B0 00 ; LD A,#0x00
22D6: 78 85 ; [0x2085] = 0 (Y scroll, max 0)
22D8: B0 60 ; LD A,#0x60
22DA: 78 86 ; [0x2086] = 96 (X scroll, max 96)
22DC: F3 4D FF ; JRL _poll

22DF: B4 14 ; LD BR,#0x14 (map page for row 8)
22E1: B0 04 ; LD A,#0x04 (tile 4)
22E3: 78 2C ; [0x142C] = 4 (mode 3 row 8, col 12)
22E5: B0 05 ; LD A,#0x05 (tile 5)
22E7: 78 DF ; [0x14DF] = 5 (mode 3 row 15, col 23)
22E9: B4 20 ; LD BR,#0x20 (register page)
22EB: B0 3A ; LD A,#0x3A (LCD | map, mode 3 24x16)
22ED: 78 80 ; [0x2080] = 0x3A (S8)
22EF: B0 60 ; LD A,#0x60
22F1: 78 86 ; [0x2086] = 96 (X scroll, max 96)
22F3: B0 40 ; LD A,#0x40
22F5: 78 85 ; [0x2085] = 64 (Y scroll, max 64)
22F7: F3 32 FF ; JRL _poll

22FA: B4 13 ; LD BR,#0x13 (map page)
22FC: B0 00 ; LD A,#0x00
22FE: 78 6C ; [0x136C] = 0 (clear S7 mode-1 col 12)
2300: 78 77 ; [0x1377] = 0 (clear S7 mode-1 row 1 col 7)
2302: B0 03 ; LD A,#0x03 (tile 3, the S6 baseline)
2304: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
2306: B4 20 ; LD BR,#0x20 (register page)
2308: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
230A: 78 80 ; [0x2080] = 0x1A (S9)
230C: B0 00 ; LD A,#0x00
230E: 78 85 ; [0x2085] = 0 (restore Y scroll)
2310: B0 08 ; LD A,#0x08
2312: 78 86 ; [0x2086] = 8 (restore the S6 X origin)
2314: B0 C8 ; LD A,#0xC8
2316: 78 86 ; [0x2086] = 200 -> masked 72 > max 32, rejected
2318: F3 11 FF ; JRL _poll

231B: B4 20 ; LD BR,#0x20 (register page)
231D: B0 00 ; LD A,#0x00
231F: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2321: B0 28 ; LD A,#0x28
2323: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2325: B0 00 ; LD A,#0x00
2327: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2329: B0 0E ; LD A,#0x0E (LCD | map | sprites)
232B: 78 80 ; [0x2080] = 0x0E (S4: sprite only)
232D: B4 13 ; LD BR,#0x13 (OAM page)
232F: B0 10 ; LD A,#16
2331: 78 00 ; [0x1300] = 16 (sprite 0 X)
2333: B0 10 ; LD A,#16
2335: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2337: B0 00 ; LD A,#0
2339: 78 02 ; [0x1302] = 0 (sprite 0 tile)
233B: B0 08 ; LD A,#0x08
233D: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
233F: F3 EA FE ; JRL _poll

2342: B4 13 ; LD BR,#0x13 (map page)
2344: B0 01 ; LD A,#0x01 (tile 1)
2346: 78 60 ; [0x1360] = 1 (S5 map row 0, col 0)
2348: B0 00 ; LD A,#0x00
234A: 78 61 ; [0x1361] = 0 (clear S6's entry 1)
234C: B4 20 ; LD BR,#0x20 (register page)
234E: B0 40 ; LD A,#0x40
2350: 78 82 ; [0x2082] = 0x40 (PRC_MAP low -> 0x2740, S5's own base)
2352: B0 27 ; LD A,#0x27
2354: 78 83 ; [0x2083] = 0x27 (PRC_MAP mid -> 0x2740)
2356: B0 00 ; LD A,#0x00
2358: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
235A: B0 0E ; LD A,#0x0E (LCD | map | sprites)
235C: 78 80 ; [0x2080] = 0x0E (S5: map plus sprite)
235E: B4 13 ; LD BR,#0x13 (OAM page)
2360: B0 10 ; LD A,#16
2362: 78 00 ; [0x1300] = 16 (sprite 0 X)
2364: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2366: B0 01 ; LD A,#1
2368: 78 02 ; [0x1302] = 1 (sprite 0 tile)
236A: B0 08 ; LD A,#0x08
236C: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
236E: F3 BB FE ; JRL _poll

2371: B4 20 ; LD BR,#0x20 (register page)
2373: B0 00 ; LD A,#0x00
2375: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2377: B0 28 ; LD A,#0x28
2379: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
237B: B0 00 ; LD A,#0x00
237D: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
237F: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2381: 78 80 ; [0x2080] = 0x0E (S16: sprite 0 wins)
2383: B4 13 ; LD BR,#0x13 (OAM page)
2385: B0 10 ; LD A,#16
2387: 78 00 ; [0x1300] = 16 (sprite 0 X)
2389: B0 10 ; LD A,#16
238B: 78 01 ; [0x1301] = 16 (sprite 0 Y)
238D: B0 00 ; LD A,#0
238F: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2391: B0 08 ; LD A,#0x08
2393: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2395: B0 10 ; LD A,#16
2397: 78 04 ; [0x1304] = 16 (sprite 1 X)
2399: B0 10 ; LD A,#16
239B: 78 05 ; [0x1305] = 16 (sprite 1 Y)
239D: B0 01 ; LD A,#1
239F: 78 06 ; [0x1306] = 1 (sprite 1 tile)
23A1: B0 08 ; LD A,#0x08
23A3: 78 07 ; [0x1307] = 0x08 (sprite 1 flags)
23A5: F3 84 FE ; JRL _poll

23A8: B4 20 ; LD BR,#0x20 (register page)
23AA: B0 00 ; LD A,#0x00
23AC: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
23AE: B0 28 ; LD A,#0x28
23B0: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
23B2: B0 00 ; LD A,#0x00
23B4: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
23B6: B0 0E ; LD A,#0x0E (LCD | map | sprites)
23B8: 78 80 ; [0x2080] = 0x0E (S10: H-flip)
23BA: B4 13 ; LD BR,#0x13 (OAM page)
23BC: B0 10 ; LD A,#16
23BE: 78 00 ; [0x1300] = 16 (sprite 0 X)
23C0: B0 10 ; LD A,#16
23C2: 78 01 ; [0x1301] = 16 (sprite 0 Y)
23C4: B0 00 ; LD A,#0
23C6: 78 02 ; [0x1302] = 0 (sprite 0 tile)
23C8: B0 09 ; LD A,#0x09
23CA: 78 03 ; [0x1303] = 0x09 (sprite 0 flags)
23CC: B0 00 ; LD A,#0x00
23CE: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
23D0: F3 59 FE ; JRL _poll

23D3: B4 20 ; LD BR,#0x20 (register page)
23D5: B0 00 ; LD A,#0x00
23D7: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
23D9: B0 28 ; LD A,#0x28
23DB: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
23DD: B0 00 ; LD A,#0x00
23DF: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
23E1: B0 0E ; LD A,#0x0E (LCD | map | sprites)
23E3: 78 80 ; [0x2080] = 0x0E (S11: V-flip)
23E5: B4 13 ; LD BR,#0x13 (OAM page)
23E7: B0 10 ; LD A,#16
23E9: 78 00 ; [0x1300] = 16 (sprite 0 X)
23EB: B0 10 ; LD A,#16
23ED: 78 01 ; [0x1301] = 16 (sprite 0 Y)
23EF: B0 00 ; LD A,#0
23F1: 78 02 ; [0x1302] = 0 (sprite 0 tile)
23F3: B0 0A ; LD A,#0x0A
23F5: 78 03 ; [0x1303] = 0x0A (sprite 0 flags)
23F7: B0 00 ; LD A,#0x00
23F9: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
23FB: F3 2E FE ; JRL _poll

23FE: B4 20 ; LD BR,#0x20 (register page)
2400: B0 00 ; LD A,#0x00
2402: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2404: B0 28 ; LD A,#0x28
2406: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2408: B0 00 ; LD A,#0x00
240A: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
240C: B0 0E ; LD A,#0x0E (LCD | map | sprites)
240E: 78 80 ; [0x2080] = 0x0E (S12: invert)
2410: B4 13 ; LD BR,#0x13 (OAM page)
2412: B0 10 ; LD A,#16
2414: 78 00 ; [0x1300] = 16 (sprite 0 X)
2416: B0 10 ; LD A,#16
2418: 78 01 ; [0x1301] = 16 (sprite 0 Y)
241A: B0 00 ; LD A,#0
241C: 78 02 ; [0x1302] = 0 (sprite 0 tile)
241E: B0 0C ; LD A,#0x0C
2420: 78 03 ; [0x1303] = 0x0C (sprite 0 flags)
2422: B0 00 ; LD A,#0x00
2424: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
2426: F3 03 FE ; JRL _poll

2429: B4 20 ; LD BR,#0x20 (register page)
242B: B0 00 ; LD A,#0x00
242D: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
242F: B0 28 ; LD A,#0x28
2431: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2433: B0 00 ; LD A,#0x00
2435: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2437: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2439: 78 80 ; [0x2080] = 0x0E (S13: bit 6 only, no sprite)
243B: B4 13 ; LD BR,#0x13 (OAM page)
243D: B0 10 ; LD A,#16
243F: 78 00 ; [0x1300] = 16 (sprite 0 X)
2441: B0 10 ; LD A,#16
2443: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2445: B0 00 ; LD A,#0
2447: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2449: B0 40 ; LD A,#0x40
244B: 78 03 ; [0x1303] = 0x40 (sprite 0 flags)
244D: B0 00 ; LD A,#0x00
244F: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
2451: F3 D8 FD ; JRL _poll

2454: B4 20 ; LD BR,#0x20 (register page)
2456: B0 00 ; LD A,#0x00
2458: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
245A: B0 28 ; LD A,#0x28
245C: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
245E: B0 00 ; LD A,#0x00
2460: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2462: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2464: 78 80 ; [0x2080] = 0x0E (S14: raw X 0)
2466: B4 13 ; LD BR,#0x13 (OAM page)
2468: B0 00 ; LD A,#0
246A: 78 00 ; [0x1300] = 0 (sprite 0 X)
246C: B0 10 ; LD A,#16
246E: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2470: B0 00 ; LD A,#0
2472: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2474: B0 08 ; LD A,#0x08
2476: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2478: B0 00 ; LD A,#0x00
247A: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
247C: F3 AD FD ; JRL _poll

247F: B4 20 ; LD BR,#0x20 (register page)
2481: B0 00 ; LD A,#0x00
2483: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2485: B0 28 ; LD A,#0x28
2487: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
2489: B0 00 ; LD A,#0x00
248B: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
248D: B0 0E ; LD A,#0x0E (LCD | map | sprites)
248F: 78 80 ; [0x2080] = 0x0E (S15: raw X 96)
2491: B4 13 ; LD BR,#0x13 (OAM page)
2493: B0 60 ; LD A,#96
2495: 78 00 ; [0x1300] = 96 (sprite 0 X)
2497: B0 10 ; LD A,#16
2499: 78 01 ; [0x1301] = 16 (sprite 0 Y)
249B: B0 00 ; LD A,#0
249D: 78 02 ; [0x1302] = 0 (sprite 0 tile)
249F: B0 08 ; LD A,#0x08
24A1: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
24A3: B0 00 ; LD A,#0x00
24A5: 78 07 ; [0x1307] = 0 (disable the S16 sprite 1)
24A7: F3 82 FD ; JRL _poll

24AA: 00 ; zero fill to 0x25FF (342 bytes)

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
; (0,0); tile 5 lights the bottom-right pixel (7,7). S2 and S3 use this
; base, so fixtures/planted_prc.min changes tile 1's first byte at 0x2708.
; S5 uses its own base at 0x2740 (see below) and is unaffected.

2700: 00 00 00 00 00 00 00 00
2708: 01 01 00 00 00 00 00 00
2710: 00 00 00 00 00 00 00 00
2718: 03 03 00 00 00 00 00 00
2720: 01 00 00 00 00 00 00 00
2728: 00 00 00 00 00 00 00 80
2730: 00 ; zero fill to 0x273F (16 bytes)
; S5's own map tile graphics: PRC_MAP = 0x2740. This base is separate from
; 0x2700 so the planted one-byte variant (which changes tile 1 at 0x2708)
; cannot alter S5. Tile 1 here repeats the (0,0),(1,0) pattern.
2740: 00 00 00 00 00 00 00 00 ; tile 0 (blank)
2748: 01 01 00 00 00 00 00 00 ; tile 1 (S5 map base)
2750: 00 ; zero fill to 0x27FF (176 bytes)

; --- Blank map region: 0x2800-0x28FF ---
; Sprite-only scenes point PRC_MAP here so the map stage clears the
; hardware frame buffer before the sprite stage composites.
2800: 00 ; zero fill to 0x28FF (256 bytes)
