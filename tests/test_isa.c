/*
 * SYN conformance vector runner.
 *
 * Parses the committed MBV1 file with a bounded C parser and runs every
 * vector through mb_cpu_step on a dedicated flat 16 MiB bus, so the vectors
 * are independent of the PM memory map. The expected values were generated
 * by the independent reference model in src/isa_ref.c, never by this
 * decoder. A zero-record file is rejected.
 *
 * The fixed path matches the tests/test_runner.c fixture-path style. The
 * path can be overridden with `--vectors <path>` or the MB_SYN_VECTOR_FILE
 * environment variable, so tools/check-vectors.sh and the local REF
 * differential can run a planted or sampled subset through the same
 * comparator. An explicit override runs the vector comparison only; the
 * full-table coverage manifest stays attached to the committed default, so
 * a sampled subset can never replace it.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/cpu.h"
#include "minibread/profile.h"
#include "test.h"

/*
 * The generated fact table is included directly so this test reads the same
 * rows the decoder compiles, without a second hand-maintained valid list.
 */
#include "../src/isa_spec.inc"

#define MB_SYN_VECTOR_PATH "tests/vectors/s1c88_syn.vec"
#define MB_FLAT_SIZE (16u * 1024u * 1024u)
#define MB_FLAT_WINDOW 0x10000u
/* PUSH ALE writes a twelve-byte frame; leave room above it. */
#define MB_MAX_MEM_PAIRS 20u

typedef struct {
    uint8_t a;
    uint8_t b;
    uint8_t l;
    uint8_t h;
    uint16_t ix;
    uint16_t iy;
    uint16_t sp;
    uint16_t pc;
    uint8_t br;
    uint8_t sc;
    uint8_t cc;
    uint8_t nb;
    uint8_t cb;
    uint8_t ep;
    uint8_t xp;
    uint8_t yp;
} test_state;

typedef struct {
    uint32_t addr;
    uint8_t value;
} test_mem_pair;

static uint8_t flat_mem[MB_FLAT_SIZE];
static uint8_t before[MB_FLAT_WINDOW];

static void state_from_cpu(test_state *out, const mb_cpu *cpu)
{
    out->a = cpu->a;
    out->b = cpu->b;
    out->l = cpu->l;
    out->h = cpu->h;
    out->ix = cpu->ix;
    out->iy = cpu->iy;
    out->sp = cpu->sp;
    out->pc = cpu->pc;
    out->br = cpu->br;
    out->sc = cpu->sc;
    out->cc = cpu->cc;
    out->nb = cpu->nb;
    out->cb = cpu->cb;
    out->ep = cpu->ep;
    out->xp = cpu->xp;
    out->yp = cpu->yp;
}

static void cpu_from_state(mb_cpu *cpu, const test_state *state)
{
    memset(cpu, 0, sizeof(*cpu));
    cpu->a = state->a;
    cpu->b = state->b;
    cpu->l = state->l;
    cpu->h = state->h;
    cpu->ix = state->ix;
    cpu->iy = state->iy;
    cpu->sp = state->sp;
    cpu->pc = state->pc;
    cpu->br = state->br;
    cpu->sc = state->sc;
    cpu->cc = state->cc;
    cpu->nb = state->nb;
    cpu->cb = state->cb;
    cpu->ep = state->ep;
    cpu->xp = state->xp;
    cpu->yp = state->yp;
}

/*
 * Parse a comma-separated KEY=HEX state string. Every one of the 16 registers
 * must appear exactly once; a missing or unknown key fails the vector.
 */
static int parse_state(const char *text, test_state *out)
{
    char buffer[256];
    char *token;
    unsigned seen = 0u;

    if (strlen(text) >= sizeof(buffer)) {
        return 1;
    }
    strcpy(buffer, text);
    memset(out, 0, sizeof(*out));

    token = strtok(buffer, ",");
    while (token != NULL) {
        char *equals = strchr(token, '=');
        unsigned long value;
        unsigned bit = 0u;

        if (equals == NULL) {
            return 1;
        }
        *equals = '\0';
        value = strtoul(equals + 1, NULL, 16);
        if (strcmp(token, "A") == 0) {
            out->a = (uint8_t)value;
            bit = 1u << 0;
        } else if (strcmp(token, "B") == 0) {
            out->b = (uint8_t)value;
            bit = 1u << 1;
        } else if (strcmp(token, "L") == 0) {
            out->l = (uint8_t)value;
            bit = 1u << 2;
        } else if (strcmp(token, "H") == 0) {
            out->h = (uint8_t)value;
            bit = 1u << 3;
        } else if (strcmp(token, "IX") == 0) {
            out->ix = (uint16_t)value;
            bit = 1u << 4;
        } else if (strcmp(token, "IY") == 0) {
            out->iy = (uint16_t)value;
            bit = 1u << 5;
        } else if (strcmp(token, "SP") == 0) {
            out->sp = (uint16_t)value;
            bit = 1u << 6;
        } else if (strcmp(token, "PC") == 0) {
            out->pc = (uint16_t)value;
            bit = 1u << 7;
        } else if (strcmp(token, "BR") == 0) {
            out->br = (uint8_t)value;
            bit = 1u << 8;
        } else if (strcmp(token, "SC") == 0) {
            out->sc = (uint8_t)value;
            bit = 1u << 9;
        } else if (strcmp(token, "CC") == 0) {
            out->cc = (uint8_t)value;
            bit = 1u << 10;
        } else if (strcmp(token, "NB") == 0) {
            out->nb = (uint8_t)value;
            bit = 1u << 11;
        } else if (strcmp(token, "CB") == 0) {
            out->cb = (uint8_t)value;
            bit = 1u << 12;
        } else if (strcmp(token, "EP") == 0) {
            out->ep = (uint8_t)value;
            bit = 1u << 13;
        } else if (strcmp(token, "XP") == 0) {
            out->xp = (uint8_t)value;
            bit = 1u << 14;
        } else if (strcmp(token, "YP") == 0) {
            out->yp = (uint8_t)value;
            bit = 1u << 15;
        } else {
            return 1;
        }
        seen |= bit;
        token = strtok(NULL, ",");
    }
    return seen == 0xFFFFu ? 0 : 1;
}

static int parse_bytes(const char *text, uint8_t *code, size_t *out_len)
{
    char buffer[64];
    char *token;
    size_t count = 0u;

    if (strlen(text) >= sizeof(buffer)) {
        return 1;
    }
    strcpy(buffer, text);
    token = strtok(buffer, " ");
    while (token != NULL) {
        char *end = NULL;
        unsigned long value = strtoul(token, &end, 16);

        if (end == token || *end != '\0' || value > 0xFFu ||
            count >= 4u) {
            return 1;
        }
        code[count++] = (uint8_t)value;
        token = strtok(NULL, " ");
    }
    if (count == 0u) {
        return 1;
    }
    *out_len = count;
    return 0;
}

static int parse_mem(const char *text, test_mem_pair *pairs, size_t max,
                     size_t *out_count)
{
    char buffer[256];
    char *token;
    size_t count = 0u;

    if (strcmp(text, "-") == 0 || text[0] == '\0') {
        *out_count = 0u;
        return 0;
    }
    if (strlen(text) >= sizeof(buffer)) {
        return 1;
    }
    strcpy(buffer, text);
    token = strtok(buffer, ",");
    while (token != NULL) {
        char *colon = strchr(token, ':');
        char *end = NULL;
        unsigned long addr;
        unsigned long value;

        if (colon == NULL || count >= max) {
            return 1;
        }
        *colon = '\0';
        addr = strtoul(token, &end, 16);
        if (end == token || *end != '\0') {
            return 1;
        }
        value = strtoul(colon + 1, &end, 16);
        if (end == colon + 1 || *end != '\0' || value > 0xFFu ||
            addr >= MB_FLAT_SIZE) {
            return 1;
        }
        pairs[count].addr = (uint32_t)addr;
        pairs[count].value = (uint8_t)value;
        count++;
        token = strtok(NULL, ",");
    }
    *out_count = count;
    return 0;
}

static bool mem_expected(const test_mem_pair *pairs, size_t count,
                         uint32_t addr, uint8_t *value)
{
    size_t i;

    for (i = 0u; i < count; i++) {
        if (pairs[i].addr == addr) {
            *value = pairs[i].value;
            return true;
        }
    }
    return false;
}

static int verify_memory(const test_mem_pair *diff, size_t diff_count)
{
    uint32_t addr;
    size_t i;

    for (addr = 0u; addr < MB_FLAT_WINDOW; addr++) {
        uint8_t expected = before[addr];
        uint8_t actual;

        (void)mem_expected(diff, diff_count, addr, &expected);
        actual = flat_mem[addr];
        if (actual != expected) {
            fprintf(stderr,
                    "FAIL: memory 0x%06lX expected 0x%02X, got 0x%02X\n",
                    (unsigned long)addr, (unsigned)expected,
                    (unsigned)actual);
            return 1;
        }
    }
    /*
     * Beyond the window the flat map is zero except for an expected diff.
     * Walk the diff list instead of the whole 16 MiB map: the generated
     * vectors keep every access in the low window, and a full scan per
     * vector made the 1,400-vector baseline take a minute.
     */
    for (i = 0u; i < diff_count; i++) {
        uint8_t expected;

        if (diff[i].addr < MB_FLAT_WINDOW) {
            continue;
        }
        expected = diff[i].value;
        if (flat_mem[diff[i].addr] != expected) {
            fprintf(stderr,
                    "FAIL: memory 0x%06lX expected 0x%02X, got 0x%02X\n",
                    (unsigned long)diff[i].addr, (unsigned)expected,
                    (unsigned)flat_mem[diff[i].addr]);
            return 1;
        }
    }
    return 0;
}

static int compare_final(const test_state *expected, const mb_cpu *cpu,
                         const char *name)
{
    test_state actual;

    state_from_cpu(&actual, cpu);
    if (expected->a != actual.a || expected->b != actual.b ||
        expected->l != actual.l || expected->h != actual.h ||
        expected->ix != actual.ix || expected->iy != actual.iy ||
        expected->sp != actual.sp || expected->pc != actual.pc ||
        expected->br != actual.br || expected->sc != actual.sc ||
        expected->cc != actual.cc || expected->nb != actual.nb ||
        expected->cb != actual.cb || expected->ep != actual.ep ||
        expected->xp != actual.xp || expected->yp != actual.yp) {
        fprintf(stderr, "FAIL: %s final state differs\n", name);
        return 1;
    }
    return 0;
}

static int run_vector(const char *name, const char *kind,
                      const char *bytes_text, const char *initial_text,
                      const char *mem_text, const char *final_text,
                      const char *memdiff_text, unsigned cycles,
                      const char *stop)
{
    uint8_t code[4] = { 0u, 0u, 0u, 0u };
    size_t code_len = 0u;
    test_state initial;
    test_state expected_final;
    test_mem_pair mem[MB_MAX_MEM_PAIRS];
    size_t mem_count = 0u;
    test_mem_pair diff[MB_MAX_MEM_PAIRS];
    size_t diff_count = 0u;
    mb_cpu cpu;
    mb_bus bus;
    mb_fault fault;
    uint32_t cost = 0u;
    mb_stop_reason reason;
    size_t i;

    if (parse_bytes(bytes_text, code, &code_len) != 0 ||
        parse_state(initial_text, &initial) != 0 ||
        parse_mem(mem_text, mem, MB_MAX_MEM_PAIRS, &mem_count) != 0 ||
        parse_mem(memdiff_text, diff, MB_MAX_MEM_PAIRS, &diff_count) != 0) {
        fprintf(stderr, "FAIL: %s has a malformed vector field\n", name);
        return 1;
    }
    if (strcmp(kind, "exec") == 0) {
        if (parse_state(final_text, &expected_final) != 0) {
            fprintf(stderr, "FAIL: %s has a malformed final state\n", name);
            return 1;
        }
    }

    /*
     * The flat map is 16 MiB, but every generated vector uses addresses in
     * the low 64 KiB window. Clear the whole map once, then only the window
     * per vector: a full memset per vector made the 1,400-vector baseline
     * dominate the CPU smoke lane.
     */
    {
        static bool flat_cleared = false;

        if (!flat_cleared) {
            memset(flat_mem, 0, sizeof(flat_mem));
            flat_cleared = true;
        }
    }
    memset(flat_mem, 0, MB_FLAT_WINDOW);
    for (i = 0u; i < mem_count; i++) {
        flat_mem[mem[i].addr] = mem[i].value;
    }
    for (i = 0u; i < code_len; i++) {
        flat_mem[(uint32_t)initial.pc + (uint32_t)i] = code[i];
    }
    memcpy(before, flat_mem, sizeof(before));

    mb_bus_init(&bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, 0u, MB_FLAT_SIZE, flat_mem, true));
    cpu_from_state(&cpu, &initial);
    memset(&fault, 0, sizeof(fault));
    reason = mb_cpu_step(&cpu, &bus, &fault, &cost);

    if (strcmp(kind, "exec") == 0) {
        TEST_ASSERT_EQ(MB_STOP_NONE, reason);
        TEST_ASSERT_EQ(cycles, cost);
        if (compare_final(&expected_final, &cpu, name) != 0) {
            return 1;
        }
        if (verify_memory(diff, diff_count) != 0) {
            fprintf(stderr, "FAIL: %s memory differs\n", name);
            return 1;
        }
        TEST_ASSERT_TRUE(strcmp(stop, "none") == 0);
    } else if (strcmp(kind, "fault") == 0) {
        TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, reason);
        TEST_ASSERT_EQ(0u, cost);
        TEST_ASSERT_EQ(code_len, (size_t)fault.opcode_len);
        for (i = 0u; i < code_len; i++) {
            TEST_ASSERT_EQ(code[i], fault.opcode[i]);
        }
        TEST_ASSERT_EQ(initial.cb, fault.code_bank);
        TEST_ASSERT_TRUE(strcmp(stop, "unsupported") == 0);
        if (verify_memory(diff, diff_count) != 0) {
            fprintf(stderr, "FAIL: %s fault wrote memory\n", name);
            return 1;
        }
    } else {
        fprintf(stderr, "FAIL: %s has an unknown kind '%s'\n", name, kind);
        return 1;
    }
    return 0;
}

/*
 * Fact-table lookup assertions. Every one of the 768 cells resolves; every
 * implemented cell is valid; the two documented first-byte undefined cells
 * are classified undefined.
 */
static int test_lookup(void)
{
    static const uint8_t implemented_first[] = {
        0x00u, 0x01u, 0x02u, 0x08u, 0x09u, 0x0Au,
        0x10u, 0x11u, 0x12u, 0x18u, 0x19u, 0x1Au,
        0x20u, 0x21u, 0x22u, 0x28u, 0x29u, 0x2Au,
        0x30u, 0x31u, 0x32u, 0x38u, 0x39u, 0x3Au,
        0x40u, 0x41u, 0x42u, 0x43u, 0x44u, 0x45u, 0x46u, 0x47u,
        0x48u, 0x49u, 0x4Au, 0x4Bu, 0x50u, 0x51u, 0x52u, 0x53u,
        0x58u, 0x59u, 0x5Au, 0x5Bu, 0x60u, 0x68u, 0x70u, 0x78u,
        0x80u, 0x81u, 0x82u, 0x83u, 0x88u, 0x89u, 0x8Au, 0x8Bu,
        0xA0u, 0xA1u, 0xA2u, 0xA3u, 0xA8u, 0xA9u, 0xAAu, 0xABu,
        0xB0u, 0xB1u, 0xB2u, 0xB3u, 0xB4u,
        0xC4u, 0xC5u, 0xC6u, 0xC7u,
        0xD8u, 0xD9u, 0xDAu, 0xDDu,
        0xE4u, 0xE5u, 0xE6u, 0xE7u, 0xECu, 0xEDu, 0xEEu, 0xEFu,
        0xF0u, 0xF1u, 0xF3u, 0xF8u, 0xFFu
    };
    static const uint8_t implemented_ce[] = {
        0x40u, 0x41u, 0x44u, 0x45u, 0xC4u, 0xC5u, 0xC6u, 0xC7u
    };
    static const uint8_t prefixes[] = { 0x00u, 0xCEu, 0xCFu };
    size_t i;
    unsigned p;
    unsigned b;

    for (p = 0u; p < 3u; p++) {
        for (b = 0u; b < 256u; b++) {
            TEST_ASSERT_TRUE(mb_isa_lookup(prefixes[p], (uint8_t)b) != NULL);
        }
    }
    for (i = 0u; i < sizeof(implemented_first); i++) {
        const mb_isa_row *row = mb_isa_lookup(0u, implemented_first[i]);

        TEST_ASSERT_TRUE(row != NULL);
        TEST_ASSERT_TRUE(row->valid);
    }
    for (i = 0u; i < sizeof(implemented_ce); i++) {
        const mb_isa_row *row = mb_isa_lookup(0xCEu, implemented_ce[i]);

        TEST_ASSERT_TRUE(row != NULL);
        TEST_ASSERT_TRUE(row->valid);
    }
    {
        const mb_isa_row *row = mb_isa_lookup(0xCFu, 0x6Eu);

        TEST_ASSERT_TRUE(row != NULL);
        TEST_ASSERT_TRUE(row->valid);
    }
    {
        const mb_isa_row *row = mb_isa_lookup(0u, 0x7Cu);

        TEST_ASSERT_TRUE(row != NULL);
        TEST_ASSERT_TRUE(!row->valid);
        row = mb_isa_lookup(0u, 0xFEu);
        TEST_ASSERT_TRUE(row != NULL);
        TEST_ASSERT_TRUE(!row->valid);
    }
    return 0;
}

/*
 * Structural coverage for one subtable: every valid cell has an exec vector,
 * every undefined cell has a fault vector, and neither direction is inverted.
 */
static int check_subtable_coverage(uint8_t prefix, const bool *exec_seen,
                                   const bool *fault_seen, const char *name)
{
    unsigned b;
    int failures = 0;

    for (b = 0u; b < 256u; b++) {
        const mb_isa_row *row = mb_isa_lookup(prefix, (uint8_t)b);

        if (row == NULL) {
            fprintf(stderr,
                    "FAIL: %s cell 0x%02X is missing from the fact table\n",
                    name, b);
            failures++;
            continue;
        }
        if (row->valid) {
            if (!exec_seen[b]) {
                fprintf(stderr,
                        "FAIL: valid %s cell 0x%02X has no exec vector\n",
                        name, b);
                failures++;
            }
            if (fault_seen[b]) {
                fprintf(stderr,
                        "FAIL: valid %s cell 0x%02X has a fault vector\n",
                        name, b);
                failures++;
            }
        } else if (!fault_seen[b]) {
            fprintf(stderr,
                    "FAIL: undefined %s cell 0x%02X has no fault vector\n",
                    name, b);
            failures++;
        }
    }
    return failures;
}

static int run_tests(const char *path, bool full_coverage)
{
    FILE *file;    char line[2048];
    unsigned long line_no = 0u;
    unsigned long vectors = 0u;
    bool header_seen = false;
    bool exec_seen[256] = { false };
    bool fault_seen[256] = { false };
    bool exec_seen_ce[256] = { false };
    bool fault_seen_ce[256] = { false };
    bool exec_seen_cf[256] = { false };
    bool fault_seen_cf[256] = { false };
    int failures = 0;

    if (test_lookup() != 0) {
        return 1;
    }

    file = fopen(path, "r");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }

    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *fields[13];
        size_t field_count = 0u;
        char *cursor = line;
        const char *name = NULL;
        const char *kind = NULL;
        const char *map = NULL;
        const char *bytes_text = NULL;
        const char *initial_text = NULL;
        const char *mem_text = NULL;
        const char *final_text = NULL;
        const char *memdiff_text = NULL;
        const char *stop = NULL;
        const char *notes = NULL;
        unsigned cycles = 0u;
        bool have_cycles = false;
        size_t i;

        line_no++;
        while (*cursor != '\0' && *cursor != '\n' && *cursor != '\r') {
            cursor++;
        }
        *cursor = '\0';
        if (line[0] == '\0') {
            continue;
        }
        if (!header_seen) {
            if (strncmp(line, "MBV1|", 5u) != 0) {
                fprintf(stderr,
                        "FAIL: %s line %lu is not an MBV1 header\n", path,
                        line_no);
                failures++;
                break;
            }
            header_seen = true;
            continue;
        }
        cursor = line;
        fields[field_count++] = cursor;
        while (*cursor != '\0') {
            if (*cursor == '|') {
                *cursor = '\0';
                if (field_count >= 13u) {
                    break;
                }
                fields[field_count++] = cursor + 1;
            }
            cursor++;
        }
        for (i = 0u; i < field_count; i++) {
            char *equals = strchr(fields[i], '=');
            const char *key;
            const char *value;

            if (equals == NULL) {
                continue;
            }
            *equals = '\0';
            key = fields[i];
            value = equals + 1;
            if (strcmp(key, "name") == 0) {
                name = value;
            } else if (strcmp(key, "kind") == 0) {
                kind = value;
            } else if (strcmp(key, "map") == 0) {
                map = value;
            } else if (strcmp(key, "bytes") == 0) {
                bytes_text = value;
            } else if (strcmp(key, "initial") == 0) {
                initial_text = value;
            } else if (strcmp(key, "mem") == 0) {
                mem_text = value;
            } else if (strcmp(key, "final") == 0) {
                final_text = value;
            } else if (strcmp(key, "memdiff") == 0) {
                memdiff_text = value;
            } else if (strcmp(key, "cycles") == 0) {
                cycles = (unsigned)strtoul(value, NULL, 10);
                have_cycles = true;
            } else if (strcmp(key, "stop") == 0) {
                stop = value;
            } else if (strcmp(key, "notes") == 0) {
                notes = value;
            }
        }
        if (name == NULL || kind == NULL || map == NULL ||
            bytes_text == NULL || initial_text == NULL || mem_text == NULL ||
            final_text == NULL || memdiff_text == NULL || stop == NULL ||
            !have_cycles) {
            fprintf(stderr, "FAIL: %s line %lu lacks a required field\n",
                    path, line_no);
            failures++;
            continue;
        }
        if (strcmp(map, "flat") != 0) {
            fprintf(stderr, "FAIL: %s uses unsupported map '%s'\n", name,
                    map);
            failures++;
            continue;
        }
        vectors++;
        /*
         * First-byte coverage is structural: every valid first-byte cell
         * needs an exec vector and every undefined one needs a fault
         * vector. The cell identity is in the notes field for exec vectors
         * and in the one-byte bytes field for fault vectors.
         */
        if (strcmp(kind, "exec") == 0 && notes != NULL &&
            strncmp(notes, "cell=0:", 7u) == 0) {
            unsigned long b = strtoul(notes + 7, NULL, 16);

            if (b < 256u) {
                const mb_isa_row *row = mb_isa_lookup(0u, (uint8_t)b);

                if (row == NULL || !row->valid) {
                    fprintf(stderr,
                            "FAIL: undefined first-byte cell 0x%02lX has an "
                            "exec vector\n", b);
                    failures++;
                } else {
                    exec_seen[b] = true;
                }
            }
        } else if (strcmp(kind, "exec") == 0 && notes != NULL &&
                   strncmp(notes, "cell=CE:", 8u) == 0) {
            unsigned long b = strtoul(notes + 8, NULL, 16);

            if (b < 256u) {
                const mb_isa_row *row = mb_isa_lookup(0xCEu, (uint8_t)b);

                if (row == NULL || !row->valid) {
                    fprintf(stderr,
                            "FAIL: undefined CE cell 0x%02lX has an exec "
                            "vector\n", b);
                    failures++;
                } else {
                    exec_seen_ce[b] = true;
                }
            }
        } else if (strcmp(kind, "exec") == 0 && notes != NULL &&
                   strncmp(notes, "cell=CF:", 8u) == 0) {
            unsigned long b = strtoul(notes + 8, NULL, 16);

            if (b < 256u) {
                const mb_isa_row *row = mb_isa_lookup(0xCFu, (uint8_t)b);

                if (row == NULL || !row->valid) {
                    fprintf(stderr,
                            "FAIL: undefined CF cell 0x%02lX has an exec "
                            "vector\n", b);
                    failures++;
                } else {
                    exec_seen_cf[b] = true;
                }
            }
        }
        if (strcmp(kind, "fault") == 0 && strchr(bytes_text, ' ') == NULL) {
            unsigned long b = strtoul(bytes_text, NULL, 16);

            if (b < 256u) {
                fault_seen[b] = true;
            }
        } else if (strcmp(kind, "fault") == 0 &&
                   strncmp(bytes_text, "CE ", 3u) == 0) {
            unsigned long b = strtoul(bytes_text + 3, NULL, 16);

            if (b < 256u) {
                fault_seen_ce[b] = true;
            }
        } else if (strcmp(kind, "fault") == 0 &&
                   strncmp(bytes_text, "CF ", 3u) == 0) {
            unsigned long b = strtoul(bytes_text + 3, NULL, 16);

            if (b < 256u) {
                fault_seen_cf[b] = true;
            }
        }
        if (run_vector(name, kind, bytes_text, initial_text, mem_text,
                       final_text, memdiff_text, cycles, stop) != 0) {
            failures++;
        }
    }
    fclose(file);

    if (!header_seen) {
        fprintf(stderr, "FAIL: %s has no MBV1 header\n", path);
        return 1;
    }
    if (vectors == 0u) {
        fprintf(stderr, "FAIL: %s has zero vectors\n", path);
        return 1;
    }
    if (full_coverage) {
        unsigned b;

        for (b = 0u; b < 256u; b++) {
            const mb_isa_row *row = mb_isa_lookup(0u, (uint8_t)b);

            if (row == NULL) {
                fprintf(stderr, "FAIL: first-byte cell 0x%02X is missing "
                                "from the fact table\n", b);
                failures++;
                continue;
            }
            if (strcmp(row->mnemonic, "EXPAND") == 0) {
                continue;
            }
            if (row->valid) {
                if (!exec_seen[b]) {
                    fprintf(stderr,
                            "FAIL: valid first-byte cell 0x%02X has no "
                            "exec vector\n", b);
                    failures++;
                }
                if (fault_seen[b]) {
                    fprintf(stderr,
                            "FAIL: valid first-byte cell 0x%02X has a "
                            "fault vector\n", b);
                    failures++;
                }
            } else if (!fault_seen[b]) {
                fprintf(stderr,
                        "FAIL: undefined first-byte cell 0x%02X has no "
                        "fault vector\n", b);
                failures++;
            }
        }
        failures += check_subtable_coverage(0xCEu, exec_seen_ce,
                                            fault_seen_ce, "CE");
        failures += check_subtable_coverage(0xCFu, exec_seen_cf,
                                            fault_seen_cf, "CF");
    }
    if (failures != 0) {
        fprintf(stderr, "FAIL: isa suite had %d failing vector(s)\n",
                failures);
        return 1;
    }
    printf("PASS: isa suite ran %lu vector(s) from %s\n", vectors, path);
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    bool explicit_path = false;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--vectors") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "usage: %s [--vectors <path>]\n", argv[0]);
                return 1;
            }
            path = argv[++i];
            explicit_path = true;
        } else {
            path = argv[i];
            explicit_path = true;
        }
    }
    if (path == NULL) {
        const char *env_path = getenv("MB_SYN_VECTOR_FILE");

        if (env_path != NULL && env_path[0] != '\0') {
            path = env_path;
            explicit_path = true;
        }
    }
    if (path == NULL) {
        path = MB_SYN_VECTOR_PATH;
    }
    return run_tests(path, !explicit_path);
}
