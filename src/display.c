/*
 * Display conversion for the authored machine.
 *
 * Provenance: the 96x64 1-bit panel, the 768-byte hardware frame buffer at
 * 0x1000 and the documented direct-write frame copy are community
 * reverse-engineering facts recorded in the Phase 2 research. No code or
 * table was copied from a reference emulator; the conversion below is an
 * original implementation of the declared profile in profile.h.
 *
 * The hardware frame buffer is a column-strip layout: byte (y/8)*96 + x
 * holds the pixels of column x for the eight rows in strip y/8, with bit
 * (y%8) the pixel at row y. The logical framebuffer is row-major, so byte
 * y*12 + x/8 holds pixels x..x+7 of row y, most significant bit first.
 * Both layouts are declared profile values, not a hardware-verified claim.
 */

#include "minibread/display.h"
#include "minibread/bus.h"
#include "minibread/profile.h"

#include <string.h>

void mb_display_init(mb_display *d)
{
    memset(d, 0, sizeof(*d));
}

void mb_display_render(mb_display *d, const mb_bus *bus, const uint8_t *regs,
                       bool render_tiles)
{
    uint32_t x;
    uint32_t y;

    (void)regs;

    memset(d->logical, 0, sizeof(d->logical));

    if (!render_tiles) {
        for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
            for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
                uint32_t addr = MB_FRAMEBUFFER_BASE +
                                (y / 8u) * MB_DISPLAY_WIDTH + x;
                uint8_t byte = 0u;
                uint8_t bit;

                if (mb_bus_read8(bus, addr, &byte) != MB_BUS_OK) {
                    byte = 0u;
                }
                bit = (uint8_t)((byte >> (y % 8u)) & 1u);
                if (bit != 0u) {
                    d->logical[y * (MB_DISPLAY_WIDTH / 8u) + (x / 8u)] |=
                        (uint8_t)(1u << (7u - (x % 8u)));
                }
            }
        }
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
