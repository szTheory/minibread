/*
 * Direct LCD command/data path for the authored machine ($20FE/$20FF).
 *
 * Provenance: the SED1565-style command set, the page/column pointer and the
 * 96x64 clear sequence are derived from a local trace of the owner-supplied
 * stock BIOS writes and the cited controller command descriptions. The
 * implementation is original project code; no reference-emulator code or
 * table was copied.
 *
 * The device is pure: it has no host I/O and no wall-clock dependency. Every
 * page and column index is bounded. An unknown command is counted, never
 * faulted, so a future BIOS revision cannot stop the machine.
 */

#include "minibread/lcd.h"

#include <string.h>

/* Parameter commands whose next byte is data, not a new command. */
enum {
    LCD_PARAM_NONE = 0,
    LCD_PARAM_VOLUME,
    LCD_PARAM_STATIC,
    LCD_PARAM_MULTIPLEX,
    LCD_PARAM_OSC
};

void mb_lcd_init(mb_lcd *lcd)
{
    if (lcd == NULL) {
        return;
    }
    memset(lcd, 0, sizeof(*lcd));
}

void mb_lcd_reset(mb_lcd *lcd)
{
    mb_lcd_init(lcd);
}

/* Recompute the selected column from the two nibble registers. */
static void lcd_set_column(mb_lcd *lcd)
{
    uint32_t column = ((uint32_t)lcd->column_upper << 4) |
                      (uint32_t)lcd->column_lower;

    lcd->column = (uint8_t)column;
}

/* Store the byte following a parameter command and clear the wait state. */
static void lcd_apply_parameter(mb_lcd *lcd, uint8_t value)
{
    switch (lcd->pending_param) {
    case LCD_PARAM_VOLUME:
        lcd->volume = (uint8_t)(value & 0x3Fu);
        break;
    case LCD_PARAM_STATIC:
        lcd->static_mode = value;
        break;
    case LCD_PARAM_MULTIPLEX:
        lcd->multiplex = (uint8_t)(value & 0x3Fu);
        break;
    case LCD_PARAM_OSC:
        lcd->osc = value;
        break;
    default:
        break;
    }
    lcd->pending_param = LCD_PARAM_NONE;
}

/* Interpret one command byte at $20FE. */
static void lcd_command(mb_lcd *lcd, uint8_t value)
{
    if (value >= 0xB0u && value <= 0xBFu) {
        lcd->page = (uint8_t)(value & 0x0Fu);
        return;
    }
    if (value <= 0x0Fu) {
        lcd->column_lower = (uint8_t)(value & 0x0Fu);
        lcd_set_column(lcd);
        return;
    }
    if (value >= 0x10u && value <= 0x1Fu) {
        lcd->column_upper = (uint8_t)(value & 0x0Fu);
        lcd_set_column(lcd);
        return;
    }
    if (value >= 0x40u && value <= 0x7Fu) {
        lcd->start_line = (uint8_t)(value & 0x3Fu);
        return;
    }
    if (value >= 0x20u && value <= 0x27u) {
        /* Internal resistor ratio; stored only. */
        lcd->resistor_ratio = (uint8_t)(value & 0x07u);
        return;
    }
    if (value >= 0x28u && value <= 0x2Fu) {
        lcd->power = (uint8_t)(value & 0x07u);
        return;
    }
    if (value >= 0xC0u && value <= 0xCFu) {
        lcd->scan_dir = (uint8_t)((value >> 3) & 0x01u);
        return;
    }

    switch (value) {
    case 0xA0u:
    case 0xA1u:
        lcd->adc = (uint8_t)(value & 0x01u);
        return;
    case 0xA2u:
    case 0xA3u:
        lcd->bias = (uint8_t)(value & 0x01u);
        return;
    case 0xA4u:
    case 0xA5u:
        lcd->all_points = (uint8_t)(value & 0x01u);
        return;
    case 0xA6u:
    case 0xA7u:
        lcd->inverse = (uint8_t)(value & 0x01u);
        return;
    case 0xA8u:
        lcd->pending_param = LCD_PARAM_MULTIPLEX;
        return;
    case 0xA9u:
        return;
    case 0xACu:
        lcd->static_mode = 0u;
        lcd->pending_param = LCD_PARAM_STATIC;
        return;
    case 0xADu:
        lcd->static_mode = 1u;
        lcd->pending_param = LCD_PARAM_STATIC;
        return;
    case 0x81u:
        lcd->pending_param = LCD_PARAM_VOLUME;
        return;
    case 0xAEu:
        lcd->display_on = 0u;
        return;
    case 0xAFu:
        lcd->display_on = 1u;
        return;
    case 0xD5u:
    case 0xD9u:
    case 0xDAu:
    case 0xDBu:
    case 0xDCu:
    case 0xDDu:
    case 0xDEu:
    case 0xDFu:
        lcd->pending_param = LCD_PARAM_OSC;
        return;
    case 0xE0u:
    case 0xEEu:
        /* Read-modify-write start/end; the panel is write-only here. */
        return;
    case 0xE2u:
        /* Controller reset: clear the pointer and display state, keep GDRAM. */
        lcd->page = 0u;
        lcd->column = 0u;
        lcd->column_upper = 0u;
        lcd->column_lower = 0u;
        lcd->pending_param = LCD_PARAM_NONE;
        lcd->display_on = 0u;
        lcd->inverse = 0u;
        lcd->all_points = 0u;
        lcd->start_line = 0u;
        lcd->adc = 0u;
        lcd->scan_dir = 0u;
        return;
    case 0xE3u:
        /* NOP. */
        return;
    default:
        lcd->unknown_commands++;
        return;
    }
}

/* Store one data byte at the selected page/column and advance the column. */
static void lcd_data(mb_lcd *lcd, uint8_t value)
{
    uint8_t page = lcd->page;

    if (page >= MB_LCD_PAGES || lcd->column >= MB_LCD_COLUMNS) {
        lcd->out_of_range_writes++;
        return;
    }
#ifdef MB_TEST_MUTATE_LCD_PAGE
    /* Test-only opposite: map every data write one page down. */
    page = (uint8_t)((page + 1u) % MB_LCD_PAGES);
#endif
#ifdef MB_TEST_MUTATE_LCD_COLUMN
    /* Test-only opposite: map every data write one column right. */
    lcd->gdram[page][(lcd->column + 1u) % MB_LCD_COLUMNS] = value;
#else
    lcd->gdram[page][lcd->column] = value;
#endif
    if (lcd->column < MB_LCD_COLUMNS - 1u) {
        lcd->column++;
    }
}

mb_dev_result mb_lcd_read(void *ctx, uint32_t addr, uint8_t *out)
{
    mb_lcd *lcd = ctx;

    if (lcd == NULL || out == NULL) {
        return MB_DEV_PASS;
    }
    if (addr != MB_LCD_CMD_ADDR && addr != MB_LCD_DATA_ADDR) {
        return MB_DEV_PASS;
    }
    lcd->reads++;
    /* The controller status is not modelled; a non-busy zero is enough. */
    *out = 0x00u;
    return MB_DEV_HANDLED;
}

mb_dev_result mb_lcd_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_lcd *lcd = ctx;

    if (lcd == NULL) {
        return MB_DEV_PASS;
    }
    if (addr == MB_LCD_CMD_ADDR) {
        lcd->command_writes++;
        lcd->write_epoch++;
        lcd->active = true;
        if (lcd->pending_param != LCD_PARAM_NONE) {
            lcd_apply_parameter(lcd, value);
        } else {
            lcd_command(lcd, value);
        }
        return MB_DEV_HANDLED;
    }
    if (addr == MB_LCD_DATA_ADDR) {
        lcd->data_writes++;
        lcd->write_epoch++;
        lcd->active = true;
        if (lcd->pending_param != LCD_PARAM_NONE) {
            lcd_apply_parameter(lcd, value);
        } else {
            lcd_data(lcd, value);
        }
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}

void mb_lcd_to_logical(const mb_lcd *lcd, uint8_t *logical)
{
    uint32_t x;
    uint32_t y;
    size_t logical_size = (size_t)MB_DISPLAY_WIDTH *
                          (size_t)MB_DISPLAY_HEIGHT / 8u;

    if (logical == NULL) {
        return;
    }
    memset(logical, 0, logical_size);
    if (lcd == NULL || lcd->display_on == 0u) {
        return;
    }

    for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
        uint32_t source_y = (lcd->scan_dir != 0u) ?
                            (MB_DISPLAY_HEIGHT - 1u - y) : y;
        uint32_t line = (source_y + (uint32_t)lcd->start_line) %
                        MB_DISPLAY_HEIGHT;
        uint32_t page = line / 8u;
        uint32_t bit = line % 8u;

        for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
            uint32_t source_x = (lcd->adc != 0u) ?
                                (MB_LCD_PANEL_COLUMNS - 1u - x) : x;
            uint32_t column = source_x + (uint32_t)MB_LCD_COLUMN_OFFSET;
            uint8_t byte;
            uint8_t lit;

            if (page >= MB_LCD_PAGES || column >= MB_LCD_COLUMNS) {
                continue;
            }
            byte = lcd->gdram[page][column];
            lit = (uint8_t)((byte >> bit) & 0x01u);
            if (lcd->all_points != 0u) {
                lit = 1u;
            }
            if (lcd->inverse != 0u) {
                lit ^= 1u;
            }
            if (lit != 0u) {
                logical[y * (MB_DISPLAY_WIDTH / 8u) + (x / 8u)] |=
                    (uint8_t)(1u << (7u - (x % 8u)));
            }
        }
    }
}
