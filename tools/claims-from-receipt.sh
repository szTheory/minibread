#!/bin/sh
# Print CLAIMS.md rows from a release-receipt.json.
#
# The mechanical fields (artifact, hash, host, command, source commit) come from
# the receipt. The claim and does-not-show prose use reviewed defaults for the
# artifact type; edit them before appending if the release changed something.
#
# Usage: tools/claims-from-receipt.sh <release-receipt.json>
set -eu

[ "$#" -eq 1 ] || {
    printf '%s\n' "Usage: $0 <release-receipt.json>" >&2
    exit 2
}

node - "$1" <<'NODE'
const fs = require('fs');
const r = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const host = r.host || 'unknown host';
const command = `push tag ${r.tag} → .github/workflows/release.yml`;
const commit = String(r.source_commit || '').slice(0, 8);

const defaults = {
  SOURCE: {
    claim: `The tagged ${r.tag} source tarball builds byte-identically in two differently named unpack trees and its unpacked tree passes tools/check.sh with no .git.`,
    limit: 'Does not show cross-distro or cross-compiler reproducibility, nor a frontend run of the released core.'
  },
  BIN: {
    claim: 'The released binary bundle carries the CLI, static library, headers, minibread.pc, LICENSE and PROVENANCE.md.',
    limit: 'Does not show installation into a system prefix or a distro package.'
  },
  CORE: {
    claim: 'The released core archive carries the shared core, its matching .info, LICENSE and PROVENANCE.md.',
    limit: 'Does not show a frontend run of this core or cross-platform support.'
  }
};

for (const a of r.artifacts || []) {
  if (!/\.(tar\.gz|zip)$/.test(a.name)) continue;
  const id = /-bin\.tar\.gz$/.test(a.name) ? 'BIN' : /libretro/.test(a.name) ? 'CORE' : 'SOURCE';
  const d = defaults[id];
  console.log(`| REL-01-R5-${id} | ${d.claim} | SYN | ${a.name} | ${a.sha256} | ${host} | ${command} | PASS (source commit ${commit}) | ${d.limit} |`);
}
NODE
