#ifndef MB_CART_H
#define MB_CART_H

#include <stddef.h>
#include <stdint.h>

/*
 * Declared cartridge layout (D-07).
 *
 * FULL means the image is indexed by cartridge address: file offset ==
 * cartridge address, with the header at MB_CART_HEADER_OFFSET. TRIMMED means
 * the header is at file offset 0 and the image is mapped at MB_CART_BASE.
 * AUTO is the runner default and resolves from the image; UNKNOWN is a
 * detection failure that the loader's closed refusal set turns into a named
 * refusal (plan 04-03).
 *
 * This module is pure: it performs no host I/O, so tests can validate the
 * detection rules on in-memory buffers.
 */
typedef enum {
    MB_CART_LAYOUT_AUTO = 0,
    MB_CART_LAYOUT_UNKNOWN,
    MB_CART_LAYOUT_FULL,
    MB_CART_LAYOUT_TRIMMED
} mb_cart_layout;

/* Fixed string for a layout; never NULL. */
const char *mb_cart_layout_name(mb_cart_layout layout);

/*
 * Resolve a requested layout against an in-memory image and return it.
 *
 * AUTO selects FULL only when a plausible header is at
 * MB_CART_HEADER_OFFSET and not at offset 0, selects TRIMMED only when a
 * plausible header is at offset 0 and not at MB_CART_HEADER_OFFSET, and
 * returns UNKNOWN when both or neither are plausible. Explicit FULL requires
 * exactly MB_RETAIL_CART_SIZE bytes and a plausible header at
 * MB_CART_HEADER_OFFSET. Explicit TRIMMED requires a plausible header at
 * offset 0. A NULL data pointer or out_layout yields UNKNOWN.
 *
 * A plausible header is the declared eight-byte discriminator at header
 * offset MB_CART_HEADER_DISCRIMINATOR_OFFSET; the sequence is compared as
 * raw bytes, never as a text literal outside the fixtures.
 */
mb_cart_layout mb_cart_detect_layout(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout);

#endif /* MB_CART_H */
