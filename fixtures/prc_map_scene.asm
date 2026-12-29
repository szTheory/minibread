; MiniBread authored prc_map_scene cartridge (PRC map-stage oracle)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The scene is
; synthetic evidence only. The PRC map base, the PRC_MODE bits, the 12x16
; map layout and the 8x8 1-bpp column-major tile format (eight bytes, one per
; column, LSB = top pixel) are declared profile values derived from the cited
; community documentation; they are not a hardware-verified claim.
;
; The scene proves one authored frame through the map stage:
;   - PRC_MAP = 0x2200 via $2082-$2084 (low, mid, high)
;   - PRC_MODE = 0x0A (LCD/copy | map enable) via $2080
;   - map entry 0 = tile 1 at $1360
;   - tile 0 is blank at $2200; tile 1 at $2208 has column bytes 0x01, 0x01
;   - then a self-loop
; The visible result is exactly two lit pixels at (0,0) and (1,0), and the
; CRC32 of the 768-byte logical frame is 0xEC4A13DC. The runner test in
; tests/prc_scene.sh asserts that documented hash; never update it without a
; second signal.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x24FF  read-only  1024 bytes
;
; The image is mapped at 0x2100 upward, so 0x2200-0x220F are inside the
; cartridge. The "MN" marker is at file offset 0 and the eight-byte NINTENDO
; discriminator is at file offset 0xA4, so the loader accepts the image with
; --cart-layout trimmed.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 1024 bytes, mapped at 0x2100-0x24FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: B4 20 ; LD BR,#0x20   2 bus cycles
2104: B0 00 ; LD A,#0x00
2106: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
2108: B0 22 ; LD A,#0x22
210A: 78 83 ; [0x2083] = 0x22 (PRC_MAP mid)
210C: B0 00 ; LD A,#0x00
210E: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2110: B0 0A ; LD A,#0x0A (LCD/copy | map enable)
2112: 78 80 ; [0x2080] = PRC_MODE
2114: B4 13 ; LD BR,#0x13 (map page)
2116: B0 01 ; LD A,#0x01 (tile 1)
2118: 78 60 ; [0x1360] = map entry 0
211A: F3 FE FF ; JRL self (0x211A + 2 - 2)
211D: 00 ; zero fill to 0x21A3 (135 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator
21AC: 00 ; zero fill to 0x21FF (84 bytes)
2200: 00 00 00 00 00 00 00 00 ; tile 0: blank default for every zero entry
2208: 01 01 00 00 00 00 00 00 ; tile 1: 2 lit pixels at (0,0) and (1,0)
2210: 00 ; zero fill to 0x24FF (752 bytes)
