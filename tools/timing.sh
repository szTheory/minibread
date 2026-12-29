#!/bin/sh
# Local timing aid, not a gate.
#
# Times the build and each test stage and prints one elapsed-seconds line per
# stage. It measures the host run only; no wall-clock value reaches the core,
# the fixtures or the tests. Use it to compare CI queue and step time before
# optimizing recurring checks (AGENTS.md).
set -eu
# Resolve the repository root without git so the timing aid also runs from a
# release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

time_stage() {
    label=$1
    shift
    start=$(date +%s)
    "$@"
    end=$(date +%s)
    printf '%s: %ss\n' "$label" "$((end - start))"
}

time_stage build make
time_stage fast tools/check-fast.sh
time_stage unit make test-unit
time_stage integration make test-integration
time_stage planted-fault make planted-fault-check
