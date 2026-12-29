# Fixture manifest

`fixtures/manifest.json` is the tracked authority for every fixture's
provenance and license. `tools/check-fixtures.sh` validates it and
`tests/test_fixtures.sh` proves the failing direction.

## Schema

The manifest is line-oriented JSON: a `[` line, one object per line, and a `]`
line. Each object has exactly three keys, in this order and spacing:

```json
{"path": "fixtures/<name>", "sha256": "<64 lowercase hex>", "license": "<SPDX id>"}
```

- `path` is relative to the repository root and must start with `fixtures/`.
- `sha256` is the SHA-256 of the file's bytes, generated with `sha256sum` or
  `shasum -a 256`; never hand-write it.
- `license` must be one of the allowlisted SPDX identifiers below.

`fixtures/manifest.json` and any `fixtures/*manifest*` path are excluded from
both the inventory and the row requirement, because the manifest cannot carry
a stable self-referential hash.

## SPDX allowlist

- `CC0-1.0`
- `MIT`
- `0BSD`
- `CC-BY-4.0`

Every original authored fixture uses `CC0-1.0`.

## Size cap

Each fixture is capped at 1,048,576 bytes (1 MiB). A larger fixture fails the
gate; keep large synthetic images sparse or generate them at build time.

## Adding a fixture

A new tracked fixture needs all of the following before it can pass
`tools/check.sh`:

1. A row in `fixtures/manifest.json` with the generated SHA-256 and an
   allowlisted license.
2. A provenance comment in the file (or its same-named `_bytes.c` mirror)
   naming the authoring source and stating that it contains no firmware,
   retail cartridge data or owner save.
3. A same-named `_bytes.c` mirror when a C test consumes the bytes, compared
   byte-for-byte by the test.

Private firmware, retail images and owner saves stay under `.local/` and are
never tracked. The extension ignores in `.gitignore` cover ROM/BIOS/save
extensions; `fixtures/` is re-included explicitly so an authored fixture can
never be hidden by an ignore rule. `tests/` is not re-included: it carries no
private-extension fixture, so a stray ROM or save cannot hide there.

## Gates

- `tools/check-fixtures.sh [manifest-path]` validates one row per tracked
  fixture, the hash, the license allowlist and the size cap. In a release
  tarball (no Git checkout) it prints an explicit SKIP line for the inventory
  comparison.
- `tests/test_fixtures.sh` builds a good manifest and four bad ones under
  `build/` and requires only the good one to pass.
