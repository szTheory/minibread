/*
 * BIOS IRQ dispatch stub and cartridge slot test (IRQ-02).
 *
 * The authored BIOS contains the researched dispatch sequence at the
 * vector-0x16 entry: PUSH EP; PUSH BR; EP=0; BR=$20; read $2001; test bit 5;
 * POP BR; POP EP; JRL $2138. The authored full cartridge carries the
 * vector-0x16 slot handler at $2138 (the slot map's ninth six-byte slot).
 *
 * The clean case proves both sides of the stub: the handler observes the
 * interrupted EP=$12 and BR=$34 (the stub restored them before the slot), the
 * handler clears the vector-0x16 factor, and the interrupted wait loop
 * observes EP=$12 and BR=$34 after RETE and writes the $5A pass marker.
 *
 * The planted case patches the stub's POP BR/POP EP to NOP. The handler then
 * observes the stub's temporary EP=0/BR=$20 and the interrupted context is
 * clobbered; the clean pass conditions must not hold.
 *
 * Paths are relative to the repository root; tests/run_tests.sh and the
 * Makefile targets run from the root.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/irq.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/timer256.h"
#include "test.h"

#define MB_IRQ_BIOS_FIXTURE "fixtures/bios_irq_stub.bin"
#define MB_IRQ_CART_FIXTURE "fixtures/cart_irq_stub.min"

/* The CI budget must reach the 1 Hz factor (one declared second is 2,000,016
 * bus cycles; the count bit 7 edge is at half a second). */
#define MB_IRQ_BUDGET 3000000u

/* Stub restore instructions in the authored BIOS image. */
#define MB_IRQ_STUB_POP_BR 0x020Fu
#define MB_IRQ_STUB_POP_EP 0x0210u

/* Cartridge slot for vector 0x16: the ninth even vector's six-byte slot. */
#define MB_IRQ_SLOT16 0x2138u

static uint8_t g_bios[MB_BIOS_SIZE];
static uint8_t g_bios_planted[MB_BIOS_SIZE];
static uint8_t g_cart[MB_RETAIL_CART_SIZE];
static mb_machine g_machine;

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
    if (end < 0 || (size_t)end != capacity ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: %s is not %lu bytes\n", path,
                (unsigned long)capacity);
        return 1;
    }
    length = (size_t)end;
    count = fread(buffer, 1u, length, file);
    fclose(file);
    if (count != length) {
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        return 1;
    }
    *out_len = count;
    return 0;
}

static int load_fixtures(void)
{
    size_t bios_len = 0u;
    size_t cart_len = 0u;

    if (load_file(MB_IRQ_BIOS_FIXTURE, g_bios, sizeof(g_bios), &bios_len) !=
        0) {
        return 1;
    }
    if (load_file(MB_IRQ_CART_FIXTURE, g_cart, sizeof(g_cart), &cart_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_SIZE, bios_len);
    TEST_ASSERT_EQ(MB_RETAIL_CART_SIZE, cart_len);
    return 0;
}

static int setup(uint8_t *bios)
{
    if (!mb_machine_init_cart(&g_machine, bios, MB_BIOS_SIZE, g_cart,
                              MB_RETAIL_CART_SIZE, MB_CART_LAYOUT_FULL)) {
        return 1;
    }
    mb_machine_reset(&g_machine);
    g_machine.budget = (uint64_t)MB_IRQ_BUDGET;
    return 0;
}

/* The fixture carries the declared identity offsets, the vector-0x16 entry,
 * the cart header and the slot address. */
static int test_fixture_shape(void)
{
    if (load_fixtures() != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(0x9Au, (uint16_t)((uint16_t)g_bios[0] |
                                     ((uint16_t)g_bios[1] << 8)));
    TEST_ASSERT_EQ(0x4Eu, g_bios[MB_BIOS_DISCRIMINATOR_OFFSET]);
    /* Vector 0x16 is a 16-bit little-endian word at image offset 0x0016. */
    TEST_ASSERT_EQ(0x0200u, (uint16_t)((uint16_t)g_bios[0x16] |
                                       ((uint16_t)g_bios[0x17] << 8)));
    TEST_ASSERT_EQ(0x4Du, g_cart[MB_CART_HEADER_OFFSET]);
    TEST_ASSERT_EQ(0x4Eu, g_cart[MB_CART_HEADER_OFFSET + 0xA4u]);
    TEST_ASSERT_EQ(0xCEu, g_cart[MB_CART_VECTOR_ADDR]);
    /* The stub's JRL composes the vector-0x16 slot address $2138. */
    TEST_ASSERT_EQ(0xF3u, g_bios[0x0211]);
    TEST_ASSERT_EQ(0x25u, g_bios[0x0212]);
    TEST_ASSERT_EQ(0x1Fu, g_bios[0x0213]);
    /* The $2024 write is at 0x00AB; its operand at 0x00AD is the
     * irq_vectors_enabled producer tools/phase6-handoff.sh reads. */
    TEST_ASSERT_EQ(0xDDu, g_bios[0x00AB]);
    TEST_ASSERT_EQ(0x24u, g_bios[0x00AC]);
    TEST_ASSERT_EQ(0x20u, g_bios[0x00AD]);
    TEST_ASSERT_EQ(MB_IRQ_SLOT16, (uint32_t)(0x0211u + 2u +
                                             (uint16_t)((uint16_t)g_bios[0x0212] |
                                                        ((uint16_t)g_bios[0x0213] << 8))));
    return 0;
}

/* Clean case: the stub restores EP/BR before the slot and after RETE. */
static int test_authored_preservation(void)
{
    if (load_fixtures() != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, setup(g_bios));
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&g_machine));

    /* The handler observed the interrupted EP/BR (the stub restored them). */
    TEST_ASSERT_EQ(0x12u, g_machine.ram[0x0000]);
    TEST_ASSERT_EQ(0x34u, g_machine.ram[0x0001]);
    /* The handler ran and set its pass byte exactly once. */
    TEST_ASSERT_EQ(0xA5u, g_machine.ram[0x0002]);
    TEST_ASSERT_EQ(1u, g_machine.ram[0x0004]);
    /* The interrupted wait loop saw the restored values and passed. */
    TEST_ASSERT_EQ(0x5Au, g_machine.ram[0x0FFF]);
    TEST_ASSERT_EQ(0x12u, g_machine.cpu.ep);
    TEST_ASSERT_EQ(0x34u, g_machine.cpu.br);
    /* The handler cleared the vector-0x16 factor; it is not pending. */
    TEST_ASSERT_TRUE(!mb_irq_pending(&g_machine.irq,
                                     (uint8_t)MB_TIMER256_VECTOR_1HZ));
    /* The authored BIOS waits in place; it never jumps to the cart handoff. */
    TEST_ASSERT_TRUE(!g_machine.handoff.reached);
    return 0;
}

/* Planted case: omitting the stub restore breaks preservation. */
static int test_planted_missing_restore(void)
{
    int clean_passed;

    if (load_fixtures() != 0) {
        return 1;
    }
    memcpy(g_bios_planted, g_bios, sizeof(g_bios_planted));
    g_bios_planted[MB_IRQ_STUB_POP_BR] = 0xFFu; /* POP BR -> NOP */
    g_bios_planted[MB_IRQ_STUB_POP_EP] = 0xFFu; /* POP EP -> NOP */

    TEST_ASSERT_EQ(0, setup(g_bios_planted));
    (void)mb_machine_run(&g_machine);

    clean_passed = g_machine.ram[0x0000] == 0x12u &&
                   g_machine.ram[0x0001] == 0x34u &&
                   g_machine.ram[0x0002] == 0xA5u &&
                   g_machine.ram[0x0FFF] == 0x5Au;
    TEST_ASSERT_TRUE(!clean_passed);
    /* The handler still ran, so the failure is the missing restore, not a
     * failure to dispatch. */
    TEST_ASSERT_EQ(0xA5u, g_machine.ram[0x0002]);
    TEST_ASSERT_EQ(0x00u, g_machine.ram[0x0000]);
    TEST_ASSERT_EQ(0x20u, g_machine.ram[0x0001]);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_fixture_shape();
    failures += test_authored_preservation();
    failures += test_planted_missing_restore();

    if (failures != 0) {
        fprintf(stderr, "FAIL: irq stub suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: BIOS stub EP/BR preservation and the planted missing-restore "
           "negative\n");
    return 0;
}

TEST_MAIN(run_tests)
