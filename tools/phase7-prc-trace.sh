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
    title_rejected=0
    if ! record_check "$title_like" >/dev/null 2>&1; then
        title_rejected=1
    fi
    non_ascii_rejected=0
    if ! record_check "$non_ascii" >/dev/null 2>&1; then
        non_ascii_rejected=1
    fi

    if [ "$record_ok" = "1" ] && [ "$private_rejected" = "1" ] &&
            [ "$ext_rejected" = "1" ] &&
            [ "$discriminator_rejected" = "1" ] &&
            [ "$unlabeled_rejected" = "1" ] &&
            [ "$labeled_accepted" = "1" ] && [ "$title_rejected" = "1" ] &&
            [ "$non_ascii_rejected" = "1" ]; then
        printf '%s\n' "self-test: ok"
        exit 0
    fi
    printf 'self-test: FAIL (record=%s private=%s ext=%s discriminator=%s unlabeled=%s labeled=%s title=%s non_ascii=%s)\n' \
        "$record_ok" "$private_rejected" "$ext_rejected" \
        "$discriminator_rejected" "$unlabeled_rejected" "$labeled_accepted" \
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

# Title gate: a cart passes when it reaches the handoff, the last frame is
# non-blank and at least 8 distinct hashes occur after the handoff frame. The
# static, header-only and blank controls must fail. Prints one fixed line.
title_gate() {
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
        printf 'title_gate: fail (runner_exit_%s)\n' "$rc"
        return 1
    fi
    body=$(cat "$json")
    status=$(field "$body" status)
    reached=$(handoff_bool "$body" reached)
    cycles=$(handoff_int "$body" cycles)
    lit=$(number_field "$body" lit_pixels)
    if [ "$status" != "pass" ]; then
        printf 'title_gate: fail (status_%s)\n' "${status:-missing}"
        return 1
    fi
    if [ "$reached" != "true" ]; then
        printf '%s\n' "title_gate: fail (no_handoff)"
        return 1
    fi
    [ -n "$cycles" ] || cycles=0
    handoff_frame=$((cycles / frame_cycles))
    distinct=$(distinct_after "$hashes" "$handoff_frame")
    if [ "$distinct" -lt 8 ]; then
        printf 'title_gate: fail (distinct_%s)\n' "$distinct"
        return 1
    fi
    if [ -z "$lit" ] || [ "$lit" -eq 0 ]; then
        printf '%s\n' "title_gate: fail (blank_frame)"
        return 1
    fi
    printf 'title_gate: pass (distinct_%s)\n' "$distinct"
    return 0
}

# Boot gate: the authored boot-shaped fixture must render a non-blank frame
# with the same hash on both declared frames. Prints one fixed line.
boot_gate() {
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
        printf 'boot_gate: fail (runner_exit_%s)\n' "$rc"
        return 1
    fi
    body=$(cat "$json")
    status=$(field "$body" status)
    lit=$(number_field "$body" lit_pixels)
    first=$(sed -n '1s/^frame [0-9][0-9]* //p' "$hashes")
    second=$(sed -n '2s/^frame [0-9][0-9]* //p' "$hashes")
    if [ "$status" != "pass" ]; then
        printf 'boot_gate: fail (status_%s)\n' "${status:-missing}"
        return 1
    fi
    if [ -z "$lit" ] || [ "$lit" -eq 0 ]; then
        printf '%s\n' "boot_gate: fail (blank_frame)"
        return 1
    fi
    if [ -z "$first" ] || [ "$first" != "$second" ]; then
        printf '%s\n' "boot_gate: fail (unstable_frame)"
        return 1
    fi
    printf 'boot_gate: pass (lit_%s)\n' "$lit"
    return 0
}

# CI-safe fixture-gate self-test: the boot-shaped and probe fixtures pass; the
# static, header-only and blank controls fail. No private input is read.
mode_self_test_fixtures() {
    build_runner

    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase7-fixtures.XXXXXX")
    cleanup_self_test() {
        rm -rf "$tmpdir"
    }
    trap cleanup_self_test EXIT HUP INT TERM

    boot_ok=0
    if boot_gate "$boot_fixture" "$tmpdir/boot.hashes" "$tmpdir/boot.json"; then
        boot_ok=1
    fi
    probe_ok=0
    if title_gate "$probe_fixture" trimmed "$tmpdir/probe.hashes" \
            "$tmpdir/probe.json"; then
        probe_ok=1
    fi
    static_ok=0
    if title_gate "$static_fixture" trimmed "$tmpdir/static.hashes" \
            "$tmpdir/static.json"; then
        static_ok=1
    fi
    header_ok=0
    if title_gate "$header_only_fixture" full "$tmpdir/header.hashes" \
            "$tmpdir/header.json"; then
        header_ok=1
    fi
    blank_ok=0
    if title_gate "$blank_fixture" trimmed "$tmpdir/blank.hashes" \
            "$tmpdir/blank.json"; then
        blank_ok=1
    fi

    if [ "$boot_ok" = "1" ] && [ "$probe_ok" = "1" ] &&
            [ "$static_ok" = "0" ] && [ "$header_ok" = "0" ] &&
            [ "$blank_ok" = "0" ]; then
        printf '%s\n' "self-test-fixtures: ok"
        exit 0
    fi
    printf 'self-test-fixtures: FAIL (boot=%s probe=%s static=%s header_only=%s blank=%s)\n' \
        "$boot_ok" "$probe_ok" "$static_ok" "$header_ok" "$blank_ok" >&2
    exit 4
}

# The private trace modes land in plan 07-06. They refuse in CI before any
# input read and print a fixed NOT RUN line otherwise.
mode_boot() {
    refuse_ci
    printf '%s\n' "boot: NOT RUN (private inputs land in plan 07-06)"
    printf '%s\n' "evidence_class: LOCAL"
    exit 0
}

mode_libretro() {
    refuse_ci
    printf '%s\n' "libretro: NOT RUN (private inputs land in plan 07-06)"
    printf '%s\n' "evidence_class: LOCAL"
    exit 0
}

mode_title() {
    refuse_ci
    printf '%s\n' "title: NOT RUN (private inputs land in plan 07-06)"
    printf '%s\n' "evidence_class: LOCAL"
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
