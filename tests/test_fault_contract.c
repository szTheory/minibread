/*
 * Fault-contract assertions (CPU-04, D-06).
 *
 * Proves the sticky first-divergence contract at the machine boundary:
 *   1. The same faulting image under budget N and budget 10N produces a
 *      byte-identical report, including the step index.
 *   2. A later budget-limited call cannot overwrite a recorded real fault.
 *   3. A clean image that reaches the budget reports status "stopped" with
 *      fault kind "none", not "fault", and carries no effective address.
 *   4. A frame-limited clean image reports status "pass", not a fault.
 *
 * The images are synthetic and in-memory: a run of ADD A,A instructions into
 * the undefined cell 0x7C faults, and a JRS self-loop reaches a budget or
 * frame boundary without a fault.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/report.h"
#include "test.h"

/* File-scope backing so the machine's bus mapping outlives each prepare. */
static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart[MB_CART_SIZE];

/* Build a trimmed machine around an in-memory cartridge image. */
static int prepare(mb_machine *m, const uint8_t *image, size_t len)
{
    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    if (len > sizeof(cart)) {
        len = sizeof(cart);
    }
    memcpy(cart, image, len);
    if (!mb_machine_init_sized(m, bios, sizeof(bios), cart, sizeof(cart))) {
        fprintf(stderr, "FAIL: cannot construct the machine\n");
        return 1;
    }
    mb_machine_reset(m);
    /* Enter the cartridge window directly; the zero BIOS vectors to 0. */
    m->cpu.pc = MB_CART_BASE;
    return 0;
}

/* Format the machine's JSON report into a caller buffer. */
static int format_json(const mb_machine *m, char *out, size_t capacity)
{
    FILE *file = tmpfile();
    size_t count;

    if (file == NULL) {
        return -1;
    }
    mb_report_json(m, file);
    rewind(file);
    count = fread(out, 1u, capacity - 1u, file);
    if (ferror(file) != 0) {
        fclose(file);
        return -1;
    }
    out[count] = '\0';
    fclose(file);
    return 0;
}

/*
 * Case 1: budget N and 10N must produce the identical first-fault report.
 * Three ADD A,A instructions (six bus cycles, three steps) precede the
 * undefined 0x7C cell at cartridge offset 3.
 */
static int test_budget_stability(void)
{
    static const uint8_t image[4] = { 0x00u, 0x00u, 0x00u, 0x7Cu };
    static const uint64_t budgets[2] = { 100u, 1000u };
    mb_machine first;
    char json_first[4096];
    char json_next[4096];
    size_t i;

    for (i = 0u; i < 2u; i++) {
        mb_machine m;

        if (prepare(&m, image, sizeof(image)) != 0) {
            return 1;
        }
        m.budget = budgets[i];
        TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_run(&m));
        TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, m.fault.reason);
        TEST_ASSERT_EQ(MB_FAULT_UNSUPPORTED, m.fault.kind);
        TEST_ASSERT_EQ((uint16_t)(MB_CART_BASE + 3u), m.fault.instr_pc);
        TEST_ASSERT_EQ(1, m.fault.opcode_len);
        TEST_ASSERT_EQ(0x7Cu, m.fault.opcode[0]);
        TEST_ASSERT_EQ(0x01u, m.fault.code_bank);
        /* An unsupported cell is a fetch fault with a full effective address. */
        TEST_ASSERT_TRUE(m.fault.has_address);
        TEST_ASSERT_TRUE(m.fault.is_fetch);
        TEST_ASSERT_TRUE(m.fault.has_effective_address);
        TEST_ASSERT_EQ((uint32_t)(MB_CART_BASE + 3u), m.fault.address);
        TEST_ASSERT_EQ((uint32_t)(MB_CART_BASE + 3u),
                       m.fault.effective_address);
        TEST_ASSERT_EQ(6, m.fault.cycles);
        TEST_ASSERT_EQ(4, m.fault.step_index);

        if (format_json(&m, i == 0u ? json_first : json_next,
                        sizeof(json_first)) != 0) {
            fprintf(stderr, "FAIL: cannot format fault report\n");
            return 1;
        }
        if (i == 0u) {
            first = m;
        }
    }

    /* The whole document is byte-identical, not just the named fields. */
    TEST_ASSERT_TRUE(strcmp(json_first, json_next) == 0);
    TEST_ASSERT_EQ(first.fault.step_index, 4);
    return 0;
}

/*
 * Case 2: once a real fault is recorded, a later budget-limited call returns
 * it unchanged instead of overwriting it with a budget marker.
 */
static int test_fault_is_sticky_across_budget(void)
{
    static const uint8_t image[4] = { 0x00u, 0x00u, 0x00u, 0x7Cu };
    mb_machine m;
    char before[4096];
    char after[4096];
    uint64_t cycles;

    if (prepare(&m, image, sizeof(image)) != 0) {
        return 1;
    }
    m.budget = 1000u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_run(&m));
    TEST_ASSERT_EQ(6, m.fault.cycles);
    TEST_ASSERT_EQ(4, m.fault.step_index);
    cycles = m.cpu.cycles;
    if (format_json(&m, before, sizeof(before)) != 0) {
        fprintf(stderr, "FAIL: cannot format first fault\n");
        return 1;
    }

    /* A tiny budget must not replace the recorded fault or run further. */
    m.budget = 1u;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_run(&m));
    TEST_ASSERT_EQ(MB_FAULT_UNSUPPORTED, m.fault.kind);
    TEST_ASSERT_EQ(6, m.fault.cycles);
    TEST_ASSERT_EQ(4, m.fault.step_index);
    TEST_ASSERT_EQ(cycles, m.cpu.cycles);
    if (format_json(&m, after, sizeof(after)) != 0) {
        fprintf(stderr, "FAIL: cannot format sticky fault\n");
        return 1;
    }
    TEST_ASSERT_TRUE(strcmp(before, after) == 0);
    return 0;
}

/*
 * Case 3: a clean JRS self-loop that reaches the budget is status "stopped",
 * fault kind "none", and carries no effective address; it is not a fault.
 */
static int test_budget_stop_is_not_a_fault(void)
{
    static const uint8_t loop[2] = { 0xF1u, 0xFFu }; /* JRS -1: self-loop */
    mb_machine m;
    char json[4096];

    if (prepare(&m, loop, sizeof(loop)) != 0) {
        return 1;
    }
    m.budget = 40u;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_run(&m));
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m.fault.reason);
    TEST_ASSERT_EQ(MB_FAULT_NONE, m.fault.kind);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "stopped") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "fault") != 0);
    TEST_ASSERT_TRUE(!m.fault.has_effective_address);
    TEST_ASSERT_TRUE(m.fault.cycles >= 40u);
    TEST_ASSERT_EQ(20, m.fault.step_index);

    if (format_json(&m, json, sizeof(json)) != 0) {
        fprintf(stderr, "FAIL: cannot format budget report\n");
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"stopped\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"cycle_budget_exhausted\"") !=
                     NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"effective_address\"") == NULL);
    return 0;
}

/*
 * Case 4: a frame-limited clean image reports "pass" and fault kind "none";
 * a frame stop is a success marker, never a fault.
 */
static int test_frame_stop_is_not_a_fault(void)
{
    static const uint8_t loop[2] = { 0xF1u, 0xFFu };
    mb_machine m;

    if (prepare(&m, loop, sizeof(loop)) != 0) {
        return 1;
    }
    m.budget = MB_DEFAULT_CYCLE_BUDGET;
    m.frames_limited = true;
    m.frame_limit = 1u;
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_run(&m));
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m.fault.reason);
    TEST_ASSERT_EQ(MB_FAULT_NONE, m.fault.kind);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "pass") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "fault") != 0);
    TEST_ASSERT_TRUE(!m.fault.has_effective_address);
    TEST_ASSERT_TRUE(m.frame_index >= 1u);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_budget_stability();
    failures += test_fault_is_sticky_across_budget();
    failures += test_budget_stop_is_not_a_fault();
    failures += test_frame_stop_is_not_a_fault();

    if (failures != 0) {
        fprintf(stderr, "FAIL: fault-contract suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: sticky first fault, budget stability and non-fault stops\n");
    return 0;
}

TEST_MAIN(run_tests)
