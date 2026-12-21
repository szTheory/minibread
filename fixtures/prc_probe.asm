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
; on each change. Frame 0 renders S2; frames 1-8 render S3, S6, S7, S8,
; S9, S4, S5 and S16 in order. The visible results are documented in the
; scene comments below; tests/test_prc_probe.c asserts the per-frame CRC32
; and the targeted pixels. Never update an expected hash without a second
; signal.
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

; --- Scene code: 0x2200-0x2367 ---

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
223B: EE 27 00 ; JRL Z,_s3
223E: 32 02 ; CP A,#2
2240: EE 2B 00 ; JRL Z,_s6
2243: 32 03 ; CP A,#3
2245: EE 3D 00 ; JRL Z,_s7
2248: 32 04 ; CP A,#4
224A: EE 53 00 ; JRL Z,_s8
224D: 32 05 ; CP A,#5
224F: EE 69 00 ; JRL Z,_s9
2252: 32 06 ; CP A,#6
2254: EE 85 00 ; JRL Z,_s4
2257: 32 07 ; CP A,#7
2259: EE A7 00 ; JRL Z,_s5
225C: 32 08 ; CP A,#8
225E: EE D1 00 ; JRL Z,_s16
2261: F3 C8 FF ; JRL _poll (no scene left)
2264: B4 20 ; LD BR,#0x20 (register page)
2266: B0 0B ; LD A,#0x0B (LCD | map | invert, mode 0)
2268: 78 80 ; [0x2080] = 0x0B (S3: same map inverted)
226A: F3 BF FF ; JRL _poll
226D: B4 13 ; LD BR,#0x13 (map page)
226F: B0 03 ; LD A,#0x03 (tile 3)
2271: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
2273: B4 20 ; LD BR,#0x20 (register page)
2275: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
2277: 78 80 ; [0x2080] = 0x1A (S6)
2279: B0 00 ; LD A,#0x00
227B: 78 85 ; [0x2085] = 0 (Y scroll)
227D: B0 08 ; LD A,#0x08
227F: 78 86 ; [0x2086] = 8 (X scroll, max 32)
2281: F3 A8 FF ; JRL _poll
2284: B4 13 ; LD BR,#0x13 (map page)
2286: B0 04 ; LD A,#0x04 (tile 4)
2288: 78 6C ; [0x136C] = 4 (mode 2 row 0, col 12)
228A: B0 05 ; LD A,#0x05 (tile 5)
228C: 78 77 ; [0x1377] = 5 (mode 2 row 0, col 23)
228E: B4 20 ; LD BR,#0x20 (register page)
2290: B0 2A ; LD A,#0x2A (LCD | map, mode 2 24x8)
2292: 78 80 ; [0x2080] = 0x2A (S7)
2294: B0 00 ; LD A,#0x00
2296: 78 85 ; [0x2085] = 0 (Y scroll, max 0)
2298: B0 60 ; LD A,#0x60
229A: 78 86 ; [0x2086] = 96 (X scroll, max 96)
229C: F3 8D FF ; JRL _poll
229F: B4 14 ; LD BR,#0x14 (map page for row 8)
22A1: B0 04 ; LD A,#0x04 (tile 4)
22A3: 78 2C ; [0x142C] = 4 (mode 3 row 8, col 12)
22A5: B0 05 ; LD A,#0x05 (tile 5)
22A7: 78 DF ; [0x14DF] = 5 (mode 3 row 15, col 23)
22A9: B4 20 ; LD BR,#0x20 (register page)
22AB: B0 3A ; LD A,#0x3A (LCD | map, mode 3 24x16)
22AD: 78 80 ; [0x2080] = 0x3A (S8)
22AF: B0 60 ; LD A,#0x60
22B1: 78 86 ; [0x2086] = 96 (X scroll, max 96)
22B3: B0 40 ; LD A,#0x40
22B5: 78 85 ; [0x2085] = 64 (Y scroll, max 64)
22B7: F3 72 FF ; JRL _poll
22BA: B4 13 ; LD BR,#0x13 (map page)
22BC: B0 00 ; LD A,#0x00
22BE: 78 6C ; [0x136C] = 0 (clear S7 mode-1 col 12)
22C0: 78 77 ; [0x1377] = 0 (clear S7 mode-1 row 1 col 7)
22C2: B0 03 ; LD A,#0x03 (tile 3, the S6 baseline)
22C4: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
22C6: B4 20 ; LD BR,#0x20 (register page)
22C8: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
22CA: 78 80 ; [0x2080] = 0x1A (S9)
22CC: B0 00 ; LD A,#0x00
22CE: 78 85 ; [0x2085] = 0 (restore Y scroll)
22D0: B0 08 ; LD A,#0x08
22D2: 78 86 ; [0x2086] = 8 (restore the S6 X origin)
22D4: B0 C8 ; LD A,#0xC8
22D6: 78 86 ; [0x2086] = 200 -> masked 72 > max 32, rejected
22D8: F3 51 FF ; JRL _poll
22DB: B4 20 ; LD BR,#0x20 (register page)
22DD: B0 00 ; LD A,#0x00
22DF: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
22E1: B0 28 ; LD A,#0x28
22E3: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
22E5: B0 00 ; LD A,#0x00
22E7: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
22E9: B0 0E ; LD A,#0x0E (LCD | map | sprites)
22EB: 78 80 ; [0x2080] = 0x0E (S4: sprite only)
22ED: B4 13 ; LD BR,#0x13 (OAM page)
22EF: B0 10 ; LD A,#16
22F1: 78 00 ; [0x1300] = 16 (sprite 0 X)
22F3: B0 10 ; LD A,#16
22F5: 78 01 ; [0x1301] = 16 (sprite 0 Y)
22F7: B0 00 ; LD A,#0
22F9: 78 02 ; [0x1302] = 0 (sprite 0 tile)
22FB: B0 08 ; LD A,#0x08
22FD: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
22FF: F3 2A FF ; JRL _poll
2302: B4 13 ; LD BR,#0x13 (map page)
2304: B0 01 ; LD A,#0x01 (tile 1)
2306: 78 60 ; [0x1360] = 1 (S5 map row 0, col 0)
2308: B0 00 ; LD A,#0x00
230A: 78 61 ; [0x1361] = 0 (clear S6's entry 1)
230C: B4 20 ; LD BR,#0x20 (register page)
230E: B0 00 ; LD A,#0x00
2310: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2312: B0 27 ; LD A,#0x27
2314: 78 83 ; [0x2083] = 0x27 (PRC_MAP mid -> 0x2700)
2316: B0 00 ; LD A,#0x00
2318: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
231A: B0 0E ; LD A,#0x0E (LCD | map | sprites)
231C: 78 80 ; [0x2080] = 0x0E (S5: map plus sprite)
231E: B4 13 ; LD BR,#0x13 (OAM page)
2320: B0 10 ; LD A,#16
2322: 78 00 ; [0x1300] = 16 (sprite 0 X)
2324: 78 01 ; [0x1301] = 16 (sprite 0 Y)
2326: B0 01 ; LD A,#1
2328: 78 02 ; [0x1302] = 1 (sprite 0 tile)
232A: B0 08 ; LD A,#0x08
232C: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
232E: F3 FB FE ; JRL _poll
2331: B4 20 ; LD BR,#0x20 (register page)
2333: B0 00 ; LD A,#0x00
2335: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2337: B0 28 ; LD A,#0x28
2339: 78 83 ; [0x2083] = 0x28 (PRC_MAP mid)
233B: B0 00 ; LD A,#0x00
233D: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
233F: B0 0E ; LD A,#0x0E (LCD | map | sprites)
2341: 78 80 ; [0x2080] = 0x0E (S16: sprite 0 wins)
2343: B4 13 ; LD BR,#0x13 (OAM page)
2345: B0 10 ; LD A,#16
2347: 78 00 ; [0x1300] = 16 (sprite 0 X)
2349: B0 10 ; LD A,#16
234B: 78 01 ; [0x1301] = 16 (sprite 0 Y)
234D: B0 00 ; LD A,#0
234F: 78 02 ; [0x1302] = 0 (sprite 0 tile)
2351: B0 08 ; LD A,#0x08
2353: 78 03 ; [0x1303] = 0x08 (sprite 0 flags)
2355: B0 10 ; LD A,#16
2357: 78 04 ; [0x1304] = 16 (sprite 1 X)
2359: B0 10 ; LD A,#16
235B: 78 05 ; [0x1305] = 16 (sprite 1 Y)
235D: B0 01 ; LD A,#1
235F: 78 06 ; [0x1306] = 1 (sprite 1 tile)
2361: B0 08 ; LD A,#0x08
2363: 78 07 ; [0x1307] = 0x08 (sprite 1 flags)
2365: F3 C4 FE ; JRL _poll
2368: 00 ; zero fill to 0x25FF (664 bytes)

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
