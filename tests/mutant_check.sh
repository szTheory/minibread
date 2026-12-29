#!/bin/sh
# Test-only mutant matrix.
#
# Every entry is a build-flag mutation of one documented decoder behavior. The
# gate builds the named test binary with the flag, asserts the suite fails, and
# prints the first failing case. It then proves the clean build passes and that
# the clean compile command defines no mutant flag.
#
# The hooks are inline conditionals, so a symbol scan would be vacuous; the
# leak guard checks the compile command for -DMB_TEST_MUTATE_ instead.
#
# The required list is also checked against the sources, so the matrix cannot
# silently shrink: a removed hook is reported as a missing mutant. The
# --self-test proves that direction with a copied source.
#
# Never part of check-fast or a shipped artifact.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

BUILD=build
MUTANT_BUILD="$BUILD/mutants"

# flag|test-binary[,test-binary]. One mutant per decoder family; the SYN suite
# covers every arithmetic/flag/memory family, the bank and exception binaries
# cover the two behaviors the flat SYN vectors cannot reach. The branch-base
# mutant is checked against both the SYN suite and the hand-computed KATs.
MUTANTS="
MB_TEST_MUTATE_ADD|test_isa
MB_TEST_MUTATE_D|test_isa
MB_TEST_MUTATE_U|test_isa
MB_TEST_MUTATE_MLT|test_isa
MB_TEST_MUTATE_DIV|test_isa
MB_TEST_MUTATE_SHIFT|test_isa
MB_TEST_MUTATE_NEG|test_isa
MB_TEST_MUTATE_BIT|test_isa
MB_TEST_MUTATE_EX|test_isa
MB_TEST_MUTATE_PACK|test_isa
MB_TEST_MUTATE_SWAP|test_isa
MB_TEST_MUTATE_STACK|test_isa
MB_TEST_MUTATE_BRANCH|test_isa
MB_TEST_MUTATE_BRANCH_BASE|test_cpu,test_isa
MB_TEST_MUTATE_FAULT_BANK|test_isa
MB_TEST_MUTATE_CODEBANK|test_bank
MB_TEST_MUTATE_IRQ_SC|test_exception
MB_TEST_MUTATE_PRC_MAP_ORDER|test_prc
MB_TEST_MUTATE_PRC_SCROLL_CLAMP|test_prc
MB_TEST_MUTATE_PRC_SPRITE_ORDER|test_prc,test_prc_probe
MB_TEST_MUTATE_PRC_COPY_GATE|test_display,test_prc
MB_TEST_MUTATE_LCD_PAGE|test_lcd
MB_TEST_MUTATE_LCD_COLUMN|test_lcd
"

fail() {
    printf 'FAIL: %s\n' "$1" >&2
    exit 1
}

# Every required hook must exist as an #ifdef in the given source directory.
check_required() {
    src_dir=$1
    missing=0

    for entry in $MUTANTS; do
        flag=${entry%%|*}
        if ! grep -q "^#ifdef $flag\$" "$src_dir/cpu.c" "$src_dir/machine.c" \
                "$src_dir/display.c" "$src_dir/prc.c" "$src_dir/lcd.c" \
                2>/dev/null; then
            printf 'FAIL: required mutant %s is missing from %s\n' \
                "$flag" "$src_dir" >&2
            missing=1
        fi
    done
    return "$missing"
}

self_test() {
    dir="$BUILD/mutant-selftest"

    rm -rf "$dir"
    mkdir -p "$dir"
    cp src/machine.c "$dir/machine.c"
    cp src/display.c "$dir/display.c"
    cp src/prc.c "$dir/prc.c"
    cp src/lcd.c "$dir/lcd.c"
    awk '!/^#ifdef MB_TEST_MUTATE_D$/' src/cpu.c > "$dir/cpu.c"
    if check_required "$dir" > "$dir/check.out" 2>&1; then
        fail "missing-mutant self-test did not fail after removing MB_TEST_MUTATE_D"
    fi
    grep -q 'MB_TEST_MUTATE_D' "$dir/check.out" ||
        fail "missing-mutant self-test did not name MB_TEST_MUTATE_D"
    printf '%s\n' \
        "PASS: missing-mutant self-test fails and names MB_TEST_MUTATE_D"
}

if [ "${1:-}" = "--self-test" ]; then
    self_test
    exit 0
fi

# --- The required hooks exist in the real sources. ---
check_required src || fail "the mutant matrix shrank"

# --- Each mutant must make its test binary fail. ---
count=0
mkdir -p "$MUTANT_BUILD"
for entry in $MUTANTS; do
    flag=${entry%%|*}
    binaries=$(printf '%s' "${entry#*|}" | tr ',' ' ')
    name=${flag#MB_TEST_MUTATE_}
    dir="$MUTANT_BUILD/$name"

    count=$((count + 1))
    rm -rf "$dir"
    for binary in $binaries; do
        build_log="$dir.$binary.build.log"
        run_log="$dir.$binary.run.log"
        if ! make BUILD="$dir" CFLAGS="-D$flag" "$dir/$binary" \
                > "$build_log" 2>&1; then
            cat "$build_log" >&2
            fail "mutant $name failed to build $binary"
        fi
        if "$dir/$binary" > "$run_log" 2>&1; then
            printf 'FAIL: mutant %s was not detected by %s\n' \
                "$name" "$binary" >&2
            fail "the mutant matrix is vacuous"
        fi
        first=$(grep -m1 '^FAIL:' "$run_log" || true)
        printf 'PASS: mutant %s detected by %s: %s\n' "$name" "$binary" \
            "${first:-suite exited nonzero}"
    done
done

[ "$count" -ge 10 ] ||
    fail "the mutant matrix has $count variants; at least ten are required"

# --- The clean build passes and defines no mutant flag. ---
make cpu-smoke >/dev/null
"$BUILD/test_isa" >/dev/null || fail "the clean test_isa failed"
"$BUILD/test_bank" >/dev/null || fail "the clean test_bank failed"
"$BUILD/test_exception" >/dev/null || fail "the clean test_exception failed"

if make -n -B "$BUILD/test_cpu" | grep -q 'MB_TEST_MUTATE_'; then
    fail "the clean build compile command defines a mutant flag"
fi
if make -n -B "$BUILD/test_isa" | grep -q 'MB_TEST_MUTATE_'; then
    fail "the clean test_isa compile command defines a mutant flag"
fi
printf '%s\n' "PASS: clean build defines no mutant flag"

self_test

printf '%s\n' "PASS: mutant matrix ($count variants, clean build clean)"
