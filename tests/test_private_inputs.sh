#!/bin/sh
# Self-test for the deferred private-input gate and the nomination record.
#
# Every case uses a synthetic .local-shaped tree under build/private-inputs/
# and never reads or writes the real .local/. The tracked tree must be
# unchanged by a --full run. The forbidden literals are built at runtime or
# stored as hex so this tracked file never carries the values it plants.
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

# The gate drives the runner; build it if this test is run standalone.
if [ ! -x build/minibread ]; then
    make build/minibread >/dev/null
fi

tmp=build/private-inputs
local=$tmp/local
empty=$tmp/empty
records=$tmp/records

rm -rf "$tmp"
mkdir -p "$local/bios" "$local/carts" "$empty" "$records"

cp fixtures/bios_stock_shaped.bin "$local/bios/bios.min"
cp fixtures/cart_layout_full.min "$local/carts/candidate-1.min"
cp fixtures/planted_unsupported.min "$local/carts/candidate-2.min"
cp fixtures/planted_illegal_access.min "$local/carts/candidate-3.min"

# --- Case 1: CI set refuses with exit 2 and the fixed line. ---
if CI=1 tools/phase4-private-inputs.sh --check > "$tmp/ci.out" \
        2> "$tmp/ci.err"; then
    ci_status=0
else
    ci_status=$?
fi
if [ "$ci_status" -eq 2 ] &&
        grep -q 'refusing to run in CI' "$tmp/ci.err" &&
        ! grep -q 'check:' "$tmp/ci.out"; then
    pass "CI refusal (exit 2, fixed line, nothing read)"
else
    fail "CI refusal (exit $ci_status)"
fi

# --- Case 2: the synthetic tree passes --check. ---
if MINIBREAD_LOCAL_ROOT="$local" tools/phase4-private-inputs.sh --check \
        > "$tmp/check.out" 2>&1; then
    check_status=0
else
    check_status=$?
fi
if [ "$check_status" -eq 0 ] &&
        grep -q '^check: ok$' "$tmp/check.out"; then
    pass "--check accepts the stock BIOS and exactly three cartridges"
else
    fail "--check rejected the synthetic tree (exit $check_status)"
fi

# --- Case 3: a FreeBIOS-like image fails the identity check with exit 3. ---
cp fixtures/freebios_like.bin "$local/bios/bios.min"
if MINIBREAD_LOCAL_ROOT="$local" tools/phase4-private-inputs.sh --check \
        > "$tmp/freebios.out" 2>&1; then
    freebios_status=0
else
    freebios_status=$?
fi
if [ "$freebios_status" -eq 3 ] &&
        grep -q 'bios identity is not stock' "$tmp/freebios.out" &&
        grep -q 'result=missing_nintendo' "$tmp/freebios.out"; then
    pass "--check rejects a FreeBIOS-like image (exit 3, discriminator named)"
else
    fail "--check FreeBIOS-like image (exit $freebios_status)"
fi

# --- Case 4: an empty tree fails with exit 3. ---
if MINIBREAD_LOCAL_ROOT="$empty" tools/phase4-private-inputs.sh --check \
        > "$tmp/empty.out" 2>&1; then
    empty_status=0
else
    empty_status=$?
fi
if [ "$empty_status" -eq 3 ] &&
        grep -q 'missing bios image' "$tmp/empty.out" &&
        grep -q 'expected exactly 3 cartridges' "$tmp/empty.out"; then
    pass "--check rejects an empty tree (exit 3, both inputs named)"
else
    fail "--check empty tree (exit $empty_status)"
fi

# --- Case 5: --full writes only under the synthetic root, prints no path. ---
cp fixtures/bios_stock_shaped.bin "$local/bios/bios.min"
before_status=$(git status --porcelain)
if MINIBREAD_LOCAL_ROOT="$local" tools/phase4-private-inputs.sh --full \
        > "$tmp/full.out" 2> "$tmp/full.err"; then
    full_status=0
else
    full_status=$?
fi
after_status=$(git status --porcelain)

case5_ok=1
[ "$full_status" -eq 0 ] || case5_ok=0
[ "$before_status" = "$after_status" ] || case5_ok=0
grep -q '^images: 3$' "$tmp/full.out" || case5_ok=0
grep -q '^img-01: layout=full ' "$tmp/full.out" || case5_ok=0
grep -q '^img-02: layout=trimmed ' "$tmp/full.out" || case5_ok=0
grep -q '^img-03: layout=trimmed ' "$tmp/full.out" || case5_ok=0
grep -q '^record: ok$' "$tmp/full.out" || case5_ok=0
# No path separator and no filename may reach stdout.
if grep -q '/' "$tmp/full.out"; then
    case5_ok=0
fi
if grep -q 'candidate-' "$tmp/full.out"; then
    case5_ok=0
fi
if grep -q 'bios.min' "$tmp/full.out"; then
    case5_ok=0
fi
# Every result landed under the synthetic root only.
[ -f "$local/evidence/img-01.txt" ] || case5_ok=0
[ -f "$local/evidence/img-02.txt" ] || case5_ok=0
[ -f "$local/evidence/img-03.txt" ] || case5_ok=0
[ -f "$local/evidence/bios.sha256" ] || case5_ok=0
[ -f "$local/nomination-map.txt" ] || case5_ok=0
grep -q 'candidate-1.min' "$local/nomination-map.txt" || case5_ok=0
if [ "$case5_ok" -eq 1 ]; then
    pass "--full writes only under the local root, prints opaque facts"
else
    fail "--full contract (exit $full_status)"
fi

# --- Case 6: a budget stop is the device-wait signal, not a fault. ---
# The stock run reaches the delay loop and stops at the cycle budget with
# status stopped/reason cycle_budget_exhausted, which the gate accepts as the
# 5A exit while still recording it as the first stop.
cp fixtures/bios_budget_loop.bin "$local/bios/bios.min"
if MINIBREAD_LOCAL_ROOT="$local" tools/phase4-private-inputs.sh --full \
        > "$tmp/budget.out" 2> "$tmp/budget.err"; then
    budget_status=0
else
    budget_status=$?
fi
if [ "$budget_status" -eq 0 ] &&
        grep -q 'stock=stopped reason=cycle_budget_exhausted' \
            "$tmp/budget.out" &&
        grep -q 'stock_first_fault: cycle_budget_exhausted' \
            "$local/evidence/img-01.txt"; then
    pass "--full accepts a budget stop as the device-wait signal"
else
    fail "--full budget stop (exit $budget_status)"
fi

# --- Case 7: --record-check rejects each planted leak and accepts clean. ---
clean=$records/clean.txt
private_path=$records/private-path.txt
rom_name=$records/rom-name.txt
firmware=$records/firmware.txt
hash_record=$records/hash.txt
non_ascii=$records/non-ascii.txt
private_root=$records/private-root.txt

printf 'img-01 primary\nimg-02 control\nimg-03 control\n' > "$clean"
printf 'owner home /%s/%s/private\n' 'Users' 'example' > "$private_path"
printf 'cartridge candidate-1.min\n' > "$rom_name"
printf '%s\n' "$(printf '\116\111\116\124\105\116\104\117')" > "$firmware"
printf 'digest %064d\n' 0 > "$hash_record"
printf 'caf\303\251\n' > "$non_ascii"
printf 'mapping .local/map.txt\n' > "$private_root"

case7_ok=1
if ! MINIBREAD_RECORD="$clean" tools/phase4-private-inputs.sh \
        --record-check > /dev/null 2>&1; then
    case7_ok=0
fi
if MINIBREAD_RECORD=docs/title-nomination.md \
        tools/phase4-private-inputs.sh --record-check > /dev/null 2>&1; then
    :
else
    case7_ok=0
fi
for planted in "$private_path" "$rom_name" "$firmware" "$hash_record" \
        "$non_ascii" "$private_root"; do
    if MINIBREAD_RECORD="$planted" tools/phase4-private-inputs.sh \
            --record-check > /dev/null 2>&1; then
        case7_ok=0
    fi
done
if [ "$case7_ok" -eq 1 ]; then
    pass "--record-check rejects each planted leak and accepts clean records"
else
    fail "--record-check planted-leak directions"
fi

# --- Case 8: the tracked record carries no 64-hex string. ---
if grep -Eq '[0-9a-fA-F]{64}' docs/title-nomination.md; then
    fail "docs/title-nomination.md contains a 64-hex string"
else
    pass "docs/title-nomination.md contains no 64-hex string"
fi

if [ "$failures" -ne 0 ]; then
    printf 'FAIL: private-input self-test had %d failing case(s)\n' \
        "$failures" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: private-input gate refusal, presence, identity, --full and record check"
