#ifndef MB_PRC_H
#define MB_PRC_H

#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * PRC register device ($2080-$208A).
 *
 * The device owns the behavior of the eleven-byte picture-rendering-controller
 * window. It stores every write through to the machine's mapped register array
 * so the handoff capture, the report and fast boot keep one register authority,
 * counts writes per register and records the last written value.
 *
 * The scroll origin is latched on write, never clamped at render time. A write
 * to $2085/$2086 stores value & 0x7F and moves the origin only when the masked
 * value is within the current map size's maximum; an out-of-range write leaves
 * the previous origin in place.
 *
 * Every value is a declared profile value derived from the cited community
 * documentation; the implementation is original project code.
 */
typedef struct {
    uint8_t *regs;                       /* machine's mapped $2000 window */
    uint32_t writes[MB_PRC_REG_SIZE];    /* per-register write count */
    uint8_t last[MB_PRC_REG_SIZE];       /* last written value */
    uint8_t origin_x;
    uint8_t origin_y;
    /*
     * Number of writes to PRC_MODE with the copy/LCD bit (bit 3) set. The
     * frame-tick sample can miss a gate the BIOS opens and clears inside one
     * frame, so this count is the direct measurement of whether the copy stage
     * was ever enabled in the run.
     */
    uint32_t mode_copy_writes;
} mb_prc;

/* Bind the device to the machine register array and clear its state. */
void mb_prc_init(mb_prc *p, uint8_t *regs);

/*
 * Reset the device for a machine reset: clear the counters, the last values and
 * the latched origin. The origin is never re-latched from the register bytes:
 * both machine reset and fast boot zero the $2080-$208A window before calling
 * this, so a reset-reuse consumer cannot inherit a stale scroll origin, map
 * base or sprite base from a previous run. The caller owns the register window.
 */
void mb_prc_reset(mb_prc *p);

/* Bus device hooks for $2080-$208A; out-of-range addresses return PASS. */
mb_dev_result mb_prc_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_prc_write(void *ctx, uint32_t addr, uint8_t value);

/* Latched scroll origin, updated only by an in-range scroll write. */
uint8_t mb_prc_origin_x(const mb_prc *p);
uint8_t mb_prc_origin_y(const mb_prc *p);

/*
 * Shared map-size table. mode is the 2-bit map-size index from PRC_MODE bits
 * 5-4, `(PRC_MODE >> MB_PRC_MODE_SIZE_SHIFT) & 0x03`; it is masked with 0x03
 * here so an out-of-range value cannot index past the four-entry table.
 * width/height are in tiles; max_x/max_y are the largest latched scroll
 * origins in pixels, `map_pixels - screen_pixels` floored at zero. Any output
 * pointer may be NULL. The scroll latch and the renderer both use this one
 * table so the size arithmetic cannot be duplicated.
 */
void mb_prc_map_limits(uint8_t mode, uint8_t *width, uint8_t *height,
                       uint8_t *max_x, uint8_t *max_y);

/*
 * Count the nonzero entries in the selected tilemap at MB_TILEMAP_BASE.
 * prc_mode is the full PRC_MODE byte; bits 5-4 select the map size and the
 * count covers width*height entries (192 or 384). ram is the machine's 4 KiB
 * RAM base. A NULL ram reports zero. The map layout stays in this module; the
 * caller only sees a count.
 */
uint32_t mb_prc_map_nonzero(const uint8_t *ram, uint8_t prc_mode);

/*
 * Count the OAM flag bytes at $1300 over the 24 entries: histogram[flags & 0x0F]
 * and the number of entries with bit 6 set. ram is the machine's 4 KiB RAM
 * base. The OAM layout stays in this module; the caller only sees counts. A
 * NULL histogram is a safe no-op that still reports bit6_set; a NULL ram
 * reports zero for both outputs.
 */
void mb_prc_oam_histogram(const uint8_t *ram, uint32_t histogram[16],
                          uint32_t *bit6_set);

#endif /* MB_PRC_H */
