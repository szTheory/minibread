#!/bin/sh
# Full local gate: the same checks run from a Git checkout and from an
# unpacked release tarball.
set -eu
# Resolve the repository root without git so the gate runs from a tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# Private-content gate first: a leaked private path, firmware signature or
# secret is the costliest failure. Its self-test plants each family under
# build/ and proves the failing direction. The gate prints a fixed SKIP line
# in a release tarball.
tools/check-private-content.sh
sh tests/test_private_content.sh

# ISA fact-table gate: regenerate the C mirror, derive the 768-cell counts and
# prove each planted malformed table is rejected. It is independent of the
# vector file and needs no private input.
sh tools/check-spec.sh

# SYN vector drift gate: regenerate the committed MBV1 baseline and its C
# mirror from the fact table and the independent reference model, compare both
# with the committed copies, verify the fact-table hash, and prove the
# comparator's failing direction. Without this, a fact-table edit could leave
# the baseline stale while every other gate still passes.
sh tools/check-vectors.sh

# SYN coverage gate: the committed vector baseline must cover every valid cell,
# reject zero execution and reject planted missing/extra/empty files.
sh tests/test_syn_coverage.sh

# Public-tree checks only make sense in a Git checkout. A release tarball has
# no .git, so record the skip explicitly instead of failing the build.
if git rev-parse --git-dir >/dev/null 2>&1; then
    tools/check-public-tree.sh --index
    tools/check-public-tree.sh --history HEAD
else
    printf '%s\n' "SKIP: public-tree checks need a Git checkout (NOT RUN)"
fi

# Fixture-manifest gate: one row per tracked fixture with a matching SHA-256
# and an allowlisted license. It needs the tracked fixture inventory, so it is
# guarded the same way as the public-tree checks.
if git rev-parse --git-dir >/dev/null 2>&1; then
    tools/check-fixtures.sh
    sh tests/test_fixtures.sh
else
    printf '%s\n' "SKIP: fixture-manifest checks need a Git checkout (NOT RUN)"
fi

# License and vendored-header provenance: a missing item fails, never skips.
if [ ! -f LICENSE ]; then
    printf '%s\n' "FAIL: LICENSE is missing" >&2
    exit 1
fi
if ! grep -q 'Permission is hereby granted' LICENSE; then
    printf '%s\n' "FAIL: LICENSE lacks the MIT permission grant" >&2
    exit 1
fi
if ! grep -q 'MIT' README.md; then
    printf '%s\n' "FAIL: README.md does not name the MIT license" >&2
    exit 1
fi
if ! grep -q '0dba3604873f41c37cd166dfb700a335743cc343' PROVENANCE.md; then
    printf '%s\n' "FAIL: PROVENANCE.md lacks the vendored libretro.h commit" >&2
    exit 1
fi
if ! grep -q 'c514c89581056191046860cba32d5a2ec61d694c7d054f08041cf0720a3c55f9' PROVENANCE.md; then
    printf '%s\n' "FAIL: PROVENANCE.md lacks the vendored libretro.h SHA-256" >&2
    exit 1
fi

# src/bios_io.c is the adapter's only host-I/O module: it is linked only into
# the libretro artifact and is deliberately absent from this scan list, just
# as src/save.c owns the runner's host I/O. src/cart.c and src/boot.c are pure
# and stay in the scanned set.
tools/check-core-purity.sh src/bus.c src/boot.c src/cart.c src/cpu.c \
    src/machine.c src/display.c src/prc.c src/lcd.c src/input.c src/audio.c \
    src/eeprom.c src/rtc.c src/timer256.c src/ptm.c src/irq.c src/libretro.c
sh tests/test_core_purity.sh

# Phase 6 handoff self-test: CI-safe. It proves the authored clean and planted
# IRQ directions, the shipped-core handoff line with authored fixtures, and the
# record-check both directions, including rejection of an unlabeled hash and a
# title-like string. The private stock modes refuse in CI and stay out.
sh tools/phase6-handoff.sh --self-test

# Phase 7 PRC evidence gate: CI-safe. It validates the tracked DISP-04
# provenance record and the counts-only trace record, and proves the
# record-check in both directions, including rejection of a planted private
# path, private extension, firmware discriminator, unlabeled hash, title-like
# string and non-ASCII byte. The local trace modes refuse in CI and stay out.
sh tools/phase7-prc-trace.sh --record-check
sh tools/phase7-prc-trace.sh --self-test
sh tools/phase7-prc-trace.sh --self-test-fixtures

# Phase 8 audio/input/saves evidence gate: CI-safe. It runs the authored
# audio, input, EEPROM and RTC scenes, asserts the expected audible,
# poll/event, 36-poll and RTC counts, and proves the counts-only record check
# in both directions. The local 4,320-frame trace refuses in CI and stays out.
sh tools/phase8-av-trace.sh --self-test
sh tools/phase8-av-trace.sh --record-check

# CPU conformance gates: the coverage manifest and the mutant matrix fail
# early with a clear line, before the slower full check. cpu-smoke is the fast
# lane; cpu-mutant-check is the full planted-variant matrix.
make cpu-smoke
make cpu-mutant-check

# Audio/video lane: the PTM timebase, the 22,050 Hz sampler and window
# evidence, the report schema, and the authored scene's independence.
make av-smoke

tools/check-fast.sh
make check
make planted-fault-check
sh tests/play_scenario.sh
sh tests/prc_scene.sh
sh tests/save_fresh_process.sh

# --- R0-R3 on the packaged artifact and the claims gate --------------------
make libretro test-libretro
if [ -f build/minibread_libretro.so ]; then
    ART=build/minibread_libretro.so
elif [ -f build/minibread_libretro.dylib ]; then
    ART=build/minibread_libretro.dylib
else
    printf '%s\n' "FAIL: no libretro artifact was built" >&2
    exit 1
fi

# R0/R1: exact export surface, host architecture, metadata and .info.
sh tests/libretro_artifact.sh "$ART"

# R2: init/load/run/unload/deinit and the lifecycle negatives.
build/test_libretro_host --lifecycle "$ART" fixtures/play_scene.min

# R2b: a session longer than the retired 3600-frame budget keeps advancing,
# so a button release still changes the rendered frame (CR-01 regression).
build/test_libretro_host --long-run "$ART" fixtures/play_scene.min

# R2c: the declared minibread_bios core option wins exclusively, a broken
# override fails closed, and a system-directory bios.min is discovered when
# the option is unset (D-21, fixture-proven).
build/test_libretro_host --bios-discovery "$ART" fixtures/cart_layout_full.min

# R3: the artifact's 12-frame PPM, WAV and raw EEPROM payload must match the
# headless runner byte for byte. The runner writes an MBSV container; its
# 14-byte header is stripped to compare the raw 8 KiB EEPROM payload.
rm -f build/ref.save build/ref.srm
build/minibread --cart fixtures/play_scene.min --input fixtures/play_input.txt \
    --frames 12 --save build/ref.save --audio-out build/ref.wav \
    --frame-out build/ref.ppm --json > build/ref.json
mkdir -p build/libretro
build/test_libretro_host --scenario "$ART" fixtures/play_scene.min \
    fixtures/play_input.txt build/libretro
dd if=build/ref.save of=build/ref.srm bs=1 skip=14 2>/dev/null
cmp build/ref.ppm build/libretro/frame.ppm
cmp build/ref.wav build/libretro/audio.wav
cmp build/ref.srm build/libretro/save.srm
printf '%s\n' "PASS: R3 scenario (PPM, WAV and EEPROM match the runner)"

# Installed-consumer contract: the staged headers and static archive agree,
# so every installed header's public symbols resolve at link time.
sh tests/install_link_probe.sh

# The published claims matrix must stay machine-checkable.
sh tools/check-claims.sh
