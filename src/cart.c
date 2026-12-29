#include "minibread/cart.h"

#include <string.h>

#include "minibread/profile.h"

/*
 * Cartridge layout detection. This module is pure: it reads only the caller's
 * in-memory image and performs no host file I/O. The header check is the
 * declared eight-byte discriminator, stored as raw bytes so no text literal
 * appears outside the fixtures.
 */

static const uint8_t mb_cart_nintendo[8] = {
    0x4Eu, 0x49u, 0x4Eu, 0x54u, 0x45u, 0x4Eu, 0x44u, 0x4Fu
};

/* A plausible header starts at header_offset and carries the byte sequence. */
static int plausible_header_at(const uint8_t *data, size_t len,
                               size_t header_offset)
{
    size_t nintendo_offset;

    if (data == NULL) {
        return 0;
    }
    if (header_offset > len) {
        return 0;
    }
    if (len - header_offset <
        (size_t)MB_CART_HEADER_DISCRIMINATOR_OFFSET +
        sizeof(mb_cart_nintendo)) {
        return 0;
    }
    nintendo_offset = header_offset +
                      (size_t)MB_CART_HEADER_DISCRIMINATOR_OFFSET;
    return memcmp(data + nintendo_offset, mb_cart_nintendo,
                  sizeof(mb_cart_nintendo)) == 0;
}

const char *mb_cart_layout_name(mb_cart_layout layout)
{
    switch (layout) {
    case MB_CART_LAYOUT_AUTO:
        return "auto";
    case MB_CART_LAYOUT_UNKNOWN:
        return "unknown";
    case MB_CART_LAYOUT_FULL:
        return "full";
    case MB_CART_LAYOUT_TRIMMED:
        return "trimmed";
    }
    return "unknown";
}

const char *mb_cart_load_result_name(mb_cart_load_result result)
{
    switch (result) {
    case MB_CART_LOAD_OK:
        return "ok";
    case MB_CART_LOAD_TOO_SMALL:
        return "too_small";
    case MB_CART_LOAD_MISSING_HEADER:
        return "missing_header";
    case MB_CART_LOAD_MISSING_DISCRIMINATOR:
        return "missing_nintendo";
    case MB_CART_LOAD_BAD_SIZE:
        return "bad_size";
    case MB_CART_LOAD_AMBIGUOUS_LAYOUT:
        return "ambiguous_layout";
    case MB_CART_LOAD_UNREADABLE:
        return "unreadable";
    }
    return "unknown";
}

mb_cart_load_result mb_cart_validate_for_boot(const uint8_t *data, size_t len,
                                              mb_cart_layout requested,
                                              mb_boot_mode boot_mode,
                                              mb_cart_layout *out_layout)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;
    int header_at_zero;
    int header_at_full;

    if (out_layout != NULL) {
        *out_layout = MB_CART_LAYOUT_UNKNOWN;
    }

    /* Size first: below the declared minimum cartridge window. */
    if (data == NULL || len < (size_t)MB_CART_MIN_SIZE) {
        return MB_CART_LOAD_TOO_SMALL;
    }

    header_at_zero = plausible_header_at(data, len, 0u);
    header_at_full =
        plausible_header_at(data, len, (size_t)MB_CART_HEADER_OFFSET);

    /* No layout may exceed the declared cartridge capacity. */
    if (len > (size_t)MB_CART_MAX_SIZE) {
        return MB_CART_LOAD_BAD_SIZE;
    }

    switch (requested) {
    case MB_CART_LAYOUT_FULL:
        if (len != (size_t)MB_RETAIL_CART_SIZE) {
            return MB_CART_LOAD_BAD_SIZE;
        }
        if (header_at_full == 0) {
            return MB_CART_LOAD_MISSING_DISCRIMINATOR;
        }
        resolved = MB_CART_LAYOUT_FULL;
        break;
    case MB_CART_LAYOUT_TRIMMED:
        /* A trimmed image is a header-at-zero image no larger than retail. */
        if (header_at_zero == 0) {
            return MB_CART_LOAD_MISSING_DISCRIMINATOR;
        }
        resolved = MB_CART_LAYOUT_TRIMMED;
        break;
    case MB_CART_LAYOUT_AUTO:
        /* Ambiguity is refused, never guessed, in every boot mode. */
        if (header_at_full != 0 && header_at_zero != 0) {
            return MB_CART_LOAD_AMBIGUOUS_LAYOUT;
        }
        if (header_at_full != 0) {
            /*
             * AUTO selects FULL only for the exact retail size, matching the
             * explicit FULL rule and the machine's construction contract. A
             * truncated full-shaped image is refused as bad_size here instead
             * of reaching mb_machine_init_cart with no refusal document.
             */
            if (len != (size_t)MB_RETAIL_CART_SIZE) {
                return MB_CART_LOAD_BAD_SIZE;
            }
            resolved = MB_CART_LAYOUT_FULL;
        } else if (header_at_zero != 0) {
            /*
             * A stock run needs a full retail image. The header-at-zero case
             * is refused with an explicit-layout hint: the caller may pass
             * --cart-layout trimmed or use the authored/fast modes.
             */
            if (boot_mode == MB_BOOT_STOCK) {
                return MB_CART_LOAD_MISSING_HEADER;
            }
            resolved = MB_CART_LAYOUT_TRIMMED;
        } else {
            return MB_CART_LOAD_MISSING_HEADER;
        }
        break;
    case MB_CART_LAYOUT_UNKNOWN:
    default:
        return MB_CART_LOAD_MISSING_HEADER;
    }

    if (out_layout != NULL) {
        *out_layout = resolved;
    }
    return MB_CART_LOAD_OK;
}

mb_cart_load_result mb_cart_validate(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout)
{
    return mb_cart_validate_for_boot(data, len, requested, MB_BOOT_AUTHORED,
                                     out_layout);
}

mb_cart_layout mb_cart_detect_layout(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    /*
     * Preserve the 04-01 contract: a NULL out pointer is a detection failure,
     * and any refusal resolves to UNKNOWN.
     */
    if (out_layout == NULL) {
        return MB_CART_LAYOUT_UNKNOWN;
    }
    if (mb_cart_validate(data, len, requested, &resolved) != MB_CART_LOAD_OK) {
        *out_layout = MB_CART_LAYOUT_UNKNOWN;
        return MB_CART_LAYOUT_UNKNOWN;
    }
    *out_layout = resolved;
    return resolved;
}
