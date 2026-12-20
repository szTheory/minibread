; MiniBread synthetic FreeBIOS-like negative fixture
;
; Provenance: these are original, synthetic bytes authored for MiniBread.
; They contain no firmware, retail cartridge data, owner save or copied
; material. The image deliberately omits the header discriminator at 0x0E1A,
; so the structural identity check rejects it as missing_nintendo. It is the
; redistributable proof that a FreeBIOS-like image is refused structurally,
; without any firmware hash.
;
; File: fixtures/freebios_like.bin
; Size: 4096 bytes
;
; Format: four uppercase hex digits, colon, then uppercase hex bytes separated
; by single spaces, then an optional "; comment". Comment lines begin with ";".
; Padding is documented as a range on the first line of the range.

0000: 9A 00 ; reset vector, little-endian word -> PC 0x009A
0002: FF ; 0xFF fill to 0x0099 (152 bytes)
009A: FE ; unsupported opcode (never reached: identity rejects first)
009B: FF ; 0xFF fill to the end; 0x0E1A carries no header discriminator
