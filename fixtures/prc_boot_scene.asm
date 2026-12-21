; MiniBread authored prc_boot_scene cartridge (BIOS boot-screen mechanism)
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The PRC map base,
; the PRC_MODE bits, the scroll and sprite-base addresses and the 8x8 1-bpp
; column-major tile format are declared profile values derived from the cited
; community documentation; they are not a hardware-verified claim.
;
; This fixture mirrors the stock BIOS boot-screen PRC actions in order, so the
; tracked test proves the boot-screen mechanism without any private input:
;
;   stock $00D0  PRC_MODE = $02 (map enable)          -> here 0x2204
;   stock $00D0  PRC_RATE = $09                       -> here 0x2208
;   stock $00D0  map base and scroll/sprite writes    -> here 0x220C-0x2228
;   stock later  OR PRC_MODE,#$08 -> $0A (map+copy)   -> here 0x223E
;   stock $0115  decode_picture: map and tiles        -> here 0x222A-0x223A
;
; The private stock boot screen is sampled by the local trace in plan 07-06,
; not here. This fixture is not a firmware-derived golden; it proves the
; mechanism and the stage order.
;
; The cart writes a 2x2 map at $1360 and four known tiles at PRC_MAP = 0x2300.
; Tile 1 lights (0,0), tile 2 (7,0), tile 3 (0,7) and tile 4 (7,7), so the
; 2x2 map block renders four lit pixels at (0,0), (15,0), (0,15) and (15,15).
; The frame is static across declared frames. tests/test_prc_boot.c pins the
; lit count and the CRC32; never update a hash without a second signal.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x24FF  read-only  1024 bytes (marker cell at 0x21FF)
;
; The image is mapped at 0x2100 upward. The "MN" marker is at file offset 0
; and the eight-byte NINTENDO discriminator is at file offset 0xA4, so the
; loader accepts the image with --cart-layout trimmed.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 1024 bytes, mapped at 0x2100-0x24FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: F3 FC 00 ; JRL 0x2200   3 bus cycles (0x2102 + 0x00FC + 2)
2105: 00 ; zero fill to 0x21A3 (159 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator
21AC: 00 ; zero fill to 0x21FF (84 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Boot sequence code: 0x2200-0x2242 ---
2200: B4 20 ; LD BR,#0x20 (register page)
2202: B0 02 ; LD A,#0x02
2204: 78 80 ; [0x2080] = 0x02 (PRC_MODE: map enable; stock $00D0)
2206: B0 09 ; LD A,#0x09
2208: 78 81 ; [0x2081] = 0x09 (PRC_RATE; stock $00D0)
220A: B0 00 ; LD A,#0x00
220C: 78 82 ; [0x2082] = 0x00 (PRC_MAP low)
220E: B0 23 ; LD A,#0x23
2210: 78 83 ; [0x2083] = 0x23 (PRC_MAP mid -> 0x2300)
2212: B0 00 ; LD A,#0x00
2214: 78 84 ; [0x2084] = 0x00 (PRC_MAP high)
2216: B0 00 ; LD A,#0x00
2218: 78 85 ; [0x2085] = 0x00 (scroll Y)
221A: B0 00 ; LD A,#0x00
221C: 78 86 ; [0x2086] = 0x00 (scroll X)
221E: B0 00 ; LD A,#0x00
2220: 78 87 ; [0x2087] = 0x00 (sprite base low)
2222: B0 24 ; LD A,#0x24
2224: 78 88 ; [0x2088] = 0x24 (sprite base mid -> 0x2400)
2226: B0 00 ; LD A,#0x00
2228: 78 89 ; [0x2089] = 0x00 (sprite base high)
222A: B4 13 ; LD BR,#0x13 (map page)
222C: B0 01 ; LD A,#0x01
222E: 78 60 ; [0x1360] = 1 (map row 0, col 0 = tile 1)
2230: B0 02 ; LD A,#0x02
2232: 78 61 ; [0x1361] = 2 (map row 0, col 1 = tile 2)
2234: B0 03 ; LD A,#0x03
2236: 78 6C ; [0x136C] = 3 (map row 1, col 0 = tile 3)
2238: B0 04 ; LD A,#0x04
223A: 78 6D ; [0x136D] = 4 (map row 1, col 1 = tile 4)
223C: B4 20 ; LD BR,#0x20 (register page)
223E: D9 80 08 ; OR [0x2080],#0x08 -> 0x0A (map plus copy; stock later)
2241: F1 FF ; JRS -1 (self-loop; the picture is static)

; --- Map tile graphics: 0x2300-0x2327 (PRC_MAP = 0x2300) ---
; Byte x is column x; bit y is row y with LSB the top pixel.
; tile 1 lights (0,0), tile 2 (7,0), tile 3 (0,7), tile 4 (7,7).
2300: 00 00 00 00 00 00 00 00 ; tile 0 (blank)
2308: 01 00 00 00 00 00 00 00 ; tile 1
2310: 00 00 00 00 00 00 00 01 ; tile 2
2318: 80 00 00 00 00 00 00 00 ; tile 3
2320: 00 00 00 00 00 00 00 80 ; tile 4
2328: 00 ; zero fill to 0x24FF (472 bytes; includes the unused sprite base)
