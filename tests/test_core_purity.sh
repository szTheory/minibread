#!/bin/sh
# Core-purity gate self-test.
#
# Proves the gate in both directions so its failing path is a repeatable
# automated check rather than a manual note:
#   1. tools/check-core-purity.sh exits 0 for the clean core sources.
#   2. It exits 1 for a source copy containing one forbidden host call.
#
# The negative copy is written under build/ and removed on exit. The
# forbidden-call text never appears in a tracked core source.
set -eu
cd "$(git rev-parse --show-toplevel)"

failures=0

pass() {
    printf '%s\n' "PASS: $1"
}

fail() {
    printf '%s\n' "FAIL: $1" >&2
    failures=$((failures + 1))
}

# --- Direction 1: the clean core sources must be accepted. ---
if tools/check-core-purity.sh src/bus.c src/cpu.c src/machine.c; then
    pass "clean core sources accepted"
else
    fail "clean core sources rejected"
fi

# --- Direction 2: a planted forbidden host call must be rejected. ---
# tools/check.sh may run this on a fresh checkout before any build, so create
# build/ explicitly and clean the copy up with a trap.
mkdir -p build
negative=build/core_purity_negative.c
cleanup() {
    rm -f "$negative"
}
trap cleanup EXIT HUP INT TERM

cat > "$negative" <<'EOF'
#include <stdlib.h>

int mb_core_purity_negative(void)
{
    return rand();
}
EOF

if tools/check-core-purity.sh "$negative"; then
    fail "planted forbidden host call was accepted"
else
    pass "planted forbidden host call rejected"
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: core-purity self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' "PASS: core-purity self-test (clean accepted, planted rejected)"
