#!/bin/sh
# Runner-level play-scenario checks.
#
# Proves the Phase 2 authored scenario at the runner boundary: the clean
# pressed and released frames, determinism of the JSON/WAV/PPM artifacts, the
# fresh-process EEPROM readback, bounded refusal of a malformed save and of
# malformed input scripts, and the four independent planted faults. Every
# positive check runs through build/test_report; every planted case is also
# checked against the clean expectation so the field check has teeth.
#
# POSIX sh with set -eu. Expected failures use the guarded `if` form so set -e
# does not abort on a nonzero runner exit. Prints one PASS or FAIL line per
# case and exits 1 if any case fails.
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

# Run a command expected to exit with a specific code, capturing its JSON.
# The guarded form keeps set -e from aborting on the expected nonzero exit.
run_expect() {
    label=$1
    expected=$2
    json=$3
    shift 3
    if "$@" > "$json"; then
        actual=0
    else
        actual=$?
    fi
    if [ "$actual" -ne "$expected" ]; then
        fail "$label: runner exited $actual; expected $expected"
        return 1
    fi
    return 0
}

# Run build/test_report; return 0 only when the validator rejects the
# document. The caller decides whether a rejection is the expected outcome.
report_expect_fail() {
    if build/test_report "$@" >/dev/null 2>&1; then
        return 1
    fi
    return 0
}

mkdir -p build

# --- Clean pressed frame: frame 6, 2x2 block, tone, EEPROM readback. ---
if run_expect "clean frame 6" 0 build/play_clean6.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 6 --json; then
    if build/test_report build/play_clean6.json frames --frames 6 \
            --lit-pixels 4 --audio-samples 1837 --audio-peak 16384 \
            --eeprom-readback 165; then
        pass "clean frame 6 (lit 4, audio 1837/16384, eeprom readback 165)"
    else
        fail "clean frame 6: report validation failed"
    fi
fi

# --- Clean released frame: frame 12, 2 lit pixels, doubled audio. ---
if run_expect "clean frame 12" 0 build/play_clean12.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 12 --json; then
    if build/test_report build/play_clean12.json frames --frames 12 \
            --lit-pixels 2 --audio-samples 3675 --audio-peak 16384 \
            --eeprom-readback 165; then
        pass "clean frame 12 (lit 2, audio 3675/16384, eeprom readback 165)"
    else
        fail "clean frame 12: report validation failed"
    fi
fi

# --- Long frame run: --frames beyond the default cycle budget completes. ---
# The default 1,000,000-cycle budget only covers ~17 frames; without --cycles
# the runner must derive a budget from the frame limit.
if run_expect "long frame run" 0 build/play_frames60.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 60 --json; then
    if build/test_report build/play_frames60.json frames --frames 60 \
            --lit-pixels 2 --eeprom-readback 165; then
        pass "long frame run (--frames 60 derives a budget and reaches frame 60)"
    else
        fail "long frame run: report validation failed"
    fi
fi

# --- 72-frame audio window: a square wave, not a DC offset. ---
# The 6/12-frame cases are shorter than one 72-frame window, so they can only
# assert the peak. A 72-frame run closes exactly one window; a nonzero
# zero-crossing rate proves the PTM_C speaker line toggles, so a DC offset or a
# constant level cannot pass on peak alone.
if run_expect "clean window 72" 0 build/play_clean72.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 72 --json; then
    zcr=$(sed -n 's/.*"zcr": \([0-9][0-9]*\).*/\1/p' build/play_clean72.json |
        head -n 1)
    audible=$(sed -n 's/.*"audible_windows": \([0-9][0-9]*\).*/\1/p' \
        build/play_clean72.json | head -n 1)
    if [ -n "$zcr" ] && [ "$zcr" -gt 0 ] &&
            [ -n "$audible" ] && [ "$audible" -gt 0 ]; then
        pass "clean 72-frame window (zcr $zcr, audible $audible; DC offset rejected)"
    else
        fail "clean 72-frame window: zcr=${zcr:-missing} audible=${audible:-missing}"
    fi
fi

# --- Leading-zero --cycles is decimal, not octal (base 10 like --frames). ---
# Base-0 parsing read 0800 as invalid octal and rejected it; base 10 must
# accept it as 800 and stop at the cycle budget (status stopped, exit 3).
if run_expect "cycles leading zero" 3 build/play_cycles_leading_zero.json \
        build/minibread --cart fixtures/play_scene.min \
        --cycles 0800 --json; then
    if build/test_report build/play_cycles_leading_zero.json stopped \
            --min-cycles 800; then
        pass "cycles leading zero (0800 parses as decimal 800, not rejected octal)"
    else
        fail "cycles leading zero: report validation failed"
    fi
fi

# --- Determinism: two runs with separate artifacts are byte-identical. ---
rm -f build/play_det_a.save build/play_det_b.save
if run_expect "determinism run A" 0 build/play_det_a.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 6 \
        --save build/play_det_a.save --audio-out build/play_det_a.wav \
        --frame-out build/play_det_a.ppm --json; then
    if run_expect "determinism run B" 0 build/play_det_b.json \
            build/minibread --cart fixtures/play_scene.min \
            --input fixtures/play_input.txt --frames 6 \
            --save build/play_det_b.save --audio-out build/play_det_b.wav \
            --frame-out build/play_det_b.ppm --json; then
        if cmp -s build/play_det_a.json build/play_det_b.json \
                && cmp -s build/play_det_a.wav build/play_det_b.wav \
                && cmp -s build/play_det_a.ppm build/play_det_b.ppm; then
            pass "determinism (JSON, WAV and PPM byte-identical across two runs)"
        else
            fail "determinism: artifacts differ between two runs"
        fi
    fi
fi

# --- Fresh process: a second process loads the save and reads it back. ---
# The second process runs the read-only variant (state-init 0x03 at cartridge
# offset 0x103) so it performs zero EEPROM writes; the 0xA5 it reads and
# records can only come from the loaded container, not from its own write.
rm -f build/play_fresh.save
cp fixtures/play_scene.min build/play_scene_readonly.min
printf '\003' | dd of=build/play_scene_readonly.min bs=1 seek=259 conv=notrunc 2>/dev/null
if run_expect "fresh process run 1" 0 build/play_fresh_1.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --frames 12 \
        --save build/play_fresh.save --json; then
    if run_expect "fresh process run 2" 0 build/play_fresh_2.json \
            build/minibread --cart build/play_scene_readonly.min \
            --input fixtures/play_input.txt --frames 12 \
            --save build/play_fresh.save --json; then
        size=$(wc -c < build/play_fresh.save | tr -d ' ')
        if [ "$size" -eq 8206 ] \
                && build/test_report build/play_fresh_2.json frames \
                    --frames 12 --lit-pixels 2 --eeprom-writes 0 \
                    --eeprom-readback 165; then
            pass "fresh process (8206-byte container, read-only second process reads back 165 with zero writes)"
        else
            fail "fresh process: container size, zero writes or second readback wrong"
        fi
    fi
fi

# --- --frame-out without --frames is a usage error, not a black frame. ---
rm -f build/play_no_frames.ppm
if run_expect "frame-out without frames" 2 build/play_no_frames.json \
        build/minibread --cart fixtures/play_scene.min \
        --frame-out build/play_no_frames.ppm --json; then
    if [ ! -e build/play_no_frames.ppm ]; then
        pass "frame-out without frames rejected (exit 2, no artifact)"
    else
        fail "frame-out without frames: artifact was written"
    fi
fi

# --- --input without --frames is a usage error, not an ignored script. ---
if run_expect "input without frames" 2 build/play_no_frames_input.json \
        build/minibread --cart fixtures/play_scene.min \
        --input fixtures/play_input.txt --json; then
    pass "input without frames rejected (exit 2)"
fi

# --- Malformed save: exit 2 and the file is byte-identical afterwards. ---
before=$(cksum fixtures/malformed_save.bin)
if run_expect "malformed save" 2 build/play_malformed_save.json \
        build/minibread --save fixtures/malformed_save.bin --json; then
    after=$(cksum fixtures/malformed_save.bin)
    if [ "$before" = "$after" ]; then
        pass "malformed save refused (exit 2, file unchanged)"
    else
        fail "malformed save: file changed after refusal"
    fi
fi

# --- Malformed input scripts: each class exits 2 at the runner boundary. ---
printf 'not a frame\n' > build/play_bad_line.txt
printf '0 Z down\n' > build/play_bad_button.txt
printf '0 A press\n' > build/play_bad_state.txt
printf '5 A down\n4 A up\n' > build/play_bad_order.txt
: > build/play_bad_count.txt
count=0
while [ "$count" -lt 65 ]; do
    printf '0 A down\n' >> build/play_bad_count.txt
    count=$((count + 1))
done

for bad in line button state order count; do
    if run_expect "malformed input: $bad" 2 "build/play_bad_$bad.json" \
            build/minibread --cart fixtures/play_scene.min \
            --input "build/play_bad_$bad.txt" --frames 6 --json; then
        pass "malformed input rejected: $bad (exit 2)"
    fi
done

# --- Independence: one planted subsystem fault per case, other fields fixed. ---
independence_case() {
    case_label=$1
    fixture=$2
    lit=$3
    peak=$4
    readback=$5
    doc="build/play_indep_$case_label.json"
    if run_expect "independence $case_label" 0 "$doc" \
            build/minibread --cart "$fixture" \
            --input fixtures/play_input.txt --frames 6 --json; then
        if build/test_report "$doc" frames --frames 6 --lit-pixels "$lit" \
                --audio-samples 1837 --audio-peak "$peak" \
                --eeprom-readback "$readback"; then
            if report_expect_fail "$doc" frames --frames 6 --lit-pixels 4 \
                    --audio-samples 1837 --audio-peak 16384 \
                    --eeprom-readback 165; then
                pass "independence $case_label (lit $lit, audio $peak, eeprom $readback; clean expectation rejected)"
            else
                fail "independence $case_label: clean expectation was accepted"
            fi
        else
            fail "independence $case_label: planted expectation rejected"
        fi
    fi
}

independence_case display fixtures/planted_display.min 0 16384 165
independence_case input fixtures/planted_input.min 2 16384 165
independence_case audio fixtures/planted_audio.min 4 0 165
independence_case eeprom fixtures/planted_eeprom.min 4 16384 90

if [ "$failures" -ne 0 ]; then
    printf '%s\n' "FAIL: play-scenario suite had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' "PASS: play-scenario suite"
