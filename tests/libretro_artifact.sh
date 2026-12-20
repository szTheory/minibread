#!/bin/sh
# R0/R1 artifact-identity gate.
#
# Checks the exact shared object a consumer would load, before any behavioral
# run: the dynamic export surface (retro_* only), the host architecture and
# linked libraries, the binary metadata through the dlopen harness, and the
# generated core-info values against VERSION.
#
# Exit codes:
#   0  every executed check passed, or the inspection tools are unavailable
#      (SKIP ... (NOT RUN), never PASS)
#   1  an executed check failed, or the artifact is unreadable
#   2  no argument (usage)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

HOST_KIND=unknown
case "$(uname -s)" in
    Darwin) HOST_KIND=darwin ;;
    Linux)  HOST_KIND=linux ;;
esac

usage() {
    printf '%s\n' "Usage: $0 <artifact> | $0 --self-test" >&2
    exit 2
}

tools_available() {
    command -v nm >/dev/null 2>&1 || return 1
    command -v file >/dev/null 2>&1 || return 1
    case "$HOST_KIND" in
        darwin) command -v otool >/dev/null 2>&1 || return 1 ;;
        linux)  command -v readelf >/dev/null 2>&1 || return 1 ;;
        *) return 1 ;;
    esac
    return 0
}

skip_if_no_tools() {
    if ! tools_available; then
        case "$HOST_KIND" in
            darwin) missing='nm/otool/file' ;;
            linux)  missing='nm/readelf/file' ;;
            *)      missing='host inspection tools' ;;
        esac
        printf '%s\n' "SKIP: $missing not available (NOT RUN)"
        exit 0
    fi
}

# Accept only retro_* in the artifact's dynamic export surface. Returns 0 on
# success; on failure EXPORT_REASON names the first offending symbol.
EXPORT_REASON=''
check_exports() {
    artifact=$1
    EXPORT_REASON=''

    if [ ! -r "$artifact" ]; then
        EXPORT_REASON="cannot read artifact: $artifact"
        return 1
    fi

    case "$HOST_KIND" in
        darwin)
            if ! symbols=$(nm -gU "$artifact" 2>/dev/null); then
                EXPORT_REASON="nm -gU failed on $artifact"
                return 1
            fi
            ;;
        linux)
            if ! symbols=$(nm -D --defined-only "$artifact" 2>/dev/null); then
                EXPORT_REASON="nm -D --defined-only failed on $artifact"
                return 1
            fi
            ;;
        *)
            EXPORT_REASON="unsupported host"
            return 1
            ;;
    esac

    total=$(printf '%s\n' "$symbols" | awk 'NF { n++ } END { print n + 0 }')
    if [ "$total" -eq 0 ]; then
        EXPORT_REASON="artifact exports no dynamic symbols"
        return 1
    fi

    offenders=$(printf '%s\n' "$symbols" | awk -v host="$HOST_KIND" '
        NF {
            name = $NF
            sub(/@.*/, "", name)
            if (host == "darwin") {
                sub(/^_/, "", name)
            }
            if (name !~ /^retro_/) {
                print name
            }
        }')
    if [ -n "$offenders" ]; then
        EXPORT_REASON="exported symbol is not retro_*: $(printf '%s' "$offenders" | tr '\n' ' ')"
        return 1
    fi

    return 0
}

# Report the host's view of the artifact (architecture, format, bitness).
ARCH_REASON=''
report_architecture() {
    artifact=$1
    ARCH_REASON=''

    if ! description=$(file "$artifact" 2>/dev/null); then
        ARCH_REASON="file failed on $artifact"
        return 1
    fi
    printf '%s\n' "INFO: architecture: $description"
    return 0
}

# Report the DT_NEEDED / otool list and reject any entry outside the system
# runtime. On Linux -Wl,--no-undefined already forbids undefined project
# symbols at link time; this check covers a rewritten or foreign artifact.
LIBS_REASON=''
check_linked_libraries() {
    artifact=$1
    LIBS_REASON=''
    bad=''
    deps=''

    case "$HOST_KIND" in
        darwin)
            if ! listing=$(otool -L "$artifact" 2>/dev/null); then
                LIBS_REASON="otool -L failed on $artifact"
                return 1
            fi
            # otool -L prints a header line naming the file, then the dylib's
            # own install name, then the real dependencies. Drop the first two
            # lines so the self entry is never mistaken for a non-system
            # library, whatever form the artifact path took on the command
            # line (relative, absolute or "./"-prefixed).
            deps=$(printf '%s\n' "$listing" | tail -n +3 | awk '{ print $1 }')
            while IFS= read -r lib; do
                if [ -z "$lib" ]; then
                    continue
                fi
                case "$lib" in
                    /usr/lib/*|/System/Library/*) ;;
                    *) bad="$bad $lib" ;;
                esac
            done <<EOF
$deps
EOF
            ;;
        linux)
            if ! listing=$(readelf -d "$artifact" 2>/dev/null); then
                LIBS_REASON="readelf -d failed on $artifact"
                return 1
            fi
            deps=$(printf '%s\n' "$listing" |
                sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
            while IFS= read -r lib; do
                if [ -z "$lib" ]; then
                    continue
                fi
                case "$lib" in
                    libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|ld-linux*|libgcc_s.so*) ;;
                    *) bad="$bad $lib" ;;
                esac
            done <<EOF
$deps
EOF
            ;;
        *)
            LIBS_REASON="unsupported host"
            return 1
            ;;
    esac

    if [ -n "$bad" ]; then
        LIBS_REASON="non-system linked library:$bad"
        return 1
    fi

    display=$(printf '%s\n' "$deps" |
        awk -v self="$artifact" 'NF && $0 != self { printf "%s ", $0 }')
    if [ -z "$display" ]; then
        display='none'
    fi
    printf '%s\n' "INFO: linked libraries: $display"
    return 0
}

# Confirm retro_api_version() == 1 and library_version == VERSION through the
# dlopen harness. The harness is a project artifact, so its absence fails the
# gate rather than skipping it.
META_REASON=''
check_metadata() {
    artifact=$1
    META_REASON=''
    harness=build/test_libretro_host

    if [ ! -x "$harness" ]; then
        META_REASON="metadata harness $harness is missing (run make test-libretro)"
        return 1
    fi
    if ! output=$("$harness" --metadata "$artifact" 2>&1); then
        META_REASON="metadata harness rejected the artifact: $output"
        return 1
    fi
    case "$output" in
        *"api 1"*) ;;
        *)
            META_REASON="metadata harness did not report retro_api_version 1"
            return 1
            ;;
    esac
    case "$output" in
        *"version $VERSION"*) ;;
        *)
            META_REASON="metadata harness did not report library_version $VERSION"
            return 1
            ;;
    esac

    printf '%s\n' "INFO: $output"
    return 0
}

# The generated .info must agree with VERSION and the declared core facts.
INFO_REASON=''
check_info() {
    INFO_REASON=''
    info=build/minibread_libretro.info

    if [ ! -r "$info" ]; then
        INFO_REASON="generated $info is missing (run make libretro)"
        return 1
    fi
    for expected in \
        "display_version = \"$VERSION\"" \
        'license = "MIT"' \
        'supported_extensions = "min"' \
        'needs_fullpath = "false"' \
        'categories = "Emulator"'
    do
        if ! grep -qxF "$expected" "$info"; then
            INFO_REASON="$info is missing: $expected"
            return 1
        fi
    done
    return 0
}

# Prove the export check's failing direction without touching the shipped
# artifact: compile one throwaway shared object that exports only retro_* and
# one that also exports not_a_retro_export. Everything is written under
# build/artifact-selftest.
run_self_test() {
    skip_if_no_tools

    dir=build/artifact-selftest
    mkdir -p "$dir"

    case "$HOST_KIND" in
        darwin)
            ext=dylib
            link_flags='-dynamiclib'
            ;;
        linux)
            ext=so
            link_flags='-shared -fPIC'
            ;;
        *)
            printf '%s\n' "SKIP: unsupported host (NOT RUN)"
            exit 0
            ;;
    esac

    good="$dir/good.$ext"
    bad="$dir/bad.$ext"

    cat > "$dir/good.c" <<'EOF'
unsigned retro_api_version(void) { return 1; }
EOF
    cat > "$dir/bad.c" <<'EOF'
unsigned retro_api_version(void) { return 1; }
int not_a_retro_export(void) { return 0; }
EOF

    cc=${CC:-cc}
    # The flags are intentionally word-split; CC may carry an architecture flag.
    if ! $cc $link_flags -o "$good" "$dir/good.c"; then
        printf '%s\n' "FAIL: self-test could not compile the good artifact" >&2
        exit 1
    fi
    if ! $cc $link_flags -o "$bad" "$dir/bad.c"; then
        printf '%s\n' "FAIL: self-test could not compile the bad artifact" >&2
        exit 1
    fi

    if ! check_exports "$good"; then
        printf '%s\n' \
            "FAIL: self-test rejected the retro_*-only artifact: $EXPORT_REASON" >&2
        exit 1
    fi
    if check_exports "$bad"; then
        printf '%s\n' \
            "FAIL: self-test accepted an artifact with a non-retro export" >&2
        exit 1
    fi
    case "$EXPORT_REASON" in
        *not_a_retro_export*) ;;
        *)
            printf '%s\n' \
                "FAIL: self-test did not name the offending symbol: $EXPORT_REASON" >&2
            exit 1
            ;;
    esac

    # WR-10: an absolute artifact path must not be mistaken for a non-system
    # dependency. The check drops the dylib's own install name by position,
    # not by string equality with the argument, so it passes for any path
    # spelling.
    abs_good=$(CDPATH= cd -- "$(dirname -- "$good")" && pwd)/$(basename "$good")
    if ! check_linked_libraries "$abs_good"; then
        printf '%s\n' \
            "FAIL: self-test rejected an absolute artifact path: $LIBS_REASON" >&2
        exit 1
    fi

    printf '%s\n' "REJECT: $EXPORT_REASON"
    printf '%s\n' \
        "PASS: artifact export self-test (retro_* only accepted; not_a_retro_export rejected; absolute path accepted)"
}

if [ "$#" -eq 0 ]; then
    usage
fi
if [ "$1" = "--self-test" ]; then
    run_self_test
    exit 0
fi
if [ "$#" -ne 1 ]; then
    usage
fi

artifact=$1
if [ ! -r "$artifact" ]; then
    printf '%s\n' "FAIL: cannot read artifact: $artifact" >&2
    exit 1
fi

skip_if_no_tools

if [ ! -r VERSION ]; then
    printf '%s\n' "FAIL: VERSION is missing" >&2
    exit 1
fi
VERSION=$(sed -n '1p' VERSION)

failures=0

if check_exports "$artifact"; then
    printf '%s\n' "INFO: exported symbols are retro_* only"
else
    printf '%s\n' "FAIL: $EXPORT_REASON" >&2
    failures=$((failures + 1))
fi

if report_architecture "$artifact"; then
    :
else
    printf '%s\n' "FAIL: $ARCH_REASON" >&2
    failures=$((failures + 1))
fi

if check_linked_libraries "$artifact"; then
    :
else
    printf '%s\n' "FAIL: $LIBS_REASON" >&2
    failures=$((failures + 1))
fi

if check_metadata "$artifact"; then
    :
else
    printf '%s\n' "FAIL: $META_REASON" >&2
    failures=$((failures + 1))
fi

if check_info; then
    :
else
    printf '%s\n' "FAIL: $INFO_REASON" >&2
    failures=$((failures + 1))
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: artifact identity gate had $failures failing check(s)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: artifact identity (retro_* exports, system-only libraries, api 1, version $VERSION, .info coherent)"
