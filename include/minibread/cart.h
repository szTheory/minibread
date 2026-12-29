#ifndef MB_CART_H
#define MB_CART_H

#include <stddef.h>
#include <stdint.h>

#include "boot.h"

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
 * Closed loader result set (CART-02, D-07).
 *
 * The refusal spellings are fixed and must not drift: "ok", "too_small",
 * "missing_header", "missing_nintendo", "bad_size", "ambiguous_layout" and
 * "unreadable". UNREADABLE is produced at the host boundary, never by the
 * pure validator; the other refusals come from mb_cart_validate.
 */
typedef enum {
    MB_CART_LOAD_OK = 0,
    MB_CART_LOAD_TOO_SMALL,
    MB_CART_LOAD_MISSING_HEADER,
    MB_CART_LOAD_MISSING_DISCRIMINATOR,
    MB_CART_LOAD_BAD_SIZE,
    MB_CART_LOAD_AMBIGUOUS_LAYOUT,
    MB_CART_LOAD_UNREADABLE
} mb_cart_load_result;

/* Fixed string for a load result; never NULL. */
const char *mb_cart_load_result_name(mb_cart_load_result result);

/*
 * Validate an in-memory image against a requested layout. This is the pure
 * loader: it performs no host I/O, so tests validate every refusal on a
 * buffer. The order is fixed: too_small, bad_size, ambiguous_layout,
 * missing_header, missing_nintendo.
 *
 * - TOO_SMALL: len is below the declared minimum cartridge window.
 * - BAD_SIZE: a full layout whose length is not exactly MB_RETAIL_CART_SIZE,
 *   or any layout longer than MB_CART_MAX_SIZE.
 * - AMBIGUOUS_LAYOUT: AUTO with a plausible header at both 0 and
 *   MB_CART_HEADER_OFFSET. Ambiguity is refused, never guessed.
 * - MISSING_HEADER: AUTO with no plausible header at either position.
 * - MISSING_DISCRIMINATOR: explicit FULL or TRIMMED whose fixed header
 *   position lacks the discriminator.
 *
 * AUTO selects FULL only when a plausible header is at
 * MB_CART_HEADER_OFFSET, not at offset 0, and the length is exactly
 * MB_RETAIL_CART_SIZE; a plausible full header at any other length is
 * BAD_SIZE. AUTO selects TRIMMED only in the mirror case. On
 * MB_CART_LOAD_OK, *out_layout (when non-NULL) is the resolved layout; on any
 * refusal it is MB_CART_LAYOUT_UNKNOWN.
 *
 * A plausible header is the declared eight-byte discriminator at header
 * offset MB_CART_HEADER_DISCRIMINATOR_OFFSET; the sequence is compared as
 * raw bytes, never as a text literal outside the fixtures.
 */
mb_cart_load_result mb_cart_validate(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout);

/*
 * Boot-aware validation (D-08). The explicit FULL and TRIMMED modes always
 * win. AUTO resolves from the boot mode:
 *
 * - AUTHORED keeps the 04-01 authored-auto rule above.
 * - STOCK selects FULL only, with the exact retail size. A header only at
 *   offset 0 is MISSING_HEADER with an explicit-layout hint, because a stock
 *   run needs a full retail image; both plausible headers stay
 *   AMBIGUOUS_LAYOUT. A full-shaped image of any other length is BAD_SIZE.
 * - FAST keeps the authored detection order so the local sweep can smoke both
 *   layouts.
 *
 * mb_cart_validate is the AUTHORED wrapper for the 04-01/04-03 callers.
 */
mb_cart_load_result mb_cart_validate_for_boot(const uint8_t *data, size_t len,
                                              mb_cart_layout requested,
                                              mb_boot_mode boot_mode,
                                              mb_cart_layout *out_layout);

/*
 * Layout-only wrapper for the plan 04-01 callers. Returns the resolved
 * layout on success and MB_CART_LAYOUT_UNKNOWN on any refusal (or when
 * out_layout is NULL), so existing detection call sites keep their contract.
 */
mb_cart_layout mb_cart_detect_layout(const uint8_t *data, size_t len,
                                     mb_cart_layout requested,
                                     mb_cart_layout *out_layout);

#endif /* MB_CART_H */
