#include "minibread/boot.h"

#include <string.h>

#include "minibread/profile.h"

/*
 * Boot-mode names and the stock-BIOS identity check. This module is pure: it
 * reads only its arguments and performs no host I/O. The strings are a closed
 * set with an "unknown" fallback that is never NULL.
 *
 * The header discriminator is compared as raw bytes, never as a text literal,
 * so the sequence appears only in the tracked fixtures.
 */

static const uint8_t mb_bios_discriminator[8] = {
    0x4Eu, 0x49u, 0x4Eu, 0x54u, 0x45u, 0x4Eu, 0x44u, 0x4Fu
};

const char *mb_boot_mode_name(mb_boot_mode mode)
{
    switch (mode) {
    case MB_BOOT_AUTHORED:
        return "authored";
    case MB_BOOT_STOCK:
        return "stock";
    case MB_BOOT_FAST:
        return "fast";
    }
    return "unknown";
}

const char *mb_bios_identity_name(mb_bios_identity identity)
{
    switch (identity) {
    case MB_BIOS_IDENTITY_UNKNOWN:
        return "unknown";
    case MB_BIOS_IDENTITY_STOCK:
        return "stock";
    case MB_BIOS_IDENTITY_BAD_SIZE:
        return "bad_size";
    case MB_BIOS_IDENTITY_BAD_VECTOR:
        return "bad_vector";
    case MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR:
        return "missing_nintendo";
    }
    return "unknown";
}

mb_bios_identity mb_bios_check_identity(const uint8_t *bios, size_t len,
                                        mb_bios_identity_detail *out)
{
    mb_bios_identity_detail detail;

    memset(&detail, 0, sizeof(detail));
    detail.checked = true;
    detail.result = MB_BIOS_IDENTITY_UNKNOWN;

    /* Size first: an identity claim needs the declared 4096-byte image. */
    if (bios == NULL || len != (size_t)MB_BIOS_IDENTITY_SIZE) {
        detail.result = MB_BIOS_IDENTITY_BAD_SIZE;
        if (out != NULL) {
            *out = detail;
        }
        return detail.result;
    }
    detail.size_ok = true;

    /* Little-endian 16-bit word at offset 0 must be the reset entry. */
    if ((uint16_t)((uint16_t)bios[0] | ((uint16_t)bios[1] << 8)) !=
        (uint16_t)MB_BIOS_RESET_WORD) {
        detail.result = MB_BIOS_IDENTITY_BAD_VECTOR;
        if (out != NULL) {
            *out = detail;
        }
        return detail.result;
    }
    detail.vector_ok = true;

    /* The structural discriminator at 0x0E1A; a FreeBIOS-like image lacks it. */
    if (memcmp(bios + (size_t)MB_BIOS_DISCRIMINATOR_OFFSET,
               mb_bios_discriminator, sizeof(mb_bios_discriminator)) != 0) {
        detail.result = MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR;
        if (out != NULL) {
            *out = detail;
        }
        return detail.result;
    }
    detail.nintendo_ok = true;
    detail.result = MB_BIOS_IDENTITY_STOCK;

    if (out != NULL) {
        *out = detail;
    }
    return detail.result;
}
