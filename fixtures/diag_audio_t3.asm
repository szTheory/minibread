; MiniBread authored Timer 3 audio probe (diag_audio_t3)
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
; The probe enters at 0x2102 (the declared reset vector), enables the OSC3
; global oscillator in TMR1 OSC 0x2019 bit 5, selects OSC3 and PST 0 for TMR3
; (0x201D/0x201C), programs the 16-bit preset 4544 at 0x204A/0x204B and pivot
; 2272 at 0x204C/0x204D, starts TMR3 (0x2048 MODE16|PTRUN|PSET), sets AUD_VOL 3
; and AUD_CTRL 0, then loops. The declared tone is 440 Hz at 50% duty.
;
; The PTM register map, the OSC/PRTF select, the PST prescaler, the 440 Hz
; preset/pivot values and the 0/50/50/100% volume map are declared profile
; values derived from the cited community documentation; the image is
; original synthetic data.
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
2104: B0 20 ; TMR1 OSC: enable the OSC3 global oscillator (bit 5)
2106: 78 19
2108: B0 08 ; TMR3 SCALE: enable, PST 0
210A: 78 1C
210C: B0 00 ; TMR3 OSC: OSC3 (PRTF = 0)
210E: 78 1D
2110: B0 86 ; TMR3 CTRL: MODE16 | PTRUN | PSET
2112: 78 48
2114: B0 C0 ; preset low
2116: 78 4A
2118: B0 11 ; preset high (4544)
211A: 78 4B
211C: B0 E0 ; pivot low
211E: 78 4C
2120: B0 08 ; pivot high (2272)
2122: 78 4D
2124: B0 03 ; AUD_VOL = 3 (100%)
2126: 78 71
2128: B0 00 ; AUD_CTRL = 0 (unmuted)
212A: 78 70
212C: F1 FF ; loop: JRS to 0x212C
212E: 00 ; zero fill to 0x21A3 (118 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator at offset 0xA4
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x24FF (834 bytes)
