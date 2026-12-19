#!/bin/sh
# Run every build/test_* binary and report one PASS or FAIL line per binary.
#
# The guarded form keeps `set -e` from aborting on the first nonzero binary,
# so one failure cannot hide the rest. Exit 1 if any binary failed.
set -eu
# Resolve the repository root without git so the suite runs from an unpacked
# release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

failed=0
ran=0

for bin in build/test_*; do
    [ -x "$bin" ] || continue
    # The dlopen harness is argument-driven: it needs the packaged artifact
    # and content paths. The libretro target's smoke, metadata, lifecycle and
    # scenario runs cover it, so the generic zero-argument sweep skips it.
    case "$bin" in
    build/test_libretro_host) continue ;;
    esac
    ran=$((ran + 1))
    if "$bin"; then
        printf '%s\n' "PASS: $bin"
    else
        printf '%s\n' "FAIL: $bin" >&2
        failed=1
    fi
done

if [ "$ran" -eq 0 ]; then
    printf '%s\n' "FAIL: no build/test_* binaries found; run make first" >&2
    exit 1
fi

if [ "$failed" -ne 0 ]; then
    exit 1
fi

printf '%s\n' "PASS: $ran test binaries"
