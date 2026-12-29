/*
 * Integration test: fixture binaries, C mirrors and per-instance machine state.
 *
 * This is the only test allowed to read the tracked fixture files. It proves
 * three contracts that the in-memory tests cannot:
 *
 *   1. fixtures/bios_reset_witness.bin and fixtures/reset_witness.min match
 *      the byte-for-byte C mirror in fixtures/reset_witness_bytes.c. Drift
 *      fails at the first differing offset with expected and actual bytes.
 *   2. The loaded witness reaches the marker at 0x21FF with 0xA5 in exactly
 *      44 declared bus cycles.
 *   3. Two machine instances own independent RAM and register-window storage:
 *      mutating one instance leaves the other unchanged, and both produce the
 *      same witness result. Comparing results alone would not prove this.
 *
 * Paths are relative to the repository root; tests/run_tests.sh changes to
 * the root before running.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/cart.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/report.h"
#include "test.h"

#define MB_BIOS_FIXTURE "fixtures/bios_reset_witness.bin"
#define MB_WITNESS_FIXTURE "fixtures/reset_witness.min"
#define MB_PLAY_SCENE_FIXTURE "fixtures/play_scene.min"
#define MB_FULL_CART_FIXTURE "fixtures/cart_layout_full.min"
#define MB_STOCK_BIOS_FIXTURE "fixtures/bios_stock_shaped.bin"
#define MB_FREEBIOS_FIXTURE "fixtures/freebios_like.bin"
#define MB_BUDGET_BIOS_FIXTURE "fixtures/bios_budget_loop.bin"
#define MB_DD_PATH_BIOS_FIXTURE "fixtures/bios_dd_path.bin"
#define MB_DELAY_LOOP_BIOS_FIXTURE "fixtures/bios_delay_loop.bin"
#define MB_ILLEGAL_CART_FIXTURE "fixtures/planted_illegal_access.min"

/* The full-layout image is file-scope so no test builds a 512 KiB frame. */
static uint8_t full_cart[MB_RETAIL_CART_SIZE];

/* The authored scene is 1024 bytes: header, EEPROM scene code and tiles. */
#define MB_PLAY_SCENE_SIZE 1024u

/* The byte-for-byte C mirror of both fixture images. */
extern const size_t mb_fixture_bios_reset_witness_size;
extern const size_t mb_fixture_reset_witness_size;
extern const size_t mb_fixture_play_scene_size;
extern const size_t mb_fixture_bios_stock_shaped_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern uint8_t mb_fixture_reset_witness[];
extern uint8_t mb_fixture_play_scene[];
extern uint8_t mb_fixture_bios_stock_shaped[];

/*
 * Read a file into a fixed buffer and return its exact length. A file longer
 * than capacity is rejected instead of silently truncated.
 */
static int load_file(const char *path, uint8_t *buffer, size_t capacity,
                     size_t *out_len)
{
    FILE *file = fopen(path, "rb");
    size_t count;
    int extra;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    count = fread(buffer, 1u, capacity, file);
    if (ferror(file) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        return 1;
    }
    extra = fgetc(file);
    fclose(file);
    if (extra != EOF) {
        fprintf(stderr, "FAIL: %s is longer than %lu bytes\n", path,
                (unsigned long)capacity);
        return 1;
    }
    *out_len = count;
    return 0;
}

/* Compare two byte images and report the first differing offset. */
static int compare_bytes(const char *label, const uint8_t *expected,
                         size_t expected_len, const uint8_t *actual,
                         size_t actual_len)
{
    size_t i;

    if (expected_len != actual_len) {
        fprintf(stderr, "FAIL: %s length is %lu bytes; expected %lu\n", label,
                (unsigned long)actual_len, (unsigned long)expected_len);
        return 1;
    }
    for (i = 0u; i < expected_len; i++) {
        if (expected[i] != actual[i]) {
            fprintf(stderr,
                    "FAIL: %s differs at offset 0x%04lX: expected 0x%02X, "
                    "got 0x%02X\n",
                    label, (unsigned long)i, (unsigned)expected[i],
                    (unsigned)actual[i]);
            return 1;
        }
    }
    return 0;
}

/* Read a tmpfile back into a fixed buffer. */
static int read_document(FILE *file, char *buffer, size_t capacity)
{
    size_t count;

    if (fseek(file, 0L, SEEK_SET) != 0) {
        return -1;
    }
    count = fread(buffer, 1u, capacity - 1u, file);
    if (ferror(file) != 0) {
        return -1;
    }
    buffer[count] = '\0';
    return 0;
}

/* The tracked binaries and the C mirror must not drift. */
static int test_fixture_mirrors(void){
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    size_t bios_len = 0u;
    size_t cart_len = 0u;

    if (load_file(MB_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) != 0) {
        return 1;
    }
    if (compare_bytes("BIOS binary vs C mirror",
                      mb_fixture_bios_reset_witness,
                      mb_fixture_bios_reset_witness_size, bios, bios_len) !=
        0) {
        return 1;
    }

    if (load_file(MB_WITNESS_FIXTURE, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (compare_bytes("cartridge binary vs C mirror",
                      mb_fixture_reset_witness,
                      mb_fixture_reset_witness_size, cart, cart_len) != 0) {
        return 1;
    }
    return 0;
}

/*
 * The authored 1024-byte scene and its C mirror must not drift. The scene is
 * larger than the Phase 1 cartridge window, so it is loaded into a local
 * 1024-byte buffer rather than the MB_CART_SIZE buffer. The marker cell at
 * cartridge offset 0xFF must stay clear: this scene is not the marker witness.
 */
static int test_play_scene_mirror(void)
{
    uint8_t scene[MB_PLAY_SCENE_SIZE];
    size_t scene_len = 0u;

    if (load_file(MB_PLAY_SCENE_FIXTURE, scene, sizeof(scene), &scene_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_PLAY_SCENE_SIZE, scene_len);
    TEST_ASSERT_EQ(MB_PLAY_SCENE_SIZE, mb_fixture_play_scene_size);
    if (compare_bytes("play_scene binary vs C mirror", mb_fixture_play_scene,
                      mb_fixture_play_scene_size, scene, scene_len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0x00, scene[0xFF]);
    return 0;
}

/* Load both fixture files and run one witness machine to completion. */
static int run_witness(mb_machine *m, uint8_t *bios, uint8_t *cart)
{
    size_t bios_len = 0u;
    size_t cart_len = 0u;

    if (load_file(MB_BIOS_FIXTURE, bios, MB_BIOS_SIZE, &bios_len) != 0) {
        return 1;
    }
    if (bios_len != MB_BIOS_SIZE) {
        fprintf(stderr, "FAIL: BIOS is %lu bytes; expected %lu\n",
                (unsigned long)bios_len, (unsigned long)MB_BIOS_SIZE);
        return 1;
    }
    if (load_file(MB_WITNESS_FIXTURE, cart, MB_CART_SIZE, &cart_len) != 0) {
        return 1;
    }
    if (cart_len != MB_CART_SIZE) {
        fprintf(stderr, "FAIL: cartridge is %lu bytes; expected %lu\n",
                (unsigned long)cart_len, (unsigned long)MB_CART_SIZE);
        return 1;
    }

    mb_machine_init(m, bios, cart);
    mb_machine_reset(m);
    (void)mb_machine_run(m);
    return 0;
}

/* The loaded witness must report 0xA5 at 0x21FF in exactly 44 cycles. */
static int test_witness_outcome(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;

    if (run_witness(&m, bios, cart) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, m.fault.reason);
    TEST_ASSERT_TRUE(m.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, m.bus.marker_addr);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);
    TEST_ASSERT_EQ(44, m.fault.cycles);
    TEST_ASSERT_EQ(44, m.cpu.cycles);
    return 0;
}

/*
 * Each machine owns its RAM and register-window arrays. Mutating one
 * instance must leave the other untouched, and both must still produce the
 * same witness result. If the arrays were shared globals, the mutation would
 * leak across instances even though the final marker outcome is equal.
 */
static int test_independent_instances(void)
{
    uint8_t bios_a[MB_BIOS_SIZE];
    uint8_t cart_a[MB_CART_SIZE];
    uint8_t bios_b[MB_BIOS_SIZE];
    uint8_t cart_b[MB_CART_SIZE];
    mb_machine a;
    mb_machine b;
    uint8_t value = 0u;

    if (run_witness(&a, bios_a, cart_a) != 0) {
        return 1;
    }
    if (run_witness(&b, bios_b, cart_b) != 0) {
        return 1;
    }

    /* Both instances produce the same witness result before the mutation. */
    TEST_ASSERT_EQ(a.fault.reason, b.fault.reason);
    TEST_ASSERT_EQ(a.bus.marker_addr, b.bus.marker_addr);
    TEST_ASSERT_EQ(a.bus.marker_value, b.bus.marker_value);
    TEST_ASSERT_EQ(a.fault.cycles, b.fault.cycles);

    /* Mutate instance A's RAM byte at 0x1000 and register byte at 0x2000. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&a.bus, MB_RAM_BASE, 0x5Au));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&a.bus, MB_REG_BASE, 0x3Cu));
    TEST_ASSERT_EQ(0x5A, a.ram[0]);
    TEST_ASSERT_EQ(0x3C, a.regs[0]);

    /* Instance B's corresponding storage must be unchanged. */
    TEST_ASSERT_EQ(0x00, b.ram[0]);
    TEST_ASSERT_EQ(0x00, b.regs[0]);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&b.bus, MB_RAM_BASE, &value));
    TEST_ASSERT_EQ(0x00, value);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&b.bus, MB_REG_BASE, &value));
    TEST_ASSERT_EQ(0x00, value);

    /* And instance B's result is still identical to A's. */
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, b.fault.reason);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, b.bus.marker_addr);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, b.bus.marker_value);
    TEST_ASSERT_EQ(44, b.fault.cycles);
    return 0;
}

/*
 * The explicit trimmed layout keeps the v0.1 authored witness byte-identical
 * and reports cart_layout trimmed in the JSON document.
 */
static int test_trimmed_layout_report(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    FILE *file;
    char json[4096];
    size_t bios_len = 0u;
    size_t cart_len = 0u;

    if (load_file(MB_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) != 0) {
        return 1;
    }
    if (load_file(MB_WITNESS_FIXTURE, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_SIZE, bios_len);
    TEST_ASSERT_EQ(MB_CART_SIZE, cart_len);

    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, bios, bios_len, cart, cart_len,
                                          MB_CART_LAYOUT_TRIMMED));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED, m.cart_layout);

    mb_machine_reset(&m);
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, m.fault.reason);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read trimmed layout document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"cart_layout\": \"trimmed\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"pass\"") != NULL);
    return 0;
}

/*
 * A refused image emits a fixed-schema document even though no machine ran.
 * The runner-level exit-2 path is exercised by the plan's automated verify;
 * this pins the document shape at the formatter boundary.
 */
static int test_refusal_document(void)
{
    FILE *file;
    char json[1024];

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_refusal_json(MB_CART_LOAD_TOO_SMALL, MB_CART_LAYOUT_AUTO,
                           MB_BOOT_AUTHORED, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read refusal document\n");
        return 1;
    }
    fclose(file);

    {
        /*
         * Derive the expectation from the macro, never a literal: a schema
         * bump must not leave this assertion pinned to a stale version.
         */
        char schema[32];

        snprintf(schema, sizeof(schema), "\"schema\": %d",
                 MB_JSON_SCHEMA_VERSION);
        TEST_ASSERT_TRUE(strstr(json, schema) != NULL);
    }
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"refused\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"too_small\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"cart_layout\": \"auto\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"boot_mode\": \"authored\"") != NULL);
    return 0;
}

/*
 * The v0.1 authored path is pinned independently of the retail path: the
 * fixture still matches its C mirror, the clean witness reaches 0xA5 in 44
 * cycles, and the machine reports the authored policy with zero retail
 * counters.
 */
static int test_authored_witness_unchanged(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    size_t cart_len = 0u;
    mb_machine m;

    if (load_file(MB_WITNESS_FIXTURE, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (compare_bytes("authored witness binary vs C mirror",
                      mb_fixture_reset_witness,
                      mb_fixture_reset_witness_size, cart, cart_len) != 0) {
        return 1;
    }
    if (run_witness(&m, bios, cart) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, m.fault.reason);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);
    TEST_ASSERT_EQ(44, m.cpu.cycles);
    TEST_ASSERT_EQ(MB_CART_LAYOUT_TRIMMED, m.cart_layout);
    TEST_ASSERT_TRUE(m.bus.cart_writes_fault);
    TEST_ASSERT_EQ(0u, m.bus.cart_writes);
    TEST_ASSERT_EQ(0u, m.unmodeled_reads);
    return 0;
}

/* The tracked stock-shaped BIOS and its C mirror must not drift. */
static int test_bios_stock_mirror(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    size_t len = 0u;

    if (load_file(MB_STOCK_BIOS_FIXTURE, bios, sizeof(bios), &len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, len);
    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, mb_fixture_bios_stock_shaped_size);
    return compare_bytes("stock BIOS binary vs C mirror",
                         mb_fixture_bios_stock_shaped,
                         mb_fixture_bios_stock_shaped_size, bios, len);
}

/* The three BIOS-shaped fixtures exercise every identity discriminator. */
static int test_bios_identity_fixtures(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    size_t len = 0u;
    mb_bios_identity_detail detail;

    if (load_file(MB_STOCK_BIOS_FIXTURE, bios, sizeof(bios), &len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, len, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(detail.nintendo_ok);

    if (load_file(MB_FREEBIOS_FIXTURE, bios, sizeof(bios), &len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR,
                   mb_bios_check_identity(bios, len, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(!detail.nintendo_ok);

    if (load_file(MB_BUDGET_BIOS_FIXTURE, bios, sizeof(bios), &len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, len, &detail));
    return 0;
}

/*
 * A stock run with the stock-shaped fixture and a full cartridge resolves
 * cart_layout full, records result stock and stops at a fixed first fault.
 */
static int test_stock_first_fault(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    mb_machine m;
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;
    mb_bios_identity_detail detail;
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    FILE *file;
    char json[4096];

    if (load_file(MB_STOCK_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) != 0) {
        return 1;
    }
    if (load_file(MB_FULL_CART_FIXTURE, full_cart, sizeof(full_cart),
                  &cart_len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   mb_cart_validate_for_boot(full_cart, cart_len,
                                             MB_CART_LAYOUT_AUTO,
                                             MB_BOOT_STOCK, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, bios_len, &detail));

    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, bios, bios_len, full_cart,
                                          cart_len, resolved));
    mb_machine_set_boot_mode(&m, MB_BOOT_STOCK);
    mb_machine_set_bios_identity(&m, &detail);
    mb_machine_reset(&m);
    (void)mb_machine_run(&m);

    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, m.fault.reason);
    TEST_ASSERT_EQ(MB_FAULT_UNSUPPORTED, m.fault.kind);
    TEST_ASSERT_EQ(MB_BIOS_RESET_WORD, m.fault.instr_pc);
    TEST_ASSERT_EQ(0xFE, m.fault.opcode[0]);
    TEST_ASSERT_EQ(m.fault.regs.cb, m.fault.code_bank);
    TEST_ASSERT_TRUE(m.fault.step_index > 0u);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "fault") == 0);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read stock fault document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"cart_layout\": \"full\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"boot_mode\": \"stock\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"stock\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"fault\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"fault_kind\": \"unsupported\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"step_index\":") != NULL);
    return 0;
}

/*
 * The authored BIOS-path fixture executes the D0-DF family and 9F, then runs
 * through its NOP padding and the zero cartridge to an unmapped fetch. The
 * first fault is therefore an illegal fetch at 0x2200, not unsupported_opcode
 * at 0x9F: the full first-byte set reaches the end of the authored image. The
 * tracked fixture is the CI signal; the real BIOS stays local-only.
 */
static int test_bios_dd_path_first_fault(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_bios_identity_detail detail;
    size_t bios_len = 0u;

    if (load_file(MB_DD_PATH_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, bios_len);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, bios_len, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(detail.nintendo_ok);
    /* A regression that removes the D0-DF family fails at the expected cell. */
    TEST_ASSERT_EQ(0xDDu, bios[0x009Fu]);

    memset(cart, 0, sizeof(cart));
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, bios_len, cart,
                                           sizeof(cart)));
    mb_machine_reset(&m);
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_EQ(0x2200u, m.fault.instr_pc);
    TEST_ASSERT_TRUE(m.fault.is_fetch);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_EQ(0x2200u, m.fault.address);
    TEST_ASSERT_EQ(0x2200u, m.fault.effective_address);
    TEST_ASSERT_EQ(0u, m.fault.opcode_len);
    TEST_ASSERT_EQ(0x01u, m.fault.code_bank);
    return 0;
}

/*
 * The authored delay-loop BIOS follows the researched first-fault sequence:
 * the D0-DF stores, LD SC, LD SP, the CE page-register loads, the CF 16-bit
 * transfers and CARL, then a long DEC IX / JRS NZ loop at 0x0AB9/0x0ABA.
 * A bounded budget must stop inside that loop, never on an unsupported
 * opcode, and a ten-times-larger budget must stay in the same loop.
 */
static int test_bios_delay_loop_stops_at_budget(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_bios_identity_detail detail;
    size_t bios_len = 0u;

    if (load_file(MB_DELAY_LOOP_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_EQ((size_t)MB_BIOS_SIZE, bios_len);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, bios_len, &detail));
    TEST_ASSERT_TRUE(detail.checked);
    TEST_ASSERT_TRUE(detail.size_ok);
    TEST_ASSERT_TRUE(detail.vector_ok);
    TEST_ASSERT_TRUE(detail.nintendo_ok);
    /* A regression that removes CE/CF or 9F/F2 stops before the loop. */
    TEST_ASSERT_EQ(0xCEu, bios[0x017Cu]);
    TEST_ASSERT_EQ(0x9Au, bios[0x0AB9u]);

    memset(cart, 0, sizeof(cart));
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, bios_len, cart,
                                           sizeof(cart)));
    mb_machine_reset(&m);
    m.budget = 1000u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.instr_pc == 0x0AB9u ||
                     m.fault.instr_pc == 0x0ABAu);

    mb_machine_reset(&m);
    m.budget = 10000u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.instr_pc == 0x0AB9u ||
                     m.fault.instr_pc == 0x0ABAu);
    return 0;
}

/* The budget-loop BIOS reaches cycle_budget_exhausted under a small budget. */
static int test_stock_budget_loop(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    mb_machine m;
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;
    mb_bios_identity_detail detail;
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    FILE *file;
    char json[4096];

    if (load_file(MB_BUDGET_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) != 0) {
        return 1;
    }
    if (load_file(MB_FULL_CART_FIXTURE, full_cart, sizeof(full_cart),
                  &cart_len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   mb_cart_validate_for_boot(full_cart, cart_len,
                                             MB_CART_LAYOUT_AUTO,
                                             MB_BOOT_STOCK, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_STOCK,
                   mb_bios_check_identity(bios, bios_len, &detail));
    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, bios, bios_len, full_cart,
                                          cart_len, resolved));
    mb_machine_set_boot_mode(&m, MB_BOOT_STOCK);
    mb_machine_set_bios_identity(&m, &detail);
    mb_machine_reset(&m);
    m.budget = 200u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    /* A budget stop reports stopped/none, never fault. */
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "stopped") == 0);
    TEST_ASSERT_EQ(MB_FAULT_NONE, m.fault.kind);
    TEST_ASSERT_TRUE(!m.fault.has_effective_address);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read budget document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"stopped\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"fault_kind\": \"none\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"effective_address\"") == NULL);
    return 0;
}

/*
 * A fast run on a full cartridge with no BIOS is not refused and reports a
 * first fault with boot_mode fast and an unknown identity.
 */
static int test_fast_full_cart(void)
{
    mb_machine m;
    mb_cart_layout resolved = MB_CART_LAYOUT_UNKNOWN;
    size_t cart_len = 0u;
    FILE *file;
    char json[4096];

    if (load_file(MB_FULL_CART_FIXTURE, full_cart, sizeof(full_cart),
                  &cart_len) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_CART_LOAD_OK,
                   mb_cart_validate_for_boot(full_cart, cart_len,
                                             MB_CART_LAYOUT_AUTO,
                                             MB_BOOT_FAST, &resolved));
    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, resolved);
    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, mb_fixture_bios_reset_witness,
                                          mb_fixture_bios_reset_witness_size,
                                          full_cart, cart_len, resolved));
    mb_machine_set_boot_mode(&m, MB_BOOT_FAST);
    mb_machine_fast_boot(&m);
    TEST_ASSERT_TRUE(!m.bios_identity.checked);
    TEST_ASSERT_EQ(MB_BIOS_IDENTITY_UNKNOWN, m.bios_identity.result);
    (void)mb_machine_run(&m);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "fault") == 0);
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, m.fault.reason);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.fault.instr_pc);
    TEST_ASSERT_EQ(1u, m.fault.opcode_len);
    TEST_ASSERT_EQ(0x7Cu, m.fault.opcode[0]);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read fast full-cart document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"boot_mode\": \"fast\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"refused\"") == NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"unknown\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"checked\": false") != NULL);
    return 0;
}

/* The boot-refusal document reads its booleans from the stored detail. */
static int test_boot_refusal_documents(void)
{
    FILE *file;
    char json[2048];
    mb_bios_identity_detail detail;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_boot_refusal_json("bios_required", MB_CART_LAYOUT_AUTO,
                                MB_BOOT_STOCK, NULL, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read bios_required document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"refused\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"bios_required\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"boot_mode\": \"stock\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"checked\": false") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"unknown\"") != NULL);

    memset(&detail, 0, sizeof(detail));
    detail.checked = true;
    detail.size_ok = true;
    detail.vector_ok = true;
    detail.nintendo_ok = false;
    detail.result = MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR;
    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_boot_refusal_json("bios_not_stock", MB_CART_LAYOUT_AUTO,
                                MB_BOOT_STOCK, &detail, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read bios_not_stock document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"bios_not_stock\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"checked\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"missing_nintendo\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"size_ok\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"vector_ok\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"nintendo_ok\": false") != NULL);
    return 0;
}

/*
 * The extended first-fault context: an illegal data access carries the code
 * bank and the composed 24-bit effective address in both the machine fault
 * and the report.
 */
static int test_illegal_effective_address(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    FILE *file;
    char json[4096];

    if (load_file(MB_BIOS_FIXTURE, bios, sizeof(bios), &bios_len) != 0) {
        return 1;
    }
    if (load_file(MB_ILLEGAL_CART_FIXTURE, cart, sizeof(cart), &cart_len) !=
        0) {
        return 1;
    }
    TEST_ASSERT_TRUE(mb_machine_init_cart(&m, bios, bios_len, cart, cart_len,
                                          MB_CART_LAYOUT_TRIMMED));
    mb_machine_reset(&m);
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_TRUE(m.fault.has_effective_address);
    TEST_ASSERT_TRUE(!m.fault.is_fetch);
    TEST_ASSERT_EQ(0x2200, m.fault.address);
    TEST_ASSERT_EQ(0x2200u, m.fault.effective_address);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read effective-address document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"code_bank\":") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"address_hex\": \"0x2200\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"effective_address\":") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"effective_address_hex\": \"0x002200\"") !=
                     NULL);
    return 0;
}

/*
 * WR-01 regression: EP=0x02, CB=0x01 and HL=0xFF00 make LD [HL],A fault at
 * the already-composed data address 0x02FF00. The effective address must keep
 * the page byte; ORing the code bank into it would report 0x03FF00.
 */
static int test_data_fault_keeps_composed_page(void)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    cart[0] = 0x68u;  /* LD [HL],A */
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, sizeof(bios), cart,
                                           sizeof(cart)));
    mb_machine_reset(&m);
    m.cpu.pc = MB_CART_BASE;
    m.cpu.cb = 0x01u;
    m.cpu.ep = 0x02u;
    m.cpu.h = 0xFFu;
    m.cpu.l = 0x00u;
    m.cpu.a = 0x5Au;

    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_TRUE(m.fault.has_effective_address);
    TEST_ASSERT_TRUE(!m.fault.is_fetch);
    TEST_ASSERT_EQ(0x02FF00u, m.fault.address);
    TEST_ASSERT_EQ(0x02FF00u, m.fault.effective_address);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read page-byte document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"address_hex\": \"0x02FF00\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json,
                            "\"effective_address_hex\": \"0x02FF00\"") !=
                     NULL);
    return 0;
}

/*
 * A fetch fault at an unmapped 16-bit PC composes the code bank only in the
 * bank area: PC below $8000 is bank 0 and PC at or above $8000 is
 * (CB << 15) | (PC & 0x7FFF). The pre-Phase-5 (CB << 16) | PC formula fails
 * every case here.
 */
static int check_fetch_fault(uint16_t pc, uint8_t cb, uint32_t expected)
{
    static uint8_t bios[MB_BIOS_SIZE];
    static uint8_t cart[MB_CART_SIZE];
    mb_machine m;

    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, bios, sizeof(bios), cart,
                                           sizeof(cart)));
    mb_machine_reset(&m);
    m.cpu.pc = pc;  /* unmapped in the authored/trimmed map */
    m.cpu.cb = cb;

    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_TRUE(m.fault.has_effective_address);
    TEST_ASSERT_TRUE(m.fault.is_fetch);
    TEST_ASSERT_EQ(pc, m.fault.address);
    TEST_ASSERT_EQ(expected, m.fault.effective_address);
    return 0;
}

static int test_fetch_fault_composes_code_bank(void)
{
    /* Common area: bank 0, no bank byte. */
    if (check_fetch_fault(0x3000u, 0x01u, 0x3000u) != 0) {
        return 1;
    }
    /* Bank area: (CB << 15) | PC[14:0]. */
    if (check_fetch_fault(0x8000u, 0x01u, 0x8000u) != 0) {
        return 1;
    }
    if (check_fetch_fault(0x8000u, 0x03u, 0x18000u) != 0) {
        return 1;
    }
    /* The old (CB << 16) | PC formula would report 0x1FFFF here. */
    if (check_fetch_fault(0xFFFFu, 0x01u, 0xFFFFu) != 0) {
        return 1;
    }
    return 0;
}

/*
 * A PC overflow from $FFFF to $0000 does not update CB (manual section
 * 2.3.3). The flat bus covers the whole 16-bit PC space, so a wrong banked
 * formula would fetch outside the region and fault instead of wrapping.
 */
static int test_pc_overflow_keeps_code_bank(void)
{
    static uint8_t flat[0x10000u];
    mb_cpu cpu;
    mb_bus bus;
    mb_fault fault;
    uint32_t cost = 0u;

    memset(flat, 0xFF, sizeof(flat)); /* NOP everywhere. */
    mb_bus_init(&bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, 0u, (uint32_t)sizeof(flat), flat, true));
    mb_cpu_reset(&cpu, 0xFFFFu);
    cpu.cb = 0x01u;
    cpu.nb = 0x02u;

    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE, mb_cpu_step(&cpu, &bus, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x0000u, cpu.pc);
    TEST_ASSERT_EQ(0x01u, cpu.cb);

    memset(&fault, 0, sizeof(fault));
    TEST_ASSERT_EQ(MB_STOP_NONE, mb_cpu_step(&cpu, &bus, &fault, &cost));
    TEST_ASSERT_EQ(2u, cost);
    TEST_ASSERT_EQ(0x0001u, cpu.pc);
    TEST_ASSERT_EQ(0x01u, cpu.cb);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_fixture_mirrors();
    failures += test_play_scene_mirror();
    failures += test_witness_outcome();
    failures += test_independent_instances();
    failures += test_trimmed_layout_report();
    failures += test_refusal_document();
    failures += test_authored_witness_unchanged();
    failures += test_bios_stock_mirror();
    failures += test_bios_identity_fixtures();
    failures += test_stock_first_fault();
    failures += test_bios_dd_path_first_fault();
    failures += test_bios_delay_loop_stops_at_budget();
    failures += test_stock_budget_loop();
    failures += test_fast_full_cart();
    failures += test_boot_refusal_documents();
    failures += test_illegal_effective_address();
    failures += test_data_fault_keeps_composed_page();
    failures += test_fetch_fault_composes_code_bank();
    failures += test_pc_overflow_keeps_code_bank();

    if (failures != 0) {
        fprintf(stderr, "FAIL: runner suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: fixture mirrors, 44-cycle witness, stock identity and "
           "first-fault context\n");
    return 0;
}

TEST_MAIN(run_tests)
