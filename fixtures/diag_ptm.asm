; MiniBread authored PTM layout probe (diag_ptm)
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
; The probe enters at 0x2102 (the declared reset vector), enables both global
; oscillators in TMR1 OSC 0x2019 (bits 4 and 5) and selects OSC3, then writes
; three candidate layouts:
;
;   PTM_A 0x2018-0x2037  declared layout: SCALE enable and PST 1, CTRL
;                        PTRUN bit 2. It must run at the declared 4 MHz / 8
;                        rate (500 kHz).
;   PTM_B 0x201A-0x203F  alternate PTRUN: CTRL bit 4 only. The declared bit 2
;                        is clear, so it must not run at all.
;   PTM_C 0x201C-0x204F  alternate PST: SCALE bit 2 (the registers-page
;                        encoding of PST 1). The declared 3-bit field reads
;                        value 4, so it must run at 4 MHz / 128 (31,250 Hz),
;                        not the alternate layout's 500 kHz.
;
; Each unit gets preset 200 and pivot 100. The test advances a fixed number
; of guest cycles after the probe has configured all three units and compares
; the live CNT_L reads through the bus: A decreases about one tick per four
; bus cycles, B never decreases, and C decreases about sixteen times slower
; than A. That proves the declared PTRUN and PST positions in both directions.
;
; The register map, the OSC/PRTF select, the PST prescaler positions, the
; control bit positions and the 500 kHz / 31,250 Hz rates are declared profile
; values derived from the cited community documentation; the image is
; original synthetic data. The conflict between the registers-page and
; timers-page layouts and the chosen starting layout are recorded in
; docs/audio-ptm-provenance.md. The local title trace in plan 08-07 pins the
; real layout.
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
2104: B0 30 ; TMR1 OSC: enable the OSC1 and OSC3 global oscillators
2106: 78 19
; PTM_A: declared layout, PST 1 (bits 0-2), PTRUN bit 2.
2108: B0 09 ; SCALE: enable, PST 1
210A: 78 18
210C: B0 04 ; CTRL_L: PTRUN bit 2, 8-bit mode
210E: 78 30
2110: B0 C8 ; PRE_L = 200
2112: 78 32
2114: B0 64 ; PVT_L = 100
2116: 78 34
; PTM_B: alternate PTRUN bit 4 only; the declared bit 2 stays clear.
2118: B0 09 ; SCALE: enable, PST 1
211A: 78 1A
211C: B0 00 ; OSC: OSC3
211E: 78 1B
2120: B0 10 ; CTRL_L: alternate PTRUN bit 4 only
2122: 78 38
2124: B0 C8 ; PRE_L = 200
2126: 78 3A
2128: B0 64 ; PVT_L = 100
212A: 78 3C
; PTM_C: alternate PST encoding (bit 2), declared PTRUN bit 2.
212C: B0 0C ; SCALE: enable, alternate PST 1 encoding; declared field reads 4
212E: 78 1C
2130: B0 00 ; OSC: OSC3
2132: 78 1D
2134: B0 04 ; CTRL_L: PTRUN bit 2, 8-bit mode
2136: 78 48
2138: B0 C8 ; PRE_L = 200
213A: 78 4A
213C: B0 64 ; PVT_L = 100
213E: 78 4C
2140: F1 FF ; loop: JRS to 0x2140
2142: 00 ; zero fill to 0x21A3 (98 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO" discriminator at offset 0xA4
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x24FF (834 bytes)
