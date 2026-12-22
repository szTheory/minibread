/*
 * Declared EEPROM guest slot layout.
 *
 * The core keeps a flat 8 KiB array; this suite proves the decoded format the
 * evidence tool and the authored scene rely on: a 4-byte "GBMN" magic, six
 * 18-byte slot headers at 0x0004 + i*18, six 1280-byte data blocks at
 * 0x0082 + i*1280, one unused header at 0x0070 and one unused 368-byte data
 * block at 0x1E82, then settings at 0x1FF2 and the timestamp at 0x1FF6.
 *
 * The synthetic image is original data: no firmware, retail cartridge or
 * owner save is read or reproduced.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/eeprom.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

/* The byte-for-byte C mirror of fixtures/diag_eeprom.min. */
extern const size_t mb_fixture_diag_eeprom_size;
extern uint8_t mb_fixture_diag_eeprom[];

/* The byte-for-byte C mirror of fixtures/diag_rtc.min. */
extern const size_t mb_fixture_diag_rtc_size;
extern uint8_t mb_fixture_diag_rtc[];

#define MB_DIAG_CART_SIZE 1024u
#define MB_DIAG_FRAMES 3u
#define MB_DIAG_STATUS_INDEX 0x502u
#define MB_DIAG_BOOT_PATH_INDEX 0x501u
#define MB_DIAG_READ_VALUE_INDEX 0x500u

/* The RTC probe's delay plus its single timestamp write fit well inside 100. */
#define MB_DIAG_RTC_FRAMES 100u

static uint8_t image[MB_EEPROM_SIZE];

static void fill_image(void)
{
    uint8_t i;

    memset(image, 0x5A, sizeof(image));
    memcpy(image, MB_EEPROM_SLOT_MAGIC, 4u);
    for (i = 0u; i < MB_EEPROM_SLOT_COUNT; i++) {
        uint16_t header = mb_eeprom_slot_header_offset(i);
        uint16_t data = mb_eeprom_slot_data_offset(i);
        uint16_t j;

        image[header] = (uint8_t)(0x10u + i);
        image[header + 1u] = (uint8_t)(0x20u + i);
        image[header + MB_EEPROM_SLOT_HEADER_SIZE - 1u] = (uint8_t)(0x30u + i);
        for (j = 0u; j < 4u; j++) {
            image[data + j] = (uint8_t)(0x40u + i + j);
        }
    }
    image[MB_EEPROM_SETTINGS_OFFSET] = 0x01u;
    image[MB_EEPROM_SETTINGS_OFFSET + 1u] = 0x03u;
    image[MB_EEPROM_SETTINGS_OFFSET + 2u] = 0x03u;
    image[MB_EEPROM_SETTINGS_OFFSET + 3u] = 0x05u;
    image[MB_EEPROM_TIMESTAMP_OFFSET] = 0x10u;
    image[MB_EEPROM_TIMESTAMP_OFFSET + 9u] = 0xAAu;
}

static int test_constants(void)
{
    TEST_ASSERT_EQ(6u, MB_EEPROM_SLOT_COUNT);
    TEST_ASSERT_EQ(1298u, MB_EEPROM_SLOT_SIZE);
    TEST_ASSERT_EQ(18u, MB_EEPROM_SLOT_HEADER_SIZE);
    TEST_ASSERT_EQ(1280u, MB_EEPROM_SLOT_DATA_SIZE);
    TEST_ASSERT_EQ(MB_EEPROM_SLOT_SIZE,
                   MB_EEPROM_SLOT_HEADER_SIZE + MB_EEPROM_SLOT_DATA_SIZE);
    TEST_ASSERT_EQ(0x0004u, MB_EEPROM_SLOT_HEADER_BASE);
    TEST_ASSERT_EQ(0x0082u, MB_EEPROM_SLOT_DATA_BASE);
    TEST_ASSERT_EQ(0x1FF2u, MB_EEPROM_SETTINGS_OFFSET);
    TEST_ASSERT_EQ(0x1FF6u, MB_EEPROM_TIMESTAMP_OFFSET);
    return 0;
}

static int test_offsets(void)
{
    uint8_t i;

    for (i = 0u; i < MB_EEPROM_SLOT_COUNT; i++) {
        TEST_ASSERT_EQ((uint16_t)(0x0004u + i * 18u),
                       mb_eeprom_slot_header_offset(i));
        TEST_ASSERT_EQ((uint16_t)(0x0082u + i * 1280u),
                       mb_eeprom_slot_data_offset(i));
    }
    TEST_ASSERT_EQ(0x0004u, mb_eeprom_slot_header_offset(0u));
    TEST_ASSERT_EQ(0x005Eu, mb_eeprom_slot_header_offset(5u));
    TEST_ASSERT_EQ(0x0082u, mb_eeprom_slot_data_offset(0u));
    TEST_ASSERT_EQ(0x1982u, mb_eeprom_slot_data_offset(5u));
    return 0;
}

static int test_image_decode(void)
{
    uint8_t i;

    fill_image();

    TEST_ASSERT_MEM_EQ(MB_EEPROM_SLOT_MAGIC, image, 4u);

    for (i = 0u; i < MB_EEPROM_SLOT_COUNT; i++) {
        uint16_t header = mb_eeprom_slot_header_offset(i);
        uint16_t data = mb_eeprom_slot_data_offset(i);

        TEST_ASSERT_EQ((uint8_t)(0x10u + i), image[header]);
        TEST_ASSERT_EQ((uint8_t)(0x20u + i), image[header + 1u]);
        TEST_ASSERT_EQ((uint8_t)(0x30u + i),
                       image[header + MB_EEPROM_SLOT_HEADER_SIZE - 1u]);
        TEST_ASSERT_EQ((uint8_t)(0x40u + i), image[data]);
        TEST_ASSERT_EQ((uint8_t)(0x40u + i + 3u), image[data + 3u]);
        /* Adjacent slots do not overlap. */
        TEST_ASSERT_EQ((uint16_t)(header + MB_EEPROM_SLOT_HEADER_SIZE),
                       mb_eeprom_slot_header_offset((uint8_t)(i + 1u)));
        TEST_ASSERT_EQ((uint16_t)(data + MB_EEPROM_SLOT_DATA_SIZE),
                       mb_eeprom_slot_data_offset((uint8_t)(i + 1u)));
    }

    /* The seventh header record and data block are unused and fit exactly. */
    TEST_ASSERT_EQ(0x0070u, (uint16_t)(MB_EEPROM_SLOT_HEADER_BASE +
                                       MB_EEPROM_SLOT_COUNT *
                                           MB_EEPROM_SLOT_HEADER_STRIDE));
    TEST_ASSERT_EQ(0x1E82u, (uint16_t)(MB_EEPROM_SLOT_DATA_BASE +
                                       MB_EEPROM_SLOT_COUNT *
                                           MB_EEPROM_SLOT_DATA_STRIDE));
    TEST_ASSERT_EQ(MB_EEPROM_SETTINGS_OFFSET,
                   (uint16_t)(0x1E82u + 368u));

    TEST_ASSERT_EQ(0x01u, image[MB_EEPROM_SETTINGS_OFFSET]);
    TEST_ASSERT_EQ(0x05u, image[MB_EEPROM_SETTINGS_OFFSET + 3u]);
    TEST_ASSERT_EQ(0x10u, image[MB_EEPROM_TIMESTAMP_OFFSET]);
    TEST_ASSERT_EQ(0xAAu, image[MB_EEPROM_TIMESTAMP_OFFSET + 9u]);
    TEST_ASSERT_EQ(0x1FFFu,
                   (uint16_t)(MB_EEPROM_TIMESTAMP_OFFSET + 9u));
    return 0;
}

/*
 * The authored diag_eeprom scene. First boot on a blank (0xFF) device must
 * write the 8-byte marker, the settings and the timestamp, complete its
 * bounded 0xA0 polls and read the marker back. A fresh instance that loads
 * the stored payload must take the second-boot path: it performs no writes,
 * reads the stored marker byte, and renders a different tile (a distinct
 * frame hash) from the blank run.
 */
static int test_authored_eeprom_scene(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart_a[MB_DIAG_CART_SIZE];
    static uint8_t cart_b[MB_DIAG_CART_SIZE];
    static uint8_t cart_c[MB_DIAG_CART_SIZE];
    static mb_machine first;
    static mb_machine second;
    static mb_machine fresh;
    static const uint8_t marker[8] = {0x47, 0x42, 0x4D, 0x4E,
                                      0x4D, 0x42, 0x30, 0x34};
    static const uint8_t settings[4] = {0x01, 0x03, 0x03, 0x05};
    static const uint8_t timestamp[10] = {0x00, 0x00, 0x00, 0x1A, 0x0C,
                                          0x15, 0x0A, 0x1E, 0x00, 0x8C};
    uint32_t hash_first;
    uint32_t hash_second;
    uint32_t hash_fresh;

    TEST_ASSERT_EQ(MB_DIAG_CART_SIZE, mb_fixture_diag_eeprom_size);
    memset(bios, 0, sizeof(bios));
    bios[0] = 0x02u;
    bios[1] = 0x21u;
    memcpy(cart_a, mb_fixture_diag_eeprom, MB_DIAG_CART_SIZE);
    memcpy(cart_b, mb_fixture_diag_eeprom, MB_DIAG_CART_SIZE);
    memcpy(cart_c, mb_fixture_diag_eeprom, MB_DIAG_CART_SIZE);

    TEST_ASSERT_TRUE(mb_machine_init_sized(&first, bios, MB_BIOS_SIZE,
                                           cart_a, MB_DIAG_CART_SIZE));
    mb_machine_reset(&first);
    first.frames_limited = true;
    first.frame_limit = MB_DIAG_FRAMES;
    first.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    (void)mb_machine_run(&first);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, first.fault.reason);
    TEST_ASSERT_MEM_EQ(marker, first.eeprom.data, sizeof(marker));
    TEST_ASSERT_MEM_EQ(settings, first.eeprom.data + MB_EEPROM_SETTINGS_OFFSET,
                       sizeof(settings));
    TEST_ASSERT_MEM_EQ(timestamp,
                       first.eeprom.data + MB_EEPROM_TIMESTAMP_OFFSET,
                       sizeof(timestamp));
    TEST_ASSERT_EQ(22u, first.eeprom.writes);
    /* One failed magic probe (the first byte is 0xFF) plus the readback. */
    TEST_ASSERT_EQ(2u, first.eeprom.reads);
    TEST_ASSERT_EQ(0x0000u, first.eeprom.first_write_addr);
    TEST_ASSERT_EQ(0x1FFFu, first.eeprom.last_write_addr);
    TEST_ASSERT_EQ(0xA5u, first.ram[MB_DIAG_STATUS_INDEX]);
    TEST_ASSERT_EQ(0u, first.ram[MB_DIAG_BOOT_PATH_INDEX]);
    TEST_ASSERT_EQ(0x47u, first.ram[MB_DIAG_READ_VALUE_INDEX]);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&first.display));
    hash_first = mb_display_frame_hash(&first.display);

    /* Fresh instance: load the first boot's raw payload before reset. */
    TEST_ASSERT_TRUE(mb_machine_init_sized(&second, bios, MB_BIOS_SIZE,
                                           cart_b, MB_DIAG_CART_SIZE));
    memcpy(second.eeprom.data, first.eeprom.data, MB_EEPROM_SIZE);
    mb_machine_reset(&second);
    second.frames_limited = true;
    second.frame_limit = MB_DIAG_FRAMES;
    second.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    (void)mb_machine_run(&second);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, second.fault.reason);
    TEST_ASSERT_EQ(0u, second.eeprom.writes);
    /* Four matching magic bytes plus the stored marker byte. */
    TEST_ASSERT_EQ(5u, second.eeprom.reads);
    TEST_ASSERT_MEM_EQ(first.eeprom.data, second.eeprom.data, MB_EEPROM_SIZE);
    TEST_ASSERT_EQ(0xA5u, second.ram[MB_DIAG_STATUS_INDEX]);
    TEST_ASSERT_EQ(1u, second.ram[MB_DIAG_BOOT_PATH_INDEX]);
    TEST_ASSERT_EQ(0x4Du, second.ram[MB_DIAG_READ_VALUE_INDEX]);
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&second.display));
    hash_second = mb_display_frame_hash(&second.display);
    TEST_ASSERT_TRUE(hash_second != hash_first);

    /* A fresh blank run repeats the first-boot path and frame hash. */
    TEST_ASSERT_TRUE(mb_machine_init_sized(&fresh, bios, MB_BIOS_SIZE,
                                           cart_c, MB_DIAG_CART_SIZE));
    mb_machine_reset(&fresh);
    fresh.frames_limited = true;
    fresh.frame_limit = MB_DIAG_FRAMES;
    fresh.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    (void)mb_machine_run(&fresh);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, fresh.fault.reason);
    TEST_ASSERT_EQ(0u, fresh.ram[MB_DIAG_BOOT_PATH_INDEX]);
    hash_fresh = mb_display_frame_hash(&fresh.display);
    TEST_ASSERT_EQ(hash_first, hash_fresh);
    TEST_ASSERT_TRUE(hash_fresh != hash_second);
    return 0;
}

/*
 * The authored diag_rtc scene. The probe resets and runs the guest-cycle RTC
 * through $2008, burns more than one declared second, reads $2009-$200B and
 * writes the ten-byte timestamp block through the $2060/$2061 I2C bit-bang.
 * The decode lives here, not in the core: the EEPROM payload's seconds field
 * must match the value the probe captured at the write point and must not
 * exceed the later RTC value, and the checksum must follow the declared
 * (sum of the first nine bytes) & 0xFF rule.
 */
static int test_authored_rtc_scene(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_DIAG_CART_SIZE];
    static mb_machine m;
    const uint8_t *ts;
    uint32_t seconds;
    uint8_t sum = 0u;
    size_t i;

    TEST_ASSERT_EQ(MB_DIAG_CART_SIZE, mb_fixture_diag_rtc_size);
    memset(bios, 0, sizeof(bios));
    bios[0] = 0x02u;
    bios[1] = 0x21u;
    memcpy(cart, mb_fixture_diag_rtc, MB_DIAG_CART_SIZE);

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, MB_BIOS_SIZE,
                                           cart, MB_DIAG_CART_SIZE));
    mb_machine_reset(&m);
    m.frames_limited = true;
    m.frame_limit = MB_DIAG_RTC_FRAMES;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    /* The probe burns ~2.09M cycles, so the default budget is too small. */
    m.budget = (uint64_t)MB_BUS_CYCLES_PER_FRAME * MB_DIAG_RTC_FRAMES;
    (void)mb_machine_run(&m);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m.fault.reason);
    /* The probe recorded success at RAM 0x1502 and wrote exactly ten bytes. */
    TEST_ASSERT_EQ(0xA5u, m.ram[MB_DIAG_STATUS_INDEX]);
    TEST_ASSERT_EQ(10u, m.eeprom.writes);
    TEST_ASSERT_EQ(0x1FF6u, m.eeprom.first_write_addr);
    TEST_ASSERT_EQ(0x1FFFu, m.eeprom.last_write_addr);

    ts = m.eeprom.data + MB_EEPROM_TIMESTAMP_OFFSET;
    seconds = (uint32_t)ts[0] | ((uint32_t)ts[1] << 8) |
              ((uint32_t)ts[2] << 16);
    /* The counter advanced past the reset and is non-decreasing afterwards. */
    TEST_ASSERT_TRUE(seconds >= 1u);
    TEST_ASSERT_TRUE(seconds <= m.rtc.seconds);

    /* The probe read the same three seconds bytes into the RAM payload. */
    TEST_ASSERT_EQ(ts[0], m.ram[0x550]);
    TEST_ASSERT_EQ(ts[1], m.ram[0x551]);
    TEST_ASSERT_EQ(ts[2], m.ram[0x552]);

    /* Synthetic date/time bytes: no wall-clock date is assumed. */
    TEST_ASSERT_EQ(0x1Au, ts[3]);
    TEST_ASSERT_EQ(0x0Cu, ts[4]);
    TEST_ASSERT_EQ(0x15u, ts[5]);
    TEST_ASSERT_EQ(0x0Au, ts[6]);
    TEST_ASSERT_EQ(0x1Eu, ts[7]);
    TEST_ASSERT_EQ(0x00u, ts[8]);

    /* The declared checksum rule over the first nine bytes. */
    for (i = 0u; i < 9u; i++) {
        sum = (uint8_t)(sum + ts[i]);
    }
    TEST_ASSERT_EQ(sum, ts[9]);

    /*
     * A game can compare the saved timestamp with a later RTC value. The
     * relationship is recorded, not a fixed date: the RTC never moves
     * backwards between the write point and the end of the run.
     */
    TEST_ASSERT_TRUE(m.rtc.seconds >= seconds);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_constants();
    failures += test_offsets();
    failures += test_image_decode();
    failures += test_authored_eeprom_scene();
    failures += test_authored_rtc_scene();

    if (failures != 0) {
        fprintf(stderr, "FAIL: eeprom slot suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: eeprom six 1298-byte slots, GBMN, settings, timestamp, "
           "the authored write/poll and second-boot scene, and the authored "
           "RTC timestamp decode\n");
    return 0;
}

TEST_MAIN(run_tests)
