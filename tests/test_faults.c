/*
 * Planted-fault assertions.
 *
 * Reads the tracked BIOS and the witness/planted cartridges from fixtures/
 * and drives them through the real machine. Paths are relative to the
 * repository root; tests/run_tests.sh changes to the root before running.
 *
 * The five planted cartridges make every stop reason reachable from the same
 * authored BIOS: marker_reached (clean witness and wrong marker),
 * unsupported_opcode, illegal_access (including a marker write that faults in
 * the same instruction) and cycle_budget_exhausted.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/report.h"
#include "test.h"

#define MB_BIOS_FIXTURE "fixtures/bios_reset_witness.bin"
#define MB_WITNESS_FIXTURE "fixtures/reset_witness.min"
#define MB_WRONG_MARKER_FIXTURE "fixtures/planted_wrong_marker.min"
#define MB_UNSUPPORTED_FIXTURE "fixtures/planted_unsupported.min"
#define MB_ILLEGAL_FIXTURE "fixtures/planted_illegal_access.min"
#define MB_MARKER_MASKED_FIXTURE "fixtures/planted_marker_masked.min"
#define MB_BUDGET_FIXTURE "fixtures/planted_budget.min"

/* Read exactly `size` bytes and reject a shorter or longer file. */
static int load_exact(const char *path, uint8_t *buffer, size_t size)
{
    FILE *file = fopen(path, "rb");
    size_t count;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return -1;
    }
    count = fread(buffer, 1u, size, file);
    if (count != size || ferror(file) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: %s is not %lu bytes\n", path,
                (unsigned long)size);
        return -1;
    }
    if (fgetc(file) != EOF) {
        fclose(file);
        fprintf(stderr, "FAIL: %s is longer than %lu bytes\n", path,
                (unsigned long)size);
        return -1;
    }
    fclose(file);
    return 0;
}

/*
 * Bind the shared BIOS and one cartridge into a fresh machine. The caller
 * owns the buffers so they outlive the machine's bus mapping.
 */
static int prepare(const char *cart_path, uint64_t budget, mb_machine *m,
                   uint8_t *bios, uint8_t *cart)
{
    memset(bios, 0, MB_BIOS_SIZE);
    memset(cart, 0, MB_CART_SIZE);
    if (load_exact(MB_BIOS_FIXTURE, bios, MB_BIOS_SIZE) != 0) {
        return -1;
    }
    if (load_exact(cart_path, cart, MB_CART_SIZE) != 0) {
        return -1;
    }
    mb_machine_init(m, bios, cart);
    mb_machine_reset(m);
    m->budget = budget;
    return 0;
}

/* The authored witness must not regress: 0xA5 at 0x21FF in 44 cycles. */
static int test_clean_witness(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_WITNESS_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios,
                cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, reason);
    TEST_ASSERT_TRUE(m.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, m.bus.marker_addr);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);
    TEST_ASSERT_EQ(44, m.fault.cycles);
    TEST_ASSERT_EQ(44, m.cpu.cycles);
    return 0;
}

/* An unimplemented CE second byte stops with the PC and both opcode bytes. */
static int test_unsupported_opcode(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_UNSUPPORTED_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios,
                cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, reason);
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, m.fault.reason);
    TEST_ASSERT_EQ(MB_FAULT_UNSUPPORTED, m.fault.kind);
    TEST_ASSERT_EQ(0x21D0, m.fault.instr_pc);
    TEST_ASSERT_EQ(1, m.fault.opcode_len);
    TEST_ASSERT_EQ(0x7C, m.fault.opcode[0]);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    return 0;
}

/* A store above the cartridge window stops with the faulting address. */
static int test_illegal_access(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_ILLEGAL_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios,
                cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, reason);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_EQ(MB_FAULT_DATA_WRITE, m.fault.kind);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_EQ(0x2200, m.fault.address);
    TEST_ASSERT_EQ(0x21D4, m.fault.instr_pc);
    /* 0x21D4 is LD [BR:0x00],A; the record carries the full instruction. */
    TEST_ASSERT_EQ(2, m.fault.opcode_len);
    TEST_ASSERT_EQ(0x78, m.fault.opcode[0]);
    TEST_ASSERT_EQ(0x00, m.fault.opcode[1]);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    /*
     * The authored fixture runs under the preview policy: cartridge writes
     * fault rather than being counted, and no unmodeled read was swallowed.
     */
    TEST_ASSERT_TRUE(m.bus.cart_writes_fault);
    TEST_ASSERT_EQ(0u, m.bus.cart_writes);
    TEST_ASSERT_EQ(0u, m.unmodeled_reads);

    {
        FILE *file = tmpfile();
        char text[4096];
        size_t count;

        TEST_ASSERT_TRUE(file != NULL);
        mb_report_human(&m, file);
        rewind(file);
        count = fread(text, 1u, sizeof(text) - 1u, file);
        text[count] = '\0';
        fclose(file);
        TEST_ASSERT_TRUE(strstr(text, "opcode: 0x78") != NULL);
    }
    {
        FILE *file = tmpfile();
        char json[4096];
        size_t count;

        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        rewind(file);
        count = fread(json, 1u, sizeof(json) - 1u, file);
        json[count] = '\0';
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"opcode\": [120, 0]") != NULL);
        TEST_ASSERT_TRUE(strstr(json,
                                "\"opcode_hex\": \"0x78 0x00\"") != NULL);
    }
    return 0;
}

/*
 * A marker write and a fault in the same instruction must stop at the fault,
 * not report a pass. PUSH BA writes the high byte 0xA5 to the marker 0x21FF,
 * then faults writing the low byte to the read-only 0x21FE. The latched
 * marker must not mask the illegal access.
 */
static int test_marker_masked(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_MARKER_MASKED_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios,
                cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, reason);
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m.fault.reason);
    TEST_ASSERT_TRUE(m.fault.has_address);
    TEST_ASSERT_EQ(0x21FE, m.fault.address);
    TEST_ASSERT_EQ(0x21D6, m.fault.instr_pc);

    /* The bus did latch the high byte; the latch must not mean success. */
    TEST_ASSERT_TRUE(m.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, m.bus.marker_value);

    {
        FILE *file = tmpfile();
        char json[4096];
        size_t count;

        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        rewind(file);
        count = fread(json, 1u, sizeof(json) - 1u, file);
        json[count] = '\0';
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"status\": \"fault\"") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"illegal_access\"") !=
                         NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"status\": \"pass\"") == NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"value\": 165") != NULL);
    }
    return 0;
}

/* The self-loop is reached and the budget stops at or after 40 cycles. */
static int test_cycle_budget(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_BUDGET_FIXTURE, 40u, &m, bios, cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, reason);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    /* A budget stop is not a fault: status stopped and kind none. */
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "stopped") == 0);
    TEST_ASSERT_EQ(MB_FAULT_NONE, m.fault.kind);
    TEST_ASSERT_TRUE(m.fault.cycles >= 40u);
    TEST_ASSERT_TRUE(m.cpu.cycles >= 40u);
    /* The JRS target is its own address, so the loop PC stays 0x21D0. */
    TEST_ASSERT_EQ(0x21D0, m.fault.instr_pc);
    TEST_ASSERT_TRUE(!m.bus.marker_written);
    return 0;
}

/*
 * A non-sticky stop must not block a later call. After a cycle-budget or
 * frame-limit return the consumer raises the bound and calls mb_machine_run
 * again; the run must advance instead of replaying the stale marker (WR-07).
 */
static int test_resume_after_non_sticky_stop(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;
    uint64_t first_cycles;

    /* Cycle-budget stop: raise the budget and make progress. */
    if (prepare(MB_BUDGET_FIXTURE, 40u, &m, bios, cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, reason);
    first_cycles = m.cpu.cycles;
    m.budget = MB_DEFAULT_CYCLE_BUDGET;
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, reason);
    TEST_ASSERT_TRUE(m.cpu.cycles > first_cycles);

    /* Frame-limit stop: raise the limit and reach the next frame. */
    if (prepare(MB_BUDGET_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios, cart) !=
        0) {
        return 1;
    }
    m.frames_limited = true;
    m.frame_limit = 1u;
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    first_cycles = m.cpu.cycles;
    m.frame_limit = 2u;
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_TRUE(m.cpu.cycles > first_cycles);
    TEST_ASSERT_TRUE(m.frame_index >= 2u);
    return 0;
}

/*
 * The wrong-marker fixture latches 0x00 and completes. The report classifies
 * that as check_failure, not a fault: the exit-code boundary is asserted
 * again by the runner checks in the integration suite.
 */
static int test_wrong_marker(void)
{
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    mb_machine m;
    mb_stop_reason reason;

    if (prepare(MB_WRONG_MARKER_FIXTURE, MB_DEFAULT_CYCLE_BUDGET, &m, bios,
                cart) != 0) {
        return 1;
    }
    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_MARKER_REACHED, reason);
    TEST_ASSERT_TRUE(m.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, m.bus.marker_addr);
    TEST_ASSERT_EQ(0x00, m.bus.marker_value);
    TEST_ASSERT_TRUE(m.bus.marker_value != MB_CART_MARKER_VALUE);

    {
        FILE *file = tmpfile();
        char json[4096];
        size_t count;

        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        rewind(file);
        count = fread(json, 1u, sizeof(json) - 1u, file);
        json[count] = '\0';
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"status\": \"check_failure\"") !=
                         NULL);
    }
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_clean_witness();
    failures += test_unsupported_opcode();
    failures += test_illegal_access();
    failures += test_marker_masked();
    failures += test_cycle_budget();
    failures += test_resume_after_non_sticky_stop();
    failures += test_wrong_marker();

    if (failures != 0) {
        fprintf(stderr, "FAIL: fault suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: planted faults unsupported, illegal access, masked marker, "
           "budget, resumed non-sticky stops and wrong marker\n");
    return 0;
}

TEST_MAIN(run_tests)
