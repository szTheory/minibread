# ISA fact-table review

**Date:** 2026-12-20
**Scope:** `tools/isa/s1c88_spec.inc` (768 cells)
**Source:** Epson S1C88 Core CPU Manual, MF658-05 (2001), §4.3.3
(pp. 42-58) and Appendix A (pp. 195-197).

This note is the durable two-reader control for the fact table. The
mechanical control is the manual-PDF hash and text-marker scan in
`tools/check-private-content.sh`; this note records the human-readable
cross-check that the scan cannot perform.

## Method

- **Reader 1** transcribed the machine codes, byte lengths, max-mode bus
  cycles and flag effects from the §4.3.3 instruction list.
- **Reader 2** independently checked the sample below against the
  Appendix A operation code map and the detailed instruction pages. The
  second read did not consult Reader 1's row text first; a disagreement was
  resolved by the map plus detailed page over the instruction list, as the
  manual's own cross-references disagree in two places.

The two read passes were performed on the manual held under the ignored local
root named by `MINIBREAD_LOCAL_ROOT`; neither the PDF nor extracted text is
tracked. A second human reader is still recommended before the first public
release.

## Spot check (30 rows)

| Cell | Mnemonic and operands | Bytes | Max cycles | Flags | Manual | Result |
|------|-----------------------|-------|------------|-------|--------|--------|
| `0:00` | `ADD A,A` | 1 | 2 | N,V,C,Z | §4.3.3 p.67 | agree |
| `0:02` | `ADD A,#nn` | 2 | 2 | N,V,C,Z | §4.3.3 p.67 | agree |
| `0:03` | `ADD A,[HL]` | 1 | 2 | N,V,C,Z | §4.3.3 p.68 | agree |
| `0:04` | `ADD A,[BR:ll]` | 2 | 3 | N,V,C,Z | §4.3.3 p.67 | agree |
| `0:05` | `ADD A,[hhll]` | 3 | 4 | N,V,C,Z | §4.3.3 p.68 | agree |
| `0:08` | `ADC A,A` | 1 | 2 | N,V,C,Z | §4.3.3 p.60 | agree |
| `0:10` | `SUB A,A` | 1 | 2 | N,V,C,Z | §4.3.3 p.180 | agree |
| `0:20` | `AND A,A` | 1 | 2 | N,Z | §4.3.3 p.75 | agree |
| `0:30` | `CP A,A` | 1 | 2 | N,V,C,Z | §4.3.3 p.90 | agree |
| `0:40` | `LD A,A` | 1 | 1 | - | §4.3.3 p.115 | agree |
| `0:44` | `LD A,[BR:ll]` | 2 | 3 | - | §4.3.3 p.125 | agree |
| `0:45` | `LD A,[HL]` | 1 | 2 | - | §4.3.3 p.127 | agree |
| `0:78` | `LD [BR:ll],A` | 2 | 3 | - | §4.3.3 p.117 | agree |
| `0:B0` | `LD A,#nn` | 2 | 2 | - | §4.3.3 p.122 | agree |
| `0:B4` | `LD BR,#hh` | 2 | 2 | - | §4.3.3 p.122 | agree |
| `0:C4` | `LD BA,#mmnn` | 3 | 3 | - | §4.3.3 p.143 | agree |
| `0:D8` | `AND [BR:ll],#nn` | 3 | 5 | N,Z | map p.195; detail p.79 | agree; the list prints DB |
| `0:DB` | `CP [BR:ll],#nn` | 3 | 4 | N,V,C,Z | map p.195; detail p.95 | agree; the list's AND at DB is the D8/DB error |
| `0:DD` | `LD [BR:ll],#nn` | 3 | 4 | - | §4.3.3 p.124 | agree |
| `0:E7` | `JRS NZ,rr` | 2 | 2/2 | - | §4.3.3 p.113 | agree |
| `0:EC` | `JRL C,qqrr` | 3 | 3/3 | - | §4.3.3 p.111 | agree |
| `0:F0` | `CARS rr` | 2 | 5 | - | §4.3.3 p.86 | agree (max mode) |
| `0:F8` | `RET` | 1 | 4 | - | §4.3.3 p.161 | agree (max mode) |
| `0:FB` | `CALL [hhll]` | 3 | 8 | - | §4.3.3 p.83 | agree; high byte at hhll+1 |
| `CE:40` | `LD A,[IX+dd]` | 3 | 4 | - | §4.3.3 p.132 | agree |
| `CE:C4` | `LD NB,#bb` | 3 | 4 | - | §4.3.3 p.123 | agree |
| `CE:D8` | `MLT L,A` | 2 | 12 | N,Z | §4.3.3 p.147 | agree (MODEL1/3) |
| `CE:D9` | `DIV` | 2 | 13 | N,V,Z | §4.3.3 p.104 | agree (MODEL1/3) |
| `CF:00` | `ADD BA,BA` | 2 | 4 | N,V,C,Z | §4.3.3 p.71 | agree |
| `CF:6E` | `LD SP,#mmnn` | 4 | 4 | - | §4.3.3 p.144 | agree |
| `CF:E4` | `LD HL,BA` | 2 | 2 | - | §4.3.3 p.138 | agree |
| `CF:F8` | `LD BA,SP` | 2 | 2 | - | §4.3.3 p.138 | agree |
| `0:7C` | undefined | 1 | - | - | Appendix A p.195 | agree (Undefined Code Area) |
| `0:FE` | undefined | 1 | - | - | Appendix A p.195 | agree (Undefined Code Area) |
| `CE:64` | undefined | 1 | - | - | Appendix A p.196 | agree (Undefined Code Area) |
| `CF:FB` | undefined | 1 | - | - | Appendix A p.197 | agree (Undefined Code Area) |

## Corrections recorded during the second read

1. **D0-D7 were treated as undefined in the plan 05-01 seed.** The full
   read shows D0-D3 are `SUB` immediate forms and D4-D7 are `CP` immediate
   forms. They are now valid rows.
2. **DB was treated as undefined because the instruction list prints AND
   there.** The map and detailed page place `CP [BR:ll],#nn` at DB; the
   list's AND is the D8/DB cross-reference error. DB is now `CP`.
3. **DC, DE and DF were treated as undefined in the seed.** The full read
   shows DC is `BIT [BR:ll],#nn`, DE is `PACK` and DF is `UPCK`.
4. **The CE and CF maps have additional undefined blocks.** Every cell in
   the first-byte, CE and CF spaces now has exactly one row; the undefined
   blocks are recorded cell by cell rather than as a single range.
5. **The manual's 608 is recorded as its type count.** The cell count is
   derived by enumerating 768 cells; the report prints the derived
   `cells_valid` and `cells_undefined` counts rather than a hard-coded 608.

## Open item

A written legal opinion on the table's organization before the first public
release remains a release gate, as recorded in the phase research. This note
records the clean-room process; it is not legal advice.
