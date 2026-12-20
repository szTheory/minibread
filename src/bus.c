#include "minibread/bus.h"
#include "minibread/profile.h"

#include <string.h>

void mb_bus_init(mb_bus *bus)
{
    memset(bus, 0, sizeof(*bus));
    bus->marker_addr = MB_CART_MARKER_ADDR;
    bus->marker_value = 0u;
    bus->marker_written = false;
    /* Authored/preview is the default; the machine selects retail. */
    bus->cart_writes_fault = true;
}

/*
 * A retail cartridge write covers the marker address, the linear cartridge
 * window and the masked cartridge image. The first MB_CART_HEADER_OFFSET
 * bytes of a full image are not visible at $0000-$20FF: the BIOS, RAM and
 * register windows decode normally there, and the hidden image bytes are
 * reachable only through the $200000+ mirror. The mirror branch therefore
 * requires MB_CART_MIRROR_BASE before masking, so a retail RAM or register
 * write still reaches its region or device instead of being counted as a
 * cartridge write.
 */
static bool is_cartridge_write(const mb_bus *bus, uint32_t addr)
{
    size_t i;

    if (addr == bus->marker_addr) {
        return true;
    }
    for (i = 0u; i < bus->region_count; i++) {
        const mb_region *r = &bus->regions[i];
        if (r->base == (uint32_t)MB_CART_BASE && addr >= r->base &&
            (addr - r->base) < r->size) {
            return true;
        }
    }
    if (bus->cart_mirror_enabled && bus->cart != NULL &&
        addr >= (uint32_t)MB_CART_MIRROR_BASE) {
        return (addr & MB_BUS_ADDR_MASK) < bus->cart_len;
    }
    return false;
}

mb_bus_result mb_bus_map(mb_bus *bus, uint32_t base, uint32_t size,
                         uint8_t *data, bool writable)
{
    size_t i;

    if (data == NULL || size == 0u) {
        return MB_BUS_FAULT;
    }
    if (bus->region_count >= MB_BUS_MAX_REGIONS) {
        return MB_BUS_FAULT;
    }
    /* Reject any mapping whose end would wrap the 32-bit address space. */
    if (size > (uint32_t)(UINT32_MAX - base)) {
        return MB_BUS_FAULT;
    }
    /*
     * Reject an overlapping region before inserting it. Each existing region
     * was itself checked for overflow, so base + size cannot wrap here.
     */
    for (i = 0u; i < bus->region_count; i++) {
        const mb_region *r = &bus->regions[i];
        if (base < r->base + r->size && r->base < base + size) {
            return MB_BUS_FAULT;
        }
    }

    bus->regions[bus->region_count].base = base;
    bus->regions[bus->region_count].size = size;
    bus->regions[bus->region_count].data = data;
    bus->regions[bus->region_count].writable = writable;
    bus->region_count++;
    return MB_BUS_OK;
}

mb_bus_result mb_bus_add_device(mb_bus *bus, const mb_device *dev)
{
    if (dev == NULL || dev->size == 0u) {
        return MB_BUS_FAULT;
    }
    if (bus->device_count >= MB_BUS_MAX_DEVICES) {
        return MB_BUS_FAULT;
    }
    /* Reject any device whose end would wrap the 32-bit address space. */
    if (dev->size > (uint32_t)(UINT32_MAX - dev->base)) {
        return MB_BUS_FAULT;
    }

    bus->devices[bus->device_count] = *dev;
    bus->device_count++;
    return MB_BUS_OK;
}

void mb_bus_set_cart_image(mb_bus *bus, uint8_t *image, uint32_t length)
{
    if (image == NULL || length == 0u) {
        bus->cart = NULL;
        bus->cart_len = 0u;
        bus->cart_mirror_enabled = false;
        return;
    }
    bus->cart = image;
    bus->cart_len = length;
}

mb_bus_result mb_bus_read8(const mb_bus *bus, uint32_t addr, uint8_t *out)
{
    size_t i;

    /*
     * In-range devices are tried before the region table: a register-backed
     * device (the RTC counter) overrides the plain register storage it sits
     * on. PASS falls through to the region loop unchanged.
     */
    for (i = 0u; i < bus->device_count; i++) {
        const mb_device *d = &bus->devices[i];
        if (d->read != NULL && addr >= d->base &&
            (addr - d->base) < d->size) {
            mb_dev_result result = d->read(d->ctx, addr, out);
            if (result == MB_DEV_HANDLED) {
                return MB_BUS_OK;
            }
            if (result == MB_DEV_FAULT) {
                return MB_BUS_FAULT;
            }
        }
    }

    for (i = 0u; i < bus->region_count; i++) {
        const mb_region *r = &bus->regions[i];
        if (addr >= r->base && (addr - r->base) < r->size) {
            *out = r->data[addr - r->base];
            return MB_BUS_OK;
        }
    }

    /*
     * The full-layout cartridge mirror. The address must be at or beyond
     * MB_CART_MIRROR_BASE, matching the write classifier: a low address is
     * never served from the image even if a future region change leaves a
     * gap there, so the hidden header bytes stay mirror-only. The address is
     * masked only after the region loop, so the BIOS, RAM and register
     * regions always win at 0x0000-0x20FF. A masked address at or beyond the
     * image length is open bus, never a read of the next byte.
     */
    if (bus->cart_mirror_enabled && bus->cart != NULL &&
        addr >= (uint32_t)MB_CART_MIRROR_BASE) {
        uint32_t cart_addr = addr & MB_BUS_ADDR_MASK;

        if (cart_addr < bus->cart_len) {
            *out = bus->cart[cart_addr];
            return MB_BUS_OK;
        }
    }

    /*
     * Retail mode treats an unmodeled read as open bus: return 0x00 and count
     * it. Authored/preview mode keeps the strict fault. The target is
     * machine-owned, so the const bus signature is unchanged.
     */
    if (bus->open_bus_zero) {
        if (bus->unmodeled_reads != NULL) {
            (*bus->unmodeled_reads)++;
        }
        *out = 0x00;
        return MB_BUS_OK;
    }
    return MB_BUS_FAULT;
}

mb_bus_result mb_bus_write8(mb_bus *bus, uint32_t addr, uint8_t value)
{
    size_t i;

    /*
     * Retail mode ignores and counts every cartridge write before the marker
     * latch or the read-only region fault can run, so a flash probe never
     * stops the guest and a retail write cannot latch the marker.
     */
    if (!bus->cart_writes_fault && is_cartridge_write(bus, addr)) {
        bus->cart_writes++;
        return MB_BUS_OK;
    }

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

    /*
     * After the marker latch, an in-range device services the write before
     * the plain region table. PASS falls through, so a device may leave an
     * address to its backing register storage (the RTC control byte does).
     */
    for (i = 0u; i < bus->device_count; i++) {
        const mb_device *d = &bus->devices[i];
        if (d->write != NULL && addr >= d->base &&
            (addr - d->base) < d->size) {
            mb_dev_result result = d->write(d->ctx, addr, value);
            if (result == MB_DEV_HANDLED) {
                return MB_BUS_OK;
            }
            if (result == MB_DEV_FAULT) {
                return MB_BUS_FAULT;
            }
        }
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
