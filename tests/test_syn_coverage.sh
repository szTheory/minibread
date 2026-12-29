#!/bin/sh
# SYN coverage gate.
#
# The coverage manifest is authoritative: gen-vectors --coverage derives every
# count from the fact table and the committed vector file, and exits nonzero on
# a missing valid cell, an undefined cell with an exec vector, a valid cell
# with a fault vector, an undefined cell without a fault vector, or zero
# executed vectors. This gate also proves the failing direction with three
# planted cases under build/: a removed valid cell, an extra exec vector for an
# undefined cell, and an empty vector file.
#
# The comparator (build/test_isa) must report the same number of executed
# vectors as the file holds, so a silently shrinking run cannot pass.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

BUILD=build
SPEC=tools/isa/s1c88_spec.inc
VEC=tests/vectors/s1c88_syn.vec
WORK="$BUILD/coverage"

fail() {
    printf 'FAIL: %s\n' "$1" >&2
    exit 1
}

count() {
    # count <file> <key>; prints the decimal value of a "key=value" line.
    sed -n "s/^$2=//p" "$1"
}

make "$BUILD/gen-vectors" "$BUILD/test_isa" >/dev/null

rm -rf "$WORK"
mkdir -p "$WORK"

# --- Direction 1: the committed coverage manifest is complete. ---
report="$WORK/report.txt"
if ! "$BUILD/gen-vectors" --coverage "$SPEC" "$VEC" \
        > "$report" 2> "$WORK/report.err"; then
    cat "$report" >&2
    cat "$WORK/report.err" >&2
    fail "committed coverage manifest is incomplete"
fi

for key in cells_total cells_valid cells_undefined cells_with_exec \
           cells_with_fault vectors_total vectors_run vectors_skipped; do
    grep -q "^$key=" "$report" || fail "coverage report lacks $key"
done

cells_total=$(count "$report" cells_total)
cells_valid=$(count "$report" cells_valid)
cells_undefined=$(count "$report" cells_undefined)
cells_with_exec=$(count "$report" cells_with_exec)
cells_with_fault=$(count "$report" cells_with_fault)
vectors_total=$(count "$report" vectors_total)
vectors_run=$(count "$report" vectors_run)
vectors_skipped=$(count "$report" vectors_skipped)

[ "$cells_total" -eq 768 ] ||
    fail "cells_total is $cells_total, expected the 768-cell space"
[ $((cells_valid + cells_undefined)) -eq "$cells_total" ] ||
    fail "cells_valid + cells_undefined is not cells_total"
expand=$(grep -c '|EXPAND|' "$SPEC")
[ $((cells_with_exec + expand)) -eq "$cells_valid" ] ||
    fail "cells_with_exec + $expand EXPAND cells is not cells_valid"
[ "$cells_with_fault" -eq "$cells_undefined" ] ||
    fail "cells_with_fault is not cells_undefined"
[ "$vectors_run" -gt 0 ] || fail "zero execution: vectors_run is 0"
[ "$vectors_run" -eq $((vectors_total - vectors_skipped)) ] ||
    fail "vectors_run != vectors_total - vectors_skipped"

vectors_expected=$(grep -c '^name=' "$VEC")
[ "$vectors_run" -eq "$vectors_expected" ] ||
    fail "vectors_run ($vectors_run) != vectors_expected ($vectors_expected)"

ran=$(./"$BUILD/test_isa" "$VEC" |
    sed -n 's/.*ran \([0-9][0-9]*\) vector.*/\1/p')
[ -n "$ran" ] || fail "the comparator did not report a vector count"
[ "$ran" -eq "$vectors_expected" ] ||
    fail "the comparator ran $ran, expected $vectors_expected"
[ "$ran" -gt 0 ] || fail "the comparator ran zero vectors"

printf '%s\n' "PASS: coverage manifest (cells $cells_valid valid + $cells_undefined undefined, $vectors_run/$vectors_expected vectors)"

# --- Direction 2: a removed valid cell fails the manifest. ---
awk '$0 !~ /notes=cell=0:00$/' "$VEC" > "$WORK/missing-cell.vec"
if "$BUILD/gen-vectors" --coverage "$SPEC" "$WORK/missing-cell.vec" \
        > "$WORK/missing.out" 2> "$WORK/missing.err"; then
    fail "coverage accepted a vector file missing a valid cell"
fi
grep -q '0:00' "$WORK/missing.err" ||
    fail "the missing-cell failure does not name cell 0:00"
# The comparator's explicit-path mode runs exactly the file it is given; the
# full-table coverage assertion is gen-vectors' job (above). It must still run
# the remaining vectors and report a nonzero count, so a subset cannot pass
# silently by running nothing.
subset_ran=$(./"$BUILD/test_isa" "$WORK/missing-cell.vec" 2>/dev/null |
    sed -n 's/.*ran \([0-9][0-9]*\) vector.*/\1/p')
[ -n "$subset_ran" ] || fail "the comparator reported no count for the subset"
[ "$subset_ran" -gt 0 ] || fail "the comparator ran zero vectors for the subset"
printf '%s\n' "PASS: a missing valid cell fails the manifest; the comparator runs the subset"

# --- Direction 3: an exec vector for an undefined cell fails. ---
awk '
    { print }
    !done && $0 ~ /^name=/ && $0 ~ /kind=exec/ {
        line = $0
        sub(/notes=cell=.*/, "notes=cell=0:7C", line)
        print line
        done = 1
    }
' "$VEC" > "$WORK/extra-exec.vec"
if "$BUILD/gen-vectors" --coverage "$SPEC" "$WORK/extra-exec.vec" \
        > "$WORK/extra.out" 2> "$WORK/extra.err"; then
    fail "coverage accepted an exec vector for an undefined cell"
fi
grep -q '0:7C' "$WORK/extra.err" ||
    fail "the undefined-exec failure does not name cell 0:7C"
printf '%s\n' "PASS: an exec vector for an undefined cell fails"

# --- Direction 4: an empty vector file fails (zero execution). ---
printf 'MBV1|fact=00000000|gen=1|seed=0\n' > "$WORK/empty.vec"
if "$BUILD/gen-vectors" --coverage "$SPEC" "$WORK/empty.vec" \
        > "$WORK/empty.out" 2> "$WORK/empty.err"; then
    fail "coverage accepted an empty vector file"
fi
grep -q 'zero vectors' "$WORK/empty.err" ||
    fail "the empty-file failure does not report zero execution"
if ./"$BUILD/test_isa" "$WORK/empty.vec" >/dev/null 2>&1; then
    fail "the comparator accepted an empty vector file"
fi
printf '%s\n' "PASS: an empty vector file fails (zero execution)"

printf '%s\n' "PASS: SYN coverage gate"
