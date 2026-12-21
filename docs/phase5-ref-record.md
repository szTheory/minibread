# Phase 5 REF and LOCAL evidence record

This tracked record is counts-only and identity-free. It carries no private
path, filename, hash, firmware identity or title. The owner inputs stay under
the ignored local root; the public claims table carries any shipped artifact
hash, so this record stays free of any 64-hex value.

## Evidence classes

- **SYN**: the manual-derived conformance suite. It is the CI gate and the only
  required oracle. It runs in `make cpu-smoke` and `make check`.
- **REF**: a sampled, pinned, black-box differential against MAME. It is a
  local-only cross-check, never the only oracle, and never part of CI. MAME and
  the minx core share lineage with PokeMini, so agreement is one signal, not two
  independent confirmations.
- **LOCAL**: counts-only results from the owner's private images. No identity
  leaves the local root. The class is linked to the shipped core artifact name
  when one is built; the public claims table carries the artifact hash.

The full REF sweep is deferred to v0.3. Phase 5 records one bounded sample.

## REF procedure

1. Build the comparator: `make build/test_isa`.
2. Run the CI-safe self-test: `sh tools/ref-differential.sh --self-test`.
3. Run the bounded differential: `sh tools/ref-differential.sh`.
4. Record only the pin and the counts. The script prints nothing else.

The self-test uses the tracked reference model, not MAME. It asserts a correct
KAT subset passes, builds two known-wrong MiniBread mutants (a corrupted
`ADD A,#imm` and an inverted not-taken bank update) and requires the
comparator to flag each, then checks three deliberately flipped expectations
(a wrong final register, cycle count and PC) to prove the field checks. The
differential refuses to run when `CI` is set, before any input read, and
exits 2.

## REF pin

- MAME 0.289 (Homebrew build; the build reports no commit hash).
- CPU core: minx (`src/devices/cpu/minx/minx.cpp`).
- Driver: pokemini (the driver source path is recorded locally, not here).
- Mechanism: `-debug -debugger none -autoboot_script`, one
  `cpu.debug:step()` per `emu.register_periodic` callback, state read at the
  top of the next callback.
- Reproducibility: MEDIUM. The version, core and driver are pinned; the exact
  source commit is not recorded, so a future MAME build must re-run the KAT.

## REF result

- Bounded case count: 6 register/code-only KAT vectors from the committed SYN
  baseline. The subset avoids the flat-map memory addresses that the pokemini
  driver does not decode, so no translation layer is added.
- Result: PASS. cases=6 pass=6 fail=0.
- Run date: 2026-12-20.
- Self-test: PASS. correct=pass mutants=2 flips=3.
- CI refusal: exit 2.

## REF NOT RUN conditions

The differential prints a fixed NOT RUN line and exits 0 when MAME is absent,
the local harness is missing, the local ROM set is missing, the KAT subset is
incomplete, MiniBread disagrees with the KAT, the wall-clock bound expires, or
the harness produces no result. A REF mismatch is printed as counts and is
recorded locally; it never blocks the phase. The manual-derived SYN suite stays
the gate in every case.

## Fallback (manual-only)

The whole-run fallback compares a per-frame logical-framebuffer CRC32 stream
for a fixed frame budget between MiniBread and a pinned reference.

- It can prove that the whole-run trajectory agrees at a frame boundary and
  catch a gross banking, decode or exception error that changes the picture.
- It cannot localize an instruction, and it cannot prove a flag-only or
  cycle-only bug.
- The runner has no per-frame hash stream today, so the fallback is
  manual-only. No new runner surface is added in this plan.

## LOCAL evidence class

The LOCAL results below are counts-only and identity-free. Opaque identifiers
(img-01, img-02, img-03) stand in for the owner's images. No path, filename,
hash or title is recorded.

## LOCAL result

Run date: 2026-12-20.

- Images run: 3 (opaque IDs img-01, img-02, img-03; img-02 is the selected
  title, img-01 and img-03 are controls).
- BIOS first fault class: cycle_budget_exhausted. The BIOS leg runs the real
  BIOS against the synthetic clean boot cart; this is a cycle-budget stop, not
  a proven device or IRQ wait.
- Title first fault class: cycle_budget_exhausted.
- Control first fault classes: cycle_budget_exhausted, cycle_budget_exhausted.
- Unsupported-opcode count: 0.
- Frames reached: 0 in the budget-limited run (the run stops on the cycle
  budget, not on a frame limit).
- Core artifact: build/libminibread.a (static library). Its hash is carried by
  the public claims table, not by this record.
- 5A exit evidence: the signal is the zero unsupported-opcode count on the
  BIOS, selected title and controls path. The observed stop class is
  cycle_budget_exhausted. A cycle-budget stop cannot distinguish a device/IRQ
  wait from an infinite loop, so this record does not claim a device wait: the
  named IRQ/device wait needs the Phase 6 interrupt controller. The CI-safe
  part of 5A is the authored delay-loop fixture, which stops inside the
  `0x0AB9`/`0x0ABA` loop under two budgets with no unsupported opcode.
