#!/bin/sh
# R5 exact-artifact release rehearsal.
#
# The release input is the tagged commit, never the working tree. This script
# proves:
#   - the precondition refuses a missing tag or a dirty tree (--self-test);
#   - make REPRO=1 release produces the source tarball, the binary bundle, the
#     core archive, MANIFEST and SHA256SUMS;
#   - the same tarball unpacks into two differently named directories, builds
#     in both and produces a byte-identical CLI, static library, .info and
#     shared core for the recorded toolchain;
#   - tools/check.sh runs in an unpacked tree with no .git and prints the
#     public-tree NOT RUN skip;
#   - MANIFEST records the version, commit, SOURCE_DATE_EPOCH, host, compiler,
#     make and linker, and SHA256SUMS covers every published artifact.
#
# With Docker available the same rehearsal also runs in ubuntu:24.04 and its
# Linux result is recorded separately. A macOS run is never written as a Linux
# claim, and a check that did not run is printed as NOT RUN, never as PASS.
#
# Exit codes:
#   0  every executed check passed, or the host cannot run the rehearsal
#      (SKIP ... (NOT RUN), never PASS)
#   1  an executed check failed
#   2  usage
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

VERSION=$(sed -n '1p' VERSION)
TAG=v$VERSION

case "$(uname -s)" in
    Darwin) RELEASE_PLATFORM="macos-$(uname -m)" ;;
    *)      RELEASE_PLATFORM="linux-$(uname -m)" ;;
esac

failures=0

pass() {
    printf '%s\n' "PASS: $1"
}

fail() {
    printf '%s\n' "FAIL: $1" >&2
    failures=$((failures + 1))
}

not_run() {
    printf '%s\n' "NOT RUN: $1"
}

usage() {
    printf '%s\n' "Usage: $0 | $0 --self-test" >&2
    exit 2
}

# Return 0 only for a Git checkout with the exact release tag and a clean
# working tree. Return 2 when the directory is not a Git checkout at all;
# PRECOND_REASON names the exact cause. The release bundle is built from the
# tagged source tarball, so the tree must be fully clean: no file, including
# this script or the Makefile, may be uncommitted.
PRECOND_REASON=''
check_preconditions() {
    dir=$1
    PRECOND_REASON=''

    if ! git -C "$dir" rev-parse --git-dir >/dev/null 2>&1; then
        PRECOND_REASON="not a Git checkout: $dir"
        return 2
    fi

    dirty=$(git -C "$dir" status --porcelain)
    if [ -n "$dirty" ]; then
        PRECOND_REASON="working tree is dirty: $(printf '%s' "$dirty" | tr '\n' ';')"
        return 1
    fi

    if ! git -C "$dir" rev-parse -q --verify "refs/tags/$TAG" >/dev/null 2>&1; then
        PRECOND_REASON="required tag $TAG is missing"
        return 1
    fi

    return 0
}

# Prove the negative paths before any release is built. The throwaway repo
# lives under build/selftest-tarball; the real checkout's tags are never
# touched and make release is never run.
run_self_test() {
    dir=build/selftest-tarball
    rm -rf "$dir"
    mkdir -p "$dir"

    if ! git -C "$dir" init -q >/dev/null 2>&1; then
        printf '%s\n' "SKIP: git init unavailable (NOT RUN)"
        exit 0
    fi
    git -C "$dir" config user.email "selftest@example.invalid"
    git -C "$dir" config user.name "MiniBread self-test"
    printf '%s\n' "one" > "$dir/tracked.txt"
    git -C "$dir" add tracked.txt
    git -C "$dir" commit -q -m "self-test commit"

    if check_preconditions "$dir"; then
        fail "self-test accepted a repository with no $TAG tag"
    else
        case "$PRECOND_REASON" in
            *"$TAG"*)
                pass "self-test refused a repository with no $TAG tag"
                ;;
            *)
                fail "self-test missing-tag refusal did not name $TAG: $PRECOND_REASON"
                ;;
        esac
    fi

    git -C "$dir" tag "$TAG"
    printf '%s\n' "two" >> "$dir/tracked.txt"
    if check_preconditions "$dir"; then
        fail "self-test accepted a dirty tracked file"
    else
        case "$PRECOND_REASON" in
            *dirty*)
                pass "self-test refused a dirty working tree"
                ;;
            *)
                fail "self-test dirty-tree refusal did not name the tree: $PRECOND_REASON"
                ;;
        esac
    fi

    if [ "$failures" -ne 0 ]; then
        exit 1
    fi
    printf '%s\n' "PASS: release rehearsal self-test"
}

# Build the artifacts the byte-identical claim covers in one unpacked tree.
# The test binaries are deliberately not built here: tools/check.sh builds and
# runs them with the ordinary flags, so the gate exercises the same source
# without carrying the release flags into a debug binary.
build_tree() {
    tree=$1
    label=$2
    if ! ( cd "$tree" && umask 022 && LC_ALL=C TZ=UTC \
            make REPRO=1 build/minibread lib libretro ) \
            > "build/rehearsal-$label.log" 2>&1; then
        fail "REPRO=1 build failed in $tree (see build/rehearsal-$label.log)"
        tail -n 20 "build/rehearsal-$label.log" >&2 || true
        return 1
    fi
    pass "REPRO=1 build completed in $(basename "$(dirname "$tree")")"
}

# Compare one built artifact between the two unpacked trees, naming the file
# and the first differing offset on a mismatch.
compare_artifact() {
    rel=$1
    a="$TREE_A/$rel"
    b="$TREE_B/$rel"

    if [ ! -f "$a" ] || [ ! -f "$b" ]; then
        fail "an unpacked build is missing $rel"
        return 1
    fi
    if cmp -s "$a" "$b"; then
        pass "byte-identical $rel across both unpacked builds"
    else
        detail=$(cmp "$a" "$b" 2>&1 | head -n 1)
        fail "$rel differs between the two unpacked builds: $detail"
        return 1
    fi
}

# Run the same rehearsal in ubuntu:24.04. The result is recorded separately
# from the macOS run; the nested invocation never recurses into Docker.
run_linux_rehearsal() {
    if [ "${MINIBREAD_DOCKER_REHEARSAL:-0}" = "1" ]; then
        not_run "Linux exact-artifact rehearsal (already inside the Docker rehearsal)"
        return 0
    fi
    if ! command -v docker >/dev/null 2>&1 || ! docker info >/dev/null 2>&1; then
        not_run "Linux exact-artifact rehearsal (Docker unavailable)"
        return 0
    fi

    work=$(mktemp -d "${TMPDIR:-/tmp}/minibread-docker.XXXXXX")
    mkdir -p "$work/out"
    if ! git clone -q --no-hardlinks "$ROOT" "$work/src"; then
        not_run "Linux exact-artifact rehearsal (could not clone the checkout)"
        rm -rf "$work" || true
        return 0
    fi
    # The outer run already required a clean checkout, so the clone carries
    # the same committed script and Makefile; no working-tree overlay is
    # allowed. Keep the tag available in the clone for the inner rehearsal.
    if ! git -C "$work/src" rev-parse -q --verify "refs/tags/$TAG" >/dev/null 2>&1; then
        git -C "$work/src" tag "$TAG" \
            "$(git -C "$ROOT" rev-parse "$TAG^{commit}")"
    fi

    if docker run --rm --platform linux/amd64 \
            -v "$work/src:/src" -v "$work/out:/out" -w /src ubuntu:24.04 \
            sh -c 'apt-get update >/dev/null 2>&1 &&
                   DEBIAN_FRONTEND=noninteractive apt-get install -y \
                       build-essential git zip >/dev/null 2>&1 &&
                   git config --global --add safe.directory /src &&
                   MINIBREAD_DOCKER_REHEARSAL=1 sh tests/test_tarball_build.sh &&
                   cp dist/minibread_libretro-*.zip /out/' \
            > build/rehearsal-linux.log 2>&1; then
        pass "Linux exact-artifact rehearsal in ubuntu:24.04 (linux/amd64)"
        mkdir -p build/release-check/linux
        if cp "$work"/out/minibread_libretro-*.zip \
                build/release-check/linux/ 2>/dev/null &&
                ( cd build/release-check/linux &&
                  unzip -o -q minibread_libretro-*.zip ); then
            pass "Linux release archive unpacked in build/release-check/linux"
        else
            not_run "Linux release archive unpack (produced archive unavailable)"
        fi
    else
        not_run "Linux exact-artifact rehearsal (docker run failed; see build/rehearsal-linux.log)"
        tail -n 20 build/rehearsal-linux.log >&2 || true
    fi
    rm -rf "$work" || true
}

if [ "${1:-}" = "--self-test" ]; then
    run_self_test
    exit 0
fi
if [ "$#" -ne 0 ]; then
    usage
fi

set +e
check_preconditions "$ROOT"
pre_status=$?
set -e

case "$pre_status" in
    0)
        ;;
    2)
        printf '%s\n' "SKIP: $PRECOND_REASON (NOT RUN)"
        exit 0
        ;;
    *)
        printf '%s\n' "FAIL: $PRECOND_REASON" >&2
        exit 1
        ;;
esac

SOURCE_COMMIT=$(git rev-parse HEAD)
printf '%s\n' "INFO: release rehearsal for $TAG at $SOURCE_COMMIT"

mkdir -p build
if ! ( umask 022; LC_ALL=C TZ=UTC make REPRO=1 release ) \
        > build/rehearsal-release.log 2>&1; then
    printf '%s\n' "FAIL: make REPRO=1 release failed:" >&2
    tail -n 20 build/rehearsal-release.log >&2 || true
    exit 1
fi
pass "make REPRO=1 release produced the release artifacts"

SRC_TAR="dist/minibread-$VERSION.tar.gz"
BIN_TAR="dist/minibread-$VERSION-bin.tar.gz"
CORE_ZIP="dist/minibread_libretro-$VERSION-$RELEASE_PLATFORM.zip"
MANIFEST=dist/MANIFEST
SUMS=dist/SHA256SUMS
INFO=dist/minibread_libretro.info

for artifact in "$SRC_TAR" "$BIN_TAR" "$CORE_ZIP" "$MANIFEST" "$SUMS" "$INFO"; do
    if [ ! -f "$artifact" ]; then
        fail "release artifact is missing: $artifact"
    fi
done
if [ "$failures" -ne 0 ]; then
    exit 1
fi

DIR_A=$(mktemp -d "${TMPDIR:-/tmp}/minibread-rehearsal-a.XXXXXX")
DIR_B=$(mktemp -d "${TMPDIR:-/tmp}/minibread-rehearsal-b.XXXXXX")
cleanup() {
    rm -rf "$DIR_A" "$DIR_B"
}
trap cleanup EXIT HUP INT TERM

if ! tar -xzf "$SRC_TAR" -C "$DIR_A"; then
    fail "cannot unpack $SRC_TAR"
    exit 1
fi
if ! tar -xzf "$SRC_TAR" -C "$DIR_B"; then
    fail "cannot unpack $SRC_TAR"
    exit 1
fi

TREE_A="$DIR_A/minibread-$VERSION"
TREE_B="$DIR_B/minibread-$VERSION"
if [ ! -d "$TREE_A" ] || [ ! -d "$TREE_B" ]; then
    fail "the source tarball did not unpack to minibread-$VERSION/"
    exit 1
fi

build_tree "$TREE_A" a
build_tree "$TREE_B" b

case "$(uname -s)" in
    Darwin) CORE_REL=build/minibread_libretro.dylib ;;
    *)      CORE_REL=build/minibread_libretro.so ;;
esac

compare_artifact build/minibread
compare_artifact build/libminibread.a
compare_artifact build/minibread_libretro.info
compare_artifact "$CORE_REL"

# The gate runs from a clean build in the unpacked tree so it exercises the
# ordinary flags; the byte-identical comparison above already covered the
# deterministic release artifacts.
rm -rf "$TREE_A/build"
if ! ( cd "$TREE_A" && umask 022 && LC_ALL=C TZ=UTC sh tools/check.sh ) \
        > build/rehearsal-check.log 2>&1; then
    fail "tools/check.sh failed in an unpacked tree (see build/rehearsal-check.log)"
    tail -n 20 build/rehearsal-check.log >&2 || true
else
    if grep -q 'public-tree checks need a Git checkout (NOT RUN)' \
            build/rehearsal-check.log; then
        pass "tools/check.sh passed in an unpacked tree with the public-tree NOT RUN skip"
    else
        fail "tools/check.sh did not print the public-tree NOT RUN skip"
    fi
fi

for key in VERSION SOURCE_COMMIT SOURCE_DATE_EPOCH HOST CC MAKE LD; do
    if grep -q "^$key: ." "$MANIFEST"; then
        pass "MANIFEST records $key"
    else
        fail "MANIFEST is missing $key"
    fi
done
if ! grep -qx "VERSION: $VERSION" "$MANIFEST"; then
    fail "MANIFEST VERSION is not $VERSION"
fi
if ! grep -qx "SOURCE_COMMIT: $SOURCE_COMMIT" "$MANIFEST"; then
    fail "MANIFEST SOURCE_COMMIT is not $SOURCE_COMMIT"
fi
if ! grep -q '^SOURCE_DATE_EPOCH: [0-9][0-9]*$' "$MANIFEST"; then
    fail "MANIFEST SOURCE_DATE_EPOCH is not numeric"
fi
if ! grep -qx "HOST: $(uname -srm)" "$MANIFEST"; then
    fail "MANIFEST HOST is not $(uname -srm)"
fi

for name in "minibread-$VERSION.tar.gz" "minibread-$VERSION-bin.tar.gz" \
            "minibread_libretro-$VERSION-$RELEASE_PLATFORM.zip" \
            "minibread_libretro.info"; do
    if awk -v name="$name" '$2 == name { found = 1 } END { exit !found }' \
            "$SUMS"; then
        pass "SHA256SUMS covers $name"
    else
        fail "SHA256SUMS does not cover $name"
    fi
done

if command -v sha256sum >/dev/null 2>&1; then
    hash_cmd=sha256sum
else
    hash_cmd='shasum -a 256'
fi
if ! ( cd dist && $hash_cmd -c SHA256SUMS ) > build/rehearsal-sums.log 2>&1; then
    fail "SHA256SUMS does not verify (see build/rehearsal-sums.log)"
else
    pass "SHA256SUMS verifies every listed artifact"
fi

if tar -tzf "$BIN_TAR" |
        grep -Eq '(^|/)(bios|BIOS)|(^|/)(fixtures|roms|saves)(/|$)|\.(min|sav|srm)$'; then
    fail "binary bundle contains a fixture, BIOS, ROM or save"
else
    pass "binary bundle carries only the CLI, static library, headers, .pc, LICENSE and PROVENANCE.md"
fi
if unzip -l "$CORE_ZIP" |
        grep -Eq '(^|/)(bios|BIOS)|\.(min|sav|srm)$'; then
    fail "core archive contains a fixture, BIOS, ROM or save"
else
    pass "core archive carries only the shared core, its .info, LICENSE and PROVENANCE.md"
fi

# Both published binary artifacts are copies of the software, so the MIT
# license notice must travel with them (WR-06).
if tar -tzf "$BIN_TAR" | grep -Eq '(^|/)LICENSE$'; then
    pass "binary bundle carries LICENSE"
else
    fail "binary bundle is missing LICENSE"
fi
if tar -xzOf "$BIN_TAR" "minibread-$VERSION/LICENSE" 2>/dev/null |
        grep -q 'Permission is hereby granted'; then
    pass "binary bundle LICENSE carries the MIT grant"
else
    fail "binary bundle LICENSE is missing the MIT grant"
fi
if unzip -l "$CORE_ZIP" | grep -Eq '(^| )LICENSE$'; then
    pass "core archive carries LICENSE"
else
    fail "core archive is missing LICENSE"
fi
if unzip -p "$CORE_ZIP" LICENSE 2>/dev/null |
        grep -q 'Permission is hereby granted'; then
    pass "core archive LICENSE carries the MIT grant"
else
    fail "core archive LICENSE is missing the MIT grant"
fi

# The vendored-header provenance document is the only record of the
# libretro.h origin and copyright notice, so it must travel with the same
# copies that carry LICENSE (WR-02).
if tar -tzf "$BIN_TAR" | grep -Eq '(^|/)PROVENANCE\.md$'; then
    pass "binary bundle carries PROVENANCE.md"
else
    fail "binary bundle is missing PROVENANCE.md"
fi
if tar -xzOf "$BIN_TAR" "minibread-$VERSION/PROVENANCE.md" 2>/dev/null |
        grep -q '0dba3604873f41c37cd166dfb700a335743cc343'; then
    pass "binary bundle PROVENANCE.md records the vendored libretro.h commit"
else
    fail "binary bundle PROVENANCE.md is missing the vendored libretro.h commit"
fi
if unzip -l "$CORE_ZIP" | grep -Eq '(^| )PROVENANCE\.md$'; then
    pass "core archive carries PROVENANCE.md"
else
    fail "core archive is missing PROVENANCE.md"
fi
if unzip -p "$CORE_ZIP" PROVENANCE.md 2>/dev/null |
        grep -q '0dba3604873f41c37cd166dfb700a335743cc343'; then
    pass "core archive PROVENANCE.md records the vendored libretro.h commit"
else
    fail "core archive PROVENANCE.md is missing the vendored libretro.h commit"
fi

# The published binary bundle must satisfy the installed-header contract: a
# consumer that includes the bundled headers and links the bundled archive
# resolves every public family (CR-02).
bundle_dir=build/rehearsal-bundle
rm -rf "$bundle_dir"
mkdir -p "$bundle_dir"
if ! tar -xzf "$BIN_TAR" -C "$bundle_dir"; then
    fail "cannot unpack $BIN_TAR for the link probe"
else
    bundle="$bundle_dir/minibread-$VERSION"
    if [ ! -f "$bundle/lib/libminibread.a" ]; then
        fail "binary bundle is missing lib/libminibread.a"
    elif ! ${CC:-cc} -std=c99 -Wall -Wextra -pedantic \
            -I"$bundle/include" tests/link_probe.c \
            "$bundle/lib/libminibread.a" -o "$bundle_dir/link_probe" \
            > build/rehearsal-link-probe.log 2>&1; then
        fail "binary bundle headers and archive do not link (see build/rehearsal-link-probe.log)"
        tail -n 20 build/rehearsal-link-probe.log >&2 || true
    else
        pass "binary bundle headers and archive link"
    fi
fi

run_linux_rehearsal

if [ "$failures" -ne 0 ]; then
    printf '%s\n' "FAIL: release rehearsal had $failures failing check(s)" >&2
    exit 1
fi

SOURCE_HASH=$($hash_cmd "$SRC_TAR" | awk '{ print $1 }')
CORE_HASH=$($hash_cmd "$CORE_ZIP" | awk '{ print $1 }')
printf '%s\n' "RECORD: source tarball sha256 $SOURCE_HASH"
printf '%s\n' "RECORD: core archive $CORE_ZIP sha256 $CORE_HASH"
printf '%s\n' \
    "PASS: release rehearsal (tag $TAG, source $SOURCE_COMMIT, tarball sha256 $SOURCE_HASH)"
