; MiniBread authored planted-unsupported cartridge
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. These are original, synthetic bytes
; authored for MiniBread; they contain no firmware, retail cartridge data or
; owner save.
;
; File: fixtures/planted_unsupported.min
; Size: 256 bytes, mapped at 0x2100-0x21FF (cartridge address == file offset
; + 0x2100). This file is the documentation of record for the variant. The
; shared 4096-byte BIOS is fixtures/bios_reset_witness.bin.
;
; The variant keeps the reset witness header and handoff and changes only the
; planted stop path. The entry at 0x2102 loads NB=0, jumps to 0x21D0, and the
; byte there is 0x7C, an undefined first-byte cell in the fact table
; (Appendix A). The decoder records unsupported_opcode at PC 0x21D0 with
; opcode_len 1 and opcode[0] = 0x7C.
;
; Migration note: earlier revisions used CE D8 (MLT) at 0x21D0. Plan 05-03
; implements MLT, so the planted cell moved to the undefined 0x7C cell to
; keep the full gate reaching a real unsupported fault after the decoder
; completes.
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- Cartridge image: 256 bytes, mapped at 0x2100-0x21FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C8 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C8 + 3)
2108: 00 ; zero fill: IRQ vectors and reserved header to 0x21A3 (156 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21CF (18 bytes)
21D0: 7C ; undefined first-byte cell -> unsupported_opcode
21D1: FF ; 0xFF padding
21D2: B4 21 ; LD BR,#0x21 (unreached; retained from the witness subroutine)
21D4: B0 A5 ; LD A,#0xA5 (unreached)
21D6: 78 FF ; LD [BR:0xFF],A (unreached)
21D8: F1 FE ; JRS self-loop (unreached)
21DA: FF ; 0xFF padding to 0x21DF (6 bytes)
21E0: B0 5A ; LD A,#0x5A (unreached)
21E2: 02 4B ; ADD A,#0x4B (unreached)
21E4: 32 A5 ; CP A,#0xA5 (unreached)
21E6: E7 04 ; JRS NZ,0x21EC (unreached)
21E8: F8 ; RET (unreached)
21E9: FF FF FF ; 0xFF padding (3 bytes)
21EC: B0 00 ; LD A,#0x00 (unreached)
21EE: 78 FF ; LD [BR:0xFF],A (unreached)
21F0: F1 FE ; JRS self-loop (unreached)
21F2: FF ; 0xFF padding to 0x21FE (13 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; Expected stop: unsupported_opcode at PC 0x21D0, opcode_len 1, opcode[0]
; 0x7C. The runner exits 3. tests/test_faults.c asserts the PC and byte;
; tests/planted_fault.sh asserts the reason and exit code.
