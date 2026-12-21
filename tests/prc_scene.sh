#!/bin/sh
# Runner-level PRC frame-hash checks.
#
# Proves the --frame-hashes stream at the runner boundary: one line per
# retained frame, strictly increasing frame indices from the first retained
# index, and an eight-digit lowercase hex hash on every line. It also proves
# that --frame-hashes without --frames is a usage refusal.
#
# POSIX sh with set -eu. Expected failures use the guarded if form so set -e
# does not abort on a nonzero runner exit.
set -eu
# Resolve the repository root without git so the suite runs from an unpacked
# release tarball.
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

hashes=build/prc-stream.hashes
json=build/prc-stream.json
rm -f "$hashes" "$json"

if build/minibread --cart fixtures/play_scene.min --frames 3 \
        --frame-hashes "$hashes" --json > "$json"; then
    retained=$(sed -n 's/.*"frame_hash_count": \([0-9][0-9]*\).*/\1/p' "$json")
    lines=$(wc -l < "$hashes" | tr -d ' ')
    if [ -n "$retained" ] && [ "$lines" -eq "$retained" ]; then
        pass "frame-hashes line count matches retained count ($retained)"
    else
        fail "frame-hashes line count $lines does not match retained count ${retained:-missing}"
    fi

    ok=1
    prev=-1
    while read -r tag index hash; do
        if [ "$tag" != "frame" ]; then
            ok=0
            break
        fi
        case "$index" in
        ''|*[!0-9]*)
            ok=0
            break
            ;;
        esac
        case "$hash" in
        [0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f])
            ;;
        *)
            ok=0
            break
            ;;
        esac
        if [ "$index" -le "$prev" ]; then
            ok=0
            break
        fi
        prev=$index
    done < "$hashes"
    if [ "$ok" -eq 1 ]; then
        pass "frame-hashes indices increase and hashes are eight lowercase hex digits"
    else
        fail "frame-hashes stream is malformed"
    fi
else
    fail "frame-hashes run exited nonzero"
fi

# --- --frame-hashes without --frames is a usage refusal, not an empty file. ---
msg=build/prc-stream-no-frames.err
rm -f build/prc-stream-no-frames.hashes "$msg"
if build/minibread --frame-hashes build/prc-stream-no-frames.hashes \
        > /dev/null 2> "$msg"; then
    fail "frame-hashes without frames was accepted"
else
    code=$?
    if [ "$code" -eq 2 ] &&
            grep -q 'frame-hashes requires --frames' "$msg"; then
        pass "frame-hashes without frames refused (exit 2)"
    else
        fail "frame-hashes without frames: exit $code or message wrong"
    fi
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' "FAIL: prc-scene suite had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' "PASS: prc-scene suite"
