#ifndef MB_LCD_H
#define MB_LCD_H

#include <stdbool.h>
#include <stdint.h>

#include "bus.h"
#include "profile.h"

/*
 * Direct LCD command/data path ($20FE command, $20FF data).
 *
 * The stock BIOS drives the panel through a SED1565-style controller before
 * the PRC copy stage is ever enabled: it writes a 96x64 clear through the
 * data port and then runs the display-initialization command sequence. This
 * device models that path as a pure core module. It owns its own GDRAM and
 * never reads a host file or prints.
 *
 * Address model: the controller has 132 columns and 8 pages; the 96-pixel
 * panel uses columns 0-95. The BIOS sets column upper 0x10 (upper nibble 0)
 * and lower 0x00 (lower nibble 0) before each page's 96 data bytes, so the
 * first data byte lands at column 0. A data write stores one byte at the
 * current page and column and advances the column, bounded to 131.
 *
 * The observed boot command set (recorded in docs/prc-provenance.md) is:
 * NOP 0xE3; page 0xB0-0xB7; column upper 0x10 and lower 0x00; electronic
 * volume 0x81 with a parameter; display all points normal 0xA4; static
 * indicator 0xAD with a parameter; end read-modify-write 0xEE; display start
 * line 0x40; LCD bias 0xA2; ADC select 0xA0; common scan 0xC0; normal display
 * 0xA6; power control 0x2F; and display on 0xAF. Parameter bytes are written
 * to the command port in the observed sequence. Unknown commands are counted,
 * never faulted, and every page/column index is bounded.
 *
 * Every value is a declared profile value derived from the local BIOS write
 * trace and the cited SED1565 command descriptions; the implementation is
 * original project code.
 */
#define MB_LCD_CMD_ADDR 0x20FEu
#define MB_LCD_DATA_ADDR 0x20FFu
#define MB_LCD_PAGES 8u
#define MB_LCD_COLUMNS 132u
#define MB_LCD_PANEL_COLUMNS 96u
#define MB_LCD_COLUMN_OFFSET 0u

typedef struct {
    uint8_t gdram[MB_LCD_PAGES][MB_LCD_COLUMNS];
    uint8_t page;          /* selected page, 0-15 as written */
    uint8_t column;        /* selected column, 0-255 as written */
    uint8_t column_upper;  /* column upper nibble */
    uint8_t column_lower;  /* column lower nibble */
    uint8_t pending_param; /* parameter command awaiting its byte */
    uint8_t display_on;
    uint8_t inverse;
    uint8_t all_points;
    uint8_t start_line;
    uint8_t adc;           /* 0 normal, 1 reverse */
    uint8_t scan_dir;      /* 0 normal, 1 reverse */
    uint8_t bias;
    uint8_t power;
    uint8_t resistor_ratio;
    uint8_t static_mode;
    uint8_t volume;
    uint8_t multiplex;
    uint8_t osc;
    bool active;           /* any command or data write since reset */
    /*
     * Monotonic count of command and data writes. The display stage compares
     * it with the last PRC copy to decide whether the direct path has newer
     * content than the last copied PRC frame.
     */
    uint32_t write_epoch;
    uint32_t command_writes;
    uint32_t data_writes;
    uint32_t unknown_commands;
    uint32_t out_of_range_writes;
    uint32_t reads;
} mb_lcd;

/* Clear the device state and GDRAM. */
void mb_lcd_init(mb_lcd *lcd);

/* Reset for a machine reset: clear the state, counters and GDRAM. */
void mb_lcd_reset(mb_lcd *lcd);

/* Bus device hooks for $20FE-$20FF; out-of-range addresses return PASS. */
mb_dev_result mb_lcd_read(void *ctx, uint32_t addr, uint8_t *out);
mb_dev_result mb_lcd_write(void *ctx, uint32_t addr, uint8_t value);

/*
 * Convert the controller GDRAM into the project's 768-byte row-major logical
 * framebuffer. logical must point to at least
 * MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT / 8 bytes. A display-off state clears
 * the framebuffer; the display start line, ADC direction, common scan
 * direction, all-points and inverse flags are applied. Every index is
 * bounded, so a malformed command sequence can never read or write outside
 * the GDRAM or the logical frame.
 */
void mb_lcd_to_logical(const mb_lcd *lcd, uint8_t *logical);

#endif /* MB_LCD_H */
