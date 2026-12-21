#!/bin/sh
# Local-only Phase 5 BIOS/cartridge progress reporter.
#
# This tool reads the owner's private BIOS and cartridge images under .local/
# and prints aggregate counts only: never a path, filename, hash or title.
# It refuses to run when CI is set, before any input read.
#
# The 5A exit criterion is zero unsupported opcodes on the BIOS, the selected
# title and both controls. A budget or frame stop is progress, not a fault.
#
# Modes:
#   (default)     report the private BIOS and three cartridges
#   --check       delegate to tools/phase4-private-inputs.sh --check
#   --self-test   prove the clean/planted failing direction with tracked
#                 fixtures only (no private input)
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#
# Exit codes:
#   0  the report ran, or NOT RUN for missing private input
#   2  CI refusal or usage
#   4  unsupported_opcode on the BIOS or a cartridge path
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# CI refusal first: a fixed line, exit 2, before any input read.
if [ -n "${CI:-}" ]; then
    printf '%s\n' "phase5-bios-progress: refusing to run in CI" >&2
    exit 2
fi

LC_ALL=C
export LC_ALL

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
bios_path=$local_root/bios/bios.min
carts_dir=$local_root/carts
runner=build/minibread
# The BIOS-leg control cart must be clean: fixtures/cart_layout_full.min keeps
# the planted 0x7C for the layout/first-fault tests and is not a BIOS control.
control_cart=fixtures/cart_boot_clean.min
clean_bios=fixtures/bios_budget_loop.bin
planted_bios=fixtures/bios_stock_shaped.bin

usage() {
    printf 'Usage: %s [--check | --self-test | --help]\n' "${0##*/}"
    printf 'Reports BIOS/cartridge first faults with counts only.\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
}

ensure_runner() {
    if [ -x "$runner" ]; then
        return 0
    fi
    if ! make "$runner" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: cannot build the runner" >&2
        exit 1
    fi
}

# First quoted value for a top-level JSON key. sed only: this repository
# ships no JSON library and no jq.
field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

run_json() {
    "$runner" "$@" --json 2>/dev/null || true
}

# Classify the runner document into the fixed counters. A refusal or an
# unreadable document is a gate failure, never a silent success.
classify() {
    last_status=$(field "$1" status)
    last_reason=$(field "$1" reason)
    last_pc=$(field "$1" instr_pc_hex)
    last_opcode=$(field "$1" opcode_hex)
    last_frames=$(printf '%s\n' "$1" |
        sed -n 's/.*"frames": \([0-9][0-9]*\).*/\1/p' | head -n 1)
    [ -n "$last_status" ] || last_status=unreadable
    [ -n "$last_reason" ] || last_reason=unreadable
    [ -n "$last_pc" ] || last_pc=-
    [ -n "$last_opcode" ] || last_opcode=-
    [ -n "$last_frames" ] || last_frames=0
    last_unsupported=0
    if [ "$last_status" = "refused" ] || [ "$last_status" = "unreadable" ] ||
            [ "$last_reason" = "unsupported_opcode" ]; then
        last_unsupported=1
    fi
}

# Run one stock-boot case and print its counts. Returns 4 when the case is an
# unsupported opcode or a gate failure, 0 otherwise. The optional fourth
# argument bounds the cycle budget for the clean self-test fixture.
run_case() {
    case_bios=$1
    case_cart=$2
    case_label=$3
    case_cycles=${4:-}
    if [ -n "$case_cycles" ]; then
        case_json=$(run_json --bios "$case_bios" --cart "$case_cart" \
            --boot stock --cycles "$case_cycles")
    else
        case_json=$(run_json --bios "$case_bios" --cart "$case_cart" \
            --boot stock)
    fi
    classify "$case_json"
    printf '%s reason=%s pc=%s opcode=%s unsupported=%d status=%s frames=%s\n' \
        "$case_label" "$last_reason" "$last_pc" "$last_opcode" \
        "$last_unsupported" "$last_status" "$last_frames"
    if [ "$last_unsupported" -ne 0 ]; then
        return 4
    fi
    return 0
}

# Fast-boot one cartridge with no BIOS. This proves the clean boot cart's own
# entry loops on documented cells and stops at the budget with no unsupported
# opcode, independently of the BIOS leg.
run_fast_case() {
    case_cart=$1
    case_label=$2
    case_cycles=$3
    case_json=$(run_json --cart "$case_cart" --boot fast --cycles "$case_cycles")
    classify "$case_json"
    printf '%s reason=%s pc=%s opcode=%s unsupported=%d status=%s frames=%s\n' \
        "$case_label" "$last_reason" "$last_pc" "$last_opcode" \
        "$last_unsupported" "$last_status" "$last_frames"
    if [ "$last_unsupported" -ne 0 ]; then
        return 4
    fi
    return 0
}

mode_self_test() {
    ensure_runner
    if run_case "$clean_bios" "$control_cart" "clean_fixture" 200; then
        clean_rc=0
    else
        clean_rc=$?
    fi
    clean_unsupported=$last_unsupported
    if run_fast_case "$control_cart" "clean_cart" 200; then
        cart_rc=0
    else
        cart_rc=$?
    fi
    cart_unsupported=$last_unsupported
    if run_case "$planted_bios" "$control_cart" "planted_fixture"; then
        planted_rc=0
    else
        planted_rc=$?
    fi
    planted_unsupported=$last_unsupported
    if [ "$clean_rc" -ne 0 ] || [ "$clean_unsupported" -ne 0 ]; then
        printf 'FAIL: clean fixture did not pass (rc=%d unsupported=%d)\n' \
            "$clean_rc" "$clean_unsupported" >&2
        exit 1
    fi
    if [ "$cart_rc" -ne 0 ] || [ "$cart_unsupported" -ne 0 ]; then
        printf 'FAIL: clean cart did not pass (rc=%d unsupported=%d)\n' \
            "$cart_rc" "$cart_unsupported" >&2
        exit 1
    fi
    if [ "$planted_rc" -ne 4 ] || [ "$planted_unsupported" -eq 0 ]; then
        printf 'FAIL: planted fixture did not fail (rc=%d unsupported=%d)\n' \
            "$planted_rc" "$planted_unsupported" >&2
        exit 1
    fi
    printf '%s\n' \
        "PASS: self-test clean=0 planted=4 (clean unsupported=0, clean cart unsupported=0)"
    exit 0
}

mode_check() {
    sh tools/phase4-private-inputs.sh --check
    exit 0
}

# Run one opaque image through the stock path and print its fixed counts. The
# ID is the only identifier; the filename and path never reach the output.
run_image() {
    image_id=$1
    image_path=$2
    case "$image_id" in
    img-02) image_role=title ;;
    *) image_role=control ;;
    esac
    image_json=$(run_json --bios "$bios_path" --cart "$image_path" \
        --boot stock)
    classify "$image_json"
    printf '%s role=%s reason=%s pc=%s opcode=%s unsupported=%d status=%s frames=%s\n' \
        "$image_id" "$image_role" "$last_reason" "$last_pc" "$last_opcode" \
        "$last_unsupported" "$last_status" "$last_frames"
    if [ "$last_unsupported" -ne 0 ]; then
        return 4
    fi
    return 0
}

# An image ID is printed verbatim, so it must be opaque. A mis-authored map
# that carries a title or filename fails here instead of leaking.
valid_id() {
    case "$1" in
    img-[0-9][0-9]) return 0 ;;
    *) return 1 ;;
    esac
}

mode_report() {
    if [ ! -d "$local_root" ] || [ ! -f "$bios_path" ]; then
        printf '%s\n' "NOT RUN"
        exit 0
    fi

    map_file=$local_root/nomination-map.txt

    # Count the images that will run. A missing map falls back to the sorted
    # cartridge files as img-01..img-03.
    images=0
    if [ -f "$map_file" ]; then
        while IFS="$(printf '\t')" read -r id filename; do
            [ -n "$id" ] || continue
            [ -n "$filename" ] || continue
            if ! valid_id "$id"; then
                printf '%s\n' \
                    "FAIL: nomination map ID is not opaque (expected img-NN)" >&2
                exit 2
            fi
            [ -f "$carts_dir/$filename" ] || continue
            images=$((images + 1))
        done < "$map_file"
    else
        for path in "$carts_dir"/*.min; do
            [ -f "$path" ] || continue
            images=$((images + 1))
        done
    fi
    if [ "$images" -eq 0 ]; then
        printf '%s\n' "NOT RUN"
        exit 0
    fi

    ensure_runner
    printf 'images=%d\n' "$images"

    if run_case "$bios_path" "$control_cart" "bios_first_fault"; then
        bios_rc=0
    else
        bios_rc=$?
    fi

    unsupported=0
    if [ "$bios_rc" -eq 4 ]; then
        unsupported=$((unsupported + 1))
    fi

    if [ -f "$map_file" ]; then
        while IFS="$(printf '\t')" read -r id filename; do
            [ -n "$id" ] || continue
            [ -n "$filename" ] || continue
            if ! valid_id "$id"; then
                printf '%s\n' \
                    "FAIL: nomination map ID is not opaque (expected img-NN)" >&2
                exit 2
            fi
            path=$carts_dir/$filename
            [ -f "$path" ] || continue
            if run_image "$id" "$path"; then
                :
            else
                rc=$?
                [ "$rc" -eq 4 ] && unsupported=$((unsupported + 1))
            fi
        done < "$map_file"
    else
        n=0
        for path in "$carts_dir"/*.min; do
            [ -f "$path" ] || continue
            n=$((n + 1))
            id=$(printf 'img-%02d' "$n")
            if run_image "$id" "$path"; then
                :
            else
                rc=$?
                [ "$rc" -eq 4 ] && unsupported=$((unsupported + 1))
            fi
        done
    fi

    printf 'unsupported_opcodes=%d\n' "$unsupported"
    if [ "$unsupported" -gt 0 ]; then
        printf '%s\n' \
            "FAIL: unsupported opcode on the BIOS or cartridge path" >&2
        exit 4
    fi
    exit 0
}

case "${1:-}" in
"")
    mode_report
    ;;
--check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_check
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
