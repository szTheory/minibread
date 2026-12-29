#ifndef MB_DISPLAY_H
#define MB_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bus.h"
#include "lcd.h"
#include "prc.h"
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
    /*
     * Direct-LCD bookkeeping. last_copy_epoch is the LCD write epoch that the
     * last PRC copy consumed; a newer LCD write means the direct path owns the
     * logical frame. Both are zero after mb_display_init.
     */
    uint32_t last_copy_epoch;
} mb_display;

/* Clear the logical framebuffer and the frame counter. */
void mb_display_init(mb_display *d);

/*
 * Produce one logical frame from the guest-visible hardware frame buffer.
 *
 * PRC_MODE bit 3 (the copy/LCD gate) gates the whole render and copy. When it
 * is clear nothing renders and nothing copies: the logical framebuffer keeps
 * its previous content, exactly as GDRAM does. When it is set, the renderer
 * loads the current $1000-$12FF bytes, fully overwrites them from the map
 * stage when the map-enable bit is set, writes the buffer back through the
 * same bounds-checked bus writes the guest uses, and runs the direct-write
 * frame copy: byte (y/8)*96 + x at MB_FRAMEBUFFER_BASE holds bit (y%8) for
 * pixel (x, y).
 *
 * The map stage uses the latched origin from the mb_prc snapshot, so the
 * renderer never re-clamps the scroll. A faulting map or tile read leaves the
 * affected pixels clear; the renderer never aborts the machine.
 *
 * The sprite stage composites the 24 OAM entries over the map result (or over
 * the guest's direct writes when the map stage is off). It runs in painter's
 * order 23 down to 0, applies whole-sprite flips and the invert flag, and
 * clips per pixel at every edge. A faulting OAM or sprite read leaves the
 * destination pixel unchanged.
 *
 * The bus is mutable because the map path writes the rendered hardware frame
 * buffer back; a fault on a write is ignored.
 */
void mb_display_render(mb_display *d, mb_bus *bus, const mb_prc *prc);

/*
 * Apply the direct LCD panel content when the PRC copy gate is clear and the
 * direct path has written since the last PRC copy. When the PRC copy gate is
 * set, the PRC path owns the frame and this function only records that the
 * current LCD write epoch was consumed. This keeps the PRC renderer unchanged
 * while letting the stock BIOS's $20FE/$20FF clear and display-on sequence
 * reach the same logical framebuffer and frame hash.
 */
void mb_display_apply_lcd(mb_display *d, const mb_prc *prc, const mb_lcd *lcd);

/*
 * Reflected CRC32 (polynomial 0xEDB88320, initial and final 0xFFFFFFFF) over
 * an arbitrary byte range. Exposed so the frame hash and its known-vector test
 * share one implementation.
 */
uint32_t mb_crc32(const uint8_t *data, size_t len);

/* CRC32 over the 768 logical frame bytes; the per-frame hash authority. */
uint32_t mb_display_frame_hash(const mb_display *d);

/* 1 when pixel (x, y) is lit, 0 when clear or out of bounds. */
uint8_t mb_display_pixel(const mb_display *d, uint32_t x, uint32_t y);

/* Count of set pixels across the whole logical frame. */
size_t mb_display_lit_pixels(const mb_display *d);

#endif /* MB_DISPLAY_H */
