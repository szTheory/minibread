#ifndef MB_BOOT_H
#define MB_BOOT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Declared boot modes (D-08).
 *
 * AUTHORED is the default and runs the authored BIOS path. STOCK requires an
 * explicitly supplied owner BIOS that passes the structural identity checks.
 * FAST is a labelled diagnostic exception: it enters the cartridge at
 * MB_CART_VECTOR_ADDR with the declared post-BIOS state, records no BIOS
 * identity, and can never support a stock-boot or playable claim.
 *
 * This module is pure: it performs no host I/O, so the boot mode and the
 * identity checks can be tested on in-memory buffers.
 */
typedef enum {
    MB_BOOT_AUTHORED = 0,
    MB_BOOT_STOCK,
    MB_BOOT_FAST
} mb_boot_mode;

/* Fixed string for a boot mode; never NULL. */
const char *mb_boot_mode_name(mb_boot_mode mode);

/*
 * Stock-BIOS structural identity (D-08). STOCK means the image passed every
 * declared check; the other results name the first failing check. The
 * discriminator result is named after the byte sequence, never the firmware
 * text, so the literal stays in fixtures only; the fixed reason string is
 * still "missing_nintendo".
 */
typedef enum {
    MB_BIOS_IDENTITY_UNKNOWN = 0,
    MB_BIOS_IDENTITY_STOCK,
    MB_BIOS_IDENTITY_BAD_SIZE,
    MB_BIOS_IDENTITY_BAD_VECTOR,
    MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR
} mb_bios_identity;

/* Fixed string for an identity result; never NULL. */
const char *mb_bios_identity_name(mb_bios_identity identity);

/*
 * Every boolean is stored from the actual check, so the report never
 * hardcodes one. checked is true whenever the check ran; on a size failure
 * the later checks do not run and their booleans stay false.
 */
typedef struct {
    bool checked;
    bool size_ok;
    bool vector_ok;
    bool nintendo_ok;
    mb_bios_identity result;
} mb_bios_identity_detail;

/*
 * Check an in-memory BIOS image. Order: length exactly MB_BIOS_IDENTITY_SIZE,
 * the little-endian word at offset 0 equals MB_BIOS_RESET_WORD, and the
 * header discriminator at MB_BIOS_DISCRIMINATOR_OFFSET. Fills *out (when
 * non-NULL) from the actual checks and returns the same result. Never does
 * host I/O and never reads a firmware hash.
 */
mb_bios_identity mb_bios_check_identity(const uint8_t *bios, size_t len,
                                        mb_bios_identity_detail *out);

#endif /* MB_BOOT_H */
