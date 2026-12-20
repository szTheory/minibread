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
;   0x000000-0x0021A3  zero fill (8612 bytes)
;   0x0021A4-0x0021AB  "NINTENDO" header discriminator (8 bytes)
;   0x0021AC-0x07FFFF  zero fill (to the end of the 512 KiB image)
;
; The header sits at cartridge address 0x2100, so the declared plausible
; header is the byte sequence at header offset 0x2100 + 0xA4 = 0x21A4.
; Detection therefore resolves this image as "full" under --cart-layout auto.
;
; No cartridge C mirror is tracked: tests/test_loader.c builds the same image
; in memory and tests/test_bus.c builds the full mapping in memory. The
; runner reads this tracked file for the end-to-end tracer.
;
; The image is zero except for the header bytes, so a first fault after the
; BIOS handoff is expected. It is a layout probe, not a playable scene.

000000: 00 ; zero fill to 0x0021A3 (8612 bytes)
0021A4: 4E 49 4E 54 45 4E 44 4F ; "NINTENDO"
0021AC: 00 ; zero fill to 0x07FFFF (513756 bytes)
