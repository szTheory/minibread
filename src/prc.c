/*
 * PRC register device for the authored machine ($2080-$208A).
 *
 * Provenance: the register map, the scroll latch rule and the map-size maxima
 * are declared profile values derived from the cited community documentation
 * (pokemon-mini.net PRC page, pm-dev-docs registers). The implementation is
 * original project code; no reference-emulator code or table was copied.
 *
 * The device never clamps at render time. A scroll write stores the 7-bit
 * value and moves the latched origin only when the masked value is at most the
 * maximum for the current map size. That is the only behavior that reproduces
 * the documented "out-of-range write leaves the origin unchanged" rule.
 */

#include "minibread/prc.h"

#include <stddef.h>
#include <string.h>

/* Per-mode map dimensions and scroll maxima in pixels (declared profile). */
typedef struct {
    uint8_t width;   /* tiles */
    uint8_t height;  /* tiles */
    uint8_t max_x;   /* pixels */
    uint8_t max_y;   /* pixels */
} prc_map_size;

static const prc_map_size k_map_sizes[4] = {
    { 12u, 16u, 0u, 64u },
    { 16u, 12u, 32u, 32u },
    { 24u, 8u, 96u, 0u },
    { 24u, 16u, 96u, 64u }
};

static uint32_t scroll_mask(void)
{
    return 0x7Fu;
}

void mb_prc_map_limits(uint8_t mode, uint8_t *width, uint8_t *height,
                       uint8_t *max_x, uint8_t *max_y)
{
    const prc_map_size *size = &k_map_sizes[(uint32_t)mode & 0x03u];

    if (width != NULL) {
        *width = size->width;
    }
    if (height != NULL) {
        *height = size->height;
    }
    if (max_x != NULL) {
        *max_x = size->max_x;
    }
    if (max_y != NULL) {
        *max_y = size->max_y;
    }
}

/* The map-size index is PRC_MODE bits 5-4; 0 is the default 12x16 map. */
static uint8_t current_map_index(const mb_prc *p)
{
    uint8_t mode = p->regs[MB_PRC_MODE_ADDR - MB_REG_BASE];

    return (uint8_t)(((uint32_t)mode & MB_PRC_MODE_SIZE_MASK) >>
                     MB_PRC_MODE_SIZE_SHIFT);
}

/*
 * Latch one scroll axis. The stored register byte is always the masked value;
 * the origin moves only when the masked value is in range for the current map.
 */
static void latch_scroll(mb_prc *p, uint32_t addr, uint8_t value)
{
    uint8_t max_x = 0u;
    uint8_t max_y = 0u;
    uint8_t masked = (uint8_t)((uint32_t)value & scroll_mask());

    mb_prc_map_limits(current_map_index(p), NULL, NULL, &max_x, &max_y);
    p->regs[addr - MB_REG_BASE] = masked;
    if (addr == MB_PRC_SCROLL_X_ADDR) {
#ifdef MB_TEST_MUTATE_PRC_SCROLL_CLAMP
        /* Test-only opposite: accept every masked value at write time. */
        p->origin_x = masked;
#else
        if ((uint32_t)masked <= (uint32_t)max_x) {
            p->origin_x = masked;
        }
#endif
    } else {
#ifdef MB_TEST_MUTATE_PRC_SCROLL_CLAMP
        p->origin_y = masked;
#else
        if ((uint32_t)masked <= (uint32_t)max_y) {
            p->origin_y = masked;
        }
#endif
    }
}

void mb_prc_init(mb_prc *p, uint8_t *regs)
{
    memset(p, 0, sizeof(*p));
    p->regs = regs;
}

void mb_prc_reset(mb_prc *p)
{
    memset(p->writes, 0, sizeof(p->writes));
    memset(p->last, 0, sizeof(p->last));
    p->origin_x = 0u;
    p->origin_y = 0u;
    p->mode_copy_writes = 0u;

    /*
     * The origin is cleared, never re-latched from the register bytes. Both
     * machine reset and fast boot zero the $2080-$208A window before calling
     * this, so a reset-reuse consumer cannot inherit a stale scroll origin,
     * map base, sprite base or copy-enable count from a previous run. The
     * caller owns the register window; this device only owns its counters,
     * last values and latched origin.
     */
}

mb_dev_result mb_prc_read(void *ctx, uint32_t addr, uint8_t *out)
{
    const mb_prc *p = ctx;

    if (p->regs == NULL || addr < MB_PRC_BASE ||
        (addr - MB_PRC_BASE) >= MB_PRC_REG_SIZE) {
        return MB_DEV_PASS;
    }
    *out = p->regs[addr - MB_REG_BASE];
    return MB_DEV_HANDLED;
}

mb_dev_result mb_prc_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_prc *p = ctx;
    uint32_t index;

    if (p->regs == NULL || addr < MB_PRC_BASE ||
        (addr - MB_PRC_BASE) >= MB_PRC_REG_SIZE) {
        return MB_DEV_PASS;
    }

    index = addr - MB_PRC_BASE;
    p->writes[index]++;
    p->last[index] = value;
    if (addr == MB_PRC_MODE_ADDR &&
        ((uint32_t)value & MB_PRC_MODE_LCD_ENABLE) != 0u) {
        p->mode_copy_writes++;
    }

    if (addr == MB_PRC_SCROLL_X_ADDR || addr == MB_PRC_SCROLL_Y_ADDR) {
        latch_scroll(p, addr, value);
    } else {
        p->regs[addr - MB_REG_BASE] = value;
    }
    return MB_DEV_HANDLED;
}

uint8_t mb_prc_origin_x(const mb_prc *p)
{
    return p->origin_x;
}

uint8_t mb_prc_origin_y(const mb_prc *p)
{
    return p->origin_y;
}

uint32_t mb_prc_map_nonzero(const uint8_t *ram, uint8_t prc_mode)
{
    uint8_t width = 0u;
    uint8_t height = 0u;
    uint32_t entries;
    uint32_t count = 0u;
    uint32_t i;
    uint8_t index = (uint8_t)(((uint32_t)prc_mode & MB_PRC_MODE_SIZE_MASK) >>
                              MB_PRC_MODE_SIZE_SHIFT);

    if (ram == NULL) {
        return 0u;
    }
    mb_prc_map_limits(index, &width, &height, NULL, NULL);
    entries = (uint32_t)width * (uint32_t)height;
    for (i = 0u; i < entries; i++) {
        size_t offset = (size_t)(MB_TILEMAP_BASE - MB_RAM_BASE) + (size_t)i;

        if (offset >= (size_t)MB_RAM_SIZE) {
            break;
        }
        if (ram[offset] != 0u) {
            count++;
        }
    }
    return count;
}

void mb_prc_oam_histogram(const uint8_t *ram, uint32_t histogram[16],
                          uint32_t *bit6_set)
{
    uint32_t i;

    if (bit6_set != NULL) {
        *bit6_set = 0u;
    }
    if (histogram != NULL) {
        memset(histogram, 0, 16u * sizeof(histogram[0]));
    }
    if (ram == NULL) {
        return;
    }

    for (i = 0u; i < MB_OAM_ENTRIES; i++) {
        size_t offset = (size_t)(MB_OAM_BASE - MB_RAM_BASE) +
                        (size_t)i * MB_OAM_ENTRY_BYTES +
                        (size_t)MB_OAM_ENTRY_BYTES - 1u;
        uint8_t flags = ram[offset];

        if (histogram != NULL) {
            histogram[flags & 0x0Fu]++;
        }
        if ((flags & 0x40u) != 0u && bit6_set != NULL) {
            (*bit6_set)++;
        }
    }
}
