/*
 * Report validator.
 *
 * With no arguments it formats constructed pass, frames_elapsed and fault
 * states through mb_report_json, reads each document back and asserts the
 * fixed schema and fields.
 *
 * With arguments it reads a document produced by the runner:
 *   test_report <json-file> pass|fault|check_failure [reason]
 *               [--address N] [--min-cycles N]
 *   test_report <json-file> frames [--frames N] [--lit-pixels N]
 * It exits nonzero on a missing or wrong field. Plans 01-04 and 01-05 pass the
 * exact reason and address for every fault case; the frames mode validates a
 * frame-limited run's schema-2 fields.
 */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/report.h"
#include "test.h"

/* Return the value position for "key": ... or NULL. */
static const char *find_key(const char *json, const char *key)
{
    char pattern[64];
    size_t n = strlen(key);
    const char *p;

    if (n + 3u > sizeof(pattern)) {
        return NULL;
    }
    pattern[0] = '"';
    memcpy(pattern + 1, key, n);
    pattern[n + 1] = '"';
    pattern[n + 2] = '\0';

    p = strstr(json, pattern);
    if (p == NULL) {
        return NULL;
    }
    p += n + 2u;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    if (*p != ':') {
        return NULL;
    }
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    return p;
}

static int json_int(const char *json, const char *key, long long *out)
{
    const char *p = find_key(json, key);
    char *end = NULL;
    long long value;

    if (p == NULL) {
        return -1;
    }
    errno = 0;
    value = strtoll(p, &end, 10);
    if (end == p || errno == ERANGE) {
        return -1;
    }
    *out = value;
    return 0;
}

/*
 * Return the first key position after an anchor string, or NULL. The report
 * now has more than one "writes" key (the cart object and the eeprom object),
 * so eeprom lookups must be scoped to their own object.
 */
static const char *find_key_in(const char *json, const char *anchor,
                               const char *key)
{
    const char *base = strstr(json, anchor);

    if (base == NULL) {
        return NULL;
    }
    return find_key(base, key);
}

static int json_int_in(const char *json, const char *anchor, const char *key,
                       long long *out)
{
    const char *p = find_key_in(json, anchor, key);
    char *end = NULL;
    long long value;

    if (p == NULL) {
        return -1;
    }
    errno = 0;
    value = strtoll(p, &end, 10);
    if (end == p || errno == ERANGE) {
        return -1;
    }
    *out = value;
    return 0;
}

static int json_string(const char *json, const char *key, char *out,
                       size_t capacity)
{
    const char *p = find_key(json, key);
    size_t len = 0u;

    if (p == NULL || *p != '"') {
        return -1;
    }
    p++;
    while (*p != '\0' && *p != '"') {
        if (len + 1u >= capacity) {
            return -1;
        }
        out[len++] = *p++;
    }
    if (*p != '"') {
        return -1;
    }
    out[len] = '\0';
    return 0;
}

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

static int read_path(const char *path, char *buffer, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t count;

    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    count = fread(buffer, 1u, capacity - 1u, file);
    if (ferror(file) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        return 1;
    }
    buffer[count] = '\0';
    fclose(file);
    return 0;
}

static int assert_common(const char *json, const char *expect_status)
{
    char status[32];
    char cart_layout[32];
    char boot_mode[32];
    char opcode_hex[64];
    long long schema = -1;
    long long cycles = -1;
    long long bank = -1;
    long long a = -1;
    long long sp = -1;

    TEST_ASSERT_EQ(0, json_int(json, "schema", &schema));
    TEST_ASSERT_EQ(MB_JSON_SCHEMA_VERSION, schema);
    TEST_ASSERT_EQ(0, json_string(json, "status", status, sizeof(status)));
    TEST_ASSERT_TRUE(strcmp(status, expect_status) == 0);
    TEST_ASSERT_EQ(0, json_int(json, "cycles", &cycles));
    TEST_ASSERT_TRUE(cycles >= 0);
    TEST_ASSERT_EQ(0, json_int(json, "bank", &bank));
    TEST_ASSERT_TRUE(find_key(json, "registers") != NULL);
    TEST_ASSERT_EQ(0, json_int(json, "a", &a));
    TEST_ASSERT_EQ(0, json_int(json, "sp", &sp));
    TEST_ASSERT_TRUE(find_key(json, "opcode") != NULL);
    TEST_ASSERT_EQ(0, json_string(json, "opcode_hex", opcode_hex,
                                  sizeof(opcode_hex)));
    /* Schema 2: every document carries the frame count and the display object. */
    TEST_ASSERT_TRUE(find_key(json, "frames") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "display") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "lit_pixels") != NULL);
    /*
     * Schema 5: the display hash fields and the top-level prc evidence object.
     * The prc object is counts and fixed register values only.
     */
    {
        static const char *const prc_keys[] = {
            "mode_writes", "mode_last", "rate_writes", "rate_last",
            "scroll_x_writes", "scroll_y_writes", "scroll_x_last",
            "scroll_y_last", "origin_x", "origin_y", "map_base_last",
            "sprite_base_last", "map_nonzero", "copy_enabled_writes",
            "oam_bit6_set"
        };
        long long value = -1;
        size_t k;

        TEST_ASSERT_TRUE(find_key(json, "frame_hash") != NULL);
        TEST_ASSERT_EQ(0, json_int(json, "frame_hash_count", &value));
        TEST_ASSERT_TRUE(value >= 0);
        TEST_ASSERT_EQ(0, json_int(json, "distinct_frame_hashes", &value));
        TEST_ASSERT_TRUE(value >= 0);
        TEST_ASSERT_TRUE(find_key(json, "prc") != NULL);
        for (k = 0u; k < sizeof(prc_keys) / sizeof(prc_keys[0]); k++) {
            TEST_ASSERT_EQ(0,
                           json_int_in(json, "\"prc\"", prc_keys[k], &value));
            TEST_ASSERT_TRUE(value >= 0);
        }
        TEST_ASSERT_TRUE(find_key_in(json, "\"prc\"",
                                     "oam_flag_histogram") != NULL);
    }
    /*
     * Schema 6: the direct LCD counts object. It carries counts and pointer
     * values only, never private content.
     */
    {
        static const char *const lcd_keys[] = {
            "command_writes", "data_writes", "unknown_commands",
            "out_of_range_writes", "reads", "display_on", "page_last",
            "column_last"
        };
        long long value = -1;
        size_t k;

        TEST_ASSERT_TRUE(find_key(json, "lcd") != NULL);
        for (k = 0u; k < sizeof(lcd_keys) / sizeof(lcd_keys[0]); k++) {
            TEST_ASSERT_EQ(0,
                           json_int_in(json, "\"lcd\"", lcd_keys[k], &value));
            TEST_ASSERT_TRUE(value >= 0);
        }
    }
    /* Schema 3: every document states the resolved cartridge layout. */
    TEST_ASSERT_EQ(0, json_string(json, "cart_layout", cart_layout,
                                  sizeof(cart_layout)));
    TEST_ASSERT_TRUE(cart_layout[0] != '\0');
    /* Schema 3: every document states the explicit boot mode. */
    TEST_ASSERT_EQ(0, json_string(json, "boot_mode", boot_mode,
                                  sizeof(boot_mode)));
    TEST_ASSERT_TRUE(strcmp(boot_mode, "authored") == 0 ||
                     strcmp(boot_mode, "stock") == 0 ||
                     strcmp(boot_mode, "fast") == 0);
    /*
     * Schema 8 tags: evidence is the closed class, cart_mode is retail or
     * preview, and predicate_profile is the fixed Phase 8 name. A fast or
     * preview run can never carry "retail".
     */
    {
        char evidence[16];
        char cart_mode[16];
        char profile[16];

        TEST_ASSERT_EQ(0, json_string(json, "evidence", evidence,
                                      sizeof(evidence)));
        TEST_ASSERT_TRUE(strcmp(evidence, "SYN") == 0 ||
                         strcmp(evidence, "REF") == 0 ||
                         strcmp(evidence, "HW") == 0 ||
                         strcmp(evidence, "FRONTEND") == 0 ||
                         strcmp(evidence, "LOCAL") == 0);
        TEST_ASSERT_EQ(0, json_string(json, "cart_mode", cart_mode,
                                      sizeof(cart_mode)));
        TEST_ASSERT_TRUE(strcmp(cart_mode, "retail") == 0 ||
                         strcmp(cart_mode, "preview") == 0);
        TEST_ASSERT_EQ(0, json_string(json, "predicate_profile", profile,
                                      sizeof(profile)));
        TEST_ASSERT_TRUE(strcmp(profile, "phase8-v1") == 0);
        if (strcmp(boot_mode, "fast") == 0) {
            TEST_ASSERT_TRUE(strcmp(cart_mode, "retail") != 0);
        }
    }
    /*
     * Schema 8: the ptm object carries per-unit write counts and the total
     * underflow/compare raise counts. It is counts only.
     */
    {
        long long value = -1;

        TEST_ASSERT_TRUE(find_key(json, "ptm") != NULL);
        TEST_ASSERT_TRUE(find_key_in(json, "\"ptm\"", "unit_writes") != NULL);
        TEST_ASSERT_EQ(0, json_int_in(json, "\"ptm\"", "underflow_raises",
                                      &value));
        TEST_ASSERT_TRUE(value >= 0);
        TEST_ASSERT_EQ(0, json_int_in(json, "\"ptm\"", "compare_raises",
                                      &value));
        TEST_ASSERT_TRUE(value >= 0);
    }
    /* Schema 3: every document carries the stored BIOS identity detail. */
    TEST_ASSERT_TRUE(find_key(json, "bios_identity") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "checked") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "size_ok") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "vector_ok") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "nintendo_ok") != NULL);
    /* Schema 3: the cart object carries writes and the write policy. */
    TEST_ASSERT_TRUE(find_key(json, "cart") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"cart\": {\"writes\":") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "write_policy") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "unmodeled_reads") != NULL);
    /* Schema 3: the fault kind and step index are fixed fields. */
    TEST_ASSERT_TRUE(find_key(json, "fault_kind") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "step_index") != NULL);
    /*
     * Schema 4: every full document carries the handoff object and one
     * fault_phase string. fault_phase is a closed set; the mapping itself is
     * asserted by constructed_fault_phase below.
     */
    TEST_ASSERT_TRUE(find_key(json, "handoff") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "reached") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "cycles") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "instr_pc") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "instr_pc_hex") != NULL);
    /* Schema 4: the complete captured handoff state and the stock assertion. */
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "sp") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "b") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "a") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "br") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "hl") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "sc") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "cb") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "nb") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "ram_cleared") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "prc_mode") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "prc_rate") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "cart_type") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "cart_type_raw") !=
                     NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"handoff\"", "state_ok") != NULL);
    {
        char phase[16];

        TEST_ASSERT_EQ(0, json_string(json, "fault_phase", phase,
                                      sizeof(phase)));
        TEST_ASSERT_TRUE(strcmp(phase, "bios") == 0 ||
                         strcmp(phase, "none") == 0 ||
                         strcmp(phase, "game") == 0);
    }
    /* The eeprom object is always present; writes and reads are numbers. */
    TEST_ASSERT_TRUE(find_key(json, "eeprom") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "writes") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "reads") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "readback") != NULL);
    /*
     * Schema 8 save evidence: the raw-payload hashes, the change flag, the
     * first/last write addresses and the fresh-process object.
     */
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "before_crc32") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "after_crc32") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "changed") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"",
                                 "first_write_addr") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"",
                                 "last_write_addr") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"eeprom\"", "fresh_process") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"fresh_process\"", "loaded") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"fresh_process\"", "reads") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"fresh_process\"", "writes") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"fresh_process\"",
                                 "before_crc32") != NULL);
    TEST_ASSERT_TRUE(find_key_in(json, "\"fresh_process\"",
                                 "after_crc32") != NULL);
    /*
     * Schema 8: the input causality object. events, events_delivered, polls
     * and edge are counts; the two first-frame fields are null before the
     * first apply, so only their presence is asserted here.
     */
    {
        static const char *const input_keys[] = {
            "events", "events_delivered", "polls", "edge"
        };
        long long value = -1;
        size_t k;

        TEST_ASSERT_TRUE(find_key(json, "input") != NULL);
        for (k = 0u; k < sizeof(input_keys) / sizeof(input_keys[0]); k++) {
            TEST_ASSERT_EQ(0,
                           json_int_in(json, "\"input\"", input_keys[k],
                                       &value));
            TEST_ASSERT_TRUE(value >= 0);
        }
        TEST_ASSERT_TRUE(find_key_in(json, "\"input\"",
                                     "first_event_frame") != NULL);
        TEST_ASSERT_TRUE(find_key_in(json, "\"input\"",
                                     "first_applied_frame") != NULL);
    }
    /*
     * Schema 8: the rtc object carries the guest-cycle seconds counter, the
     * last guest-written control byte and the handled read/write counts. It is
     * an object, not the retired scalar, and every field is a number.
     */
    {
        static const char *const rtc_keys[] = {
            "seconds", "ctrl_last", "writes", "reads"
        };
        long long value = -1;
        size_t k;

        TEST_ASSERT_TRUE(find_key(json, "rtc") != NULL);
        for (k = 0u; k < sizeof(rtc_keys) / sizeof(rtc_keys[0]); k++) {
            TEST_ASSERT_EQ(0,
                           json_int_in(json, "\"rtc\"", rtc_keys[k], &value));
            TEST_ASSERT_TRUE(value >= 0);
        }
    }
    return 0;
}

static int assert_pass(const char *json)
{
    char reason[64];
    long long cycles = -1;
    long long address = -1;
    long long value = -1;

    if (assert_common(json, "pass") != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, json_string(json, "reason", reason, sizeof(reason)));
    TEST_ASSERT_TRUE(strcmp(reason, "marker_reached") == 0);
    TEST_ASSERT_EQ(0, json_int(json, "cycles", &cycles));
    TEST_ASSERT_EQ(44, cycles);
    TEST_ASSERT_TRUE(find_key(json, "marker") != NULL);
    TEST_ASSERT_EQ(0, json_int(json, "address", &address));
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, address);
    TEST_ASSERT_EQ(0, json_int(json, "value", &value));
    TEST_ASSERT_EQ(MB_CART_MARKER_VALUE, value);
    return 0;
}

static int assert_check_failure(const char *json)
{
    char reason[64];
    long long value = -1;

    if (assert_common(json, "check_failure") != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, json_string(json, "reason", reason, sizeof(reason)));
    TEST_ASSERT_TRUE(strcmp(reason, "marker_reached") == 0);
    TEST_ASSERT_TRUE(find_key(json, "marker") != NULL);
    TEST_ASSERT_EQ(0, json_int(json, "value", &value));
    TEST_ASSERT_TRUE(value != MB_CART_MARKER_VALUE);
    return 0;
}

/*
 * A budget stop is a non-fault device-wait marker: status "stopped", reason
 * "cycle_budget_exhausted", fault kind "none" and no effective address. The
 * runner still maps it to exit code 3.
 */
static int assert_stopped(const char *json, int have_min_cycles,
                          long long min_cycles)
{
    char reason[64];
    char kind[32];
    long long cycles = -1;

    if (assert_common(json, "stopped") != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, json_string(json, "reason", reason, sizeof(reason)));
    TEST_ASSERT_TRUE(strcmp(reason, "cycle_budget_exhausted") == 0);
    TEST_ASSERT_EQ(0, json_string(json, "fault_kind", kind, sizeof(kind)));
    TEST_ASSERT_TRUE(strcmp(kind, "none") == 0);
    TEST_ASSERT_TRUE(find_key(json, "effective_address") == NULL);
    TEST_ASSERT_EQ(0, json_int(json, "cycles", &cycles));
    if (have_min_cycles) {
        TEST_ASSERT_TRUE(cycles >= min_cycles);
    }
    return 0;
}

static int assert_fault(const char *json, const char *expect_reason,
                        int have_address, long long expect_address,
                        int have_min_cycles, long long min_cycles)
{
    char reason[64];
    char opcode_hex[64];
    long long cycles = -1;
    long long address = -1;

    if (assert_common(json, "fault") != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, json_string(json, "reason", reason, sizeof(reason)));
    if (expect_reason != NULL) {
        TEST_ASSERT_TRUE(strcmp(reason, expect_reason) == 0);
    }
    TEST_ASSERT_TRUE(strcmp(reason, "marker_reached") != 0);
    TEST_ASSERT_EQ(0, json_int(json, "cycles", &cycles));
    if (have_min_cycles) {
        TEST_ASSERT_TRUE(cycles >= min_cycles);
    }
    if (strcmp(reason, "unsupported_opcode") == 0) {
        TEST_ASSERT_EQ(0, json_string(json, "opcode_hex", opcode_hex,
                                      sizeof(opcode_hex)));
        TEST_ASSERT_TRUE(opcode_hex[0] != '\0');
    }
    if (strcmp(reason, "illegal_access") == 0) {
        TEST_ASSERT_TRUE(find_key(json, "address") != NULL);
    }
    if (have_address) {
        TEST_ASSERT_EQ(0, json_int(json, "address", &address));
        TEST_ASSERT_EQ(expect_address, address);
    }
    return 0;
}

static int assert_frames(const char *json, int have_frames,
                         long long expect_frames, int have_lit,
                         long long expect_lit, int have_audio_samples,
                         long long expect_audio_samples,
                         int have_audio_peak, long long expect_audio_peak,
                         int have_eeprom_writes,
                         long long expect_eeprom_writes,
                         int have_eeprom_reads, long long expect_eeprom_reads,
                         int have_eeprom_readback,
                         long long expect_eeprom_readback)
{
    char reason[64];
    long long frames = -1;
    long long lit = -1;
    long long samples = -1;
    long long rate = -1;
    long long peak = -1;
    long long writes = -1;
    long long reads = -1;
    long long readback = -1;

    if (assert_common(json, "pass") != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(0, json_string(json, "reason", reason, sizeof(reason)));
    TEST_ASSERT_TRUE(strcmp(reason, "frames_elapsed") == 0);
    TEST_ASSERT_EQ(0, json_int(json, "frames", &frames));
    if (have_frames) {
        TEST_ASSERT_EQ(expect_frames, frames);
    }
    TEST_ASSERT_EQ(0, json_int(json, "lit_pixels", &lit));
    if (have_lit) {
        TEST_ASSERT_EQ(expect_lit, lit);
    }
    /* The audio object is always present; samples and peak are asserted. */
    TEST_ASSERT_TRUE(find_key(json, "audio") != NULL);
    TEST_ASSERT_EQ(0, json_int(json, "samples", &samples));
    TEST_ASSERT_EQ(0, json_int(json, "rate", &rate));
    TEST_ASSERT_EQ(MB_AUDIO_RATE, rate);
    TEST_ASSERT_EQ(0, json_int(json, "peak", &peak));
    TEST_ASSERT_TRUE(strstr(json, "\"clipped\": false") != NULL);
    if (have_audio_samples) {
        TEST_ASSERT_EQ(expect_audio_samples, samples);
    }
    if (have_audio_peak) {
        TEST_ASSERT_EQ(expect_audio_peak, peak);
    }
    /*
     * Schema 8: the audio object carries the bounded window array and the
     * counts-only summary. The array may be empty for a run shorter than one
     * 72-frame window; the summary keys are always present.
     */
    {
        static const char *const summary_keys[] = {
            "active_windows", "audible_windows", "distinct_zcr",
            "clip_permille_max"
        };
        long long value = -1;
        size_t k;

        TEST_ASSERT_TRUE(find_key(json, "windows") != NULL);
        TEST_ASSERT_TRUE(find_key(json, "summary") != NULL);
        for (k = 0u; k < sizeof(summary_keys) / sizeof(summary_keys[0]);
             k++) {
            TEST_ASSERT_EQ(0, json_int_in(json, "\"summary\"",
                                          summary_keys[k], &value));
            TEST_ASSERT_TRUE(value >= 0);
        }
        TEST_ASSERT_TRUE(find_key_in(json, "\"summary\"",
                                     "first_audible_frame") != NULL);
    }
    /*
     * The eeprom object carries the write, read and decoded readback values.
     * Scope each lookup to the eeprom object: the cart object also has a
     * "writes" key earlier in the document.
     */
    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "writes", &writes));
    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "reads", &reads));
    TEST_ASSERT_TRUE(writes >= 0);
    TEST_ASSERT_TRUE(reads >= 0);
    if (have_eeprom_writes) {
        TEST_ASSERT_EQ(expect_eeprom_writes, writes);
    }
    if (have_eeprom_reads) {
        TEST_ASSERT_EQ(expect_eeprom_reads, reads);
    }
    if (have_eeprom_readback) {
        TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "readback",
                                      &readback));
        TEST_ASSERT_EQ(expect_eeprom_readback, readback);
    }
    return 0;
}

static int constructed_pass(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_MARKER_REACHED;
    m.fault.instr_pc = 0x21D6u;
    m.fault.cycles = 44u;
    m.fault.regs.a = 0xA5u;
    m.fault.regs.sp = 0x2000u;
    m.fault.regs.br = 0x21u;
    m.fault.regs.sc = 0xC0u;
    m.bus.marker_addr = MB_CART_MARKER_ADDR;
    m.bus.marker_value = MB_CART_MARKER_VALUE;
    m.bus.marker_written = true;
    /* A constructed display with two lit bits keeps the object non-trivial. */
    m.display.logical[0] = 0xC0u;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed pass document\n");
        return 1;
    }
    fclose(file);
    if (assert_pass(json) != 0) {
        return 1;
    }
    /* The constructed pass document performed no EEPROM read. */
    TEST_ASSERT_TRUE(strstr(json, "\"readback\": null") != NULL);
    return 0;
}

static int constructed_frames(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.fault.instr_pc = 0x21DAu;
    m.fault.cycles = 111112u;
    m.fault.regs.a = 0x01u;
    m.frame_index = 2u;
    /* Two set bits in the logical framebuffer: pixels (0,0) and (1,0). */
    m.display.logical[0] = 0xC0u;
    /* A constructed frame-limited run also carries the audio properties. */
    m.audio.generated = 612u;
    m.audio.peak = 16384;
    /* And one completed EEPROM write/read pair with its decoded readback. */
    m.eeprom.writes = 1u;
    m.eeprom.reads = 1u;
    m.eeprom.last_read = 0xA5u;
    m.eeprom.has_last_read = true;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed frames document\n");
        return 1;
    }
    fclose(file);
    return assert_frames(json, 1, 2, 1, 2, 1, 612, 1, 16384,
                         1, 1, 1, 1, 1, 0xA5);
}

static int constructed_save_evidence(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    long long value = -1;

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.eeprom.writes = 2u;
    m.eeprom.reads = 1u;
    m.eeprom.first_write_addr = 0x0004u;
    m.eeprom.last_write_addr = 0x0005u;
    m.save_loaded = true;
    m.eeprom_before_crc32 = 0x11111111u;
    m.eeprom_after_crc32 = 0x22222222u;
    m.have_eeprom_hashes = true;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed save document\n");
        return 1;
    }
    fclose(file);

    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "before_crc32",
                                  &value));
    TEST_ASSERT_EQ(0x11111111LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "after_crc32", &value));
    TEST_ASSERT_EQ(0x22222222LL, value);
    TEST_ASSERT_TRUE(strstr(json, "\"changed\": true") != NULL);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "first_write_addr",
                                  &value));
    TEST_ASSERT_EQ(4LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"eeprom\"", "last_write_addr",
                                  &value));
    TEST_ASSERT_EQ(5LL, value);
    TEST_ASSERT_TRUE(strstr(json, "\"loaded\": true") != NULL);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"fresh_process\"", "before_crc32",
                                  &value));
    TEST_ASSERT_EQ(0x11111111LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"fresh_process\"", "after_crc32",
                                  &value));
    TEST_ASSERT_EQ(0x22222222LL, value);
    return 0;
}

/*
 * The rtc object reports the exact counter, last control byte and counts.
 * A constructed machine with a known counter and handled accesses must carry
 * those values, not a hardcoded scalar.
 */
static int constructed_rtc_object(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    long long value = -1;

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.rtc.seconds = 0x010203u;
    m.rtc.ctrl_last = 0x03u;
    m.rtc.writes = 4u;
    m.rtc.reads = 7u;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed rtc document\n");
        return 1;
    }
    fclose(file);

    TEST_ASSERT_EQ(0, json_int_in(json, "\"rtc\"", "seconds", &value));
    TEST_ASSERT_EQ(0x010203LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"rtc\"", "ctrl_last", &value));
    TEST_ASSERT_EQ(3LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"rtc\"", "writes", &value));
    TEST_ASSERT_EQ(4LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"rtc\"", "reads", &value));
    TEST_ASSERT_EQ(7LL, value);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_human(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed rtc text\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json,
                            "rtc: seconds=66051 ctrl_last=3 writes=4 reads=7")
                     != NULL);
    return 0;
}

static int constructed_save_refusal(void)
{
    FILE *file;
    char json[4096];
    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_save_refusal_json(MB_SAVE_ERR_MAGIC, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read save refusal document\n");
        return 1;
    }
    fclose(file);

    TEST_ASSERT_TRUE(strstr(json, "\"status\": \"refused\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"reason\": \"bad_magic\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"schema\": 8") != NULL);
    /* The refusal document never carries a path or filename. */
    TEST_ASSERT_TRUE(strstr(json, "\"path\"") == NULL);
    TEST_ASSERT_TRUE(strstr(json, ".bin") == NULL);
    return 0;
}

/*
 * A widened audio counter must survive a value above 2^32 in both the JSON
 * document and the human report. The value goes through a variable so the
 * pre-widening build compiles and fails on the assertion, not on a constant
 * conversion warning.
 */
static int constructed_wide_audio(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    long long samples = -1;
    uint64_t wide = (uint64_t)4294967297ULL; /* 2^32 + 1 */

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.audio.generated = wide;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed wide-audio document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_int(json, "samples", &samples));
    TEST_ASSERT_EQ(4294967297LL, samples);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_human(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed wide-audio text\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "samples=4294967297") != NULL);
    return 0;
}

static int constructed_unsupported(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_UNSUPPORTED_OPCODE;
    m.fault.kind = MB_FAULT_UNSUPPORTED;
    m.fault.instr_pc = 0x1000u;
    m.fault.cycles = 7u;
    m.fault.step_index = 3u;
    m.fault.opcode[0] = 0xFEu;
    m.fault.opcode_len = 1u;
    m.fault.regs.a = 0x11u;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed fault document\n");
        return 1;
    }
    fclose(file);

    if (assert_fault(json, "unsupported_opcode", 0, 0, 0, 0) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"opcode_hex\": \"0xFE\"") != NULL);
    TEST_ASSERT_TRUE(find_key(json, "address") == NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"fault_kind\": \"unsupported\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"step_index\": 3") != NULL);
    return 0;
}

static int constructed_illegal(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_ILLEGAL_ACCESS;
    m.fault.kind = MB_FAULT_DATA_WRITE;
    m.fault.instr_pc = 0x5000u;
    m.fault.cycles = 3u;
    m.fault.address = 0x5000u;
    m.fault.has_address = true;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed illegal-access document\n");
        return 1;
    }
    fclose(file);

    if (assert_fault(json, "illegal_access", 1, 0x5000, 0, 0) != 0) {
        return 1;
    }
    TEST_ASSERT_TRUE(strstr(json, "\"marker\": null") != NULL);
    return 0;
}

/*
 * The cart_layout field is reported, not classified: a resolved trimmed
 * machine reports "trimmed" and an unset (UNKNOWN) layout reports "unknown"
 * while the status stays frames_elapsed/pass.
 */
static int constructed_layout(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    char name[32];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.cart_layout = MB_CART_LAYOUT_TRIMMED;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed trimmed document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_string(json, "cart_layout", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "trimmed") == 0);

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.cart_layout = MB_CART_LAYOUT_UNKNOWN;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed unknown document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_string(json, "cart_layout", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "unknown") == 0);
    return 0;
}

/*
 * Every boot mode is reported with its exact fixed string. A fast machine
 * carries "boot_mode": "fast" and never a stock identity.
 */
static int constructed_boot_modes(void)
{
    static const mb_boot_mode modes[3] = {
        MB_BOOT_AUTHORED, MB_BOOT_STOCK, MB_BOOT_FAST
    };
    size_t index;

    for (index = 0u; index < 3u; index++) {
        mb_machine m;
        FILE *file;
        char json[4096];
        char name[32];

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_FRAMES_ELAPSED;
        m.boot_mode = modes[index];

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read boot-mode document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_EQ(0, json_string(json, "boot_mode", name, sizeof(name)));
        TEST_ASSERT_TRUE(strcmp(name, mb_boot_mode_name(modes[index])) == 0);
    }

    {
        mb_machine m;
        FILE *file;
        char json[4096];

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_FRAMES_ELAPSED;
        m.boot_mode = MB_BOOT_FAST;
        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read fast boot document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"boot_mode\": \"fast\"") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"checked\": false") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"result\": \"unknown\"") != NULL);
    }
    return 0;
}

/*
 * The bios_identity object reads every boolean from the stored detail: a
 * stored stock result reports stock and all three checks true; a stored
 * missing result reports the failing check false.
 */
static int constructed_bios_identity(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.bios_identity.checked = true;
    m.bios_identity.size_ok = true;
    m.bios_identity.vector_ok = true;
    m.bios_identity.nintendo_ok = true;
    m.bios_identity.result = MB_BIOS_IDENTITY_STOCK;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read stock identity document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"checked\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"stock\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"size_ok\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"vector_ok\": true") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"nintendo_ok\": true") != NULL);

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.bios_identity.checked = true;
    m.bios_identity.size_ok = true;
    m.bios_identity.vector_ok = true;
    m.bios_identity.nintendo_ok = false;
    m.bios_identity.result = MB_BIOS_IDENTITY_MISSING_DISCRIMINATOR;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read missing identity document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"result\": \"missing_nintendo\"") != NULL);
    TEST_ASSERT_TRUE(strstr(json, "\"nintendo_ok\": false") != NULL);
    return 0;
}

/*
 * The fault kind names are a fixed closed set, and a pass document (no real
 * fault) reports "none" with the retired step count.
 */
static int constructed_fault_kinds(void)
{
    static const struct {
        mb_fault_kind kind;
        const char *name;
    } kinds[] = {
        { MB_FAULT_NONE, "none" },
        { MB_FAULT_FETCH, "fetch" },
        { MB_FAULT_DATA_READ, "data_read" },
        { MB_FAULT_DATA_WRITE, "data_write" },
        { MB_FAULT_UNSUPPORTED, "unsupported" },
        { MB_FAULT_EXCEPTION, "exception" },
        { MB_FAULT_STALL, "stall" }
    };
    size_t i;

    for (i = 0u; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
        TEST_ASSERT_TRUE(strcmp(mb_fault_kind_name(kinds[i].kind),
                                kinds[i].name) == 0);
    }

    {
        mb_machine m;
        FILE *file;
        char json[4096];

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_FRAMES_ELAPSED;
        m.fault.step_index = 1234u;

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read non-fault document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"fault_kind\": \"none\"") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"step_index\": 1234") != NULL);
    }
    return 0;
}

/*
 * Read the handoff object's cycles and instr_pc and compare them. A tampered
 * document (a planted wrong field) must not match.
 */
static int handoff_fields_match(const char *json, long long cycles,
                                long long instr_pc)
{
    long long got_cycles = -1;
    long long got_pc = -1;

    if (json_int_in(json, "\"handoff\"", "cycles", &got_cycles) != 0 ||
        json_int_in(json, "\"handoff\"", "instr_pc", &got_pc) != 0) {
        return 0;
    }
    return got_cycles == cycles && got_pc == instr_pc;
}

/*
 * The fault_phase mapping is one rule for every stop kind: "bios" before the
 * handoff was reached, "none" for the handoff stop itself, and "game" after
 * the handoff was reached. The handoff stop is a pass stop.
 */
static int constructed_fault_phase(void)
{
    char json[4096];
    char phase[16];
    FILE *file;

    /* A pre-handoff budget stop is a BIOS-phase stop. */
    {
        mb_machine m;

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_CYCLE_BUDGET_EXHAUSTED;

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read pre-handoff document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_EQ(0, json_string(json, "fault_phase", phase,
                                      sizeof(phase)));
        TEST_ASSERT_TRUE(strcmp(phase, "bios") == 0);
    }

    /* The handoff stop is a pass stop in phase "none". */
    {
        mb_machine m;

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_HANDOFF_REACHED;
        m.fault.instr_pc = MB_CART_VECTOR_ADDR;
        m.fault.cycles = 14u;
        m.handoff.reached = true;
        m.handoff.cycles = 14u;
        m.handoff.instr_pc = MB_CART_VECTOR_ADDR;

        TEST_ASSERT_TRUE(strcmp(mb_report_reason_name(MB_STOP_HANDOFF_REACHED),
                                "handoff_reached") == 0);
        TEST_ASSERT_TRUE(strcmp(mb_report_status_name(&m), "pass") == 0);

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read handoff document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"status\": \"pass\"") != NULL);
        TEST_ASSERT_TRUE(strstr(json,
                                "\"reason\": \"handoff_reached\"") != NULL);
        TEST_ASSERT_EQ(0, json_string(json, "fault_phase", phase,
                                      sizeof(phase)));
        TEST_ASSERT_TRUE(strcmp(phase, "none") == 0);
        TEST_ASSERT_TRUE(handoff_fields_match(json, 14,
                                              MB_CART_VECTOR_ADDR));
        /* A planted wrong field must be rejected, not silently accepted. */
        TEST_ASSERT_TRUE(!handoff_fields_match(json, 15,
                                               MB_CART_VECTOR_ADDR));
        TEST_ASSERT_TRUE(!handoff_fields_match(json, 14,
                                               MB_CART_VECTOR_ADDR + 1));
    }

    /* A post-handoff fault is a game-phase stop. */
    {
        mb_machine m;

        memset(&m, 0, sizeof(m));
        m.fault.reason = MB_STOP_UNSUPPORTED_OPCODE;
        m.fault.kind = MB_FAULT_UNSUPPORTED;
        m.handoff.reached = true;
        m.handoff.cycles = 14u;
        m.handoff.instr_pc = MB_CART_VECTOR_ADDR;

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read post-handoff document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_EQ(0, json_string(json, "fault_phase", phase,
                                      sizeof(phase)));
        TEST_ASSERT_TRUE(strcmp(phase, "game") == 0);
    }
    return 0;
}

/*
 * Fill a synthetic machine with the declared stock handoff state. The machine
 * is otherwise zeroed, so this is a constructed state assertion, not an
 * executed boot: state_ok must accept exactly these values in stock mode.
 */
static void set_declared_stock_handoff(mb_machine *m)
{
    memset(m, 0, sizeof(*m));
    m->boot_mode = MB_BOOT_STOCK;
    m->handoff.reached = true;
    m->handoff.cycles = 427136u;
    m->handoff.instr_pc = MB_CART_VECTOR_ADDR;
    m->handoff.sp = 0x2000u;
    m->handoff.b = 0xFFu;
    m->handoff.a = 0xFFu;
    m->handoff.br = 0x00u;
    m->handoff.hl = 0x0000u;
    m->handoff.sc = 0x80u;
    m->handoff.cb = 0x00u;
    m->handoff.nb = 0x00u;
    m->handoff.ram_cleared = true;
    m->handoff.prc_mode = 0x00u;
    m->handoff.prc_rate = 0x07u;
    m->handoff.cart_type = 0x00u;
    m->handoff.cart_type_raw = 0x20u;
}

/*
 * state_ok is a stock-mode assertion only. The declared state is the one
 * positive; an authored mode, the fast-boot SC=$C0, a wrong SP, non-cleared
 * RAM, a wrong cart type and a missing handoff are each negatives.
 */
static int constructed_handoff_state(void)
{
    char json[4096];
    FILE *file;

    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        TEST_ASSERT_TRUE(mb_report_state_ok(&m));

        file = tmpfile();
        TEST_ASSERT_TRUE(file != NULL);
        mb_report_json(&m, file);
        if (read_document(file, json, sizeof(json)) != 0) {
            fclose(file);
            fprintf(stderr, "FAIL: cannot read stock handoff document\n");
            return 1;
        }
        fclose(file);
        TEST_ASSERT_TRUE(strstr(json, "\"state_ok\": true") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"cart_type\": 0") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"cart_type_raw\": 32") != NULL);
        TEST_ASSERT_TRUE(strstr(json, "\"ram_cleared\": true") != NULL);
    }

    /* An authored run can never claim a stock pass. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.boot_mode = MB_BOOT_AUTHORED;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }

    /* The fast-boot SC=$C0 is not the observed stock SC=$80. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.handoff.sc = 0xC0u;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }

    /* A wrong stack pointer. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.handoff.sp = 0x1FFFu;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }

    /* RAM that is not cleared. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.handoff.ram_cleared = false;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }

    /* A non-retail cartridge type. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.handoff.cart_type = 1u;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }

    /* No handoff at all is never a stock pass. */
    {
        mb_machine m;

        set_declared_stock_handoff(&m);
        m.handoff.reached = false;
        TEST_ASSERT_TRUE(!mb_report_state_ok(&m));
    }
    return 0;
}

/*
 * Schema 8 evidence tags. A full retail layout on a stock boot reports
 * "retail"; the labelled fast diagnostic on the same layout reports
 * "preview", so a fast run can never claim a retail tag. The evidence name
 * function is a closed set.
 */
static int constructed_evidence_tags(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    char name[16];

    TEST_ASSERT_TRUE(strcmp(mb_evidence_class_name(MB_EVIDENCE_SYN), "SYN") ==
                     0);
    TEST_ASSERT_TRUE(strcmp(mb_evidence_class_name(MB_EVIDENCE_REF), "REF") ==
                     0);
    TEST_ASSERT_TRUE(strcmp(mb_evidence_class_name(MB_EVIDENCE_HW), "HW") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_evidence_class_name(MB_EVIDENCE_FRONTEND),
                            "FRONTEND") == 0);
    TEST_ASSERT_TRUE(strcmp(mb_evidence_class_name(MB_EVIDENCE_LOCAL),
                            "LOCAL") == 0);

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.evidence = MB_EVIDENCE_LOCAL;
    m.boot_mode = MB_BOOT_STOCK;
    m.cart_layout = MB_CART_LAYOUT_FULL;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read local evidence document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_string(json, "evidence", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "LOCAL") == 0);
    TEST_ASSERT_EQ(0, json_string(json, "cart_mode", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "retail") == 0);

    /* The fast diagnostic cannot claim retail even on a full layout. */
    m.boot_mode = MB_BOOT_FAST;
    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read fast evidence document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_string(json, "cart_mode", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "preview") == 0);

    /* A trimmed preview image is always preview. */
    m.boot_mode = MB_BOOT_STOCK;
    m.cart_layout = MB_CART_LAYOUT_TRIMMED;
    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read preview evidence document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_EQ(0, json_string(json, "cart_mode", name, sizeof(name)));
    TEST_ASSERT_TRUE(strcmp(name, "preview") == 0);
    return 0;
}

/*
 * The ptm object reports the exact per-unit write counts and the total
 * underflow/compare raise counts in both the JSON and the human report.
 */
static int constructed_ptm_object(void)
{
    mb_machine m;
    FILE *file;
    char json[4096];
    long long value = -1;

    memset(&m, 0, sizeof(m));
    m.fault.reason = MB_STOP_FRAMES_ELAPSED;
    m.ptm.writes[0] = 3u;
    m.ptm.writes[1] = 0u;
    m.ptm.writes[2] = 7u;
    m.ptm.underflow_raises = 5u;
    m.ptm.compare_raises = 2u;

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_json(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed ptm document\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json, "\"unit_writes\": [3, 0, 7]") != NULL);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"ptm\"", "underflow_raises",
                                  &value));
    TEST_ASSERT_EQ(5LL, value);
    TEST_ASSERT_EQ(0, json_int_in(json, "\"ptm\"", "compare_raises", &value));
    TEST_ASSERT_EQ(2LL, value);

    file = tmpfile();
    TEST_ASSERT_TRUE(file != NULL);
    mb_report_human(&m, file);
    if (read_document(file, json, sizeof(json)) != 0) {
        fclose(file);
        fprintf(stderr, "FAIL: cannot read constructed ptm text\n");
        return 1;
    }
    fclose(file);
    TEST_ASSERT_TRUE(strstr(json,
                            "ptm: unit_writes=3,0,7 underflow_raises=5 "
                            "compare_raises=2") != NULL);
    return 0;
}

/*
 * A fixed schema 7 document still parses: the schema-8 fields are additive,
 * and the retired scalar "rtc" value and the schema 7 audio object keep their
 * shape. This proves the parser is not gated on the new schema.
 */
static int constructed_schema7_sample(void)
{
    static const char sample[] =
        "{\n"
        "  \"schema\": 7,\n"
        "  \"status\": \"pass\",\n"
        "  \"reason\": \"frames_elapsed\",\n"
        "  \"rtc\": 1,\n"
        "  \"audio\": {\"samples\": 1837, \"rate\": 22050, \"peak\": 0, "
        "\"clipped\": false},\n"
        "  \"eeprom\": {\"writes\": 0, \"reads\": 0, \"readback\": null}\n"
        "}\n";
    long long value = -1;

    TEST_ASSERT_EQ(0, json_int(sample, "schema", &value));
    TEST_ASSERT_EQ(7, value);
    TEST_ASSERT_EQ(0, json_int(sample, "rtc", &value));
    TEST_ASSERT_EQ(1, value);
    TEST_ASSERT_EQ(0, json_int(sample, "samples", &value));
    TEST_ASSERT_EQ(1837, value);
    TEST_ASSERT_TRUE(strstr(sample, "\"rtc\": 1") != NULL);
    return 0;
}

static void usage(const char *program)
{
    fprintf(stderr,
            "Usage: %s <json-file> pass|fault|check_failure|stopped [reason] "
            "[--address N] [--min-cycles N]\n"
            "       %s <json-file> frames [--frames N] [--lit-pixels N] "
            "[--audio-samples N] [--audio-peak N] "
            "[--eeprom-writes N] [--eeprom-reads N] [--eeprom-readback N]\n",
            program, program);
}

int main(int argc, char **argv)
{
    char json[8192];
    const char *mode;
    const char *reason = NULL;
    long long expect_address = 0;
    long long min_cycles = 0;
    int have_address = 0;
    int have_min_cycles = 0;
    long long expect_frames = 0;
    long long expect_lit = 0;
    long long expect_audio_samples = 0;
    long long expect_audio_peak = 0;
    long long expect_eeprom_writes = 0;
    long long expect_eeprom_reads = 0;
    long long expect_eeprom_readback = 0;
    int have_frames = 0;
    int have_lit = 0;
    int have_audio_samples = 0;
    int have_audio_peak = 0;
    int have_eeprom_writes = 0;
    int have_eeprom_reads = 0;
    int have_eeprom_readback = 0;
    int i;

    if (argc == 1) {
        int failures = 0;

        failures += constructed_pass();
        failures += constructed_frames();
        failures += constructed_save_evidence();
        failures += constructed_rtc_object();
        failures += constructed_save_refusal();
        failures += constructed_wide_audio();
        failures += constructed_unsupported();
        failures += constructed_illegal();
        failures += constructed_layout();
        failures += constructed_boot_modes();
        failures += constructed_bios_identity();
        failures += constructed_fault_kinds();
        failures += constructed_fault_phase();
        failures += constructed_handoff_state();
        failures += constructed_evidence_tags();
        failures += constructed_ptm_object();
        failures += constructed_schema7_sample();
        if (failures != 0) {
            fprintf(stderr, "FAIL: constructed report validation\n");
            return 1;
        }
        printf("PASS: report schema and fields for pass, frames and fault "
               "documents\n");
        return 0;
    }

    if (argc < 3) {
        usage(argv[0]);
        return 2;
    }

    mode = argv[2];
    for (i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--address") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_address = strtoll(argv[++i], NULL, 0);
            have_address = 1;
        } else if (strcmp(argv[i], "--min-cycles") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            min_cycles = strtoll(argv[++i], NULL, 0);
            have_min_cycles = 1;
        } else if (strcmp(argv[i], "--frames") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_frames = strtoll(argv[++i], NULL, 10);
            have_frames = 1;
        } else if (strcmp(argv[i], "--lit-pixels") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_lit = strtoll(argv[++i], NULL, 10);
            have_lit = 1;
        } else if (strcmp(argv[i], "--audio-samples") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_audio_samples = strtoll(argv[++i], NULL, 10);
            have_audio_samples = 1;
        } else if (strcmp(argv[i], "--audio-peak") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_audio_peak = strtoll(argv[++i], NULL, 10);
            have_audio_peak = 1;
        } else if (strcmp(argv[i], "--eeprom-writes") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_eeprom_writes = strtoll(argv[++i], NULL, 10);
            have_eeprom_writes = 1;
        } else if (strcmp(argv[i], "--eeprom-reads") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_eeprom_reads = strtoll(argv[++i], NULL, 10);
            have_eeprom_reads = 1;
        } else if (strcmp(argv[i], "--eeprom-readback") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            expect_eeprom_readback = strtoll(argv[++i], NULL, 10);
            have_eeprom_readback = 1;
        } else if (reason == NULL && argv[i][0] != '-') {
            reason = argv[i];
        } else {
            fprintf(stderr, "FAIL: unknown argument %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    if (read_path(argv[1], json, sizeof(json)) != 0) {
        return 1;
    }

    if (strcmp(mode, "pass") == 0) {
        return assert_pass(json);
    }
    if (strcmp(mode, "frames") == 0) {
        return assert_frames(json, have_frames, expect_frames, have_lit,
                             expect_lit, have_audio_samples,
                             expect_audio_samples, have_audio_peak,
                             expect_audio_peak, have_eeprom_writes,
                             expect_eeprom_writes, have_eeprom_reads,
                             expect_eeprom_reads, have_eeprom_readback,
                             expect_eeprom_readback);
    }
    if (strcmp(mode, "check_failure") == 0) {
        return assert_check_failure(json);
    }
    if (strcmp(mode, "fault") == 0) {
        return assert_fault(json, reason, have_address, expect_address,
                            have_min_cycles, min_cycles);
    }
    if (strcmp(mode, "stopped") == 0) {
        return assert_stopped(json, have_min_cycles, min_cycles);
    }

    fprintf(stderr, "FAIL: unknown mode %s\n", mode);
    usage(argv[0]);
    return 2;
}
