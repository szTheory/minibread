#ifndef MB_BIOS_IO_H
#define MB_BIOS_IO_H

#include <stddef.h>
#include <stdint.h>

/*
 * Host-side BIOS discovery boundary.
 *
 * The libretro adapter must stay free of host file I/O (AGENTS.md), so this
 * module owns the only fopen/fread family in the adapter path. It is linked
 * only into the shared artifact, never into CORE_OBJS, and is deliberately
 * absent from the core-purity scan list, exactly like src/save.c for the
 * runner. The loader is size-first: a BIOS image is exactly MB_BIOS_SIZE
 * bytes, and no bytes are read until that length is confirmed.
 */

typedef enum {
    MB_BIOS_IO_OK = 0,
    MB_BIOS_IO_MISSING,
    MB_BIOS_IO_ERR_SIZE,
    MB_BIOS_IO_ERR_OPEN
} mb_bios_io_result;

/*
 * Load an exactly MB_BIOS_SIZE-byte BIOS into buf (capacity bytes). On
 * MB_BIOS_IO_OK, out_len is the loaded length. A missing file is
 * MB_BIOS_IO_MISSING, a wrong length is MB_BIOS_IO_ERR_SIZE, and any other
 * open/read failure is MB_BIOS_IO_ERR_OPEN. The buffer is untouched unless
 * the load succeeds.
 */
mb_bios_io_result mb_bios_io_load(const char *path, uint8_t *buf, size_t cap,
                                  size_t *out_len);

#endif /* MB_BIOS_IO_H */
