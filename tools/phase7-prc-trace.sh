#!/bin/sh
# Phase 7 PRC evidence gate: the CI-safe record check and the local trace modes.
#
# The DISP-04 provenance record is tracked and public; the real-game trace is
# local-only and counts-only. This tool never prints a BIOS or ROM hash, a
# path, a filename or a retail title: only counts and the opaque img-NN IDs
# leave it. The private root defaults to .local, the same root the Phase 4
# private-input tool uses.
#
# Modes:
#   (default)    local title trace: run the primary image for the declared
#                frame window and count distinct post-handoff frame hashes
#                (>= 8). Local-only and CI-refusing.
#   --boot       local boot trace: run the stock BIOS and assert a non-blank
#                frame in the pre-handoff window. Local-only and CI-refusing.
#   --libretro   shipped-core distinct frames. Local-only and CI-refusing.
#   --record-check  validate the provenance record and, when it exists, the
#                counts-only trace record: reject a private absolute path, a
#                private file extension, the firmware discriminator, an
#                unlabeled 64-hex hash, a title-like string and non-ASCII
#                bytes; accept a labeled core_sha256=<64 hex> line.
#   --self-test  CI-safe: prove the record-check in both directions with the
#                tracked clean record and one planted record per rejected
#                family. It is record-only and never reads private input.
#   --self-test-fixtures  CI-safe: prove the boot and title gates with the
#                authored fixtures and the static, header-only and blank
#                controls. Added after the authored fixtures exist.
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#   MINIBREAD_PROVENANCE  tracked provenance record (default
#                         docs/prc-provenance.md)
#   MINIBREAD_RECORD      counts-only trace record (default
#                         docs/phase7-prc-record.md)
#
# Exit codes:
#   0  pass or NOT RUN
#   2  CI refusal or usage
#   4  gate failure
#
# The private trace modes land in plan 07-06. Until then they print a fixed
# NOT RUN line; they refuse in CI before any input read.
set -eu

# Resolve the repository root without git so the tool also runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
provenance=${MINIBREAD_PROVENANCE:-docs/prc-provenance.md}
record=${MINIBREAD_RECORD:-docs/phase7-prc-record.md}
runner=build/minibread
libretro_host=build/test_libretro_host
phase4=tools/phase4-private-inputs.sh
bios_path=$local_root/bios/bios.min
carts_dir=$local_root/carts
map_file=$local_root/nomination-map.txt
evidence_dir=$local_root/evidence
primary_label=img-02
# 16 frames covers the direct-LCD clear, display init, display-on at frame 13,
# the frame-14 art decode, the frame-15 window where the research places the
# copy-enable write, and the $014A clear, and reaches the handoff at 427136
# cycles (frame 15.38). The window is not pre-copy: it includes the copy-enable
# frame, and the copy_enabled_writes count in the report measures a gate the
# BIOS may open and clear inside one frame, which the frame-tick sample alone
# cannot see.
boot_frames=16
bios_fixture=fixtures/bios_handoff.bin
boot_fixture=fixtures/prc_boot_scene.min
probe_fixture=fixtures/prc_probe.min
static_fixture=fixtures/play_scene.min
header_only_fixture=fixtures/cart_boot_clean.min
blank_fixture=fixtures/prc_blank.min
# Mirrors MB_BUS_CYCLES_PER_FRAME (profile.h). The handoff frame index is the
# handoff cycle count divided by this declared frame length.
frame_cycles=27778
# The declared title window: 120 frames with at least 8 distinct post-handoff
# hashes (DISP-04).
frame_bound=120

usage() {
    printf 'Usage: %s [--boot | --libretro | --record-check | --self-test | --self-test-fixtures | --help]\n' \
        "${0##*/}"
    printf 'Counts-only PRC evidence gate and provenance record check.\n'
    printf '  (no mode)   local title trace (distinct post-handoff hashes)\n'
    printf '  --boot      local boot-screen trace (pre-handoff window)\n'
    printf '  --record-check  validate the provenance and trace records\n'
    printf '  --self-test     CI-safe record-check self-test\n'
    printf '  --self-test-fixtures  CI-safe boot and title gate self-test\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
}

# CI refusal first: a fixed line, exit 2, before any input read. The
# --record-check and both self-test modes are exempt because they use only
# tracked files.
refuse_ci() {
    if [ -n "${CI:-}" ]; then
        printf '%s\n' "phase7-prc-trace: refusing to run in CI" >&2
        exit 2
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
        printf '%s\n' "record: FAIL (firmware discriminator)" >&2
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

# The one labeled core hash in a record, or empty. The value is public (the
# shipped artifact hash), never a private input hash.
record_core_hash() {
    sed -n 's/^core_sha256=\([0-9a-fA-F]\{64\}\)$/\1/p' "$1" | head -n 1
}

# Predicate: the record's labeled core hash matches the rebuilt artifact hash.
core_hash_matches() {
    recorded=$(record_core_hash "$1")
    if [ -n "$recorded" ] && [ "$recorded" = "$2" ]; then
        return 0
    fi
    return 1
}

mode_record_check() {
    ok=1
    if ! record_check "$provenance"; then
        ok=0
    fi
    # The counts-only trace record lands in plan 07-06; validate it when it
    # exists so a malformed record cannot pass silently.
    if [ -e "$record" ]; then
        if ! record_check "$record"; then
            ok=0
        fi
    fi
    if [ "$ok" -ne 1 ]; then
        exit 4
    fi
    exit 0
}

# A clean authored record must pass; one planted record per rejected family
# must fail. This is record-only and needs no fixture or private input.
mode_self_test() {
    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase7-record.XXXXXX")
    cleanup_self_test() {
        rm -rf "$tmpdir"
    }
    trap cleanup_self_test EXIT HUP INT TERM

    record_ok=0
    if record_check "$provenance" >/dev/null 2>&1; then record_ok=1; fi
    # The counts-only trace record joins the clean-pass set once it exists.
    counts_ok=0
    if [ -e "$record" ] && record_check "$record" >/dev/null 2>&1; then
        counts_ok=1
    fi

    hex64=$(printf '0123456789abcdef%.0s' 1 2 3 4)
    users_prefix=$(printf '/%s/' 'Users')
    fw_string=$(printf '\116\111\116\124\105\116\104\117')

    private_path=$tmpdir/private_path.txt
    printf 'owner home: %sexample/private\n' "$users_prefix" > "$private_path"
    private_ext=$tmpdir/private_ext.txt
    printf 'fixture: fixtures/example.min\n' > "$private_ext"
    discriminator=$tmpdir/discriminator.txt
    printf 'header: %s\n' "$fw_string" > "$discriminator"
    unlabeled=$tmpdir/unlabeled.txt
    printf 'hash: %s\n' "$hex64" > "$unlabeled"
    labeled=$tmpdir/labeled.txt
    printf 'core_sha256=%s\n' "$hex64" > "$labeled"
    title_like=$tmpdir/title.txt
    printf 'title: Example Game\n' > "$title_like"
    non_ascii=$tmpdir/non_ascii.txt
    printf 'caf\351\n' > "$non_ascii"

    private_rejected=0
    if ! record_check "$private_path" >/dev/null 2>&1; then
        private_rejected=1
    fi
    ext_rejected=0
    if ! record_check "$private_ext" >/dev/null 2>&1; then
        ext_rejected=1
    fi
    discriminator_rejected=0
    if ! record_check "$discriminator" >/dev/null 2>&1; then
        discriminator_rejected=1
    fi
    unlabeled_rejected=0
    if ! record_check "$unlabeled" >/dev/null 2>&1; then
        unlabeled_rejected=1
    fi
    labeled_accepted=0
    if record_check "$labeled" >/dev/null 2>&1; then
        labeled_accepted=1
    fi
    # The labeled core hash must match the rebuilt artifact and must reject a
    # mismatch or an unlabeled record. This proves the WR-01 comparison in the
    # CI-safe direction without building or reading private input.
    other64=$(printf 'fedcba9876543210%.0s' 1 2 3 4)
    hash_match=0
    if core_hash_matches "$labeled" "$hex64"; then
        hash_match=1
    fi
    hash_mismatch_rejected=0
    if ! core_hash_matches "$labeled" "$other64"; then
        hash_mismatch_rejected=1
    fi
    hash_unlabeled_rejected=0
    if ! core_hash_matches "$unlabeled" "$hex64"; then
        hash_unlabeled_rejected=1
    fi
    title_rejected=0
    if ! record_check "$title_like" >/dev/null 2>&1; then
        title_rejected=1
    fi
    non_ascii_rejected=0
    if ! record_check "$non_ascii" >/dev/null 2>&1; then
        non_ascii_rejected=1
    fi

    if [ "$record_ok" = "1" ] && [ "$counts_ok" = "1" ] &&
            [ "$private_rejected" = "1" ] &&
            [ "$ext_rejected" = "1" ] &&
            [ "$discriminator_rejected" = "1" ] &&
            [ "$unlabeled_rejected" = "1" ] &&
            [ "$labeled_accepted" = "1" ] &&
            [ "$hash_match" = "1" ] &&
            [ "$hash_mismatch_rejected" = "1" ] &&
            [ "$hash_unlabeled_rejected" = "1" ] &&
            [ "$title_rejected" = "1" ] &&
            [ "$non_ascii_rejected" = "1" ]; then
        printf '%s\n' "self-test: ok"
        exit 0
    fi
    printf 'self-test: FAIL (record=%s counts=%s private=%s ext=%s discriminator=%s unlabeled=%s labeled=%s hash=%s/%s/%s title=%s non_ascii=%s)\n' \
        "$record_ok" "$counts_ok" "$private_rejected" "$ext_rejected" \
        "$discriminator_rejected" "$unlabeled_rejected" "$labeled_accepted" \
        "$hash_match" "$hash_mismatch_rejected" "$hash_unlabeled_rejected" \
        "$title_rejected" "$non_ascii_rejected" >&2
    exit 4
}

# --- Boot and title gates (shared with the plan 07-06 local modes) ---------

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

handoff_log_lines() {
    printf '%s\n' "$1" |
        sed -n 's/^handoff_log_lines: \([0-9][0-9]*\)$/\1/p' | head -n 1
}

handoff_video_calls() {
    printf '%s\n' "$1" |
        sed -n 's/^handoff_video_calls: \([0-9][0-9]*\)$/\1/p' | head -n 1
}

# First quoted value for a top-level JSON key. sed only: this repository ships
# no JSON library and no jq.
field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

# First numeric value for a key.
number_field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \([0-9][0-9]*\).*/\1/p" |
        head -n 1
}

# The handoff object is read through its own line so no nested key can shadow
# it.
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

# Count distinct hashes on frames strictly after the handoff frame.
distinct_after() {
    hashes_file=$1
    after=$2

    sed -n 's/^frame \([0-9][0-9]*\) \([0-9a-f][0-9a-f]*\)$/\1 \2/p' \
        "$hashes_file" |
        while read -r index hash; do
            if [ "$index" -gt "$after" ]; then
                printf '%s\n' "$hash"
            fi
        done | sort -u | wc -l | tr -d ' '
}

# Count distinct hashes over every frame in the stream.
distinct_all() {
    hashes_file=$1

    sed -n 's/^frame [0-9][0-9]* \([0-9a-f][0-9a-f]*\)$/\1/p' "$hashes_file" |
        sort -u | wc -l | tr -d ' '
}

# Count the hashes in the stream that differ from one reference hash.
hashes_differ_from() {
    hashes_file=$1
    reference=$2

    sed -n 's/^frame [0-9][0-9]* \([0-9a-f][0-9a-f]*\)$/\1/p' "$hashes_file" |
        awk -v reference="$reference" '
            $1 != reference { found = 1 }
            END { print found + 0 }'
}

# The hash of one frame index (0-based line number), or empty.
hash_at() {
    hashes_file=$1
    index=$2

    sed -n "$((index + 1))s/^frame [0-9][0-9]* //p" "$hashes_file"
}

# Resolve an opaque img-NN label to its private filename. The mapping is read
# here and never printed; only the filename is passed to the runner, whose
# stderr is discarded.
resolve_image() {
    label=$1

    awk -F '\t' -v want="$label" '$1 == want { print $2; exit }' "$map_file"
}

# The 16-bucket OAM flag histogram from the one-line prc object.
oam_histogram() {
    printf '%s\n' "$1" |
        sed -n 's/.*"oam_flag_histogram": \[\([^]]*\)\].*/\1/p' |
        tr -d ' ' | head -n 1
}

# Refuse to run a local mode without the owner inputs. The fixed NOT RUN line
# is the Phase 6 contract; no private path or value is printed.
require_private_inputs() {
    mode_name=$1

    if ! sh "$phase4" --check >/dev/null 2>&1; then
        printf '%s: NOT RUN (private inputs absent or not stock)\n' "$mode_name"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi
}

# Authored-fixture title gate: a cart passes when it reaches the handoff, the
# last frame is non-blank and at least 8 distinct hashes occur after the
# handoff frame. The static, header-only and blank controls must fail. This
# drives the authored fixtures; it is not the real private-input gate. Prints
# one fixed line.
title_fixture_gate() {
    cart=$1
    layout=$2
    hashes=$3
    json=$4

    rm -f "$hashes"
    if "$runner" --bios "$bios_fixture" --cart "$cart" \
            --cart-layout "$layout" --frames "$frame_bound" \
            --frame-hashes "$hashes" --json > "$json" 2>/dev/null; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -ne 0 ]; then
        printf 'title_fixture: fail (runner_exit_%s)\n' "$rc"
        return 1
    fi
    body=$(cat "$json")
    status=$(field "$body" status)
    reached=$(handoff_bool "$body" reached)
    cycles=$(handoff_int "$body" cycles)
    lit=$(number_field "$body" lit_pixels)
    if [ "$status" != "pass" ]; then
        printf 'title_fixture: fail (status_%s)\n' "${status:-missing}"
        return 1
    fi
    if [ "$reached" != "true" ]; then
        printf '%s\n' "title_fixture: fail (no_handoff)"
        return 1
    fi
    [ -n "$cycles" ] || cycles=0
    handoff_frame=$((cycles / frame_cycles))
    distinct=$(distinct_after "$hashes" "$handoff_frame")
    if [ "$distinct" -lt 8 ]; then
        printf 'title_fixture: fail (distinct_%s)\n' "$distinct"
        return 1
    fi
    if [ -z "$lit" ] || [ "$lit" -eq 0 ]; then
        printf '%s\n' "title_fixture: fail (blank_frame)"
        return 1
    fi
    printf 'title_fixture: pass (distinct_%s)\n' "$distinct"
    return 0
}

# Authored-fixture boot gate: the boot-shaped fixture must render a non-blank
# frame with the same hash on both declared frames. This drives the authored
# fixture; it is not the real private-input gate. Prints one fixed line.
boot_fixture_gate() {
    cart=$1
    hashes=$2
    json=$3

    rm -f "$hashes"
    if "$runner" --bios "$bios_fixture" --cart "$cart" \
            --cart-layout trimmed --frames 2 --frame-hashes "$hashes" \
            --json > "$json" 2>/dev/null; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -ne 0 ]; then
        printf 'boot_fixture: fail (runner_exit_%s)\n' "$rc"
        return 1
    fi
    body=$(cat "$json")
    status=$(field "$body" status)
    lit=$(number_field "$body" lit_pixels)
    first=$(sed -n '1s/^frame [0-9][0-9]* //p' "$hashes")
    second=$(sed -n '2s/^frame [0-9][0-9]* //p' "$hashes")
    if [ "$status" != "pass" ]; then
        printf 'boot_fixture: fail (status_%s)\n' "${status:-missing}"
        return 1
    fi
    if [ -z "$lit" ] || [ "$lit" -eq 0 ]; then
        printf '%s\n' "boot_fixture: fail (blank_frame)"
        return 1
    fi
    if [ -z "$first" ] || [ "$first" != "$second" ]; then
        printf '%s\n' "boot_fixture: fail (unstable_frame)"
        return 1
    fi
    printf 'boot_fixture: pass (lit_%s)\n' "$lit"
    return 0
}

# --- Real gate decisions over parsed counts --------------------------------
# These are the decisions mode_boot and mode_title use. Factoring them out of
# the runner invocations lets --self-test-fixtures drive both directions with
# synthetic values, so a vacuous-pass regression is caught in CI.

# Predicate: the direct-LCD path was driven and the display was turned on.
lcd_ok_value() {
    if [ "${1:-0}" -eq 1 ] && [ "${2:-0}" -gt 0 ]; then
        return 0
    fi
    return 1
}

# Predicate: the PRC mode stage is evidenced by the last mode value and write
# count, or by the direct-LCD path.
mode_ok_value() {
    if { [ "${1:-0}" -eq 10 ] && [ "${2:-0}" -ge 2 ]; } ||
            [ "${3:-0}" -eq 1 ]; then
        return 0
    fi
    return 1
}

# Predicate: the map base was set, or the direct-LCD path was driven.
map_ok_value() {
    if [ "${1:-0}" -ne 0 ] || [ "${2:-0}" -eq 1 ]; then
        return 0
    fi
    return 1
}

# Predicate: the boot gate over already-derived values. status, lit, distinct,
# differs, mode_ok and map_ok are the reported values; lcd_oor is the
# direct-LCD out-of-range write count, which must be zero for a full panel
# store. The map_nonzero and copy-enabled counts are diagnostic only.
boot_ok() {
    if [ "${1:-missing}" = "pass" ] && [ "${2:-0}" -gt 0 ] &&
            [ "${3:-0}" -ge 2 ] && [ "${4:-0}" -eq 1 ] &&
            [ "${5:-0}" -eq 1 ] && [ "${6:-0}" -eq 1 ] &&
            [ "${7:-0}" -eq 0 ]; then
        return 0
    fi
    return 1
}

# Predicate: the title gate over already-sliced values. distinct counts only
# frames strictly after the handoff frame.
title_ok() {
    if [ "${1:-missing}" = "pass" ] && [ "${2:-false}" = "true" ] &&
            [ "${3:-none}" = "game" ] && [ "${4:-0}" -ge 8 ] &&
            [ "${5:-0}" -gt 0 ]; then
        return 0
    fi
    return 1
}

# Real boot decision. Derives lcd/mode/map evidence from the parsed counts,
# prints the fixed boot_gate line and returns 0 on pass. The last two
# arguments are diagnostic counts for the failure line.
boot_decision() {
    status=$1
    lit=$2
    distinct=$3
    differs=$4
    mode_last=$5
    mode_writes=$6
    map_base=$7
    display_on=$8
    data_writes=$9
    shift 9
    lcd_oor=${1:-0}
    map_nonzero=${2:-0}
    copy_writes=${3:-0}

    lcd=0
    if lcd_ok_value "$display_on" "$data_writes"; then
        lcd=1
    fi
    mode=0
    if mode_ok_value "$mode_last" "$mode_writes" "$lcd"; then
        mode=1
    fi
    map=0
    if map_ok_value "$map_base" "$lcd"; then
        map=1
    fi

    if boot_ok "$status" "$lit" "$distinct" "$differs" "$mode" "$map" \
            "$lcd_oor"; then
        printf 'boot_gate: pass (distinct_%s lit_%s)\n' "$distinct" "${lit:-0}"
        return 0
    fi
    printf 'boot_gate: fail (distinct_%s lit_%s differs_%s mode_%s map_%s map_nonzero_%s copy_writes_%s oor_%s)\n' \
        "$distinct" "${lit:-0}" "$differs" "$mode" "$map" \
        "$map_nonzero" "$copy_writes" "$lcd_oor"
    return 1
}

# Real title decision. Slices the hash stream at the handoff frame, prints the
# fixed title_gate line and returns 0 on pass.
title_decision() {
    status=$1
    reached=$2
    phase=$3
    lit=$4
    hashes=$5
    handoff_frame=$6

    distinct=$(distinct_after "$hashes" "$handoff_frame")
    if title_ok "$status" "$reached" "$phase" "$distinct" "$lit"; then
        printf 'title_gate: pass (distinct_%s lit_%s)\n' "$distinct" "${lit:-0}"
        return 0
    fi
    printf 'title_gate: fail (distinct_%s lit_%s)\n' "$distinct" "${lit:-0}"
    return 1
}

# CI-safe fixture and gate-decision self-test. The authored fixtures prove the
# passing and failing fixture directions. The synthetic streams and counts then
# drive the real mode_boot/mode_title decisions in both directions, including
# the lcd/mode/map evidence, the blank and differs directions, the handoff
# slice, phase=game and the out-of-range LCD count. No private input is read.
mode_self_test_fixtures() {
    build_runner

    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase7-fixtures.XXXXXX")
    cleanup_self_test() {
        rm -rf "$tmpdir"
    }
    trap cleanup_self_test EXIT HUP INT TERM

    boot_fixture_ok=0
    if boot_fixture_gate "$boot_fixture" "$tmpdir/boot.hashes" \
            "$tmpdir/boot.json"; then
        boot_fixture_ok=1
    fi
    probe_ok=0
    if title_fixture_gate "$probe_fixture" trimmed "$tmpdir/probe.hashes" \
            "$tmpdir/probe.json"; then
        probe_ok=1
    fi
    static_ok=0
    if title_fixture_gate "$static_fixture" trimmed "$tmpdir/static.hashes" \
            "$tmpdir/static.json"; then
        static_ok=1
    fi
    header_ok=0
    if title_fixture_gate "$header_only_fixture" full "$tmpdir/header.hashes" \
            "$tmpdir/header.json"; then
        header_ok=1
    fi
    blank_ok=0
    if title_fixture_gate "$blank_fixture" trimmed "$tmpdir/blank.hashes" \
            "$tmpdir/blank.json"; then
        blank_ok=1
    fi

    # A synthetic stream with 10 distinct hashes on frames 0-9. Sliced at
    # handoff frame 1, frames 2-9 supply the 8 distinct hashes; sliced at
    # handoff frame 9, no frame remains, which is the boot-window-only case.
    stream_pass=$tmpdir/title-pass.hashes
    : > "$stream_pass"
    i=0
    while [ "$i" -le 9 ]; do
        printf 'frame %s %08x\n' "$i" "$((i + 1))" >> "$stream_pass"
        i=$((i + 1))
    done
    stream_same=$tmpdir/title-same.hashes
    printf 'frame 0 aaaaaaaa\nframe 1 aaaaaaaa\n' > "$stream_same"

    decision_fail=0
    expect_pass() {
        name=$1
        shift
        if ! "$@" >/dev/null 2>&1; then
            printf 'self-test-fixtures: FAIL (%s did not pass)\n' "$name" >&2
            decision_fail=1
        fi
    }
    expect_fail() {
        name=$1
        shift
        if "$@" >/dev/null 2>&1; then
            printf 'self-test-fixtures: FAIL (%s did not fail)\n' "$name" >&2
            decision_fail=1
        fi
    }

    # Title decision: pass, boot-window-only slice, phase, blank, handoff and
    # status directions.
    expect_pass "title pass" title_decision pass true game 100 \
        "$stream_pass" 1
    expect_fail "title boot-window-only stream" title_decision pass true game \
        100 "$stream_pass" 9
    expect_fail "title phase bios" title_decision pass true bios 100 \
        "$stream_pass" 1
    expect_fail "title blank frame" title_decision pass true game 0 \
        "$stream_pass" 1
    expect_fail "title no handoff" title_decision pass false game 100 \
        "$stream_pass" 1
    expect_fail "title fault status" title_decision fault true game 100 \
        "$stream_pass" 1

    # Boot decision: pass, blank, distinct, differs, mode, map and LCD
    # out-of-range directions. The last two counts are diagnostics.
    expect_pass "boot pass" boot_decision pass 100 2 1 10 2 6192 1 768 0 0 1
    expect_fail "boot blank frame" boot_decision pass 0 2 1 10 2 6192 1 768 \
        0 0 1
    expect_fail "boot distinct" boot_decision pass 100 1 1 10 2 6192 1 768 \
        0 0 1
    expect_fail "boot differs" boot_decision pass 100 2 0 10 2 6192 1 768 \
        0 0 1
    expect_fail "boot mode evidence" boot_decision pass 100 2 1 2 1 0 0 0 \
        0 0 0
    expect_fail "boot map evidence" boot_decision pass 100 2 1 10 2 0 0 0 \
        0 0 0
    expect_fail "boot lcd out of range" boot_decision pass 100 2 1 10 2 \
        6192 1 768 1 0 1

    # The individual evidence predicates, both directions.
    expect_pass "lcd evidence" lcd_ok_value 1 768
    expect_fail "lcd display off" lcd_ok_value 0 768
    expect_fail "lcd no data" lcd_ok_value 1 0
    expect_pass "mode evidence" mode_ok_value 10 2 0
    expect_fail "mode one write" mode_ok_value 10 1 0
    expect_pass "mode via lcd" mode_ok_value 2 5 1
    expect_pass "map evidence" map_ok_value 6192 0
    expect_fail "map zero" map_ok_value 0 0
    expect_pass "map via lcd" map_ok_value 0 1

    # The stream helpers return values, not statuses: a same-hash stream does
    # not differ, a mixed stream does, and the handoff slice is strict.
    differs_pass=$(hashes_differ_from "$stream_pass" 00000000)
    differs_same=$(hashes_differ_from "$stream_same" aaaaaaaa)
    sliced_pass=$(distinct_after "$stream_pass" 1)
    sliced_boot=$(distinct_after "$stream_pass" 9)
    if [ "$differs_pass" -ne 1 ] || [ "$differs_same" -ne 0 ] ||
            [ "$sliced_pass" -ne 8 ] || [ "$sliced_boot" -ne 0 ]; then
        printf 'self-test-fixtures: FAIL (stream differs=%s/%s slice=%s/%s)\n' \
            "$differs_pass" "$differs_same" "$sliced_pass" "$sliced_boot" >&2
        decision_fail=1
    fi

    if [ "$boot_fixture_ok" = "1" ] && [ "$probe_ok" = "1" ] &&
            [ "$static_ok" = "0" ] && [ "$header_ok" = "0" ] &&
            [ "$blank_ok" = "0" ] && [ "$decision_fail" = "0" ]; then
        printf '%s\n' "self-test-fixtures: ok"
        exit 0
    fi
    printf 'self-test-fixtures: FAIL (boot=%s probe=%s static=%s header_only=%s blank=%s decision=%s)\n' \
        "$boot_fixture_ok" "$probe_ok" "$static_ok" "$header_ok" "$blank_ok" \
        "$decision_fail" >&2
    exit 4
}

# Local boot-window trace. The 14-frame stock-BIOS run covers the direct-LCD
# clear, the display-initialization sequence, display-on at frame 13 and the
# frame-14 art decode. It stops before the BIOS clears the PRC at $014A and
# RAM at $0161-$0169 (frame 15) and before the handoff (frame 16), so the
# pre-handoff window is frames 0-13. The window is never sliced by
# handoff.cycles: a run that stops before the handoff reports cycles = 0 and
# would otherwise leave only frame 0 in the window. The blank-frame hash is
# derived from the authored blank control, never hardcoded. Prints counts and
# fixed labels only.
mode_boot() {
    refuse_ci
    build_runner
    require_private_inputs boot

    file=$(resolve_image "$primary_label")
    if [ -z "$file" ]; then
        printf 'gate: FAIL (missing nomination for %s)\n' "$primary_label" >&2
        exit 4
    fi

    mkdir -p "$evidence_dir"
    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase7-boot.XXXXXX")
    cleanup_boot() {
        rm -rf "$tmpdir"
    }
    trap cleanup_boot EXIT HUP INT TERM

    # Derive the blank-frame hash from the authored blank control.
    blank_hashes=$tmpdir/blank.hashes
    if ! "$runner" --bios "$bios_fixture" --cart "$blank_fixture" \
            --cart-layout trimmed --frames 1 \
            --frame-hashes "$blank_hashes" --json >/dev/null 2>/dev/null; then
        printf '%s\n' "boot_gate: fail (blank_control)" >&2
        exit 4
    fi
    blank_hash=$(hash_at "$blank_hashes" 0)
    if [ -z "$blank_hash" ]; then
        printf '%s\n' "boot_gate: fail (blank_control)" >&2
        exit 4
    fi

    hashes=$evidence_dir/phase7-boot.hashes
    json=$evidence_dir/phase7-boot.json
    rm -f "$hashes"
    if "$runner" --bios "$bios_path" --cart "$carts_dir/$file" \
            --boot stock --cart-layout full --frames "$boot_frames" \
            --frame-hashes "$hashes" --json > "$json" 2>/dev/null; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -ne 0 ]; then
        printf 'boot_gate: fail (runner_exit_%s)\n' "$rc"
        exit 4
    fi

    body=$(cat "$json")
    status=$(field "$body" status)
    phase=$(field "$body" fault_phase)
    frames=$(number_field "$body" frames)
    reached=$(handoff_bool "$body" reached)
    cycles=$(handoff_int "$body" cycles)
    lit=$(number_field "$body" lit_pixels)
    mode_writes=$(number_field "$body" mode_writes)
    mode_last=$(number_field "$body" mode_last)
    rate_last=$(number_field "$body" rate_last)
    map_base=$(number_field "$body" map_base_last)
    sprite_base=$(number_field "$body" sprite_base_last)
    map_nonzero=$(number_field "$body" map_nonzero)
    copy_writes=$(number_field "$body" copy_enabled_writes)
    oam_bit6=$(number_field "$body" oam_bit6_set)
    histogram=$(oam_histogram "$body")
    lcd_cmd_writes=$(number_field "$body" command_writes)
    lcd_data_writes=$(number_field "$body" data_writes)
    lcd_unknown=$(number_field "$body" unknown_commands)
    lcd_oor=$(number_field "$body" out_of_range_writes)
    lcd_display_on=$(number_field "$body" display_on)
    [ -n "$cycles" ] || cycles=0

    distinct=$(distinct_all "$hashes")
    differs=$(hashes_differ_from "$hashes" "$blank_hash")

    printf 'boot: status=%s handoff_reached=%s handoff_cycles=%s frames=%s fault_phase=%s\n' \
        "${status:-missing}" "${reached:-false}" "$cycles" "${frames:-0}" \
        "${phase:-none}"
    printf 'boot: distinct_boot_window=%s last_lit_pixels=%s hashes_differ_from_blank=%s\n' \
        "$distinct" "${lit:-0}" "$differs"
    printf 'boot: prc mode_writes=%s mode_last=%s rate_last=%s map_base_last=%s sprite_base_last=%s map_nonzero=%s copy_enabled_writes=%s oam_bit6_set=%s\n' \
        "${mode_writes:-0}" "${mode_last:-0}" "${rate_last:-0}" \
        "${map_base:-0}" "${sprite_base:-0}" "${map_nonzero:-0}" \
        "${copy_writes:-0}" "${oam_bit6:-0}"
    printf 'boot: oam_flag_histogram=%s\n' \
        "${histogram:-0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0}"
    printf 'boot: lcd command_writes=%s data_writes=%s unknown_commands=%s out_of_range_writes=%s display_on=%s\n' \
        "${lcd_cmd_writes:-0}" "${lcd_data_writes:-0}" \
        "${lcd_unknown:-0}" "${lcd_oor:-0}" "${lcd_display_on:-0}"
    printf 'boot: handoff_fields_source=boot_run\n'

    # The real gate is a non-blank boot-screen check over either the direct-LCD
    # path or the PRC map+copy path, not a PRC-path proof: the authored
    # boot-shaped fixture and tests/test_prc_boot.c are the PRC proof. The
    # non-blank and distinct thresholds are not lowered, and a nonzero LCD
    # out-of-range count fails the full-panel-store claim.
    if boot_decision "$status" "${lit:-0}" "$distinct" "${differs:-0}" \
            "${mode_last:-0}" "${mode_writes:-0}" "${map_base:-0}" \
            "${lcd_display_on:-0}" "${lcd_data_writes:-0}" "${lcd_oor:-0}" \
            "${map_nonzero:-0}" "${copy_writes:-0}"; then
        exit 0
    fi
    exit 4
}

# Shipped-core handoff evidence. The local dlopen host loads the private stock
# BIOS and the primary cart through the core option and runs the declared
# handoff bound. The fixed handoff line is the pass condition; the video
# callback count is evidence that the shipped core delivered frames, never a
# substitute for the handoff line. The integrated frontend session is HOST-02
# in Phase 9, not a claim of this mode.
mode_libretro() {
    refuse_ci
    build_runner
    build_libretro
    require_private_inputs libretro

    artifact=$(core_artifact)
    if [ ! -f "$artifact" ]; then
        printf '%s\n' "libretro: NOT RUN (core artifact absent)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    file=$(resolve_image "$primary_label")
    if [ -z "$file" ]; then
        printf 'gate: FAIL (missing nomination for %s)\n' "$primary_label" >&2
        exit 4
    fi

    if out=$("$libretro_host" --handoff "$artifact" "$bios_path" \
            "$carts_dir/$file" 2>/dev/null); then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -ne 0 ]; then
        printf '%s\n' "libretro_gate: fail (host_exit)"
        exit 4
    fi

    lines=$(handoff_log_lines "$out")
    video=$(handoff_video_calls "$out")
    if [ "$lines" != "1" ]; then
        printf 'libretro_gate: fail (handoff_log_lines_%s)\n' "${lines:-0}"
        exit 4
    fi
    if [ -z "$video" ]; then
        printf '%s\n' "libretro_gate: fail (missing_video_calls)"
        exit 4
    fi

    core_hash=$(sha256_file "$artifact")
    # The record carries the one public artifact hash. Compare it with the
    # artifact just rebuilt at this tree so a core change cannot leave the
    # record's "artifact used for this run" claim stale.
    record_hash=$(record_core_hash "$record")
    if [ -n "$record_hash" ] && ! core_hash_matches "$record" "$core_hash"; then
        printf '%s\n' "libretro_gate: fail (core_hash_mismatch)"
        exit 4
    fi
    printf '%s: handoff_reached=1 handoff_log_lines=%s handoff_video_calls=%s\n' \
        "$primary_label" "$lines" "$video"
    printf 'core_sha256=%s\n' "$core_hash"
    if [ -n "$record_hash" ]; then
        printf '%s\n' "core_hash_check: match"
    else
        printf '%s\n' "core_hash_check: unlabeled"
    fi
    printf '%s\n' "evidence_class: LOCAL"
    printf '%s\n' "frontend_run: later_phase"
    exit 0
}

# Local title-window trace. Each image runs the stock BIOS for 120 declared
# frames with a per-frame hash stream under the private root. The handoff
# frame is handoff.cycles / 27778; the title window is every frame strictly
# after it, so the boot window can never satisfy the 8-distinct gate. Prints
# counts, fixed labels and opaque img-NN IDs only.
mode_title() {
    refuse_ci
    build_runner
    require_private_inputs title

    mkdir -p "$evidence_dir"

    primary_ok=0
    primary_distinct=0
    primary_lit=0
    for label in img-01 img-02 img-03; do
        file=$(resolve_image "$label")
        if [ -z "$file" ]; then
            printf 'gate: FAIL (missing nomination for %s)\n' "$label" >&2
            exit 4
        fi

        hashes=$evidence_dir/phase7-$label.hashes
        json=$evidence_dir/phase7-$label.json
        rm -f "$hashes"
        if "$runner" --bios "$bios_path" --cart "$carts_dir/$file" \
                --boot stock --cart-layout full --frames "$frame_bound" \
                --frame-hashes "$hashes" --json > "$json" 2>/dev/null; then
            rc=0
        else
            rc=$?
        fi
        if [ "$rc" -ne 0 ]; then
            printf 'gate: FAIL (%s runner_exit_%s)\n' "$label" "$rc" >&2
            exit 4
        fi

        body=$(cat "$json")
        status=$(field "$body" status)
        reason=$(field "$body" reason)
        phase=$(field "$body" fault_phase)
        frames=$(number_field "$body" frames)
        reached=$(handoff_bool "$body" reached)
        cycles=$(handoff_int "$body" cycles)
        lit=$(number_field "$body" lit_pixels)
        mode_writes=$(number_field "$body" mode_writes)
        mode_last=$(number_field "$body" mode_last)
        rate_last=$(number_field "$body" rate_last)
        map_base=$(number_field "$body" map_base_last)
        sprite_base=$(number_field "$body" sprite_base_last)
        oam_bit6=$(number_field "$body" oam_bit6_set)
        histogram=$(oam_histogram "$body")
        [ -n "$cycles" ] || cycles=0
        handoff_frame=$((cycles / frame_cycles))
        distinct=$(distinct_after "$hashes" "$handoff_frame")

        printf '%s: status=%s reason=%s handoff_reached=%s handoff_cycles=%s frames=%s fault_phase=%s distinct_post_handoff=%s last_lit_pixels=%s\n' \
            "$label" "${status:-missing}" "${reason:-none}" \
            "${reached:-false}" "$cycles" "${frames:-0}" "${phase:-none}" \
            "$distinct" "${lit:-0}"
        printf '%s: prc mode_writes=%s mode_last=%s rate_last=%s map_base_last=%s sprite_base_last=%s oam_bit6_set=%s\n' \
            "$label" "${mode_writes:-0}" "${mode_last:-0}" "${rate_last:-0}" \
            "${map_base:-0}" "${sprite_base:-0}" "${oam_bit6:-0}"
        printf '%s: oam_flag_histogram=%s\n' "$label" \
            "${histogram:-0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0}"

        if [ "$label" = "$primary_label" ]; then
            primary_distinct=$distinct
            primary_lit=${lit:-0}
            if title_ok "$status" "$reached" "$phase" "$distinct" \
                    "${lit:-0}"; then
                primary_ok=1
            fi
        fi
    done

    if [ "$primary_ok" = "1" ]; then
        printf 'title_gate: pass (distinct_%s lit_%s)\n' "$primary_distinct" \
            "$primary_lit"
    else
        printf 'title_gate: fail (distinct_%s lit_%s)\n' "$primary_distinct" \
            "$primary_lit"
    fi
    printf '%s\n' "evidence_class: LOCAL"
    if [ "$primary_ok" != "1" ]; then
        exit 4
    fi
    exit 0
}

case "${1:-}" in
"")
    mode_title
    ;;
--boot)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_boot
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
--self-test-fixtures)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_self_test_fixtures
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
