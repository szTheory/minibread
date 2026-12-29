#!/bin/sh
# Deferred real-image gate for the owner's private inputs.
#
# This tool is local-only. It refuses to run when CI is set, checks the stock
# BIOS identity and the exactly-three-cartridge presence contract, runs the
# fast-boot diagnostic and the stock-BIOS first fault for each candidate, and
# writes every result under the configured private local root only.
#
# The tracked title-nomination record carries opaque IDs and fixed facts
# only. The ID-to-filename mapping and the BIOS hash stay under the local
# root and never enter a tracked file.
#
# Modes:
#   --check         presence, BIOS size and stock identity, exactly three carts
#   --full          the four per-candidate steps plus the record check
#   --record-check  reject private paths, file extensions, the firmware
#                   identity, a 64-hex hash and any non-ASCII byte
#
# Environment:
#   MINIBREAD_LOCAL_ROOT  private root (default .local)
#   MINIBREAD_RECORD      tracked nomination record
#                         (default docs/title-nomination.md)
#
# Exit codes:
#   0  the requested mode passed
#   2  CI refusal or usage
#   3  inputs missing, a non-stock BIOS identity, or a gate failure
set -eu

# Resolve the repository root without git so the tool also runs from an
# unpacked release tarball.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

# CI refusal first: a fixed line, exit 2, before any input read.
if [ -n "${CI:-}" ]; then
    printf '%s\n' "phase4-private-inputs: refusing to run in CI" >&2
    exit 2
fi

# Sorted bytewise order and ASCII-only comparison, independent of the host
# locale.
LC_ALL=C
export LC_ALL

local_root=${MINIBREAD_LOCAL_ROOT:-.local}
record=${MINIBREAD_RECORD:-docs/title-nomination.md}
evidence_dir=$local_root/evidence
map_file=$local_root/nomination-map.txt
bios_path=$local_root/bios/bios.min
carts_dir=$local_root/carts
runner=build/minibread
identity_cart=fixtures/cart_layout_full.min

# The cartridge discriminator as contiguous lowercase hex. Storing it as hex
# keeps the raw byte sequence out of this tracked file, exactly as the
# private-content gate requires.
discriminator_hex=4e494e54454e444f

usage() {
    printf 'Usage: %s --check | --full | --record-check | --help\n' \
        "${0##*/}"
    printf 'Checks the owner-supplied stock BIOS and three cartridges.\n'
    printf '  MINIBREAD_LOCAL_ROOT  private root (default .local)\n'
    printf '  MINIBREAD_RECORD      nomination record '
    printf '(default docs/title-nomination.md)\n'
}

# Run the runner and return its JSON on stdout. Every runner message is
# suppressed: only the fixed facts below may reach the caller.
run_runner() {
    "$runner" "$@" --json 2>/dev/null || true
}

# First quoted value for a top-level JSON key. sed only: this repository
# ships no JSON library and no jq.
field() {
    printf '%s\n' "$1" | sed -n "s/.*\"$2\": \"\([^\"]*\)\".*/\1/p" |
        head -n 1
}

# The bios_identity object is emitted on one line; extract its result and
# booleans from that line alone so no other field can be mistaken for one.
identity_line() {
    printf '%s\n' "$1" | sed -n '/"bios_identity":/p' | head -n 1
}

identity_result() {
    identity_line "$1" | sed -n 's/.*"result": "\([^"]*\)".*/\1/p'
}

identity_bool() {
    identity_line "$1" | sed -n "s/.*\"$2\": \(true\|false\).*/\1/p"
}

# Presence and identity checks shared by --check and --full.
check_presence() {
    bad=0

    if [ ! -f "$bios_path" ]; then
        printf '%s\n' "check: missing bios image" >&2
        bad=1
    else
        bios_size=$(wc -c < "$bios_path" | tr -d ' ')
        if [ "$bios_size" -ne 4096 ]; then
            printf 'check: bios size %s is not 4096 bytes\n' "$bios_size" >&2
            bad=1
        fi
    fi

    cart_count=0
    for path in "$carts_dir"/*.min; do
        [ -f "$path" ] || continue
        cart_count=$((cart_count + 1))
    done
    if [ "$cart_count" -ne 3 ]; then
        printf 'check: expected exactly 3 cartridges, found %d\n' \
            "$cart_count" >&2
        bad=1
    fi

    [ "$bad" -eq 0 ]
}

check_identity() {
    if [ ! -x "$runner" ]; then
        printf '%s\n' "check: runner is not built" >&2
        return 3
    fi

    # The tracked full fixture keeps the identity check independent of the
    # owner's cartridge layouts.
    json=$(run_runner --boot stock --bios "$bios_path" --cart "$identity_cart")
    result=$(identity_result "$json")
    if [ "$result" != "stock" ]; then
        size_ok=$(identity_bool "$json" size_ok)
        vector_ok=$(identity_bool "$json" vector_ok)
        nintendo_ok=$(identity_bool "$json" nintendo_ok)
        [ -n "$result" ] || result=unknown
        printf 'check: bios identity is not stock (result=%s size_ok=%s vector_ok=%s nintendo_ok=%s)\n' \
            "$result" "${size_ok:-false}" "${vector_ok:-false}" \
            "${nintendo_ok:-false}" >&2
        return 3
    fi

    return 0
}

mode_check() {
    if ! check_presence; then
        exit 3
    fi
    if ! check_identity; then
        exit 3
    fi
    printf '%s\n' "check: bios identity stock"
    printf '%s\n' "check: cartridges 3"
    printf '%s\n' "check: ok"
    exit 0
}

# Static header probe: the declared discriminator sits at header + 0xA4.
# A full image carries it at 0x2100 + 0xA4; a trimmed image at 0xA4.
has_discriminator() {
    hex=$(dd if="$1" bs=1 skip="$2" count=8 2>/dev/null |
        od -An -v -tx1 | tr -d ' \n')
    [ "$hex" = "$discriminator_hex" ]
}

# Static facts only, no game code. The save-slot count has no pinned header
# offset, so it stays unknown and is deferred to Phase 6.
inspect_candidate() {
    path=$1
    size_bytes=$(wc -c < "$path" | tr -d ' ')
    if [ "$size_bytes" -eq 524288 ]; then
        size_class=retail_512k
    else
        size_class=other
    fi

    layout=unknown
    header_offset=0
    if has_discriminator "$path" $((0x2100 + 0xA4)); then
        layout=full
        header_offset=$((0x2100))
    elif has_discriminator "$path" $((0xA4)); then
        layout=trimmed
        header_offset=0
    fi

    if [ "$layout" = "unknown" ]; then
        header_ok=no
        reset_shape=unknown
        irq_count=unknown
        return 0
    fi

    header_ok=yes
    slot_hex=$(dd if="$path" bs=1 skip=$((header_offset + 2)) count=6 \
        2>/dev/null | od -An -v -tx1 | tr -d ' \n')
    if [ "$slot_hex" = "000000000000" ]; then
        reset_shape=zero
    else
        reset_shape=nonzero
    fi

    # 26 six-byte IRQ slots at header + 0x08; count the slots with any
    # nonzero byte. Never print the bytes themselves.
    irq_count=$(dd if="$path" bs=1 skip=$((header_offset + 8)) count=156 \
        2>/dev/null | od -An -v -tx1 | awk '
        { for (i = 1; i <= NF; i++) { n++; if ($i != "00") seen[n] = 1 } }
        END {
            count = 0
            for (g = 0; g < 26; g++) {
                any = 0
                for (k = 1; k <= 6; k++) {
                    if ((g * 6 + k) in seen) any = 1
                }
                if (any) count++
            }
            print count
        }')
}

# Classify a JSON document. A missing or unparseable document is unreadable,
# never a silent success.
classify_run() {
    r_status=$(field "$1" status)
    r_reason=$(field "$1" reason)
    r_layout=$(field "$1" cart_layout)
    [ -n "$r_status" ] || r_status=unreadable
    [ -n "$r_reason" ] || r_reason=none
    [ -n "$r_layout" ] || r_layout=unknown
}

# Fast boot is the diagnostic exception: it loads a full cartridge with no
# BIOS. A header-at-zero image is retried once with the explicit trimmed
# layout, and the resolved layout is recorded.
run_candidate_fast() {
    path=$1
    json=$(run_runner --boot fast --cart "$path" --cart-layout auto)
    classify_run "$json"
    if [ "$r_status" = "refused" ] && [ "$r_reason" = "missing_header" ]; then
        json=$(run_runner --boot fast --cart "$path" --cart-layout trimmed)
        classify_run "$json"
    fi
    fast_status=$r_status
    fast_reason=$r_reason
    fast_layout=$r_layout

    if [ "$fast_status" = "refused" ]; then
        printf 'gate: fast run refused (%s)\n' "$fast_reason" >&2
        exit 3
    fi
}

# A stock run must report either a real first fault in the fixed set or the
# device-wait signal: a budget stop (status stopped, reason
# cycle_budget_exhausted) is the 5A exit, not a fault. A frame stop or any
# other reason still fails the gate, as does a missing or malformed report.
run_candidate_stock() {
    path=$1
    json=$(run_runner --boot stock --bios "$bios_path" --cart "$path" \
        --cart-layout auto)
    classify_run "$json"
    if [ "$r_status" = "refused" ] && [ "$r_reason" = "missing_header" ]; then
        json=$(run_runner --boot stock --bios "$bios_path" --cart "$path" \
            --cart-layout trimmed)
        classify_run "$json"
    fi
    stock_status=$r_status
    stock_reason=$r_reason
    stock_layout=$r_layout

    if [ "$stock_status" = "refused" ]; then
        printf 'gate: stock run refused (%s)\n' "$stock_reason" >&2
        exit 3
    fi
    case "$stock_status/$stock_reason" in
    fault/unsupported_opcode | fault/illegal_access)
        ;;
    stopped/cycle_budget_exhausted)
        ;;
    *)
        if [ "$stock_status" = "stopped" ] &&
                [ "$stock_reason" = "frames_elapsed" ]; then
            printf 'gate: a frame stop is not a nomination signal (%s)\n' \
                "$stock_reason" >&2
        elif [ "$stock_status" = "fault" ]; then
            printf 'gate: stock first fault is outside the fixed set (%s)\n' \
                "$stock_reason" >&2
        else
            printf 'gate: stock run is neither a fault nor a device wait (status=%s reason=%s)\n' \
                "$stock_status" "$stock_reason" >&2
        fi
        exit 3
        ;;
    esac
}

# Validate the tracked record. Every forbidden literal is built at runtime or
# stored as hex, so this tracked file never carries the values it rejects.
record_check() {
    if [ ! -f "$record" ] || [ ! -r "$record" ]; then
        printf '%s\n' "record: FAIL (missing)" >&2
        return 1
    fi

    users_prefix=$(printf '/%s/' 'Users')
    home_prefix=$(printf '/%s/' 'home')
    win_prefix=$(printf 'C:\\%s\\' 'Users')
    fw_string=$(printf '\116\111\116\124\105\116\104\117')
    fw_hex=4e494e54454e444f

    if grep -F -q -e "$users_prefix" -e "$home_prefix" -e "$win_prefix" \
            "$record"; then
        printf '%s\n' "record: FAIL (private absolute path)" >&2
        return 1
    fi
    if grep -F -q '.local/' "$record"; then
        printf '%s\n' "record: FAIL (private root)" >&2
        return 1
    fi
    if grep -Eq '\.(min|bin|rom|bios|sav|srm|eep)([^[:alnum:]_]|$)' \
            "$record"; then
        printf '%s\n' "record: FAIL (private file extension)" >&2
        return 1
    fi
    if grep -F -i -q -e "$fw_string" -e "$fw_hex" "$record"; then
        printf '%s\n' "record: FAIL (firmware identity)" >&2
        return 1
    fi
    if grep -Eq '[0-9a-fA-F]{64}' "$record"; then
        printf '%s\n' "record: FAIL (hash)" >&2
        return 1
    fi
    if od -An -v -tx1 "$record" | tr ' ' '\n' |
            grep -Eq '^(8[0-9a-f]|9[0-9a-f]|[a-f][0-9a-f])$'; then
        printf '%s\n' "record: FAIL (non-ASCII byte)" >&2
        return 1
    fi

    printf '%s\n' "record: ok"
    return 0
}

mode_record_check() {
    if record_check; then
        exit 0
    fi
    exit 3
}

mode_full() {
    if ! check_presence; then
        exit 3
    fi
    if ! check_identity; then
        exit 3
    fi

    mkdir -p "$evidence_dir"
    : > "$map_file"

    images=0
    for path in "$carts_dir"/*.min; do
        [ -f "$path" ] || continue
        images=$((images + 1))
        label=$(printf 'img-%02d' "$images")

        # The mapping is the only filename record and stays private.
        printf '%s\t%s\n' "$label" "${path##*/}" >> "$map_file"

        inspect_candidate "$path"
        run_candidate_fast "$path"
        run_candidate_stock "$path"

        {
            printf 'id: %s\n' "$label"
            printf 'size_bytes: %s\n' "$size_bytes"
            printf 'size_class: %s\n' "$size_class"
            printf 'header_ok: %s\n' "$header_ok"
            printf 'reset_slot_shape: %s\n' "$reset_shape"
            printf 'irq_slots_nonzero: %s\n' "$irq_count"
            printf 'layout: %s\n' "$layout"
            printf 'save_slots: unknown\n'
            printf 'fast_status: %s\n' "$fast_status"
            printf 'fast_first_fault: %s\n' "$fast_reason"
            printf 'stock_status: %s\n' "$stock_status"
            printf 'stock_first_fault: %s\n' "$stock_reason"
            printf 'bios_identity: stock\n'
        } > "$evidence_dir/$label.txt"

        printf '%s: layout=%s fast=%s reason=%s stock=%s reason=%s\n' \
            "$label" "$layout" "$fast_status" "$fast_reason" \
            "$stock_status" "$stock_reason"
    done

    # Local-only BIOS hash. The repository ships no crypto code, so use the
    # host tool with the same fallback as the fixture gate.
    if command -v sha256sum >/dev/null 2>&1; then
        bios_hash=$(sha256sum "$bios_path" | awk '{print $1}')
    else
        bios_hash=$(shasum -a 256 "$bios_path" | awk '{print $1}')
    fi
    printf '%s\n' "$bios_hash" > "$evidence_dir/bios.sha256"

    printf 'images: %d\n' "$images"
    printf '%s\n' "bios_identity: stock"

    if ! record_check; then
        exit 3
    fi
    exit 0
}

case "${1:-}" in
"")
    usage >&2
    exit 2
    ;;
--check)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_check
    ;;
--full)
    [ "$#" -eq 1 ] || { usage >&2; exit 2; }
    mode_full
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
