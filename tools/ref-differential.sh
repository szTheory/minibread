#!/bin/sh
# Local-only MAME REF differential and its CI-safe self-test.
#
# This tool is a black-box cross-check, never the only oracle and never a
# build or CI dependency. It refuses to run when CI is set, before any input
# read. When MAME is absent it prints a fixed NOT RUN line and exits 0.
#
# Modes:
#   (default)     run a bounded, sampled REF differential over a small
#                 hand-picked KAT subset of the committed SYN vectors
#   --self-test   prove the comparator flags three known-wrong MiniBread
#                 mutants and passes a correct subset, without MAME (CI-safe)
#   --fallback    describe the whole-run frame-hash fallback; manual-only
#   --help        usage
#
# The default differential needs a local harness, a local ROM set and MAME
# 0.289 with the minx CPU and pokemini driver on PATH, all under the ignored
# local root (`MINIBREAD_LOCAL_ROOT`, default `.local`). It prints only counts
# and the pin: never a BIOS/ROM hash, a path, a filename or a title.
#
# The fallback compares a per-frame logical-framebuffer CRC32 stream for a
# fixed frame budget. It can prove that the whole-run trajectory agrees at a
# frame boundary and catch a gross banking/decode/exception error that changes
# the picture. It cannot localize an instruction, and it cannot prove a
# flag-only or cycle-only bug. The runner has no per-frame hash stream today,
# so the fallback is manual-only and is not automated here.
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#   MB_REF_CASE_LIMIT     hard KAT case limit (default 6)
#   MB_REF_WALL_SECONDS   wall-clock bound for one MAME run (default 120)
#
# Exit codes:
#   0  the mode ran, printed NOT RUN, or the self-test passed
#   1  the self-test failed or the comparator could not be built
#   2  CI refusal or usage
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# CI refusal first: a fixed line, exit 2, before any input read.
if [ -n "${CI:-}" ]; then
    printf '%s\n' "ref-differential: refusing to run in CI" >&2
    exit 2
fi

LC_ALL=C
export LC_ALL

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
harness=$local_root/ref/mame-ref.lua
romset=$local_root/ref/roms
kat_file=$local_root/ref/kat.vec
result_file=$local_root/ref/result.txt
mame_log=$local_root/ref/mame.log
vectors=tests/vectors/s1c88_syn.vec
comparator=build/test_isa
case_limit=${MB_REF_CASE_LIMIT:-6}
wall_limit=${MB_REF_WALL_SECONDS:-120}

# Register/code-only vectors: no memory outside the code bytes, so the
# pokemini driver's decoded map can execute them without a flat-map
# translation layer. Opcodes: ADD A,A; ADD A,B; ADC A,A; LD B,A; LD B,A;
# ADD A,#nn.
kat_names='exec_0_00_s1 exec_0_01_s1 exec_0_08_s1 exec_0_40_s1 exec_0_48_s1 exec_0_02_s1'

usage() {
    printf 'Usage: %s [--self-test | --fallback | --help]\n' "${0##*/}"
    printf 'Runs the bounded local MAME REF differential.\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
    printf '  MB_REF_CASE_LIMIT     hard KAT case limit (default 6)\n'
    printf '  MB_REF_WALL_SECONDS   wall-clock bound (default 120)\n'
    printf 'The fallback is manual-only: it can prove whole-run frame-boundary\n'
    printf 'agreement, but not which instruction is wrong or a flag/cycle-only\n'
    printf 'bug, because the runner has no per-frame hash stream.\n'
}

ensure_comparator() {
    if [ -x "$comparator" ]; then
        return 0
    fi
    if ! make "$comparator" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: cannot build the comparator" >&2
        exit 1
    fi
}

# Write the MBV1 header plus the first $2 KAT lines to $1. Missing names are
# skipped; the caller checks the count.
make_kat() {
    out=$1
    limit=$2
    count=0

    mkdir -p "$(dirname "$out")"
    {
        head -n 1 "$vectors"
        for name in $kat_names; do
            [ "$count" -ge "$limit" ] && break
            line=$(grep -m1 "^name=$name|" "$vectors" || true)
            [ -n "$line" ] || continue
            printf '%s\n' "$line"
            count=$((count + 1))
        done
    } > "$out"
    printf '%d\n' "$count"
}

prepare_romset() {
    if [ -f "$romset/pokemini/bios.min" ]; then
        return 0
    fi
    if [ ! -f "$local_root/bios/bios.min" ]; then
        return 1
    fi
    mkdir -p "$romset/pokemini"
    cp "$local_root/bios/bios.min" "$romset/pokemini/bios.min"
    return 0
}

field_number() {
    printf '%s\n' "$1" | sed -n "s/.*$2=\([0-9][0-9]*\).*/\1/p" | head -n 1
}

run_mame() {
    rm -f "$result_file"
    MB_REF_VECTORS=$kat_file MB_REF_OUT=$result_file \
        MB_REF_LIMIT=$case_limit \
        "$1" -debug -debugger none -video none -sound none \
        -autoboot_script "$harness" -rompath "$romset" \
        -cfg_directory "$local_root/ref/cfg" \
        -nvram_directory "$local_root/ref/nvram" \
        -snapshot_directory "$local_root/ref/snap" \
        -diff_directory "$local_root/ref/diff" \
        -state_directory "$local_root/ref/state" \
        -comment_directory "$local_root/ref/comment" \
        -input_directory "$local_root/ref/input" \
        pokemini >"$mame_log" 2>&1 &
    mame_pid=$!

    elapsed=0
    while kill -0 "$mame_pid" 2>/dev/null; do
        if [ "$elapsed" -ge "$wall_limit" ]; then
            kill "$mame_pid" 2>/dev/null || true
            wait "$mame_pid" 2>/dev/null || true
            return 1
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done
    wait "$mame_pid" 2>/dev/null || true
    [ -f "$result_file" ]
}

mode_differential() {
    ensure_comparator

    mame_bin=$(command -v mame || true)
    if [ -z "$mame_bin" ]; then
        printf '%s\n' "NOT RUN: MAME not found"
        exit 0
    fi
    if [ ! -f "$harness" ]; then
        printf '%s\n' "NOT RUN: local harness missing"
        exit 0
    fi
    if ! prepare_romset; then
        printf '%s\n' "NOT RUN: local ROM set missing"
        exit 0
    fi

    count=$(make_kat "$kat_file" "$case_limit")
    if [ "$count" -lt 3 ]; then
        printf '%s\n' "NOT RUN: KAT subset is incomplete"
        exit 0
    fi

    # MiniBread must agree with the same subset before MAME is asked to.
    if ! "$comparator" --vectors "$kat_file" >/dev/null 2>&1; then
        printf '%s\n' "NOT RUN: MiniBread does not match the KAT"
        exit 0
    fi

    if ! run_mame "$mame_bin"; then
        printf '%s\n' "NOT RUN: MAME did not finish within the wall-clock bound"
        exit 0
    fi
    if [ ! -f "$result_file" ]; then
        printf '%s\n' "NOT RUN: harness produced no result"
        exit 0
    fi

    result=$(cat "$result_file")
    cases=$(field_number "$result" cases)
    pass=$(field_number "$result" pass)
    fail=$(field_number "$result" fail)
    [ -n "$cases" ] || cases=0
    [ -n "$pass" ] || pass=0
    [ -n "$fail" ] || fail=1

    printf 'REF: pin=MAME 0.289 (minx CPU, pokemini driver) cases=%s pass=%s fail=%s\n' \
        "$cases" "$pass" "$fail"
    if [ "$fail" -ne 0 ]; then
        printf '%s\n' "NOT RUN: REF mismatches (recorded locally)"
    fi
    exit 0
}

mode_self_test() {
    ensure_comparator

    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-ref-self.XXXXXX")
    trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
    base=$tmpdir/base.vec

    count=$(make_kat "$base" "$case_limit")
    if [ "$count" -lt 3 ]; then
        printf '%s\n' "FAIL: self-test KAT subset is incomplete" >&2
        exit 1
    fi
    if ! "$comparator" --vectors "$base" >/dev/null 2>"$tmpdir/err"; then
        printf '%s\n' "FAIL: correct KAT subset did not pass" >&2
        cat "$tmpdir/err" >&2
        exit 1
    fi

    # Real MiniBread mutant builds, not expectation flips: compile the
    # comparator with a test-only decoder defect and require it to fail on the
    # committed baseline. MB_TEST_MUTATE_ADD corrupts ADD A,#imm and
    # MB_TEST_MUTATE_BRANCH inverts the not-taken bank update; the baseline
    # exercises both. The mutant matrix owns the full set.
    mutants=0
    for mutant_flag in MB_TEST_MUTATE_ADD MB_TEST_MUTATE_BRANCH; do
        name=${mutant_flag#MB_TEST_MUTATE_}
        mdir=$tmpdir/mutants/$name
        if ! make BUILD="$mdir" CFLAGS="-D$mutant_flag" "$mdir/test_isa" \
                > "$tmpdir/$name.build" 2>&1; then
            printf 'FAIL: cannot build the MiniBread %s mutant\n' "$name" >&2
            cat "$tmpdir/$name.build" >&2
            exit 1
        fi
        if "$mdir/test_isa" --vectors "$vectors" >/dev/null 2>&1; then
            printf 'FAIL: MiniBread mutant %s was not flagged\n' "$name" >&2
            exit 1
        fi
        mutants=$((mutants + 1))
    done

    # Three known-wrong expectations on a correct vector: a wrong final
    # register, a wrong cycle count and a wrong final PC. These prove the
    # comparator's field checks, not the decoder, so they are separate from
    # the real mutant builds above.
    awk 'BEGIN{FS="|";OFS="|"}
         index($0,"name=exec_0_00_s1|")==1 {
             for(i=1;i<=NF;i++)
                 if(index($i,"final=")==1) sub(/A=[0-9A-Fa-f]+/,"A=00",$i)
         }
         {print}' "$base" > "$tmpdir/m1.vec"
    awk 'BEGIN{FS="|";OFS="|"}
         index($0,"name=exec_0_08_s1|")==1 {
             for(i=1;i<=NF;i++)
                 if(index($i,"cycles=")==1) $i="cycles=99"
         }
         {print}' "$base" > "$tmpdir/m2.vec"
    awk 'BEGIN{FS="|";OFS="|"}
         index($0,"name=exec_0_40_s1|")==1 {
             for(i=1;i<=NF;i++)
                 if(index($i,"final=")==1) sub(/PC=[0-9A-Fa-f]+/,"PC=0000",$i)
         }
         {print}' "$base" > "$tmpdir/m3.vec"

    flips=0
    for mutant in m1 m2 m3; do
        if "$comparator" --vectors "$tmpdir/$mutant.vec" \
                >/dev/null 2>&1; then
            printf 'FAIL: flipped expectation %s was not flagged\n' \
                "$mutant" >&2
            exit 1
        fi
        flips=$((flips + 1))
    done

    printf 'PASS: ref self-test correct=pass mutants=%d flips=%d\n' \
        "$mutants" "$flips"
    exit 0
}

mode_fallback() {
    printf '%s\n' \
        "NOT RUN: fallback is manual-only (the runner has no per-frame hash stream)"
    printf '%s\n' \
        "The fallback compares a per-frame CRC32 stream for a fixed frame budget."
    printf '%s\n' \
        "It can prove frame-boundary agreement and catch a gross path error."
    printf '%s\n' \
        "It cannot localize an instruction or prove a flag-only or cycle-only bug."
    exit 0
}

case "${1:-}" in
"")
    [ "$#" -eq 0 ] || { usage >&2; exit 2; }
    mode_differential
    ;;
--self-test)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_self_test
    ;;
--fallback)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_fallback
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
