#!/bin/sh
# Planted-fault suite.
#
# Proves the positive and negative checks have teeth: the clean witness passes,
# every planted cartridge stops with its exact reason and exit code, and a
# deliberate CPU arithmetic mutation (MB_TEST_MUTATE_ADD) makes the witness
# check red. Every case runs the runner with --json into a file under build/
# and validates that document through build/test_report; no case relies on
# grepping human output.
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

# --- Clean witness: exit 0, pass, marker 0xA5 in 44 cycles. ---
if run_expect "clean witness" 0 build/planted_clean.json \
        build/minibread --json; then
    if build/test_report build/planted_clean.json pass; then
        pass "clean witness (exit 0, pass, marker 0xA5, 44 cycles)"
    else
        fail "clean witness: report validation failed"
    fi
fi

# --- AUTO refuses a truncated full-shaped image as bad_size (CR-01). ---
# Truncating the tracked full fixture keeps its header at 0x2100 while
# dropping the exact retail size, so AUTO must refuse it before machine
# construction instead of failing with no machine-readable document.
dd if=fixtures/cart_layout_full.min of=build/auto_bad_size.min bs=1 \
    count=300000 2>/dev/null
if run_expect "auto full bad_size" 2 build/planted_auto_bad_size.json \
        build/minibread --boot authored --cart build/auto_bad_size.min \
        --cart-layout auto --json; then
    if grep -q '"status": "refused"' build/planted_auto_bad_size.json &&
            grep -q '"reason": "bad_size"' build/planted_auto_bad_size.json; then
        pass "auto full bad_size (exit 2, refused bad_size)"
    else
        fail "auto full bad_size: document is not a bad_size refusal"
    fi
fi

# --- A wrong-size BIOS is a boot refusal with a JSON document. ---
printf 'x' > build/wrong_size_bios.bin
if run_expect "wrong-size BIOS" 2 build/planted_bios_bad_size.json \
        build/minibread --boot stock --bios build/wrong_size_bios.bin \
        --cart fixtures/cart_layout_full.min --json; then
    if grep -q '"status": "refused"' build/planted_bios_bad_size.json &&
            grep -q '"reason": "bios_not_stock"' \
                build/planted_bios_bad_size.json &&
            grep -q '"result": "bad_size"' \
                build/planted_bios_bad_size.json &&
            grep -q '"size_ok": false' build/planted_bios_bad_size.json; then
        pass "wrong-size BIOS refused (exit 2, bad_size document)"
    else
        fail "wrong-size BIOS: document is not a bad_size refusal"
    fi
fi

# --- Unsupported opcode: exit 3, fault with both opcode bytes. ---
if run_expect "planted_unsupported" 3 build/planted_unsupported.json \
        build/minibread --json --cart fixtures/planted_unsupported.min; then
    if build/test_report build/planted_unsupported.json fault \
            unsupported_opcode; then
        pass "planted_unsupported (exit 3, fault unsupported_opcode)"
    else
        fail "planted_unsupported: report validation failed"
    fi
fi

# --- Illegal access: exit 3, fault at 0x2200 (8704). ---
if run_expect "planted_illegal_access" 3 build/planted_illegal_access.json \
        build/minibread --json --cart fixtures/planted_illegal_access.min; then
    if build/test_report build/planted_illegal_access.json fault \
            illegal_access --address 8704; then
        pass "planted_illegal_access (exit 3, fault illegal_access at 0x2200)"
    else
        fail "planted_illegal_access: report validation failed"
    fi
fi

# --- Marker write that faults in the same instruction: exit 3, fault at
# 0x21FE (8702). PUSH BA latches 0xA5 at the marker 0x21FF and then faults on
# the read-only 0x21FE; the latched marker must not turn this into a pass. ---
if run_expect "planted_marker_masked" 3 build/planted_marker_masked.json \
        build/minibread --json --cart fixtures/planted_marker_masked.min; then
    if build/test_report build/planted_marker_masked.json fault \
            illegal_access; then
        # test_report's address lookup finds the marker's address first, so
        # assert the fault address by its unique hex form. The value check
        # proves the marker latch happened without producing a pass.
        if grep -Eq '"address_hex": "0x21FE"' build/planted_marker_masked.json \
                && grep -Eq '"value": 165([,}])' build/planted_marker_masked.json; then
            pass "planted_marker_masked (exit 3, fault illegal_access at 0x21FE, marker latch not a pass)"
        else
            fail "planted_marker_masked: fault address or marker latch missing"
        fi
    else
        fail "planted_marker_masked: report validation failed"
    fi
fi

# --- Cycle budget: exit 3, fault at or after 40 cycles with --cycles 40. ---
if run_expect "planted_budget" 3 build/planted_budget.json \
        build/minibread --json --cart fixtures/planted_budget.min \
        --cycles 40; then
    if build/test_report build/planted_budget.json fault \
            cycle_budget_exhausted --min-cycles 40; then
        pass "planted_budget (exit 3, fault cycle_budget_exhausted >= 40)"
    else
        fail "planted_budget: report validation failed"
    fi
fi

# --- Wrong marker: exit 1, check_failure (not a fault). ---
if run_expect "planted_wrong_marker" 1 build/planted_wrong_marker.json \
        build/minibread --json --cart fixtures/planted_wrong_marker.min; then
    if build/test_report build/planted_wrong_marker.json check_failure; then
        pass "planted_wrong_marker (exit 1, check_failure)"
    else
        fail "planted_wrong_marker: report validation failed"
    fi
fi

# --- Mutant: the deliberate ADD A,#imm defect must be caught. ---
# The clean witness must fail as check_failure with marker 0x00, proving the
# positive checks are not vacuous.
if run_expect "mutant ADD defect" 1 build/planted_mutant.json \
        build/minibread-mutant --json; then
    if build/test_report build/planted_mutant.json check_failure; then
        if grep -Eq '"value": 0([,}])' build/planted_mutant.json; then
            pass "mutant ADD defect (exit 1, check_failure, marker 0x00)"
        else
            fail "mutant ADD defect: marker value is not 0x00"
        fi
    else
        fail "mutant ADD defect: report validation failed"
    fi
fi

# --- Phase 2: the four independent planted subsystem faults. ---
# Each planted image changes one subsystem. The planted expectation must
# pass, and the clean expectation (lit 4, audio peak 16384, readback 165)
# must be rejected, so the changed field check has teeth; the unchanged
# fields in the planted expectation prove the subsystems are independent.
planted_case() {
    case_label=$1
    fixture=$2
    lit=$3
    peak=$4
    readback=$5
    doc="build/planted_phase2_$case_label.json"
    if run_expect "$case_label" 0 "$doc" \
            build/minibread --cart "$fixture" \
            --input fixtures/play_input.txt --frames 6 --json; then
        if build/test_report "$doc" frames --frames 6 --lit-pixels "$lit" \
                --audio-samples 1837 --audio-peak "$peak" \
                --eeprom-readback "$readback"; then
            if report_expect_fail "$doc" frames --frames 6 --lit-pixels 4 \
                    --audio-samples 1837 --audio-peak 16384 \
                    --eeprom-readback 165; then
                pass "$case_label (exit 0, lit $lit, audio $peak, eeprom $readback; clean expectation rejected)"
            else
                fail "$case_label: clean expectation was accepted"
            fi
        else
            fail "$case_label: planted expectation rejected"
        fi
    fi
}

planted_case planted_display fixtures/planted_display.min 0 16384 165
planted_case planted_input fixtures/planted_input.min 2 16384 165
planted_case planted_audio fixtures/planted_audio.min 4 0 165
planted_case planted_eeprom fixtures/planted_eeprom.min 4 16384 90

# --- Phase 2: malformed input scripts each exit 2 at the runner boundary. ---
printf 'not a frame\n' > build/planted_bad_line.txt
printf '0 Z down\n' > build/planted_bad_button.txt
printf '0 A press\n' > build/planted_bad_state.txt
printf '5 A down\n4 A up\n' > build/planted_bad_order.txt
: > build/planted_bad_count.txt
count=0
while [ "$count" -lt 65 ]; do
    printf '0 A down\n' >> build/planted_bad_count.txt
    count=$((count + 1))
done

for bad in line button state order count; do
    if run_expect "malformed input: $bad" 2 "build/planted_bad_$bad.json" \
            build/minibread --cart fixtures/play_scene.min \
            --input "build/planted_bad_$bad.txt" --frames 6 --json; then
        pass "malformed input rejected: $bad (exit 2)"
    fi
done

# --- Phase 2: a malformed save is refused and left byte-identical. ---
before=$(cksum fixtures/malformed_save.bin)
if run_expect "malformed save" 2 build/planted_malformed_save.json \
        build/minibread --save fixtures/malformed_save.bin --json; then
    after=$(cksum fixtures/malformed_save.bin)
    if [ "$before" = "$after" ]; then
        pass "malformed save refused (exit 2, file unchanged)"
    else
        fail "malformed save: file changed after refusal"
    fi
fi

if [ "$failures" -ne 0 ]; then
    printf '%s\n' "FAIL: planted-fault suite had $failures failing case(s)" >&2
    exit 1
fi

printf '%s\n' "PASS: planted-fault suite"
