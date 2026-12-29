# Title nomination record

Phase 4 nominates one primary and two controls from the owner's private
corpus. Only opaque IDs and fixed facts appear here. The ID-to-filename
mapping stays in the private local root and is never tracked.

Facts are read statically from the cartridge header. The save-slot count has
no pinned header offset, so it is recorded as unknown and deferred to Phase 8.

## Candidates

| ID | Size class | Header OK | Reset-slot shape | IRQ slots nonzero | Layout | Save slots | Handoff | State OK | First game-code fault | Nomination |
|----|------------|-----------|------------------|-------------------|--------|------------|---------|----------|-----------------------|------------|
| img-01 | retail_512k | yes | nonzero | 22 | full | unknown (deferred to Phase 8) | reached | yes | none_within_bound | control |
| img-02 | retail_512k | yes | nonzero | 26 | full | unknown (deferred to Phase 8) | reached | yes | none_within_bound | primary |
| img-03 | retail_512k | yes | nonzero | 22 | full | unknown (deferred to Phase 8) | reached | yes | none_within_bound | control |

## Nomination

Decision (2026-12-20): img-02 is the primary; img-01 and img-03 are controls.
The pinned axis is the IRQ slot count: the primary carries 26 nonzero slots and
both controls carry 22. Layout (all full), reset-slot shape (all nonzero) and
the first fault do not discriminate, so the IRQ slot count is the only static
axis available. The save-slot count is unknown and is not used.

Phase 6 confirmation (2026-12-21): all three images reached the stock-BIOS
handoff at 427,136 bus cycles with the declared state, state_ok=1 and
cartridge type 0. No game-code fault occurred within the declared
5,000,000-cycle / 180-frame bound, so the first game-code fault class is
none_within_bound and success criterion 6 is not_met with deferred_to Phase 7.
The primary remains img-02 with img-01 and img-03 as controls. The save-slot
count stays unknown and is deferred to Phase 8. The title is frozen at
Phase 7 start.
