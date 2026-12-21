# Local Sweep

`tools/sweep-local.sh` is the local-only cartridge sweep. It walks the
owner's private corpus one image at a time through the fast-boot diagnostic
and reports opaque outcome counts and per-image first faults. It is never
part of CI, `make check`, `make check-fast` or `tools/check.sh`.

## Contract

The sweep refuses to run when `CI` is set. The check is the first statement
after the repository root is resolved: a fixed refusal line goes to stderr
and the process exits 2 before any directory is read. A CI run therefore
never touches the private corpus.

The corpus root is `$MINIBREAD_SWEEP_DIR`, defaulting to `$local_root/carts`,
where `$local_root` is the ignored local root. Only `*.min` files are
considered, in `LC_ALL=C` sorted filename order. The sweep emits opaque
sequential identifiers `img-01`, `img-02`, ... in that order.

The mapping file is `$MINIBREAD_SWEEP_MAP`, defaulting to
`$local_root/sweep-map.txt`. It is the only place a filename is written, it is
rewritten on every non-empty run, and it is never tracked. An empty or
missing corpus exits before truncation, so a mapping from an earlier run is
left in place. The per-image JSON documents are written beside it, in
`${MINIBREAD_SWEEP_MAP%/*}`, so a fixture map under `build/sweep-fixture/`
writes `build/sweep-fixture/img-NN.json`.

The output carries no hash, path, filename or title. Each image produces
one opaque line:

- `img-NN: loads first_fault=<reason> pc=<n> cycles=<n>`
- `img-NN: refused(<reason>)`

A refused image still produces a parseable JSON document with
`"status": "refused"` and a fixed reason, so the sweep classifies by the
document rather than by the exit code alone. A missing or unparseable
document is reported as `refused(unreadable)`.

The summary reports `images:`, `loads:`, one `refused(<reason>):` line per
reason seen, and `faults:` (loaded images that stopped with a fault). An
empty or missing corpus prints `images: 0` and `loads: 0` and exits 0. The
sweep never creates `.local/`; the owner owns that root.

## Fast boot is a diagnostic

The sweep drives `build/minibread --boot fast --cart-layout auto`. Fast boot
is a labelled diagnostic: it may load a full cartridge without a stock BIOS,
so it is a smoke signal, never acceptance evidence. A sweep result does not
satisfy a stock-boot or playable claim.

## Running it

```sh
make sweep-local
```

or directly:

```sh
tools/sweep-local.sh
```

Both read the default corpus. Override the paths for a fixture run:

```sh
MINIBREAD_SWEEP_DIR=build/sweep-fixture/carts \
MINIBREAD_SWEEP_MAP=build/sweep-fixture/map.txt \
    tools/sweep-local.sh
```

Exit codes are 0 for a completed sweep (including an empty corpus) and 2
for a CI refusal, an unknown argument or a missing mapping directory. The
self-test is `sh tests/sweep_local.sh`.

## Privacy boundary

The corpus, the mapping and the JSON scratch documents live under the
configured local root, never under tracked source. The tool is POSIX `sh`
with no `jq`, Python or package install, and it is local-only by design.
