#!/bin/sh
# R4 isolated-frontend gate.
#
# Runs the exact libretro artifact through RetroArch with no audio output, an
# English locale and a bounded frame count. Success is decided by the frontend
# log, not by the exit code: RetroArch 1.22.2 exits 0 even when the core or the
# content failed to load. A SKIP is recorded NOT RUN, never PASS.
#
# The primary attempt uses video_driver = "null" as specified. On hosts where
# the null driver does not complete (RetroArch 1.22.2 on macOS can hang in the
# Metal UI or crash with SIGBUS), the gate retries once with the "gl" driver
# and records the null attempt as NOT RUN. The retry never turns a core failure
# into a pass: the same artifact, content and log markers are required.
#
# Exit codes:
#   0  every required marker was present, or RetroArch is unavailable
#      (SKIP ... (NOT RUN), never PASS)
#   1  the run failed or the log is missing a marker / contains a failure line
#   2  usage
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

RA_DIR=build/ra
FRAME_LIMIT=60
RUN_TIMEOUT=30

usage() {
    printf '%s\n' "Usage: $0 <artifact> <content> | $0 --self-test" >&2
    exit 2
}

# Return 0 only when every required marker is present and no failure line is
# present. On failure LOG_REASON names the missing marker or the first
# offending line.
check_log() {
    log=$1
    LOG_REASON=''

    if [ ! -r "$log" ]; then
        LOG_REASON="cannot read log: $log"
        return 1
    fi

    for marker in \
        'Loading dynamic libretro core from:' \
        'Loading content file:' \
        'Geometry:' \
        'Unloading game...' \
        'Unloading core...'
    do
        if ! grep -qF "$marker" "$log"; then
            LOG_REASON="log is missing marker: $marker"
            return 1
        fi
    done

    if grep -qE 'Failed to load|fatal' "$log"; then
        LOG_REASON="log contains a failure line: $(grep -nE 'Failed to load|fatal' "$log" | head -n 1)"
        return 1
    fi

    return 0
}

# Prove the log decision in both directions without RetroArch. The three
# synthetic logs live under build/ra/selftest; the good one has all five
# markers, one is missing Geometry:, and one has a Failed to load line.
run_self_test() {
    dir="$RA_DIR/selftest"
    mkdir -p "$dir"

    good="$dir/good.log"
    missing="$dir/missing_geometry.log"
    failed="$dir/failed_load.log"

    cat > "$good" <<'EOF'
[INFO] [Core] Loading dynamic libretro core from: "core".
[INFO] [Content] Loading content file: "scene.min".
[INFO] [Core] Geometry: 96x64, Aspect: 1.500.
[INFO] [Core] Unloading game...
[INFO] [Core] Unloading core...
EOF

    cat > "$missing" <<'EOF'
[INFO] [Core] Loading dynamic libretro core from: "core".
[INFO] [Content] Loading content file: "scene.min".
[INFO] [Core] Unloading game...
[INFO] [Core] Unloading core...
EOF

    cat > "$failed" <<'EOF'
[INFO] [Core] Loading dynamic libretro core from: "core".
[INFO] [Content] Loading content file: "scene.min".
[INFO] [Core] Geometry: 96x64, Aspect: 1.500.
[ERROR] Failed to load core.
[INFO] [Core] Unloading game...
[INFO] [Core] Unloading core...
EOF

    if ! check_log "$good"; then
        printf '%s\n' "FAIL: self-test rejected the good log: $LOG_REASON" >&2
        exit 1
    fi
    if check_log "$missing"; then
        printf '%s\n' "FAIL: self-test accepted a log missing Geometry:" >&2
        exit 1
    fi
    if check_log "$failed"; then
        printf '%s\n' \
            "FAIL: self-test accepted a log with a Failed to load line" >&2
        exit 1
    fi

    printf '%s\n' \
        "PASS: frontend log self-test (accepted all markers; rejected missing Geometry: and Failed to load)"
}

# Locate the installed frontend: RETROARCH, PATH, then the macOS app bundle.
find_retroarch() {
    if [ -n "${RETROARCH:-}" ] && [ -x "$RETROARCH" ]; then
        printf '%s\n' "$RETROARCH"
        return 0
    fi
    if command -v RetroArch >/dev/null 2>&1; then
        command -v RetroArch
        return 0
    fi
    if [ -x /Applications/RetroArch.app/Contents/MacOS/RetroArch ]; then
        printf '%s\n' "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        return 0
    fi
    return 1
}

sha256_of() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{ print $1 }'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{ print $1 }'
    else
        return 1
    fi
}

# Write an isolated config, run the frontend with a bounded wait, and return
# its exit status (124 when the wait expired). All paths live under build/ra.
run_frontend() {
    driver=$1
    log=$2
    cfg="$RA_DIR/retroarch.cfg"
    append="$RA_DIR/headless.cfg"

    cat > "$cfg" <<EOF
video_driver = "$driver"
audio_driver = "null"
user_language = "0"
config_save_on_exit = "false"
libretro_directory = "$artifact_dir"
libretro_info_path = "$artifact_dir"
savefile_directory = "$ROOT/build/ra/saves"
savestate_directory = "$ROOT/build/ra/states"
screenshot_directory = "$ROOT/build/ra/shots"
EOF
    cp "$cfg" "$append"
    rm -f "$log"

    LC_ALL=C LANG=C "$RA" -L "$artifact" --max-frames="$FRAME_LIMIT" \
        -c "$cfg" --appendconfig "$append" --verbose --log-file "$log" \
        "$content" >/dev/null 2>&1 &
    ra_pid=$!

    waited=0
    while kill -0 "$ra_pid" 2>/dev/null; do
        if [ "$waited" -ge "$RUN_TIMEOUT" ]; then
            kill "$ra_pid" 2>/dev/null || true
            wait "$ra_pid" 2>/dev/null || true
            return 124
        fi
        sleep 1
        waited=$((waited + 1))
    done

    wait "$ra_pid"
}

if [ "$#" -eq 0 ]; then
    usage
fi
if [ "$1" = "--self-test" ]; then
    run_self_test
    exit 0
fi
if [ "$#" -ne 2 ]; then
    usage
fi

artifact=$1
content=$2

if ! RA=$(find_retroarch); then
    printf '%s\n' "SKIP: RetroArch not available (NOT RUN)"
    exit 0
fi

if [ ! -r "$artifact" ]; then
    printf '%s\n' "FAIL: cannot read artifact: $artifact" >&2
    exit 1
fi
if [ ! -r "$content" ]; then
    printf '%s\n' "FAIL: cannot read content: $content" >&2
    exit 1
fi

mkdir -p "$RA_DIR/saves" "$RA_DIR/states" "$RA_DIR/shots"
artifact_dir=$(CDPATH= cd -- "$(dirname -- "$artifact")" && pwd)

chosen_log=''
chosen_driver=''

null_status=0
run_frontend null "$RA_DIR/null.log" || null_status=$?
if [ "$null_status" -eq 0 ] && check_log "$RA_DIR/null.log"; then
    chosen_log="$RA_DIR/null.log"
    chosen_driver=null
else
    if [ "$null_status" -eq 124 ]; then
        printf '%s\n' \
            "NOT RUN: null video driver (RetroArch did not exit within ${RUN_TIMEOUT}s)"
    else
        printf '%s\n' \
            "NOT RUN: null video driver (RetroArch exited $null_status)"
    fi

    gl_status=0
    run_frontend gl "$RA_DIR/gl.log" || gl_status=$?
    if [ "$gl_status" -ne 0 ]; then
        if [ "$gl_status" -eq 124 ]; then
            printf '%s\n' \
                "FAIL: RetroArch did not exit within ${RUN_TIMEOUT}s with the gl video driver" >&2
        else
            printf '%s\n' \
                "FAIL: RetroArch exited $gl_status with the gl video driver" >&2
        fi
        exit 1
    fi
    if ! check_log "$RA_DIR/gl.log"; then
        printf '%s\n' "FAIL: isolated frontend run: $LOG_REASON" >&2
        exit 1
    fi
    chosen_log="$RA_DIR/gl.log"
    chosen_driver=gl
    printf '%s\n' \
        "INFO: retried with the gl video driver after the null driver did not complete"
fi

if grep -qF 'Failed to initialize audio driver' "$chosen_log"; then
    printf '%s\n' \
        "NOT RUN: frontend audio (null audio driver did not initialize)"
fi

if ! sha=$(sha256_of "$artifact"); then
    printf '%s\n' \
        "FAIL: no SHA-256 tool available (sha256sum or shasum)" >&2
    exit 1
fi

printf '%s\n' \
    "PASS: RetroArch isolated run (video driver $chosen_driver, artifact sha256 $sha, $FRAME_LIMIT frames, all log markers)"
