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
#include "minibread/report.h"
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

/* Load the authored BIOS and construct a trimmed machine with a given cart. */
static int prepare_with_cart(mb_machine *m, uint8_t *bios, size_t *bios_len,
                             uint8_t *cart, size_t cart_len)
{
    if (load_file(MB_HANDOFF_BIOS_FIXTURE, bios, MB_BIOS_SIZE, bios_len) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(mb_machine_init_cart(m, bios, *bios_len, cart, cart_len,
                                          MB_CART_LAYOUT_TRIMMED));
    return 0;
}

/* Load the authored BIOS and construct a trimmed machine with a zero cart. */
static int prepare(mb_machine *m, uint8_t *bios, size_t *bios_len)
{
    static uint8_t cart[MB_CART_SIZE];

    memset(cart, 0, sizeof(cart));
    return prepare_with_cart(m, bios, bios_len, cart, sizeof(cart));
}

/* Format the machine's JSON report into a caller buffer. */
static int read_report(mb_machine *m, char *buffer, size_t capacity)
{
    FILE *file = tmpfile();
    size_t count;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot create a report file\n");
        return 1;
    }
    mb_report_json(m, file);
    if (fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot rewind the report file\n");
        return 1;
    }
    count = fread(buffer, 1u, capacity - 1u, file);
    if (ferror(file) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read the report file\n");
        return 1;
    }
    buffer[count] = '\0';
    fclose(file);
    return 0;
}

/* Copy the one-line handoff JSON object so a field assertion cannot match the
 * registers object that also carries sp/a/b/br/sc/cb/nb. */
static int handoff_line(const char *json, char *out, size_t capacity)
{
    const char *start = strstr(json, "\"handoff\": {");
    const char *end;
    size_t len;

    if (start == NULL) {
        return -1;
    }
    end = strchr(start, '\n');
    if (end == NULL) {
        return -1;
    }
    len = (size_t)(end - start);
    if (len + 1u > capacity) {
        return -1;
    }
    memcpy(out, start, len);
    out[len] = '\0';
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

/*
 * A stored clock survives the cold boot: handoff puts back the set mark and
 * the seconds, the next frame mirrors the hardware, and an unset record
 * leaves the machine cold.
 */
static int test_clock_restored_at_handoff(void)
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
    TEST_ASSERT_EQ(0x00u, m.regs[0x02] & 0x02u);
    TEST_ASSERT_EQ(0u, m.clock_record[0]);

    mb_machine_restore_clock(&m, 0x030201u);
    mb_machine_reset(&m);
    m.budget = 20u;
    (void)mb_machine_run(&m);
    TEST_ASSERT_EQ(0x02u, m.regs[0x02] & 0x02u);
    TEST_ASSERT_EQ(0x030201u, m.rtc.seconds);

    m.budget = UINT64_MAX;
    m.next_frame_cycle = m.cpu.cycles + 1u;
    m.rtc.seconds = 0x060504u;
    (void)mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(1u, m.clock_record[0]);
    TEST_ASSERT_EQ(0x04u, m.clock_record[1]);
    TEST_ASSERT_EQ(0x05u, m.clock_record[2]);
    TEST_ASSERT_EQ(0x06u, m.clock_record[3]);

    /* A guest that clears the mark (a second BIOS pass) keeps the record. */
    m.regs[0x02] = 0u;
    m.rtc.seconds = 0u;
    m.next_frame_cycle = m.cpu.cycles + 1u;
    (void)mb_machine_step_frame(&m);
    TEST_ASSERT_EQ(1u, m.clock_record[0]);
    TEST_ASSERT_EQ(0x06u, m.clock_record[3]);
    return 0;
}

/* Fast and authored boot have no stock handoff: the clock is set at once. */
static int test_clock_set_without_handoff(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_restore_clock(&m, 0x030201u);
    mb_machine_set_boot_mode(&m, MB_BOOT_FAST);
    mb_machine_fast_boot(&m);
    TEST_ASSERT_EQ(0x02u, m.regs[0x02] & 0x02u);
    TEST_ASSERT_EQ(0x030201u, m.rtc.seconds);

    m.regs[0x02] = 0u;
    mb_machine_set_boot_mode(&m, MB_BOOT_AUTHORED);
    mb_machine_reset(&m);
    TEST_ASSERT_EQ(0x02u, m.regs[0x02] & 0x02u);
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

/* The captured snapshot carries every declared handoff field, and an authored
 * run never claims the stock state. */
static int test_handoff_state(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;
    char json[8192];
    char line[2048];

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.budget = 20u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&m));
    TEST_ASSERT_TRUE(m.handoff.reached);
    /*
     * The authored fixture leaves the profile reset state: SP/A/B/BR/HL are
     * zero, SC is the reset $C0 with Z set ($C1), not the stock $80, both
     * banks are 1, the RAM is clear, the PRC registers are zero and the
     * cartridge type is 0.
     */
    TEST_ASSERT_EQ(0u, m.handoff.sp);
    TEST_ASSERT_EQ(0u, m.handoff.b);
    TEST_ASSERT_EQ(0u, m.handoff.a);
    TEST_ASSERT_EQ(0u, m.handoff.br);
    TEST_ASSERT_EQ(0u, m.handoff.hl);
    TEST_ASSERT_EQ(0xC1u, m.handoff.sc);
    TEST_ASSERT_EQ(0x01u, m.handoff.cb);
    TEST_ASSERT_EQ(0x01u, m.handoff.nb);
    TEST_ASSERT_TRUE(m.handoff.ram_cleared);
    TEST_ASSERT_EQ(0u, m.handoff.prc_mode);
    TEST_ASSERT_EQ(0u, m.handoff.prc_rate);
    TEST_ASSERT_EQ(0u, m.handoff.cart_type);
    TEST_ASSERT_EQ(0u, m.handoff.cart_type_raw);
    /* An authored run is not a stock pass even if the fields matched. */
    TEST_ASSERT_TRUE(!mb_report_state_ok(&m));

    if (read_report(&m, json, sizeof(json)) != 0) {
        return 1;
    }
    if (handoff_line(json, line, sizeof(line)) != 0) {
        fprintf(stderr, "FAIL: report has no handoff object line\n");
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(line, "\"sp\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"b\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"a\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"br\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"hl\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"sc\": 193") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"cb\": 1") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"nb\": 1") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"ram_cleared\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"prc_mode\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"prc_rate\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"cart_type\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"cart_type_raw\": 0") != NULL);
    TEST_ASSERT_TRUE(strstr(line, "\"state_ok\": false") != NULL);
    return 0;
}

/* --stop-at handoff records a pass stop with the handoff object. */
static int test_handoff_stop(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;
    char json[4096];

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.stop_at_handoff = true;
    m.budget = 20u;
    TEST_ASSERT_EQ(MB_STOP_HANDOFF_REACHED, mb_machine_run(&m));
    TEST_ASSERT_TRUE(m.handoff.reached);
    TEST_ASSERT_EQ(MB_HANDOFF_CYCLES, m.handoff.cycles);
    TEST_ASSERT_EQ(MB_CART_VECTOR_ADDR, m.handoff.instr_pc);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "pass") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_report_reason_name(m.fault.reason),
                            "handoff_reached") == 0);

    if (read_report(&m, json, sizeof(json)) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"fault_phase\": \"none\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"handoff\": {\"reached\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"instr_pc_hex\": \"0x2102\"") != NULL);
    return 0;
}

/* A stop before the handoff is in the BIOS phase. */
static int test_phase_before_handoff(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    mb_machine m;
    char json[4096];

    if (prepare(&m, bios, &bios_len) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.budget = 10u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&m));
    TEST_ASSERT_TRUE(!m.handoff.reached);

    if (read_report(&m, json, sizeof(json)) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"fault_phase\": \"bios\"") != NULL);
    return 0;
}

/* A fault after the handoff is in the game phase. */
static int test_phase_after_handoff_fault(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    char json[4096];

    memset(cart, 0, sizeof(cart));
    cart[2] = 0x7Cu; /* 0x2102: an undefined first-byte cell. */
    if (prepare_with_cart(&m, bios, &bios_len, cart, sizeof(cart)) != 0) {
        return 1;
    }
    mb_machine_reset(&m);
    m.budget = 50u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_run(&m));
    TEST_ASSERT_TRUE(m.handoff.reached);

    if (read_report(&m, json, sizeof(json)) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"fault_phase\": \"game\"") != NULL);
    return 0;
}

int main(void)
{
    int failures = 0;

    failures += test_identity();
    failures += test_reaches_handoff();
    failures += test_reset_clears_latch();
    failures += test_clock_restored_at_handoff();
    failures += test_clock_set_without_handoff();
    failures += test_fast_boot_never_latches();
    failures += test_handoff_state();
    failures += test_handoff_stop();
    failures += test_phase_before_handoff();
    failures += test_phase_after_handoff_fault();

    if (failures != 0) {
        fprintf(stderr, "FAIL: handoff suite had %d failing case(s)\n",
                failures);
        return 1;
    }
    printf("PASS: authored handoff identity, latch, complete state, reset "
           "clear, stop, fast-boot negative and fault phases\n");
    return 0;
}
