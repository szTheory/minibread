; MiniBread synthetic clean full-layout boot cartridge
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image exists only as a clean BIOS-handoff control: the stock
; BIOS reaches the cartridge entry and the entry loops on documented cells,
; so a progress run can reach a budget stop with zero unsupported opcodes.
;
; File: fixtures/cart_boot_clean.min
; Size: 524288 bytes (512 KiB, power of two)
;
; Layout (file offset == cartridge address):
;   0x000000-0x002101  zero fill (8450 bytes)
;   0x002102-0x002103  F1 FE, JRS -2 (unconditional relative jump)
;   0x002104-0x0021A3  zero fill (160 bytes)
;   0x0021A4-0x0021AB  "NINTENDO" header discriminator (8 bytes)
;   0x0021AC-0x07FFFF  zero fill (to the end of the 512 KiB image)
;
; The header sits at cartridge address 0x2100, so the plausible header is the
; byte sequence at header offset 0x2100 + 0xA4 = 0x21A4. Detection resolves
; this image as "full" under --cart-layout auto.
;
; The entry at 0x2102 is F1 FE: an unconditional JRS with rr = -2. With the
; project's "PC <- PC + rr + 1" rule (PC = instruction address), the target is
; 0x2101; that zero-filled header byte is 0x00 (ADD A,A, a valid cell), so the
; path alternates 0x2101/0x2102 and never executes an undefined cell. A cycle
; budget stops it in that loop, which is the clean BIOS-leg signal.
;
; This image is the progress tool's BIOS-leg control cart. The layout probe
; fixtures/cart_layout_full.min keeps its planted 0x7C for the fast-boot
; refusal/first-fault tests and is not used as the BIOS-leg control.
;
; No cartridge C mirror is tracked: tests/test_loader.c and tests/test_bus.c
; build their images in memory. The progress self-test reads this tracked file.

000000: 00 ; zero fill to 0x002101 (8450 bytes)
002102: F1 FE ; JRS -2; the loop stays on documented cells
002104: 00 ; zero fill to 0x0021A3 (160 bytes)
0021A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
0021AC: 00 ; zero fill to 0x07FFFF (513756 bytes)
