#include "minibread/boot.h"

/*
 * Boot-mode names. This module is pure: it reads only its arguments and
 * performs no host I/O. The strings are a closed set with an "unknown"
 * fallback that is never NULL.
 */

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
