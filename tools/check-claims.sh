#!/bin/sh
# Claims gate.
#
# Every published claim is a row in the CLAIMS.md matrix. This gate rejects a
# row with a missing or out-of-set evidence class, a SHA-256 that is not 64
# lowercase hex characters, or an empty claim, artifact, host, command,
# observed or does-not-show field. An empty matrix never passes.
#
# The schema is:
#   | ID | Claim | Class | Artifact | SHA-256 | Host | Command | Observed | Does not show |
# With -F'|' the leading empty field is $1, so ID is $2, Claim $3, Class $4,
# Artifact $5, SHA-256 $6, Host $7, Command $8, Observed $9 and the limit $10.
#
# Exit codes:
#   0  at least one data row was checked and every row passed
#   1  the matrix is missing, a row failed, or the matrix has no data rows
#   2  usage (too many arguments)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# Check one matrix. Returns 0 only when at least one data row exists and every
# data row passed. Diagnostics go to stderr and each begins with "FAIL:".
check_matrix() {
    path=$1
    if [ ! -r "$path" ]; then
        printf '%s\n' "FAIL: claims gate cannot read $path" >&2
        return 1
    fi
    awk -F'|' '
        function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
        /^\|/ {
            id = trim($2); claim = trim($3); class = trim($4)
            artifact = trim($5); hash = trim($6); host = trim($7)
            command = trim($8); observed = trim($9); limit = trim($10)

            # Header and separator rows are structural, not data.
            if (id == "ID") next
            if (id ~ /^:?-+:?$/) next
            # A structurally blank row (no ID and no other field) is skipped;
            # a data-shaped row with an empty ID is a violation.
            if (id == "" && claim == "" && class == "" && artifact == "" &&
                hash == "" && host == "" && command == "" && observed == "" &&
                limit == "") next

            rows++
            if (id == "") {
                printf "FAIL: row %d ID is empty\n", NR
                bad = 1
            }
            if (class !~ /^(SYN|REF|HW|FRONTEND)$/) {
                printf "FAIL: %s class=%s\n", id, class
                bad = 1
            }
            if (hash !~ /^[0-9a-f]{64}$/) {
                printf "FAIL: %s SHA-256=%s\n", id, hash
                bad = 1
            }
            if (claim == "")    { printf "FAIL: %s claim is empty\n", id; bad = 1 }
            if (artifact == "") { printf "FAIL: %s artifact is empty\n", id; bad = 1 }
            if (host == "")     { printf "FAIL: %s host is empty\n", id; bad = 1 }
            if (command == "")  { printf "FAIL: %s command is empty\n", id; bad = 1 }
            if (observed == "") { printf "FAIL: %s observed is empty\n", id; bad = 1 }
            if (limit == "")    { printf "FAIL: %s does-not-show is empty\n", id; bad = 1 }
        }
        END {
            if (rows == 0) {
                printf "FAIL: no claim rows\n"
                bad = 1
            }
            exit bad
        }
    ' "$path" >&2
}

# Self-test: write four throwaway matrices and require the gate to accept only
# the good one. Every rejection must actually happen, and nothing under the
# real CLAIMS.md is touched.
self_test() {
    dir=build/claims-selftest
    rm -rf "$dir"
    mkdir -p "$dir"

    good_hash=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef

    write_matrix() {
        file=$1
        class=$2
        hash=$3
        rows=$4
        {
            printf '%s\n' '# Claims gate self-test matrix'
            printf '%s\n' '| ID | Claim | Class | Artifact | SHA-256 | Host | Command | Observed | Does not show |'
            printf '%s\n' '|----|-------|-------|----------|---------|------|---------|----------|--------------|'
            if [ "$rows" = "one" ]; then
                printf '| TEST-01 | A test claim | %s | build/x | %s | test-host | sh x | PASS | Does not show anything. |\n' \
                    "$class" "$hash"
            fi
        } > "$file"
    }

    write_matrix "$dir/good.md" SYN "$good_hash" one
    write_matrix "$dir/bad-class.md" HARNESS "$good_hash" one
    write_matrix "$dir/short-hash.md" SYN abc123 one
    write_matrix "$dir/empty.md" SYN "$good_hash" none

    status=0
    if ! check_matrix "$dir/good.md" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: claims gate self-test rejected the good row" >&2
        status=1
    fi
    if check_matrix "$dir/bad-class.md" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: claims gate self-test accepted class HARNESS" >&2
        status=1
    fi
    if check_matrix "$dir/short-hash.md" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: claims gate self-test accepted a short SHA-256" >&2
        status=1
    fi
    if check_matrix "$dir/empty.md" >/dev/null 2>&1; then
        printf '%s\n' "FAIL: claims gate self-test accepted an empty table" >&2
        status=1
    fi

    if [ "$status" -ne 0 ]; then
        exit 1
    fi
    printf '%s\n' \
        "PASS: claims gate self-test (good row accepted; HARNESS class, short hash and empty table rejected)"
}

if [ "$#" -eq 1 ] && [ "$1" = "--self-test" ]; then
    self_test
    exit 0
fi

if [ "$#" -gt 1 ]; then
    printf '%s\n' "Usage: $0 [matrix-path]" >&2
    exit 2
fi

matrix=${1:-CLAIMS.md}

if ! check_matrix "$matrix"; then
    exit 1
fi

printf '%s\n' "PASS: claims gate accepted every data row in $matrix"
