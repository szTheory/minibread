# Releasing MiniBread

MiniBread follows the release DNA used across the szTheory emulators: one
aggregate CI check, Linux-only PR CI, a weekly macOS platform gate, and a
tag-driven release that builds the exact tagged source, rehearses it, and
publishes a verified GitHub Release.

## Milestone-close gate

A milestone is not done until all three are true:

1. `main` is clean and pushed.
2. The `CI required` check on `main` is green.
3. The release for the milestone is cut and published.

## Cut a release

```sh
# 1. Bump the single version source.
printf '%s\n' '0.2.0' > VERSION
git add VERSION && git commit -m "chore(release): 0.2.0"

# 2. Add curated notes (reviewed in-tree, never generated at publish time).
$EDITOR "docs/releases/v0.2.0.md"

# 3. Land it on main through a PR (conventional title).
gh pr create --fill --base main

# 4. After merge and a green `CI required`, cut the tag.
tools/cut-release.sh          # add --dry-run to create the tag locally only
```

Pushing the `vX.Y.Z` tag triggers `.github/workflows/release.yml`:

1. **Gate** — checks out the tag, verifies `v$(cat VERSION)` matches the tag,
   and runs `tools/check.sh`.
2. **Package** — runs `tests/test_tarball_build.sh`: `make REPRO=1 release`, two
   differently named unpack/build/`cmp` trees, the unpacked-tree gate, and the
   Linux `ubuntu:24.04` rehearsal when Docker is available. Uploads `dist/`.
3. **Publish** — downloads the assets, runs `sha256sum -c SHA256SUMS`, writes a
   machine-readable `release-receipt.json` (version, tag, source commit,
   workflow run, host, toolchain, every artifact's SHA-256 and size), creates a
   **draft** release from `docs/releases/<tag>.md`, uploads the assets, then
   undrafts it. A pre-existing release for the tag is refused.

## Update the claims matrix

The release receipt is the machine-readable input for `CLAIMS.md`. After a
release, download it and generate the mechanical fields of the R5 rows:

```sh
gh release download vX.Y.Z -R szTheory/minibread -p release-receipt.json --dir /tmp
tools/claims-from-receipt.sh /tmp/release-receipt.json
```

Review the printed rows, adjust the claim and does-not-show prose if the
release changed something, and append them to `CLAIMS.md` in a PR. The rows are
tied to the exact published artifact hashes, so a stale hash is visible in
review.

## Recovery

- Re-run the failed job from the Actions UI, or dispatch the workflow with the
  existing tag: **Actions → Release → Run workflow** and pass `tag`.
- A draft release is safe to delete and re-run; a published release is never
  overwritten by this workflow.
- If the tag was created at the wrong commit, delete it locally and remotely
  (`git tag -d vX.Y.Z && git push origin :refs/tags/vX.Y.Z`) and re-cut it.

## Required settings

- Branch ruleset `main` (`.github/rulesets/main.json`): squash-only, linear
  history, no force-push/deletion, required check **CI required**, strict.
  Apply with:

  ```sh
  gh api -X POST repos/szTheory/minibread/rulesets \
    --input .github/rulesets/main.json
  ```

- Workflow permissions are least-privilege: `contents: read` by default;
  `contents: write` only on the publish job.

## Optional upgrade: release-please

The mature szTheory emulators automate the version PR with release-please
(`release-type: simple`, `draft: true`, `force-tag-creation: true`, a GitHub App
token so the version PR triggers CI). MiniBread keeps the version bump explicit
at milestone close so a release never depends on a bot PR. To adopt it:

1. Create a GitHub App with `contents: write` and `pull_requests: write`, install
   it on this repo, and store `RELEASE_APP_ID` (variable) and
   `RELEASE_APP_PRIVATE_KEY` (secret).
2. Add `release-please-config.json` with `"release-type": "simple"` and
   `"version-file": "VERSION"`, plus `.release-please-manifest.json`
   (`{".": "0.1.0"}`).
3. Add a workflow that runs `googleapis/release-please-action` on `push: main`
   with the App token, and gate the tag release on the version PR merge.

## What CI does not claim

PR CI is Linux-only by design. The macOS gate runs weekly, on demand, and on
release. A Linux pass is never evidence for macOS, Windows or Deck; those stay
NOT RUN until an exact artifact is exercised on the host.
