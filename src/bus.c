#include "minibread/bus.h"
#include "minibread/profile.h"

#include <string.h>

void mb_bus_init(mb_bus *bus)
{
    memset(bus, 0, sizeof(*bus));
    bus->marker_addr = MB_CART_MARKER_ADDR;
    bus->marker_value = 0u;
    bus->marker_written = false;
}

mb_bus_result mb_bus_map(mb_bus *bus, uint32_t base, uint32_t size,
                         uint8_t *data, bool writable)
{
    if (data == NULL || size == 0u) {
        return MB_BUS_FAULT;
    }
    if (bus->region_count >= 4u) {
        return MB_BUS_FAULT;
    }
    /* Reject any mapping whose end would wrap the 32-bit address space. */
    if (size > (uint32_t)(UINT32_MAX - base)) {
        return MB_BUS_FAULT;
    }

    bus->regions[bus->region_count].base = base;
    bus->regions[bus->region_count].size = size;
    bus->regions[bus->region_count].data = data;
    bus->regions[bus->region_count].writable = writable;
    bus->region_count++;
    return MB_BUS_OK;
}

mb_bus_result mb_bus_read8(const mb_bus *bus, uint32_t addr, uint8_t *out)
{
    size_t i;

    for (i = 0u; i < bus->region_count; i++) {
        const mb_region *r = &bus->regions[i];
        if (addr >= r->base && (addr - r->base) < r->size) {
            *out = r->data[addr - r->base];
            return MB_BUS_OK;
        }
    }
    return MB_BUS_FAULT;
}

mb_bus_result mb_bus_write8(mb_bus *bus, uint32_t addr, uint8_t value)
{
    size_t i;

    /*
     * The marker is a declared profile convention, not hardware behavior.
     * The cartridge region stays read-only; only the declared marker
     * address latches a write.
     */
    if (addr == bus->marker_addr) {
        bus->marker_value = value;
        bus->marker_written = true;
        return MB_BUS_OK;
    }

    for (i = 0u; i < bus->region_count; i++) {
        mb_region *r = &bus->regions[i];
        if (addr >= r->base && (addr - r->base) < r->size) {
            if (!r->writable) {
                return MB_BUS_FAULT;
            }
            r->data[addr - r->base] = value;
            return MB_BUS_OK;
        }
    }
    return MB_BUS_FAULT;
}
