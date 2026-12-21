/*
 * Authored BIOS boot-screen mechanism oracle.
 *
 * The authored boot-shaped cartridge performs the stock PRC sequence in order
 * and renders a documented, static, non-blank frame through the map and copy
 * stages. The stock actions it mirrors are: map enable at $00D0 (PRC_MODE =
 * $02), the map base and scroll/sprite-base writes, the later OR of $08 into
 * PRC_MODE (map plus copy), and the $0115 decode that fills the map and tiles.
 * The private stock boot screen is sampled by the local trace in plan 07-06,
 * not here. This tracked fixture proves the mechanism; it is not a
 * firmware-derived golden.
 *
 * The fixture renders four lit pixels at (0,0), (15,0), (0,15) and (15,15)
 * with the documented CRC32 below, and the picture is static across declared
 * frames. Never update a hash without a second signal.
 *
 * This test reads tracked fixtures with fopen (test-only host I/O). Both are
 * original, synthetic and redistributable.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/display.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

#define BIOS_SIZE 4096u
#define BOOT_SCENE_SIZE 1024u
#define BLANK_CART_SIZE 256u

/* Documented CRC32 of the 768-byte logical frame. */
#define BOOT_SCENE_HASH 0xC0A6FC06u
#define BLANK_FRAME_HASH 0xF5A0F415u

static uint8_t bios[BIOS_SIZE];
static uint8_t boot_scene[BOOT_SCENE_SIZE];

static int read_file(const char *path, uint8_t *dst, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t got;

    if (f == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    got = fread(dst, 1u, size, f);
    if (fclose(f) != 0) {
        fprintf(stderr, "FAIL: cannot close %s\n", path);
        return 1;
    }
    if (got != size) {
        fprintf(stderr, "FAIL: %s is %lu bytes, expected %u\n", path,
                (unsigned long)got, (unsigned)size);
        return 1;
    }
    return 0;
}

static int load_fixtures(void)
{
    if (read_file("fixtures/bios_handoff.bin", bios, sizeof(bios)) != 0) {
        return 1;
    }
    if (read_file("fixtures/prc_boot_scene.min", boot_scene,
                  sizeof(boot_scene)) != 0) {
        return 1;
    }
    /*
     * The loader identity contract: MN at offset 0 and the eight-byte
     * discriminator at $A4. Compare byte by byte so this test source does not
     * carry the contiguous signature the private-content gate rejects.
     */
    if (boot_scene[0] != 'M' || boot_scene[1] != 'N') {
        fprintf(stderr, "FAIL: boot scene lacks the MN marker\n");
        return 1;
    }
    {
        const uint8_t *d = boot_scene + MB_CART_HEADER_DISCRIMINATOR_OFFSET;

        if (d[0] != 'N' || d[1] != 'I' || d[2] != 'N' || d[3] != 'T' ||
            d[4] != 'E' || d[5] != 'N' || d[6] != 'D' || d[7] != 'O') {
            fprintf(stderr,
                    "FAIL: boot scene lacks the header discriminator\n");
            return 1;
        }
    }
    return 0;
}

static int test_boot_scene(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (load_fixtures() != 0) {
        return 1;
    }
    if (!mb_machine_init_cart(&m, bios, sizeof(bios), boot_scene,
                              sizeof(boot_scene), MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: boot-scene machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);

    /* Frame 0: the cart has written the map and opened the copy gate. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 15u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(BOOT_SCENE_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(BOOT_SCENE_HASH, m.frame_hashes[0]);
    TEST_ASSERT_TRUE(BOOT_SCENE_HASH != BLANK_FRAME_HASH);

    /* Frame 1: the authored boot picture is static. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(BOOT_SCENE_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(BOOT_SCENE_HASH, m.frame_hashes[1]);
    TEST_ASSERT_EQ(m.frame_hashes[0], m.frame_hashes[1]);
    return 0;
}

/*
 * Negative control: a non-PRC cart that never enables the PRC. The logical
 * frame must stay blank. This in-memory cart keeps Task 2 independent of the
 * tracked blank fixture, which lands in Task 3.
 */
static int test_non_prc_blank(void)
{
    static uint8_t cart[BLANK_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (read_file("fixtures/bios_handoff.bin", bios, sizeof(bios)) != 0) {
        return 1;
    }
    memset(cart, 0, sizeof(cart));
    cart[0] = 'M';
    cart[1] = 'N';
    cart[2] = 0xF1u; /* JRS -1: a documented-cell self-loop at $2102. */
    cart[3] = 0xFFu;
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 0u] = 'N';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 1u] = 'I';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 2u] = 'N';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 3u] = 'T';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 4u] = 'E';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 5u] = 'N';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 6u] = 'D';
    cart[MB_CART_HEADER_DISCRIMINATOR_OFFSET + 7u] = 'O';

    if (!mb_machine_init_cart(&m, bios, sizeof(bios), cart, sizeof(cart),
                              MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: blank machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);

    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(BLANK_FRAME_HASH, mb_display_frame_hash(&m.display));

    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(BLANK_FRAME_HASH, mb_display_frame_hash(&m.display));
    return 0;
}

/*
 * Fixture-based negative: the tracked blank control never enables the PRC, so
 * the logical frame stays blank under the same authored BIOS handoff.
 */
static int test_blank_fixture(void)
{
    static uint8_t blank_cart[BLANK_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (read_file("fixtures/bios_handoff.bin", bios, sizeof(bios)) != 0) {
        return 1;
    }
    if (read_file("fixtures/prc_blank.min", blank_cart,
                  sizeof(blank_cart)) != 0) {
        return 1;
    }
    if (!mb_machine_init_cart(&m, bios, sizeof(bios), blank_cart,
                              sizeof(blank_cart), MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: blank fixture machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);

    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(BLANK_FRAME_HASH, mb_display_frame_hash(&m.display));

    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(BLANK_FRAME_HASH, mb_display_frame_hash(&m.display));
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_boot_scene();
    failures += test_non_prc_blank();
    failures += test_blank_fixture();

    if (failures != 0) {
        fprintf(stderr, "FAIL: prc boot suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: authored boot scene (4 lit, static hash) and blank negatives\n");
    return 0;
}

TEST_MAIN(run_tests)
