#!/bin/sh
# Sub-five-second fast gate.
#
# Builds and runs the fast unit subset plus one clean runner witness. It does
# not run the integration suite, the libretro artifact or the shell scenarios.
# The elapsed time covers the fast lane itself, not the build: `make
# check-fast` builds the dependencies first, and a standalone run builds them
# here before the clock starts.
set -eu
# Resolve the repository root without git so the gate also runs from a
# release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

make build/test_tracer build/test_bus build/test_loader build/test_report \
    build/minibread >/dev/null

start=$(date +%s)
./build/test_tracer
./build/test_bus
./build/test_loader
./build/test_report
./build/minibread --json > build/check-fast.json
end=$(date +%s)

elapsed=$((end - start))
printf 'check-fast: %ss\n' "$elapsed"
if [ "$elapsed" -ge 5 ]; then
    printf 'FAIL: check-fast took %ss, at or above the 5s budget\n' \
        "$elapsed" >&2
    exit 1
fi

printf '%s\n' "PASS: check-fast stayed under 5s"
