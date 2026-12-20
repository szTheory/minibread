/*
 * Serial EEPROM transaction, page wrap, busy/NACK and address-mask checks.
 *
 * Device-level cases run against a local mb_eeprom through a small bit-bang
 * driver. The mapped-register case builds one machine because it must prove
 * the guest samples the target-driven SDA line through the 0x2061 register
 * and the bus, not through any host-only call.
 *
 * The driver follows the documented transaction: START is SDA falling while
 * SCL is high, STOP is SDA rising while SCL is high, data is sampled on the
 * SCL rising edge, and ACK is active-low.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/eeprom.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

/* ---- Direct bit-bang driver on a local mb_eeprom ---- */

static void drv_sda(mb_eeprom *e, bool high)
{
    uint8_t dir = (uint8_t)(e->io_dir | MB_EEPROM_SDA_BIT);
    uint8_t data = high
                       ? (uint8_t)(e->io_data | MB_EEPROM_SDA_BIT)
                       : (uint8_t)(e->io_data & (uint8_t)~MB_EEPROM_SDA_BIT);

    mb_eeprom_io_write(e, dir, data);
}

static void drv_sda_release(mb_eeprom *e)
{
    mb_eeprom_io_write(
        e, (uint8_t)(e->io_dir & (uint8_t)~MB_EEPROM_SDA_BIT), e->io_data);
}

static void drv_scl(mb_eeprom *e, bool high)
{
    uint8_t dir = (uint8_t)(e->io_dir | MB_EEPROM_SCL_BIT);
    uint8_t data = high
                       ? (uint8_t)(e->io_data | MB_EEPROM_SCL_BIT)
                       : (uint8_t)(e->io_data & (uint8_t)~MB_EEPROM_SCL_BIT);

    mb_eeprom_io_write(e, dir, data);
}

static void drv_start(mb_eeprom *e)
{
    drv_scl(e, true);
    drv_sda_release(e);
    drv_sda(e, false); /* SDA falls while SCL high */
}

static void drv_stop(mb_eeprom *e)
{
    drv_scl(e, false);
    drv_sda(e, false);
    drv_scl(e, true);
    drv_sda(e, true); /* SDA rises while SCL high */
}

static bool drv_write_byte(mb_eeprom *e, uint8_t byte)
{
    int i;
    bool ack;

    for (i = 7; i >= 0; i--) {
        drv_scl(e, false);
        drv_sda(e, ((byte >> i) & 1u) != 0u);
        drv_scl(e, true);
    }
    drv_scl(e, false); /* falling: the target drives ACK/NACK */
    drv_sda_release(e);
    drv_scl(e, true);
    ack = !mb_eeprom_sda(e);
    drv_scl(e, false);
    return ack;
}

static uint8_t drv_read_byte(mb_eeprom *e, bool ack)
{
    uint8_t value = 0u;
    int i;

    for (i = 0; i < 8; i++) {
        drv_sda_release(e);
        drv_scl(e, true);
        value = (uint8_t)((value << 1) | (mb_eeprom_sda(e) ? 1u : 0u));
        drv_scl(e, false);
    }
    drv_sda(e, ack ? false : true);
    drv_scl(e, true);
    drv_scl(e, false);
    drv_sda_release(e);
    return value;
}

/* Write one byte to address addr, then STOP (leaving the device busy). */
static void drv_write_at(mb_eeprom *e, uint16_t addr, uint8_t value)
{
    drv_start(e);
    (void)drv_write_byte(e, 0xA0u);
    (void)drv_write_byte(e, (uint8_t)(addr >> 8));
    (void)drv_write_byte(e, (uint8_t)(addr & 0xFFu));
    (void)drv_write_byte(e, value);
    drv_stop(e);
}

/* Select addr with a 0xA0 frame, repeated START, then read one byte. */
static uint8_t drv_read_at(mb_eeprom *e, uint16_t addr)
{
    drv_start(e);
    (void)drv_write_byte(e, 0xA0u);
    (void)drv_write_byte(e, (uint8_t)(addr >> 8));
    (void)drv_write_byte(e, (uint8_t)(addr & 0xFFu));
    drv_start(e);
    (void)drv_write_byte(e, 0xA1u);
    return drv_read_byte(e, false);
}

static int test_write_read(void)
{
    mb_eeprom e;
    uint8_t raw;

    mb_eeprom_init(&e);
    drv_write_at(&e, 0x0000u, 0xA5u);

    TEST_ASSERT_EQ(0xA5u, e.data[0x0000u]);
    TEST_ASSERT_EQ(1u, e.writes);

    mb_eeprom_tick(&e, MB_BUS_CYCLES_PER_FRAME);
    raw = drv_read_at(&e, 0x0000u);
    drv_stop(&e);

    TEST_ASSERT_EQ(0x5Au, raw);              /* raw wire byte is the complement */
    TEST_ASSERT_EQ(0xA5u, (uint8_t)(~raw));  /* guest complements to the data */
    TEST_ASSERT_EQ(1u, e.reads);
    TEST_ASSERT_EQ(0xA5u, e.last_read);      /* decoded value, not the wire byte */
    TEST_ASSERT_TRUE(e.has_last_read);
    return 0;
}

static int test_page_wrap(void)
{
    mb_eeprom e;
    uint16_t i;

    mb_eeprom_init(&e);
    drv_start(&e);
    (void)drv_write_byte(&e, 0xA0u);
    (void)drv_write_byte(&e, 0x00u);
    (void)drv_write_byte(&e, 0x1Fu);
    for (i = 0u; i < 33u; i++) {
        (void)drv_write_byte(&e, (uint8_t)i);
    }
    drv_stop(&e);

    /*
     * Byte 0 landed at 0x1F; the next 32 wrapped 0x00-0x1F, so 0x1F is
     * overwritten by byte 32 while 0x20 is never touched.
     */
    TEST_ASSERT_EQ(32u, e.data[0x1Fu]);
    TEST_ASSERT_EQ(1u, e.data[0x00u]);
    TEST_ASSERT_EQ(0u, e.data[0x20u]);
    return 0;
}

static int test_busy_nack(void)
{
    mb_eeprom e;

    mb_eeprom_init(&e);
    drv_write_at(&e, 0x0000u, 0x11u);
    TEST_ASSERT_TRUE(e.busy_cycles != 0u);

    /* A repeated 0xA0 is NACKed until the declared write window elapses. */
    drv_start(&e);
    TEST_ASSERT_TRUE(!drv_write_byte(&e, 0xA0u));
    drv_stop(&e);

    mb_eeprom_tick(&e, MB_BUS_CYCLES_PER_FRAME);
    TEST_ASSERT_EQ(0u, e.busy_cycles);

    drv_start(&e);
    TEST_ASSERT_TRUE(drv_write_byte(&e, 0xA0u));
    drv_stop(&e);
    return 0;
}

static int test_address_mask(void)
{
    mb_eeprom e;
    uint8_t raw;

    mb_eeprom_init(&e);

    /* High address bits are masked to the declared 13-bit window. */
    drv_write_at(&e, 0xFFFFu, 0x42u);
    TEST_ASSERT_EQ(0x42u, e.data[0x1FFFu]);
    TEST_ASSERT_EQ(1u, e.writes);

    /* A masked in-range address round-trips through the same window. */
    mb_eeprom_tick(&e, MB_BUS_CYCLES_PER_FRAME);
    raw = drv_read_at(&e, 0xFFFFu);
    drv_stop(&e);
    TEST_ASSERT_EQ(0x42u, (uint8_t)(~raw)); /* guest complements the wire byte */
    TEST_ASSERT_EQ(0x42u, e.last_read);
    return 0;
}

/*
 * A repeated START between the address-high and address-low bytes must not
 * leave an out-of-range read pointer. The high byte is masked as soon as it
 * is received, so the following 0xA1 read indexes a defined in-array cell
 * instead of running past the 8 KiB array.
 */
static int test_partial_address_no_overflow(void)
{
    mb_eeprom e;
    uint8_t raw;

    mb_eeprom_init(&e);
    e.data[0x1F00u] = 0x5Au;   /* where a masked 0xFF high byte points */

    drv_start(&e);
    (void)drv_write_byte(&e, 0xA0u);
    (void)drv_write_byte(&e, 0xFFu);   /* address high only */
    drv_start(&e);                     /* repeated START, no address low */
    (void)drv_write_byte(&e, 0xA1u);
    raw = drv_read_byte(&e, false);
    drv_stop(&e);

    TEST_ASSERT_TRUE(e.address <= MB_EEPROM_ADDR_MASK);
    TEST_ASSERT_EQ(0x5Au, e.last_read);
    TEST_ASSERT_EQ(0x5Au, (uint8_t)(~raw));
    return 0;
}

/*
 * A sequential read advances through the whole 8 KiB array and rolls over at
 * the top; it does not wrap inside the 32-byte write page.
 */
static int test_sequential_read_rollover(void)
{
    mb_eeprom e;
    uint16_t i;
    uint8_t value = 0u;

    mb_eeprom_init(&e);
    for (i = 0u; i < 0x21u; i++) {
        e.data[i] = (uint8_t)i;
    }

    drv_start(&e);
    (void)drv_write_byte(&e, 0xA0u);
    (void)drv_write_byte(&e, 0x00u);
    (void)drv_write_byte(&e, 0x00u);
    drv_start(&e);
    (void)drv_write_byte(&e, 0xA1u);
    for (i = 0u; i < 33u; i++) {
        value = drv_read_byte(&e, i < 32u);
    }
    drv_stop(&e);

    /* Offset 32 must decode data[0x20], not wrap back to data[0]. */
    TEST_ASSERT_EQ(0x20u, e.last_read);
    TEST_ASSERT_EQ(0x20u, (uint8_t)(~value));
    return 0;
}

static int test_no_overflow(void)
{
    mb_eeprom e;
    uint16_t i;

    mb_eeprom_init(&e);

    /*
     * Start at the last in-array address and write 40 bytes across the page
     * boundary. Every access stays within data[0..8191]: the pointer wraps
     * inside the page, so 0x1F (the last byte) and the low offsets are each
     * written twice while the offsets above them are written once.
     */
    drv_start(&e);
    (void)drv_write_byte(&e, 0xA0u);
    (void)drv_write_byte(&e, (uint8_t)((MB_EEPROM_SIZE - 1u) >> 8));
    (void)drv_write_byte(&e, (uint8_t)((MB_EEPROM_SIZE - 1u) & 0xFFu));
    for (i = 0u; i < 40u; i++) {
        (void)drv_write_byte(&e, (uint8_t)(i + 1u));
    }
    drv_stop(&e);

    TEST_ASSERT_EQ(40u, e.writes);
    TEST_ASSERT_EQ(33u, e.data[MB_EEPROM_SIZE - 1u]);   /* bytes 1 and 33 */
    TEST_ASSERT_EQ(34u, e.data[MB_EEPROM_SIZE - 32u]);  /* byte 34 wraps here */
    TEST_ASSERT_EQ(9u, e.data[MB_EEPROM_SIZE - 25u]);   /* byte 9, offset 7 */
    return 0;
}

/* ---- Mapped-register path through one machine and the bus ---- */

static void bus_sda(mb_machine *m, bool high)
{
    uint8_t dir = (uint8_t)(m->eeprom.io_dir | MB_EEPROM_SDA_BIT);
    uint8_t data = high
                       ? (uint8_t)(m->eeprom.io_data | MB_EEPROM_SDA_BIT)
                       : (uint8_t)(m->eeprom.io_data &
                                   (uint8_t)~MB_EEPROM_SDA_BIT);

    mb_bus_write8(&m->bus, MB_IO_DATA_ADDR, data);
    mb_bus_write8(&m->bus, MB_IO_DIR_ADDR, dir);
}

static void bus_sda_release(mb_machine *m)
{
    mb_bus_write8(&m->bus, MB_IO_DIR_ADDR,
                  (uint8_t)(m->eeprom.io_dir &
                            (uint8_t)~MB_EEPROM_SDA_BIT));
}

static void bus_scl(mb_machine *m, bool high)
{
    uint8_t dir = (uint8_t)(m->eeprom.io_dir | MB_EEPROM_SCL_BIT);
    uint8_t data = high
                       ? (uint8_t)(m->eeprom.io_data | MB_EEPROM_SCL_BIT)
                       : (uint8_t)(m->eeprom.io_data &
                                   (uint8_t)~MB_EEPROM_SCL_BIT);

    mb_bus_write8(&m->bus, MB_IO_DATA_ADDR, data);
    mb_bus_write8(&m->bus, MB_IO_DIR_ADDR, dir);
}

static bool bus_sda_read(mb_machine *m)
{
    uint8_t value = 0u;

    (void)mb_bus_read8(&m->bus, MB_IO_DATA_ADDR, &value);
    return (value & MB_EEPROM_SDA_BIT) != 0u;
}

static void bus_start(mb_machine *m)
{
    bus_scl(m, true);
    bus_sda_release(m);
    bus_sda(m, false);
}

static void bus_stop(mb_machine *m)
{
    bus_scl(m, false);
    bus_sda(m, false);
    bus_scl(m, true);
    bus_sda(m, true);
}

static bool bus_write_byte(mb_machine *m, uint8_t byte)
{
    int i;
    bool ack;

    for (i = 7; i >= 0; i--) {
        bus_scl(m, false);
        bus_sda(m, ((byte >> i) & 1u) != 0u);
        bus_scl(m, true);
    }
    bus_scl(m, false);
    bus_sda_release(m);
    bus_scl(m, true);
    ack = !bus_sda_read(m); /* the ACK bit is read through the mapped register */
    bus_scl(m, false);
    return ack;
}

static uint8_t bus_read_byte(mb_machine *m, bool ack)
{
    uint8_t value = 0u;
    int i;

    for (i = 0; i < 8; i++) {
        bus_sda_release(m);
        bus_scl(m, true);
        value = (uint8_t)((value << 1) | (bus_sda_read(m) ? 1u : 0u));
        bus_scl(m, false);
    }
    bus_sda(m, ack ? false : true);
    bus_scl(m, true);
    bus_scl(m, false);
    bus_sda_release(m);
    return value;
}

static int test_mapped_register(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    static mb_machine m;
    uint8_t raw;

    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    TEST_ASSERT_TRUE(mb_machine_init(&m, bios, cart));

    /* Write 0xA5 to 0x0000 entirely through the mapped IO registers. */
    bus_start(&m);
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0xA0u));
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0x00u));
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0x00u));
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0xA5u));
    bus_stop(&m);
    mb_eeprom_tick(&m.eeprom, MB_BUS_CYCLES_PER_FRAME);

    /* Select 0x0000 and read it back; ACK and data come through 0x2061. */
    bus_start(&m);
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0xA0u));
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0x00u));
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0x00u));
    bus_start(&m);
    TEST_ASSERT_TRUE(bus_write_byte(&m, 0xA1u));
    raw = bus_read_byte(&m, false);
    bus_stop(&m);

    TEST_ASSERT_EQ(0x5Au, raw);
    TEST_ASSERT_EQ(0xA5u, m.eeprom.last_read);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_write_read();
    failures += test_page_wrap();
    failures += test_busy_nack();
    failures += test_address_mask();
    failures += test_partial_address_no_overflow();
    failures += test_sequential_read_rollover();
    failures += test_no_overflow();
    failures += test_mapped_register();

    if (failures != 0) {
        fprintf(stderr, "FAIL: eeprom suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: eeprom write/read, page wrap, busy/NACK, mask, mapped register\n");
    return 0;
}

TEST_MAIN(run_tests)
