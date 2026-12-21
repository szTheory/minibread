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

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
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

static int run_tests(void)
{
    int failures = 0;

    failures += test_scroll_latch();
    failures += test_crc32_vector();
    failures += test_map_scene_hash();
    failures += test_authored_scene();

    if (failures != 0) {
        fprintf(stderr, "FAIL: prc suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: PRC scroll latch, register isolation, CRC32 and map scene\n");
    return 0;
}

TEST_MAIN(run_tests)
