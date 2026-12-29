#!/bin/sh
# SYN vector gate.
#
# Regenerates the MBV1 vector file and its C mirror into build/, compares
# both against the committed baseline, recomputes the FNV-1a fact-table hash,
# compiles the generated mirror, and proves the comparator's failing
# direction with a zero-record file and a planted wrong-expected-bit record.
#
# Exit codes:
#   0  the committed vectors are current and the comparator rejects bad input
#   1  drift, a hash mismatch, a compile failure, or a vacuous comparator
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

BUILD=build
OUT="$BUILD/vectors"
VEC=tests/vectors/s1c88_syn.vec
INC=tests/vectors/s1c88_syn.inc

fail() {
    printf 'FAIL: %s\n' "$1" >&2
    exit 1
}

mkdir -p "$OUT"

make "$BUILD/gen-vectors" "$BUILD/test_isa" >/dev/null

"$BUILD/gen-vectors" tools/isa/s1c88_spec.inc \
    "$OUT/s1c88_syn.vec" "$OUT/s1c88_syn.inc"

cmp "$VEC" "$OUT/s1c88_syn.vec" ||
    fail "regenerated vectors differ from $VEC"
cmp "$INC" "$OUT/s1c88_syn.inc" ||
    fail "regenerated C mirror differs from $INC"

committed_fact=$(sed -n '1s/.*fact=\([0-9a-f]*\).*/\1/p' "$VEC")
computed_fact=$("$BUILD/gen-vectors" --hash tools/isa/s1c88_spec.inc)
if [ -z "$committed_fact" ] || [ "$committed_fact" != "$computed_fact" ]; then
    fail "fact-table hash mismatch (committed ${committed_fact:-missing}, computed $computed_fact)"
fi

cat > "$OUT/probe.c" <<'EOF'
#include "s1c88_syn.inc"

int main(void)
{
    return mb_syn_vector_count == 0u ? 1 : 0;
}
EOF
cc -std=c99 -Wall -Wextra -pedantic -Werror -I"$OUT" "$OUT/probe.c" \
    -o "$OUT/probe" || fail "generated C mirror does not compile"
"$OUT/probe" || fail "generated C mirror is empty"

"$BUILD/test_isa" "$VEC" >/dev/null ||
    fail "committed vectors do not pass the comparator"

printf 'MBV1|fact=%s|gen=1|seed=0\n' "$committed_fact" > "$OUT/zero.vec"
if "$BUILD/test_isa" "$OUT/zero.vec" >/dev/null 2>&1; then
    fail "a zero-record vector file was accepted"
fi

awk 'BEGIN{done=0} {
    if (!done && $0 ~ /^name=/ && $0 ~ /kind=exec/) {
        sub(/cycles=[0-9]+/, "cycles=99")
        done=1
    }
    print
}' "$VEC" > "$OUT/planted.vec"
if "$BUILD/test_isa" "$OUT/planted.vec" >/dev/null 2>&1; then
    fail "a planted wrong expected cycle was accepted"
fi

printf '%s\n' \
    "PASS: vectors current (fact=$committed_fact), mirror compiles, zero-record and planted-bit cases rejected"
