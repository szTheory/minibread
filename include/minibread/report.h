#ifndef MB_REPORT_H
#define MB_REPORT_H

#include <stdio.h>

#include "machine.h"

/*
 * Report contract (BOOT-02).
 *
 * The JSON schema version is part of the stable document. Reason codes are a
 * closed set of fixed strings: marker_reached, unsupported_opcode,
 * illegal_access and cycle_budget_exhausted. Status is one of pass,
 * check_failure or fault. Exit codes are 0 pass, 1 check failure, 2 usage
 * error and 3 first-fault stop; the runner maps them exactly once.
 */
#define MB_JSON_SCHEMA_VERSION 1

#define MB_EXIT_PASS 0
#define MB_EXIT_CHECK_FAILURE 1
#define MB_EXIT_USAGE 2
#define MB_EXIT_FAULT 3

/* Fixed string for a stop reason; never NULL. */
const char *mb_report_reason_name(mb_stop_reason reason);

/* Line-oriented human report with one field per line. */
void mb_report_human(const mb_machine *m, FILE *out);

/* Fixed-schema JSON document; no user-controlled strings are emitted. */
void mb_report_json(const mb_machine *m, FILE *out);

#endif /* MB_REPORT_H */
