#ifndef MB_SAVE_H
#define MB_SAVE_H

#include <stddef.h>
#include <stdint.h>

/*
 * Declared project save container (not a hardware format).
 *
 * Layout, little-endian:
 *   magic[4] = "MBSV", version[2] = 1, length[4] = 8192,
 *   crc32[4] over the payload, then the 8192-byte payload.
 * The header is 14 bytes and the file is 8206 bytes.
 *
 * The loader validates size, magic, version, length and CRC32 in that order
 * and refuses on the first failure, before any payload byte is used. The
 * writer validates the length, then writes a temporary file in the same
 * directory and renames it over the target, removing the temporary on any
 * failure so an existing save is never truncated in place.
 *
 * CRC32 (polynomial 0xEDB88320, init/final XOR 0xFFFFFFFF) detects
 * corruption; it is an integrity check, not a security control.
 */

typedef enum {
    MB_SAVE_OK = 0,
    MB_SAVE_MISSING,
    MB_SAVE_ERR_OPEN,
    MB_SAVE_ERR_SIZE,
    MB_SAVE_ERR_MAGIC,
    MB_SAVE_ERR_VERSION,
    MB_SAVE_ERR_LENGTH,
    MB_SAVE_ERR_CHECKSUM,
    MB_SAVE_ERR_WRITE
} mb_save_result;

/*
 * Load a container into payload (capacity bytes). On MB_SAVE_OK, out_len is
 * set to the payload length and the payload holds the stored bytes. On any
 * other result the payload is untouched. A missing file is MB_SAVE_MISSING,
 * not an error, so the caller can start from a zeroed array.
 */
mb_save_result mb_save_load(const char *path, uint8_t *payload, size_t capacity,
                            size_t *out_len);

/*
 * Store an exactly MB_EEPROM_SIZE-byte payload as a container, atomically:
 * a temporary "<path>.tmp" is written and renamed over the target. A failed
 * store returns MB_SAVE_ERR_WRITE and leaves any existing save byte-identical.
 */
mb_save_result mb_save_store(const char *path, const uint8_t *payload,
                             size_t len);

/* Fixed string for a result; never NULL. */
const char *mb_save_result_name(mb_save_result result);

/* Standard CRC32 over data; detects corruption, not tampering. */
uint32_t mb_crc32(const uint8_t *data, size_t len);

#endif /* MB_SAVE_H */
