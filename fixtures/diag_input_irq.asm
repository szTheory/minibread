; MiniBread authored keypad IRQ probe (diag_input_irq)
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
; The probe enters at 0x2102 (the declared reset vector), enables all eight
; keypad factors in the $2025 enable byte, writes the falling-edge selection
; to $2050 and then loops. Each iteration copies the $2029 factor byte into
; the RAM cell 0x1500, reads the RAM mode byte at 0x1501 and writes it to
; $2050. The mode byte therefore selects the edge polarity at run time:
; 0x00 selects the falling (press) edge and 0xFF selects the rising (release)
; edge. The test sets the mode byte and drives the buttons; the guest records
; the factor byte it observed so the test can prove the guest sees the same
; factor the controller latched.
;
; The keypad group priority is left at 0 (the reset value), so the factors
; latch in $2029 but are not delivered. This keeps the probe's loop running
; while the test asserts the latched factor and its declared vector; delivery
; itself is proved by the unit and machine tests. The per-key vector map is
; bit 7 Power = $2A and bits 6..0 = $2C/$2E/$30/$32/$34/$36/$38 (D-04). The
; $2050 edge polarity is the declared assumption (clear = falling/press) that
; this probe and the local title trace pin.
;
; The register map, the keypad bit order (bit 0 = A .. bit 7 = Power), the
; active-low polarity and the declared edge polarity are profile values
; derived from the cited community documentation; the image is original
; synthetic data.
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
2102: B4 20 ; BR = register window
2104: B0 FF ; A = 0xFF
2106: 78 25 ; [$2025] = 0xFF: enable every keypad factor
2108: B0 00 ; A = 0x00
210A: 78 50 ; [$2050] = 0x00: falling-edge selection
210C: B4 20 ; _loop: register window
210E: 44 29 ; A = [$2029] factor byte
2110: B4 15 ; BR = general-purpose RAM page
2112: 78 00 ; [0x1500] = observed factor
2114: B4 15 ; BR = general-purpose RAM page
2116: 44 01 ; A = [0x1501] mode byte
2118: B4 20 ; BR = register window
211A: 78 50 ; [$2050] = mode (falling 0x00 / rising 0xFF)
211C: F1 EF ; JRS 0x210C (loop)
211E: 00 ; zero fill to 0x21A3 (134 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator at offset 0xA4
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x24FF (834 bytes)
