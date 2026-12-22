#ifndef MB_REPORT_H
#define MB_REPORT_H

#include <stdio.h>

#include "machine.h"
#include "save.h"

/*
 * Report contract (BOOT-02).
 *
 * The JSON schema version is part of the stable document. Reason codes are a
 * closed set of fixed strings: marker_reached, unsupported_opcode,
 * illegal_access, cycle_budget_exhausted and frames_elapsed. Status is one of
 * pass, check_failure or fault, classified in exactly one function. Exit
 * codes are 0 pass, 1 check failure, 2 usage error and 3 first-fault stop;
 * the runner maps them exactly once.
 *
 * Schema 2 adds the top-level "frames" counter, the "display" object
 * (lit_pixels, width, height), the injected "rtc" seconds value, the
 * "audio" object (samples, rate, peak, clipped) and the "eeprom" object
 * (writes, reads, readback). readback is the decoded stored value (for
 * example 0xA5), never the raw wire complement, and is null when no byte was
 * read.
 *
 * Schema 3 adds the top-level "cart_layout" string ("auto", "unknown",
 * "full" or "trimmed"). A full retail image reports "full"; a trimmed image
 * reports "trimmed". The field is reported, never used to change pass/fail.
 *
 * Schema 3 also adds the top-level "cart" object ("writes", "write_policy"),
 * the top-level "unmodeled_reads" counter, and a refusal document for a
 * cartridge the loader rejects before any guest cycle: a fixed "status" of
 * refused, a fixed "reason" from the closed loader set, the requested layout
 * and the actual requested "boot_mode". The refusal document carries no path,
 * filename or input-derived string.
 *
 * Schema 3 adds the top-level "boot_mode" string ("authored", "stock" or
 * "fast") immediately after "cart_layout". The mode is always reported and
 * never used to change pass/fail.
 *
 * Schema 3 adds the top-level "bios_identity" object ("checked", "result",
 * "size_ok", "vector_ok", "nintendo_ok") read from the stored detail struct,
 * and the extended first-fault context: "code_bank", "effective_address",
 * "effective_address_hex" and up to four opcode bytes.
 *
 * Schema 3 also carries "fault_kind" and "step_index" as fixed fields next to
 * the fault context. fault_kind is a closed string ("none", "fetch",
 * "data_read", "data_write", "unsupported", "exception", "stall") and is
 * "none" for a non-fault stop; step_index is the number of instructions
 * retired before the stop. The two fields are additive and do not change an
 * existing field's meaning.
 *
 * Schema 4 adds the top-level "handoff" object and the top-level "fault_phase"
 * string. The handoff object reports the BIOS-to-cartridge latch and the
 * complete declared stock state captured at $2102: "reached", "cycles",
 * "instr_pc", "instr_pc_hex", "sp", "b", "a", "br", "hl", "sc", "cb", "nb",
 * "ram_cleared", "prc_mode", "prc_rate", "cart_type", "cart_type_raw" and
 * "state_ok". state_ok is a stock-mode assertion only: it is true only when
 * boot_mode is "stock" and every declared field matches (SP=$2000, B=$FF,
 * A=$FF, BR=0, HL=0, SC=$80, RAM cleared, $2080=0, $2081=$07, cart type 0).
 * The fast-boot SC=$C0 is never accepted as the stock value. An authored or
 * fast run reports state_ok=false and never claims a stock pass. fault_phase
 * is one mapping for every stop kind, read from the latch plus the current
 * stop: "bios" before the handoff was reached, "none" for the handoff stop
 * itself, and "game" after the handoff was reached. The handoff stop is a
 * success stop: reason "handoff_reached" and status "pass".
 *
 * Schema 5 adds three fields to the "display" object: "frame_hash" (the CRC32
 * of the current 768-byte logical frame), "frame_hash_count" (the number of
 * retained entries in the per-frame ring, bounded by MB_FRAME_HASH_CAP) and
 * "distinct_frame_hashes" (the distinct count over the retained window). It
 * also adds the top-level "prc" object: counts and fixed register values only
 * (mode/rate/scroll write counts and last values, the latched origin, the last
 * 24-bit map and sprite bases, and the 16-bin OAM flag histogram plus the
 * bit-6 count). No path, filename, hash-of-private-content or title is ever
 * emitted in the prc object.
 *
 * Schema 6 adds the top-level "lcd" object: counts and selected pointer
 * values for the direct command/data port at $20FE/$20FF (command_writes,
 * data_writes, unknown_commands, out_of_range_writes, reads, display_on,
 * page_last, column_last). It carries no path, filename, hash or title.
 *
 * Schema 7 adds two counts to the "prc" object: "map_nonzero" (nonzero entries
 * in the selected tilemap, so a blank boot window can be told from an empty
 * map) and "copy_enabled_writes" (writes to PRC_MODE with the copy/LCD bit set,
 * which measures a gate the BIOS opens and clears inside one frame). Both are
 * counts only.
 *
 * Schema 8 adds the audio window evidence (additive to the existing "samples",
 * "rate", "peak" and "clipped" fields): the "audio.windows" array (each entry
 * "samples", "peak", "mean_abs", "zcr", "clip_samples", "clip_permille") and
 * the "audio.summary" object ("active_windows", "audible_windows",
 * "distinct_zcr", "clip_permille_max", "first_audible_frame"). The array is
 * bounded by MB_AUDIO_WINDOW_CAP; first_audible_frame is null when no window is
 * audible. The counts are evidence for the Phase 9 predicate; this schema does
 * not classify a rung. The one breaking change declared early in 08-01 lands
 * here: the former scalar "rtc" seconds value is now an object
 * ("seconds", "ctrl_last", "writes", "reads"). The schema version stays 8
 * because 08-01 declared the shape change in advance; ctrl_last is the most
 * recent control byte a guest wrote (0 on a reset-armed device no guest has
 * written), and the two counts are handled control/seconds accesses.
 *
 * Schema 8 also adds the top-level "input" object: "events" (the loaded
 * scripted event count), "events_delivered" (the applied count), "polls" (guest
 * keypad status reads), "edge" (the fixed $2050 edge byte) and the two
 * causality frames "first_event_frame" and "first_applied_frame", each null
 * before the first apply. The object carries counts only, never a button
 * source or a private path.
 *
 * Schema 8 also extends the "eeprom" object with the raw-payload save
 * evidence: "before_crc32" (after a successful load and before reset),
 * "after_crc32" (before the store), "changed" (before != after, or null when
 * either hash is absent), "first_write_addr" and "last_write_addr" (null when
 * no byte was written), and a "fresh_process" object ("loaded", "reads",
 * "writes", "before_crc32", "after_crc32"). Every hash covers the raw 8 KiB
 * payload, never the 14-byte MBSV container. A malformed --save is refused
 * with a fixed document carrying "status": "refused", the closed save reason
 * and the schema version; it never carries the path or filename.
 *
 * Schema 8 also adds the top-level evidence tags: "evidence" (one of the
 * closed names SYN, REF, HW, FRONTEND, LOCAL), "cart_mode" ("retail" only for
 * a full retail image on a non-fast boot, otherwise "preview") and
 * "predicate_profile" (the fixed Phase 8 profile name "phase8-v1"). A fast or
 * preview run therefore can never carry a stock/retail tag, and a run never
 * infers its evidence class from a path or hash. The tags are reported, never
 * used to change pass/fail.
 *
 * Schema 8 also adds the top-level "ptm" object: per-unit register write
 * counts ("unit_writes", three entries) and the total underflow and compare
 * raise events ("underflow_raises", "compare_raises"). It is counts only; no
 * PTM register value is emitted, so it cannot carry private content.
 */
#define MB_JSON_SCHEMA_VERSION 8

/* The fixed Phase 8 predicate profile name; Phase 9 reads it, never tunes it. */
#define MB_PREDICATE_PROFILE "phase8-v1"

#define MB_EXIT_PASS 0
#define MB_EXIT_CHECK_FAILURE 1
#define MB_EXIT_USAGE 2
#define MB_EXIT_FAULT 3

/* Fixed string for a stop reason; never NULL. */
const char *mb_report_reason_name(mb_stop_reason reason);

/* Fixed string for a fault kind; never NULL. A closed set. */
const char *mb_fault_kind_name(mb_fault_kind kind);

/*
 * Fixed string for an evidence class; never NULL. The set is closed: SYN, REF,
 * HW, FRONTEND and LOCAL. An out-of-range value reports "unknown".
 */
const char *mb_evidence_class_name(mb_evidence_class evidence);

/*
 * The single authority for pass/check-failure/fault classification. A
 * marker_reached stop is "pass" only when the declared marker value latched;
 * frames_elapsed is a success stop; every other reason is "fault". Never
 * NULL. The runner maps these three strings to exit codes exactly once.
 */
const char *mb_report_status_name(const mb_machine *m);

/* Line-oriented human report with one field per line. */
void mb_report_human(const mb_machine *m, FILE *out);

/*
 * The single stock-handoff state assertion. True only for a stock-mode run
 * whose captured handoff matches every declared field: SP=$2000, B=$FF,
 * A=$FF, BR=0, HL=0, SC=$80, RAM cleared, $2080=0, $2081=$07 and cart type 0.
 * An authored or fast run is always false, and SC=$C0 (the fast-boot value)
 * is always false. The report exposes this value; it never changes pass/fail.
 */
bool mb_report_state_ok(const mb_machine *m);

/* Fixed-schema JSON document; no user-controlled strings are emitted. */
void mb_report_json(const mb_machine *m, FILE *out);

/*
 * Fixed-schema refusal document for an image refused before any guest cycle.
 * It carries the current MB_JSON_SCHEMA_VERSION, "status": "refused", the fixed
 * reason string, the requested layout name and the actual requested boot mode.
 * It emits no path, filename or hash.
 */
void mb_report_refusal_json(mb_cart_load_result result,
                            mb_cart_layout requested, mb_boot_mode boot_mode,
                            FILE *out);

/*
 * Fixed-schema boot refusal for a --boot stock run that cannot proceed:
 * reason is one of the fixed strings "bios_required" or "bios_not_stock".
 * For bios_required detail is NULL and the identity object is
 * checked=false/result=unknown; for bios_not_stock every boolean and the
 * result come from the stored detail, never a hardcoded value. No path,
 * filename or hash is emitted.
 */
void mb_report_boot_refusal_json(const char *reason, mb_cart_layout requested,
                                 mb_boot_mode boot_mode,
                                 const mb_bios_identity_detail *detail,
                                 FILE *out);

/*
 * Fixed-schema refusal for a malformed --save file. It carries the current
 * schema version, "status": "refused" and the closed mb_save_result_name
 * reason. It emits no path, filename or hash.
 */
void mb_report_save_refusal_json(mb_save_result result, FILE *out);

#endif /* MB_REPORT_H */
