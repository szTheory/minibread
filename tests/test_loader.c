/*
 * Cartridge layout detection assertions.
 *
 * The detection rules are pure: every case builds an in-memory image and
 * calls mb_cart_detect_layout. The 512 KiB image is file-scope so the test
 * never creates a large stack frame.
 *
 * The declared eight-byte discriminator is stored as raw bytes here, never
 * as a text literal, so the byte sequence appears only in the tracked
 * fixtures.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/cart.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t full_image[MB_RETAIL_CART_SIZE];
static uint8_t oversize_image[MB_RETAIL_CART_SIZE + 1u];
static uint8_t trimmed_image[MB_CART_SIZE];
static uint8_t mid_size_image[300000];

static const uint8_t nintendo[8] = {
    0x4Eu, 0x49u, 0x4Eu, 0x54u, 0x45u, 0x4Eu, 0x44u, 0x4Fu
};

/* Plant the discriminator at header_offset + the discriminator offset. */
static void plant_header(uint8_t *image, size_t header_offset)
{
    memcpy(image + header_offset +
               (size_t)MB_CART_HEADER_DISCRIMINATOR_OFFSET,
           nintendo, sizeof(nintendo));
}

static void reset_images(void)
{
    memset(full_image, 0, sizeof(full_image));
    memset(oversize_image, 0, sizeof(oversize_image));
    memset(trimmed_image, 0, sizeof(trimmed_image));
}

static mb_cart_layout detect(const uint8_t *data, size_t len,
                             mb_cart_layout requested)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    (void)mb_cart_detect_layout(data, len, requested, &resolved);
    return resolved;
}

static mb_cart_load_result validate(const uint8_t *data, size_t len,
                                    mb_cart_layout requested,
                                    mb_cart_layout *resolved)
{
    *resolved = MB_CART_LAYOUT_UNKNOWN;
    return mb_cart_validate(data, len, requested, resolved);
}

static int test_load_result_names(void)
{
    TEST_ASSERT_TRUE(strcmp(mb_cart_load_result_name(MB_CART_LOAD_OK),
                            "ok") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_load_result_name(MB_CART_LOAD_TOO_SMALL),
                            "too_small") == 0);
    TEST_ASSERT_TRUE(
        strcmp(mb_cart_load_result_name(MB_CART_LOAD_MISSING_HEADER),
               "missing_header") == 0);
    TEST_ASSERT_TRUE(
        strcmp(mb_cart_load_result_name(
                   MB_CART_LOAD_MISSING_DISCRIMINATOR),
               "missing_nintendo") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_load_result_name(MB_CART_LOAD_BAD_SIZE),
                            "bad_size") == 0);
    TEST_ASSERT_TRUE(
        strcmp(mb_cart_load_result_name(MB_CART_LOAD_AMBIGUOUS_LAYOUT),
               "ambiguous_layout") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_load_result_name(MB_CART_LOAD_UNREADABLE),
                            "unreadable") == 0);
    /* An out-of-range value is still a fixed string, never NULL. */
    TEST_ASSERT_TRUE(mb_cart_load_result_name((mb_cart_load_result)99) !=
                     NULL);
    return 0;
}

/* Every accepted layout resolves through the validating entry point. */
static int test_validate_ok(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    reset_images();
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);

    reset_images();
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate(trimmed_image, sizeof(trimmed_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED, resolved);
    return 0;
}

/* A file below the declared minimum is too_small for every request. */
static int test_validate_too_small(void)
{
    uint8_t tiny[MB_CART_MIN_SIZE - 1u];
    mb_cart_layout resolved = MB_CART_LAYOUT_FULL;

    memset(tiny, 0, sizeof(tiny));
    TEST_ASSERT_EQ(MB_CART_LOAD_TOO_SMALL,
                   validate(tiny, sizeof(tiny), MB_CART_LAYOUT_AUTO,
                            &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);
    TEST_ASSERT_EQ(MB_CART_LOAD_TOO_SMALL,
                   validate(tiny, sizeof(tiny), MB_CART_LAYOUT_FULL,
                            &resolved));
    TEST_ASSERT_EQ(MB_CART_LOAD_TOO_SMALL,
                   validate(tiny, sizeof(tiny), MB_CART_LAYOUT_TRIMMED,
                            &resolved));
    TEST_ASSERT_EQ(MB_CART_LOAD_TOO_SMALL,
                   validate(NULL, 0u, MB_CART_LAYOUT_AUTO, &resolved));
    return 0;
}

/*
 * A 256-byte image with an explicit full layout is bad_size, not too_small:
 * it clears the minimum but is not the exact retail size. Any layout above
 * MB_CART_MAX_SIZE is also bad_size.
 */
static int test_validate_bad_size(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    reset_images();
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_TRUE(sizeof(trimmed_image) > (size_t)MB_CART_MIN_SIZE);
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(trimmed_image, sizeof(trimmed_image),
                            MB_CART_LAYOUT_FULL, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);

    reset_images();
    plant_header(oversize_image, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(oversize_image, sizeof(oversize_image),
                            MB_CART_LAYOUT_FULL, &resolved));
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(oversize_image, sizeof(oversize_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(oversize_image, sizeof(oversize_image),
                            MB_CART_LAYOUT_TRIMMED, &resolved));
    return 0;
}

/* Auto with no plausible header at either position is missing_header. */
static int test_validate_missing_header(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_FULL;

    reset_images();
    TEST_ASSERT_EQ(MB_CART_LOAD_MISSING_HEADER,
                   validate(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);
    TEST_ASSERT_EQ(MB_CART_LOAD_MISSING_HEADER,
                   validate(trimmed_image, sizeof(trimmed_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    return 0;
}

/* Auto with a plausible header at both positions is ambiguous_layout. */
static int test_validate_ambiguous_layout(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    reset_images();
    plant_header(full_image, 0u);
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);

    TEST_ASSERT_EQ(MB_CART_LOAD_AMBIGUOUS_LAYOUT,
                   validate(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_AUTO, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);
    return 0;
}

/*
 * An explicit layout whose fixed header position lacks the discriminator is
 * missing_nintendo. The exact-mode size checks still run first.
 */
static int test_validate_missing_nintendo(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    reset_images();
    TEST_ASSERT_EQ(MB_CART_LOAD_MISSING_DISCRIMINATOR,
                   validate(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_FULL, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);
    TEST_ASSERT_EQ(MB_CART_LOAD_MISSING_DISCRIMINATOR,
                   validate(trimmed_image, sizeof(trimmed_image),
                            MB_CART_LAYOUT_TRIMMED, &resolved));
    return 0;
}

static int test_layout_names(void)
{
    TEST_ASSERT_TRUE(strcmp(mb_cart_layout_name(MB_CART_LAYOUT_AUTO),
                            "auto") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_layout_name(MB_CART_LAYOUT_UNKNOWN),
                            "unknown") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_layout_name(MB_CART_LAYOUT_FULL),
                            "full") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_cart_layout_name(MB_CART_LAYOUT_TRIMMED),
                            "trimmed") == 0);
    /* An out-of-range value is still a fixed string, never NULL. */
    TEST_ASSERT_TRUE(mb_cart_layout_name((mb_cart_layout)99) != NULL);
    return 0;
}

/* A header only at 0x2100 resolves to FULL under auto and explicit full. */
static int test_full_detection(void)
{
    reset_images();
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);

    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_AUTO));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_FULL));
    /* Auto must not select trimmed just because the image is also readable. */
    TEST_ASSERT_TRUE(detect(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_AUTO) != MB_CART_LAYOUT_TRIMMED);
    return 0;
}

/* A header only at offset 0 resolves to TRIMMED under auto and explicit. */
static int test_trimmed_detection(void)
{
    reset_images();
    plant_header(trimmed_image, 0u);

    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED,
                   detect(trimmed_image, sizeof(trimmed_image),
                          MB_CART_LAYOUT_AUTO));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED,
                   detect(trimmed_image, sizeof(trimmed_image),
                          MB_CART_LAYOUT_TRIMMED));
    /* The trimmed image is not a full retail image: explicit full refuses. */
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(trimmed_image, sizeof(trimmed_image),
                          MB_CART_LAYOUT_FULL));
    return 0;
}

/* Neither header present is UNKNOWN, never a guess. */
static int test_missing_header_unknown(void)
{
    reset_images();

    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_AUTO));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(trimmed_image, sizeof(trimmed_image),
                          MB_CART_LAYOUT_AUTO));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(trimmed_image, sizeof(trimmed_image),
                          MB_CART_LAYOUT_TRIMMED));
    return 0;
}

/* Both headers present is ambiguous: auto returns UNKNOWN, never trimmed. */
static int test_ambiguous_layout_unknown(void)
{
    reset_images();
    plant_header(full_image, 0u);
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);

    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_AUTO));
    TEST_ASSERT_TRUE(detect(full_image, sizeof(full_image),
                            MB_CART_LAYOUT_AUTO) != MB_CART_LAYOUT_TRIMMED);
    /* The explicit modes check only their own header, so both still resolve. */
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_FULL));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED,
                   detect(full_image, sizeof(full_image),
                          MB_CART_LAYOUT_TRIMMED));
    return 0;
}

/* Explicit full requires exactly MB_RETAIL_CART_SIZE bytes. */
static int test_full_size_requirement(void)
{
    uint8_t small[MB_CART_HEADER_OFFSET +
                  MB_CART_HEADER_DISCRIMINATOR_OFFSET + 8u];

    memset(small, 0, sizeof(small));
    plant_header(small, (size_t)MB_CART_HEADER_OFFSET);

    /* The right header at the right offset but the wrong length is refused. */
    TEST_ASSERT_TRUE(sizeof(small) != (size_t)MB_RETAIL_CART_SIZE);
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(small, sizeof(small), MB_CART_LAYOUT_FULL));
    return 0;
}

/*
 * AUTO resolves FULL only for the exact retail size. A full-shaped image at
 * the minimum header window, one byte above it, and a mid-size image must all
 * be bad_size instead of reaching machine construction with no refusal.
 */
static int test_auto_full_size_requirement(void)
{
    uint8_t window[MB_CART_HEADER_OFFSET +
                   MB_CART_HEADER_DISCRIMINATOR_OFFSET + 8u];
    uint8_t above[sizeof(window) + 1u];
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    memset(window, 0, sizeof(window));
    plant_header(window, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_TRUE(sizeof(window) < (size_t)MB_RETAIL_CART_SIZE);
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(window, sizeof(window), MB_CART_LAYOUT_AUTO,
                            &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);

    memset(above, 0, sizeof(above));
    plant_header(above, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(above, sizeof(above), MB_CART_LAYOUT_AUTO,
                            &resolved));

    memset(mid_size_image, 0, sizeof(mid_size_image));
    plant_header(mid_size_image, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   validate(mid_size_image, sizeof(mid_size_image),
                            MB_CART_LAYOUT_AUTO, &resolved));

    /* The boot-aware AUTO rule is the same for the authored and fast modes. */
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   mb_cart_validate_for_boot(mid_size_image,
                                             sizeof(mid_size_image),
                                             MB_CART_LAYOUT_AUTO,
                                             MB_BOOT_FAST, &resolved));
    TEST_ASSERT_EQ(MB_CART_LOAD_BAD_SIZE,
                   mb_cart_validate_for_boot(mid_size_image,
                                             sizeof(mid_size_image),
                                             MB_CART_LAYOUT_AUTO,
                                             MB_BOOT_AUTHORED, &resolved));
    return 0;
}

/* Explicit trimmed also requires a length at or below the retail size. */
static int test_trimmed_size_requirement(void)
{
    reset_images();
    plant_header(oversize_image, 0u);

    TEST_ASSERT_TRUE(sizeof(oversize_image) >
                     (size_t)MB_RETAIL_CART_SIZE);
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   detect(oversize_image, sizeof(oversize_image),
                          MB_CART_LAYOUT_TRIMMED));
    return 0;
}

/* NULL inputs are refused without dereferencing. */
static int test_null_inputs(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_FULL;

    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   mb_cart_detect_layout(NULL, 0u, MB_CART_LAYOUT_AUTO,
                                         &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);

    reset_images();
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN,
                   mb_cart_detect_layout(trimmed_image, sizeof(trimmed_image),
                                         MB_CART_LAYOUT_AUTO, NULL));
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_layout_names();
    failures += test_load_result_names();
    failures += test_validate_ok();
    failures += test_validate_too_small();
    failures += test_validate_bad_size();
    failures += test_validate_missing_header();
    failures += test_validate_ambiguous_layout();
    failures += test_validate_missing_nintendo();
    failures += test_full_detection();
    failures += test_trimmed_detection();
    failures += test_missing_header_unknown();
    failures += test_ambiguous_layout_unknown();
    failures += test_full_size_requirement();
    failures += test_auto_full_size_requirement();
    failures += test_trimmed_size_requirement();
    failures += test_null_inputs();

    if (failures != 0) {
        fprintf(stderr, "FAIL: loader suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: cartridge layout detection and the closed refusal set "
           "(full, trimmed, too_small, bad_size, ambiguous, missing)\n");
    return 0;
}

TEST_MAIN(run_tests)
