#define _POSIX_C_SOURCE 200809L

#include "minibread/save.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "minibread/profile.h"

/*
 * Host-side save container. This module is the only place that owns the
 * save file I/O, so it is excluded from the core-purity scan. The container
 * format is a declared project contract: a later version must migrate the
 * payload, never reinterpret an unknown version.
 */

#define MB_SAVE_FILE_SIZE ((size_t)MB_SAVE_HEADER_SIZE + MB_EEPROM_SIZE)
#define MB_SAVE_TEMP_SIZE 1024u

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

static void put_le16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_le32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
    out[2] = (uint8_t)((value >> 16) & 0xFFu);
    out[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static uint16_t get_le16(const uint8_t *in)
{
    return (uint16_t)((uint16_t)in[0] | ((uint16_t)in[1] << 8));
}

static uint32_t get_le32(const uint8_t *in)
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

uint32_t mb_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int bit;

    if (data == NULL) {
        return 0u;
    }
    for (i = 0u; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (bit = 0; bit < 8; bit++) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

const char *mb_save_result_name(mb_save_result result)
{
    switch (result) {
    case MB_SAVE_OK:
        return "ok";
    case MB_SAVE_MISSING:
        return "missing";
    case MB_SAVE_ERR_OPEN:
        return "open_error";
    case MB_SAVE_ERR_SIZE:
        return "size_error";
    case MB_SAVE_ERR_MAGIC:
        return "bad_magic";
    case MB_SAVE_ERR_VERSION:
        return "unsupported_version";
    case MB_SAVE_ERR_LENGTH:
        return "length_error";
    case MB_SAVE_ERR_CHECKSUM:
        return "checksum_error";
    case MB_SAVE_ERR_WRITE:
        return "write_error";
    }
    return "unknown";
}

mb_save_result mb_save_load(const char *path, uint8_t *payload, size_t capacity,
                            size_t *out_len)
{
    FILE *file;
    long end;
    size_t size;
    size_t count;
    uint8_t header[MB_SAVE_HEADER_SIZE];
    uint8_t buffer[MB_EEPROM_SIZE];
    uint16_t version;
    uint32_t length_field;
    uint32_t stored_crc;

    if (path == NULL || payload == NULL || out_len == NULL) {
        return MB_SAVE_ERR_OPEN;
    }

    file = fopen(path, "rb");
    if (file == NULL) {
        return errno == ENOENT ? MB_SAVE_MISSING : MB_SAVE_ERR_OPEN;
    }

    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        return MB_SAVE_ERR_OPEN;
    }
    end = ftell(file);
    if (end < 0) {
        fclose(file);
        return MB_SAVE_ERR_OPEN;
    }
    size = (size_t)end;

    /* Size first: below the header or above the declared file is ERR_SIZE. */
    if (size < MB_SAVE_HEADER_SIZE || size > MB_SAVE_FILE_SIZE) {
        fclose(file);
        return MB_SAVE_ERR_SIZE;
    }
    /* A size between the header and the full file is a length error. */
    if (size != MB_SAVE_FILE_SIZE) {
        fclose(file);
        return MB_SAVE_ERR_LENGTH;
    }
    if (capacity < MB_EEPROM_SIZE) {
        fclose(file);
        return MB_SAVE_ERR_SIZE;
    }

    if (fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return MB_SAVE_ERR_OPEN;
    }
    count = fread(header, 1u, sizeof(header), file);
    if (count != sizeof(header)) {
        fclose(file);
        return MB_SAVE_ERR_OPEN;
    }

    if (memcmp(header, MB_SAVE_MAGIC, 4u) != 0) {
        fclose(file);
        return MB_SAVE_ERR_MAGIC;
    }
    version = get_le16(header + 4);
    if (version != (uint16_t)MB_SAVE_VERSION) {
        fclose(file);
        return MB_SAVE_ERR_VERSION;
    }
    length_field = get_le32(header + 6);
    if (length_field != MB_EEPROM_SIZE) {
        fclose(file);
        return MB_SAVE_ERR_LENGTH;
    }

    /* Every header field passed; read the payload and verify its CRC. */
    count = fread(buffer, 1u, MB_EEPROM_SIZE, file);
    if (count != MB_EEPROM_SIZE) {
        fclose(file);
        return MB_SAVE_ERR_SIZE;
    }
    stored_crc = get_le32(header + 10);
    if (mb_crc32(buffer, MB_EEPROM_SIZE) != stored_crc) {
        fclose(file);
        return MB_SAVE_ERR_CHECKSUM;
    }

    memcpy(payload, buffer, MB_EEPROM_SIZE);
    *out_len = MB_EEPROM_SIZE;
    fclose(file);
    return MB_SAVE_OK;
}

mb_save_result mb_save_store(const char *path, const uint8_t *payload,
                             size_t len)
{
    FILE *file;
    char temp[MB_SAVE_TEMP_SIZE];
    uint8_t header[MB_SAVE_HEADER_SIZE];
    uint32_t crc;
    int written;
    int fd;

    if (path == NULL || payload == NULL || len != MB_EEPROM_SIZE) {
        return MB_SAVE_ERR_WRITE;
    }

    written = snprintf(temp, sizeof(temp), "%s.tmp", path);
    if (written < 0 || (size_t)written >= sizeof(temp)) {
        return MB_SAVE_ERR_WRITE;
    }

    crc = mb_crc32(payload, len);
    memcpy(header, MB_SAVE_MAGIC, 4u);
    put_le16(header + 4, (uint16_t)MB_SAVE_VERSION);
    put_le32(header + 6, (uint32_t)len);
    put_le32(header + 10, crc);

    /*
     * Do not follow a pre-existing symlink at the temp path. Unlink any stale
     * temp (which removes the link itself, not its target), then create a new
     * file exclusively with O_NOFOLLOW so a link planted in the race window
     * cannot redirect the write to another file.
     */
    (void)remove(temp);
    fd = open(temp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) {
        return MB_SAVE_ERR_WRITE;
    }
    file = fdopen(fd, "wb");
    if (file == NULL) {
        (void)close(fd);
        (void)remove(temp);
        return MB_SAVE_ERR_WRITE;
    }
    if (fwrite(header, 1u, sizeof(header), file) != sizeof(header) ||
        fwrite(payload, 1u, len, file) != len || fflush(file) != 0) {
        fclose(file);
        remove(temp);
        return MB_SAVE_ERR_WRITE;
    }
    if (fclose(file) != 0) {
        remove(temp);
        return MB_SAVE_ERR_WRITE;
    }
    if (rename(temp, path) != 0) {
        remove(temp);
        return MB_SAVE_ERR_WRITE;
    }
    return MB_SAVE_OK;
}
