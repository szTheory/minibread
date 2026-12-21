# Phase 6 handoff record

Counts-only `LOCAL` evidence for the stock-BIOS handoff, the first-game-code
bound and the IRQ-02 dispatch stub. No BIOS or ROM hash, path, filename or
title is recorded here; the opaque `img-NN` IDs come from the private Phase 4
nomination map. The shipped core hash is deferred to plan 06-07:

```text
core_sha256: deferred_to_06-07
```

## Stock-BIOS handoff

The executed stock BIOS reaches the cartridge handoff at `$2102` at 427,136
bus cycles. The observed state is:

| Field | Value |
|---|---|
| PC | 0x2102 |
| SP | 0x2000 |
| B | 0xFF (startup keypad, no key held) |
| A | 0xFF (RemainingPlays) |
| BR | 0x00 |
| HL | 0x0000 |
| SC | 0x80 |
| RAM 0x1000-0x1FFF | cleared |
| 0x2080 | 0x00 |
| 0x2081 | 0x07 |
| 0x2001 | 0x20 (cartridge type 0, retail) |

`SC=$80` is the observed stock handoff. `SC=$C0` is the declared fast-boot
state only and is never accepted as the stock value.

## First game-code bound

The declared bound is 5,000,000 bus cycles with a frame limit of at least
180. A budget or frame stop after the handoff is the expected bound, not a
fault.

| Image | Handoff reached | Cycles | State OK | Cartridge type | First game-code fault |
|---|---|---|---|---|---|
| img-01 | 1 | 427136 | 1 | 0 | none_within_bound |
| img-02 | 1 | 427136 | 1 | 0 | none_within_bound |
| img-03 | 1 | 427136 | 1 | 0 | none_within_bound |

Producers:

- `Handoff reached`, `Cycles`, `State OK` and `Cartridge type` are read from
  the runner report handoff object. `State OK` requires the declared stock
  fields, including `SC=$80` and cartridge type 0.
- `First game-code fault` is the report fault reason with its PC, code bank,
  opcode bytes and effective address when the stop is a game-phase fault. A
  budget or frame stop is recorded as `none_within_bound`.

## Success criterion 6

```text
criterion_6: not_met
criterion_6_reason: no_game_code_fault_within_bound
criterion_6_deferred_to: Phase 7
```

No game-code fault occurred within the declared bound, so the criterion is
recorded as not met and the picture path is deferred to Phase 7. A budget or
frame stop is never claimed as a game-code fault.

## IRQ-02 stock dispatch stub

| Field | Value |
|---|---|
| evidence_class | LOCAL |
| image_id | img-02 |
| irq_vectors_enabled | 1 |
| irq_slots_reached | 1 |
| ep_br_preserved | 1 |
| stock_stub_proven | 1 |

Producers:

- `irq_vectors_enabled` is the authored BIOS `$2024` enabled-bit count (the
  init writes `$2024=0x20`; the tracked fixture pins the operand offset).
- `irq_slots_reached` is the runner report `registers.a` pass value (`$A5`).
- `ep_br_preserved` is the runner report `registers.b` pass value (`$5A`).
- `stock_stub_proven` combines the runner exit status with those counts.

The stock proof runs the owner BIOS with an authored full cartridge whose
vector-0x16 slot records the observed EP/BR, clears the factor, and sets the
pass values. It never prints a private path, filename, hash or title.

When the private inputs are absent or the BIOS identity is not stock, the tool
records a fixed NOT RUN line instead of a pass:

```text
handoff: NOT RUN (private inputs absent or not stock)
stock_stub: NOT RUN (private inputs absent or not stock)
```
