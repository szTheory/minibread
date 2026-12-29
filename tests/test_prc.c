/*
 * PRC device and map-stage assertions.
 *
 * The latch tests prove the documented scroll rule: a write stores the 7-bit
 * value but moves the origin only when the masked value is within the current
 * map size's maximum, so an out-of-range write can never move the origin. The
 * map test proves one authored scene reaches a deterministic CRC32 through the
 * mode-0 map stage.
 *
 * All values are declared profile values; the fixture bytes are original and
 * synthetic.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/display.h"
#include "minibread/machine.h"
#include "minibread/prc.h"
#include "minibread/profile.h"
#include "test.h"

/* Byte-for-byte mirrors of the tracked fixtures, compiled without file I/O. */
extern const size_t mb_fixture_bios_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern const size_t mb_fixture_prc_map_scene_size;
extern uint8_t mb_fixture_prc_map_scene[];

/* CRC32 of the 768-byte logical frame for the two-pixel authored scene:
 * logical[0] = 0xC0 (pixels (0,0) and (1,0)) and every other byte zero. */
#define PRC_MAP_SCENE_HASH 0xEC4A13DCu

static uint8_t ram[MB_RAM_SIZE];
static uint8_t regs[MB_REG_SIZE];
static uint8_t rom[512];

static int setup_bus(mb_bus *bus, mb_prc *prc)
{
    mb_device dev;

    memset(ram, 0, sizeof(ram));
    memset(regs, 0, sizeof(regs));
    memset(rom, 0, sizeof(rom));
    mb_bus_init(bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_RAM_BASE, MB_RAM_SIZE, ram, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_REG_BASE, MB_REG_SIZE, regs, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_CART_BASE, (uint32_t)sizeof(rom), rom,
                              false));

    mb_prc_init(prc, regs);
    dev.base = MB_PRC_BASE;
    dev.size = MB_PRC_REG_SIZE;
    dev.read = mb_prc_read;
    dev.write = mb_prc_write;
    dev.ctx = prc;
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_add_device(bus, &dev));
    return 0;
}

static int test_scroll_latch(void)
{
    mb_bus bus;
    mb_prc prc;
    uint8_t value = 0u;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }

    /* Mode 0: max X 0, max Y 64. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 10u));
    TEST_ASSERT_EQ(10u, mb_prc_origin_y(&prc));
    TEST_ASSERT_EQ(10u, regs[MB_PRC_SCROLL_Y_ADDR - MB_REG_BASE]);

    /* 100 is within the 7-bit mask but beyond mode 0's max Y of 64. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 100u));
    TEST_ASSERT_EQ(10u, mb_prc_origin_y(&prc));
    TEST_ASSERT_EQ(100u, regs[MB_PRC_SCROLL_Y_ADDR - MB_REG_BASE]);

    /* Mode 0 max X is 0, so a write of 1 cannot move the origin. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 1u));
    TEST_ASSERT_EQ(0u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(1u, regs[MB_PRC_SCROLL_X_ADDR - MB_REG_BASE]);

    /* The write counters and last values record every write. */
    TEST_ASSERT_EQ(2u, prc.writes[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE]);
    TEST_ASSERT_EQ(100u, prc.last[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE]);
    TEST_ASSERT_EQ(1u, prc.writes[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE]);
    TEST_ASSERT_EQ(1u, prc.last[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE]);

    /*
     * $2087 is the sprite-base low byte, never scroll Y. Writing it must not
     * move the Y origin, and a read must return the written byte.
     */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_SPR_ADDR, 0x42u));
    TEST_ASSERT_EQ(10u, mb_prc_origin_y(&prc));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&bus, MB_PRC_SPR_ADDR, &value));
    TEST_ASSERT_EQ(0x42u, value);
    /* The sprite-base write must not increment the scroll-Y counter. */
    TEST_ASSERT_EQ(2u, prc.writes[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE]);
    return 0;
}

/* Program the 24-bit PRC_MAP register through the device window. */
static int program_prc_map(mb_bus *bus, uint32_t base)
{
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_MAP_ADDR,
                                 (uint8_t)(base & 0xFFu)));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_MAP_ADDR + 1u,
                                 (uint8_t)((base >> 8) & 0xFFu)));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_MAP_ADDR + 2u,
                                 (uint8_t)((base >> 16) & 0xFFu)));
    return 0;
}

/* Write one 8-byte column-major tile graphic into the mapped cartridge. */
static void write_tile(uint32_t tile_base, const uint8_t bytes[8])
{
    uint32_t i;

    for (i = 0u; i < MB_TILE_BYTES; i++) {
        rom[tile_base - MB_CART_BASE + i] = bytes[i];
    }
}

/* Program the 24-bit PRC_SPR register through the device window. */
static int program_prc_spr(mb_bus *bus, uint32_t base)
{
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_SPR_ADDR,
                                 (uint8_t)(base & 0xFFu)));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_SPR_ADDR + 1u,
                                 (uint8_t)((base >> 8) & 0xFFu)));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(bus, MB_PRC_SPR_ADDR + 2u,
                                 (uint8_t)((base >> 16) & 0xFFu)));
    return 0;
}

/* Write one OAM entry through the device window. */
static int write_oam(mb_bus *bus, uint32_t index, uint8_t x, uint8_t y,
                     uint8_t tile, uint8_t flags)
{
    uint32_t addr = MB_OAM_BASE + index * MB_OAM_ENTRY_BYTES;

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(bus, addr, x));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(bus, addr + 1u, y));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(bus, addr + 2u, tile));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(bus, addr + 3u, flags));
    return 0;
}

/*
 * Fill one 64-byte sprite group with a uniform mask and data byte. The group
 * holds mask/data top-left, mask/data bottom-left, then the right half.
 */
static void fill_sprite_group(uint32_t base, uint8_t mask, uint8_t data)
{
    static const uint32_t mask_slots[4] = { 0u, 8u, 32u, 40u };
    static const uint32_t data_slots[4] = { 16u, 24u, 48u, 56u };
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < MB_SPRITE_TILE_BYTES; i++) {
        rom[base - MB_CART_BASE + i] = 0u;
    }
    for (i = 0u; i < 4u; i++) {
        for (j = 0u; j < 8u; j++) {
            rom[base - MB_CART_BASE + mask_slots[i] + j] = mask;
            rom[base - MB_CART_BASE + data_slots[i] + j] = data;
        }
    }
}

/* Set one sprite-local pixel's mask and data bit in a sprite group. */
static void set_sprite_pixel(uint32_t base, uint32_t col, uint32_t row,
                             uint8_t mask, uint8_t data)
{
    uint32_t slot = ((col >= 8u) ? 4u : 0u) + ((row >= 8u) ? 1u : 0u);
    uint32_t mask_off = slot * 8u + (col % 8u);
    uint32_t data_off = mask_off + 16u;
    uint32_t bit = row % 8u;
    uint8_t *m = &rom[base - MB_CART_BASE + mask_off];
    uint8_t *d = &rom[base - MB_CART_BASE + data_off];

    if (mask != 0u) {
        *m |= (uint8_t)(1u << bit);
    } else {
        *m &= (uint8_t)~(1u << bit);
    }
    if (data != 0u) {
        *d |= (uint8_t)(1u << bit);
    } else {
        *d &= (uint8_t)~(1u << bit);
    }
}

/*
 * The shared table pins the four documented sizes and their scroll maxima.
 * An out-of-range index is masked to 0x03, so it cannot read past the table.
 */
static int test_map_limits_table(void)
{
    uint8_t width = 0u;
    uint8_t height = 0u;
    uint8_t max_x = 0u;
    uint8_t max_y = 0u;

    mb_prc_map_limits(0u, &width, &height, &max_x, &max_y);
    TEST_ASSERT_EQ(12u, width);
    TEST_ASSERT_EQ(16u, height);
    TEST_ASSERT_EQ(0u, max_x);
    TEST_ASSERT_EQ(64u, max_y);

    mb_prc_map_limits(1u, &width, &height, &max_x, &max_y);
    TEST_ASSERT_EQ(16u, width);
    TEST_ASSERT_EQ(12u, height);
    TEST_ASSERT_EQ(32u, max_x);
    TEST_ASSERT_EQ(32u, max_y);

    mb_prc_map_limits(2u, &width, &height, &max_x, &max_y);
    TEST_ASSERT_EQ(24u, width);
    TEST_ASSERT_EQ(8u, height);
    TEST_ASSERT_EQ(96u, max_x);
    TEST_ASSERT_EQ(0u, max_y);

    mb_prc_map_limits(3u, &width, &height, &max_x, &max_y);
    TEST_ASSERT_EQ(24u, width);
    TEST_ASSERT_EQ(16u, height);
    TEST_ASSERT_EQ(96u, max_x);
    TEST_ASSERT_EQ(64u, max_y);

    /* The index is masked, so 7 selects the same entry as 3. */
    mb_prc_map_limits(7u, &width, &height, &max_x, &max_y);
    TEST_ASSERT_EQ(24u, width);
    TEST_ASSERT_EQ(16u, height);
    TEST_ASSERT_EQ(96u, max_x);
    TEST_ASSERT_EQ(64u, max_y);
    return 0;
}

/*
 * Every mode renders the row-major map window. A 2x2 block placed at map row
 * 1, column 1 must appear at screen (8,8)..(9,9) in all four sizes; a
 * transposed map address would read a different entry and leave it blank.
 */
static int test_four_map_sizes(void)
{
    static const uint8_t block[MB_TILE_BYTES] = {
        0x03u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    static const uint8_t widths[4] = { 12u, 16u, 24u, 24u };
    static const uint8_t heights[4] = { 16u, 12u, 8u, 16u };
    uint32_t size;

    for (size = 0u; size < 4u; size++) {
        mb_bus bus;
        mb_prc prc;
        mb_display display;
        uint32_t entry_index = (uint32_t)widths[size] + 1u;

        if (setup_bus(&bus, &prc) != 0) {
            return 1;
        }
        if (program_prc_map(&bus, 0x2200u) != 0) {
            return 1;
        }
        write_tile(0x2210u, block);
        TEST_ASSERT_EQ(MB_BUS_OK,
                       mb_bus_write8(&bus,
                                     MB_TILEMAP_BASE + entry_index, 0x02u));
        TEST_ASSERT_EQ(MB_BUS_OK,
                       mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                     (uint8_t)(0x0Au | (size << 4))));

        mb_display_init(&display);
        mb_display_render(&display, &bus, &prc);

        TEST_ASSERT_EQ(1, mb_display_pixel(&display, 8u, 8u));
        TEST_ASSERT_EQ(1, mb_display_pixel(&display, 9u, 8u));
        TEST_ASSERT_EQ(1, mb_display_pixel(&display, 8u, 9u));
        TEST_ASSERT_EQ(1, mb_display_pixel(&display, 9u, 9u));
        TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
        TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&display));
        (void)heights[size];
    }
    return 0;
}

/*
 * A coordinate outside the map renders blank and never wraps. Latch a Y
 * origin of 64 in mode 3, then switch to mode 2 (height 8) without a scroll
 * write: the origin is not revalidated, so row 8 is outside the mode-2 map.
 * Entry 0 would light (0,0) if the row wrapped to 0.
 */
static int test_map_no_wrap(void)
{
    static const uint8_t block[MB_TILE_BYTES] = {
        0x03u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    write_tile(0x2210u, block);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x02u));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x3Au));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 64u));
    TEST_ASSERT_EQ(64u, mb_prc_origin_y(&prc));

    /* The mode change alone must not revalidate the latched origin. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x2Au));
    TEST_ASSERT_EQ(64u, mb_prc_origin_y(&prc));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * The tile graphic is column-major: byte 0 is column 0 and its bits run down
 * the rows. Byte 0 = 0x01 lights (0,0) only; byte 0 = 0x02 lights (0,1) and
 * not (1,0), which a row-major tile read would reverse.
 */
static int test_column_major_tile(void)
{
    static const uint8_t column_pixel[MB_TILE_BYTES] = {
        0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    static const uint8_t second_row[MB_TILE_BYTES] = {
        0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    write_tile(0x2218u, column_pixel);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x03u));
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));

    write_tile(0x2218u, second_row);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * An out-of-range scroll write stores the masked register byte but leaves the
 * origin in place. The frame after Y=100 is byte-identical to the frame after
 * Y=10 because the latched origin did not move.
 */
static int test_scroll_rejects_out_of_range(void)
{
    static const uint8_t row_pixel[MB_TILE_BYTES] = {
        0x04u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;
    uint32_t first_hash;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    write_tile(0x2218u, row_pixel);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE + 12u, 0x03u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 10u));
    TEST_ASSERT_EQ(10u, mb_prc_origin_y(&prc));
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    first_hash = mb_display_frame_hash(&display);

    /* 100 is within the 7-bit mask but beyond mode 0's max Y of 64. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 100u));
    TEST_ASSERT_EQ(10u, mb_prc_origin_y(&prc));
    TEST_ASSERT_EQ(100u, regs[MB_PRC_SCROLL_Y_ADDR - MB_REG_BASE]);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(first_hash, mb_display_frame_hash(&display));
    return 0;
}

/*
 * The write-time clamp is mode-aware: mode 1 rejects 72 and 96, mode 2 accepts
 * 96, and a later mode change alone does not revalidate the latched 96. The
 * out-of-map columns then render blank instead of wrapping.
 */
static int test_scroll_mode_aware(void)
{
    static const uint8_t block[MB_TILE_BYTES] = {
        0x03u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    write_tile(0x2210u, block);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x02u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE + 12u, 0x02u));

    /* Mode 1: max X 32. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x1Au));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 8u));
    TEST_ASSERT_EQ(8u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 200u));
    TEST_ASSERT_EQ(8u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(72u, regs[MB_PRC_SCROLL_X_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 96u));
    TEST_ASSERT_EQ(8u, mb_prc_origin_x(&prc));

    /* Mode 2: max X 96 accepts the value the mode-1 latch rejected. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x2Au));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 96u));
    TEST_ASSERT_EQ(96u, mb_prc_origin_x(&prc));

    /* Back to mode 1 with no scroll write: the origin stays 96. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x1Au));
    TEST_ASSERT_EQ(96u, mb_prc_origin_x(&prc));
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    /* Column 12 is visible at the left; column 16 is outside and blank. */
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 32u, 0u));
    return 0;
}

/* Mode 2 has max Y 0, so a Y write cannot move the vertical origin. */
static int test_mode2_y_clamp(void)
{
    mb_bus bus;
    mb_prc prc;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x2Au));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 1u));
    TEST_ASSERT_EQ(0u, mb_prc_origin_y(&prc));
    TEST_ASSERT_EQ(1u, regs[MB_PRC_SCROLL_Y_ADDR - MB_REG_BASE]);
    return 0;
}

/* Mode 3 accepts both maxima and rejects one pixel beyond each. */
static int test_mode3_maxima(void)
{
    mb_bus bus;
    mb_prc prc;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x3Au));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 96u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 64u));
    TEST_ASSERT_EQ(96u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(64u, mb_prc_origin_y(&prc));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_X_ADDR, 97u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_SCROLL_Y_ADDR, 65u));
    TEST_ASSERT_EQ(96u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(64u, mb_prc_origin_y(&prc));
    return 0;
}

/*
 * The invert bit complements the whole map layer: two lit pixels become
 * 6144 - 2 = 6142. With the map stage off, a direct guest byte is untouched
 * by the invert bit, so inversion belongs to the map layer only.
 */
static int test_map_inversion(void)
{
    static const uint8_t two_pixels[MB_TILE_BYTES] = {
        0x01u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;
    uint32_t plain_hash;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    write_tile(0x2208u, two_pixels);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    plain_hash = mb_display_frame_hash(&display);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Bu));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(6142u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_TRUE(plain_hash != mb_display_frame_hash(&display));

    /*
     * Map off, invert on: the direct guest byte is not complemented. Clear
     * the buffer first because the inverted map stage wrote its result back
     * to the guest-visible frame buffer.
     */
    {
        uint32_t i;

        for (i = 0u; i < MB_FRAMEBUFFER_SIZE; i++) {
            TEST_ASSERT_EQ(MB_BUS_OK,
                           mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + i, 0u));
        }
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x09u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x01u));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/* Clear the guest-visible hardware frame buffer between sprite cases. */
static void clear_framebuffer(mb_bus *bus)
{
    uint32_t i;

    for (i = 0u; i < MB_FRAMEBUFFER_SIZE; i++) {
        (void)mb_bus_write8(bus, MB_FRAMEBUFFER_BASE + i, 0u);
    }
}

/*
 * Compositing formula: out = (dst & mask) | (data & ~mask). Mask bit 1
 * leaves the destination byte alone, mask bit 0 takes the data bit (1 = lit,
 * 0 = clear). The guest's direct column byte lights rows 0 and 1 of column 0;
 * the sprite is transparent at (0,0), opaque-and-clear at (0,1) and
 * opaque-and-lit at (0,2).
 */
static int test_sprite_mask_composite(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0x00u);
    set_sprite_pixel(0x2100u, 0u, 0u, 1u, 0u);
    set_sprite_pixel(0x2100u, 0u, 1u, 0u, 0u);
    set_sprite_pixel(0x2100u, 0u, 2u, 0u, 1u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x03u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 2u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 3u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * Two sprites at the same position: sprite 1 is drawn first and sprite 0 last,
 * so sprite 0's data wins at every pixel. Sprite 0 lights (0,0) and clears
 * (1,0); sprite 1 does the opposite.
 */
static int test_sprite_priority(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0x00u);
    fill_sprite_group(0x2140u, 0x00u, 0x00u);
    set_sprite_pixel(0x2100u, 0u, 0u, 0u, 1u);
    set_sprite_pixel(0x2100u, 1u, 0u, 0u, 0u);
    set_sprite_pixel(0x2140u, 0u, 0u, 0u, 0u);
    set_sprite_pixel(0x2140u, 1u, 0u, 0u, 1u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    if (write_oam(&bus, 1u, 16u, 16u, 1u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * Enable is OAM flag bit 3. A clear enable bit draws nothing; the shifted
 * table's bit 6 alone (0x40) draws nothing; 0x48 (bit 6 plus bit 3) draws
 * because bit 3 is set. The tile is fully opaque and fully lit, so a drawn
 * sprite lights all 256 pixels.
 */
static int test_sprite_enable_flags(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);

    if (write_oam(&bus, 0u, 16u, 16u, 0u, 0x00u) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));

    if (write_oam(&bus, 0u, 16u, 16u, 0u, 0x40u) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));

    if (write_oam(&bus, 0u, 16u, 16u, 0u, 0x48u) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * A sprite at raw (16,16) places its 16x16 box at the screen origin. A mask
 * that is transparent at the four corners and opaque elsewhere leaves exactly
 * 256 - 4 = 252 lit pixels when every data bit is set.
 */
static int test_sprite_corner_mask(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    set_sprite_pixel(0x2100u, 0u, 0u, 1u, 1u);
    set_sprite_pixel(0x2100u, 15u, 0u, 1u, 1u);
    set_sprite_pixel(0x2100u, 0u, 15u, 1u, 1u);
    set_sprite_pixel(0x2100u, 15u, 15u, 1u, 1u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(252u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 15u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 15u, 15u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 1u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 8u, 8u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 14u, 14u));
    return 0;
}

/*
 * The H-flip applies to the whole 16x16 sprite before tile selection, so the
 * single lit pixel at sprite-local (0,0) moves to (15,0). A per-tile mirror
 * would put it at (7,0) instead, which the second assertion rules out.
 */
static int test_sprite_hflip(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0x00u);
    set_sprite_pixel(0x2100u, 0u, 0u, 0u, 1u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u,
                  (uint8_t)(MB_SPRITE_FLAG_ENABLE |
                            MB_SPRITE_FLAG_HFLIP)) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 15u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 7u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * The V-flip also applies to the whole sprite: local (0,0) moves to (0,15),
 * not to the per-tile (0,7).
 */
static int test_sprite_vflip(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0x00u);
    set_sprite_pixel(0x2100u, 0u, 0u, 0u, 1u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u,
                  (uint8_t)(MB_SPRITE_FLAG_ENABLE |
                            MB_SPRITE_FLAG_VFLIP)) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 7u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * Invert swaps the data bit only. With every data bit clear, an opaque sprite
 * lights 256 pixels; the one transparent mask bit at (0,0) still leaves the
 * destination clear, so 255 pixels are lit and transparency is unchanged.
 */
static int test_sprite_invert(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0x00u);
    set_sprite_pixel(0x2100u, 0u, 0u, 1u, 0u);
    if (write_oam(&bus, 0u, 16u, 16u, 0u,
                  (uint8_t)(MB_SPRITE_FLAG_ENABLE |
                            MB_SPRITE_FLAG_INVERT)) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(255u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    return 0;
}

/*
 * The map-invert bit belongs to the map layer. With the map stage off and
 * sprites on, setting it must leave the sprite frame byte-identical. This is
 * the sprite half of the inversion truth deferred from plan 07-02.
 */
static int test_sprite_map_invert_does_not_affect_sprites(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;
    uint32_t plain_hash;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    if (write_oam(&bus, 0u, 16u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    plain_hash = mb_display_frame_hash(&display);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES |
                                           MB_PRC_MODE_INVERT)));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(plain_hash, mb_display_frame_hash(&display));
    return 0;
}

/*
 * Clipping is per pixel. Raw X or Y of 0 puts the sprite entirely off the
 * left or top edge. Raw X of 96 places the box at x 80..95, fully visible and
 * dropped by a coarse raw-X rule. Raw Y of 63 places the box at rows 47..62.
 * Raw X of 104 clips to columns 88..95 (128 pixels); raw Y of 71 clips to
 * rows 55..63 (144 pixels).
 */
static int test_sprite_clipping(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));
    mb_display_init(&display);

    /* Raw X 0: the box starts at screen x -16, so nothing is drawn. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 0u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));

    /* Raw Y 0: the box starts at screen y -16, so nothing is drawn. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 16u, 0u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));

    /* Raw X 96: the box sits at x 80..95 and is fully visible. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 96u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 80u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 95u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 79u, 0u));

    /* Raw Y 63: the box sits at rows 47..62 and is fully visible. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 16u, 63u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 47u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 15u, 62u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 63u));

    /* Raw X 104: only columns 88..95 survive, 8 columns x 16 rows. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 104u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(128u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 88u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 95u, 15u));

    /* Raw Y 71: only rows 55..63 survive, 9 rows x 16 columns. */
    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 16u, 71u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(144u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 55u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 15u, 63u));
    return 0;
}

/*
 * A sprite base outside mapped memory must leave the destination pixels
 * unchanged and must not abort the machine. The only expected content is the
 * guest's direct frame-buffer byte; RAM above the frame buffer and the whole
 * register window stay untouched.
 */
static int test_sprite_out_of_range_base(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;
    uint8_t ram_before[MB_RAM_SIZE];
    uint8_t regs_before[MB_REG_SIZE];

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    if (program_prc_spr(&bus, 0x5000u) != 0) {
        return 1;
    }
    if (write_oam(&bus, 0u, 16u, 16u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 2u, 0x01u));

    memcpy(ram_before, ram, sizeof(ram_before));
    memcpy(regs_before, regs, sizeof(regs_before));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1u, display.frames_rendered);
    TEST_ASSERT_MEM_EQ(ram_before + 0x300u, ram + 0x300u,
                       sizeof(ram) - 0x300u);
    TEST_ASSERT_MEM_EQ(regs_before, regs, sizeof(regs));
    return 0;
}

/*
 * OAM X and Y are masked with 0x7F, so raw 0x90 behaves as 0x10 and the box
 * sits at the screen origin. The tile index is an 8-bit group selector, so
 * tile 2 reads the group at base + 2*64.
 */
static int test_sprite_xy_mask_and_tile_index(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_spr(&bus, 0x2100u) != 0) {
        return 1;
    }
    fill_sprite_group(0x2100u, 0x00u, 0xFFu);
    fill_sprite_group(0x2180u, 0x00u, 0x00u);
    set_sprite_pixel(0x2180u, 0u, 0u, 0u, 1u);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR,
                                 (uint8_t)(MB_PRC_MODE_LCD_ENABLE |
                                           MB_PRC_MODE_SPRITES)));
    mb_display_init(&display);

    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 0x90u, 0x90u, 0u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(256u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 15u, 15u));

    clear_framebuffer(&bus);
    if (write_oam(&bus, 0u, 16u, 16u, 2u, MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    return 0;
}

/*
 * The OAM histogram counts all 24 entries: bucket flags & 0x0F, plus the
 * number of entries with bit 6 set. Twenty zero-flag entries and one 0x40
 * entry share bucket 0; the 0x4B and 0x40 entries set bit 6.
 */
static int test_oam_histogram(void)
{
    uint8_t oam_ram[MB_RAM_SIZE];
    uint32_t histogram[16];
    uint32_t bit6 = 0u;
    uint32_t sum = 0u;
    uint32_t i;

    memset(oam_ram, 0, sizeof(oam_ram));
    oam_ram[(MB_OAM_BASE - MB_RAM_BASE) + 3u] = 0x08u;
    oam_ram[(MB_OAM_BASE - MB_RAM_BASE) + 4u + 3u] = 0x4Bu;
    oam_ram[(MB_OAM_BASE - MB_RAM_BASE) + 8u + 3u] = 0x40u;
    oam_ram[(MB_OAM_BASE - MB_RAM_BASE) + 12u + 3u] = 0x0Fu;

    mb_prc_oam_histogram(oam_ram, histogram, &bit6);

    TEST_ASSERT_EQ(21u, histogram[0]);
    TEST_ASSERT_EQ(1u, histogram[8]);
    TEST_ASSERT_EQ(1u, histogram[0x0Bu]);
    TEST_ASSERT_EQ(1u, histogram[0x0Fu]);
    TEST_ASSERT_EQ(2u, bit6);
    for (i = 0u; i < 16u; i++) {
        sum += histogram[i];
    }
    TEST_ASSERT_EQ(24u, sum);

    /* A NULL histogram is a safe no-op that still reports the bit-6 count. */
    bit6 = 0u;
    mb_prc_oam_histogram(oam_ram, NULL, &bit6);
    TEST_ASSERT_EQ(2u, bit6);
    return 0;
}

/*
 * The map-populated count covers the selected map size only. Mode 0 (12x16)
 * counts 192 entries; mode 3 (24x16) counts 384. Entries past the mode-0 map
 * must not leak into the count, and a NULL RAM base reports zero.
 */
static int test_map_nonzero_and_copy_writes(void)
{
    mb_bus bus;
    mb_prc prc;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }

    /* Entry 0 is inside every map; entry 200 is inside only mode 3. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x05u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE + 200u, 0x07u));
    TEST_ASSERT_EQ(1u, mb_prc_map_nonzero(ram, 0x0Au));  /* mode 0 */
    TEST_ASSERT_EQ(2u, mb_prc_map_nonzero(ram, 0x3Au));  /* mode 3 */
    TEST_ASSERT_EQ(0u, mb_prc_map_nonzero(NULL, 0x3Au));

    /* Only a mode write with the copy/LCD bit set increments the count. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x02u));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Bu));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x00u));
    TEST_ASSERT_EQ(2u, prc.mode_copy_writes);

    /* Reset clears the count and the origin without re-reading the window. */
    mb_prc_reset(&prc);
    TEST_ASSERT_EQ(0u, prc.mode_copy_writes);
    TEST_ASSERT_EQ(0u, mb_prc_origin_x(&prc));
    TEST_ASSERT_EQ(0u, mb_prc_origin_y(&prc));
    return 0;
}

static int test_crc32_vector(void)
{
    static const uint8_t vector[9] = {
        '1', '2', '3', '4', '5', '6', '7', '8', '9'
    };

    /* The standard reflected CRC32 check value for "123456789". */
    TEST_ASSERT_EQ(0xCBF43926u, mb_crc32(vector, sizeof(vector)));
    return 0;
}

/*
 * A small map in RAM (entry 0 = tile 1) and a tile at PRC_MAP in the
 * cartridge with column bytes 0x01, 0x01. The map stage must light exactly
 * (0,0) and (1,0) and produce a stable documented CRC32 across two renders.
 */
static int test_map_scene_hash(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_display display;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }

    /* PRC_MAP = 0x2200, mode 0 map + LCD. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MAP_ADDR, 0x00u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MAP_ADDR + 1u, 0x22u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MAP_ADDR + 2u, 0x00u));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x01u));
    rom[0x2208 - MB_CART_BASE + 0u] = 0x01u;
    rom[0x2208 - MB_CART_BASE + 1u] = 0x01u;

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(PRC_MAP_SCENE_HASH, mb_display_frame_hash(&display));

    /* A second render of the same static scene must produce the same hash. */
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(PRC_MAP_SCENE_HASH, mb_display_frame_hash(&display));
    return 0;
}

/*
 * The authored map scene end to end: the real reset_witness BIOS jumps to
 * $2102, the fixture programs the PRC map stage and self-loops, and one
 * declared frame renders exactly the two documented pixels and CRC32. The
 * fixture bytes are original and synthetic.
 */
static int test_authored_scene(void)
{
    mb_machine m;
    mb_stop_reason reason;

    TEST_ASSERT_EQ((size_t)1024u, mb_fixture_prc_map_scene_size);
    if (!mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                              mb_fixture_bios_reset_witness_size,
                              mb_fixture_prc_map_scene,
                              mb_fixture_prc_map_scene_size,
                              MB_CART_LAYOUT_TRIMMED)) {
        return 1;
    }
    mb_machine_reset(&m);
    m.frames_limited = true;
    m.frame_limit = 1u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    /* Reset clears the factor latch; the frame tick sets it after a copy. */
    TEST_ASSERT_EQ(0u, (unsigned)(m.irq.active[0] & 0x80u));

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    /* Vector 0x06 is the LCD copy-complete factor: $2027 bit 7. The retail
     * title polls this bit before it draws. */
    TEST_ASSERT_TRUE((m.irq.active[0] & 0x80u) != 0u);
    TEST_ASSERT_EQ(1u, m.frame_index);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(PRC_MAP_SCENE_HASH, mb_display_frame_hash(&m.display));

    /* A second render of the same static scene is identical. */
    mb_machine_render_now(&m);
    TEST_ASSERT_EQ(PRC_MAP_SCENE_HASH, mb_display_frame_hash(&m.display));
    return 0;
}

/*
 * The copy gate persists the logical frame. A map render with $0A is the
 * baseline; two renders with $00 must leave the hash unchanged even after the
 * guest writes a new direct byte. Copy-only $08 then shows that byte. This is
 * the unit-level proof of the rule the BIOS boot oracle depends on: the stock
 * BIOS clears PRC_MODE at $014A and the boot screen must survive.
 */
static int test_copy_gate_persistence(void)
{
    static const uint8_t two_pixels[MB_TILE_BYTES] = {
        0x01u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    mb_bus bus;
    mb_prc prc;
    mb_display display;
    uint32_t map_hash;

    if (setup_bus(&bus, &prc) != 0) {
        return 1;
    }
    if (program_prc_map(&bus, 0x2200u) != 0) {
        return 1;
    }
    write_tile(0x2208u, two_pixels);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x0Au));

    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    map_hash = mb_display_frame_hash(&display);

    /* Gate closed: the frame is unchanged, no matter what the guest writes. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x00u));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(map_hash, mb_display_frame_hash(&display));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 2u, 0x01u));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(map_hash, mb_display_frame_hash(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 2u, 0u));

    /* Copy only: the same new direct byte now appears. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x08u));
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&display));
    TEST_ASSERT_TRUE(map_hash != mb_display_frame_hash(&display));
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_scroll_latch();
    failures += test_map_limits_table();
    failures += test_four_map_sizes();
    failures += test_map_no_wrap();
    failures += test_column_major_tile();
    failures += test_scroll_rejects_out_of_range();
    failures += test_scroll_mode_aware();
    failures += test_mode2_y_clamp();
    failures += test_mode3_maxima();
    failures += test_map_inversion();
    failures += test_sprite_mask_composite();
    failures += test_sprite_priority();
    failures += test_sprite_enable_flags();
    failures += test_sprite_corner_mask();
    failures += test_sprite_hflip();
    failures += test_sprite_vflip();
    failures += test_sprite_invert();
    failures += test_sprite_map_invert_does_not_affect_sprites();
    failures += test_sprite_clipping();
    failures += test_sprite_out_of_range_base();
    failures += test_sprite_xy_mask_and_tile_index();
    failures += test_oam_histogram();
    failures += test_map_nonzero_and_copy_writes();
    failures += test_crc32_vector();
    failures += test_map_scene_hash();
    failures += test_authored_scene();
    failures += test_copy_gate_persistence();

    if (failures != 0) {
        fprintf(stderr, "FAIL: prc suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: PRC scroll latch, register isolation, CRC32 and map scene\n");
    return 0;
}

TEST_MAIN(run_tests)
