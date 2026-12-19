#ifndef MB_DISPLAY_H
#define MB_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * The logical framebuffer is the project's display source of truth: one raw
 * 1-bit 96x64 bitmap, rows top-to-bottom, kept separate from any
 * presentation. The hardware frame buffer is guest-visible RAM in the
 * documented column-strip layout; the LCD-controller stage copies it into
 * this logical buffer.
 */
typedef struct {
    uint8_t logical[MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT / 8u];
    uint32_t frames_rendered;
} mb_display;

/* Clear the logical framebuffer and the frame counter. */
void mb_display_init(mb_display *d);

/*
 * Produce one logical frame from the guest-visible hardware frame buffer.
 * With render_tiles false the documented direct-write frame copy runs: byte
 * (y/8)*96 + x at MB_FRAMEBUFFER_BASE holds bit (y%8) for pixel (x, y).
 *
 * With render_tiles true and the PRC_MODE map-enable bit set, the mode-0 tile
 * renderer first builds the hardware frame buffer from the tile map at
 * MB_TILEMAP_BASE and the tile graphics at PRC_MAP, writes it back, then runs
 * the same frame copy. With render_tiles true and the map-enable bit clear,
 * the direct-write copy runs unchanged. A faulting map or tile read leaves
 * the affected pixels clear; the renderer never aborts the machine.
 *
 * The bus is mutable because the tile path writes the rendered hardware
 * frame buffer back through the same bounds-checked bus writes the guest
 * uses; a fault on a write is ignored.
 */
void mb_display_render(mb_display *d, mb_bus *bus, const uint8_t *regs,
                       bool render_tiles);

/* 1 when pixel (x, y) is lit, 0 when clear or out of bounds. */
uint8_t mb_display_pixel(const mb_display *d, uint32_t x, uint32_t y);

/* Count of set pixels across the whole logical frame. */
size_t mb_display_lit_pixels(const mb_display *d);

#endif /* MB_DISPLAY_H */
