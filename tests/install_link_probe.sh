#!/bin/sh
# Installed-consumer link probe.
#
# Stages the install tree with `make install`, then compiles and links
# tests/link_probe.c against the staged headers and static archive. This
# catches an installed header that declares a symbol the archive omits
# (CR-02: report.h and save.h were installed while report.o and save.o were
# not in libminibread.a).
#
# Exit codes:
#   0  the staged consumer compiled and linked
#   1  install, compile or link failed
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

work=build/install-probe
prefix="$work/prefix"
install_log=build/install-probe-install.log
link_log=build/install-probe-link.log

rm -rf "$work"
mkdir -p build "$prefix"

if ! make install DESTDIR="$prefix" PREFIX=/usr > "$install_log" 2>&1; then
    printf '%s\n' "FAIL: make install failed (see $install_log)" >&2
    tail -n 20 "$install_log" >&2 || true
    exit 1
fi

include="$prefix/usr/include"
archive="$prefix/usr/lib/libminibread.a"
if [ ! -f "$archive" ]; then
    printf '%s\n' "FAIL: staged archive is missing: $archive" >&2
    exit 1
fi
if [ ! -f "$include/minibread/report.h" ] ||
        [ ! -f "$include/minibread/save.h" ]; then
    printf '%s\n' "FAIL: staged report.h or save.h is missing" >&2
    exit 1
fi

# An installed binary and static library are copies of the software, so the
# MIT notice and the vendored-header provenance must travel with them (WR-09).
license="$prefix/usr/share/licenses/minibread/LICENSE"
provenance="$prefix/usr/share/licenses/minibread/PROVENANCE.md"
if [ ! -f "$license" ]; then
    printf '%s\n' "FAIL: staged LICENSE is missing: $license" >&2
    exit 1
fi
if ! grep -q 'Permission is hereby granted' "$license"; then
    printf '%s\n' "FAIL: staged LICENSE lacks the MIT permission grant" >&2
    exit 1
fi
if [ ! -f "$provenance" ]; then
    printf '%s\n' "FAIL: staged PROVENANCE.md is missing: $provenance" >&2
    exit 1
fi

cc=${CC:-cc}
# The flags are intentionally word-split; CC may carry an architecture flag.
if ! $cc -std=c99 -Wall -Wextra -pedantic -I"$include" \
        tests/link_probe.c "$archive" -o "$work/link_probe" \
        > "$link_log" 2>&1; then
    printf '%s\n' \
        "FAIL: installed headers and archive do not link (see $link_log)" >&2
    tail -n 20 "$link_log" >&2 || true
    exit 1
fi

printf '%s\n' \
    "PASS: installed consumer links report and save from libminibread.a; LICENSE and PROVENANCE.md staged"
