/*
 * Handoff contract test.
 *
 * The authored BIOS fixture reaches the $2102 cartridge handoff from reset.
 * This binary is the one unit test that reads a tracked fixture file; it
 * loads fixtures/bios_handoff.bin, proves the structural stock identity
 * checks pass, proves the relative delay loop exits instead of branching to
 * itself, proves the latch survives until reset and is cleared by reset, and
 * proves a fast-boot machine never latches.
 *
 * Paths are relative to the repository root; tests/run_tests.sh changes to
 * the root before running.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/boot.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

#define MB_HANDOFF_BIOS_FIXTURE "fixtures/bios_handoff.bin"

/* Cycles from reset through the JRL: LD IX (3) + 2x DEC (2 each) + 2x JRS
 * (2 each) + JRL (3). */
#define MB_HANDOFF_CYCLES 14u

static int load_file(const char *path, uint8_t *buffer, size_t capacity,
                     size_t *out_len)
{
    FILE *file = fopen(path, "rb");
    long end;
    size_t length;
    size_t count;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot size %s\n", path);
        return 1;
    }
    end = ftell(file);
    if (end < 0 || (size_t)end > capacity ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: %s is longer than %lu bytes\n", path,
                (unsigned long)capacity);
        return 1;
    }
    length = (size_t)end;
    count = fread(buffer, 1u, length, file);
    if (count != length || ferror(file) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        return 1;
    }
    fclose(file);
    *out_len = count;
    return 0;
}

/* Load the authored BIOS and construct a trimmed machine with a zero cart. */
static int prepare(mb_machine *m, uint8_t *bios, size_t *bios_len)
{
    static uint8_t cart[MB_CART_SIZE];

    if (load_file(MB_HANDOFF_BIOS_FIXTURE, bios, MB_BIOS_SIZE, bios_len) != 0) {
        return 1;
    }
    memset(cart, 0, sizeof(cart));
    TEST_ASSERT_TRUE(mb_machine_init_cart(m, bios, *bios_len, cart,
                                          sizeof(cart),
                                          MB_CART_LAYOUT_TRIMMED));
    return 0;
}

/* The fixture passes the declared structural stock identity checks. */
static int test_identity(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_bios_identity_detail detail;

    if (load_file(MB_HANDOFF_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_SIZE, bios_len);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, bios_len, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(detail.nintendo_ok);
    /*
     * The discriminator sits at the declared offset. The identity check above
     * already compares the full sequence; assert the leading byte here so the
     * test proves the offset without spelling the private signature literal.
     */
    TEST_ASSERT_EQ(0x4Eu, bios[MB_BIOS_DISCRIMINATOR_OFFSET]);
    return 0;
}

/* The authored BIOS reaches $2102; the delay loop exits rather than loops. */
static int test_reaches_handoff(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.budget = 20u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&m));

    TEST_ASSERT_TRUE(m.handoff.reached);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.handoff.instr_pc);
    TEST_ASSERT_EQ(MB_HANDOFF_CYCLES, m.handoff.cycles);
    /*
     * DEC IX ran twice (IX started at 2). Under the retired post-instruction
     * base the JRS would target itself at 0x009E and IX would stay at 1.
     */
    TEST_ASSERT_EQ(0u, m.cpu.ix);
    return 0;
}

/* Reset clears the latch and a second run latches it again. */
static int test_reset_clears_latch(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.budget = 20u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_TRUE(m.handoff.reached);

    mb_machine_reset(&m);
    TEST_ASSERT_TRUE(!m.handoff.reached);
    TEST_ASSERT_EQ(0u, m.handoff.cycles);
    TEST_ASSERT_EQ(0u, m.handoff.instr_pc);

    m.budget = 20u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_TRUE(m.handoff.reached);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.handoff.instr_pc);
    TEST_ASSERT_EQ(MB_HANDOFF_CYCLES, m.handoff.cycles);
    return 0;
}

/* Fast boot enters $2102 directly and must never latch a handoff. */
static int test_fast_boot_never_latches(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_set_boot_mode(&m, MB_BOOT_FAST);
    mb_machine_fast_boot(&m);
    m.budget = 20u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_TRUE(!m.handoff.reached);
    return 0;
}

int main(void)
{
    int failures = 0;

    failures += test_identity();
    failures += test_reaches_handoff();
    failures += test_reset_clears_latch();
    failures += test_fast_boot_never_latches();

    if (failures != 0) {
        fprintf(stderr, "FAIL: handoff suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: authored handoff identity, latch, reset clear and fast-boot "
           "negative\n");
    return 0;
}
