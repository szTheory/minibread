; MiniBread synthetic full-layout cartridge fixture
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image exists only to exercise the full-address-space layout
; (file offset == cartridge address, header at 0x2100) and the 21-bit mirror.
;
; File: fixtures/cart_layout_full.min
; Size: 524288 bytes (512 KiB, power of two)
;
; Layout (file offset == cartridge address):
;   0x000000-0x002101  zero fill (8450 bytes)
;   0x002102           0x7C, the fast-boot entry byte (undefined first-byte
;                      cell, so the fast-boot tracer faults there with the
;                      full opcode context instead of executing a NOP)
;   0x002103-0x0021A3  zero fill (161 bytes)
;   0x0021A4-0x0021AB  "NINTENDO" header discriminator (8 bytes)
;   0x0021AC-0x07FFFF  zero fill (to the end of the 512 KiB image)
;
; The header sits at cartridge address 0x2100, so the declared plausible
; header is the byte sequence at header offset 0x2100 + 0xA4 = 0x21A4.
; Detection therefore resolves this image as "full" under --cart-layout auto.
;
; The 0x7C at 0x2102 is the undefined cell the fast-boot path reports. It
; replaces the former 0x00 byte so the fault is an unsupported-opcode stop
; with opcode 0x7C, not a guessed instruction. The NINTENDO header at 0x21A4
; is unchanged.
;
; No cartridge C mirror is tracked: tests/test_loader.c builds the same image
; in memory and tests/test_bus.c builds the full mapping in memory. The
; runner reads this tracked file for the end-to-end tracer.
;
; The image is zero except for the entry byte and the header, so a first
; fault after the BIOS handoff is expected. It is a layout probe, not a
; playable scene.

000000: 00 ; zero fill to 0x002101 (8450 bytes)
002102: 7C ; undefined first-byte cell at the fast-boot entry
002103: 00 ; zero fill to 0x0021A3 (161 bytes)
0021A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
0021AC: 00 ; zero fill to 0x07FFFF (513756 bytes)
