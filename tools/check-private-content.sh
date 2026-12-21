#!/bin/sh
# Private-content gate.
#
# Rejects four families in tracked content:
#   1. private absolute paths (/Users/, /home/, C:\Users\)
#   2. ROM/BIOS structural signatures, compared as raw bytes
#   3. secret prefixes (host tokens and a private-key BEGIN marker)
#   4. the manual PDF's SHA-256 and a distinctive manual text marker
#
# The signatures are stored as hex so the scanner's own text cannot match the
# raw-byte check. Signatures are allowed only under fixtures/, where the
# authored BIOS-shaped fixture legitimately carries the discriminator; every
# other tracked path is rejected. The gate and its self-test are excluded by
# path because they contain the planted patterns.
#
# With no arguments the gate scans the tracked file list from git ls-files.
# With explicit path arguments it scans exactly those paths. A release tarball
# has no Git checkout, so the no-argument form prints a fixed SKIP line.
#
# Exit codes:
#   0  every path is clean, or no Git checkout is present (explicit SKIP)
#   1  a path is unreadable, or the first finding was found
#   2  malformed usage (an unknown option)
set -eu

SKIP_LINE='SKIP: private-content gate needs a Git checkout (NOT RUN)'

case "${1:-}" in
    -*) printf '%s\n' "Usage: $0 [path ...]" >&2; exit 2 ;;
esac

# The discriminator and ROM signature as contiguous lowercase hex. Keeping
# them here (and not as byte literals) means a scan of this file cannot match
# them even if the path exclusion is ever removed.
bios_signature='4e494e54454e444f'
rom_signature='ceed6666'

# The Epson S1C88 Core CPU Manual (MF658-05, 2001) PDF SHA-256. A tracked
# copy of the manual is rejected even when no readable marker survives.
manual_pdf_sha256='f0df7b30ca2e11b7a7c426f7e1faae5b51f15ef00f2be12e582888b8ad89cccf'

# A distinctive manual text marker ("No part of this material may be
# reproduced or duplicated") as lowercase hex. Extracted manual text is
# rejected even if it is not the PDF.
manual_text_marker='4e6f2070617274206f662074686973206d6174657269616c206d617920626520726570726f6475636564206f72206475706c696361746564'

# Split so the scanner does not contain the full marker it looks for.
marker_prefix='-----BEGIN '
marker_suffix='PRIVATE KEY-----'
private_key_marker="${marker_prefix}${marker_suffix}"

# Host-hash fallback: the repository ships no crypto code.
if command -v sha256sum >/dev/null 2>&1; then
    hash_cmd='sha256sum'
else
    hash_cmd='shasum -a 256'
fi

tmp=$(mktemp "${TMPDIR:-/tmp}/mb-private-content.XXXXXX")
hexfile=$(mktemp "${TMPDIR:-/tmp}/mb-private-hex.XXXXXX")
trap 'rm -f "$tmp" "$hexfile"' EXIT HUP INT TERM

if [ "$#" -gt 0 ]; then
    printf '%s\n' "$@" > "$tmp"
else
    if ! git rev-parse --git-dir >/dev/null 2>&1; then
        printf '%s\n' "$SKIP_LINE"
        exit 0
    fi
    git ls-files > "$tmp"
fi

while IFS= read -r path; do
    [ -n "$path" ] || continue
    case "$path" in
        tools/check-private-content.sh|tests/test_private_content.sh)
            continue
            ;;
    esac

    if [ ! -f "$path" ] || [ ! -r "$path" ]; then
        printf '%s\n' "FAIL: private-content gate cannot read $path" >&2
        exit 1
    fi

    if matches=$(grep -nF -e '/Users/' -e '/home/' -e 'C:\Users\' \
            -- "$path" 2>/dev/null); then
        printf '%s\n' \
            "FAIL: private-content gate found a private path in $path:" >&2
        printf '%s\n' "$matches" >&2
        exit 1
    fi

    # A specific file under the ignored local root is a private path, even
    # when it is relative. A bare `.local/` root (as in the declared ignore
    # rule) is not; this pattern requires a filename with an extension.
    if matches=$(grep -nE '\.local/[^[:space:]]*\.[A-Za-z0-9]+' \
            -- "$path" 2>/dev/null); then
        printf '%s\n' \
            "FAIL: private-content gate found a local private path in $path:" >&2
        printf '%s\n' "$matches" >&2
        exit 1
    fi

    file_hash=$($hash_cmd "$path" | awk '{print $1}')
    if [ "$file_hash" = "$manual_pdf_sha256" ]; then
        printf '%s\n' \
            "FAIL: private-content gate found a tracked copy of the manual PDF in $path" >&2
        exit 1
    fi

    # One hex dump per file serves both the manual-text scan and the
    # ROM/BIOS signature scan.
    od -An -v -tx1 -- "$path" | tr -d ' \011\012' > "$hexfile"

    if grep -q "$manual_text_marker" "$hexfile"; then
        printf '%s\n' \
            "FAIL: private-content gate found the manual text marker in $path" >&2
        exit 1
    fi

    case "$path" in
        fixtures/*)
            # The authored BIOS-shaped fixture legitimately carries the
            # discriminator; the manifest is the hash and license control.
            ;;
        *)
            if grep -qE "($bios_signature|$rom_signature)" "$hexfile"; then
                printf '%s\n' \
                    "FAIL: private-content gate found a ROM/BIOS signature in $path" >&2
                exit 1
            fi
            ;;
    esac

    if matches=$(grep -nF -e 'ghp_' -e 'github_pat_' -e 'AKIA' \
            -e "$private_key_marker" -- "$path" 2>/dev/null); then
        printf '%s\n' \
            "FAIL: private-content gate found a secret prefix in $path:" >&2
        printf '%s\n' "$matches" >&2
        exit 1
    fi
done < "$tmp"

printf '%s\n' \
    "PASS: private-content gate found no private paths, firmware signatures or secret prefixes"
