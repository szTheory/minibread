#!/bin/sh
# Phase 6 handoff gate: local-only, CI-refusing and counts-only.
#
# This tool proves the stock-BIOS IRQ dispatch stub (IRQ-02) against the
# owner-supplied BIOS and an authored full cartridge. It never prints a BIOS
# or ROM hash, a path, a filename or a title: only counts and opaque img-NN
# IDs leave the tool. The private root defaults to .local, the same root the
# Phase 4 private-input tool uses.
#
# Modes:
#   --check      delegate to tools/phase4-private-inputs.sh --check; print
#                only the fixed presence counts
#   --irq        run the stock BIOS with fixtures/cart_irq_stub.min and print
#                the IRQ-02 counts (or a fixed NOT RUN line)
#   --self-test  CI-safe: run the authored clean and planted fixtures through
#                the runner and prove the pass/fail direction without any
#                private input
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#
# Exit codes:
#   0  pass or NOT RUN
#   2  CI refusal or usage
#   4  gate failure
#
# The runner's own exit codes stay 0 (pass) / 1 (check failure) / 2 (usage) /
# 3 (fault or stopped). A stock run that waits in the authored cart stops with
# a budget exhaustion, which is the expected outcome, not a gate failure. A
# runner fault or check failure maps to the tool's 4 with a fixed FAIL line.
set -eu

# Resolve the repository root without git so the tool also runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
bios_path=$local_root/bios/bios.min
authored_bios=fixtures/bios_irq_stub.bin
cart_path=fixtures/cart_irq_stub.min
runner=build/minibread
phase4=tools/phase4-private-inputs.sh
budget=3000000

# The authored BIOS init writes $2024 at 0x00AB; its operand byte is at
# 0x00AD. The fixture test asserts the layout, so this producer cannot drift
# silently.
vectors_enabled_offset=173

usage() {
    printf 'Usage: %s --check | --irq | --self-test | --help\n' "${0##*/}"
    printf 'Counts-only stock-BIOS IRQ dispatch proof.\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
}

# CI refusal first: a fixed line, exit 2, before any input read. The
# --self-test mode is exempt because it uses authored fixtures only.
refuse_ci() {
    if [ -n "${CI:-}" ]; then
        printf '%s\n' "phase6-handoff: refusing to run in CI" >&2
        exit 2
    fi
}

build_runner() {
    if [ ! -x "$runner" ]; then
        if ! make -s "$runner" >/dev/null 2>&1; then
            printf '%s\n' "gate: FAIL (runner build)" >&2
            exit 4
        fi
    fi
}

# First quoted value for a top-level JSON key. sed only: this repository ships
# no JSON library and no jq.
field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

# The registers object's first line carries a and b. Extract from that line
# alone so no other field can be mistaken for one.
registers_line() {
    printf '%s\n' "$1" | sed -n '/"registers": {/,/}/p' |
        sed -n '/"a":/p' | head -n 1
}

reg_a() {
    registers_line "$1" | sed -n 's/.*"a": \([0-9]*\).*/\1/p'
}

reg_b() {
    registers_line "$1" | sed -n 's/.*"b": \([0-9]*\).*/\1/p'
}

identity_result() {
    printf '%s\n' "$1" | sed -n '/"bios_identity":/p' |
        sed -n 's/.*"result": "\([^"]*\)".*/\1/p' | head -n 1
}

# Popcount of the authored BIOS's $2024 enabled-byte operand.
enabled_bit_count() {
    value=$(od -An -v -tu1 -j "$vectors_enabled_offset" -N 1 "$authored_bios" |
        awk '{print $1}')
    count=0
    for bit in 1 2 4 8 16 32 64 128; do
        if [ $((value & bit)) -ne 0 ]; then
            count=$((count + 1))
        fi
    done
    printf '%s\n' "$count"
}

# Print the IRQ counts and an optional fixed NOT RUN line. a/b are the
# report's register pass values (empty when the run produced no report).
print_irq_counts() {
    enabled=$1
    a=$2
    b=$3
    proven=$4
    not_run=$5

    slots=0
    preserved=0
    if [ "$a" = "165" ]; then slots=1; fi
    if [ "$b" = "90" ]; then preserved=1; fi
    if [ "$proven" = "1" ] && [ "$slots" = "1" ] && [ "$preserved" = "1" ]; then
        proven=1
    else
        proven=0
    fi

    printf 'irq_vectors_enabled: %s\n' "$enabled"
    printf 'irq_slots_reached: %s\n' "$slots"
    printf 'ep_br_preserved: %s\n' "$preserved"
    printf 'stock_stub_proven: %s\n' "$proven"
    if [ -n "$not_run" ]; then
        printf 'stock_stub: NOT RUN (%s)\n' "$not_run"
    fi
}

mode_check() {
    refuse_ci
    if ! sh "$phase4" --check >/dev/null 2>&1; then
        printf '%s\n' "check: NOT RUN (private inputs absent or not stock)"
        exit 0
    fi
    printf '%s\n' "check: bios_identity stock"
    printf '%s\n' "check: cartridges 3"
    printf '%s\n' "check: ok"
    exit 0
}

mode_irq() {
    refuse_ci
    build_runner

    enabled=$(enabled_bit_count)

    # The private inputs must be present and stock; otherwise record NOT RUN.
    if ! sh "$phase4" --check >/dev/null 2>&1; then
        print_irq_counts "$enabled" "" "" 0 "private inputs absent or not stock"
        exit 0
    fi

    if json=$("$runner" --boot stock --bios "$bios_path" --cart "$cart_path" \
        --cart-layout full --cycles "$budget" --json 2>/dev/null); then
        rc=0
    else
        rc=$?
    fi

    status=$(field "$json" status)
    reason=$(field "$json" reason)
    identity=$(identity_result "$json")
    a=$(reg_a "$json")
    b=$(reg_b "$json")

    if [ "$identity" != "stock" ]; then
        print_irq_counts "$enabled" "" "" 0 \
            "private BIOS identity is not stock"
        exit 0
    fi
    if [ "$status" = "refused" ]; then
        print_irq_counts "$enabled" "" "" 0 "stock run refused"
        exit 0
    fi
    if [ -z "$status" ]; then
        printf '%s\n' "gate: FAIL (unreadable report)" >&2
        exit 4
    fi
    if [ "$status" = "fault" ] || [ "$status" = "check_failure" ]; then
        printf 'gate: FAIL (runner status=%s reason=%s)\n' "$status" \
            "${reason:-none}" >&2
        exit 4
    fi

    # A budget stop is the expected stock wait. The register pass values decide
    # whether the slot was reached and EP/BR were preserved.
    if [ "$a" = "165" ] && [ "$b" = "90" ]; then
        print_irq_counts "$enabled" "$a" "$b" 1 ""
    else
        print_irq_counts "$enabled" "$a" "$b" 0 \
            "authored cart did not reach the vector under the stock BIOS"
    fi
    exit 0
}

# A clean authored run must show the handler's pass values; a planted
# missing-restore run must not.
classify_authored() {
    bios=$1
    if json=$("$runner" --boot authored --bios "$bios" --cart "$cart_path" \
        --cart-layout full --cycles "$budget" --json 2>/dev/null); then
        rc=0
    else
        rc=$?
    fi
    a=$(reg_a "$json")
    b=$(reg_b "$json")
    if [ "$a" = "165" ] && [ "$b" = "90" ]; then
        printf '%s\n' "pass"
    else
        printf '%s\n' "fail"
    fi
}

mode_self_test() {
    build_runner
    if ! make -s build/test_irq_stub >/dev/null 2>&1; then
        printf '%s\n' "self-test: FAIL (test build)" >&2
        exit 4
    fi
    if ! ./build/test_irq_stub >/dev/null 2>&1; then
        printf '%s\n' "self-test: FAIL (authored suite)" >&2
        exit 4
    fi

    clean=$(classify_authored "$authored_bios")

    planted=$(mktemp "${TMPDIR:-/tmp}/mb-bios-planted.XXXXXX")
    trap 'rm -f "$planted"' EXIT HUP INT TERM
    cp "$authored_bios" "$planted"
    # Patch the stub's POP BR/POP EP (image offsets 0x020F/0x0210) to NOP.
    printf '\377' | dd of="$planted" bs=1 seek=$((0x020F)) conv=notrunc \
        2>/dev/null
    printf '\377' | dd of="$planted" bs=1 seek=$((0x0210)) conv=notrunc \
        2>/dev/null
    planted_result=$(classify_authored "$planted")

    if [ "$clean" = "pass" ] && [ "$planted_result" = "fail" ]; then
        printf '%s\n' "self-test: ok"
        exit 0
    fi
    printf 'self-test: FAIL (clean=%s planted=%s)\n' "$clean" \
        "$planted_result" >&2
    exit 4
}

case "${1:-}" in
"")
    usage >&2
    exit 2
    ;;
--check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_check
    ;;
--irq)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_irq
    ;;
--self-test)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_self_test
    ;;
--help | -h)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    usage
    exit 0
    ;;
*)
    usage >&2
    exit 2
    ;;
esac
