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

mb_cart_layout mb_cart_detect_layout(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;
    int header_at_zero;
    int header_at_full;

    if (data == NULL || out_layout == NULL) {
        if (out_layout != NULL) {
            *out_layout = MB_CART_LAYOUT_UNKNOWN;
        }
        return MB_CART_LAYOUT_UNKNOWN;
    }

    header_at_zero = plausible_header_at(data, len, 0u);
    header_at_full =
        plausible_header_at(data, len, (size_t)MB_CART_HEADER_OFFSET);

    switch (requested) {
    case MB_CART_LAYOUT_FULL:
        if (len == (size_t)MB_RETAIL_CART_SIZE && header_at_full != 0) {
            resolved = MB_CART_LAYOUT_FULL;
        }
        break;
    case MB_CART_LAYOUT_TRIMMED:
        /* A trimmed image is a header-at-zero image no larger than retail. */
        if (len <= (size_t)MB_RETAIL_CART_SIZE && header_at_zero != 0) {
            resolved = MB_CART_LAYOUT_TRIMMED;
        }
        break;
    case MB_CART_LAYOUT_AUTO:
        if (header_at_full != 0 && header_at_zero == 0) {
            resolved = MB_CART_LAYOUT_FULL;
        } else if (header_at_zero != 0 && header_at_full == 0) {
            resolved = MB_CART_LAYOUT_TRIMMED;
        }
        break;
    case MB_CART_LAYOUT_UNKNOWN:
    default:
        resolved = MB_CART_LAYOUT_UNKNOWN;
        break;
    }

    *out_layout = resolved;
    return resolved;
}
