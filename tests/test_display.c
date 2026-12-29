/*
 * Display, frame-limit, budget-precedence and RTC assertions.
 *
 * The direct-write scene writes 0x01 to the hardware frame buffer bytes for
 * (0,0) and (1,0). The declared layout puts byte (y/8)*96 + x at 0x1000 with
 * bit (y%8) the pixel at row y, so the two writes must light exactly the two
 * top-left pixels of the 96x64 logical framebuffer.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/display.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart[MB_CART_SIZE];

static int test_direct_copy(void)
{
    uint8_t ram[MB_RAM_SIZE];
    uint8_t regs[MB_REG_SIZE];
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    memset(ram, 0, sizeof(ram));
    memset(regs, 0, sizeof(regs));
    mb_bus_init(&bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_RAM_BASE, MB_RAM_SIZE, ram, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_REG_BASE, MB_REG_SIZE, regs, true));

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 1u, 0x01u));

    /* Copy-only: the LCD/copy gate must be open or nothing copies. */
    regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = MB_PRC_MODE_LCD_ENABLE;
    mb_prc_init(&prc, regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, MB_DISPLAY_WIDTH, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, MB_DISPLAY_HEIGHT));
    TEST_ASSERT_EQ(1u, display.frames_rendered);
    return 0;
}

/*
 * Build a machine whose reset vector is 0x2102 and whose cartridge writes
 * 0x01 to 0x1000 and 0x1001, then self-loops. This is the same byte sequence
 * the authored play_scene fixture will carry.
 */
static int build_scene(mb_machine *m)
{
    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));

    /* Reset vector 0x2102, little-endian. */
    bios[0] = 0x02u;
    bios[1] = 0x21u;

    /* 0x2102: LD NB,#0; JRL 0x21D0. */
    cart[0x02] = 0xCEu;
    cart[0x03] = 0xC4u;
    cart[0x04] = 0x00u;
    cart[0x05] = 0xF3u;
    cart[0x06] = 0xC9u;
    cart[0x07] = 0x00u;

    /* 0x21D0: LD BR,#0x10; LD A,#1; LD [BR:0],A; repeat at +1; self-loop. */
    cart[0xD0] = 0xB4u;
    cart[0xD1] = 0x10u;
    cart[0xD2] = 0xB0u;
    cart[0xD3] = 0x01u;
    cart[0xD4] = 0x78u;
    cart[0xD5] = 0x00u;
    cart[0xD6] = 0xB0u;
    cart[0xD7] = 0x01u;
    cart[0xD8] = 0x78u;
    cart[0xD9] = 0x01u;
    cart[0xDA] = 0xF1u;
    cart[0xDB] = 0xFFu;

    if (!mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart, MB_CART_SIZE)) {
        return 1;
    }
    mb_machine_reset(m);
    /*
     * The copy gate must be open for the direct-write scene to reach the
     * logical framebuffer. Copy-only is the smallest mode that does so.
     */
    m->regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = MB_PRC_MODE_LCD_ENABLE;
    return 0;
}

static int test_frame_limit(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /* Reset clears the run-boundary fields, so arm them afterwards. */
    m.frames_limited = true;
    m.frame_limit = 1u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m.fault.reason);
    TEST_ASSERT_EQ(1u, m.frame_index);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    return 0;
}

/*
 * A caller that sets only the public frame fields gets the declared frame
 * boundary: mb_machine_run arms next_frame_cycle instead of ticking a frame
 * after every instruction (WR-02).
 */
static int test_frame_limit_arms_itself(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    m.frames_limited = true;
    m.frame_limit = 1u;
    /* next_frame_cycle stays zero, exactly as mb_machine_reset leaves it. */

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1u, m.frame_index);
    /*
     * One declared frame is one bus-cycle unit, not half or twice it. The run
     * must stop after at least MB_BUS_CYCLES_PER_FRAME and before two frames'
     * worth, so a future half-rate regression is caught at the unit level.
     */
    TEST_ASSERT_TRUE(m.cpu.cycles >= (uint64_t)MB_BUS_CYCLES_PER_FRAME);
    TEST_ASSERT_TRUE(m.cpu.cycles < 2u * (uint64_t)MB_BUS_CYCLES_PER_FRAME);
    TEST_ASSERT_EQ(1u, m.display.frames_rendered);
    return 0;
}

static int test_two_frames(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    m.frames_limited = true;
    m.frame_limit = 2u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(2u, m.frame_index);
    TEST_ASSERT_EQ(2u, m.display.frames_rendered);

    /* The guest does not change the scene, so the second frame matches. */
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    return 0;
}

static int test_budget_precedence(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /*
     * The budget (1000 cycles) expires long before the first declared frame
     * (27778 bus cycles), so the cycle budget must win and no frame is
     * rendered.
     */
    m.budget = 1000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, reason);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    TEST_ASSERT_EQ(0u, m.frame_index);
    TEST_ASSERT_EQ(0u, m.display.frames_rendered);
    return 0;
}

static int test_rtc_injection(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (build_scene(&m) != 0) {
        return 1;
    }

    /*
     * 80 declared frames exceed one declared second (72 frames), so the RTC
     * advances once from CPU cycles alone. No host clock is involved.
     */
    m.budget = 5000000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(80u, m.frame_index);
    /* The embedded RTC counter is the one authority (no duplicate field). */
    TEST_ASSERT_EQ(1u, m.rtc.seconds);

    /* An injected start survives reset and advances once more from cycles. */
    mb_machine_set_rtc(&m, 100u);
    mb_machine_reset(&m);
    TEST_ASSERT_EQ(100u, m.rtc.seconds);

    m.budget = 5000000u;
    m.frames_limited = true;
    m.frame_limit = 80u;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(101u, m.rtc.seconds);
    return 0;
}

/*
 * Tile-path fixtures: 4096 bytes of RAM, a 256-byte register window and a
 * 512-byte read-only cartridge image mapped at 0x2100. The tile graphics at
 * PRC_MAP = 0x2200 live in the cartridge image, which is how the authored
 * play_scene carries them.
 */
static uint8_t tile_ram[MB_RAM_SIZE];
static uint8_t tile_regs[MB_REG_SIZE];
static uint8_t tile_rom[512];

static int setup_tile_bus(mb_bus *bus)
{
    memset(tile_ram, 0, sizeof(tile_ram));
    memset(tile_regs, 0, sizeof(tile_regs));
    memset(tile_rom, 0, sizeof(tile_rom));
    mb_bus_init(bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_RAM_BASE, MB_RAM_SIZE, tile_ram, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_REG_BASE, MB_REG_SIZE, tile_regs, true));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(bus, MB_CART_BASE, (uint32_t)sizeof(tile_rom),
                              tile_rom, false));
    return 0;
}

/* Program PRC_MODE = 0x0A (LCD | map enable) and PRC_MAP = 0x2200. */
static void program_tile_mode(uint32_t prc_map)
{
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = 0x0Au;
    tile_regs[MB_PRC_MAP_ADDR - MB_REG_BASE] = (uint8_t)(prc_map & 0xFFu);
    tile_regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 1u] =
        (uint8_t)((prc_map >> 8) & 0xFFu);
    tile_regs[MB_PRC_MAP_ADDR - MB_REG_BASE + 2u] =
        (uint8_t)((prc_map >> 16) & 0xFFu);
}

/*
 * Fill one 64-byte sprite group at the cartridge base with a uniform mask and
 * data byte. The group holds mask/data top-left, mask/data bottom-left, then
 * the same for the right half.
 */
static void fill_display_sprite_group(uint8_t mask, uint8_t data)
{
    static const uint32_t mask_slots[4] = { 0u, 8u, 32u, 40u };
    static const uint32_t data_slots[4] = { 16u, 24u, 48u, 56u };
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < MB_SPRITE_TILE_BYTES; i++) {
        tile_rom[i] = 0u;
    }
    for (i = 0u; i < 4u; i++) {
        for (j = 0u; j < 8u; j++) {
            tile_rom[mask_slots[i] + j] = mask;
            tile_rom[data_slots[i] + j] = data;
        }
    }
}

/* Set one sprite-local pixel's mask and data bit in the base sprite group. */
static void set_display_sprite_pixel(uint32_t col, uint32_t row, uint8_t mask,
                                     uint8_t data)
{
    uint32_t slot = ((col >= 8u) ? 4u : 0u) + ((row >= 8u) ? 1u : 0u);
    uint32_t mask_off = slot * 8u + (col % 8u);
    uint32_t data_off = mask_off + 16u;
    uint32_t bit = row % 8u;

    if (mask != 0u) {
        tile_rom[mask_off] |= (uint8_t)(1u << bit);
    } else {
        tile_rom[mask_off] &= (uint8_t)~(1u << bit);
    }
    if (data != 0u) {
        tile_rom[data_off] |= (uint8_t)(1u << bit);
    } else {
        tile_rom[data_off] &= (uint8_t)~(1u << bit);
    }
}

/* Write one OAM entry through the bus at the RAM OAM base. */
static int write_display_oam(mb_bus *bus, uint32_t index, uint8_t x, uint8_t y,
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
 * A map entry selecting tile 1 and tile 1 carrying 01 01 .. must light exactly
 * (0,0) and (1,0): byte x holds column x, LSB is the top pixel. Every other
 * map entry stays zero and selects the blank tile 0 at 0x2200.
 */
static int test_tile_render(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    program_tile_mode(0x2200u);

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x01u));
    tile_rom[0x2208 - MB_CART_BASE + 0u] = 0x01u;
    tile_rom[0x2208 - MB_CART_BASE + 1u] = 0x01u;

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1u, display.frames_rendered);
    return 0;
}

/*
 * Changing the map entry to tile 2, whose two column bytes are 0x03, must
 * light the 2x2 block at (0,0)..(1,1): bits 0 and 1 of each column byte.
 */
static int test_tile_map_entry(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    program_tile_mode(0x2200u);

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x02u));
    tile_rom[0x2210 - MB_CART_BASE + 0u] = 0x03u;
    tile_rom[0x2210 - MB_CART_BASE + 1u] = 0x03u;

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 1u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * Copy-only mode (bit 3 set, map bit clear): the map stage must not run and
 * the direct frame-buffer write at 0x1002 must show. Bit 3 must stay set or
 * the copy gate closes and nothing reaches the logical framebuffer.
 */
static int test_mode_off_direct_copy(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = 0x08u;

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 2u, 0x01u));

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 2u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * With PRC_MODE bit 3 clear, nothing renders and nothing copies: the logical
 * frame keeps its previous content byte-for-byte even when the guest writes a
 * different direct byte. This is the copy-gate persistence negative, the same
 * behaviour probe scene S0 proves end to end (S0 is blank while S1 shows the
 * direct marker).
 */
static int test_no_copy_persists(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;
    uint8_t first[sizeof(display.logical)];

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = 0x08u;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x01u));

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    memcpy(first, display.logical, sizeof(first));

    /* Close the gate, then write a different direct byte and render again. */
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = 0x00u;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 1u, 0x01u));
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_MEM_EQ(first, display.logical, sizeof(first));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 1u, 0u));
    TEST_ASSERT_EQ(2u, display.frames_rendered);
    return 0;
}

/*
 * Map off with the sprite bit set: the sprite stage composites over the
 * guest's direct frame-buffer writes, which is DISP-03's "direct guest GDDRAM
 * writes remain visible". The guest byte lights (0,0) and (0,1); the sprite is
 * transparent at (0,0) and opaque-and-clear at (0,1). The transparent pixel
 * keeps the direct bit and the opaque pixel clears it.
 *
 * Probe scenes S0/S1 cover the copy gate in both directions; this case covers
 * the same pass-through stage order at the unit level.
 */
static int test_map_off_sprites_on_passthrough(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] =
        (uint8_t)(MB_PRC_MODE_LCD_ENABLE | MB_PRC_MODE_SPRITES);
    /* Sprite groups live at the cartridge base 0x2100. */
    tile_regs[MB_PRC_SPR_ADDR - MB_REG_BASE] = 0x00u;
    tile_regs[MB_PRC_SPR_ADDR - MB_REG_BASE + 1u] = 0x21u;
    tile_regs[MB_PRC_SPR_ADDR - MB_REG_BASE + 2u] = 0x00u;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE, 0x03u));

    fill_display_sprite_group(0x00u, 0x00u);
    set_display_sprite_pixel(0u, 0u, 1u, 0u);
    if (write_display_oam(&bus, 0u, 16u, 16u, 0u,
                          MB_SPRITE_FLAG_ENABLE) != 0) {
        return 1;
    }

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    /* (0,0) survives through the transparent mask bit; (0,1) is cleared. */
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 1u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * The copy maps the $300-byte hardware buffer into the logical frame with
 * byte (y/8)*96 + x and bit y%8. Four bytes in four pages must light exactly
 * the four guest-chosen coordinates and no neighbour.
 */
static int test_copy_maps_pages_and_bits(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    tile_regs[MB_PRC_MODE_ADDR - MB_REG_BASE] = MB_PRC_MODE_LCD_ENABLE;

    /* (3,2): page 0, column 3, bit 2. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 3u, 0x04u));
    /* (10,9): page 1, column 10, bit 1. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 96u + 10u,
                                 0x02u));
    /* (0,8): page 1, column 0, bit 0. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 96u, 0x01u));
    /* (95,63): page 7, column 95, bit 7. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 7u * 96u + 95u,
                                 0x80u));

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 3u, 2u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 10u, 9u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 0u, 8u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&display, 95u, 63u));
    /* A wrong page or bit would light one of these neighbours. */
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 2u, 2u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 3u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 10u, 8u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 0u, 9u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 94u, 63u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&display, 95u, 62u));
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * The rendered hardware buffer is written back through the bus, so a guest
 * read after a render sees the rendered byte. A stale guest byte in the same
 * page is replaced by the map's full overwrite.
 */
static int test_render_writes_back_to_guest_buffer(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;
    uint8_t value = 0xFFu;

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    program_tile_mode(0x2200u);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x01u));
    tile_rom[0x2208 - MB_CART_BASE + 0u] = 0x01u;
    tile_rom[0x2208 - MB_CART_BASE + 1u] = 0x01u;
    /* A stale guest byte outside the lit map pixels must not survive. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&bus, MB_FRAMEBUFFER_BASE + 2u, 0xFFu));

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&bus, MB_FRAMEBUFFER_BASE, &value));
    TEST_ASSERT_EQ(0x01u, value);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_FRAMEBUFFER_BASE + 1u, &value));
    TEST_ASSERT_EQ(0x01u, value);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_FRAMEBUFFER_BASE + 2u, &value));
    TEST_ASSERT_EQ(0x00u, value);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_FRAMEBUFFER_BASE + 96u, &value));
    TEST_ASSERT_EQ(0x00u, value);
    return 0;
}

/*
 * A PRC_MAP pointing outside mapped memory must leave the logical buffer
 * clear and must not write outside the declared frame buffer. The map and the
 * general-purpose RAM above 0x12FF, and the whole register window, must be
 * untouched.
 */
static int test_out_of_range_tile_address(void)
{
    mb_bus bus;
    mb_display display;
    mb_prc prc;
    uint8_t ram_before[MB_RAM_SIZE];
    uint8_t regs_before[MB_REG_SIZE];

    if (setup_tile_bus(&bus) != 0) {
        return 1;
    }
    program_tile_mode(0x5000u);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_TILEMAP_BASE, 0x02u));

    memcpy(ram_before, tile_ram, sizeof(ram_before));
    memcpy(regs_before, tile_regs, sizeof(regs_before));

    mb_prc_init(&prc, tile_regs);
    mb_display_init(&display);
    mb_display_render(&display, &bus, &prc);

    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));
    TEST_ASSERT_MEM_EQ(ram_before + 0x300u, tile_ram + 0x300u,
                       sizeof(tile_ram) - 0x300u);
    TEST_ASSERT_MEM_EQ(regs_before, tile_regs, sizeof(regs_before));
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_direct_copy();
    failures += test_frame_limit();
    failures += test_frame_limit_arms_itself();
    failures += test_two_frames();
    failures += test_budget_precedence();
    failures += test_rtc_injection();
    failures += test_tile_render();
    failures += test_tile_map_entry();
    failures += test_mode_off_direct_copy();
    failures += test_no_copy_persists();
    failures += test_map_off_sprites_on_passthrough();
    failures += test_copy_maps_pages_and_bits();
    failures += test_render_writes_back_to_guest_buffer();
    failures += test_out_of_range_tile_address();

    if (failures != 0) {
        fprintf(stderr, "FAIL: display suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: direct frame copy, tile map, mode-off fallback, copy gate, "
           "stage order, write-back, frame limit, budget precedence and RTC\n");
    return 0;
}

TEST_MAIN(run_tests)
