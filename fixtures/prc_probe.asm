; MiniBread authored prc_probe cartridge (PRC size/scroll/invert oracle)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The PRC map
; base, the PRC_MODE bits, the four map sizes, the 7-bit clamped scroll
; rule, the row-major map and the 8x8 1-bpp column-major tile format are
; declared profile values derived from the cited community documentation;
; they are not a hardware-verified claim.
;
; The scene polls the PRC_RATE high nibble at $2081 and advances one scene
; on each change. Frame 0 renders S2; frames 1-5 render S3, S6, S7, S8 and
; S9 in order. The visible results are documented in the scene comments
; below; tests/test_prc_probe.c asserts the per-frame CRC32 and the
; targeted pixels. Never update an expected hash without a second signal.
;
;   S2  mode 0, entry 0 = tile 1: two lit pixels at (0,0) and (1,0)
;   S3  mode 0 inverted: 6142 lit pixels
;   S6  mode 1 16x12, X scroll 8: tile 3's 2x2 block at (0,0)..(1,1)
;   S7  mode 2 24x8, X scroll 96: tile 4 at (0,0), tile 5 at (95,7)
;   S8  mode 3 24x16, X 96 and Y 64: tile 4 at (0,0), tile 5 at (95,63)
;   S9  mode 1, X 200 (masked 72 > 32) rejected: identical to S6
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
; at PRC_MAP = 0x2400; the map is written at $1360 in RAM.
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

; --- Scene code: 0x2200-0x22BF ---

_start: ; scene entry

2200: B4 20 ; LD BR,#0x20 (register page)
2202: B0 00 ; LD A,#0x00
2204: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2206: B0 24 ; LD A,#0x24
2208: 78 83 ; [0x2083] = 0x24 (PRC_MAP mid)
220A: B0 00 ; LD A,#0x00
220C: 78 84 ; [0x2084] = 0x00 (PRC_MAP high -> 0x2400)
220E: B4 13 ; LD BR,#0x13 (map page)
2210: B0 01 ; LD A,#0x01 (tile 1)
2212: 78 60 ; [0x1360] = 1 (S2: map row 0, col 0)
2214: B4 20 ; LD BR,#0x20 (register page)
2216: B0 0A ; LD A,#0x0A (LCD | map, mode 0)
2218: 78 80 ; [0x2080] = 0x0A (S2)
221A: B0 00 ; LD A,#0x00 (initial PRC_RATE high nibble)
221C: 58 ; LD H,A (last frame counter)
221D: B2 00 ; LD L,#0x00 (scene index)

_poll: ; scene entry

221F: B4 20 ; LD BR,#0x20 (register page)
2221: 44 81 ; LD A,[0x2081] (PRC_RATE)
2223: 22 F0 ; AND A,#0xF0 (high nibble)
2225: 4B ; LD B,H (last counter)
2226: 31 ; CP A,B
2227: E6 F7 ; JRS Z,_poll (no frame change)
2229: 58 ; LD H,A (record the new counter)
222A: 42 ; LD A,L (scene index)
222B: 80 ; INC A
222C: 50 ; LD L,A
222D: 32 01 ; CP A,#1
222F: EE 18 00 ; JRL Z,_s3
2232: 32 02 ; CP A,#2
2234: EE 1C 00 ; JRL Z,_s6
2237: 32 03 ; CP A,#3
2239: EE 2E 00 ; JRL Z,_s7
223C: 32 04 ; CP A,#4
223E: EE 44 00 ; JRL Z,_s8
2241: 32 05 ; CP A,#5
2243: EE 5A 00 ; JRL Z,_s9
2246: F3 D7 FF ; JRL _poll (no scene left)

_s3: ; scene entry

2249: B4 20 ; LD BR,#0x20 (register page)
224B: B0 0B ; LD A,#0x0B (LCD | map | invert, mode 0)
224D: 78 80 ; [0x2080] = 0x0B (S3: same map inverted)
224F: F3 CE FF ; JRL _poll

_s6: ; scene entry

2252: B4 13 ; LD BR,#0x13 (map page)
2254: B0 03 ; LD A,#0x03 (tile 3)
2256: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
2258: B4 20 ; LD BR,#0x20 (register page)
225A: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
225C: 78 80 ; [0x2080] = 0x1A (S6)
225E: B0 00 ; LD A,#0x00
2260: 78 85 ; [0x2085] = 0 (Y scroll)
2262: B0 08 ; LD A,#0x08
2264: 78 86 ; [0x2086] = 8 (X scroll, max 32)
2266: F3 B7 FF ; JRL _poll

_s7: ; scene entry

2269: B4 13 ; LD BR,#0x13 (map page)
226B: B0 04 ; LD A,#0x04 (tile 4)
226D: 78 6C ; [0x136C] = 4 (mode 2 row 0, col 12)
226F: B0 05 ; LD A,#0x05 (tile 5)
2271: 78 77 ; [0x1377] = 5 (mode 2 row 0, col 23)
2273: B4 20 ; LD BR,#0x20 (register page)
2275: B0 2A ; LD A,#0x2A (LCD | map, mode 2 24x8)
2277: 78 80 ; [0x2080] = 0x2A (S7)
2279: B0 00 ; LD A,#0x00
227B: 78 85 ; [0x2085] = 0 (Y scroll, max 0)
227D: B0 60 ; LD A,#0x60
227F: 78 86 ; [0x2086] = 96 (X scroll, max 96)
2281: F3 9C FF ; JRL _poll

_s8: ; scene entry

2284: B4 14 ; LD BR,#0x14 (map page for row 8)
2286: B0 04 ; LD A,#0x04 (tile 4)
2288: 78 2C ; [0x142C] = 4 (mode 3 row 8, col 12)
228A: B0 05 ; LD A,#0x05 (tile 5)
228C: 78 DF ; [0x14DF] = 5 (mode 3 row 15, col 23)
228E: B4 20 ; LD BR,#0x20 (register page)
2290: B0 3A ; LD A,#0x3A (LCD | map, mode 3 24x16)
2292: 78 80 ; [0x2080] = 0x3A (S8)
2294: B0 60 ; LD A,#0x60
2296: 78 86 ; [0x2086] = 96 (X scroll, max 96)
2298: B0 40 ; LD A,#0x40
229A: 78 85 ; [0x2085] = 64 (Y scroll, max 64)
229C: F3 81 FF ; JRL _poll

_s9: ; scene entry

229F: B4 13 ; LD BR,#0x13 (map page)
22A1: B0 00 ; LD A,#0x00
22A3: 78 6C ; [0x136C] = 0 (clear S7 mode-1 col 12)
22A5: 78 77 ; [0x1377] = 0 (clear S7 mode-1 row 1 col 7)
22A7: B0 03 ; LD A,#0x03 (tile 3, the S6 baseline)
22A9: 78 61 ; [0x1361] = 3 (mode 1 row 0, col 1)
22AB: B4 20 ; LD BR,#0x20 (register page)
22AD: B0 1A ; LD A,#0x1A (LCD | map, mode 1 16x12)
22AF: 78 80 ; [0x2080] = 0x1A (S9)
22B1: B0 00 ; LD A,#0x00
22B3: 78 85 ; [0x2085] = 0 (restore Y scroll)
22B5: B0 08 ; LD A,#0x08
22B7: 78 86 ; [0x2086] = 8 (restore the S6 X origin)
22B9: B0 C8 ; LD A,#0xC8
22BB: 78 86 ; [0x2086] = 200 -> masked 72 > max 32, rejected
22BD: F3 60 FF ; JRL _poll

22C0: 00 ; zero fill to 0x23FF (320 bytes)

; --- Tile graphics: 0x2400-0x242F (PRC_MAP = 0x2400) ---
2400: 00 00 00 00 00 00 00 00 ; tile 0: blank default
2408: 01 01 00 00 00 00 00 00 ; tile 1: (0,0) and (1,0)
2410: 00 00 00 00 00 00 00 00 ; tile 2: blank
2418: 03 03 00 00 00 00 00 00 ; tile 3: 2x2 block (0,0)..(1,1)
2420: 01 00 00 00 00 00 00 00 ; tile 4: (0,0)
2428: 00 00 00 00 00 00 00 80 ; tile 5: (7,7), the bottom-right pixel
2430: 00 ; zero fill to 0x28FF (1232 bytes)
