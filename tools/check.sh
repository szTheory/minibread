#!/bin/sh
set -eu
cd "$(git rev-parse --show-toplevel)"
tools/check-public-tree.sh --index
tools/check-public-tree.sh --history HEAD
tools/check-core-purity.sh src/bus.c src/cpu.c src/machine.c src/display.c src/input.c src/audio.c src/eeprom.c
sh tests/test_core_purity.sh
make check
make planted-fault-check
sh tests/play_scenario.sh
