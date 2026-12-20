#!/bin/sh
# ISA fact-table gate.
#
# Proves both directions of the fact-table contract:
#   1. tools/gen-spec.c regenerates src/isa_spec.inc from the committed
#      tools/isa/s1c88_spec.inc, and the result is byte-identical;
#   2. --report derives cells_total, cells_valid and cells_undefined from the
#      table (cells_total is 768 and valid + undefined is 768);
#   3. gen-spec rejects a duplicate cell, a missing citation, an unknown
#      mnemonic, an unknown prefix, an invalid byte and a missing cell.
#
# The planted tables live under build/ and are removed on exit. The gate is
# POSIX sh; it uses the existing C compiler and awk only.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

make build/gen-spec >/dev/null

work=build/check-spec
rm -rf "$work"
mkdir -p "$work"
cleanup() {
    rm -rf "$work"
}
trap cleanup EXIT HUP INT TERM

base=tools/isa/s1c88_spec.inc

# --- Direction 1: regenerate and compare with the committed mirror. ---
./build/gen-spec "$base" "$work/isa_spec.inc"
if ! cmp -s "$work/isa_spec.inc" src/isa_spec.inc; then
    printf '%s\n' \
        "FAIL: check-spec: generated src/isa_spec.inc differs from the committed file" >&2
    exit 1
fi
printf '%s\n' "PASS: check-spec regenerated src/isa_spec.inc"

# --- Direction 2: the report derives the counts from the table. ---
./build/gen-spec --report "$base" > "$work/report.txt"
if ! grep -q '^cells_total=768$' "$work/report.txt"; then
    printf '%s\n' "FAIL: check-spec: cells_total is not 768" >&2
    cat "$work/report.txt" >&2
    exit 1
fi
if ! grep -q '^cells_valid=' "$work/report.txt" ||
        ! grep -q '^cells_undefined=' "$work/report.txt"; then
    printf '%s\n' "FAIL: check-spec: report lacks a derived count" >&2
    cat "$work/report.txt" >&2
    exit 1
fi
if ! awk -F= '
    /^cells_valid=/ { v = $2 }
    /^cells_undefined=/ { u = $2 }
    END { exit !(v + u == 768) }
' "$work/report.txt"; then
    printf '%s\n' \
        "FAIL: check-spec: cells_valid + cells_undefined is not 768" >&2
    cat "$work/report.txt" >&2
    exit 1
fi
printf '%s\n' "PASS: check-spec report derives cells_total=768 and valid+undefined=768"

# --- Direction 3: every planted malformed table is rejected. ---
# Duplicate the first data row.
awk '
    /^#/ || /^cell\|/ { print; next }
    !done { print; print; done = 1; next }
    { print }
' "$base" > "$work/duplicate.inc"

# Blank the citation on every data row.
awk -F'|' 'BEGIN { OFS = "|" }
    /^#/ || /^cell\|/ { print; next }
    { $12 = "-"; print }
' "$base" > "$work/no-citation.inc"

# Replace the first data row mnemonic with an unknown one.
awk -F'|' 'BEGIN { OFS = "|" }
    /^#/ || /^cell\|/ { print; next }
    !done { $4 = "BOGUS"; done = 1 }
    { print }
' "$base" > "$work/unknown-mnemonic.inc"

# Replace the first data row prefix with an unknown one.
awk -F'|' 'BEGIN { OFS = "|" }
    /^#/ || /^cell\|/ { print; next }
    !done { $2 = "AA"; done = 1 }
    { print }
' "$base" > "$work/unknown-prefix.inc"

# Replace the first data row byte with an invalid one.
awk -F'|' 'BEGIN { OFS = "|" }
    /^#/ || /^cell\|/ { print; next }
    !done { $3 = "1FF"; done = 1 }
    { print }
' "$base" > "$work/invalid-byte.inc"

# Drop the first data row, leaving one cell missing.
awk '
    /^#/ || /^cell\|/ { print; next }
    !done { done = 1; next }
    { print }
' "$base" > "$work/missing-cell.inc"

check_reject() {
    name=$1
    pattern=$2
    if ./build/gen-spec "$work/$name.inc" "$work/$name.out" \
            > "$work/$name.stdout" 2> "$work/$name.stderr"; then
        printf '%s\n' "FAIL: check-spec accepted the planted $name table" >&2
        exit 1
    fi
    if ! grep -q "$pattern" "$work/$name.stderr"; then
        printf '%s\n' \
            "FAIL: check-spec rejected $name for the wrong reason" >&2
        cat "$work/$name.stderr" >&2
        exit 1
    fi
    printf '%s\n' "PASS: check-spec rejected planted $name table"
}

check_reject duplicate 'duplicates cell'
check_reject no-citation 'no citation'
check_reject unknown-mnemonic 'unknown mnemonic'
check_reject unknown-prefix 'unknown prefix'
check_reject invalid-byte 'invalid byte'
check_reject missing-cell 'missing cell'

printf '%s\n' \
    "PASS: check-spec (regenerated, derived counts, every planted table rejected)"
