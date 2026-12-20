# Title nomination record

Phase 4 nominates one primary and two controls from the owner's private
corpus. Only opaque IDs and fixed facts appear here. The ID-to-filename
mapping stays in the private local root and is never tracked.

Facts are read statically from the cartridge header. The save-slot count has
no pinned header offset, so it is recorded as unknown and deferred to Phase 6.

## Candidates

| ID | Size class | Header OK | Reset-slot shape | IRQ slots nonzero | Layout | Save slots | Fast first fault | Stock first fault | Predicate axis | Nomination |
|----|------------|-----------|------------------|-------------------|--------|------------|------------------|-------------------|----------------|------------|
| img-01 | retail_512k | yes | nonzero | 22 | full | unknown (deferred to Phase 6) | unsupported_opcode | unsupported_opcode | IRQ slot count | control |
| img-02 | retail_512k | yes | nonzero | 26 | full | unknown (deferred to Phase 6) | unsupported_opcode | unsupported_opcode | IRQ slot count | primary |
| img-03 | retail_512k | yes | nonzero | 22 | full | unknown (deferred to Phase 6) | unsupported_opcode | unsupported_opcode | IRQ slot count | control |

## Nomination

Decision (2026-12-20): img-02 is the primary; img-01 and img-03 are controls.
The pinned axis is the IRQ slot count: the primary carries 26 nonzero slots and
both controls carry 22. Layout (all full), reset-slot shape (all nonzero) and
the first fault (all unsupported_opcode) do not discriminate, so the IRQ slot
count is the only static axis available. The save-slot count is unknown and is
not used.

- Phase 6 confirmation: at Phase 6 exit, from the first game-code fault.
- Phase 7 freeze: at Phase 7 start.
