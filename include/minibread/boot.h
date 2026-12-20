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

#endif /* MB_BOOT_H */
