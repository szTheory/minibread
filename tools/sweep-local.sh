#!/bin/sh
# Local-only cartridge sweep.
#
# Scans the owner's private corpus one image at a time with the fast-boot
# diagnostic and reports opaque IDs, outcome counts and per-image first
# faults. It refuses to run when CI is set and never prints a hash, path,
# filename or title. The ID-to-filename mapping is written only under the
# configured local root, never tracked.
#
# This tool is local-only: it is never part of CI, `make check`,
# `make check-fast` or `tools/check.sh`. Fast boot is a labelled diagnostic,
# never acceptance evidence.
#
# Exit codes:
#   0  the sweep ran (including an empty corpus)
#   2  CI refusal, unknown argument or a missing mapping directory
set -eu

# Resolve the repository root without git so the tool also runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# CI refusal first: a fixed line, exit 2, before any directory read.
if [ -n "${CI:-}" ]; then
    printf '%s\n' "sweep-local: refusing to run in CI" >&2
    exit 2
fi

# Sorted bytewise order, independent of the host locale.
LC_ALL=C
export LC_ALL

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
corpus=${MINIBREAD_SWEEP_DIR:-$local_root/carts}
map_file=${MINIBREAD_SWEEP_MAP:-$local_root/sweep-map.txt}
# The per-image JSON documents live beside the mapping file. This keeps a
# fixture map under build/sweep-fixture/ writing build/sweep-fixture/img-NN.json
# without a hardcoded scratch directory.
json_dir=${map_file%/*}
if [ "$json_dir" = "$map_file" ]; then
    json_dir=.
fi

usage() {
    printf 'Usage: %s [--help]\n' "${0##*/}"
    printf 'Scans the local cartridge corpus with the fast-boot diagnostic.\n'
    printf '  MINIBREAD_SWEEP_DIR  corpus root (default %s/carts)\n' \
        "$local_root"
    printf '  MINIBREAD_SWEEP_MAP  mapping file (default %s/sweep-map.txt)\n' \
        "$local_root"
}

case "${1:-}" in
"")
    ;;
--help | -h)
    if [ "$#" -ne 1 ]; then
        printf '%s\n' "sweep-local: --help takes no arguments" >&2
        exit 2
    fi
    usage
    exit 0
    ;;
*)
    printf '%s\n' "sweep-local: unknown argument" >&2
    exit 2
    ;;
esac

# An empty or missing corpus is a successful zero-image run. Never create the
# corpus root or the private local root.
have_images=0
for path in "$corpus"/*.min; do
    if [ -f "$path" ]; then
        have_images=1
        break
    fi
done
if [ "$have_images" -eq 0 ]; then
    printf '%s\n' "images: 0"
    printf '%s\n' "loads: 0"
    exit 0
fi

# The mapping directory is the only place this tool writes. It must already
# exist: the owner owns the private root, so the sweep never creates it.
if [ ! -d "$json_dir" ]; then
    printf '%s\n' "sweep-local: the mapping directory does not exist" >&2
    exit 2
fi

: > "$map_file"

images=0
loads=0
faults=0
refused_too_small=0
refused_missing_header=0
refused_missing_nintendo=0
refused_bad_size=0
refused_ambiguous_layout=0
refused_unreadable=0
refused_unknown=0

for path in "$corpus"/*.min; do
    [ -f "$path" ] || continue
    images=$((images + 1))
    label=$(printf 'img-%02d' "$images")
    name=${path##*/}
    printf '%s\t%s\n' "$label" "$name" >> "$map_file"
    json="$json_dir/$label.json"

    # Fast boot is the diagnostic exception: it may load a full cartridge
    # without a BIOS. The trailing `|| :` keeps set -e from aborting on the
    # expected non-zero exits; classification reads the JSON document first,
    # never the exit code.
    build/minibread --boot fast --cart-layout auto --cart "$path" \
        --json > "$json" 2>/dev/null || :

    status=""
    reason=""
    if [ -s "$json" ]; then
        status=$(sed -n 's/.*"status": "\([^"]*\)".*/\1/p' "$json" |
            head -n 1)
        reason=$(sed -n 's/.*"reason": "\([^"]*\)".*/\1/p' "$json" |
            head -n 1)
    fi

    # A missing or unparseable document still produces an opaque line.
    if [ -z "$status" ]; then
        printf '%s: refused(unreadable)\n' "$label"
        refused_unreadable=$((refused_unreadable + 1))
        continue
    fi

    # A refused document is authoritative even when the exit code is 2; this
    # includes the pre-validation too_small path.
    if [ "$status" = "refused" ]; then
        [ -n "$reason" ] || reason=unknown
        printf '%s: refused(%s)\n' "$label" "$reason"
        case "$reason" in
        too_small) refused_too_small=$((refused_too_small + 1)) ;;
        missing_header) refused_missing_header=$((refused_missing_header + 1)) ;;
        missing_nintendo)
            refused_missing_nintendo=$((refused_missing_nintendo + 1))
            ;;
        bad_size) refused_bad_size=$((refused_bad_size + 1)) ;;
        ambiguous_layout)
            refused_ambiguous_layout=$((refused_ambiguous_layout + 1))
            ;;
        unreadable) refused_unreadable=$((refused_unreadable + 1)) ;;
        *) refused_unknown=$((refused_unknown + 1)) ;;
        esac
        continue
    fi

    # Exit 0 (pass), exit 3 (first fault) and a stopped budget/frame stop all
    # mean the image loaded. A stopped+cycle_budget_exhausted image reached the
    # device wait, so it is a load and prints its reason in the first_fault
    # line; only a real fault increments the fault count.
    loads=$((loads + 1))
    pc=$(sed -n 's/.*"instr_pc": \([0-9][0-9]*\).*/\1/p' "$json" |
        head -n 1)
    cycles=$(sed -n 's/.*"cycles": \([0-9][0-9]*\).*/\1/p' "$json" |
        head -n 1)
    [ -n "$reason" ] || reason=unknown
    [ -n "$pc" ] || pc=0
    [ -n "$cycles" ] || cycles=0
    printf '%s: loads first_fault=%s pc=%s cycles=%s\n' \
        "$label" "$reason" "$pc" "$cycles"
    if [ "$status" = "fault" ]; then
        faults=$((faults + 1))
    fi
done

printf 'images: %d\n' "$images"
printf 'loads: %d\n' "$loads"
[ "$refused_too_small" -eq 0 ] ||
    printf 'refused(too_small): %d\n' "$refused_too_small"
[ "$refused_missing_header" -eq 0 ] ||
    printf 'refused(missing_header): %d\n' "$refused_missing_header"
[ "$refused_missing_nintendo" -eq 0 ] ||
    printf 'refused(missing_nintendo): %d\n' "$refused_missing_nintendo"
[ "$refused_bad_size" -eq 0 ] ||
    printf 'refused(bad_size): %d\n' "$refused_bad_size"
[ "$refused_ambiguous_layout" -eq 0 ] ||
    printf 'refused(ambiguous_layout): %d\n' "$refused_ambiguous_layout"
[ "$refused_unreadable" -eq 0 ] ||
    printf 'refused(unreadable): %d\n' "$refused_unreadable"
[ "$refused_unknown" -eq 0 ] ||
    printf 'refused(unknown): %d\n' "$refused_unknown"
printf 'faults: %d\n' "$faults"
