/*
 * Boot-mode and boot-aware layout assertions.
 *
 * The fast-boot state is asserted field by field against the declared profile
 * constants, and every layout case builds an in-memory image so the module
 * stays pure. The 512 KiB image is file-scope so the test never creates a
 * large stack frame. The eight-byte discriminator is stored as raw bytes,
 * never as a text literal, so it appears only in the tracked fixtures.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/boot.h"
#include "minibread/cart.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

extern const size_t mb_fixture_bios_reset_witness_size;
extern const size_t mb_fixture_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern uint8_t mb_fixture_reset_witness[];

static uint8_t full_image[MB_RETAIL_CART_SIZE];
static uint8_t trimmed_image[MB_CART_SIZE];

static const uint8_t discriminator[8] = {
    0x4Eu, 0x49u, 0x4Eu, 0x54u, 0x45u, 0x4Eu, 0x44u, 0x4Fu
};

static void plant_header(uint8_t *image, size_t header_offset)
{
    memcpy(image + header_offset +
               (size_t)MB_CART_HEADER_DISCRIMINATOR_OFFSET,
           discriminator, sizeof(discriminator));
}

static void plant_bios_reset_word(uint8_t *bios)
{
    bios[0] = (uint8_t)(MB_BIOS_RESET_WORD & 0xFFu);
    bios[1] = (uint8_t)((MB_BIOS_RESET_WORD >> 8) & 0xFFu);
}

static void plant_bios_discriminator(uint8_t *bios)
{
    memcpy(bios + (size_t)MB_BIOS_DISCRIMINATOR_OFFSET, discriminator,
           sizeof(discriminator));
}

static mb_cart_load_result validate_for(const uint8_t *data, size_t len,
                                        mb_cart_layout requested,
                                        mb_boot_mode boot_mode,
                                        mb_cart_layout *resolved)
{
    *resolved = MB_CART_LAYOUT_UNKNOWN;
    return mb_cart_validate_for_boot(data, len, requested, boot_mode,
                                     resolved);
}

static int test_boot_mode_names(void)
{
    TEST_ASSERT_TRUE(strcmp(mb_boot_mode_name(MB_BOOT_AUTHORED),
                            "authored") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_boot_mode_name(MB_BOOT_STOCK), "stock") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_boot_mode_name(MB_BOOT_FAST), "fast") == 0);
    /* An out-of-range value is still a fixed string, never NULL. */
    TEST_ASSERT_TRUE(mb_boot_mode_name((mb_boot_mode)99) != NULL);
    return 0;
}

static int test_fast_boot_state(void)
{
    mb_machine m;
    size_t i;

    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, mb_fixture_bios_reset_witness_size);
    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                                          mb_fixture_bios_reset_witness_size,
                                          mb_fixture_reset_witness,
                                          mb_fixture_reset_witness_size,
                                          MB_CART_LAYOUT_TRIMMED));
    /* A payload loaded before fast boot must survive, as it survives reset. */
    m.eeprom.data[0] = 0x5Au;
    m.eeprom.data[MB_EEPROM_SIZE - 1u] = 0xA5u;

    mb_machine_set_boot_mode(&m, MB_BOOT_FAST);
    mb_machine_fast_boot(&m);

    TEST_ASSERT_EQ(MB_BOOT_FAST, m.boot_mode);
    TEST_ASSERT_EQ(MB_FAST_BOOT_A, m.cpu.a);
    TEST_ASSERT_EQ(MB_FAST_BOOT_B, m.cpu.b);
    TEST_ASSERT_EQ((uint8_t)(MB_FAST_BOOT_HL & 0xFFu), m.cpu.l);
    TEST_ASSERT_EQ((uint8_t)((MB_FAST_BOOT_HL >> 8) & 0xFFu), m.cpu.h);
    TEST_ASSERT_EQ(0x0000u, m.cpu.ix);
    TEST_ASSERT_EQ(0x0000u, m.cpu.iy);
    TEST_ASSERT_EQ(MB_FAST_BOOT_SP, m.cpu.sp);
    TEST_ASSERT_EQ(MB_FAST_BOOT_BR, m.cpu.br);
    TEST_ASSERT_EQ(MB_FAST_BOOT_SC, m.cpu.sc);
    TEST_ASSERT_EQ(0x00u, m.cpu.cc);
    TEST_ASSERT_EQ(0x00u, m.cpu.nb);
    TEST_ASSERT_EQ(0x00u, m.cpu.cb);
    TEST_ASSERT_EQ(0x00u, m.cpu.ep);
    TEST_ASSERT_EQ(0x00u, m.cpu.xp);
    TEST_ASSERT_EQ(0x00u, m.cpu.yp);
    TEST_ASSERT_EQ(0u, m.cpu.cycles);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.cpu.pc);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.instr_pc);

    /* RAM is cleared; the two PRC bytes carry the declared values. */
    for (i = 0u; i < (size_t)MB_RAM_SIZE; i++) {
        TEST_ASSERT_EQ(0x00, m.ram[i]);
    }
    TEST_ASSERT_EQ(MB_FAST_BOOT_PRC_MODE,
                   m.regs[MB_PRC_MODE_ADDR - MB_REG_BASE]);
    TEST_ASSERT_EQ(MB_FAST_BOOT_PRC_RATE,
                   m.regs[MB_PRC_RATE_ADDR - MB_REG_BASE]);

    /* Run counters and the marker latch start clean. */
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    TEST_ASSERT_EQ(0u, m.bus.cart_writes);
    TEST_ASSERT_EQ(0u, m.unmodeled_reads);
    TEST_ASSERT_EQ(MB_STOP_NONE, m.fault.reason);

    /* The EEPROM array survives fast boot exactly as it survives reset. */
    TEST_ASSERT_EQ(0x5A, m.eeprom.data[0]);
    TEST_ASSERT_EQ(0xA5, m.eeprom.data[MB_EEPROM_SIZE - 1u]);

    /* Fast boot clears any prior identity: it can never report a stock claim. */
    {
        mb_bios_identity_detail prior;

        memset(&prior, 0, sizeof(prior));
        prior.checked = true;
        prior.size_ok = true;
        prior.vector_ok = true;
        prior.nintendo_ok = true;
        prior.result = MB_BIOS_IDENTITY_STOCK;
        mb_machine_set_bios_identity(&m, &prior);
        mb_machine_fast_boot(&m);
        TEST_ASSERT_TRUE(!m.bios_identity.checked);
        TEST_ASSERT_EQ(MB_BIOS_IDENTITY_UNKNOWN, m.bios_identity.result);
    }
    return 0;
}

static int test_bios_identity_names(void)
{
    TEST_ASSERT_TRUE(strcmp(mb_bios_identity_name(MB_BIOS_IDENTITY_UNKNOWN),
                            "unknown") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_bios_identity_name(MB_BIOS_IDENTITY_STOCK),
                            "stock") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_bios_identity_name(MB_BIOS_IDENTITY_BAD_SIZE),
                            "bad_size") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_bios_identity_name(MB_BIOS_IDENTITY_BAD_VECTOR),
                            "bad_vector") == 0);
    TEST_ASSERT_TRUE(
        strcmp(mb_bios_identity_name(
                   MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR),
               "missing_nintendo") == 0);
    TEST_ASSERT_TRUE(mb_bios_identity_name((mb_bios_identity)99) != NULL);
    return 0;
}

static int test_bios_identity_bad_size(void)
{
    uint8_t bios[MB_BIOS_IDENTITY_SIZE];
    mb_bios_identity_detail detail;

    memset(bios, 0, sizeof(bios));
    plant_bios_reset_word(bios);
    plant_bios_discriminator(bios);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_BAD_SIZE,
                   mb_bios_check_identity(bios, sizeof(bios) - 1u, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(!detail.size_ok);
    TEST_ASSERT_TRUE(!detail.vector_ok);
    TEST_ASSERT_TRUE(!detail.nintendo_ok);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_BAD_SIZE, detail.result);
    return 0;
}

static int test_bios_identity_bad_vector(void)
{
    uint8_t bios[MB_BIOS_IDENTITY_SIZE];
    mb_bios_identity_detail detail;

    memset(bios, 0, sizeof(bios));
    plant_bios_discriminator(bios);
    /* The right discriminator but the wrong reset word. */
    bios[0] = 0x10u;
    bios[1] = 0x00u;
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_BAD_VECTOR,
                   mb_bios_check_identity(bios, sizeof(bios), &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(!detail.vector_ok);
    TEST_ASSERT_TRUE(!detail.nintendo_ok);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_BAD_VECTOR, detail.result);
    return 0;
}

static int test_bios_identity_missing_discriminator(void)
{
    uint8_t bios[MB_BIOS_IDENTITY_SIZE];
    mb_bios_identity_detail detail;

    /* The FreeBIOS-like shape: right size and vector, no discriminator. */
    memset(bios, 0, sizeof(bios));
    plant_bios_reset_word(bios);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR,
                   mb_bios_check_identity(bios, sizeof(bios), &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(!detail.nintendo_ok);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR, detail.result);
    return 0;
}

static int test_bios_identity_stock(void)
{
    uint8_t bios[MB_BIOS_IDENTITY_SIZE];
    mb_bios_identity_detail detail;

    memset(bios, 0, sizeof(bios));
    plant_bios_reset_word(bios);
    plant_bios_discriminator(bios);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, sizeof(bios), &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(detail.nintendo_ok);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK, detail.result);
    return 0;
}

static int test_authored_auto_trimmed(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    memset(trimmed_image, 0, sizeof(trimmed_image));
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate_for(trimmed_image, sizeof(trimmed_image),
                                MB_CART_LAYOUT_AUTO, MB_BOOT_AUTHORED,
                                &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED, resolved);
    return 0;
}

static int test_stock_auto_full(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    memset(full_image, 0, sizeof(full_image));
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate_for(full_image, sizeof(full_image),
                                MB_CART_LAYOUT_AUTO, MB_BOOT_STOCK,
                                &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);
    return 0;
}

static int test_stock_auto_refuses_trimmed(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_FULL;

    memset(trimmed_image, 0, sizeof(trimmed_image));
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_EQ(MB_CART_LOAD_MISSING_HEADER,
                   validate_for(trimmed_image, sizeof(trimmed_image),
                                MB_CART_LAYOUT_AUTO, MB_BOOT_STOCK,
                                &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_UNKNOWN, resolved);
    return 0;
}

static int test_fast_auto_both_layouts(void)
{
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;

    memset(full_image, 0, sizeof(full_image));
    plant_header(full_image, (size_t)MB_CART_HEADER_OFFSET);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate_for(full_image, sizeof(full_image),
                                MB_CART_LAYOUT_AUTO, MB_BOOT_FAST,
                                &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);

    memset(trimmed_image, 0, sizeof(trimmed_image));
    plant_header(trimmed_image, 0u);
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   validate_for(trimmed_image, sizeof(trimmed_image),
                                MB_CART_LAYOUT_AUTO, MB_BOOT_FAST,
                                &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED, resolved);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_boot_mode_names();
    failures += test_fast_boot_state();
    failures += test_bios_identity_names();
    failures += test_bios_identity_bad_size();
    failures += test_bios_identity_bad_vector();
    failures += test_bios_identity_missing_discriminator();
    failures += test_bios_identity_stock();
    failures += test_authored_auto_trimmed();
    failures += test_stock_auto_full();
    failures += test_stock_auto_refuses_trimmed();
    failures += test_fast_auto_both_layouts();

    if (failures != 0) {
        fprintf(stderr, "FAIL: boot suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: boot-mode names, fast-boot state and boot-aware layout\n");
    return 0;
}

TEST_MAIN(run_tests)
