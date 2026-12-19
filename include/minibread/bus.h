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

typedef struct {
    mb_region regions[4];
    size_t region_count;
    uint32_t marker_addr;
    uint8_t marker_value;
    bool marker_written;
} mb_bus;

/* Clear the bus and install the declared marker fields. */
void mb_bus_init(mb_bus *bus);

/* Map a region. Returns MB_BUS_FAULT on overflow or a full table. */
mb_bus_result mb_bus_map(mb_bus *bus, uint32_t base, uint32_t size,
                         uint8_t *data, bool writable);

/* Bounds-checked access. Unmapped or read-only-write is MB_BUS_FAULT. */
mb_bus_result mb_bus_read8(const mb_bus *bus, uint32_t addr, uint8_t *out);
mb_bus_result mb_bus_write8(mb_bus *bus, uint32_t addr, uint8_t value);

#endif /* MB_BUS_H */
