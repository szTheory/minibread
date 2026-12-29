#include "minibread/bios_io.h"

#include <errno.h>
#include <stdio.h>

#include "minibread/profile.h"

/*
 * Host-side BIOS loader. This module is the adapter's only host-I/O boundary,
 * so it is excluded from the core-purity scan and linked only into the
 * libretro artifact. The size is checked before any byte is read: a BIOS
 * image is exactly MB_BIOS_SIZE bytes, and a short or oversized file is
 * refused without touching the caller's buffer.
 */

mb_bios_io_result mb_bios_io_load(const char *path, uint8_t *buf, size_t cap,
                                  size_t *out_len)
{
    FILE *file;
    long end;
    size_t size;
    size_t count;

    if (path == NULL || buf == NULL || out_len == NULL) {
        return MB_BIOS_IO_ERR_OPEN;
    }

    file = fopen(path, "rb");
    if (file == NULL) {
        return errno == ENOENT ? MB_BIOS_IO_MISSING : MB_BIOS_IO_ERR_OPEN;
    }

    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        return MB_BIOS_IO_ERR_OPEN;
    }
    end = ftell(file);
    if (end < 0) {
        fclose(file);
        return MB_BIOS_IO_ERR_OPEN;
    }
    size = (size_t)end;

    /* Size first: a BIOS is exactly MB_BIOS_SIZE bytes. */
    if (size != (size_t)MB_BIOS_SIZE || cap < (size_t)MB_BIOS_SIZE) {
        fclose(file);
        return MB_BIOS_IO_ERR_SIZE;
    }

    if (fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return MB_BIOS_IO_ERR_OPEN;
    }
    count = fread(buf, 1u, size, file);
    if (count != size || ferror(file) != 0) {
        fclose(file);
        return MB_BIOS_IO_ERR_OPEN;
    }
    if (fclose(file) != 0) {
        return MB_BIOS_IO_ERR_OPEN;
    }

    *out_len = count;
    return MB_BIOS_IO_OK;
}
