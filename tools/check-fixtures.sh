#!/bin/sh
# Fixture-manifest gate.
#
# Every tracked file under fixtures/ has exactly one row in
# fixtures/manifest.json with a matching SHA-256 and an allowlisted SPDX
# license. The manifest is line-oriented (one JSON object per line) so a
# POSIX shell gate can validate it without a JSON library.
#
# fixtures/manifest.json and any fixtures/*manifest* path are excluded from
# both the inventory and the row requirement: the manifest cannot carry a
# stable self-referential hash.
#
# Exit codes:
#   0  at least one row was checked and every row passed
#   1  a row failed, or a fixture is missing a row or has an extra row
#   2  usage (too many arguments)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

if [ "$#" -gt 1 ]; then
    printf '%s\n' "Usage: $0 [manifest-path]" >&2
    exit 2
fi

manifest=${1:-fixtures/manifest.json}
if [ ! -r "$manifest" ]; then
    printf '%s\n' "FAIL: fixture gate cannot read $manifest" >&2
    exit 1
fi

# Host-hash fallback: the repository ships no crypto code.
if command -v sha256sum >/dev/null 2>&1; then
    hash_cmd='sha256sum'
else
    hash_cmd='shasum -a 256'
fi

allowed_licenses='CC0-1.0 MIT 0BSD CC-BY-4.0'
size_cap=1048576

tmpdir=${TMPDIR:-/tmp}/mb-fixtures.$$
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
mkdir -p "$tmpdir"
paths_file="$tmpdir/paths"
: > "$paths_file"

rows=0
line_no=0
bad=0

while IFS= read -r line; do
    line_no=$((line_no + 1))
    line=$(printf '%s\n' "$line" | sed 's/^[[:space:]]*//; s/[[:space:]]*$//')
    [ -n "$line" ] || continue
    case "$line" in
        '['|']')
            continue
            ;;
    esac

    if ! printf '%s\n' "$line" |
            grep -Eq '^\{"path": "fixtures/[^"]+", "sha256": "[0-9a-f]{64}", "license": "[^"]+"\},?$'; then
        printf 'FAIL: %s line %d is not a well-formed fixture row\n' \
            "$manifest" "$line_no" >&2
        bad=1
        continue
    fi

    path=$(printf '%s\n' "$line" | sed -n 's/^{"path": "\([^"]*\)".*/\1/p')
    hash=$(printf '%s\n' "$line" | sed -n 's/.*"sha256": "\([0-9a-f]*\)".*/\1/p')
    license=$(printf '%s\n' "$line" | sed -n 's/.*"license": "\([^"]*\)".*/\1/p')

    rows=$((rows + 1))
    printf '%s\n' "$path" >> "$paths_file"

    if [ ! -f "$path" ] || [ ! -r "$path" ]; then
        printf 'FAIL: %s row for %s is not a readable file\n' \
            "$manifest" "$path" >&2
        bad=1
        continue
    fi

    size=$(wc -c < "$path" | tr -d ' ')
    if [ "$size" -gt "$size_cap" ]; then
        printf 'FAIL: %s is %s bytes, above the %s-byte cap\n' \
            "$path" "$size" "$size_cap" >&2
        bad=1
        continue
    fi

    actual=$($hash_cmd "$path" | awk '{print $1}')
    if [ "$actual" != "$hash" ]; then
        printf 'FAIL: %s sha256=%s (manifest %s)\n' \
            "$path" "$actual" "$hash" >&2
        bad=1
    fi

    license_ok=0
    for item in $allowed_licenses; do
        if [ "$license" = "$item" ]; then
            license_ok=1
        fi
    done
    if [ "$license_ok" -ne 1 ]; then
        printf 'FAIL: %s license=%s is outside the allowlist\n' \
            "$path" "$license" >&2
        bad=1
    fi
done < "$manifest"

if [ "$rows" -eq 0 ]; then
    printf 'FAIL: %s has no fixture rows\n' "$manifest" >&2
    bad=1
fi

duplicates=$(sort "$paths_file" | uniq -d)
if [ -n "$duplicates" ]; then
    printf 'FAIL: %s has duplicate rows:\n%s\n' "$manifest" "$duplicates" >&2
    bad=1
fi

# Inventory comparison. It needs the tracked fixture list, so a release
# tarball prints an explicit skip instead of failing.
if git rev-parse --git-dir >/dev/null 2>&1; then
    LC_ALL=C
    export LC_ALL
    inventory="$tmpdir/inventory"
    git ls-files --cached --others --exclude-standard fixtures/ |
        grep -Ev '/[^/]*manifest[^/]*$' > "$inventory" || true
    sort "$paths_file" -o "$tmpdir/manifest_sorted"
    sort "$inventory" -o "$tmpdir/inventory_sorted"
    missing=$(comm -23 "$tmpdir/inventory_sorted" "$tmpdir/manifest_sorted")
    extra=$(comm -13 "$tmpdir/inventory_sorted" "$tmpdir/manifest_sorted")
    if [ -n "$missing" ]; then
        printf 'FAIL: %s is missing rows for:\n%s\n' "$manifest" "$missing" >&2
        bad=1
    fi
    if [ -n "$extra" ]; then
        printf 'FAIL: %s has rows for untracked fixtures:\n%s\n' \
            "$manifest" "$extra" >&2
        bad=1
    fi
else
    printf '%s\n' \
        "SKIP: fixture inventory needs a Git checkout (NOT RUN)"
fi

if [ "$bad" -ne 0 ]; then
    exit 1
fi

printf 'PASS: fixture gate accepted %d row(s) in %s\n' "$rows" "$manifest"
