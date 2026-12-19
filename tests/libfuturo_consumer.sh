#!/bin/sh
# R6 installed libfuturo consumer gate.
#
# Proves NATIVE-01's consume path: configure, build and install the pinned
# libfuturo source to a local prefix, then build a separate consumer project
# against the installed CMake package (never hand-written include or library
# paths) and run the supported synthetic-v1 profile.
#
# The libfuturo source defaults to ../libfuturo, the sibling checkout used by
# this project. A missing source is recorded as NOT RUN, never PASS.
#
# POSIX sh with set -eu. Prints one PASS, FAIL or RECORD line per fact and
# exits 1 on any failure.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

LIBFUTURO_SRC=${LIBFUTURO_SRC:-../libfuturo}
LIBFUTURO_PIN=c28d1ba87f8ef0fe00366bbc86d412655a3f3d57
NESTURBATOR_PIN=2338608ab184f040620a30d17756f5e06a42d4e3

pass() {
    printf '%s\n' "PASS: $1"
}

fail() {
    printf '%s\n' "FAIL: $1" >&2
}

record() {
    printf '%s\n' "RECORD: $1"
}

if [ ! -d "$LIBFUTURO_SRC" ] || \
        ! git -C "$LIBFUTURO_SRC" rev-parse --git-dir >/dev/null 2>&1; then
    printf '%s\n' "SKIP: libfuturo source not available (NOT RUN)"
    exit 0
fi

actual_commit=$(git -C "$LIBFUTURO_SRC" rev-parse HEAD)
if [ "$actual_commit" != "$LIBFUTURO_PIN" ]; then
    fail "libfuturo commit $actual_commit does not match pinned $LIBFUTURO_PIN"
    exit 1
fi
record "libfuturo source commit $LIBFUTURO_PIN"

rm -rf build/libfuturo build/libfuturo-prefix build/consumer
mkdir -p build

if ! cmake -S "$LIBFUTURO_SRC" -B build/libfuturo \
        -DBUILD_TESTING=OFF \
        -DCMAKE_INSTALL_PREFIX="$PWD/build/libfuturo-prefix" \
        > build/libfuturo-configure.log 2>&1; then
    fail "libfuturo configure failed (see build/libfuturo-configure.log)"
    exit 1
fi
if ! cmake --build build/libfuturo --target libfuturo \
        > build/libfuturo-build.log 2>&1; then
    fail "libfuturo build failed (see build/libfuturo-build.log)"
    exit 1
fi
if ! cmake --install build/libfuturo \
        > build/libfuturo-install.log 2>&1; then
    fail "libfuturo install failed (see build/libfuturo-install.log)"
    exit 1
fi
pass "libfuturo configured, built and installed to build/libfuturo-prefix"

# The configure step fetches Nesturbator through FetchContent. Verify the
# checkout the build actually used, not only the pin written in CMake.
nesturbator_src=build/libfuturo/_deps/nesturbator-src
if [ ! -d "$nesturbator_src" ] || \
        ! git -C "$nesturbator_src" rev-parse --git-dir >/dev/null 2>&1; then
    fail "libfuturo configure left no Nesturbator checkout at $nesturbator_src"
    exit 1
fi
nesturbator_actual=$(git -C "$nesturbator_src" rev-parse HEAD)
if [ "$nesturbator_actual" != "$NESTURBATOR_PIN" ]; then
    fail "Nesturbator commit $nesturbator_actual does not match pinned $NESTURBATOR_PIN"
    exit 1
fi
record "configure fetched Nesturbator $NESTURBATOR_PIN (v0.1.12)"

# No libfuturo pkg-config file exists; the exported CMake target is the only
# libfuturo consumption path. The prefix may still carry a transitive
# dependency's .pc file (nesturbator.pc), which is not a libfuturo package.
libfuturo_pc=$(find build/libfuturo-prefix -name 'libfuturo*.pc' -print)
if [ -n "$libfuturo_pc" ]; then
    fail "installed libfuturo prefix unexpectedly contains a libfuturo pkg-config file"
    exit 1
fi
record "no libfuturo pkg-config file; libfuturo::libfuturo is the only consumption path"
transitive_pc=$(find build/libfuturo-prefix -name '*.pc' -print)
if [ -n "$transitive_pc" ]; then
    record "transitive pkg-config file present, not a libfuturo package: $transitive_pc"
fi

if ! cmake -S consumers/libfuturo -B build/consumer \
        -DCMAKE_PREFIX_PATH="$PWD/build/libfuturo-prefix" \
        > build/consumer-configure.log 2>&1; then
    fail "consumer configure failed (see build/consumer-configure.log)"
    exit 1
fi
if ! cmake --build build/consumer > build/consumer-build.log 2>&1; then
    fail "consumer build failed (see build/consumer-build.log)"
    exit 1
fi

if ! build/consumer/mb_libfuturo_consumer; then
    fail "installed synthetic-v1 consumer failed"
    exit 1
fi
pass "installed synthetic-v1 consumer"

if ! build/consumer/mb_libfuturo_gap; then
    fail "MiniBread-profile gap reproducer failed"
    exit 1
fi
pass "MiniBread-profile gap reproducer (LF_INVALID_ARGUMENT for minibread-preview-v1)"
record "MiniBread is not a libfuturo profile; the gap is recorded, not fixed upstream"

pass "libfuturo consumer gate"
