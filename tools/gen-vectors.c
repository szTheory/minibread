/*
 * gen-vectors: generate the MBV1 SYN conformance vectors.
 *
 * The generator reads the original cited fact table
 * (tools/isa/s1c88_spec.inc), drives the independent reference model in
 * src/isa_ref.c over a fixed initial-state matrix for every valid cell, and
 * emits a committed .vec baseline plus a generated C mirror.
 *
 * It never calls src/cpu.c. The expected values therefore come from a second
 * implementation, not from the decoder under test.
 *
 * Usage:
 *   gen-vectors <spec> <vec-output> <inc-output>
 *   gen-vectors --hash <spec>
 *   gen-vectors --coverage <spec> <vec>
 *
 * --coverage derives the eight coverage-manifest counts from the fact table
 * and the committed vector file. Every count is computed; no cell total is
 * hard-coded. It exits nonzero on a missing valid cell, an undefined cell
 * with an exec vector, a valid cell with a fault vector, an undefined cell
 * without a fault vector, or zero executed vectors.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "isa_ref.h"

#define GV_MAX_ROWS 768
#define GV_FIELD_MAX 128
#define GV_LINE_MAX 1024
#define GV_MEM_MAX (16u * 1024u * 1024u)
#define GV_INIT_WINDOW 0x10000u
#define GV_HEADER \
    "cell|prefix|byte|mnemonic|operands|bytes|cycles_max|cycles_taken|" \
    "cycles_not_taken|flags|model|cite|note"

typedef struct {
    char cell[GV_FIELD_MAX];
    char prefix[GV_FIELD_MAX];
    char byte[GV_FIELD_MAX];
    char mnemonic[GV_FIELD_MAX];
    char bytes[GV_FIELD_MAX];
    char cite[GV_FIELD_MAX];
    char note[GV_FIELD_MAX];
} gv_row;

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
    const char *mem;
} gv_case;

static uint8_t gv_mem[GV_MEM_MAX];

static const gv_case gv_cases[] = {
    {
        0x56u, 0x78u, 0x34u, 0x12u, 0x2000u, 0x2200u, 0x3000u, 0x1000u,
        0x01u, 0x00u, 0x00u, 0x02u, 0x01u, 0x00u, 0x00u, 0x00u,
        "000100:5A,001234:3C,002000:77,002200:88,"
        "003000:11,003001:22,003002:05"
    },
    {
        0xF3u, 0x0Fu, 0x80u, 0x20u, 0x2100u, 0x2300u, 0x4000u, 0x1000u,
        0x02u, 0xC3u, 0x00u, 0x03u, 0x02u, 0x00u, 0x00u, 0x00u,
        "000200:0F,002080:80,002100:90,002300:A0,"
        "004000:33,004001:44,004002:06"
    },
    /*
     * D-mode case: the decimal flag exercises the BCD correction on the
     * 8-bit arithmetic families. Operands are valid BCD where they are read
     * as bytes; the differential also checks that every non-ALU family
     * preserves D.
     */
    {
        0x18u, 0x24u, 0x34u, 0x12u, 0x2000u, 0x2200u, 0x3000u, 0x1000u,
        0x01u, 0x13u, 0x00u, 0x02u, 0x01u, 0x00u, 0x00u, 0x00u,
        "000100:5A,001234:3C,002000:77,002200:88,"
        "003000:11,003001:22,003002:05"
    },
    /*
     * U-mode case: one-digit base-10 arithmetic on the low nibble with the
     * high nibble zeroed. The same initial state isolates the mode.
     */
    {
        0x18u, 0x24u, 0x34u, 0x12u, 0x2000u, 0x2200u, 0x3000u, 0x1000u,
        0x01u, 0x23u, 0x00u, 0x02u, 0x01u, 0x00u, 0x00u, 0x00u,
        "000100:5A,001234:3C,002000:77,002200:88,"
        "003000:11,003001:22,003002:05"
    }
};

static void fail(const char *message, const char *detail)
{
    if (detail != NULL && detail[0] != '\0') {
        fprintf(stderr, "gen-vectors: %s: %s\n", message, detail);
    } else {
        fprintf(stderr, "gen-vectors: %s\n", message);
    }
}

static uint32_t fnv1a_update(uint32_t hash, const unsigned char *data,
                             size_t len)
{
    size_t i;

    for (i = 0u; i < len; i++) {
        hash ^= (uint32_t)data[i];
        hash *= 16777619u;
    }
    return hash;
}

static void trim_eol(char *line)
{
    size_t len = strlen(line);

    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) {
        line[--len] = '\0';
    }
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

static bool parse_hex_byte(const char *text, uint8_t *out)
{
    int hi;
    int lo;

    if (strlen(text) != 2u) {
        return false;
    }
    hi = hex_value(text[0]);
    lo = hex_value(text[1]);
    if (hi < 0 || lo < 0) {
        return false;
    }
    *out = (uint8_t)((hi << 4) | lo);
    return true;
}

static bool parse_hex_word(const char *text, uint32_t *out)
{
    uint32_t value = 0u;
    size_t i;

    if (text[0] == '\0' || strlen(text) > 8u) {
        return false;
    }
    for (i = 0u; text[i] != '\0'; i++) {
        int digit = hex_value(text[i]);

        if (digit < 0) {
            return false;
        }
        value = (value << 4) | (uint32_t)digit;
    }
    *out = value;
    return true;
}

static bool parse_decimal(const char *text, unsigned *out)
{
    unsigned value = 0u;
    size_t i;

    if (text[0] == '\0') {
        return false;
    }
    for (i = 0u; text[i] != '\0'; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        value = value * 10u + (unsigned)(text[i] - '0');
        if (value > 4u) {
            return false;
        }
    }
    *out = value;
    return true;
}

static bool copy_field(char *dest, const char *source)
{
    size_t len = strlen(source);

    if (len >= (size_t)GV_FIELD_MAX) {
        return false;
    }
    memcpy(dest, source, len + 1u);
    return true;
}

static int split_fields(char *line, char **fields, size_t max_fields)
{
    size_t count = 0u;
    char *cursor = line;

    if (line[0] == '\0') {
        return 0;
    }
    fields[count++] = cursor;
    while (*cursor != '\0') {
        if (*cursor == '|') {
            *cursor = '\0';
            if (count >= max_fields) {
                return -1;
            }
            fields[count++] = cursor + 1;
        }
        cursor++;
    }
    return (int)count;
}

static bool prefix_value(const char *text, uint8_t *out)
{
    if (strcmp(text, "0") == 0) {
        *out = 0x00u;
        return true;
    }
    if (strcmp(text, "CE") == 0) {
        *out = 0xCEu;
        return true;
    }
    if (strcmp(text, "CF") == 0) {
        *out = 0xCFu;
        return true;
    }
    return false;
}

static int load_table(const char *path, gv_row *rows, size_t *out_count,
                      uint32_t *out_hash)
{
    FILE *file;
    char line[GV_LINE_MAX];
    size_t count = 0u;
    size_t line_no = 0u;
    bool header_seen = false;
    uint32_t hash = 2166136261u;
    int status = 0;

    file = fopen(path, "r");
    if (file == NULL) {
        fail("cannot open input", path);
        return 1;
    }

    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *fields[13];
        int field_count;
        uint8_t prefix = 0u;
        uint8_t byte = 0u;
        unsigned bytes = 0u;
        size_t i;

        line_no++;
        hash = fnv1a_update(hash, (const unsigned char *)line, strlen(line));
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fail("line is longer than the parser buffer", path);
            status = 1;
            break;
        }
        trim_eol(line);
        if (line[0] == '\0') {
            continue;
        }
        /* Header notes are comments, as in tools/gen-spec.c. */
        if (line[0] == '#') {
            continue;
        }
        if (!header_seen) {
            if (strcmp(line, GV_HEADER) != 0) {
                fprintf(stderr,
                        "gen-vectors: %s line %lu is not the expected "
                        "header\n",
                        path, (unsigned long)line_no);
                status = 1;
                break;
            }
            header_seen = true;
            continue;
        }
        if (count >= GV_MAX_ROWS) {
            fprintf(stderr, "gen-vectors: %s exceeds the %d-cell bound\n",
                    path, GV_MAX_ROWS);
            status = 1;
            break;
        }
        field_count = split_fields(line, fields, 13u);
        if (field_count != 13) {
            fprintf(stderr,
                    "gen-vectors: %s line %lu has %d fields; expected 13\n",
                    path, (unsigned long)line_no, field_count);
            status = 1;
            break;
        }
        if (!copy_field(rows[count].cell, fields[0]) ||
            !copy_field(rows[count].prefix, fields[1]) ||
            !copy_field(rows[count].byte, fields[2]) ||
            !copy_field(rows[count].mnemonic, fields[3]) ||
            !copy_field(rows[count].bytes, fields[5]) ||
            !copy_field(rows[count].cite, fields[11]) ||
            !copy_field(rows[count].note, fields[12])) {
            fprintf(stderr, "gen-vectors: line %lu field is too long\n",
                    (unsigned long)line_no);
            status = 1;
            break;
        }
        if (!prefix_value(rows[count].prefix, &prefix) ||
            !parse_hex_byte(rows[count].byte, &byte) ||
            !parse_decimal(rows[count].bytes, &bytes) || bytes == 0u) {
            fprintf(stderr, "gen-vectors: line %lu is malformed\n",
                    (unsigned long)line_no);
            status = 1;
            break;
        }
        for (i = 0u; i < count; i++) {
            if (strcmp(rows[i].cell, rows[count].cell) == 0) {
                fprintf(stderr, "gen-vectors: duplicate cell %s\n",
                        rows[count].cell);
                status = 1;
                break;
            }
        }
        if (status != 0) {
            break;
        }
        count++;
    }
    if (ferror(file) != 0) {
        fail("cannot read input", path);
        status = 1;
    }
    fclose(file);
    if (status != 0) {
        return 1;
    }
    if (!header_seen || count == 0u) {
        fail("input has no header or no rows", path);
        return 1;
    }
    *out_count = count;
    *out_hash = hash;
    return 0;
}

static void apply_case(mb_ref_state *state, const gv_case *c)
{
    memset(state, 0, sizeof(*state));
    state->a = c->a;
    state->b = c->b;
    state->l = c->l;
    state->h = c->h;
    state->ix = c->ix;
    state->iy = c->iy;
    state->sp = c->sp;
    state->pc = c->pc;
    state->br = c->br;
    state->sc = c->sc;
    state->cc = c->cc;
    state->nb = c->nb;
    state->cb = c->cb;
    state->ep = c->ep;
    state->xp = c->xp;
    state->yp = c->yp;
    state->mem = gv_mem;
    state->mem_size = GV_MEM_MAX;
}

static int load_mem(const char *text)
{
    const char *cursor = text;

    if (strcmp(text, "-") == 0 || text[0] == '\0') {
        return 0;
    }
    while (*cursor != '\0') {
        char addr_text[16];
        char value_text[8];
        size_t addr_len = 0u;
        size_t value_len = 0u;
        uint32_t addr = 0u;
        uint32_t value = 0u;

        while (*cursor != '\0' && *cursor != ':' && *cursor != ',') {
            if (addr_len + 1u >= sizeof(addr_text)) {
                return 1;
            }
            addr_text[addr_len++] = *cursor++;
        }
        addr_text[addr_len] = '\0';
        if (*cursor != ':') {
            return 1;
        }
        cursor++;
        while (*cursor != '\0' && *cursor != ',') {
            if (value_len + 1u >= sizeof(value_text)) {
                return 1;
            }
            value_text[value_len++] = *cursor++;
        }
        value_text[value_len] = '\0';
        if (!parse_hex_word(addr_text, &addr) ||
            !parse_hex_word(value_text, &value) || value > 0xFFu ||
            addr >= GV_MEM_MAX) {
            return 1;
        }
        gv_mem[addr] = (uint8_t)value;
        if (*cursor == ',') {
            cursor++;
        }
    }
    return 0;
}

static void format_state(char *buffer, size_t capacity,
                         const mb_ref_state *state)
{
    (void)snprintf(buffer, capacity,
                   "A=%02X,B=%02X,L=%02X,H=%02X,IX=%04X,IY=%04X,SP=%04X,"
                   "PC=%04X,BR=%02X,SC=%02X,CC=%02X,NB=%02X,CB=%02X,"
                   "EP=%02X,XP=%02X,YP=%02X",
                   (unsigned)state->a, (unsigned)state->b,
                   (unsigned)state->l, (unsigned)state->h,
                   (unsigned)state->ix, (unsigned)state->iy,
                   (unsigned)state->sp, (unsigned)state->pc,
                   (unsigned)state->br, (unsigned)state->sc,
                   (unsigned)state->cc, (unsigned)state->nb,
                   (unsigned)state->cb, (unsigned)state->ep,
                   (unsigned)state->xp, (unsigned)state->yp);
}

static void format_bytes(char *buffer, size_t capacity, const uint8_t *bytes,
                         size_t len)
{
    size_t i;
    size_t used = 0u;

    buffer[0] = '\0';
    for (i = 0u; i < len; i++) {
        int written = snprintf(buffer + used, capacity - used, "%s%02X",
                               (i == 0u) ? "" : " ", (unsigned)bytes[i]);
        if (written < 0 || (size_t)written >= capacity - used) {
            break;
        }
        used += (size_t)written;
    }
}

static void format_diff(char *buffer, size_t capacity,
                        const mb_ref_result *result)
{
    size_t i;
    size_t used = 0u;

    buffer[0] = '\0';
    if (result->diff_count == 0u) {
        (void)snprintf(buffer, capacity, "-");
        return;
    }
    for (i = 0u; i < result->diff_count; i++) {
        int written = snprintf(buffer + used, capacity - used, "%s%06X:%02X",
                               (i == 0u) ? "" : ",",
                               (unsigned)result->diff[i].addr,
                               (unsigned)result->diff[i].value);
        if (written < 0 || (size_t)written >= capacity - used) {
            break;
        }
        used += (size_t)written;
    }
}

static void sanitize_name(char *dest, size_t capacity, const char *cell)
{
    size_t i;

    for (i = 0u; cell[i] != '\0' && i + 1u < capacity; i++) {
        dest[i] = (cell[i] == ':') ? '_' : cell[i];
    }
    dest[i] = '\0';
}

static void emit_inc_string(FILE *out, const char *text)
{
    const char *cursor;

    fputc('"', out);
    for (cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == '"' || *cursor == '\\') {
            fputc('\\', out);
        }
        fputc(*cursor, out);
    }
    fputc('"', out);
}

/* --- Coverage manifest ------------------------------------------------- */

static bool find_cell(const gv_row *rows, size_t count, const char *cell,
                      size_t *out)
{
    size_t i;

    for (i = 0u; i < count; i++) {
        if (strcmp(rows[i].cell, cell) == 0) {
            *out = i;
            return true;
        }
    }
    return false;
}

/*
 * A fault vector names its cell in the bytes field: "7C" for a first-byte
 * cell, "CE 08" or "CF 6E" for a subtable cell. Build the fact-table cell
 * key from that text.
 */
static bool fault_cell_from_bytes(const char *text, char *cell, size_t cap)
{
    const char *space = strchr(text, ' ');

    if (space == NULL) {
        if (strlen(text) != 2u) {
            return false;
        }
        (void)snprintf(cell, cap, "0:%s", text);
        return true;
    }
    if ((size_t)(space - text) != 2u || strlen(space + 1) != 2u) {
        return false;
    }
    (void)snprintf(cell, cap, "%.2s:%s", text, space + 1);
    return true;
}

static int coverage_mode(const char *spec_path, const char *vec_path)
{
    static gv_row rows[GV_MAX_ROWS];
    static bool exec_seen[GV_MAX_ROWS];
    static bool fault_seen[GV_MAX_ROWS];
    size_t row_count = 0u;
    uint32_t hash = 0u;
    FILE *file;
    char line[GV_LINE_MAX];
    unsigned long vectors_total = 0u;
    unsigned long vectors_skipped = 0u;
    unsigned long vectors_run = 0u;
    unsigned cells_valid = 0u;
    unsigned cells_undefined = 0u;
    unsigned cells_with_exec = 0u;
    unsigned cells_with_fault = 0u;
    int failures = 0;
    size_t i;

    if (load_table(spec_path, rows, &row_count, &hash) != 0) {
        return 1;
    }
    for (i = 0u; i < row_count; i++) {
        exec_seen[i] = false;
        fault_seen[i] = false;
        if (strcmp(rows[i].mnemonic, "undefined") == 0) {
            cells_undefined++;
        } else {
            cells_valid++;
        }
    }

    file = fopen(vec_path, "r");
    if (file == NULL) {
        fail("cannot open vector input", vec_path);
        return 1;
    }
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *fields[13];
        int field_count;
        const char *kind = NULL;
        const char *map = NULL;
        const char *bytes_text = NULL;
        const char *notes = NULL;
        size_t row_index = row_count;
        size_t k;

        trim_eol(line);
        if (line[0] == '\0') {
            continue;
        }
        if (strncmp(line, "MBV1|", 5u) == 0) {
            continue;
        }
        vectors_total++;
        field_count = split_fields(line, fields, 13u);
        if (field_count <= 0) {
            vectors_skipped++;
            continue;
        }
        for (k = 0u; k < (size_t)field_count; k++) {
            char *equals = strchr(fields[k], '=');

            if (equals == NULL) {
                continue;
            }
            *equals = '\0';
            if (strcmp(fields[k], "kind") == 0) {
                kind = equals + 1;
            } else if (strcmp(fields[k], "map") == 0) {
                map = equals + 1;
            } else if (strcmp(fields[k], "bytes") == 0) {
                bytes_text = equals + 1;
            } else if (strcmp(fields[k], "notes") == 0) {
                notes = equals + 1;
            }
        }
        if (kind == NULL || map == NULL || bytes_text == NULL ||
            notes == NULL || strcmp(map, "flat") != 0 ||
            (strcmp(kind, "exec") != 0 && strcmp(kind, "fault") != 0)) {
            vectors_skipped++;
            continue;
        }
        vectors_run++;
        if (strcmp(kind, "exec") == 0) {
            const char *cell = NULL;

            if (strncmp(notes, "cell=", 5u) == 0) {
                cell = notes + 5;
            }
            if (cell == NULL ||
                !find_cell(rows, row_count, cell, &row_index)) {
                fprintf(stderr,
                        "coverage: exec vector names an unknown cell %s\n",
                        (cell == NULL) ? "(missing)" : cell);
                failures++;
            } else if (strcmp(rows[row_index].mnemonic, "undefined") == 0) {
                fprintf(stderr,
                        "coverage: undefined cell %s has an exec vector\n",
                        cell);
                failures++;
            } else {
                exec_seen[row_index] = true;
            }
        } else {
            char cell[GV_FIELD_MAX];

            if (!fault_cell_from_bytes(bytes_text, cell, sizeof(cell)) ||
                !find_cell(rows, row_count, cell, &row_index)) {
                fprintf(stderr,
                        "coverage: fault vector names an unknown cell %s\n",
                        bytes_text);
                failures++;
            } else if (strcmp(rows[row_index].mnemonic, "undefined") != 0) {
                fprintf(stderr,
                        "coverage: valid cell %s has a fault vector\n", cell);
                failures++;
            } else {
                fault_seen[row_index] = true;
            }
        }
    }
    if (ferror(file) != 0) {
        fail("cannot read vector input", vec_path);
        fclose(file);
        return 1;
    }
    fclose(file);

    /*
     * EXPAND rows are valid structural cells (the CE/CF prefix selectors),
     * not executable instructions; their subtable rows carry the vectors.
     */
    for (i = 0u; i < row_count; i++) {
        bool valid = strcmp(rows[i].mnemonic, "undefined") != 0;
        bool expand = strcmp(rows[i].mnemonic, "EXPAND") == 0;

        if (valid) {
            if (!expand) {
                if (exec_seen[i]) {
                    cells_with_exec++;
                } else {
                    fprintf(stderr,
                            "coverage: valid cell %s has no exec vector\n",
                            rows[i].cell);
                    failures++;
                }
            }
            if (fault_seen[i]) {
                fprintf(stderr,
                        "coverage: valid cell %s has a fault vector\n",
                        rows[i].cell);
                failures++;
            }
        } else if (fault_seen[i]) {
            cells_with_fault++;
        } else {
            fprintf(stderr,
                    "coverage: undefined cell %s has no fault vector\n",
                    rows[i].cell);
            failures++;
        }
    }

    printf("cells_total=%lu\n", (unsigned long)row_count);
    printf("cells_valid=%u\n", cells_valid);
    printf("cells_undefined=%u\n", cells_undefined);
    printf("cells_with_exec=%u\n", cells_with_exec);
    printf("cells_with_fault=%u\n", cells_with_fault);
    printf("vectors_total=%lu\n", vectors_total);
    printf("vectors_run=%lu\n", vectors_run);
    printf("vectors_skipped=%lu\n", vectors_skipped);

    if (vectors_run == 0u) {
        fprintf(stderr, "coverage: zero vectors would run\n");
        failures++;
    }
    return (failures == 0) ? 0 : 1;
}

int main(int argc, char **argv)
{
    static gv_row rows[GV_MAX_ROWS];
    size_t count = 0u;
    uint32_t hash = 0u;
    FILE *vec;
    FILE *inc;
    size_t i;
    unsigned skipped_cells = 0u;

    if (argc == 3 && strcmp(argv[1], "--hash") == 0) {
        if (load_table(argv[2], rows, &count, &hash) != 0) {
            return 1;
        }
        printf("%08x\n", hash);
        return 0;
    }
    if (argc == 4 && strcmp(argv[1], "--coverage") == 0) {
        return coverage_mode(argv[2], argv[3]);
    }
    if (argc != 4) {
        fprintf(stderr,
                "Usage: gen-vectors <spec> <vec-output> <inc-output>\n"
                "       gen-vectors --hash <spec>\n"
                "       gen-vectors --coverage <spec> <vec>\n");
        return 2;
    }
    if (load_table(argv[1], rows, &count, &hash) != 0) {
        return 1;
    }

    vec = fopen(argv[2], "w");
    if (vec == NULL) {
        fail("cannot open vector output", argv[2]);
        return 1;
    }
    inc = fopen(argv[3], "w");
    if (inc == NULL) {
        fail("cannot open mirror output", argv[3]);
        fclose(vec);
        return 1;
    }

    memset(gv_mem, 0, sizeof(gv_mem));
    fprintf(vec, "MBV1|fact=%08x|gen=1|seed=0\n", hash);
    fprintf(inc,
            "/* Generated by tools/gen-vectors.c. Do not edit. */\n"
            "#ifndef MB_SYN_VECTORS_INC\n"
            "#define MB_SYN_VECTORS_INC\n\n"
            "#include <stddef.h>\n\n"
            "typedef struct {\n"
            "    const char *name;\n"
            "    const char *kind;\n"
            "    const char *map;\n"
            "    const char *bytes;\n"
            "    const char *initial;\n"
            "    const char *mem;\n"
            "    const char *final;\n"
            "    const char *memdiff;\n"
            "    unsigned cycles;\n"
            "    const char *stop;\n"
            "    const char *source;\n"
            "    const char *cite;\n"
            "    const char *notes;\n"
            "} mb_syn_vector;\n\n"
            "static const mb_syn_vector mb_syn_vectors[] = {\n");

    for (i = 0u; i < count; i++) {
        const gv_row *row = &rows[i];
        char name[GV_FIELD_MAX];
        char initial[256];
        char final[256];
        char bytes_text[64];
        char diff_text[256];
        uint8_t prefix = 0u;
        uint8_t byte = 0u;
        unsigned row_bytes = 0u;

        sanitize_name(name, sizeof(name), row->cell);
        if (strcmp(row->mnemonic, "undefined") == 0) {
            char fault_name[GV_FIELD_MAX + 8u];
            (void)snprintf(fault_name, sizeof(fault_name), "fault_%s", name);
            if (!prefix_value(row->prefix, &prefix) ||
                !parse_hex_byte(row->byte, &byte)) {
                fail("malformed prefix/byte", row->cell);
                fclose(vec);
                fclose(inc);
                return 1;
            }
            if (prefix == 0x00u) {
                (void)snprintf(bytes_text, sizeof(bytes_text), "%02X",
                               (unsigned)byte);
            } else {
                (void)snprintf(bytes_text, sizeof(bytes_text), "%02X %02X",
                               (unsigned)prefix, (unsigned)byte);
            }
            {
                mb_ref_state fault_state;

                apply_case(&fault_state, &gv_cases[0]);
                format_state(initial, sizeof(initial), &fault_state);
            }
            fprintf(vec,
                    "name=%s|kind=fault|map=flat|bytes=%s|initial=%s|mem=-|"
                    "final=-|memdiff=-|cycles=0|stop=unsupported|"
                    "source=SYN|cite=fact-table|notes=undefined cell\n",
                    fault_name, bytes_text, initial);
            fprintf(inc,
                    "    { ");
            emit_inc_string(inc, fault_name);
            fprintf(inc,
                    ", \"fault\", \"flat\", ");
            emit_inc_string(inc, bytes_text);
            fprintf(inc, ", ");
            emit_inc_string(inc, initial);
            fprintf(inc,
                    ", \"-\", \"-\", \"-\", 0u, \"unsupported\", \"SYN\", "
                    "\"fact-table\", \"undefined cell\" },\n");
            continue;
        }
        /*
         * 0xCE and 0xCF are expansion-prefix cells, not standalone
         * instructions. Their subtable rows carry the vectors.
         */
        if (strcmp(row->mnemonic, "EXPAND") == 0) {
            skipped_cells++;
            continue;
        }

        if (!prefix_value(row->prefix, &prefix) ||
            !parse_hex_byte(row->byte, &byte) ||
            !parse_decimal(row->bytes, &row_bytes)) {
            fail("malformed row", row->cell);
            fclose(vec);
            fclose(inc);
            return 1;
        }
        {
            uint8_t code[4] = { 0u, 0u, 0u, 0u };
            size_t code_len = (size_t)row_bytes;
            size_t case_index;
            bool unsupported = false;

            if (code_len > sizeof(code)) {
                fail("instruction is longer than four bytes", row->cell);
                fclose(vec);
                fclose(inc);
                return 1;
            }
            if (prefix == 0x00u) {
                code[0] = byte;
            } else {
                code[0] = prefix;
                code[1] = byte;
            }
            for (case_index = 0u;
                 case_index < sizeof(gv_cases) / sizeof(gv_cases[0]);
                 case_index++) {
                const gv_case *c = &gv_cases[case_index];
                mb_ref_state state;
                mb_ref_result result;
                uint32_t cycles = 0u;
                char exec_name[GV_FIELD_MAX + 16u];
                size_t k;

                memset(gv_mem, 0, GV_INIT_WINDOW);
                apply_case(&state, c);
                if (load_mem(c->mem) != 0) {
                    fail("malformed initial memory", row->cell);
                    fclose(vec);
                    fclose(inc);
                    return 1;
                }
                for (k = 0u; k < code_len; k++) {
                    gv_mem[(size_t)c->pc + k] = code[k];
                }
                format_state(initial, sizeof(initial), &state);
                result = mb_ref_step(&state, code, code_len, &cycles);
                /*
                 * The fact table marks every valid cell, including forms the
                 * reference model and decoder do not implement yet. The
                 * coverage manifest (plan 05-06) reports the gap; the vector
                 * baseline carries exec vectors only for executed forms.
                 */
                if (result.stop == MB_REF_STOP_UNSUPPORTED ||
                    result.stop == MB_REF_STOP_ILLEGAL ||
                    result.diff_overflow) {
                    unsupported = true;
                    break;
                }
                if (result.stop != MB_REF_STOP_NONE) {
                    fprintf(stderr,
                            "gen-vectors: reference model did not execute "
                            "cell %s in case %lu\n",
                            row->cell, (unsigned long)case_index);
                    fclose(vec);
                    fclose(inc);
                    return 1;
                }
                format_state(final, sizeof(final), &result.state);
                format_bytes(bytes_text, sizeof(bytes_text), code, code_len);
                format_diff(diff_text, sizeof(diff_text), &result);
                (void)snprintf(exec_name, sizeof(exec_name), "exec_%s_s%lu",
                               name, (unsigned long)(case_index + 1u));
                fprintf(vec,
                        "name=%s|kind=exec|map=flat|bytes=%s|initial=%s|"
                        "mem=%s|final=%s|memdiff=%s|cycles=%u|stop=none|"
                        "source=SYN|cite=fact-table|notes=cell=%s\n",
                        exec_name, bytes_text, initial, c->mem, final,
                        diff_text, (unsigned)result.cycles, row->cell);
                fprintf(inc, "    { ");
                emit_inc_string(inc, exec_name);
                fprintf(inc, ", \"exec\", \"flat\", ");
                emit_inc_string(inc, bytes_text);
                fprintf(inc, ", ");
                emit_inc_string(inc, initial);
                fprintf(inc, ", ");
                emit_inc_string(inc, c->mem);
                fprintf(inc, ", ");
                emit_inc_string(inc, final);
                fprintf(inc, ", ");
                emit_inc_string(inc, diff_text);
                fprintf(inc, ", %uu, \"none\", \"SYN\", \"fact-table\", ",
                        (unsigned)result.cycles);
                emit_inc_string(inc, row->cell);
                fprintf(inc, " },\n");
            }
            if (unsupported) {
                skipped_cells++;
                continue;
            }
        }
    }

    if (skipped_cells > 0u) {
        fprintf(stderr,
                "gen-vectors: skipped %u valid cell(s) the reference model "
                "does not execute\n",
                skipped_cells);
    }

    fprintf(inc,
            "};\n\n"
            "static const size_t mb_syn_vector_count =\n"
            "    sizeof(mb_syn_vectors) / sizeof(mb_syn_vectors[0]);\n\n"
            "#endif /* MB_SYN_VECTORS_INC */\n");
    if (fclose(vec) != 0 || fclose(inc) != 0) {
        fail("cannot close output", "");
        return 1;
    }
    return 0;
}
