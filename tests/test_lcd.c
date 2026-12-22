/*
 * Direct LCD command/data path assertions ($20FE/$20FF).
 *
 * The tests pin the SED1565-style page/column mapping the stock BIOS uses for
 * its 96x64 clear: page 0xB0-0xB7, column upper 0x10 and lower 0x00 (column
 * 16), then 96 data bytes per page. A wrong page or column mapping must fail,
 * so the same suite is run under the two test-only mutants in
 * tests/mutant_check.sh.
 *
 * The boot-window case drives two pre-handoff direct-LCD scenes through the
 * unchanged PRC renderer (copy gate clear) and the new LCD apply stage. It
 * asserts non-zero lit pixels and two distinct frame hashes, which is the
 * direct-path equivalent of the Phase 7 boot-window criterion. The authored
 * data is synthetic; no private firmware content is read.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/display.h"
#include "minibread/lcd.h"
#include "minibread/machine.h"
#include "minibread/prc.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t regs[MB_REG_SIZE];

static void setup(mb_bus *bus, mb_prc *prc, mb_lcd *lcd)
{
    mb_device dev;

    memset(regs, 0, sizeof(regs));
    mb_bus_init(bus);
    (void)mb_bus_map(bus, MB_REG_BASE, MB_REG_SIZE, regs, true);

    mb_prc_init(prc, regs);
    dev.base = MB_PRC_BASE;
    dev.size = MB_PRC_REG_SIZE;
    dev.read = mb_prc_read;
    dev.write = mb_prc_write;
    dev.ctx = prc;
    (void)mb_bus_add_device(bus, &dev);

    mb_lcd_init(lcd);
    dev.base = MB_LCD_CMD_ADDR;
    dev.size = 2u;
    dev.read = mb_lcd_read;
    dev.write = mb_lcd_write;
    dev.ctx = lcd;
    (void)mb_bus_add_device(bus, &dev);
}

static mb_bus_result cmd(mb_bus *bus, uint8_t value)
{
    return mb_bus_write8(bus, MB_LCD_CMD_ADDR, value);
}

static mb_bus_result data(mb_bus *bus, uint8_t value)
{
    return mb_bus_write8(bus, MB_LCD_DATA_ADDR, value);
}

/* Select page and column 0 (the stock BIOS's first data column). */
static void select_page_column(mb_bus *bus, uint8_t page)
{
    (void)cmd(bus, (uint8_t)(0xB0u | (page & 0x0Fu)));
    (void)cmd(bus, 0x10u); /* column upper nibble 0 */
    (void)cmd(bus, 0x00u); /* column lower nibble 0 */
}

static int test_command_data_mapping(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;

    setup(&bus, &prc, &lcd);

    select_page_column(&bus, 0u);
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0x02u));
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0x80u));
    TEST_ASSERT_EQ(0x01u, lcd.gdram[0][0]);
    TEST_ASSERT_EQ(0x02u, lcd.gdram[0][1]);
    TEST_ASSERT_EQ(0x80u, lcd.gdram[0][2]);

    /* The same column on page 1 is a different byte. */
    select_page_column(&bus, 1u);
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0x04u));
    TEST_ASSERT_EQ(0x04u, lcd.gdram[1][0]);
    TEST_ASSERT_TRUE(lcd.gdram[0][0] != 0x04u);

    /* Column 0 is where the first data byte lands; column 15 is untouched. */
    TEST_ASSERT_EQ(0x00u, lcd.gdram[0][15]);
    TEST_ASSERT_EQ(4u, lcd.data_writes);
    TEST_ASSERT_EQ(6u, lcd.command_writes);
    TEST_ASSERT_EQ(0u, lcd.unknown_commands);
    return 0;
}

static int test_parameter_and_unknown(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;

    setup(&bus, &prc, &lcd);

    /* 0x81 and 0xAD take the following command-port byte as a parameter. */
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x81u));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x1Fu));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xADu));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x02u));
    TEST_ASSERT_EQ(0x1Fu, lcd.volume);
    TEST_ASSERT_EQ(0x02u, lcd.static_mode);
    TEST_ASSERT_EQ(0u, lcd.unknown_commands);
    TEST_ASSERT_EQ(0u, lcd.data_writes);

    /* An unknown command is counted, never faulted. */
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x3Fu));
    TEST_ASSERT_EQ(1u, lcd.unknown_commands);
    return 0;
}

static int test_bounds(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;

    setup(&bus, &prc, &lcd);

    /* Page 15 is outside the eight-page GDRAM. */
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xBFu));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x10u));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x00u));
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0xFFu));
    TEST_ASSERT_EQ(1u, lcd.out_of_range_writes);

    /* Column 143 is outside the 132-column address space. */
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xB0u));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x18u));
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0x0Fu));
    TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, 0xFFu));
    TEST_ASSERT_EQ(2u, lcd.out_of_range_writes);

    /* No out-of-range write reached the GDRAM. */
    TEST_ASSERT_EQ(0u, lcd.gdram[0][0]);
    return 0;
}

static int test_display_off_blank(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;
    mb_display display;
    unsigned i;

    setup(&bus, &prc, &lcd);
    mb_display_init(&display);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x00u));

    select_page_column(&bus, 0u);
    for (i = 0u; i < 96u; i++) {
        TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, i < 8u ? 0x0Fu : 0x00u));
    }
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xAEu)); /* display off */

    mb_display_render(&display, &bus, &prc);
    mb_display_apply_lcd(&display, &prc, &lcd);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&display));

    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xAFu)); /* display on */
    mb_display_render(&display, &bus, &prc);
    mb_display_apply_lcd(&display, &prc, &lcd);
    TEST_ASSERT_EQ(32u, mb_display_lit_pixels(&display));
    return 0;
}

/*
 * Boot-window case: two pre-handoff direct-LCD scenes, both with the PRC copy
 * gate clear, must produce non-zero lit pixels and two distinct hashes.
 */
static int test_boot_window_distinct(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;
    mb_display display;
    uint32_t first_hash;
    uint32_t second_hash;
    unsigned i;

    setup(&bus, &prc, &lcd);
    mb_display_init(&display);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&bus, MB_PRC_MODE_ADDR, 0x00u));

    select_page_column(&bus, 0u);
    for (i = 0u; i < 96u; i++) {
        TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, i < 8u ? 0x0Fu : 0x00u));
    }
    TEST_ASSERT_EQ(MB_BUS_OK, cmd(&bus, 0xAFu));
    mb_display_render(&display, &bus, &prc);
    mb_display_apply_lcd(&display, &prc, &lcd);
    TEST_ASSERT_EQ(32u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1u, mb_display_pixel(&display, 0u, 0u));
    TEST_ASSERT_EQ(1u, mb_display_pixel(&display, 7u, 3u));
    TEST_ASSERT_EQ(0u, mb_display_pixel(&display, 8u, 0u));
    TEST_ASSERT_EQ(0u, mb_display_pixel(&display, 0u, 4u));
    first_hash = mb_display_frame_hash(&display);

    select_page_column(&bus, 0u);
    for (i = 0u; i < 96u; i++) {
        TEST_ASSERT_EQ(MB_BUS_OK, data(&bus, i < 8u ? 0xF0u : 0x00u));
    }
    mb_display_render(&display, &bus, &prc);
    mb_display_apply_lcd(&display, &prc, &lcd);
    TEST_ASSERT_EQ(32u, mb_display_lit_pixels(&display));
    TEST_ASSERT_EQ(1u, mb_display_pixel(&display, 0u, 4u));
    TEST_ASSERT_EQ(0u, mb_display_pixel(&display, 0u, 0u));
    second_hash = mb_display_frame_hash(&display);

    TEST_ASSERT_TRUE(first_hash != second_hash);
    TEST_ASSERT_TRUE(mb_display_lit_pixels(&display) > 0u);
    return 0;
}

static int test_device_read(void)
{
    mb_bus bus;
    mb_prc prc;
    mb_lcd lcd;
    uint8_t value = 0xFFu;

    setup(&bus, &prc, &lcd);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_LCD_CMD_ADDR, &value));
    TEST_ASSERT_EQ(0x00u, value);
    TEST_ASSERT_EQ(1u, lcd.reads);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_LCD_DATA_ADDR, &value));
    TEST_ASSERT_EQ(2u, lcd.reads);
    return 0;
}

static int run_tests(void)
{
    if (test_command_data_mapping() != 0) {
        return 1;
    }
    if (test_parameter_and_unknown() != 0) {
        return 1;
    }
    if (test_bounds() != 0) {
        return 1;
    }
    if (test_display_off_blank() != 0) {
        return 1;
    }
    if (test_boot_window_distinct() != 0) {
        return 1;
    }
    if (test_device_read() != 0) {
        return 1;
    }
    printf("PASS: direct LCD command/data mapping and boot window\n");
    return 0;
}

TEST_MAIN(run_tests)
