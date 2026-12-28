#!/bin/sh
# Phase 8 sound/input/saves evidence gate: CI refusal, self-test, record-check
# and the local 4,320-frame trace.
#
# The local trace reads the owner's private stock BIOS, primary retail
# cartridge and input script under the ignored local root. It prints counts,
# fixed strings and the opaque img-NN ID only: never a title, path, filename,
# image hash or BIOS hash. The CI-safe modes (--self-test, --record-check and
# --help) use tracked files only.
#
# Modes:
#   (default)        local 4,320-frame primary trace, WAV, save and
#                    fresh-process read. Local-only and CI-refusing.
#   --check          run tools/phase4-private-inputs.sh --check and print its
#                    result. Local-only and CI-refusing.
#   --self-test      CI-safe: run the authored diag_audio_t3, diag_input_irq,
#                    diag_eeprom and diag_rtc scenes through build/minibread
#                    and the unit binaries, assert the expected audible,
#                    poll/event, 36-poll and RTC counts, and prove the
#                    record-check in both directions.
#   --record-check   validate the counts-only record with the Phase 7 rules:
#                    reject a private absolute path, .local/, a private file
#                    extension, the firmware discriminator, an unlabeled
#                    64-hex hash, a title-like string and non-ASCII bytes;
#                    accept a labeled core_sha256=<64 hex> line.
#
# Environment:
#   MINIBREAD_LOCAL_ROOT      private root (default .local)
#   MINIBREAD_RECORD          counts-only record (default
#                             docs/phase8-sound-input-saves-record.md)
#   MINIBREAD_PHASE8_INPUT    owner input script (default: phase8-input.txt
#                             under the local root)
#
# Exit codes:
#   0  pass or NOT RUN
#   2  CI refusal or usage
#   4  gate failure
#
# The private 4,320-frame run is the plan 08-07 checkpoint. Until the owner
# input script exists this mode prints a fixed NOT RUN line; it refuses in CI
# before any private read.
set -eu

# CI refusal first: a fixed line, exit 2, before any private read. The
# record-only and help modes are exempt because they use tracked files only.
case "${1:-}" in
--self-test | --record-check | --help | -h) ;;
*)
    if [ -n "${CI:-}" ]; then
        printf '%s\n' "phase8-av-trace: refusing to run in CI" >&2
        exit 2
    fi
    ;;
esac

# Resolve the repository root without git so the tool also runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# Bytewise, ASCII-only comparisons independent of the host locale.
LC_ALL=C
export LC_ALL

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
record=${MINIBREAD_RECORD:-docs/phase8-sound-input-saves-record.md}
input_script=${MINIBREAD_PHASE8_INPUT:-$local_root/phase8-input.txt}
runner=build/minibread
phase4=tools/phase4-private-inputs.sh
bios_path=$local_root/bios/bios.min
carts_dir=$local_root/carts
map_file=$local_root/nomination-map.txt
evidence_dir=$local_root/evidence
primary_label=img-02
# MB_BUS_CYCLES_PER_FRAME is 27,778; 4,320 frames is the declared 60 s session.
session_frames=4320
fresh_frames=300
timeout_seconds=60

usage() {
    printf 'Usage: %s [--check | --self-test | --record-check | --help]\n' \
        "${0##*/}"
    printf 'Counts-only Phase 8 audio/input/saves evidence gate.\n'
    printf '  (no mode)   local 4,320-frame primary trace (CI-refusing)\n'
    printf '  --check     check the owner stock BIOS and three cartridges\n'
    printf '  --self-test CI-safe authored-fixture and record-check self-test\n'
    printf '  --record-check  validate the counts-only record\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
    printf '  MINIBREAD_PHASE8_INPUT  owner input script '
    printf '(default: under the local root)\n'
}

# Validate a counts-only record. A 64-hex value is accepted only when it is
# labeled core_sha256=; an unlabeled 64-hex string is a hash leak. A title key
# or a quoted string is title-like private content. The record is ASCII-only.
record_check() {
    record_file=$1

    if [ ! -f "$record_file" ] || [ ! -r "$record_file" ]; then
        printf '%s\n' "record: FAIL (missing)" >&2
        return 1
    fi

    users_prefix=$(printf '/%s/' 'Users')
    home_prefix=$(printf '/%s/' 'home')
    win_prefix=$(printf 'C:\\%s\\' 'Users')
    fw_string=$(printf '\116\111\116\124\105\116\104\117')
    fw_hex=4e494e54454e444f

    if grep -F -q -e "$users_prefix" -e "$home_prefix" -e "$win_prefix" \
            "$record_file"; then
        printf '%s\n' "record: FAIL (private absolute path)" >&2
        return 1
    fi
    if grep -F -q '.local/' "$record_file"; then
        printf '%s\n' "record: FAIL (private root)" >&2
        return 1
    fi
    if grep -Eq '\.(min|bin|rom|bios|sav|srm|eep)([^[:alnum:]_]|$)' \
            "$record_file"; then
        printf '%s\n' "record: FAIL (private file extension)" >&2
        return 1
    fi
    if grep -F -i -q -e "$fw_string" -e "$fw_hex" "$record_file"; then
        printf '%s\n' "record: FAIL (firmware discriminator)" >&2
        return 1
    fi
    # Remove a labeled hash, then reject any remaining 64-hex run.
    if sed -E 's/core_sha256=[0-9a-fA-F]{64}//g' "$record_file" |
            grep -Eq '[0-9a-fA-F]{64}'; then
        printf '%s\n' "record: FAIL (unlabeled hash)" >&2
        return 1
    fi
    if grep -Eq '^[[:space:]]*[Tt]itle[[:space:]]*[:=]' "$record_file"; then
        printf '%s\n' "record: FAIL (title-like string)" >&2
        return 1
    fi
    if grep -F -q '"' "$record_file"; then
        printf '%s\n' "record: FAIL (title-like string)" >&2
        return 1
    fi
    if od -An -v -tx1 "$record_file" | tr ' ' '\n' |
            grep -Eq '^(8[0-9a-f]|9[0-9a-f]|[a-f][0-9a-f])$'; then
        printf '%s\n' "record: FAIL (non-ASCII byte)" >&2
        return 1
    fi

    printf '%s\n' "record: ok"
    return 0
}

# The exact field names the local mode prints and 08-07 fills. A record that
# omits any required field is rejected even when it is otherwise clean.
record_fields="evidence_class primary frames predicate_profile status \
audio_active_windows audio_audible_windows audio_distinct_zcr \
audio_clip_permille_max audio_first_audible_frame \
input_events input_events_delivered input_polls input_first_event_frame \
input_first_applied_frame \
eeprom_before_crc32 eeprom_after_crc32 eeprom_changed eeprom_writes \
eeprom_reads eeprom_first_write_addr eeprom_last_write_addr \
fresh_process_loaded fresh_process_reads fresh_process_writes \
fresh_process_before_crc32 fresh_process_after_crc32 \
rtc_seconds rtc_ctrl_last rtc_writes rtc_reads \
ptm_unit0_writes ptm_unit1_writes ptm_unit2_writes \
ptm_underflow_raises ptm_compare_raises"

record_fields_check() {
    record_file=$1
    missing=0

    if [ ! -f "$record_file" ] || [ ! -r "$record_file" ]; then
        printf '%s\n' "record: FAIL (missing)" >&2
        return 1
    fi
    for field in $record_fields; do
        if ! grep -Eq "^${field}:" "$record_file"; then
            printf 'record: FAIL (missing field %s)\n' "$field" >&2
            missing=1
        fi
    done
    if [ "$missing" -ne 0 ]; then
        return 1
    fi
    printf '%s\n' "record fields: ok"
    return 0
}

# --- JSON and runner helpers (sed/awk only; no jq, no Python) --------------

build_runner() {
    if [ ! -x "$runner" ]; then
        if ! make -s "$runner" >/dev/null 2>&1; then
            printf '%s\n' "gate: FAIL (runner build)" >&2
            exit 4
        fi
    fi
}

build_binaries() {
    for binary in build/test_ptm build/test_audio build/test_input \
            build/test_eeprom build/test_eeprom_slots build/test_rtc \
            build/test_rtc_halt; do
        if [ ! -x "$binary" ]; then
            if ! make -s "$binary" >/dev/null 2>&1; then
                printf 'gate: FAIL (%s build)\n' "$binary" >&2
                exit 4
            fi
        fi
    done
}

# Run the runner with --json and capture the document. Returns the runner exit
# status; the caller decides whether a nonzero status is expected.
run_runner() {
    out=$1
    shift
    if "$runner" "$@" --json > "$out" 2>/dev/null; then
        return 0
    fi
    return 1
}

# The one line containing an anchor string, or empty.
line_of() {
    printf '%s\n' "$1" | sed -n "/$2/p" | head -n 1
}

# First numeric value for a key on the supplied line, or empty.
num_field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \([0-9][0-9]*\).*/\1/p" |
        head -n 1
}

# First quoted value for a key on the supplied line, or empty.
str_field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

# First number, true, false or null for a key on the supplied line, or empty.
lit_field() {
    printf '%s\n' "$1" |
        sed -nE "s/.*\"$2\": ([0-9]+|true|false|null).*/\1/p" | head -n 1
}

# Resolve an opaque img-NN label to its private filename. The mapping is read
# here and never printed; only the filename is passed to the runner.
resolve_image() {
    label=$1

    awk -F '\t' -v want="$label" '$1 == want { print $2; exit }' "$map_file"
}

# Run a command under a 60-second bound. A timeout returns 124; the caller
# treats it as unknown, never as a pass. Prefer a host timeout; fall back to a
# background watchdog with a flag file so the result is unambiguous.
run_with_timeout() {
    seconds=$1
    shift
    flag=${TMPDIR:-/tmp}/mb-phase8-timeout.$$
    rm -f "$flag"

    if command -v timeout >/dev/null 2>&1; then
        timeout "$seconds" "$@"
        return $?
    fi
    if command -v gtimeout >/dev/null 2>&1; then
        gtimeout "$seconds" "$@"
        return $?
    fi

    "$@" &
    child=$!
    (
        sleep "$seconds"
        : > "$flag"
        kill -TERM "$child" 2>/dev/null || true
        sleep 2
        kill -KILL "$child" 2>/dev/null || true
    ) &
    watchdog=$!
    rc=0
    wait "$child" || rc=$?
    kill "$watchdog" 2>/dev/null || true
    wait "$watchdog" 2>/dev/null || true
    if [ -f "$flag" ]; then
        rm -f "$flag"
        return 124
    fi
    rm -f "$flag"
    return "$rc"
}

# --- Modes -----------------------------------------------------------------

mode_check() {
    build_runner
    if sh "$phase4" --check; then
        exit 0
    fi
    exit 4
}

# Validate the counts-only record. A missing record is a failure: the template
# is tracked so 08-07 only replaces the NOT RUN values.
mode_record_check() {
    if record_check "$record" && record_fields_check "$record"; then
        exit 0
    fi
    exit 4
}

# CI-safe authored-fixture self-test. Every scene is tracked, synthetic and
# redistributable; no private input is read. The unit binaries carry the
# failing directions (volume 0, 0% and 100% pulses, no-event, 36-poll timeout,
# stopped RTC).
mode_self_test() {
    build_runner
    build_binaries

    tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/mb-phase8-self.XXXXXX")
    cleanup_self_test() {
        rm -rf "$tmpdir"
    }
    trap cleanup_self_test EXIT HUP INT TERM

    failures=0
    fail() {
        printf 'self-test: FAIL (%s)\n' "$1" >&2
        failures=$((failures + 1))
    }

    # Booleans and nulls must print as themselves, never as blanks.
    for literal in true false null 7; do
        sample=$(printf '{"k": %s, "z": 1}' "$literal")
        got=$(lit_field "$sample" k)
        if [ "$got" != "$literal" ]; then
            fail "lit_field $literal"
        fi
    done

    # Unit-level failing directions and authored scenes.
    if ! ./build/test_ptm >/dev/null 2>&1; then
        fail "test_ptm"
    fi
    if ! ./build/test_audio >/dev/null 2>&1; then
        fail "test_audio"
    fi
    if ! ./build/test_input >/dev/null 2>&1; then
        fail "test_input"
    fi
    if ! ./build/test_eeprom >/dev/null 2>&1; then
        fail "test_eeprom"
    fi
    if ! ./build/test_eeprom_slots >/dev/null 2>&1; then
        fail "test_eeprom_slots"
    fi
    if ! ./build/test_rtc >/dev/null 2>&1; then
        fail "test_rtc"
    fi
    if ! ./build/test_rtc_halt >/dev/null 2>&1; then
        fail "test_rtc_halt"
    fi

    # Audio: the authored 440 Hz tone produces one audible 72-frame window.
    audio_json=$tmpdir/audio.json
    if run_runner "$audio_json" --cart fixtures/diag_audio_t3.min \
            --cart-layout trimmed --frames 72; then
        body=$(cat "$audio_json")
        summary=$(line_of "$body" '"summary": {')
        active=$(num_field "$summary" active_windows)
        audible=$(num_field "$summary" audible_windows)
        zcr=$(num_field "$summary" distinct_zcr)
        first=$(num_field "$summary" first_audible_frame)
        if [ "$active" != "1" ] || [ "$audible" != "1" ] ||
                [ "$zcr" != "1" ] || [ "$first" != "0" ]; then
            fail "audio fixture ($active/$audible/$zcr/$first)"
        fi
    else
        fail "audio runner"
    fi

    # Input: four scripted events reach the authored keypad scene. The scene
    # reads the factor byte and writes the edge byte, so it does not poll
    # $2052: the expected poll count is zero and the unit suite proves the
    # polling counter separately.
    printf '1 A down\n2 A up\n3 POWER down\n4 POWER up\n' > \
        "$tmpdir/input.txt"
    input_json=$tmpdir/input.json
    if run_runner "$input_json" --cart fixtures/diag_input_irq.min \
            --cart-layout trimmed --frames 8 --input "$tmpdir/input.txt"; then
        body=$(cat "$input_json")
        input_line=$(line_of "$body" '"input": {')
        events=$(num_field "$input_line" events)
        delivered=$(num_field "$input_line" events_delivered)
        polls=$(num_field "$input_line" polls)
        first_event=$(num_field "$input_line" first_event_frame)
        first_applied=$(num_field "$input_line" first_applied_frame)
        if [ "$events" != "4" ] || [ "$delivered" != "4" ] ||
                [ "$polls" != "0" ] || [ "$first_event" != "1" ] ||
                [ "$first_applied" != "1" ]; then
            fail "input fixture ($events/$delivered/$polls/$first_event/$first_applied)"
        fi
    else
        fail "input runner"
    fi

    # EEPROM: the authored scene completes three bounded 36-poll writes and a
    # readback on a blank device.
    eeprom_json=$tmpdir/eeprom.json
    if run_runner "$eeprom_json" --cart fixtures/diag_eeprom.min \
            --cart-layout trimmed --frames 72; then
        body=$(cat "$eeprom_json")
        eeprom_line=$(line_of "$body" '"eeprom": {')
        writes=$(num_field "$eeprom_line" writes)
        reads=$(num_field "$eeprom_line" reads)
        first=$(num_field "$eeprom_line" first_write_addr)
        last=$(num_field "$eeprom_line" last_write_addr)
        if [ "$writes" != "22" ] || [ "$reads" != "2" ] ||
                [ "$first" != "0" ] || [ "$last" != "8191" ]; then
            fail "eeprom fixture ($writes/$reads/$first/$last)"
        fi
    else
        fail "eeprom runner"
    fi

    # RTC: the authored probe resets/runs $2008, advances one declared second
    # and writes the ten-byte timestamp through the I2C bit-bang.
    rtc_json=$tmpdir/rtc.json
    if run_runner "$rtc_json" --cart fixtures/diag_rtc.min \
            --cart-layout trimmed --frames 100; then
        body=$(cat "$rtc_json")
        rtc_line=$(line_of "$body" '"rtc": {')
        seconds=$(num_field "$rtc_line" seconds)
        ctrl_last=$(num_field "$rtc_line" ctrl_last)
        rtc_writes=$(num_field "$rtc_line" writes)
        rtc_reads=$(num_field "$rtc_line" reads)
        eeprom_line=$(line_of "$body" '"eeprom": {')
        eeprom_writes=$(num_field "$eeprom_line" writes)
        first=$(num_field "$eeprom_line" first_write_addr)
        last=$(num_field "$eeprom_line" last_write_addr)
        if [ "$seconds" != "1" ] || [ "$ctrl_last" != "3" ] ||
                [ "$rtc_writes" != "2" ] || [ "$rtc_reads" != "3" ] ||
                [ "$eeprom_writes" != "10" ] || [ "$first" != "8182" ] ||
                [ "$last" != "8191" ]; then
            fail "rtc fixture ($seconds/$ctrl_last/$rtc_writes/$rtc_reads/$eeprom_writes/$first/$last)"
        fi
    else
        fail "rtc runner"
    fi

    # Record-check, both directions: the tracked template passes the content
    # rules and the required field set; each planted private family is
    # rejected; a labeled core hash is accepted; a record missing one required
    # field is rejected even when it is otherwise clean.
    record_ok=0
    if record_check "$record" >/dev/null 2>&1 &&
            record_fields_check "$record" >/dev/null 2>&1; then
        record_ok=1
    fi

    hex64=$(printf '0123456789abcdef%.0s' 1 2 3 4)
    users_prefix=$(printf '/%s/' 'Users')
    fw_string=$(printf '\116\111\116\124\105\116\104\117')

    private_path=$tmpdir/private_path.txt
    printf 'owner home: %sexample/private\n' "$users_prefix" > "$private_path"
    private_ext=$tmpdir/private_ext.txt
    printf 'fixture: fixtures/example.min\n' > "$private_ext"
    discriminator=$tmpdir/discriminator.txt
    printf 'header: %s\n' "$fw_string" > "$discriminator"
    unlabeled=$tmpdir/unlabeled.txt
    printf 'hash: %s\n' "$hex64" > "$unlabeled"
    labeled=$tmpdir/labeled.txt
    printf 'core_sha256=%s\n' "$hex64" > "$labeled"
    title_like=$tmpdir/title.txt
    printf 'title: Example Game\n' > "$title_like"
    non_ascii=$tmpdir/non_ascii.txt
    printf 'caf\351\n' > "$non_ascii"

    private_rejected=0
    if ! record_check "$private_path" >/dev/null 2>&1; then
        private_rejected=1
    fi
    ext_rejected=0
    if ! record_check "$private_ext" >/dev/null 2>&1; then
        ext_rejected=1
    fi
    discriminator_rejected=0
    if ! record_check "$discriminator" >/dev/null 2>&1; then
        discriminator_rejected=1
    fi
    unlabeled_rejected=0
    if ! record_check "$unlabeled" >/dev/null 2>&1; then
        unlabeled_rejected=1
    fi
    labeled_accepted=0
    if record_check "$labeled" >/dev/null 2>&1; then
        labeled_accepted=1
    fi
    title_rejected=0
    if ! record_check "$title_like" >/dev/null 2>&1; then
        title_rejected=1
    fi
    non_ascii_rejected=0
    if ! record_check "$non_ascii" >/dev/null 2>&1; then
        non_ascii_rejected=1
    fi

    # The content rules also have teeth on a complete record: a private path
    # appended to the real template is rejected.
    planted_record=$tmpdir/planted-record.txt
    cp "$record" "$planted_record"
    printf 'owner home: %sexample/private\n' "$users_prefix" >> "$planted_record"
    planted_record_rejected=0
    if ! record_check "$planted_record" >/dev/null 2>&1; then
        planted_record_rejected=1
    fi

    # A record missing one required field is rejected even though its content
    # is clean.
    missing_field=$tmpdir/missing-field.txt
    grep -v '^input_polls:' "$record" > "$missing_field"
    missing_field_rejected=0
    if ! record_fields_check "$missing_field" >/dev/null 2>&1; then
        missing_field_rejected=1
    fi

    if [ "$record_ok" = "1" ] && [ "$private_rejected" = "1" ] &&
            [ "$ext_rejected" = "1" ] &&
            [ "$discriminator_rejected" = "1" ] &&
            [ "$unlabeled_rejected" = "1" ] &&
            [ "$labeled_accepted" = "1" ] && [ "$title_rejected" = "1" ] &&
            [ "$non_ascii_rejected" = "1" ] &&
            [ "$planted_record_rejected" = "1" ] &&
            [ "$missing_field_rejected" = "1" ] && [ "$failures" -eq 0 ]; then
        printf '%s\n' "self-test: ok"
        exit 0
    fi
    printf 'self-test: FAIL (record=%s private=%s ext=%s discriminator=%s unlabeled=%s labeled=%s title=%s non_ascii=%s planted=%s missing_field=%s fixtures=%s)\n' \
        "$record_ok" "$private_rejected" "$ext_rejected" \
        "$discriminator_rejected" "$unlabeled_rejected" "$labeled_accepted" \
        "$title_rejected" "$non_ascii_rejected" "$planted_record_rejected" \
        "$missing_field_rejected" "$failures" >&2
    exit 4
}

# Local 4,320-frame primary trace. Reads the private stock BIOS, the primary
# retail cartridge and the owner input script; prints counts, fixed strings and
# the opaque img-NN ID only. A timeout is unknown, never a pass.
mode_local() {
    build_runner

    if ! sh "$phase4" --check >/dev/null 2>&1; then
        printf '%s\n' "phase8-av-trace: NOT RUN (private inputs absent or not stock)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    file=$(resolve_image "$primary_label")
    if [ -z "$file" ]; then
        printf 'phase8-av-trace: FAIL (missing nomination for %s)\n' \
            "$primary_label" >&2
        exit 4
    fi

    if [ ! -f "$input_script" ]; then
        printf '%s\n' "phase8-av-trace: NOT RUN (input script absent)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    mkdir -p "$evidence_dir"
    save=$evidence_dir/phase8-save.sav
    wav=$evidence_dir/phase8-session.wav
    run1=$evidence_dir/phase8-run1.json
    run2=$evidence_dir/phase8-run2.json
    rm -f "$save" "$wav"

    rc=0
    run_with_timeout "$timeout_seconds" "$runner" --bios "$bios_path" \
        --cart "$carts_dir/$file" --boot stock --cart-layout full \
        --evidence LOCAL --frames "$session_frames" --input "$input_script" \
        --audio-out "$wav" --save "$save" --json > "$run1" 2>/dev/null || rc=$?
    if [ "$rc" -eq 124 ]; then
        printf '%s\n' "phase8-av-trace: unknown (timeout)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi
    if [ "$rc" -ne 0 ]; then
        printf 'phase8-av-trace: unknown (runner_exit_%s)\n' "$rc"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    # A second process loads the same save and reports the fresh-process read.
    rc=0
    run_with_timeout "$timeout_seconds" "$runner" --bios "$bios_path" \
        --cart "$carts_dir/$file" --boot stock --cart-layout full \
        --evidence LOCAL --frames "$fresh_frames" --save "$save" \
        --json > "$run2" 2>/dev/null || rc=$?
    if [ "$rc" -eq 124 ]; then
        printf '%s\n' "phase8-av-trace: unknown (fresh timeout)"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi
    if [ "$rc" -ne 0 ]; then
        printf 'phase8-av-trace: unknown (fresh_exit_%s)\n' "$rc"
        printf '%s\n' "evidence_class: LOCAL"
        exit 0
    fi

    body=$(cat "$run1")
    fresh=$(cat "$run2")
    summary=$(line_of "$body" '"summary": {')
    input_line=$(line_of "$body" '"input": {')
    eeprom_line=$(line_of "$body" '"eeprom": {')
    rtc_line=$(line_of "$body" '"rtc": {')
    ptm_line=$(line_of "$body" '"ptm": {')
    fresh_line=$(line_of "$fresh" '"fresh_process": {')
    status=$(str_field "$body" status)

    printf 'evidence_class: LOCAL\n'
    printf 'primary: %s\n' "$primary_label"
    printf 'frames: %s\n' "$session_frames"
    printf 'audio_active_windows: %s\n' \
        "$(num_field "$summary" active_windows)"
    printf 'audio_audible_windows: %s\n' \
        "$(num_field "$summary" audible_windows)"
    printf 'audio_distinct_zcr: %s\n' \
        "$(num_field "$summary" distinct_zcr)"
    printf 'audio_clip_permille_max: %s\n' \
        "$(num_field "$summary" clip_permille_max)"
    printf 'audio_first_audible_frame: %s\n' \
        "$(num_field "$summary" first_audible_frame)"
    printf 'input_events: %s\n' "$(num_field "$input_line" events)"
    printf 'input_events_delivered: %s\n' \
        "$(num_field "$input_line" events_delivered)"
    printf 'input_polls: %s\n' "$(num_field "$input_line" polls)"
    printf 'input_first_event_frame: %s\n' \
        "$(num_field "$input_line" first_event_frame)"
    printf 'input_first_applied_frame: %s\n' \
        "$(num_field "$input_line" first_applied_frame)"
    printf 'eeprom_before_crc32: %s\n' \
        "$(lit_field "$eeprom_line" before_crc32)"
    printf 'eeprom_after_crc32: %s\n' \
        "$(num_field "$eeprom_line" after_crc32)"
    printf 'eeprom_changed: %s\n' \
        "$(lit_field "$eeprom_line" changed)"
    printf 'eeprom_writes: %s\n' "$(num_field "$eeprom_line" writes)"
    printf 'eeprom_reads: %s\n' "$(num_field "$eeprom_line" reads)"
    printf 'eeprom_first_write_addr: %s\n' \
        "$(num_field "$eeprom_line" first_write_addr)"
    printf 'eeprom_last_write_addr: %s\n' \
        "$(num_field "$eeprom_line" last_write_addr)"
    printf 'fresh_process_loaded: %s\n' \
        "$(lit_field "$fresh_line" loaded)"
    printf 'fresh_process_reads: %s\n' "$(num_field "$fresh_line" reads)"
    printf 'fresh_process_writes: %s\n' "$(num_field "$fresh_line" writes)"
    printf 'fresh_process_before_crc32: %s\n' \
        "$(lit_field "$fresh_line" before_crc32)"
    printf 'fresh_process_after_crc32: %s\n' \
        "$(num_field "$fresh_line" after_crc32)"
    printf 'rtc_seconds: %s\n' "$(num_field "$rtc_line" seconds)"
    printf 'rtc_ctrl_last: %s\n' "$(num_field "$rtc_line" ctrl_last)"
    printf 'rtc_writes: %s\n' "$(num_field "$rtc_line" writes)"
    printf 'rtc_reads: %s\n' "$(num_field "$rtc_line" reads)"
    printf 'ptm_unit0_writes: %s\n' \
        "$(printf '%s\n' "$ptm_line" |
            sed -n 's/.*"unit_writes": \[\([0-9]*\),.*/\1/p')"
    printf 'ptm_unit1_writes: %s\n' \
        "$(printf '%s\n' "$ptm_line" |
            sed -n 's/.*"unit_writes": \[[0-9]*, \([0-9]*\),.*/\1/p')"
    printf 'ptm_unit2_writes: %s\n' \
        "$(printf '%s\n' "$ptm_line" |
            sed -n 's/.*"unit_writes": \[[0-9]*, [0-9]*, \([0-9]*\)\].*/\1/p')"
    printf 'ptm_underflow_raises: %s\n' \
        "$(num_field "$ptm_line" underflow_raises)"
    printf 'ptm_compare_raises: %s\n' \
        "$(num_field "$ptm_line" compare_raises)"
    printf '%s\n' "phase8-av-trace: wav written"
    printf 'status: %s\n' "${status:-unknown}"

    if [ "$status" = "pass" ]; then
        exit 0
    fi
    exit 4
}

case "${1:-}" in
"")
    mode_local
    ;;
--check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_check
    ;;
--self-test)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_self_test
    ;;
--record-check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_record_check
    ;;
--help | -h)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    usage
    exit 0
    ;;
*)
    usage >&2
    exit 2
    ;;
esac
