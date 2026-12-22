#!/bin/sh
# Fresh-process save evidence and malformed-storage refusal.
#
# Run 1 writes an EEPROM save and reports the raw 8 KiB payload CRC32 it
# stored. Run 2 is a new build/minibread process over the same file: it must
# report fresh_process.loaded=true, a nonzero read count, and a before hash
# equal to run 1's after hash. The malformed fixture must exit 2 with a fixed
# refused document and leave the file byte-identical.
#
# POSIX sh, no jq. The report is fixed-schema, so fixed sed patterns are safe.
# Paths are relative to the repository root; tests/run_tests.sh changes there.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

failures=0

pass() {
    printf '%s\n' "PASS: $1"
}

fail() {
    printf '%s\n' "FAIL: $1" >&2
    failures=$((failures + 1))
}

# Return the eeprom object line from a report.
eeprom_line() {
    grep '"eeprom"' "$1" | head -n 1
}

# Return the fresh_process sub-object text from a report.
fresh_text() {
    eeprom_line "$1" | sed -n 's/.*"fresh_process": //p'
}

json_int_field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \\([0-9][0-9]*\\).*/\\1/p"
}

mkdir -p build
rm -f build/fresh.save build/fresh_run1.json build/fresh_run2.json

# --- Run 1: a passing run stores the raw EEPROM payload. ---
if build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 12 \
        --save build/fresh.save --json > build/fresh_run1.json; then
    line1=$(eeprom_line build/fresh_run1.json)
    writes1=$(json_int_field "$line1" writes)
    after1=$(json_int_field "$line1" after_crc32)
    if [ -n "$writes1" ] && [ "$writes1" -gt 0 ] &&
            [ -n "$after1" ]; then
        pass "run 1 stored a save (writes $writes1, after_crc32 $after1)"
    else
        fail "run 1: missing writes or after_crc32 (writes=${writes1:-none} after=${after1:-none})"
    fi
else
    fail "run 1: runner did not pass"
fi

# --- Run 2: a new process loads the same file and reports the hashes. ---
if build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 12 \
        --save build/fresh.save --json > build/fresh_run2.json; then
    fresh=$(fresh_text build/fresh_run2.json)
    loaded=$(printf '%s\n' "$fresh" |
        sed -n 's/{"loaded": \([a-z]*\).*/\1/p')
    reads2=$(json_int_field "$fresh" reads)
    before2=$(json_int_field "$fresh" before_crc32)
    after2=$(json_int_field "$fresh" after_crc32)
    if [ "$loaded" = "true" ] && [ -n "$reads2" ] && [ "$reads2" -gt 0 ] &&
            [ -n "$before2" ] && [ -n "$after2" ] &&
            [ "$before2" = "$after1" ]; then
        pass "fresh process loaded=true reads=$reads2 before_crc32 matches run 1"
    else
        fail "fresh process: loaded=${loaded:-none} reads=${reads2:-none} before=${before2:-none} expected_before=${after1:-none}"
    fi
else
    fail "run 2: runner did not pass"
fi

# --- Malformed save: exit 2, a refused document, file unchanged. ---
before_sum=$(cksum fixtures/malformed_save.bin)
if build/minibread --save fixtures/malformed_save.bin --json \
        > build/fresh_malformed.json; then
    actual=0
else
    actual=$?
fi
after_sum=$(cksum fixtures/malformed_save.bin)
reason=$(sed -n 's/.*"reason": "\([a-z_]*\)".*/\1/p' \
    build/fresh_malformed.json | head -n 1)
if [ "$actual" -eq 2 ] &&
        grep -q '"status": "refused"' build/fresh_malformed.json &&
        [ -n "$reason" ] && [ "$reason" != "ok" ] &&
        ! grep -q 'fixtures/malformed_save.bin' build/fresh_malformed.json &&
        [ "$before_sum" = "$after_sum" ]; then
    pass "malformed save refused (exit 2, reason $reason, file unchanged, no path)"
else
    fail "malformed save: exit=$actual reason=${reason:-none} or file changed"
fi

if [ "$failures" -ne 0 ]; then
    exit 1
fi
printf '%s\n' "PASS: fresh-process save evidence and malformed refusal"
