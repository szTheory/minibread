# MiniBread

MiniBread is an original portable C emulator project for the Nintendo
Pokémon Mini. The first milestone runs an original diagnostic on a named
machine profile and verifies its visible behavior. This repository
currently contains the project bootstrap.

Build with `make`. Run the unit, integration and planted-fault suites with
`make check` and `make planted-fault-check`, or run everything, including the
public-tree and core-purity gates, with `tools/check.sh` from a full Git
checkout.

v0.1 is Linux-only; macOS, Windows and Steam Deck claims are gated on the
Phase 3 release artifacts.

No firmware, commercial cartridge images, or personal saves are included.
See `PROVENANCE.md` for the source of documented facts and the fixture
provenance statement.
