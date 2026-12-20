#!/bin/sh
# Installed-consumer link probe.
#
# Stages the install tree with `make install`, then compiles and links
# tests/link_probe.c against the staged headers and static archive. This
# catches an installed header that declares a symbol the archive omits
# (CR-02: report.h and save.h were installed while report.o and save.o were
# not in libminibread.a).
#
# The install uses non-default LIBDIR and INCLUDEDIR so the generated
# pkg-config file must name the overridden locations, not the PREFIX-relative
# defaults (WR-01). When pkg-config is available, the probe also compiles
# through its reported flags with the staged tree as a sysroot.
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
pkgconfig_log=build/install-probe-pkgconfig.log

# Non-default install locations: the archive and headers land here, so the
# generated .pc must name the same directories (WR-01).
libdir=/usr/lib64
includedir=/usr/include/minibread-pkg

rm -rf "$work"
mkdir -p build "$prefix"

if ! make install DESTDIR="$prefix" PREFIX=/usr \
        LIBDIR="$libdir" INCLUDEDIR="$includedir" > "$install_log" 2>&1; then
    printf '%s\n' "FAIL: make install failed (see $install_log)" >&2
    tail -n 20 "$install_log" >&2 || true
    exit 1
fi

include="$prefix$includedir"
archive="$prefix$libdir/libminibread.a"
pcdir="$prefix$libdir/pkgconfig"
pkgconfig="$pcdir/minibread.pc"
if [ ! -f "$archive" ]; then
    printf '%s\n' "FAIL: staged archive is missing: $archive" >&2
    exit 1
fi
if [ ! -f "$include/minibread/report.h" ] ||
        [ ! -f "$include/minibread/save.h" ]; then
    printf '%s\n' "FAIL: staged report.h or save.h is missing" >&2
    exit 1
fi
if [ ! -f "$pkgconfig" ]; then
    printf '%s\n' "FAIL: staged pkg-config file is missing: $pkgconfig" >&2
    exit 1
fi
if ! grep -qx "libdir=$libdir" "$pkgconfig"; then
    printf '%s\n' "FAIL: staged minibread.pc does not set libdir=$libdir" >&2
    exit 1
fi
if ! grep -qx "includedir=$includedir" "$pkgconfig"; then
    printf '%s\n' "FAIL: staged minibread.pc does not set includedir=$includedir" >&2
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

pkgconfig_note="pkg-config unavailable (NOT RUN)"
if command -v pkg-config >/dev/null 2>&1; then
    # PKG_CONFIG_SYSROOT_DIR prefixes the staged DESTDIR onto pkg-config's -I
    # and -L output, so the reported flags point at the staged tree instead of
    # the host root. The .pc values themselves stay the declared install paths.
    if ! PKG_CONFIG_PATH="$pcdir" PKG_CONFIG_SYSROOT_DIR="$prefix" \
            pkg-config --exists minibread > "$pkgconfig_log" 2>&1; then
        printf '%s\n' \
            "FAIL: pkg-config cannot read the staged minibread.pc (see $pkgconfig_log)" >&2
        tail -n 20 "$pkgconfig_log" >&2 || true
        exit 1
    fi
    pkg_cflags=$(PKG_CONFIG_PATH="$pcdir" PKG_CONFIG_SYSROOT_DIR="$prefix" \
        pkg-config --cflags minibread)
    pkg_libs=$(PKG_CONFIG_PATH="$pcdir" PKG_CONFIG_SYSROOT_DIR="$prefix" \
        pkg-config --libs minibread)
    # The flags are intentionally word-split; they come from pkg-config.
    if ! $cc $pkg_cflags tests/link_probe.c $pkg_libs \
            -o "$work/link_probe_pc" >> "$pkgconfig_log" 2>&1; then
        printf '%s\n' \
            "FAIL: pkg-config flags do not build the staged consumer (see $pkgconfig_log)" >&2
        tail -n 20 "$pkgconfig_log" >&2 || true
        exit 1
    fi
    pkgconfig_note="pkg-config flags build the staged consumer"
fi

printf '%s\n' \
    "PASS: installed consumer links report and save from libminibread.a with LIBDIR/INCLUDEDIR overrides; $pkgconfig_note; LICENSE and PROVENANCE.md staged"
