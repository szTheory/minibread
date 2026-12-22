# PRC provenance record (DISP-04)

This is the tracked, public record of the pinned Picture Rendering Controller
layout. Every value below is a **declared profile** value: a testable
assumption derived from the cited community reverse-engineering, not a vendor
fact and not a hardware-verified claim. No reference-emulator code or table was
copied; the renderer, the device and the fixtures are original project code.

This provenance record is public and contains no private path, private
filename, firmware discriminator, unlabeled hash or retail title; the
counts-only run record is `docs/phase7-prc-record.md`. The CI gate
`tools/phase7-prc-trace.sh --record-check` enforces that and rejects a planted
violation of each family.

## Pinned fact table

| Fact | Pinned value | Sources | Confidence | Verification |
|---|---|---|---|---|
| PRC_MODE bit 1 enables the map | 0x02 | stock BIOS write of 0x02 to 0x2080; pokemon-mini.net; pm-dev-docs | HIGH | boot trace and probe S2 |
| PRC_MODE bit 3 enables copy and LCD | 0x08 | stock BIOS OR 0x08 into 0x2080; both documentation pages | HIGH | boot trace and probe S0/S1 |
| PRC_MODE bit 2 enables sprites | 0x04 | logicplace display page; pokemon-mini.net | MEDIUM-HIGH | probe S4/S5 |
| PRC_MODE bit 0 inverts the map | 0x01 | logicplace display page; pokemon-mini.net | MEDIUM | probe S3 |
| PRC_MODE bits 5-4 select the map size | 0x30 | logicplace display page; pokemon-mini.net | MEDIUM-HIGH | probe S6-S8 |
| Scroll Y address | 0x2085 | pokemon-mini.net; pm-dev-docs registers; stock BIOS write range | MEDIUM-HIGH | boot trace and probe S6 |
| Scroll X address | 0x2086 | pokemon-mini.net; pm-dev-docs registers | MEDIUM-HIGH | boot trace and probe S6 |
| Sprite tile-graphic base | 0x2087-0x2089, 24-bit little-endian | pokemon-mini.net; pm-dev-docs registers | MEDIUM-HIGH | boot trace and probe S4 |
| OAM flag bits | bit 3 enable, bit 2 invert, bit 1 V-flip, bit 0 H-flip | Data Crystal; logicplace; pokemon-mini.net | HIGH | probe S10-S13; the retail histogram is neutral (no entry with the enable bit set) |
| Map storage order | row-major, map[row*width + col] | pokemon-mini.net; pm-dev-docs; the 12x16 address table | HIGH | probe S6 (a transposed map changes the hash) |
| Tile graphic order | column-major, eight bytes, LSB is the top pixel | both documentation pages | HIGH | existing tile-render unit case |
| Sprite tile order | mask/data top-left, mask/data bottom-left, then the right half | pokemon-mini.net; pm-dev-docs | HIGH | probe S4 |
| Sprite compositing | (dst & mask) or (data and not mask) | pokemon-mini.net; pm-dev-docs | HIGH | probe S5 |
| Sprite priority | painter order 23 down to 0, sprite 0 on top | all three sources | HIGH | probe S16 |
| Frame buffer | 0x1000-0x12FF, index (y/8)*96 + x, bit y%8 | both documentation pages; Data Crystal | HIGH | existing direct-copy unit case |
| Frame copy | eight pages of 96 columns, sequential | logicplace frame-copy description | HIGH | direct-copy unit case and probe S1 |
| Direct LCD command/data port | 0x20FE command, 0x20FF data; page 0xB0-0xB7, column upper 0x10 and lower 0x00, 96 data bytes per page | stock BIOS write trace (local) | HIGH for the observed sequence | direct LCD unit case and the local boot trace |
| Copy gate | a clear bit 3 disables rendering and copy; the logical frame persists | both documentation pages, one self-marked unconfirmed | MEDIUM | probe S0/S1 and the boot-shaped fixture |
| Sprite clipping | per pixel at every screen edge | pokemon-mini.net; per-pixel emulator behavior | MEDIUM | probe S14/S15 |
| Bus steal shares | 67.7 percent and 16.9 percent | pm-dev-docs timing table | LOW-MEDIUM | deferred to v0.3 |

## Remaining source disagreements

Four disagreements remain in the cited documentation. Each is pinned to one
decision and measured, never silently resolved.

1. **OAM flag bit positions.** The pm-dev-docs PM_PRC table places
   enable/invert/V-flip/H-flip under bits 6/5/4/3 and the 8-bit tile index
   under bit 7. Data Crystal, logicplace and pokemon-mini.net place the flags
   at 3/2/1/0. The PM_PRC table is visibly misaligned: an 8-bit index cannot
   live under bit 7. Pinned decision: bits 3/2/1/0. Measured by probe S10-S13
   (S13: bit 6 alone draws nothing). The retail OAM histogram is neutral for
   the bit position: the primary title's histogram has no entry with the
   enable bit set under either table, so it can neither confirm nor falsify
   the pin.

2. **Scroll Y address.** The logicplace LCD controller page lists X 0x2086 and
   Y 0x2087. Every other source and the stock BIOS write range say Y 0x2085
   and X 0x2086. Pinned decision: the majority, Y 0x2085 and X 0x2086. The
   0x2087 byte is the low byte of the sprite base. Measured by the boot trace
   and probe S6.

3. **Whether bit 3 gates rendering as well as copy.** Both documentation pages
   say it does; one marks the claim unconfirmed. Pinned decision: bit 3 gates
   the whole render and copy, and the logical frame persists when it is clear.
   Proven in both directions by probe S0 (gate closed, marker invisible) and
   S1 (gate open, marker visible), and by the boot-shaped fixture.

4. **Sprite clipping at the right and bottom edges.** One page states a coarse
   rule that draws a sprite only when 0 < x < 96 and 0 < y < 64; that would
   drop a right-edge partial. The page is self-marked inferred and
   unconfirmed. Pinned decision: per-pixel clipping. Probe S15 keeps the
   right-edge partial that the coarse rule would drop, and S14 proves raw X 0
   is fully off the left edge.

## Direct LCD command path

The stock BIOS drives the panel through a SED1565-style command/data port at
0x20FE (command) and 0x20FF (data) before the PRC copy gate is ever enabled.
A local trace of the stock BIOS write stream observed this command set in the
pre-handoff window:

| Command | Meaning | Data writes observed |
|---|---|---|
| 0xE3 | NOP | 0 |
| 0xB0-0xB7 | set page 0-7 | 0 |
| 0x10 | set column upper nibble 0 | 0 |
| 0x00 | set column lower nibble 0 | 96 per page |
| 0x81 0x1F | electronic volume | 0 |
| 0xA4 | display all points normal | 0 |
| 0xAD 0x02 | static indicator | 0 |
| 0xEE | end read-modify-write | 0 |
| 0x40 | display start line 0 | 0 |
| 0xA2 | LCD bias 1/9 | 0 |
| 0xA0 | ADC select normal | 0 |
| 0xC0 | common scan normal | 0 |
| 0xA6 | normal display | 0 |
| 0x2F | power control all on | 0 |
| 0xAF | display on (frame 13) | 0 |

The observed data stream is 768 zero bytes, 96 per page, covering the 96x64
panel from column 0. The boot art decoded at frame 14 lands in the PRC tile
RAM, not in the direct data port, and the map has no nonzero entries; the
valid-cart path clears RAM and hands off at frame 15.38. The direct path is
implemented and proven by the authored unit case, but the real boot window is a
zero clear and stays blank. The non-blank and distinct boot thresholds are not
lowered.

The real boot gate is a non-blank boot-screen check over either the direct-LCD
path or the PRC map+copy path. It is not a PRC-path proof: the authored
boot-shaped fixture and `tests/test_prc_boot.c` are the PRC-path proof. The
gate's `copy_enabled_writes` and `map_nonzero` counts report which path the
observed window actually exercised.

## Timing boundary

Frame-accurate rendering proves the stage order, the PRC_MODE gating, tile and
sprite addressing, the scroll clamp, the sprite compositor and priority, the
0x300-byte mapping, and that a cartridge produces a changing picture after the
handoff. It does **not** prove:

- the 67.7 percent and 16.9 percent bus-steal shares, and therefore whether a
  title that depends on the PRC stalling the CPU at a specific time behaves
  correctly;
- the frame-divider gating on PRC_RATE bits 3-1 and the resulting reduced
  output rate;
- the 0x208A line counter and its FR-driven panel refresh;
- visual correctness on hardware. Real firmware execution on this emulator is
  reference-class with a stock boot mode, never hardware evidence.

The declared 27,778 bus cycles per frame is about 0.14 percent below the
community 27,817 bus-cycle frame. Over 120 frames that is roughly 4,700
cycles, far below one frame: harmless for the frame-hash criterion, not a
timing claim. Bus-steal and frame-divider fidelity are deferred to v0.3.

## Producers

| Observation | Producer | Evidence class |
|---|---|---|
| Pinned values and confidence | this record | tracked |
| Boot-shaped non-blank frame and stable hash | the authored boot-shaped fixture and its unit case | tracked |
| Per-scene hashes for every pinned behaviour | the authored bit-probe and its unit case | tracked |
| Planted one-byte failing direction | the planted probe variant | tracked |
| Direct LCD command set and counts | the direct LCD unit case and the local boot trace | tracked plus LOCAL |
| Stock boot screen and retail title window | the local counts-only trace | LOCAL |

The stock boot screen is sampled only by the local trace in the next plan. The
tracked boot-shaped fixture proves the mechanism; it is not a firmware-derived
golden.
