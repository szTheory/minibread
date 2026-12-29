; MiniBread authored reset witness
;
; Provenance: instruction encodings and bus-cycle counts are derived from
; documented facts in the Epson S1C88 Core CPU Manual (MF658-05, 2001).
; No manual text or tables were copied. PokeMini and SameBoy were read for
; behavior and structure only; no code was copied.
;
; These images are original, synthetic bytes authored for MiniBread. They
; contain no firmware, retail cartridge data or owner save. The witness is
; synthetic evidence only; the declared cycle values are profile bus cycles,
; not a hardware-verified timing claim.
;
; Address map (declared profile):
;   BIOS       0x0000-0x0FFF  read-only   4096 bytes
;   RAM        0x1000-0x1FFF  read-write  4096 bytes
;   registers  0x2000-0x20FF  read-write   256 bytes
;   cartridge  0x2100-0x21FF  read-only   256 bytes (marker cell at 0x21FF)
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

; --- BIOS image: 4096 bytes, mapped at 0x0000-0x0FFF ---
0000: 10 00 ; reset vector, little-endian word -> PC 0x0010
0002: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 ; zero fill to 0x000F (14 bytes)
0010: CF 6E 00 20 ; LD SP,#0x2000   4 bus cycles
0014: B4 21 ; LD BR,#0x21   2 bus cycles
0016: CE C4 00 ; LD NB,#0x00   4 bus cycles
0019: F3 E7 20 ; JRL 0x2102   3 bus cycles (0x0019 + 0x20E7 + 2)
001C: FF ; 0xFF padding to 0x0FFF (4068 bytes)

; --- Cartridge image: 256 bytes, mapped at 0x2100-0x21FF ---
2100: 4D 4E ; "MN" cartridge marker
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
2108: 00 ; zero fill: IRQ vectors and reserved header to 0x21A3 (156 bytes)
21A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
21AC: 48 4D 42 45 ; game code "HMBE"
21B0: 4D 49 4E 49 42 52 45 41 44 00 00 00 ; title "MINIBREAD"
21BC: 32 50 ; "2P"
21BE: 00 ; zero fill to 0x21CF (18 bytes)
21D0: F0 0F ; CARS 0x21E0   5 bus cycles (target 0x21D0 + 1 + 0x0F)
21D2: B4 21 ; LD BR,#0x21   2 bus cycles
21D4: B0 A5 ; LD A,#0xA5   2 bus cycles
21D6: 78 FF ; LD [BR:0xFF],A   3 bus cycles -> marker 0x21FF
21D8: F1 FF ; JRS self-loop   2 bus cycles (0x21D8 + 1 + 0xFF; not reached on success)
21DA: FF ; 0xFF padding to 0x21DF (6 bytes)
21E0: B0 5A ; LD A,#0x5A   2 bus cycles
21E2: 02 4B ; ADD A,#0x4B   2 bus cycles
21E4: 32 A5 ; CP A,#0xA5   2 bus cycles
21E6: E7 05 ; JRS NZ,0x21EC   2 bus cycles (0x21E6 + 1 + 0x05; not taken, Z=1)
21E8: F8 ; RET   4 bus cycles (pops return 0x21D2)
21E9: FF FF FF ; 0xFF padding (3 bytes)
21EC: B0 00 ; fail: LD A,#0x00   2 bus cycles
21EE: 78 FF ; fail: LD [BR:0xFF],A   3 bus cycles -> wrong marker 0x00
21F0: F1 FF ; fail: JRS self-loop   2 bus cycles (0x21F0 + 1 + 0xFF)
21F2: FF ; 0xFF padding to 0x21FE (13 bytes)
21FF: 00 ; marker cell (bus latch; not a ROM store)

; --- Success-path bus-cycle accounting ---
; BIOS:       4 + 2 + 4 + 3 = 13
; header:     4 + 3         = 7
; CARS:       5             = 5
; subroutine: 2 + 2 + 2 + 2 + 4 = 12
; cart entry: 2 + 2 + 3     = 7
; total:      13 + 7 + 5 + 12 + 7 = 44 declared bus cycles

; --- Planted fault variants: 256 bytes each, mapped at 0x2100-0x21FF ---
;
; Each variant is an original MiniBread cartridge derived from the witness.
; Every variant keeps the witness header fields and the 0x2102 reset handoff
; (CE C4 00) and changes only the cartridge entry or stop path below. The
; shared 4096-byte BIOS drives all of them, so a variant differs from the
; witness only in the bytes listed here.

; planted_wrong_marker.min: entry jumps to the witness fail path.
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 E5 00 ; JRL 0x21EC   3 bus cycles (0x2105 + 0x00E5 + 2)
21EC: B0 00 ; fail: LD A,#0x00   2 bus cycles
21EE: 78 FF ; fail: LD [BR:0xFF],A   3 bus cycles -> marker 0x00
21F0: F1 FF ; fail: JRS self-loop (not reached: the marker stops the run)
; Expected stop: marker_reached with marker value 0x00. Status is
; check_failure and the runner exits 1; this is not a fault (exit 3).

; planted_unsupported.min: entry jumps to an undefined first-byte cell.
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
21D0: 7C ; undefined first-byte cell -> unsupported_opcode
21D1: FF ; 0xFF padding
; Expected stop: unsupported_opcode at PC 0x21D0 with opcode_len 1 and
; opcode[0] 0x7C; the runner exits 3. fixtures/planted_unsupported.asm is the
; documentation of record for this variant. The earlier CE D8 (MLT) cell was
; migrated because plan 05-03 implements MLT.

; planted_illegal_access.min: entry jumps to a store above the cartridge window.
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
21D0: B4 22 ; LD BR,#0x22   2 bus cycles
21D2: B0 A5 ; LD A,#0xA5   2 bus cycles
21D4: 78 00 ; LD [BR:0x00],A -> 0x2200 (unmapped) -> illegal_access
; Expected stop: illegal_access at address 0x2200; the runner exits 3.

; planted_marker_masked.min: entry pushes onto the marker address and faults.
; PUSH BA writes the high byte 0xA5 to the marker at 0x21FF (latching it) and
; then faults writing the low byte to the read-only 0x21FE in the same
; instruction. The runner must stop at the fault, not report the marker.
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
21D0: CF 6E 00 22 ; LD SP,#0x2200   4 bus cycles
21D4: B1 A5 ; LD B,#0xA5   2 bus cycles
21D6: A0 ; PUSH BA -> 0xA5 to 0x21FF (marker latch), then low byte to
     ; read-only 0x21FE -> illegal_access
; Expected stop: illegal_access at address 0x21FE with instr_pc 0x21D6; the
; runner exits 3. The marker latch (0x21FF = 0xA5) must not produce a pass.

; planted_budget.min: entry jumps to a one-instruction self-loop.
2102: CE C4 00 ; LD NB,#0x00   4 bus cycles
2105: F3 C9 00 ; JRL 0x21D0   3 bus cycles (0x2105 + 0x00C9 + 2)
21D0: F1 FF ; JRS self-loop   2 bus cycles
; Expected stop: cycle_budget_exhausted at or after the budget with
; --cycles 40. The loop is reached after the 20-cycle BIOS/header handoff
; (13 BIOS + 7 cartridge entry) and then runs 2 cycles per iteration.
