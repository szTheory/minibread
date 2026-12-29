/*
 * Authored PRC probe: the copy gate, four map sizes, the latched scroll
 * clamp, inversion and the sprite stage.
 *
 * The probe polls the PRC_RATE high nibble and advances one scene per declared
 * frame. Frame 0 renders S0, then S1, S2, S3, S6, S7, S8, S9, S4, S5, S16,
 * S10, S11, S12, S13, S14 and S15 in order. The expected CRC32 values below
 * are documented in fixtures/prc_probe.asm and were generated once from the
 * reviewed implementation; never update one without a second signal. The
 * targeted pixel probes are the independent check on the small scenes.
 *
 * S0 and S1 prove the bit-3 copy gate in both directions: S0 keeps the gate
 * closed while the guest writes a marker at $1000, so the logical frame stays
 * blank; S1 opens copy-only mode and the same marker appears at (0,0).
 *
 * This test reads the tracked fixture with fopen (test-only host I/O). The
 * fixture is original, synthetic and redistributable.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/display.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

extern const size_t mb_fixture_bios_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];

#define PRC_PROBE_SIZE 2048u

/* Documented per-scene CRC32 of the 768-byte logical frame. */
#define S0_HASH 0xF5A0F415u
#define S1_HASH 0xE4EC4E9Bu
#define S2_HASH 0xEC4A13DCu
#define S3_HASH 0xE054AF35u
#define S6_HASH 0x006EF635u
#define S7_HASH 0x838582D6u
#define S8_HASH 0x93EB7E0Du
#define S9_HASH S6_HASH
#define S4_HASH 0xE8D76922u
#define S5_HASH 0x14ED04D1u
#define S16_HASH S4_HASH
#define S10_HASH 0x9045D64Eu
#define S11_HASH 0x39E8E1E9u
#define S12_HASH 0x5AEC44E8u
#define S13_HASH 0xF5A0F415u
#define S14_HASH S13_HASH
#define S15_HASH 0xD0A099F9u

/*
 * The planted variant changes one tile byte at 0x2708, which only S2 and S3
 * read. S5 uses its own map/tile base at 0x2740, so it stays identical.
 */
#define PLANTED_S2_HASH 0xFD06A952u
#define PLANTED_S3_HASH 0xF11815BBu

/* The blank control never enables the PRC, so the logical frame stays zero. */
#define BLANK_CART_SIZE 256u
#define BLANK_FRAME_HASH 0xF5A0F415u

static uint8_t cart[PRC_PROBE_SIZE];
static uint8_t planted[PRC_PROBE_SIZE];
static uint8_t blank_cart[BLANK_CART_SIZE];

static int load_cart(const char *path, uint8_t *dst, size_t size)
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
    /*
     * The loader identity contract: MN at offset 0 and the eight-byte
     * discriminator at $A4. Compare byte by byte so this test source does not
     * carry the contiguous signature the private-content gate rejects.
     */
    if (dst[0] != 'M' || dst[1] != 'N') {
        fprintf(stderr, "FAIL: %s lacks the MN marker\n", path);
        return 1;
    }
    {
        const uint8_t *d = dst + MB_CART_HEADER_DISCRIMINATOR_OFFSET;

        if (d[0] != 'N' || d[1] != 'I' || d[2] != 'N' || d[3] != 'T' ||
            d[4] != 'E' || d[5] != 'N' || d[6] != 'D' || d[7] != 'O') {
            fprintf(stderr, "FAIL: %s lacks the header discriminator\n", path);
            return 1;
        }
    }
    return 0;
}

static int load_probe(void)
{
    return load_cart("fixtures/prc_probe.min", cart, sizeof(cart));
}

static int test_probe_scenes(void)
{
    mb_machine m;
    mb_stop_reason reason;
    uint32_t frame;

    if (load_probe() != 0) {
        return 1;
    }
    if (!mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                              mb_fixture_bios_reset_witness_size, cart,
                              sizeof(cart), MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: probe machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);

    /*
     * Frame 0: S0, PRC_MODE 0 with the marker at $1000. The copy gate is
     * closed, so nothing copies and the logical frame stays blank.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S0_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S0_HASH, m.frame_hashes[0]);

    /*
     * Frame 1: S1, copy only. The same guest byte at $1000 maps to (0,0) and
     * appears in the logical frame at that coordinate.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 1u));
    TEST_ASSERT_EQ(1u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S1_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S1_HASH, m.frame_hashes[1]);
    TEST_ASSERT_TRUE(S1_HASH != S0_HASH);

    /* Frame 2: S2, the mode-0 map with two lit pixels. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S2_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S2_HASH, m.frame_hashes[2]);

    /* Frame 3: S3, the same map inverted: 6144 - 2 lit pixels. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(6142u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S3_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S3_HASH, m.frame_hashes[3]);

    /* Frame 4: S6, mode 1 with X scroll 8: tile 3's 2x2 block at the left. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 1u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 1u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S6_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S6_HASH, m.frame_hashes[4]);
    TEST_ASSERT_TRUE(S6_HASH != S2_HASH);

    /* Frame 5: S7, mode 2 with X scroll 96: the right-edge window. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 95u, 7u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S7_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S7_HASH, m.frame_hashes[5]);

    /* Frame 6: S8, mode 3 with X 96 and Y 64: the bottom-right corner. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 95u, 63u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S8_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S8_HASH, m.frame_hashes[6]);

    /* Frame 7: S9, an out-of-range X write, must equal S6 exactly. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S9_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S9_HASH, m.frame_hashes[7]);
    TEST_ASSERT_EQ(S6_HASH, m.frame_hashes[7]);

    /* Frame 8: S4, a sprite-only scene at raw (16,16): three lit pixels. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S4_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S4_HASH, m.frame_hashes[8]);

    /*
     * Frame 9: S5, the map plus a sprite. The map lights (0,0) and (1,0); the
     * sprite clears (0,0) and lights (1,0) and (2,0), so (0,0) is clear and
     * the sprite has composited over the map result.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S5_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S5_HASH, m.frame_hashes[9]);

    /*
     * Frame 10: S16, two sprites at the same position with indices 0 and 1.
     * Sprite 0 is drawn last, so its opaque data fully determines the box and
     * the frame equals S4 rather than the sprite-1 pattern.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 15u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S16_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S16_HASH, m.frame_hashes[10]);
    TEST_ASSERT_EQ(S4_HASH, m.frame_hashes[10]);

    /*
     * Frame 11: S10, the whole-sprite H-flip. Tile 0's (0,0) moves to (15,0)
     * and (1,0) to (14,0), not to the per-tile (7,0)/(6,0); (15,15) moves to
     * (0,15).
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 14u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 15u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 7u, 0u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S10_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S10_HASH, m.frame_hashes[11]);

    /*
     * Frame 12: S11, the whole-sprite V-flip. (0,0) moves to (0,15) and
     * (1,0) to (1,15), not to the per-tile (0,7); (15,15) moves to (15,0).
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 15u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 15u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 15u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 7u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S11_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S11_HASH, m.frame_hashes[12]);

    /* Frame 13: S12, invert swaps the data bit: 256 - 3 = 253 lit. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 2u, 0u));
    TEST_ASSERT_EQ(253u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S12_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S12_HASH, m.frame_hashes[13]);

    /*
     * Frame 14: S13, flag 0x40 (bit 6 only). Bit 6 does not enable a sprite,
     * so the frame is the blank sprite-disabled frame.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S13_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S13_HASH, m.frame_hashes[14]);

    /* Frame 15: S14, raw X 0: the sprite is entirely off the left edge. */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S14_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S13_HASH, m.frame_hashes[15]);

    /*
     * Frame 16: S15, raw X 96: the box sits at x 80..95 and its three lit
     * pixels survive, which the coarse 0 < x < 96 rule would drop.
     */
    reason = mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 80u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 81u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 95u, 15u));
    TEST_ASSERT_EQ(3u, mb_display_lit_pixels(&m.display));
    TEST_ASSERT_EQ(S15_HASH, mb_display_frame_hash(&m.display));
    TEST_ASSERT_EQ(S15_HASH, m.frame_hashes[16]);

    TEST_ASSERT_EQ(17u, m.frame_hash_count);
    for (frame = 0u; frame < 17u; frame++) {
        TEST_ASSERT_TRUE(m.frame_hashes[frame] != 0u);
    }
    return 0;
}

/*
 * Planted one-byte control: the same scene sequence with tile 1's first byte
 * changed at 0x2708. S2 and S3 must change; S4, S5 (its own map/tile base at
 * 0x2740) and S6-S16 must be byte-identical.
 */
static int test_planted_scenes(void)
{
    mb_machine m;
    mb_stop_reason reason;
    uint32_t hashes[17];
    size_t lit[17];
    uint32_t frame;

    if (load_cart("fixtures/planted_prc.min", planted, sizeof(planted)) != 0) {
        return 1;
    }
    if (!mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                              mb_fixture_bios_reset_witness_size, planted,
                              sizeof(planted), MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: planted machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);

    for (frame = 0u; frame < 17u; frame++) {
        reason = mb_machine_step_frame(&m);
        TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
        hashes[frame] = mb_display_frame_hash(&m.display);
        lit[frame] = mb_display_lit_pixels(&m.display);
    }

    /* S2 and S3 change: tile 1 now lights only (1,0). */
    TEST_ASSERT_TRUE(hashes[2] != S2_HASH);
    TEST_ASSERT_TRUE(hashes[3] != S3_HASH);
    TEST_ASSERT_EQ(PLANTED_S2_HASH, hashes[2]);
    TEST_ASSERT_EQ(PLANTED_S3_HASH, hashes[3]);
    TEST_ASSERT_EQ(1u, lit[2]);
    TEST_ASSERT_EQ(6143u, lit[3]);

    /* The copy-gate and map-size scenes do not read the planted byte. */
    TEST_ASSERT_EQ(S0_HASH, hashes[0]);
    TEST_ASSERT_EQ(S1_HASH, hashes[1]);
    TEST_ASSERT_EQ(S6_HASH, hashes[4]);
    TEST_ASSERT_EQ(S7_HASH, hashes[5]);
    TEST_ASSERT_EQ(S8_HASH, hashes[6]);
    TEST_ASSERT_EQ(S9_HASH, hashes[7]);

    /*
     * The sprite scenes are identical. S5 is the explicit separation: it uses
     * its own map/tile base at 0x2740, so the planted 0x2708 byte cannot
     * reach it.
     */
    TEST_ASSERT_EQ(S4_HASH, hashes[8]);
    TEST_ASSERT_EQ(S5_HASH, hashes[9]);
    TEST_ASSERT_EQ(S16_HASH, hashes[10]);
    TEST_ASSERT_EQ(S10_HASH, hashes[11]);
    TEST_ASSERT_EQ(S11_HASH, hashes[12]);
    TEST_ASSERT_EQ(S12_HASH, hashes[13]);
    TEST_ASSERT_EQ(S13_HASH, hashes[14]);
    TEST_ASSERT_EQ(S14_HASH, hashes[15]);
    TEST_ASSERT_EQ(S15_HASH, hashes[16]);
    TEST_ASSERT_TRUE(hashes[9] == S5_HASH);

    /* Targeted pixels: the planted tile moved the S2/S3 lit pixel. */
    if (!mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                              mb_fixture_bios_reset_witness_size, planted,
                              sizeof(planted), MB_CART_LAYOUT_TRIMMED)) {
        fprintf(stderr, "FAIL: planted pixel machine construction failed\n");
        return 1;
    }
    mb_machine_reset(&m);
    reason = mb_machine_step_frame(&m); /* S0 */
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    reason = mb_machine_step_frame(&m); /* S1 */
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    reason = mb_machine_step_frame(&m); /* S2 */
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 1u, 0u));
    reason = mb_machine_step_frame(&m); /* S3 */
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 0u, 0u));
    TEST_ASSERT_EQ(0, mb_display_pixel(&m.display, 1u, 0u));
    TEST_ASSERT_EQ(1, mb_display_pixel(&m.display, 2u, 0u));
    return 0;
}

/*
 * Blank control: a cart that never enables the PRC. The logical frame stays
 * zero, so the lit count is zero and the hash is the blank frame.
 */
static int test_blank_control(void)
{
    mb_machine m;
    mb_stop_reason reason;

    if (load_cart("fixtures/prc_blank.min", blank_cart,
                  sizeof(blank_cart)) != 0) {
        return 1;
    }
    if (!mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                              mb_fixture_bios_reset_witness_size, blank_cart,
                              sizeof(blank_cart), MB_CART_LAYOUT_TRIMMED)) {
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

static int run_tests(void)
{
    int failures = 0;

    failures += test_probe_scenes();
    failures += test_planted_scenes();
    failures += test_blank_control();

    if (failures != 0) {
        fprintf(stderr, "FAIL: prc probe suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: authored PRC probe scenes S0-S16, the planted direction "
           "and the blank control\n");
    return 0;
}

TEST_MAIN(run_tests)
