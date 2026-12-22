#ifndef MB_EEPROM_H
#define MB_EEPROM_H

#include <stdbool.h>
#include <stdint.h>

#include "profile.h"

/*
 * Declared 24xx64-like serial EEPROM target.
 *
 * The device is a pure state machine backed by an 8 KiB array. The guest
 * bit-bangs SDA on IO_DATA bit 2 and SCL on IO_DATA bit 3 through the
 * declared IO_DIR/IO_DATA registers (0x2060/0x2061); the machine routes the
 * pin writes here. The values below are declared profile values derived from
 * the cited community and 24LC64 facts, not copied code:
 *
 *   - 32-byte page, 13-bit (8 KiB) address, masked on every transaction.
 *   - Control byte 0xA0 (write) and 0xA1 (read).
 *   - ACK is active-low: the target drives SDA low for success and releases
 *     it high for a NACK.
 *   - A read shifts out the complement of the stored byte, MSB first; the
 *     guest complements each received byte, so last_read reports the decoded
 *     stored value (for example 0xA5), never the raw wire byte (0x5A).
 *   - The erased array is filled with 0xFF, so a blank read decodes to 0xFF.
 *   - A write completes at STOP and starts the named
 *     MB_EEPROM_WRITE_BUSY_BUS_CYCLES window; while busy, a 0xA0 control byte
 *     is NACKed so the guest's bounded poll can retry. The window is advanced
 *     per instruction by advance_devices, so a poll loop inside one frame
 *     completes without waiting for a frame tick.
 *
 * Guest data layout (a decoded format, not a device behavior): six 1298-byte
 * slots after a 4-byte "GBMN" magic. Each slot is an 18-byte header followed
 * by 1280 bytes of data. The header table starts at 0x0004 with an 18-byte
 * stride; the data table starts at 0x0082 with a 1280-byte stride. Settings
 * live at 0x1FF2 and the timestamp at 0x1FF6. The core keeps a flat 8 KiB
 * array and does not enforce the layout; the constants and the two offset
 * helpers below are for tests and the local evidence tool.
 */

#define MB_EEPROM_SLOT_COUNT 6u
#define MB_EEPROM_SLOT_SIZE 1298u
#define MB_EEPROM_SLOT_HEADER_SIZE 18u
#define MB_EEPROM_SLOT_DATA_SIZE 1280u
#define MB_EEPROM_SLOT_HEADER_BASE 0x0004u
#define MB_EEPROM_SLOT_HEADER_STRIDE 18u
#define MB_EEPROM_SLOT_DATA_BASE 0x0082u
#define MB_EEPROM_SLOT_DATA_STRIDE 1280u
#define MB_EEPROM_SLOT_MAGIC "GBMN"
#define MB_EEPROM_SETTINGS_OFFSET 0x1FF2u
#define MB_EEPROM_TIMESTAMP_OFFSET 0x1FF6u

typedef enum {
    MB_I2C_IDLE = 0,
    MB_I2C_CONTROL,
    MB_I2C_ADDR_HI,
    MB_I2C_ADDR_LO,
    MB_I2C_DATA,
    MB_I2C_READ,
    MB_I2C_ACK
} mb_i2c_state;

typedef struct {
    uint8_t data[MB_EEPROM_SIZE];
    uint8_t io_dir;        /* guest-written IO_DIR register (bit 2 SDA, bit 3 SCL) */
    uint8_t io_data;       /* guest-written IO_DATA register */
    bool sda_line;         /* effective SDA level after both drivers */
    bool scl_line;         /* effective SCL level (released reads high) */
    uint8_t shift;         /* bit accumulator for the byte being received */
    uint8_t bits;          /* bits received or shifted in the current byte */
    mb_i2c_state state;
    uint16_t address;      /* 13-bit masked address pointer */
    uint8_t control;       /* last control byte received */
    bool reading;          /* a read transaction is selected */
    bool ack_drive;        /* the target is currently driving SDA */
    bool sda_out;          /* value the target drives when ack_drive is set */
    bool pending_ack;      /* an ACK/NACK decision awaits the next falling edge */
    bool ack_value;        /* true drives ACK (low), false drives NACK (high) */
    mb_i2c_state after_ack;/* state to resume once the ACK clock completes */
    bool pending_read;     /* the next falling edge starts a read byte */
    bool wrote;            /* a data byte was written in this transaction */
    uint32_t busy_cycles;  /* remaining self-timed write window in cycles */
    uint32_t writes;       /* data bytes written */
    uint32_t reads;        /* data bytes read */
    uint16_t first_write_addr; /* address of the first data byte written */
    uint16_t last_write_addr;  /* address of the most recent data byte written */
    uint16_t last_read;    /* decoded stored value of the last byte read */
    bool has_last_read;
} mb_eeprom;

/* Clear the array and runtime state to the idle bus. */
void mb_eeprom_init(mb_eeprom *e);

/* Clear the runtime state but preserve the 8 KiB array across a reset. */
void mb_eeprom_reset(mb_eeprom *e);

/*
 * Apply a guest write of the IO_DIR/IO_DATA registers. The two registers are
 * written separately, so the caller passes the new pair; the state machine
 * derives the guest-driven SDA/SCL levels and services the bit-banged edges.
 */
void mb_eeprom_io_write(mb_eeprom *e, uint8_t io_dir, uint8_t io_data);

/* Advance the self-timed write window by the supplied cycles. */
void mb_eeprom_tick(mb_eeprom *e, uint32_t cycles);

/*
 * The effective SDA level: the guest-driven value when the guest drives SDA,
 * otherwise the target-driven value (ACK low, NACK or a one bit high, or the
 * pull-up when neither side drives).
 */
bool mb_eeprom_sda(const mb_eeprom *e);

/* Declared guest slot-header offset for slot index 0..5: 0x0004 + index*18. */
uint16_t mb_eeprom_slot_header_offset(uint8_t index);

/* Declared guest slot-data offset for slot index 0..5: 0x0082 + index*1280. */
uint16_t mb_eeprom_slot_data_offset(uint8_t index);

#endif /* MB_EEPROM_H */
