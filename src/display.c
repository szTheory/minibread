/*
 * Display conversion for the authored machine.
 *
 * Provenance: the 96x64 1-bit panel, the 768-byte hardware frame buffer at
 * 0x1000, the 12x16 tile map at 0x1360, the 8x8 1-bpp column-major tile
 * format (eight bytes, one per column, LSB = top pixel) and the direct-write
 * frame copy are community reverse-engineering facts recorded in the Phase 2
 * and Phase 7 research. No code or table was copied from a reference
 * emulator; the renderer and conversion below are original implementations of
 * the declared profile in profile.h.
 *
 * The hardware frame buffer is a column-strip layout: byte (y/8)*96 + x
 * holds the pixels of column x for the eight rows in strip y/8, with bit
 * (y%8) the pixel at row y. The logical framebuffer is row-major, so byte
 * y*12 + x/8 holds pixels x..x+7 of row y, most significant bit first.
 * Both layouts are declared profile values, not a hardware-verified claim.
 *
 * The map stage renders all four declared sizes: 12x16, 16x12, 24x8 and
 * 24x16 tiles, selected by PRC_MODE bits 5-4, with the latched 7-bit scroll
 * origin and the global map inversion bit. The map itself is row-major
 * (map[row*width + col]); the tile graphic is column-major. A map entry
 * selects a tile at PRC_MAP + index*MB_TILE_BYTES.
 *
 * The sprite stage composites 24 16x16 sprites over the map result (or over
 * the guest's direct frame-buffer writes when the map stage is off). Each OAM
 * entry at $1300 selects an 8-byte mask and an 8-byte data tile for each
 * quadrant; sprites are drawn in painter's order 23 down to 0 so sprite 0 ends
 * on top. Flips apply to the whole sprite before tile selection, invert swaps
 * the data bit only, and clipping is per pixel at every screen edge.
 */

#include "minibread/display.h"
#include "minibread/bus.h"
#include "minibread/prc.h"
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

/* Assemble a 24-bit little-endian register from the mapped register array. */
static uint32_t read_reg24(const uint8_t *regs, uint32_t addr)
{
    return (uint32_t)regs[addr - MB_REG_BASE] |
           ((uint32_t)regs[addr - MB_REG_BASE + 1u] << 8) |
           ((uint32_t)regs[addr - MB_REG_BASE + 2u] << 16);
}

/*
 * Map stage: fully overwrite the hardware frame buffer from the selected tile
 * map. Every visible pixel is written, so a stale guest buffer can never leak
 * into a rendered frame. The map size comes from the shared mb_prc_map_limits
 * table (PRC_MODE bits 5-4): 12x16, 16x12, 24x8 or 24x16 tiles.
 *
 * The map is row-major (map[row*width + col]); only the 8-byte tile graphic is
 * column-major (byte = local column, LSB = top pixel). col/row are bounded to
 * the selected map, every derived address is bounds-checked through the bus,
 * and a faulting map or tile read leaves that pixel clear instead of aborting
 * the machine. A coordinate outside the map is clear and never wraps.
 *
 * The origin is read from the latched mb_prc snapshot; it is never clamped
 * here, because an out-of-range write must leave the previous origin in place.
 */
static void render_map(uint8_t *hw, const mb_bus *bus, const mb_prc *prc,
                       uint8_t mode)
{
    uint32_t prc_map = read_reg24(prc->regs, MB_PRC_MAP_ADDR) &
                       MB_PRC_MAP_MASK;
    uint32_t origin_x = mb_prc_origin_x(prc);
    uint32_t origin_y = mb_prc_origin_y(prc);
    uint8_t width = 0u;
    uint8_t height = 0u;
    uint8_t index = (uint8_t)(((uint32_t)mode & MB_PRC_MODE_SIZE_MASK) >>
                              MB_PRC_MODE_SIZE_SHIFT);
    bool invert = (mode & MB_PRC_MODE_INVERT) != 0u;
    uint32_t sx;
    uint32_t sy;

    mb_prc_map_limits(index, &width, &height, NULL, NULL);
    memset(hw, 0, MB_FRAMEBUFFER_SIZE);

    for (sy = 0u; sy < MB_DISPLAY_HEIGHT; sy++) {
        uint32_t my = sy + origin_y;
        uint32_t row = my / 8u;

        for (sx = 0u; sx < MB_DISPLAY_WIDTH; sx++) {
            uint32_t mx = sx + origin_x;
            uint32_t col = mx / 8u;
            uint8_t pixel = 0u;

            if (col < (uint32_t)width && row < (uint32_t)height) {
                uint32_t map_addr;
                uint8_t entry = 0u;

#ifdef MB_TEST_MUTATE_PRC_MAP_ORDER
                map_addr = MB_TILEMAP_BASE + col * (uint32_t)height + row;
#else
                map_addr = MB_TILEMAP_BASE + row * (uint32_t)width + col;
#endif
                if (mb_bus_read8(bus, map_addr, &entry) == MB_BUS_OK) {
                    uint32_t tile_base =
                        prc_map + (uint32_t)entry * MB_TILE_BYTES;
                    uint8_t tile_byte = 0u;

                    if (mb_bus_read8(bus, tile_base + (mx % 8u),
                                     &tile_byte) == MB_BUS_OK) {
                        pixel = (uint8_t)((tile_byte >> (my % 8u)) & 1u);
                    }
                }
            }
            if (invert) {
                pixel ^= 1u;
            }
            if (pixel != 0u) {
                hw[(sy / 8u) * MB_DISPLAY_WIDTH + sx] |=
                    (uint8_t)(1u << (sy % 8u));
            }
        }
    }
}

/*
 * Read one byte through the bounds-checked bus. A fault reports false so the
 * caller can leave the destination pixel unchanged instead of aborting.
 */
static bool read_bus_byte(const mb_bus *bus, uint32_t addr, uint8_t *out)
{
    return mb_bus_read8(bus, addr, out) == MB_BUS_OK;
}

/*
 * Sprite stage: composite the 24 OAM entries over the hardware frame buffer.
 *
 * OAM entry i at $1300 + i*4 holds X (masked 0x7F, screen x = X - 16), Y
 * (masked 0x7F, screen y = Y - 16), an 8-bit tile index and the flag byte.
 * The sprite group for tile t starts at the 24-bit PRC_SPR base plus t*64 and
 * holds eight 8-byte tiles: mask and data top-left, mask and data
 * bottom-left, then the same for the right half. For a sprite-local pixel
 * (col, row), slot = (col >= 8 ? 4 : 0) + (row >= 8 ? 1 : 0), the mask byte is
 * base + slot*8 + (col % 8), the data byte is 16 bytes later and the bit is
 * row % 8.
 *
 * Mask bit 1 is transparent (leave the destination), mask bit 0 is opaque;
 * data bit 1 is black (lit) and 0 white, and the invert flag swaps those.
 * Sprites draw in painter's order 23 down to 0, so sprite 0 ends on top.
 * Clipping is per pixel at all four edges: a sprite is considered when its
 * 16x16 box intersects the screen and only the on-screen pixels are written.
 * Every OAM and sprite byte read is bounds-checked; a fault leaves that pixel
 * unchanged and never aborts the machine.
 */
static void render_sprites(uint8_t *hw, const mb_bus *bus, const mb_prc *prc)
{
    uint32_t sprite_base = read_reg24(prc->regs, MB_PRC_SPR_ADDR) &
                           MB_PRC_MAP_MASK;
    int order;

#ifdef MB_TEST_MUTATE_PRC_SPRITE_ORDER
    /* Test-only opposite: draw sprite 0 first, so sprite 23 ends on top. */
    for (order = 0; order < (int)MB_OAM_ENTRIES; order++) {
#else
    for (order = (int)MB_OAM_ENTRIES - 1; order >= 0; order--) {
#endif
        uint32_t oam = MB_OAM_BASE + (uint32_t)order * MB_OAM_ENTRY_BYTES;
        uint8_t x = 0u;
        uint8_t y = 0u;
        uint8_t tile = 0u;
        uint8_t flags = 0u;
        int x0;
        int y0;
        int sx;
        int sy;

        if (!read_bus_byte(bus, oam, &x) ||
            !read_bus_byte(bus, oam + 1u, &y) ||
            !read_bus_byte(bus, oam + 2u, &tile) ||
            !read_bus_byte(bus, oam + 3u, &flags)) {
            continue;
        }
        if ((flags & MB_SPRITE_FLAG_ENABLE) == 0u) {
            continue;
        }

        x0 = (int)(x & 0x7Fu) - (int)MB_SPRITE_ORIGIN;
        y0 = (int)(y & 0x7Fu) - (int)MB_SPRITE_ORIGIN;
        for (sy = (y0 < 0 ? 0 : y0);
             sy <= y0 + (int)MB_SPRITE_SIZE - 1 && sy < (int)MB_DISPLAY_HEIGHT;
             sy++) {
            for (sx = (x0 < 0 ? 0 : x0);
                 sx <= x0 + (int)MB_SPRITE_SIZE - 1 &&
                 sx < (int)MB_DISPLAY_WIDTH;
                 sx++) {
                uint32_t col = (uint32_t)(sx - x0);
                uint32_t row = (uint32_t)(sy - y0);
                uint32_t fx = col;
                uint32_t fy = row;
                uint32_t slot;
                uint32_t mask_addr;
                uint32_t data_addr;
                uint32_t bit;
                uint8_t mask = 0u;
                uint8_t data = 0u;
                uint8_t lit;

                if ((flags & MB_SPRITE_FLAG_HFLIP) != 0u) {
                    fx = (uint32_t)MB_SPRITE_SIZE - 1u - col;
                }
                if ((flags & MB_SPRITE_FLAG_VFLIP) != 0u) {
                    fy = (uint32_t)MB_SPRITE_SIZE - 1u - row;
                }
                slot = ((fx >= 8u) ? 4u : 0u) + ((fy >= 8u) ? 1u : 0u);
                mask_addr = sprite_base +
                            (uint32_t)tile * MB_SPRITE_TILE_BYTES +
                            slot * 8u + (fx % 8u);
                data_addr = mask_addr + 16u;
                bit = fy % 8u;
                if (!read_bus_byte(bus, mask_addr, &mask) ||
                    !read_bus_byte(bus, data_addr, &data)) {
                    continue;
                }
                if (((mask >> bit) & 1u) != 0u) {
                    continue;
                }
                lit = (uint8_t)(((data >> bit) & 1u) ^
                                (((flags & MB_SPRITE_FLAG_INVERT) != 0u) ? 1u
                                                                         : 0u));
                if (lit != 0u) {
                    hw[((uint32_t)sy / 8u) * MB_DISPLAY_WIDTH +
                       (uint32_t)sx] |= (uint8_t)(1u << ((uint32_t)sy % 8u));
                } else {
                    hw[((uint32_t)sy / 8u) * MB_DISPLAY_WIDTH +
                       (uint32_t)sx] &= (uint8_t)~(1u << ((uint32_t)sy % 8u));
                }
            }
        }
    }
}

void mb_display_render(mb_display *d, mb_bus *bus, const mb_prc *prc)
{
    uint8_t mode;
    uint8_t hw[MB_FRAMEBUFFER_SIZE];
    uint32_t i;

    /* An unbound device has no register state; keep the frame unchanged. */
    if (prc->regs == NULL) {
        d->frames_rendered++;
        return;
    }
    mode = prc->regs[MB_PRC_MODE_ADDR - MB_REG_BASE];

    /*
     * No copy stage: GDRAM keeps its previous content, so the logical
     * framebuffer must keep its previous content too instead of being cleared.
     * Clearing here would erase the BIOS boot screen when the stock BIOS turns
     * the PRC off at handoff.
     */
#ifdef MB_TEST_MUTATE_PRC_COPY_GATE
    /* Test-only opposite: ignore the bit-3 gate and always copy. */
#else
    if ((mode & MB_PRC_MODE_LCD_ENABLE) == 0u) {
        d->frames_rendered++;
        return;
    }
#endif

    /*
     * A copy runs this frame, so the logical frame is rebuilt from the
     * hardware buffer. Clearing first prevents a stale lit pixel from a
     * previous frame surviving a copy that clears its source byte.
     */
    memset(d->logical, 0, sizeof(d->logical));

    /* Start from the guest-visible buffer so direct writes survive when the
     * map stage is off. */
    for (i = 0u; i < MB_FRAMEBUFFER_SIZE; i++) {
        uint8_t byte = 0u;

        if (mb_bus_read8(bus, MB_FRAMEBUFFER_BASE + i, &byte) != MB_BUS_OK) {
            byte = 0u;
        }
        hw[i] = byte;
    }

    if ((mode & MB_PRC_MODE_MAP_ENABLE) != 0u) {
        render_map(hw, bus, prc, mode);
    }

    if ((mode & MB_PRC_MODE_SPRITES) != 0u) {
        render_sprites(hw, bus, prc);
    }

    /* Write the buffer back so the guest and the frame copy observe the
     * rendered frame; a fault on a byte is ignored. */
    for (i = 0u; i < MB_FRAMEBUFFER_SIZE; i++) {
        (void)mb_bus_write8(bus, MB_FRAMEBUFFER_BASE + i, hw[i]);
    }

    copy_hardware_to_logical(d, bus);
    d->frames_rendered++;
}

void mb_display_apply_lcd(mb_display *d, const mb_prc *prc,
                          const mb_lcd *lcd)
{
    uint8_t mode;

    if (d == NULL || prc == NULL || prc->regs == NULL || lcd == NULL) {
        return;
    }
    mode = prc->regs[MB_PRC_MODE_ADDR - MB_REG_BASE];

    /*
     * The PRC copy stage owns the panel this frame. Record the current LCD
     * write epoch so an older boot clear cannot overwrite a copied frame when
     * the copy gate is later cleared.
     */
    if ((mode & MB_PRC_MODE_LCD_ENABLE) != 0u) {
        d->last_copy_epoch = lcd->write_epoch;
        return;
    }

    /*
     * No copy this frame: the direct path owns the panel only when it has
     * written since the last copy. This is the stock-BIOS boot window (the
     * clear and display-on sequence) and a title that drives the LCD port
     * directly.
     */
    if (lcd->write_epoch > d->last_copy_epoch) {
        mb_lcd_to_logical(lcd, d->logical);
    }
}

uint32_t mb_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    uint32_t bit;

    /* The save container treats a NULL range as a zero checksum. */
    if (data == NULL) {
        return 0u;
    }
    for (i = 0u; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (bit = 0u; bit < 8u; bit++) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

uint32_t mb_display_frame_hash(const mb_display *d)
{
    return mb_crc32(d->logical, sizeof(d->logical));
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
