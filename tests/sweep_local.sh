#!/bin/sh
# Self-test for the local-only cartridge sweep.
#
# Proves the CI refusal, the opaque output, the mapping location, the empty
# corpus and the unknown-argument path. Every case uses a temporary
# .local-shaped tree under build/sweep-local/ and never reads or writes the
# real .local/.
#
# POSIX sh with set -eu. Prints one PASS or FAIL line per case and exits 1 if
# any case fails.
set -eu
# Resolve the repository root without git so the suite runs from an unpacked
# release tarball.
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

# The sweep drives the runner; build it if this test is run standalone.
if [ ! -x build/minibread ]; then
    make build/minibread >/dev/null
fi

tmp=build/sweep-local
carts=$tmp/carts
map=$tmp/map.txt
out=$tmp/out.txt

rm -rf "$tmp"
mkdir -p "$carts"
cp fixtures/cart_layout_full.min "$carts/a.min"
cp fixtures/planted_unsupported.min "$carts/b.min"
printf 'x' > "$carts/c.min"

# --- Case 1: CI set refuses with exit 2 and the fixed refusal line. ---
if CI=1 tools/sweep-local.sh > "$tmp/ci.out" 2> "$tmp/ci.err"; then
    ci_status=0
else
    ci_status=$?
fi
if [ "$ci_status" -eq 2 ] &&
        grep -q 'refusing to run in CI' "$tmp/ci.err" &&
        ! grep -q 'img-' "$tmp/ci.out"; then
    pass "CI refusal (exit 2, fixed refusal line, nothing scanned)"
else
    fail "CI refusal (exit $ci_status)"
fi

# --- Case 2: opaque IDs, mapping location, loads and refusals. ---
if CI= MINIBREAD_SWEEP_DIR="$carts" MINIBREAD_SWEEP_MAP="$map" \
        tools/sweep-local.sh > "$out"; then
    sweep_status=0
else
    sweep_status=$?
fi

case2_ok=1
[ "$sweep_status" -eq 0 ] || case2_ok=0
grep -Eq '^img-01: loads first_fault=[a-z_]+ pc=[0-9]+ cycles=[0-9]+$' \
    "$out" || case2_ok=0
grep -Eq '^img-02: loads first_fault=[a-z_]+ pc=[0-9]+ cycles=[0-9]+$' \
    "$out" || case2_ok=0
grep -q '^img-03: refused(too_small)$' "$out" || case2_ok=0
grep -q '^images: 3$' "$out" || case2_ok=0
grep -q '^loads: 2$' "$out" || case2_ok=0
grep -q '^refused(too_small): 1$' "$out" || case2_ok=0
grep -q '^faults: 2$' "$out" || case2_ok=0
[ -s "$map" ] || case2_ok=0
[ "$(wc -l < "$map" | tr -d ' ')" -eq 3 ] || case2_ok=0
[ -s "$tmp/img-03.json" ] || case2_ok=0
grep -q '"status": "refused"' "$tmp/img-03.json" || case2_ok=0
grep -q '"reason": "too_small"' "$tmp/img-03.json" || case2_ok=0
# No filename, path separator or private corpus path may reach the output.
if grep -Eq 'a\.min|b\.min|c\.min|\.local/carts|/' "$out"; then
    case2_ok=0
fi
if [ "$case2_ok" -eq 1 ]; then
    pass "opaque output, mapping location, loads and refusals"
else
    fail "opaque output, mapping location, loads and refusals"
fi

# --- Case 3: an empty corpus prints zero counts and exits 0. ---
mkdir -p "$tmp/empty"
if CI= MINIBREAD_SWEEP_DIR="$tmp/empty" \
        MINIBREAD_SWEEP_MAP="$tmp/empty-map.txt" \
        tools/sweep-local.sh > "$tmp/empty.out"; then
    empty_status=0
else
    empty_status=$?
fi
if [ "$empty_status" -eq 0 ] &&
        grep -q '^images: 0$' "$tmp/empty.out" &&
        grep -q '^loads: 0$' "$tmp/empty.out" &&
        [ ! -e "$tmp/empty-map.txt" ]; then
    pass "empty corpus (zero counts, exit 0, no mapping written)"
else
    fail "empty corpus (exit $empty_status)"
fi

# --- Case 4: an unknown argument exits 2. ---
if CI= tools/sweep-local.sh --bogus > "$tmp/bogus.out" 2> "$tmp/bogus.err"; then
    bogus_status=0
else
    bogus_status=$?
fi
if [ "$bogus_status" -eq 2 ]; then
    pass "unknown argument (exit 2)"
else
    fail "unknown argument (exit $bogus_status)"
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' "FAIL: sweep self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' "PASS: sweep self-test"
