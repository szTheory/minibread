#ifndef MB_BUS_H
#define MB_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    MB_BUS_OK = 0,
    MB_BUS_FAULT
} mb_bus_result;

typedef struct {
    uint32_t base;
    uint32_t size;
    uint8_t *data;
    bool writable;
} mb_region;

/*
 * Register-device hook. A device owns the behavior of a small address range
 * (the RTC counter, later input/audio/EEPROM). It is tried before the region
 * table on reads and after the marker latch on writes. PASS falls through to
 * the region table, HANDLED serviced the access, FAULT rejects it.
 */
typedef enum {
    MB_DEV_PASS = 0,
    MB_DEV_HANDLED,
    MB_DEV_FAULT
} mb_dev_result;

typedef struct {
    uint32_t base;
    uint32_t size;
    mb_dev_result (*read)(void *ctx, uint32_t addr, uint8_t *out);
    mb_dev_result (*write)(void *ctx, uint32_t addr, uint8_t value);
    void *ctx;
} mb_device;

#define MB_BUS_MAX_DEVICES 8u
/* Named capacity bound for the region table; the bound is tested directly. */
#define MB_BUS_MAX_REGIONS 8u

typedef struct {
    mb_region regions[MB_BUS_MAX_REGIONS];
    size_t region_count;
    mb_device devices[MB_BUS_MAX_DEVICES];
    size_t device_count;
    uint32_t marker_addr;
    uint8_t marker_value;
    bool marker_written;
    /*
     * Masked 21-bit cartridge decode (D-07). When cart_mirror_enabled is
     * true, a read that misses every region decodes addr & MB_BUS_ADDR_MASK
     * and serves cart[cart_addr] while cart_addr < cart_len. The full
     * layout enables it; trimmed and authored layouts leave it false.
     */
    uint8_t *cart;
    uint32_t cart_len;
    bool cart_mirror_enabled;
} mb_bus;

/* Clear the bus and install the declared marker fields. */
void mb_bus_init(mb_bus *bus);

/* Map a region. Returns MB_BUS_FAULT on overflow, overlap or a full table. */
mb_bus_result mb_bus_map(mb_bus *bus, uint32_t base, uint32_t size,
                         uint8_t *data, bool writable);

/* Append a device. Returns MB_BUS_FAULT on a NULL device, a zero size,
 * address overflow or a full device table. */
mb_bus_result mb_bus_add_device(mb_bus *bus, const mb_device *dev);

/*
 * Install the cartridge image used by the masked 21-bit decode. A NULL image
 * or zero length clears the image; the caller still controls
 * cart_mirror_enabled.
 */
void mb_bus_set_cart_image(mb_bus *bus, uint8_t *image, uint32_t length);

/* Bounds-checked access. Unmapped or read-only-write is MB_BUS_FAULT. */
mb_bus_result mb_bus_read8(const mb_bus *bus, uint32_t addr, uint8_t *out);
mb_bus_result mb_bus_write8(mb_bus *bus, uint32_t addr, uint8_t value);

#endif /* MB_BUS_H */
