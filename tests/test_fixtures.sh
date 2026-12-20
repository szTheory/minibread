#!/bin/sh
# Fixture-manifest gate self-test.
#
# Builds a good manifest and four bad ones under build/ and requires only the
# good one to pass:
#   1. good: one correct row per tracked fixture
#   2. missing row
#   3. wrong hash
#   4. license outside the allowlist
#   5. oversized file
#
# The real fixtures/manifest.json is never modified. The oversized case
# temporarily creates an untracked fixture under fixtures/ (re-included by the
# .gitignore negation) so the size cap is exercised against a fixtures/ row;
# the trap removes it.
set -eu
# Resolve the repository root without git so the self-test runs from any
# working directory.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

failures=0

pass() {
    printf '%s\n' "PASS: $1"
}

fail() {
    printf '%s\n' "FAIL: $1" >&2
    failures=$((failures + 1))
}

# The inventory comparison needs a Git checkout; a tarball skips.
if ! git rev-parse --git-dir >/dev/null 2>&1; then
    printf '%s\n' \
        "SKIP: fixture gate self-test needs a Git checkout (NOT RUN)"
    exit 0
fi

if command -v sha256sum >/dev/null 2>&1; then
    hash_cmd='sha256sum'
else
    hash_cmd='shasum -a 256'
fi

dir=build/fixtures-selftest
oversized=fixtures/selftest_oversized.bin
rm -rf "$dir"
mkdir -p "$dir"
cleanup() {
    rm -rf "$dir"
    rm -f "$oversized"
}
trap cleanup EXIT HUP INT TERM

# One row per tracked fixture, excluding the manifest itself.
inventory=$(git ls-files --cached --others --exclude-standard fixtures/ |
    grep -Ev '/[^/]*manifest[^/]*$' |
    grep -v '^fixtures/selftest_oversized\.bin$' |
    sort)

good="$dir/good.json"
{
    printf '[\n'
    first=1
    for path in $inventory; do
        hash=$($hash_cmd "$path" | awk '{print $1}')
        if [ "$first" -eq 1 ]; then
            first=0
        else
            printf ',\n'
        fi
        printf '{"path": "%s", "sha256": "%s", "license": "CC0-1.0"}' \
            "$path" "$hash"
    done
    printf '\n]\n'
} > "$good"

# A middle row removed: the manifest is still well-formed but incomplete.
bad_missing="$dir/bad-missing.json"
grep -v '"path": "fixtures/planted_budget.min"' "$good" > "$bad_missing"

# The first row's hash replaced with 64 zeros.
bad_hash="$dir/bad-hash.json"
awk 'NR == 2 {
        sub(/"sha256": "[0-9a-f]*"/,
            "\"sha256\": \"0000000000000000000000000000000000000000000000000000000000000000\"")
     }
     { print }' "$good" > "$bad_hash"

# The first row's license replaced with a value outside the allowlist.
bad_license="$dir/bad-license.json"
awk 'NR == 2 {
        sub(/"license": "[^"]*"/, "\"license\": \"GPL-3.0\"")
     }
     { print }' "$good" > "$bad_license"

if tools/check-fixtures.sh "$good" >/dev/null 2>&1; then
    pass "good manifest accepted"
else
    fail "good manifest rejected"
fi

if tools/check-fixtures.sh "$bad_missing" >/dev/null 2>&1; then
    fail "manifest with a missing row accepted"
else
    pass "manifest with a missing row rejected"
fi

if tools/check-fixtures.sh "$bad_hash" >/dev/null 2>&1; then
    fail "manifest with a wrong hash accepted"
else
    pass "manifest with a wrong hash rejected"
fi

if tools/check-fixtures.sh "$bad_license" >/dev/null 2>&1; then
    fail "manifest with a disallowed license accepted"
else
    pass "manifest with a disallowed license rejected"
fi

# 1025 KiB, one KiB above the 1 MiB cap. The .gitignore negation re-includes
# files under fixtures/, so the inventory sees this untracked fixture too.
dd if=/dev/zero of="$oversized" bs=1024 count=1025 2>/dev/null
oversized_hash=$($hash_cmd "$oversized" | awk '{print $1}')
bad_oversized="$dir/bad-oversized.json"
grep -v '^\]$' "$good" | sed '$ s/$/,/' > "$bad_oversized"
printf '{"path": "fixtures/selftest_oversized.bin", "sha256": "%s", "license": "CC0-1.0"}\n]\n' \
    "$oversized_hash" >> "$bad_oversized"

if output=$(tools/check-fixtures.sh "$bad_oversized" 2>&1); then
    fail "oversized fixture accepted"
else
    case "$output" in
        *"above the"*"cap"*)
            pass "oversized fixture rejected"
            ;;
        *)
            fail "oversized fixture rejected for the wrong reason: $output"
            ;;
    esac
fi
rm -f "$oversized"

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: fixture self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: fixture self-test (good accepted; missing, hash, license and size rejected)"
