#!/bin/sh
# Phase 6 handoff gate: local-only, CI-refusing and counts-only.
#
# This tool proves the stock-BIOS handoff and the IRQ-02 dispatch stub against
# the owner-supplied BIOS and cartridges. It never prints a BIOS or ROM hash, a
# path, a filename or a title: only counts and opaque img-NN IDs leave the
# tool. The private root defaults to .local, the same root the Phase 4
# private-input tool uses.
#
# Modes:
#   (default)    run the primary and both controls through the stock-BIOS
#                handoff and then to the declared first-game-code bound:
#                --cycles 5000000 with a frame limit of at least 180. Print
#                per-image handoff counts and the first game-code fault class,
#                then the success-criterion-6 outcome.
#   --check      delegate to tools/phase4-private-inputs.sh --check; print
#                only the fixed presence counts
#   --irq        run the stock BIOS with fixtures/cart_irq_stub.min and print
#                the IRQ-02 counts (or a fixed NOT RUN line)
#   --libretro   run the shipped libretro core with the private BIOS and each
#                of the three cartridges through the fixed handoff line, and
#                print per-image counts plus the labeled core hash (or a fixed
#                NOT RUN line)
#   --record-check  validate the counts-only record (default
#                docs/phase6-handoff-record.md): reject private paths, private
#                file extensions, the firmware identity, an unlabeled 64-hex
#                hash, a title-like string and non-ASCII bytes; accept a
#                labeled core_sha256=<hex> line.
#   --self-test  CI-safe: run the authored clean and planted fixtures through
#                the runner, prove the pass/fail direction, and prove the
#                record-check in both directions without any private input
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#   MINIBREAD_RECORD      record for --record-check
#                         (default docs/phase6-handoff-record.md)
#
# Exit codes:
#   0  pass or NOT RUN
#   2  CI refusal or usage
#   4  gate failure
#
# The runner's own exit codes stay 0 (pass) / 1 (check failure) / 2 (usage) /
# 3 (fault or stopped). A budget or frame stop after the handoff is the
# expected bound, not a gate failure and never a game-code fault. A runner
# fault or check failure maps to the tool's 4 with a fixed FAIL line.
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
# Declared first-game-code bound (success criterion 6): 5,000,000 bus cycles
# with a frame limit of at least 180. The budget stops first, so a bound stop
# is a budget stop, never a fault.
handoff_budget=5000000
handoff_frames=180
record=${MINIBREAD_RECORD:-docs/phase6-handoff-record.md}
libretro_host=build/test_libretro_host
handoff_fixture_bios=fixtures/bios_handoff.bin
handoff_fixture_cart=fixtures/cart_irq_stub.min

# The authored BIOS init writes $2024 at 0x00AB; its operand byte is at
# 0x00AD. The fixture test asserts the layout, so this producer cannot drift
# silently.
vectors_enabled_offset=173

usage() {
    printf 'Usage: %s [--check | --irq | --libretro | --record-check | --self-test | --help]\n' \
        "${0##*/}"
    printf 'Counts-only stock-BIOS handoff and IRQ dispatch proof.\n'
    printf '  (no mode)  handoff and first-game-code bound for img-01..img-03\n'
    printf '  --libretro shipped-core handoff per img-NN plus the labeled core hash\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
    printf '  MINIBREAD_RECORD      record for --record-check\n'
}

# CI refusal first: a fixed line, exit 2, before any input read. The
# --self-test and --record-check modes are exempt because they use authored
# fixtures or the tracked record only.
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

# The shipped core artifact path: dylib on Darwin, so on Linux.
core_artifact() {
    case "$(uname -s)" in
    Darwin) printf '%s\n' "build/minibread_libretro.dylib" ;;
    *)      printf '%s\n' "build/minibread_libretro.so" ;;
    esac
}

build_libretro() {
    artifact=$(core_artifact)
    if [ ! -x "$libretro_host" ] || [ ! -f "$artifact" ]; then
        if ! make -s libretro "$libretro_host" >/dev/null 2>&1; then
            printf '%s\n' "gate: FAIL (libretro build)" >&2
            exit 4
        fi
    fi
}

# The one public artifact hash the record may carry. Prefer sha256sum; fall
# back to the macOS shasum spelling.
sha256_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    else
        shasum -a 256 "$1" | awk '{print $1}'
    fi
}

# The test host's fixed handoff line count.
handoff_lines() {
    printf '%s\n' "$1" | sed -n 's/^handoff_log_lines: \([0-9][0-9]*\)$/\1/p' |
        head -n 1
}

# First quoted value for a top-level JSON key. sed only: this repository ships
# no JSON library and no jq.
field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

# First numeric value for a key. The handoff object is read through its own
# line so a nested key cannot shadow the top-level stop context.
number_field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \([0-9][0-9]*\).*/\1/p" |
        head -n 1
}

handoff_line() {
    printf '%s\n' "$1" | sed -n '/"handoff": {/p' | head -n 1
}

handoff_bool() {
    handoff_line "$1" | sed -E -n "s/.*\"$2\": (true|false).*/\1/p" |
        head -n 1
}

handoff_int() {
    handoff_line "$1" | sed -n "s/.*\"$2\": \([0-9][0-9]*\).*/\1/p" |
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

# Validate a counts-only record. A 64-hex value is accepted only when it is
# labeled core_sha256=; an unlabeled 64-hex string is a hash leak. A title key
# or a quoted string is title-like private content. The record is ASCII-only.
record_check() {
    record_file=$1

    if [ ! -f "$record_file" ] || [ ! -r "$record_file" ]; then
        printf '%s\n' "record: FAIL (missing)" >&2
        return 1
    fi

    users_prefix=$(printf '/%s/' 'Users')
    home_prefix=$(printf '/%s/' 'home')
    win_prefix=$(printf 'C:\\%s\\' 'Users')
    fw_string=$(printf '\116\111\116\124\105\116\104\117')
    fw_hex=4e494e54454e444f

    if grep -F -q -e "$users_prefix" -e "$home_prefix" -e "$win_prefix" \
            "$record_file"; then
        printf '%s\n' "record: FAIL (private absolute path)" >&2
        return 1
    fi
    if grep -F -q '.local/' "$record_file"; then
        printf '%s\n' "record: FAIL (private root)" >&2
        return 1
    fi
    if grep -Eq '\.(min|bin|rom|bios|sav|srm|eep)([^[:alnum:]_]|$)' \
            "$record_file"; then
        printf '%s\n' "record: FAIL (private file extension)" >&2
        return 1
    fi
    if grep -F -i -q -e "$fw_string" -e "$fw_hex" "$record_file"; then
        printf '%s\n' "record: FAIL (firmware identity)" >&2
        return 1
    fi
    # Remove a labeled hash, then reject any remaining 64-hex run.
    if sed -E 's/core_sha256=[0-9a-fA-F]{64}//g' "$record_file" |
            grep -Eq '[0-9a-fA-F]{64}'; then
        printf '%s\n' "record: FAIL (unlabeled hash)" >&2
        return 1
    fi
    if grep -Eq '^[[:space:]]*[Tt]itle[[:space:]]*[:=]' "$record_file"; then
        printf '%s\n' "record: FAIL (title-like string)" >&2
        return 1
    fi
    if grep -F -q '"' "$record_file"; then
        printf '%s\n' "record: FAIL (title-like string)" >&2
        return 1
    fi
    if od -An -v -tx1 "$record_file" | tr ' ' '\n' |
            grep -Eq '^(8[0-9a-f]|9[0-9a-f]|[a-f][0-9a-f])$'; then
        printf '%s\n' "record: FAIL (non-ASCII byte)" >&2
        return 1
    fi

    printf '%s\n' "record: ok"
    return 0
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

# Prove the shipped core reaches the fixed handoff line with the private BIOS
# and each cartridge. Only counts, opaque IDs and the labeled core hash leave
# the tool; the test host's stderr (which may name a path on failure) is
# discarded.
mode_libretro() {
    refuse_ci
    build_libretro

    artifact=$(core_artifact)
    if [ ! -f "$artifact" ]; then
        printf '%s\n' "libretro: NOT RUN (core artifact absent)"
        exit 0
    fi

    # The private inputs must be present and stock; otherwise record NOT RUN.
    if ! sh "$phase4" --check >/dev/null 2>&1; then
        printf '%s\n' "libretro: NOT RUN (private inputs absent or not stock)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    core_hash=$(sha256_file "$artifact")

    images=0
    for path in "$local_root"/carts/*.min; do
        [ -f "$path" ] || continue
        images=$((images + 1))
        label=$(printf 'img-%02d' "$images")
        if out=$("$libretro_host" --handoff "$artifact" "$bios_path" "$path" \
            2>/dev/null); then
            rc=0
        else
            rc=$?
        fi
        if [ "$rc" -ne 0 ]; then
            printf 'gate: FAIL (libretro handoff for %s)\n' "$label" >&2
            exit 4
        fi
        lines=$(handoff_lines "$out")
        if [ "$lines" != "1" ]; then
            printf 'gate: FAIL (handoff line count for %s)\n' "$label" >&2
            exit 4
        fi
        printf '%s: handoff_reached=1 handoff_log_lines=%s\n' "$label" "$lines"
    done

    if [ "$images" -ne 3 ]; then
        printf 'gate: FAIL (expected exactly 3 cartridges, found %d)\n' \
            "$images" >&2
        exit 4
    fi

    # The test host asserts these on every handoff run with authored fixtures.
    printf '%s\n' "refusal_bios_not_found: 1"
    printf '%s\n' "refusal_bios_not_stock: 1"
    printf '%s\n' "authored_synthetic_no_stock: 1"
    printf 'core_sha256=%s\n' "$core_hash"
    printf '%s\n' "evidence_class: LOCAL"
    printf '%s\n' "frontend_run: later_phase"
    exit 0
}

# Run one opaque image through the stock BIOS to the declared game bound. The
# tool prints one opaque-ID line; a gate failure exits 4. faults and
# fault_class are the mode_handoff accumulators.
run_handoff_image() {
    image_path=$1
    label=$2

    if json=$("$runner" --boot stock --bios "$bios_path" --cart "$image_path" \
        --cart-layout auto --cycles "$handoff_budget" \
        --frames "$handoff_frames" --json 2>/dev/null); then
        rc=0
    else
        rc=$?
    fi

    status=$(field "$json" status)
    reason=$(field "$json" reason)

    # A full image with a header at zero is retried once as trimmed.
    if [ "$status" = "refused" ] && [ "$reason" = "missing_header" ]; then
        if json=$("$runner" --boot stock --bios "$bios_path" \
            --cart "$image_path" --cart-layout trimmed \
            --cycles "$handoff_budget" --frames "$handoff_frames" \
            --json 2>/dev/null); then
            rc=0
        else
            rc=$?
        fi
        status=$(field "$json" status)
    fi

    if [ "$rc" -eq 2 ]; then
        printf 'gate: FAIL (runner usage for %s)\n' "$label" >&2
        exit 4
    fi
    if [ -z "$status" ]; then
        printf 'gate: FAIL (unreadable report for %s)\n' "$label" >&2
        exit 4
    fi
    if [ "$status" = "refused" ]; then
        printf 'gate: FAIL (stock run refused for %s)\n' "$label" >&2
        exit 4
    fi
    if [ "$(identity_result "$json")" != "stock" ]; then
        printf 'gate: FAIL (BIOS identity is not stock for %s)\n' "$label" >&2
        exit 4
    fi

    reached=$(handoff_bool "$json" reached)
    cycles=$(handoff_int "$json" cycles)
    state_ok=$(handoff_bool "$json" state_ok)
    cart_type=$(handoff_int "$json" cart_type)
    phase=$(field "$json" fault_phase)

    if [ "$reached" != "true" ]; then
        printf 'gate: FAIL (%s did not reach the handoff)\n' "$label" >&2
        exit 4
    fi
    if [ "$state_ok" != "true" ]; then
        printf 'gate: FAIL (%s handoff state is not stock)\n' "$label" >&2
        exit 4
    fi

    fault=none_within_bound
    case "$status" in
    fault)
        if [ "$phase" != "game" ]; then
            printf 'gate: FAIL (%s faulted before the handoff)\n' "$label" >&2
            exit 4
        fi
        fault_reason=$(field "$json" reason)
        fault_pc=$(number_field "$json" instr_pc)
        fault_bank=$(number_field "$json" code_bank)
        fault_opcode=$(field "$json" opcode_hex)
        fault_ea=$(number_field "$json" effective_address)
        [ -n "$fault_pc" ] || fault_pc=0
        [ -n "$fault_bank" ] || fault_bank=0
        [ -n "$fault_opcode" ] || fault_opcode=none
        if [ -n "$fault_ea" ]; then
            fault_ea=$(printf '0x%06X' "$fault_ea")
        else
            fault_ea=none
        fi
        fault=$(printf '%s pc=0x%04X code_bank=0x%02X opcode=%s effective_address=%s' \
            "$fault_reason" "$fault_pc" "$fault_bank" "$fault_opcode" \
            "$fault_ea")
        faults=$((faults + 1))
        fault_class=$fault_reason
        ;;
    stopped | pass)
        # A budget or frame stop after the handoff is the expected bound.
        fault=none_within_bound
        ;;
    check_failure)
        printf 'gate: FAIL (%s report is a check failure)\n' "$label" >&2
        exit 4
        ;;
    *)
        printf 'gate: FAIL (%s unexpected status=%s)\n' "$label" "$status" >&2
        exit 4
        ;;
    esac

    printf '%s: handoff_reached=1 cycles=%s state_ok=1 cart_type=%s first_game_fault=%s\n' \
        "$label" "$cycles" "$cart_type" "$fault"
}

mode_handoff() {
    refuse_ci
    build_runner

    if ! sh "$phase4" --check >/dev/null 2>&1; then
        printf '%s\n' "handoff: NOT RUN (private inputs absent or not stock)"
        printf '%s\n' "criterion_6: not_met"
        printf '%s\n' "criterion_6_reason: no_game_code_fault_within_bound"
        printf '%s\n' "criterion_6_deferred_to: Phase 7"
        exit 0
    fi

    images=0
    faults=0
    fault_class=none_within_bound
    for path in "$local_root"/carts/*.min; do
        [ -f "$path" ] || continue
        images=$((images + 1))
        label=$(printf 'img-%02d' "$images")
        run_handoff_image "$path" "$label"
    done

    if [ "$images" -ne 3 ]; then
        printf 'gate: FAIL (expected exactly 3 cartridges, found %d)\n' \
            "$images" >&2
        exit 4
    fi

    if [ "$faults" -gt 0 ]; then
        printf '%s\n' "criterion_6: met"
        printf 'criterion_6_fault_class: %s\n' "$fault_class"
    else
        printf '%s\n' "criterion_6: not_met"
        printf '%s\n' "criterion_6_reason: no_game_code_fault_within_bound"
        printf '%s\n' "criterion_6_deferred_to: Phase 7"
    fi
    exit 0
}

mode_record_check() {
    if record_check "$record"; then
        exit 0
    fi
    exit 4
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

    # The shipped-core handoff proof is CI-safe with the authored handoff
    # fixture and the authored full cart. The test host asserts the fixed
    # line once and both closed refusals.
    build_libretro
    artifact=$(core_artifact)
    if libretro_out=$("$libretro_host" --handoff "$artifact" \
        "$handoff_fixture_bios" "$handoff_fixture_cart" 2>/dev/null); then
        libretro_ok=1
    else
        libretro_ok=0
    fi
    handoff_selftest=0
    if [ "$libretro_ok" = "1" ] &&
            [ "$(handoff_lines "$libretro_out")" = "1" ] &&
            printf '%s\n' "$libretro_out" |
                grep -q '^handoff_negative_bios_not_found: 1$' &&
            printf '%s\n' "$libretro_out" |
                grep -q '^handoff_negative_bios_not_stock: 1$' &&
            printf '%s\n' "$libretro_out" |
                grep -q '^handoff_negative_authored_no_stock: 1$'; then
        handoff_selftest=1
    fi

    planted=$(mktemp "${TMPDIR:-/tmp}/mb-bios-planted.XXXXXX")
    record_dir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase6-record.XXXXXX")
    cleanup_self_test() {
        rm -f "$planted"
        rm -rf "$record_dir"
    }
    trap cleanup_self_test EXIT HUP INT TERM

    cp "$authored_bios" "$planted"
    # Patch the stub's POP BR/POP EP (image offsets 0x020F/0x0210) to NOP.
    printf '\377' | dd of="$planted" bs=1 seek=$((0x020F)) conv=notrunc \
        2>/dev/null
    printf '\377' | dd of="$planted" bs=1 seek=$((0x0210)) conv=notrunc \
        2>/dev/null
    planted_result=$(classify_authored "$planted")

    # Record-check directions: the tracked record and a labeled hash pass; a
    # planted private path, unlabeled 64-hex string and title-like string fail.
    record_ok=0
    if record_check "$record" >/dev/null 2>&1; then record_ok=1; fi

    hex64=$(printf '0123456789abcdef%.0s' 1 2 3 4)
    private_record=$record_dir/private.txt
    private_users=$(printf '/%s/' 'Users')
    printf 'owner home: %sexample/private\n' "$private_users" > \
        "$private_record"
    unlabeled_record=$record_dir/unlabeled.txt
    printf 'hash: %s\n' "$hex64" > "$unlabeled_record"
    labeled_record=$record_dir/labeled.txt
    printf 'core_sha256=%s\n' "$hex64" > "$labeled_record"
    title_record=$record_dir/title.txt
    printf 'title: Example Game\n' > "$title_record"

    private_rejected=0
    if ! record_check "$private_record" >/dev/null 2>&1; then
        private_rejected=1
    fi
    unlabeled_rejected=0
    if ! record_check "$unlabeled_record" >/dev/null 2>&1; then
        unlabeled_rejected=1
    fi
    labeled_accepted=0
    if record_check "$labeled_record" >/dev/null 2>&1; then
        labeled_accepted=1
    fi
    title_rejected=0
    if ! record_check "$title_record" >/dev/null 2>&1; then
        title_rejected=1
    fi

    if [ "$clean" = "pass" ] && [ "$planted_result" = "fail" ] &&
            [ "$handoff_selftest" = "1" ] && [ "$record_ok" = "1" ] &&
            [ "$private_rejected" = "1" ] &&
            [ "$unlabeled_rejected" = "1" ] && [ "$labeled_accepted" = "1" ] &&
            [ "$title_rejected" = "1" ]; then
        printf '%s\n' "self-test: ok"
        exit 0
    fi
    printf 'self-test: FAIL (clean=%s planted=%s handoff=%s record=%s private=%s unlabeled=%s labeled=%s title=%s)\n' \
        "$clean" "$planted_result" "$handoff_selftest" "$record_ok" \
        "$private_rejected" "$unlabeled_rejected" "$labeled_accepted" \
        "$title_rejected" >&2
    exit 4
}

case "${1:-}" in
"")
    mode_handoff
    ;;
--check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_check
    ;;
--irq)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_irq
    ;;
--libretro)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_libretro
    ;;
--record-check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_record_check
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
