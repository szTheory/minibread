#!/bin/sh
# Core-purity gate self-test.
#
# Proves the gate in both directions so its failing path is a repeatable
# automated check rather than a manual note:
#   1. tools/check-core-purity.sh exits 0 for the full clean core list.
#   2. It exits 1 for a source copy containing a forbidden host call,
#      including a printing call (fputs) that could be shadowed by a suffix
#      and a file-I/O call (rename) from the extended family.
#
# The negative copies are written under build/ and removed on exit. The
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

# --- Direction 1: the full clean core sources must be accepted. ---
if tools/check-core-purity.sh src/bus.c src/cpu.c src/machine.c \
        src/display.c src/input.c src/audio.c src/eeprom.c; then
    pass "clean core sources accepted"
else
    fail "clean core sources rejected"
fi

# --- Direction 2: a planted forbidden host call must be rejected. ---
# tools/check.sh may run this on a fresh checkout before any build, so create
# build/ explicitly and clean the copies up with a trap.
mkdir -p build
negative_rand=build/core_purity_negative_rand.c
negative_fputs=build/core_purity_negative_fputs.c
negative_rename=build/core_purity_negative_rename.c
cleanup() {
    rm -f "$negative_rand" "$negative_fputs" "$negative_rename"
}
trap cleanup EXIT HUP INT TERM

cat > "$negative_rand" <<'EOF'
#include <stdlib.h>

int mb_core_purity_negative(void)
{
    return rand();
}
EOF

cat > "$negative_fputs" <<'EOF'
#include <stdio.h>

int mb_core_purity_negative_fputs(void)
{
    return fputs("x", stdout);
}
EOF

cat > "$negative_rename" <<'EOF'
#include <stdio.h>

int mb_core_purity_negative_rename(void)
{
    return rename("a", "b");
}
EOF

if tools/check-core-purity.sh "$negative_rand"; then
    fail "planted rand call was accepted"
else
    pass "planted rand call rejected"
fi

# fputs proves the printing alternatives are not shadowed by their suffix.
if tools/check-core-purity.sh "$negative_fputs"; then
    fail "planted fputs call was accepted"
else
    pass "planted fputs call rejected"
fi

# rename proves the extended file-I/O family is enforced (IN-07).
if tools/check-core-purity.sh "$negative_rename"; then
    fail "planted rename call was accepted"
else
    pass "planted rename call rejected"
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: core-purity self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: core-purity self-test (clean accepted, planted rejected)"
