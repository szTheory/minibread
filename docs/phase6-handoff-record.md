# Phase 6 handoff record

Counts-only `LOCAL` evidence for the stock-BIOS handoff and the IRQ-02
dispatch stub. No BIOS or ROM hash, path, filename or title is recorded here;
the opaque `img-NN` IDs come from the private Phase 4 nomination map.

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

- `irq_vectors_enabled` is the authored BIOS's `$2024` enabled-bit count (the
  init writes `$2024=0x20`; the tracked fixture pins the operand offset).
- `irq_slots_reached` is the runner report's `registers.a` pass value (`$A5`).
- `ep_br_preserved` is the runner report's `registers.b` pass value (`$5A`).
- `stock_stub_proven` combines the runner exit status with those counts.

The stock proof runs the owner BIOS with an authored full cartridge whose
vector-0x16 slot records the observed EP/BR, clears the factor, and sets the
pass values. It never prints a private path, filename, hash or title.

When the private inputs are absent or the BIOS identity is not stock, the tool
records a fixed NOT RUN line instead of a pass:

```text
stock_stub: NOT RUN (private inputs absent or not stock)
```
