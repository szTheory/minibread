# Phase 7 PRC picture record

Counts-only LOCAL evidence for the PRC boot window, the retail title window
and the shipped-core handoff. No frame hash, private path, filename or title
is recorded here; the opaque img-NN IDs come from the private nomination map.
The evidence class is LOCAL: the runs use the owner-supplied stock BIOS and
retail cartridges through the local runner, not an integrated frontend.

The shipped core artifact hash is the one public artifact hash in this record:

```text
core_sha256=323120160865d5815fc761c9b2d00262d26d842b77e9055a8c70d3b4d3a08b44
```

## Boot screen window

The 16-frame stock-BIOS run covers the direct-LCD clear, the display
initialization, display-on at frame 13, the frame-14 art decode, the frame-15
window where the research places the copy-enable write, and the `$014A` clear,
and reaches the handoff at 427136
cycles (frame 15.38). The window is not pre-copy: it includes the copy-enable
frame and the handoff, so it can measure the whole pre-handoff picture path.
`copy_enabled_writes` counts mode writes with the copy/LCD bit set, which the
frame-tick sample alone would miss if the BIOS opened and cleared the gate
inside one frame.

| Field | Value |
|---|---|
| Evidence class | LOCAL |
| Frames sampled | 16 |
| Handoff reached | 1 |
| Handoff cycles | 427136 |
| Fault phase | game |
| Distinct boot-window hashes | 1 |
| Non-blank boot frames | 0 |
| Hashes differing from the blank control | 0 |
| PRC_MODE writes | 6 |
| PRC_MODE last | 0x00 (0) |
| PRC_RATE last | 0x07 (7) |
| PRC map base last | 0 |
| PRC sprite base last | 0 |
| Tilemap entries nonzero | 0 |
| PRC_MODE writes with copy enabled | 0 |
| OAM flag bytes with bit 6 set | 0 |
| OAM flag histogram, buckets 0-15 | 24,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 |
| Direct LCD command writes | 39 |
| Direct LCD data writes | 768 |
| Direct LCD out-of-range writes | 0 |
| Direct LCD unknown commands | 0 |
| Direct LCD display on | 1 |
| Boot gate | fail: distinct 1, lit 0, map entries nonzero 0, copy-enabled writes 0, out-of-range writes 0 |

The direct LCD command/data path is implemented and the real boot window now
exercises it: 39 command writes, a 768-byte data stream (96 bytes for each of
eight pages), zero out-of-range writes and display-on at frame 13. The
out-of-range count proves the 96-bytes-per-page store rather than inferring it
from the command listing. The observed data stream is a zero clear. The boot
art decoded at frame 14 lands in PRC tile RAM, not in the direct data port,
the tilemap has no nonzero entries, and the BIOS never writes a PRC_MODE value
with the copy bit set; the valid-cart path clears RAM and hands off at frame
15.38. The panel therefore stays blank in the real boot window. The non-blank
and distinct thresholds are not lowered. The authored direct-LCD unit case
proves the page/column mapping, the display gate, and two distinct non-blank
pre-handoff frames; it is not a firmware-derived golden. The real boot gate is
a non-blank boot-screen check over either the direct-LCD path or the PRC
map+copy path; it is not a PRC-path proof. The authored boot-shaped fixture
and `tests/test_prc_boot.c` are the PRC-path proof. The retail title remains
the acceptance signal.

## Title window

Each row runs the stock BIOS and one nominated full cartridge for 120 declared
frames. The handoff frame is 427136 / 27778 = 15; the distinct count is over
frames strictly after frame 15, so the boot window never contributes.

| ID | Handoff reached | Handoff cycles | Frames | Fault phase | Distinct post-handoff hashes | Last lit pixels | PRC_MODE writes | PRC_MODE last | PRC_RATE last | PRC map base last | PRC sprite base last | OAM bit 6 set | OAM histogram, buckets 0-15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| img-01 | 1 | 427136 | 120 | game | 21 | 0 | 10 | 0x00 (0) | 0x37 (55) | 0 | 0 | 0 | 24,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 |
| img-02 | 1 | 427136 | 120 | game | 23 | 1048 | 141 | 0x0E (14) | 0x01 (1) | 519136 | 32768 | 0 | 23,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0 |
| img-03 | 1 | 427136 | 120 | game | 21 | 0 | 11 | 0x00 (0) | 0x37 (55) | 0 | 0 | 0 | 24,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 |

The controls draw for part of the window and then disable the PRC; they are
reported without a pass requirement. The primary keeps the map, sprite and
copy stages enabled and produces a changing picture.

The img-02 OAM histogram is neutral for the OAM flag-bit position: its single
nonzero bucket is bucket 1 (`flags & 0x0F = 1`), no entry has the enable bit
(bit 3) set and no entry has bit 6 set. The authored probe S10-S13 is the
verifying evidence for the flag map; the retail histogram cannot confirm or
falsify it.

## Success criterion 4

```text
title_gate: pass (distinct_23 lit_1048)
```

The primary produces 23 distinct frame hashes after the handoff frame and a
non-blank last frame with 1048 lit pixels. The boot window is not counted
toward this total.

## Shipped core

The local dlopen host loads the private stock BIOS and the primary cartridge
through the core option and runs the declared handoff bound. The fixed
handoff line is the pass condition; the video callback count is evidence that
the shipped core delivered frames, never a substitute for the handoff line.

| Field | Value |
|---|---|
| Evidence class | LOCAL |
| Image | img-02 |
| Handoff reached | 1 |
| Handoff log lines | 1 |
| Video callbacks | 180 |
| Integrated frontend session | deferred to Phase 9 (HOST-02) |

The core artifact hash above is the artifact used for this run, rebuilt at the
commit that records it. `--libretro` compares the recorded value with the
artifact rebuilt at the current tree and fails on a mismatch, so a later core
change cannot leave this claim stale. Phase 7 records the shipped-core handoff
and the video-callback evidence. The integrated frontend session that shows
the boot screen and the moving picture is HOST-02 and is delivered in Phase 9,
not in Phase 7.

## Provenance

The pinned PRC values, the four recorded source disagreements and the v0.3
timing boundary are in docs/prc-provenance.md.
