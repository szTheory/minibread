/*
 * Save-container validation, CRC32 and atomic-write checks.
 *
 * Every generated file lives under build/ and is removed by the test. The
 * tracked fixtures/malformed_save.bin is exercised by the runner-level
 * refusal check in the planted-fault script, not here.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "minibread/profile.h"
#include "minibread/save.h"
#include "test.h"

#define SAVE_FILE_BYTES (MB_SAVE_HEADER_SIZE + MB_EEPROM_SIZE)

static uint8_t loaded[MB_EEPROM_SIZE];
static uint8_t sentinel[MB_EEPROM_SIZE];

static void put_le16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_le32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
    out[2] = (uint8_t)((value >> 16) & 0xFFu);
    out[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static int write_file(const char *path, const uint8_t *data, size_t len)
{
    FILE *file = fopen(path, "wb");

    if (file == NULL) {
        return -1;
    }
    if (fwrite(data, 1u, len, file) != len) {
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        return -1;
    }
    return 0;
}

static size_t read_file(const char *path, uint8_t *data, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    long end;
    size_t len;
    size_t count;

    if (file == NULL) {
        return 0u;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        return 0u;
    }
    end = ftell(file);
    if (end < 0) {
        fclose(file);
        return 0u;
    }
    if (fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return 0u;
    }
    len = (size_t)end;
    if (len > capacity) {
        len = capacity;
    }
    count = fread(data, 1u, len, file);
    fclose(file);
    return count;
}

static void build_container(uint8_t *out, const char *magic, uint16_t version,
                            uint32_t length_field, uint32_t crc,
                            const uint8_t *payload)
{
    memcpy(out, magic, 4u);
    put_le16(out + 4, version);
    put_le32(out + 6, length_field);
    put_le32(out + 10, crc);
    memcpy(out + MB_SAVE_HEADER_SIZE, payload, MB_EEPROM_SIZE);
}

/* The loader refuses and leaves the destination untouched on any failure. */
static int expect_failure(const char *path, mb_save_result expected)
{
    size_t len = 0u;

    memset(loaded, 0xEE, sizeof(loaded));
    TEST_ASSERT_EQ(expected, mb_save_load(path, loaded, sizeof(loaded), &len));
    TEST_ASSERT_MEM_EQ(sentinel, loaded, sizeof(loaded));
    remove(path);
    return 0;
}

static int test_crc32_known(void)
{
    TEST_ASSERT_EQ(0xCBF43926u,
                   mb_crc32((const uint8_t *)"123456789", 9u));
    return 0;
}

static int test_round_trip(void)
{
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_roundtrip.bin";
    size_t len = 0u;

    memset(payload, 0x11, sizeof(payload));
    TEST_ASSERT_EQ(MB_SAVE_OK, mb_save_store(path, payload, sizeof(payload)));

    memset(loaded, 0xEE, sizeof(loaded));
    TEST_ASSERT_EQ(MB_SAVE_OK,
                   mb_save_load(path, loaded, sizeof(loaded), &len));
    TEST_ASSERT_EQ(MB_EEPROM_SIZE, len);
    TEST_ASSERT_MEM_EQ(payload, loaded, sizeof(payload));

    remove(path);
    return 0;
}

static int test_bad_magic(void)
{
    static uint8_t container[SAVE_FILE_BYTES];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_bad_magic.bin";

    memset(payload, 0, sizeof(payload));
    build_container(container, "BAD!", (uint16_t)MB_SAVE_VERSION,
                    MB_EEPROM_SIZE,
                    mb_crc32(payload, sizeof(payload)), payload);
    TEST_ASSERT_EQ(0, write_file(path, container, sizeof(container)));
    return expect_failure(path, MB_SAVE_ERR_MAGIC);
}

static int test_bad_version(void)
{
    static uint8_t container[SAVE_FILE_BYTES];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_bad_version.bin";

    memset(payload, 0, sizeof(payload));
    build_container(container, MB_SAVE_MAGIC, (uint16_t)(MB_SAVE_VERSION + 1u),
                    MB_EEPROM_SIZE,
                    mb_crc32(payload, sizeof(payload)), payload);
    TEST_ASSERT_EQ(0, write_file(path, container, sizeof(container)));
    return expect_failure(path, MB_SAVE_ERR_VERSION);
}

static int test_bad_length_field(void)
{
    static uint8_t container[SAVE_FILE_BYTES];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_bad_length.bin";

    memset(payload, 0, sizeof(payload));
    build_container(container, MB_SAVE_MAGIC, (uint16_t)MB_SAVE_VERSION,
                    MB_EEPROM_SIZE - 1u,
                    mb_crc32(payload, sizeof(payload)), payload);
    TEST_ASSERT_EQ(0, write_file(path, container, sizeof(container)));
    return expect_failure(path, MB_SAVE_ERR_LENGTH);
}

static int test_bad_crc(void)
{
    static uint8_t container[SAVE_FILE_BYTES];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_bad_crc.bin";
    uint32_t crc;

    memset(payload, 0x5A, sizeof(payload));
    crc = mb_crc32(payload, sizeof(payload)) ^ 1u;
    build_container(container, MB_SAVE_MAGIC, (uint16_t)MB_SAVE_VERSION,
                    MB_EEPROM_SIZE, crc, payload);
    TEST_ASSERT_EQ(0, write_file(path, container, sizeof(container)));
    return expect_failure(path, MB_SAVE_ERR_CHECKSUM);
}

static int test_truncated(void)
{
    static uint8_t container[SAVE_FILE_BYTES];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_truncated.bin";

    memset(payload, 0, sizeof(payload));
    build_container(container, MB_SAVE_MAGIC, (uint16_t)MB_SAVE_VERSION,
                    MB_EEPROM_SIZE,
                    mb_crc32(payload, sizeof(payload)), payload);

    /* Below the header is a size error. */
    TEST_ASSERT_EQ(0, write_file(path, container, 8u));
    TEST_ASSERT_EQ(0, expect_failure(path, MB_SAVE_ERR_SIZE));

    /* A partial payload is a length error. */
    TEST_ASSERT_EQ(0, write_file(path, container, SAVE_FILE_BYTES - 6u));
    return expect_failure(path, MB_SAVE_ERR_LENGTH);
}

static int test_oversized(void)
{
    static uint8_t container[SAVE_FILE_BYTES + 1u];
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_oversized.bin";

    memset(payload, 0, sizeof(payload));
    build_container(container, MB_SAVE_MAGIC, (uint16_t)MB_SAVE_VERSION,
                    MB_EEPROM_SIZE,
                    mb_crc32(payload, sizeof(payload)), payload);
    container[SAVE_FILE_BYTES] = 0x00u;
    TEST_ASSERT_EQ(0, write_file(path, container, sizeof(container)));
    return expect_failure(path, MB_SAVE_ERR_SIZE);
}

static int test_store_rejects_bad_length(void)
{
    static uint8_t payload[MB_EEPROM_SIZE];
    static uint8_t before[SAVE_FILE_BYTES];
    static uint8_t after[SAVE_FILE_BYTES];
    const char *path = "build/test_save_atomic.bin";

    memset(payload, 0x22, sizeof(payload));
    TEST_ASSERT_EQ(MB_SAVE_OK, mb_save_store(path, payload, sizeof(payload)));
    TEST_ASSERT_EQ(sizeof(before), read_file(path, before, sizeof(before)));

    /* A wrong-length store is refused before the target is touched. */
    TEST_ASSERT_EQ(MB_SAVE_ERR_WRITE,
                   mb_save_store(path, payload, MB_EEPROM_SIZE - 1u));
    TEST_ASSERT_EQ(sizeof(after), read_file(path, after, sizeof(after)));
    TEST_ASSERT_MEM_EQ(before, after, sizeof(before));

    remove(path);
    return 0;
}

static int test_no_temp_left(void)
{
    static uint8_t payload[MB_EEPROM_SIZE];
    const char *path = "build/test_save_no_tmp.bin";
    const char *temp = "build/test_save_no_tmp.bin.tmp";
    FILE *file;

    memset(payload, 0x33, sizeof(payload));
    TEST_ASSERT_EQ(MB_SAVE_OK, mb_save_store(path, payload, sizeof(payload)));

    file = fopen(temp, "rb");
    TEST_ASSERT_TRUE(file == NULL);
    if (file != NULL) {
        fclose(file);
    }

    remove(path);
    return 0;
}

/*
 * A pre-existing symlink at the temp path must not be followed. The store
 * unlinks the stale temp and creates its own file, so the symlink target is
 * left byte-identical and the save still round-trips.
 */
static int test_symlink_temp_not_followed(void)
{
    static uint8_t payload[MB_EEPROM_SIZE];
    static uint8_t after[MB_EEPROM_SIZE];
    const char *victim = "build/test_save_symlink_victim.txt";
    const char *path = "build/test_save_symlink.bin";
    const char *temp = "build/test_save_symlink.bin.tmp";
    const char *victim_text = "victim-unchanged";
    uint8_t victim_after[64];
    size_t len = 0u;

    remove(temp);
    remove(path);
    remove(victim);

    TEST_ASSERT_EQ(0, write_file(victim, (const uint8_t *)victim_text,
                                 strlen(victim_text)));
    /*
     * The link lives in build/, so its target must be relative to build/ or
     * absolute. A bare basename resolves inside build/ and actually points at
     * the victim, so a regression that followed the link would clobber it and
     * fail this assertion.
     */
    TEST_ASSERT_EQ(0, symlink("test_save_symlink_victim.txt", temp));

    memset(payload, 0x44, sizeof(payload));
    TEST_ASSERT_EQ(MB_SAVE_OK, mb_save_store(path, payload, sizeof(payload)));

    /* The symlink target is untouched. */
    TEST_ASSERT_EQ(strlen(victim_text),
                   read_file(victim, victim_after, sizeof(victim_after)));
    TEST_ASSERT_MEM_EQ((const uint8_t *)victim_text, victim_after,
                       strlen(victim_text));

    /* And the save itself round-trips through the new regular temp. */
    TEST_ASSERT_EQ(MB_SAVE_OK,
                   mb_save_load(path, after, sizeof(after), &len));
    TEST_ASSERT_EQ(MB_EEPROM_SIZE, len);
    TEST_ASSERT_MEM_EQ(payload, after, sizeof(payload));

    remove(temp);
    remove(path);
    remove(victim);
    return 0;
}

static int test_malformed_fixture(void)
{
    const char *path = "fixtures/malformed_save.bin";
    size_t len = 0u;
    mb_save_result result;

    memset(loaded, 0xEE, sizeof(loaded));
    result = mb_save_load(path, loaded, sizeof(loaded), &len);
    TEST_ASSERT_TRUE(result != MB_SAVE_OK);
    TEST_ASSERT_TRUE(result != MB_SAVE_MISSING);
    TEST_ASSERT_EQ(MB_SAVE_ERR_MAGIC, result);
    /* The closed reason name is fixed and the payload is untouched. */
    TEST_ASSERT_TRUE(strcmp(mb_save_result_name(result), "bad_magic") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_save_result_name(MB_SAVE_ERR_CHECKSUM),
                            "checksum_error") == 0);
    TEST_ASSERT_MEM_EQ(sentinel, loaded, sizeof(loaded));
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    memset(sentinel, 0xEE, sizeof(sentinel));

    failures += test_crc32_known();
    failures += test_round_trip();
    failures += test_bad_magic();
    failures += test_bad_version();
    failures += test_bad_length_field();
    failures += test_bad_crc();
    failures += test_truncated();
    failures += test_oversized();
    failures += test_store_rejects_bad_length();
    failures += test_no_temp_left();
    failures += test_symlink_temp_not_followed();
    failures += test_malformed_fixture();

    if (failures != 0) {
        fprintf(stderr, "FAIL: save suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: save round-trip, validation order, atomic write, CRC32\n");
    return 0;
}

TEST_MAIN(run_tests)
