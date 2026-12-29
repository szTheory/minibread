#!/bin/sh
# Core-purity gate self-test.
#
# Proves the gate in both directions so its failing path is a repeatable
# automated check rather than a manual note:
#   1. tools/check-core-purity.sh exits 0 for the full clean core list,
#      including the libretro adapter at the host boundary.
#   2. It exits 1 for a source copy containing a forbidden host call,
#      including a printing call (fputs) that could be shadowed by a suffix,
#      a file-I/O call (rename) from the extended family, POSIX open(2) and
#      read(2) calls, and an adapter-shaped copy that opens a host file.
#
# The negative copies are written under build/ and removed on exit. The
# forbidden-call text never appears in a tracked core source.
set -eu
# Resolve the repository root without git so the gate runs from a release
# tarball; the self-test is executed from any working directory.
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

# --- Direction 1: the full clean core sources must be accepted. ---
# The adapter is host-boundary code: it may malloc, memset and memcpy, but it
# must not print or touch host files, so it belongs in the scanned set.
if tools/check-core-purity.sh src/bus.c src/boot.c src/cart.c src/cpu.c \
        src/machine.c src/display.c src/prc.c src/lcd.c src/input.c \
        src/audio.c src/eeprom.c src/rtc.c src/timer256.c src/irq.c \
        src/libretro.c; then
    pass "clean core sources accepted (including src/libretro.c)"
else
    fail "clean core sources rejected"
fi

# --- Direction 1b: the host-I/O module is excluded by the scan list only. ---
# src/bios_io.c is the adapter's host-I/O boundary and is linked only into the
# artifact. The purity predicate itself still rejects it, so its absence must
# come from the scan list, not from a clean file. src/cart.c and src/boot.c
# are pure and must stay in the scanned set. Extract just the gate invocation
# so a comment that names src/bios_io.c cannot satisfy or break the check.
scan_block=$(awk '
    /^tools\/check-core-purity\.sh/ { inside = 1 }
    inside { print }
    inside && $0 !~ /\\$/ { exit }
' tools/check.sh)
if printf '%s\n' "$scan_block" | grep -q 'src/cart.c' &&
        printf '%s\n' "$scan_block" | grep -q 'src/boot.c' &&
        ! printf '%s\n' "$scan_block" | grep -q 'src/bios_io.c'; then
    pass "scan list keeps src/cart.c and src/boot.c and excludes src/bios_io.c"
else
    fail "scan list does not match the intended purity set"
fi

# --- Direction 2: a planted forbidden host call must be rejected. ---
# tools/check.sh may run this on a fresh checkout before any build, so create
# build/ explicitly and clean the copies up with a trap.
mkdir -p build
negative_rand=build/core_purity_negative_rand.c
negative_fputs=build/core_purity_negative_fputs.c
negative_rename=build/core_purity_negative_rename.c
negative_open=build/core_purity_negative_open.c
negative_read=build/core_purity_negative_read.c
negative_adapter=build/core_purity_negative_libretro.c
cleanup() {
    rm -f "$negative_rand" "$negative_fputs" "$negative_rename" \
          "$negative_open" "$negative_read" "$negative_adapter"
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

cat > "$negative_open" <<'EOF'
#include <fcntl.h>

int mb_core_purity_negative_open(void)
{
    return open("host-output", O_RDONLY);
}
EOF

cat > "$negative_read" <<'EOF'
#include <unistd.h>

int mb_core_purity_negative_read(void)
{
    char byte;

    return (int)read(0, &byte, 1u);
}
EOF

# Adapter-shaped: the libretro boundary may allocate, but it must not open a
# host file. This proves src/libretro.c is scanned with the same predicate.
cat > "$negative_adapter" <<'EOF'
#include <stdio.h>

int mb_libretro_purity_negative(void)
{
    FILE *file = fopen("host-output", "w");

    if (file == NULL) {
        return -1;
    }
    return fclose(file);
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

# open/read prove the POSIX file-I/O family is enforced (WR-12).
if tools/check-core-purity.sh "$negative_open"; then
    fail "planted open call was accepted"
else
    pass "planted open call rejected"
fi

if tools/check-core-purity.sh "$negative_read"; then
    fail "planted read call was accepted"
else
    pass "planted read call rejected"
fi

# The adapter-shaped copy proves src/libretro.c's scan is not a silent no-op.
if tools/check-core-purity.sh "$negative_adapter"; then
    fail "adapter-shaped planted file-I/O call was accepted"
else
    pass "adapter-shaped planted file-I/O call rejected"
fi

# src/bios_io.c is the real host-I/O module. The predicate rejects it, which
# proves the exclusion above is the scan list's deliberate choice and not a
# file that would pass the gate anyway.
if tools/check-core-purity.sh src/bios_io.c; then
    fail "src/bios_io.c was accepted by the purity predicate"
else
    pass "src/bios_io.c rejected by the purity predicate (excluded by list only)"
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: core-purity self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: core-purity self-test (clean accepted, planted rejected)"
