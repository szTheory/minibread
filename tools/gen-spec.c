/*
 * gen-spec: validate the original S1C88 fact table and emit the C mirror.
 *
 * The input is tools/isa/s1c88_spec.inc, a line-oriented, pipe-separated,
 * cited expression of functional facts from the Epson S1C88 Core CPU Manual
 * (MF658-05, 2001). This tool is a build-time lint and generator; it is not
 * part of the shipped core.
 *
 * Schema (one header line, then one row per cell):
 *   cell|prefix|byte|mnemonic|operands|bytes|cycles_max|cycles_taken|
 *   cycles_not_taken|flags|model|cite|note
 *
 * Validation: every cell appears once, every mnemonic is known, every row
 * carries a citation, and the table holds at most 768 cells (256 first-byte,
 * 256 CE, 256 CF). The parser uses fixed-size arrays and bounded loops; no
 * malloc.
 *
 * Usage:
 *   gen-spec <spec> <output-c>
 *   gen-spec --report <spec>
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GS_MAX_ROWS 768
#define GS_MAX_FIELDS 13
#define GS_FIELD_MAX 128
#define GS_LINE_MAX 1024
#define GS_HEADER \
    "cell|prefix|byte|mnemonic|operands|bytes|cycles_max|cycles_taken|" \
    "cycles_not_taken|flags|model|cite|note"

typedef struct {
    char cell[GS_FIELD_MAX];
    char prefix[GS_FIELD_MAX];
    char byte[GS_FIELD_MAX];
    char mnemonic[GS_FIELD_MAX];
    char operands[GS_FIELD_MAX];
    char bytes[GS_FIELD_MAX];
    char cycles_max[GS_FIELD_MAX];
    char cycles_taken[GS_FIELD_MAX];
    char cycles_not_taken[GS_FIELD_MAX];
    char flags[GS_FIELD_MAX];
    char model[GS_FIELD_MAX];
    char cite[GS_FIELD_MAX];
    char note[GS_FIELD_MAX];
} gs_row;

static const char *const gs_mnemonics[] = {
    "LD", "ADD", "ADC", "SUB", "SBC", "AND", "OR", "CP", "XOR",
    "INC", "DEC", "NOP", "PUSH", "POP", "CARS", "RET", "JRS", "JRL",
    "CARL", "DJR", "JP", "CALL", "INT", "RETE", "RETS", "HALT",
    "SLP", "EX", "SWAP", "BIT", "CPL", "NEG", "MLT", "DIV", "SEP",
    "PACK", "UPCK", "RL", "RLC", "RR", "RRC", "SLA", "SLL", "SRA",
    "SRL", "EXPAND", "undefined"
};

static void fail(const char *message, const char *detail)
{
    if (detail != NULL && detail[0] != '\0') {
        fprintf(stderr, "gen-spec: %s: %s\n", message, detail);
    } else {
        fprintf(stderr, "gen-spec: %s\n", message);
    }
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

static bool parse_prefix(const char *text, uint8_t *out)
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

static bool parse_decimal(const char *text, unsigned max, unsigned *out)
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
        if (value > max) {
            return false;
        }
    }
    *out = value;
    return true;
}

static bool parse_cycles(const char *text, unsigned *out)
{
    if (strcmp(text, "-") == 0) {
        *out = 0u;
        return true;
    }
    return parse_decimal(text, 255u, out);
}

static bool mnemonic_known(const char *name)
{
    size_t i;

    for (i = 0u; i < sizeof(gs_mnemonics) / sizeof(gs_mnemonics[0]); i++) {
        if (strcmp(name, gs_mnemonics[i]) == 0) {
            return true;
        }
    }
    return false;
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

static bool copy_field(char *dest, const char *source)
{
    size_t len = strlen(source);

    if (len >= (size_t)GS_FIELD_MAX) {
        return false;
    }
    memcpy(dest, source, len + 1u);
    return true;
}

/*
 * Parse and validate one row. Returns 0 on success, 1 on a reported error.
 */
static int parse_row(char **fields, gs_row *row, size_t line_no)
{
    uint8_t prefix = 0u;
    uint8_t byte = 0u;
    char expected[GS_FIELD_MAX];
    unsigned bytes = 0u;
    unsigned cycles = 0u;
    unsigned taken = 0u;
    unsigned not_taken = 0u;
    int written;

    if (!copy_field(row->cell, fields[0]) ||
        !copy_field(row->prefix, fields[1]) ||
        !copy_field(row->byte, fields[2]) ||
        !copy_field(row->mnemonic, fields[3]) ||
        !copy_field(row->operands, fields[4]) ||
        !copy_field(row->bytes, fields[5]) ||
        !copy_field(row->cycles_max, fields[6]) ||
        !copy_field(row->cycles_taken, fields[7]) ||
        !copy_field(row->cycles_not_taken, fields[8]) ||
        !copy_field(row->flags, fields[9]) ||
        !copy_field(row->model, fields[10]) ||
        !copy_field(row->cite, fields[11]) ||
        !copy_field(row->note, fields[12])) {
        fprintf(stderr, "gen-spec: line %lu field is too long\n",
                (unsigned long)line_no);
        return 1;
    }

    if (!parse_prefix(row->prefix, &prefix)) {
        fprintf(stderr,
                "gen-spec: line %lu cell %s has an unknown prefix '%s'\n",
                (unsigned long)line_no, row->cell, row->prefix);
        return 1;
    }
    if (!parse_hex_byte(row->byte, &byte)) {
        fprintf(stderr,
                "gen-spec: line %lu cell %s has an invalid byte '%s'\n",
                (unsigned long)line_no, row->cell, row->byte);
        return 1;
    }
    if (strcmp(row->prefix, "0") == 0) {
        written = snprintf(expected, sizeof(expected), "0:%02X",
                           (unsigned)byte);
    } else {
        written = snprintf(expected, sizeof(expected), "%s:%02X",
                           row->prefix, (unsigned)byte);
    }
    if (written < 0 || (size_t)written >= sizeof(expected) ||
        strcmp(expected, row->cell) != 0) {
        fprintf(stderr,
                "gen-spec: line %lu cell '%s' does not match prefix/byte "
                "('%s')\n",
                (unsigned long)line_no, row->cell, expected);
        return 1;
    }
    if (!parse_decimal(row->bytes, 4u, &bytes) || bytes == 0u) {
        fprintf(stderr, "gen-spec: line %lu has an invalid byte count '%s'\n",
                (unsigned long)line_no, row->bytes);
        return 1;
    }
    if (!parse_cycles(row->cycles_max, &cycles) ||
        !parse_cycles(row->cycles_taken, &taken) ||
        !parse_cycles(row->cycles_not_taken, &not_taken)) {
        fprintf(stderr, "gen-spec: line %lu has an invalid cycle value\n",
                (unsigned long)line_no);
        return 1;
    }
    if (!mnemonic_known(row->mnemonic)) {
        fprintf(stderr,
                "gen-spec: line %lu cell %s has an unknown mnemonic '%s'\n",
                (unsigned long)line_no, row->cell, row->mnemonic);
        return 1;
    }
    if (row->cite[0] == '\0' || strcmp(row->cite, "-") == 0) {
        fprintf(stderr, "gen-spec: line %lu cell %s has no citation\n",
                (unsigned long)line_no, row->cell);
        return 1;
    }
    return 0;
}

static bool row_is_valid(const gs_row *row)
{
    return strcmp(row->mnemonic, "undefined") != 0;
}

/*
 * Every cell in the first-byte, CE and CF spaces must appear exactly once.
 * Duplicates are rejected while loading; this pass rejects a missing cell.
 * The table is the coverage denominator, so a gap is a lint failure rather
 * than a smaller report.
 */
static int check_complete(const gs_row *rows, size_t count)
{
    bool seen[3][256];
    size_t i;
    unsigned pi;
    unsigned byte;

    memset(seen, 0, sizeof(seen));
    for (i = 0u; i < count; i++) {
        uint8_t prefix = 0u;
        uint8_t value = 0u;

        (void)parse_prefix(rows[i].prefix, &prefix);
        (void)parse_hex_byte(rows[i].byte, &value);
        pi = (prefix == 0x00u) ? 0u : ((prefix == 0xCEu) ? 1u : 2u);
        seen[pi][value] = true;
    }
    for (pi = 0u; pi < 3u; pi++) {
        for (byte = 0u; byte < 256u; byte++) {
            if (!seen[pi][byte]) {
                fprintf(stderr, "gen-spec: missing cell %s:%02X\n",
                        (pi == 0u) ? "0" : ((pi == 1u) ? "CE" : "CF"),
                        (unsigned)byte);
                return 1;
            }
        }
    }
    return 0;
}

static int load_table(const char *path, gs_row *rows, size_t *out_count)
{
    FILE *file;
    char line[GS_LINE_MAX];
    size_t count = 0u;
    size_t line_no = 0u;
    bool header_seen = false;
    int status = 0;

    file = fopen(path, "r");
    if (file == NULL) {
        fail("cannot open input", path);
        return 1;
    }

    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *fields[GS_MAX_FIELDS];
        int field_count;
        size_t i;

        line_no++;
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fail("line is longer than the parser buffer", path);
            status = 1;
            break;
        }
        trim_eol(line);
        if (line[0] == '\0') {
            continue;
        }
        /*
         * Header notes are comments. They carry the derivation and the
         * 608-as-a-type-count reconciliation, so they are part of the
         * reviewable table rather than the generator.
         */
        if (line[0] == '#') {
            continue;
        }
        if (!header_seen) {
            if (strcmp(line, GS_HEADER) != 0) {
                fprintf(stderr,
                        "gen-spec: %s line %lu is not the expected header\n",
                        path, (unsigned long)line_no);
                status = 1;
                break;
            }
            header_seen = true;
            continue;
        }
        if (count >= GS_MAX_ROWS) {
            fprintf(stderr,
                    "gen-spec: %s exceeds the %d-cell bound\n", path,
                    GS_MAX_ROWS);
            status = 1;
            break;
        }
        field_count = split_fields(line, fields, GS_MAX_FIELDS);
        if (field_count != GS_MAX_FIELDS) {
            fprintf(stderr,
                    "gen-spec: %s line %lu has %d fields; expected %d\n",
                    path, (unsigned long)line_no, field_count, GS_MAX_FIELDS);
            status = 1;
            break;
        }
        if (parse_row(fields, &rows[count], line_no) != 0) {
            status = 1;
            break;
        }
        for (i = 0u; i < count; i++) {
            if (strcmp(rows[i].cell, rows[count].cell) == 0) {
                fprintf(stderr, "gen-spec: %s line %lu duplicates cell %s\n",
                        path, (unsigned long)line_no, rows[count].cell);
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
    if (!header_seen) {
        fail("input has no header", path);
        return 1;
    }
    if (count == 0u) {
        fail("input has no rows", path);
        return 1;
    }
    if (check_complete(rows, count) != 0) {
        return 1;
    }
    *out_count = count;
    return 0;
}

static int emit_string(FILE *out, const char *text)
{
    const char *cursor;

    if (fputc('"', out) == EOF) {
        return 1;
    }
    for (cursor = text; *cursor != '\0'; cursor++) {
        unsigned char c = (unsigned char)*cursor;

        if (c == '"' || c == '\\') {
            if (fputc('\\', out) == EOF || fputc((int)c, out) == EOF) {
                return 1;
            }
        } else if (c < 0x20u || c == 0x7Fu || c >= 0x80u) {
            return 1;
        } else if (fputc((int)c, out) == EOF) {
            return 1;
        }
    }
    return fputc('"', out) == EOF ? 1 : 0;
}

static int emit_table(FILE *out, const gs_row *rows, size_t count)
{
    size_t i;

    if (fprintf(out,
                "/* Generated by tools/gen-spec.c from "
                "tools/isa/s1c88_spec.inc. Do not edit. */\n"
                "#ifndef MB_ISA_SPEC_INC\n"
                "#define MB_ISA_SPEC_INC\n\n"
                "#include <stdbool.h>\n"
                "#include <stddef.h>\n"
                "#include <stdint.h>\n\n"
                "typedef struct {\n"
                "    uint8_t prefix;\n"
                "    uint8_t byte;\n"
                "    const char *cell;\n"
                "    const char *mnemonic;\n"
                "    const char *operands;\n"
                "    uint8_t bytes;\n"
                "    uint8_t cycles_max;\n"
                "    uint8_t cycles_taken;\n"
                "    uint8_t cycles_not_taken;\n"
                "    const char *flags;\n"
                "    const char *model;\n"
                "    const char *cite;\n"
                "    const char *note;\n"
                "    bool valid;\n"
                "} mb_isa_row;\n\n"
                "static const mb_isa_row mb_isa_table[] = {\n") < 0) {
        return 1;
    }

    for (i = 0u; i < count; i++) {
        const gs_row *row = &rows[i];
        uint8_t prefix = 0u;
        uint8_t byte = 0u;
        unsigned bytes = 0u;
        unsigned cycles = 0u;
        unsigned taken = 0u;
        unsigned not_taken = 0u;

        (void)parse_prefix(row->prefix, &prefix);
        (void)parse_hex_byte(row->byte, &byte);
        (void)parse_decimal(row->bytes, 4u, &bytes);
        (void)parse_cycles(row->cycles_max, &cycles);
        (void)parse_cycles(row->cycles_taken, &taken);
        (void)parse_cycles(row->cycles_not_taken, &not_taken);

        if (fprintf(out, "    { 0x%02Xu, 0x%02Xu, ", (unsigned)prefix,
                    (unsigned)byte) < 0 ||
            emit_string(out, row->cell) != 0 ||
            fputs(", ", out) == EOF ||
            emit_string(out, row->mnemonic) != 0 ||
            fputs(", ", out) == EOF ||
            emit_string(out, row->operands) != 0 ||
            fprintf(out, ", %uu, %uu, %uu, %uu, ", bytes, cycles, taken,
                    not_taken) < 0 ||
            emit_string(out, row->flags) != 0 ||
            fputs(", ", out) == EOF ||
            emit_string(out, row->model) != 0 ||
            fputs(", ", out) == EOF ||
            emit_string(out, row->cite) != 0 ||
            fputs(", ", out) == EOF ||
            emit_string(out, row->note) != 0 ||
            fprintf(out, ", %s },\n", row_is_valid(row) ? "true" : "false") <
                0) {
            return 1;
        }
    }

    if (fprintf(out,
                "};\n\n"
                "static const size_t mb_isa_table_count =\n"
                "    sizeof(mb_isa_table) / sizeof(mb_isa_table[0]);\n\n"
                "static const mb_isa_row *mb_isa_lookup(uint8_t prefix, "
                "uint8_t byte)\n"
                "{\n"
                "    size_t i;\n\n"
                "    for (i = 0u; i < mb_isa_table_count; i++) {\n"
                "        if (mb_isa_table[i].prefix == prefix &&\n"
                "            mb_isa_table[i].byte == byte) {\n"
                "            return &mb_isa_table[i];\n"
                "        }\n"
                "    }\n"
                "    return NULL;\n"
                "}\n\n"
                "#endif /* MB_ISA_SPEC_INC */\n") < 0) {
        return 1;
    }
    return 0;
}

static void print_report(const gs_row *rows, size_t count)
{
    size_t i;
    unsigned valid = 0u;
    unsigned undefined = 0u;

    for (i = 0u; i < count; i++) {
        if (row_is_valid(&rows[i])) {
            valid++;
        } else {
            undefined++;
        }
    }
    printf("cells_total=%lu\n", (unsigned long)count);
    printf("cells_valid=%u\n", valid);
    printf("cells_undefined=%u\n", undefined);
}

static void usage(void)
{
    fprintf(stderr,
            "Usage: gen-spec <spec> <output-c>\n"
            "       gen-spec --report <spec>\n");
}

int main(int argc, char **argv)
{
    static gs_row rows[GS_MAX_ROWS];
    size_t count = 0u;

    if (argc == 3 && strcmp(argv[1], "--report") == 0) {
        if (load_table(argv[2], rows, &count) != 0) {
            return 1;
        }
        print_report(rows, count);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--report") != 0) {
        FILE *out;

        if (load_table(argv[1], rows, &count) != 0) {
            return 1;
        }
        out = fopen(argv[2], "w");
        if (out == NULL) {
            fail("cannot open output", argv[2]);
            return 1;
        }
        if (emit_table(out, rows, count) != 0) {
            fail("cannot write output", argv[2]);
            fclose(out);
            return 1;
        }
        if (fclose(out) != 0) {
            fail("cannot close output", argv[2]);
            return 1;
        }
        return 0;
    }
    usage();
    return 2;
}
