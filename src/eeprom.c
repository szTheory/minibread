#include "minibread/eeprom.h"

#include <string.h>

/*
 * Declared 24xx64-like I2C target. Provenance: the 32-byte page, 13-bit
 * address, active-low ACK, guest-complement read convention and busy window
 * are declared profile values derived from the cited community documentation
 * (logicplace.com PM dev docs, pokemon-mini.net) and the 24LC64 datasheet.
 * The implementation is original project code; no reference-emulator source
 * or table was copied.
 *
 * The target samples SDA on SCL rising edges (write path) and drives SDA
 * while SCL is low (read path). START is SDA falling while SCL is high; STOP
 * is SDA rising while SCL is high.
 */

/* Advance the address pointer within the 32-byte page, wrapping at the end. */
static uint16_t page_advance(uint16_t address)
{
    uint16_t page_mask = (uint16_t)(MB_EEPROM_PAGE - 1u);
    uint16_t page_base = (uint16_t)(address & (uint16_t)~page_mask);

    return (uint16_t)(page_base |
                      (uint16_t)((address + 1u) & page_mask));
}

/* Begin a read transaction: drive the complement of the stored MSB first. */
static void start_read_byte(mb_eeprom *e)
{
    uint8_t value = e->data[e->address & MB_EEPROM_ADDR_MASK];
    uint8_t bit = (uint8_t)((value >> 7) & 1u);

    e->state = MB_I2C_READ;
    e->ack_drive = true;
    e->sda_out = bit == 0u;   /* wire byte is the complement of the stored byte */
    e->bits = 0u;
    e->reads++;
    e->last_read = (uint16_t)value;
    e->has_last_read = true;
}

/* Decide the response to a fully received byte and queue the ACK clock. */
static void finish_write_byte(mb_eeprom *e)
{
    uint8_t byte = e->shift;

    switch (e->state) {
    case MB_I2C_CONTROL:
        e->control = byte;
        e->pending_ack = true;
        if (byte == 0xA0u) {
            if (e->busy_cycles != 0u) {
                e->ack_value = false;          /* NACK while the write cycle runs */
                e->after_ack = MB_I2C_IDLE;
            } else {
                e->ack_value = true;
                e->after_ack = MB_I2C_ADDR_HI;
            }
        } else if (byte == 0xA1u) {
            e->ack_value = true;
            e->reading = true;
            e->after_ack = MB_I2C_READ;
        } else {
            e->ack_value = false;              /* unknown control byte: NACK */
            e->after_ack = MB_I2C_IDLE;
        }
        break;
    case MB_I2C_ADDR_HI:
        /* Mask immediately so a partial address can never exceed the array. */
        e->address = (uint16_t)(((uint16_t)byte << 8) & MB_EEPROM_ADDR_MASK);
        e->pending_ack = true;
        e->ack_value = true;
        e->after_ack = MB_I2C_ADDR_LO;
        break;
    case MB_I2C_ADDR_LO:
        e->address = (uint16_t)((e->address & 0xFF00u) | (uint16_t)byte);
        e->address = (uint16_t)(e->address & MB_EEPROM_ADDR_MASK);
        e->pending_ack = true;
        e->ack_value = true;
        e->after_ack = MB_I2C_DATA;
        break;
    case MB_I2C_DATA:
        if (e->writes == 0u) {
            e->first_write_addr = (uint16_t)(e->address & MB_EEPROM_ADDR_MASK);
        }
        e->last_write_addr = (uint16_t)(e->address & MB_EEPROM_ADDR_MASK);
        e->data[e->address & MB_EEPROM_ADDR_MASK] = byte;
        e->writes++;
        e->wrote = true;
        e->address = page_advance(e->address);
        e->pending_ack = true;
        e->ack_value = true;
        e->after_ack = MB_I2C_DATA;
        break;
    default:
        break;
    }
}

static void on_start(mb_eeprom *e)
{
    e->state = MB_I2C_CONTROL;
    e->bits = 0u;
    e->shift = 0u;
    e->reading = false;
    e->ack_drive = false;
    e->pending_ack = false;
    e->pending_read = false;
    e->wrote = false;
}

static void on_stop(mb_eeprom *e)
{
    if (e->wrote) {
        /*
         * The declared self-timed window is a named profile constant, not a
         * frame: 4,096 bus cycles is short enough for the title's 36-poll
         * loop to complete inside one frame. advance_devices advances it per
         * instruction, so the poll sees it elapse within a frame.
         */
        e->busy_cycles = MB_EEPROM_WRITE_BUSY_BUS_CYCLES;
    }
    e->state = MB_I2C_IDLE;
    e->bits = 0u;
    e->shift = 0u;
    e->reading = false;
    e->ack_drive = false;
    e->pending_ack = false;
    e->pending_read = false;
    e->wrote = false;
}

/* SCL rising edge: sample SDA on the write path or sample the guest ACK. */
static void on_rising(mb_eeprom *e, bool sda)
{
    switch (e->state) {
    case MB_I2C_CONTROL:
    case MB_I2C_ADDR_HI:
    case MB_I2C_ADDR_LO:
    case MB_I2C_DATA:
        e->shift = (uint8_t)((e->shift << 1) | (sda ? 1u : 0u));
        e->bits++;
        if (e->bits == 8u) {
            finish_write_byte(e);
        }
        break;
    case MB_I2C_ACK:
        /* The target already drives ACK/NACK; the guest samples it here. */
        break;
    case MB_I2C_READ:
        if (e->bits < 8u) {
            e->bits++;
        } else if (!sda) {
            /*
             * Ninth clock ACK: advance linearly and queue the next read byte.
             * A sequential read rolls over the whole 8 KiB array; only a write
             * wraps inside the 32-byte page.
             */
            e->address =
                (uint16_t)((e->address + 1u) & MB_EEPROM_ADDR_MASK);
            e->pending_read = true;
        } else {
            /* Ninth clock NACK: the transaction ends. */
            e->state = MB_I2C_IDLE;
            e->ack_drive = false;
        }
        break;
    default:
        break;
    }
}

/* SCL falling edge: drive the ACK/NACK or the next read bit while SCL is low. */
static void on_falling(mb_eeprom *e)
{
    if (e->pending_ack) {
        e->ack_drive = true;
        e->sda_out = !e->ack_value;   /* ACK (true) drives low */
        e->pending_ack = false;
        e->state = MB_I2C_ACK;
        return;
    }
    if (e->state == MB_I2C_ACK) {
        e->ack_drive = false;
        e->bits = 0u;
        e->shift = 0u;
        if (e->after_ack == MB_I2C_READ) {
            start_read_byte(e);
        } else {
            e->state = e->after_ack;
        }
        return;
    }
    if (e->pending_read) {
        e->pending_read = false;
        start_read_byte(e);
        return;
    }
    if (e->state == MB_I2C_READ) {
        if (e->bits < 8u) {
            uint8_t value = e->data[e->address & MB_EEPROM_ADDR_MASK];
            uint8_t bit = (uint8_t)((value >> (7u - e->bits)) & 1u);

            e->ack_drive = true;
            e->sda_out = bit == 0u;
        } else {
            /* Release SDA so the guest can drive the ninth-clock ACK/NACK. */
            e->ack_drive = false;
        }
    }
}

/* Recompute the effective bus lines and service any START/STOP/clock edge. */
static void apply_lines(mb_eeprom *e)
{
    bool prev_scl = e->scl_line;
    bool prev_sda = e->sda_line;
    bool guest_drives_sda = (e->io_dir & MB_EEPROM_SDA_BIT) != 0u;
    bool guest_drives_scl = (e->io_dir & MB_EEPROM_SCL_BIT) != 0u;
    bool sda;
    bool scl;

    if (guest_drives_sda) {
        sda = (e->io_data & MB_EEPROM_SDA_BIT) != 0u;
    } else if (e->ack_drive) {
        sda = e->sda_out;
    } else {
        sda = true;   /* pull-up */
    }
    scl = guest_drives_scl
              ? (e->io_data & MB_EEPROM_SCL_BIT) != 0u
              : true; /* released SCL reads high */

    e->sda_line = sda;
    e->scl_line = scl;

    /* START and STOP are SDA transitions while SCL is high. */
    if (scl && prev_scl) {
        if (prev_sda && !sda) {
            on_start(e);
            return;
        }
        if (!prev_sda && sda) {
            on_stop(e);
            return;
        }
    }

    if (!prev_scl && scl) {
        on_rising(e, sda);
    } else if (prev_scl && !scl) {
        on_falling(e);
    }
}

void mb_eeprom_init(mb_eeprom *e)
{
    /*
     * A 24xx EEPROM erases to 0xFF. The read path drives the complement of
     * the stored byte, so a stored 0xFF appears as wire 0x00 and the guest
     * decodes it back to 0xFF. Filling with zero would make the guest see a
     * blank of 0x00 and misread the slot magic.
     */
    memset(e, 0, sizeof(*e));
    memset(e->data, 0xFF, sizeof(e->data));
    e->state = MB_I2C_IDLE;
    e->sda_line = true;
    e->scl_line = true;
}

void mb_eeprom_reset(mb_eeprom *e)
{
    uint8_t saved[MB_EEPROM_SIZE];

    memcpy(saved, e->data, sizeof(saved));
    memset(e, 0, sizeof(*e));
    memcpy(e->data, saved, sizeof(saved));
    e->state = MB_I2C_IDLE;
    e->sda_line = true;
    e->scl_line = true;
}

void mb_eeprom_io_write(mb_eeprom *e, uint8_t io_dir, uint8_t io_data)
{
    e->io_dir = io_dir;
    e->io_data = io_data;
    apply_lines(e);
}

void mb_eeprom_tick(mb_eeprom *e, uint32_t cycles)
{
    if (e->busy_cycles > cycles) {
        e->busy_cycles -= cycles;
    } else {
        e->busy_cycles = 0u;
    }
}

bool mb_eeprom_sda(const mb_eeprom *e)
{
    if ((e->io_dir & MB_EEPROM_SDA_BIT) != 0u) {
        return (e->io_data & MB_EEPROM_SDA_BIT) != 0u;
    }
    if (e->ack_drive) {
        return e->sda_out;
    }
    return true;
}

uint16_t mb_eeprom_slot_header_offset(uint8_t index)
{
    return (uint16_t)(MB_EEPROM_SLOT_HEADER_BASE +
                      (uint16_t)index * MB_EEPROM_SLOT_HEADER_STRIDE);
}

uint16_t mb_eeprom_slot_data_offset(uint8_t index)
{
    return (uint16_t)(MB_EEPROM_SLOT_DATA_BASE +
                      (uint16_t)index * MB_EEPROM_SLOT_DATA_STRIDE);
}
