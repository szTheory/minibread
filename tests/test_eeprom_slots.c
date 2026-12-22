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
#include "minibread/profile.h"
#include "test.h"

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

static int run_tests(void)
{
    int failures = 0;

    failures += test_constants();
    failures += test_offsets();
    failures += test_image_decode();

    if (failures != 0) {
        fprintf(stderr, "FAIL: eeprom slot suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: eeprom six 1298-byte slots, GBMN, settings and timestamp\n");
    return 0;
}

TEST_MAIN(run_tests)
