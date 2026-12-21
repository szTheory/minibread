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
