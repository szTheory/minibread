/*
 * Display conversion for the authored machine.
 *
 * Provenance: the 96x64 1-bit panel, the 768-byte hardware frame buffer at
 * 0x1000, the 12x16 tile map at 0x1360, the 8x8 1-bpp column-major tile
 * format (eight bytes, one per column, LSB = top pixel) and the direct-write
 * frame copy are community reverse-engineering facts recorded in the Phase 2
 * research. No code or table was copied from a reference emulator; the
 * renderer and conversion below are original implementations of the declared
 * profile in profile.h.
 *
 * The hardware frame buffer is a column-strip layout: byte (y/8)*96 + x
 * holds the pixels of column x for the eight rows in strip y/8, with bit
 * (y%8) the pixel at row y. The logical framebuffer is row-major, so byte
 * y*12 + x/8 holds pixels x..x+7 of row y, most significant bit first.
 * Both layouts are declared profile values, not a hardware-verified claim.
 *
 * Only map mode 0 is rendered: the visible 12x8 window of a 12x16 map, with
 * no scroll, no sprites and no inversion. Every map entry selects a tile at
 * PRC_MAP + index*MB_TILE_BYTES.
 */

#include "minibread/display.h"
#include "minibread/bus.h"
#include "minibread/profile.h"

#include <string.h>

void mb_display_init(mb_display *d)
{
    memset(d, 0, sizeof(*d));
}

/*
 * LCD-controller stage: copy the hardware frame buffer at MB_FRAMEBUFFER_BASE
 * into the row-major logical framebuffer. A faulting read leaves the byte
 * clear, so an unmapped buffer renders black instead of aborting the machine.
 */
static void copy_hardware_to_logical(mb_display *d, const mb_bus *bus)
{
    uint32_t x;
    uint32_t y;

    for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
        for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
            uint32_t addr = MB_FRAMEBUFFER_BASE +
                            (y / 8u) * MB_DISPLAY_WIDTH + x;
            uint8_t byte = 0u;

            if (mb_bus_read8(bus, addr, &byte) != MB_BUS_OK) {
                byte = 0u;
            }
            if (((byte >> (y % 8u)) & 1u) != 0u) {
                d->logical[y * (MB_DISPLAY_WIDTH / 8u) + (x / 8u)] |=
                    (uint8_t)(1u << (7u - (x % 8u)));
            }
        }
    }
}

/*
 * Renderer stage: build the hardware frame buffer from the mode-0 tile map
 * and the tile graphics, then frame-copy it into the logical framebuffer.
 *
 * The buffer is built in a zeroed local array so stale guest bits can never
 * leak into a rendered frame, then written back with the same bounds-checked
 * bus writes the guest uses. ty is bounded to 0..7, tx to 0..11 and x/y to
 * 0..7, so every hardware-buffer index stays inside MB_FRAMEBUFFER_SIZE and
 * every map address stays inside the declared map. Tile and map reads go
 * through mb_bus_read8; a fault leaves that tile clear.
 */
static void render_tile_map(mb_display *d, mb_bus *bus,
                            const uint8_t *regs)
{
    uint8_t hw[MB_FRAMEBUFFER_SIZE];
    uint32_t prc_map;
    uint32_t ty;
    uint32_t tx;
    uint32_t x;
    uint32_t y;
    uint32_t i;

    memset(hw, 0, sizeof(hw));

    prc_map = (uint32_t)regs[MB_PRC_MAP_ADDR - MB_REG_BASE] |
              ((uint32_t)regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 1u] << 8) |
              ((uint32_t)regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 2u] << 16);
    prc_map &= MB_PRC_MAP_MASK;

    for (ty = 0u; ty < MB_DISPLAY_HEIGHT / 8u; ty++) {
        for (tx = 0u; tx < MB_TILEMAP_COLS; tx++) {
            uint32_t map_addr = MB_TILEMAP_BASE + ty * MB_TILEMAP_COLS + tx;
            uint8_t tile_index = 0u;
            uint32_t tile_base;

            if (mb_bus_read8(bus, map_addr, &tile_index) != MB_BUS_OK) {
                continue;
            }
            tile_base = prc_map + (uint32_t)tile_index * MB_TILE_BYTES;
            for (x = 0u; x < 8u; x++) {
                uint8_t tile_byte = 0u;

                if (mb_bus_read8(bus, tile_base + x, &tile_byte) !=
                    MB_BUS_OK) {
                    continue;
                }
                for (y = 0u; y < 8u; y++) {
                    if (((tile_byte >> y) & 1u) != 0u) {
                        hw[ty * MB_DISPLAY_WIDTH + tx * 8u + x] |=
                            (uint8_t)(1u << y);
                    }
                }
            }
        }
    }

    /* Write the freshly built buffer back so a direct-write frame copy and
     * the guest both observe the rendered frame. A fault on a byte is
     * ignored: the affected pixels stay clear in the copy below. */
    for (i = 0u; i < MB_FRAMEBUFFER_SIZE; i++) {
        (void)mb_bus_write8(bus, MB_FRAMEBUFFER_BASE + i, hw[i]);
    }

    copy_hardware_to_logical(d, bus);
}

void mb_display_render(mb_display *d, mb_bus *bus, const uint8_t *regs,
                       bool render_tiles)
{
    memset(d->logical, 0, sizeof(d->logical));

    if (render_tiles &&
        (regs[MB_PRC_MODE_ADDR - MB_REG_BASE] & MB_PRC_MODE_MAP_ENABLE) !=
            0u) {
        render_tile_map(d, bus, regs);
    } else {
        copy_hardware_to_logical(d, bus);
    }

    d->frames_rendered++;
}

uint8_t mb_display_pixel(const mb_display *d, uint32_t x, uint32_t y)
{
    if (x >= MB_DISPLAY_WIDTH || y >= MB_DISPLAY_HEIGHT) {
        return 0u;
    }
    return (uint8_t)((d->logical[y * (MB_DISPLAY_WIDTH / 8u) + (x / 8u)] >>
                      (7u - (x % 8u))) & 1u);
}

size_t mb_display_lit_pixels(const mb_display *d)
{
    size_t count = 0u;
    size_t i;

    for (i = 0u; i < sizeof(d->logical); i++) {
        uint8_t byte = d->logical[i];
        while (byte != 0u) {
            count += (size_t)(byte & 1u);
            byte = (uint8_t)(byte >> 1);
        }
    }
    return count;
}
