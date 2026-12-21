#!/bin/sh
# Private-content gate self-test.
#
# Proves the gate in both directions so its failing path is a repeatable
# automated check:
#   1. the clean tracked tree is accepted;
#   2. a private absolute path is rejected;
#   3. a BIOS discriminator outside fixtures/ is rejected;
#   4. a ROM signature is rejected;
#   5. a secret prefix is rejected;
#   6. a clean fixture that legitimately carries the discriminator is accepted;
#   7. a no-argument invocation scans the tracked list and exits 0;
#   8. a simulated no-Git run prints the fixed SKIP line and exits 0;
#   9. a planted manual text marker is rejected;
#  10. a clean file is accepted;
#  11. the local manual PDF, when present, is rejected by its SHA-256.
#
# The negatives are written under build/ and removed on exit. The signatures
# are built from octal escapes and the secret prefix is split, so this file
# never carries the literals it plants.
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

mkdir -p build
dir=build/private-content-selftest
rm -rf "$dir"
mkdir -p "$dir"
cleanup() {
    rm -rf "$dir"
}
trap cleanup EXIT HUP INT TERM

private_path="$dir/private_path.txt"
bios_signature="$dir/bios_signature.bin"
rom_signature="$dir/rom_signature.bin"
secret="$dir/secret.txt"
no_git_worktree="$dir/no-git-worktree"
manual_marker="$dir/manual_marker.txt"
clean_file="$dir/clean.txt"
local_private_path="$dir/local_private_path.txt"

cat > "$private_path" <<'EOF'
owner home: /Users/example/private
EOF

# Build the discriminator and the ROM signature as raw bytes from octal
# escapes, so this file never contains either literal.
{
    printf '\116\111\116\124\105\116\104\117'
    printf '\n'
} > "$bios_signature"

{
    printf '\316\355\146\146'
    printf '\n'
} > "$rom_signature"

# Split the token prefix so this file does not carry it contiguously.
{
    printf 'token: gh%s_%s\n' 'p' 'exampleexampleexample'
} > "$secret"

# Build the manual text marker from octal escapes, so this file never
# contains the literal phrase the gate scans for.
{
    printf '\116\157\040\160\141\162\164\040\157\146\040\164\150\151\163\040'
    printf '\155\141\164\145\162\151\141\154\040\155\141\171\040\142\145\040'
    printf '\162\145\160\162\157\144\165\143\145\144\040\157\162\040\144\165'
    printf '\160\154\151\143\141\164\145\144'
    printf '\n'
} > "$manual_marker"

printf '%s\n' 'clean synthetic text' > "$clean_file"
printf '%s\n' 'artifact .local/reference/private.pdf' > "$local_private_path"

# --- Direction 1: the clean tracked tree is accepted. ---
if tools/check-private-content.sh >/dev/null; then
    pass "clean tracked tree accepted"
else
    fail "clean tracked tree rejected"
fi

# --- Direction 2: each planted negative is rejected. ---
if tools/check-private-content.sh "$private_path" >/dev/null 2>&1; then
    fail "planted private path accepted"
else
    pass "planted private path rejected"
fi

if tools/check-private-content.sh "$local_private_path" >/dev/null 2>&1; then
    fail "planted local private path accepted"
else
    pass "planted local private path rejected"
fi

if tools/check-private-content.sh "$bios_signature" >/dev/null 2>&1; then
    fail "planted BIOS signature outside fixtures accepted"
else
    pass "planted BIOS signature outside fixtures rejected"
fi

if tools/check-private-content.sh "$rom_signature" >/dev/null 2>&1; then
    fail "planted ROM signature accepted"
else
    pass "planted ROM signature rejected"
fi

if tools/check-private-content.sh "$secret" >/dev/null 2>&1; then
    fail "planted secret prefix accepted"
else
    pass "planted secret prefix rejected"
fi

if tools/check-private-content.sh "$manual_marker" >/dev/null 2>&1; then
    fail "planted manual text marker accepted"
else
    pass "planted manual text marker rejected"
fi

if tools/check-private-content.sh "$clean_file" >/dev/null; then
    pass "clean file accepted"
else
    fail "clean file rejected"
fi

# The reference manual is private and stays under the ignored local root.
# When a reference artifact is present, the hash check must reject it; CI and
# a fresh checkout legitimately skip. The filename is never named here.
local_root=${MINIBREAD_LOCAL_ROOT:-.local}
manual_dir=$local_root/reference
manual_found=0
manual_rejected=0
for manual_file in "$manual_dir"/*; do
    [ -f "$manual_file" ] || continue
    manual_found=1
    if ! tools/check-private-content.sh "$manual_file" >/dev/null 2>&1; then
        manual_rejected=1
    fi
done
if [ "$manual_found" -eq 0 ]; then
    printf '%s\n' "SKIP: local reference artifact absent (NOT RUN)"
elif [ "$manual_rejected" -eq 1 ]; then
    pass "local reference artifact rejected by its SHA-256"
else
    fail "local reference artifact accepted"
fi

# --- Direction 3: a clean fixture carrying the discriminator is accepted. ---
if tools/check-private-content.sh fixtures/cart_layout_full.min >/dev/null; then
    pass "clean fixture with the discriminator accepted"
else
    fail "clean fixture with the discriminator rejected"
fi

# --- Direction 4: the no-argument form scans the tracked list. ---
if tools/check-private-content.sh >/dev/null; then
    pass "no-argument tracked scan accepted"
else
    fail "no-argument tracked scan rejected"
fi

# --- Direction 5: a no-Git run prints the fixed SKIP line. ---
mkdir -p "$no_git_worktree"
if output=$(GIT_DIR="$dir/nonexistent.git" GIT_WORK_TREE="$no_git_worktree" \
        tools/check-private-content.sh); then
    status=0
else
    status=$?
fi
if [ "$status" -eq 0 ] &&
        [ "$output" = "SKIP: private-content gate needs a Git checkout (NOT RUN)" ]; then
    pass "no-Git run prints the fixed SKIP line"
else
    fail "no-Git run did not print the fixed SKIP line (status $status)"
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' \
        "FAIL: private-content self-test had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: private-content self-test (clean accepted, planted rejected, SKIP honored)"
