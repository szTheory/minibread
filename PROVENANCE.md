# Provenance

MiniBread is original code. This file records where documented facts came
from and confirms that no third-party implementation was copied.

## Documented facts

Instruction encodings and bus-cycle counts implemented by the core are
derived from documented facts in the Epson S1C88 Core CPU Manual
(MF658-05, 2001). The "Cycle" column of section 4.3.3 is treated as a
bus-cycle count (section 3.1.1). The declared profile and its register
aliases are recorded in `include/minibread/profile.h` and
`fixtures/reset_witness.asm`.

No manual text or tables were copied into the source. The opcode and cycle
table at the top of `src/cpu.c` is an original summary written for MiniBread,
citing the manual sections each implemented mnemonic comes from.

## Behavior and structure review

PokeMini and SameBoy were read for behavior and structure only. No code was
copied from either project, and no implementation is derived from them
without a documented license and provenance review.

## Fixtures

Every fixture in `fixtures/` is original, synthetic and redistributable. The
images were authored for MiniBread and contain no proprietary firmware,
retail cartridge image or owner save. `fixtures/reset_witness_bytes.c` is a
byte-for-byte mirror of the tracked binaries, and `fixtures/reset_witness.asm`
is the reviewed documentation of record for every byte, address, mnemonic and
cycle.
