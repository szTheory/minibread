#!/bin/sh
# CI-safe Phase 8 audio/input/saves evidence wrapper.
#
# Runs the trace tool's authored-fixture self-test and the counts-only record
# check. Both modes use tracked files only, so this wrapper never reads the
# owner's private inputs and never needs a network or audio device.
set -eu

# Resolve the repository root without git so the wrapper runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

sh tools/phase8-av-trace.sh --self-test
sh tools/phase8-av-trace.sh --record-check
printf '%s\n' "PASS: phase8 audio/input/saves evidence self-test and record-check"
