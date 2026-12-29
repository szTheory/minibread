# Claims

Every sentence MiniBread publishes as a result is tied to one row below. A row
names the evidence class from the closed set `SYN`, `REF`, `HW` or `FRONTEND`,
the exact artifact and its SHA-256, the host, the command, the observed result
and what the claim does not show. `tools/check-claims.sh` rejects a row with a
missing or out-of-set class, a SHA-256 that is not 64 lowercase hex characters,
or an empty claim, artifact, host, command, observed or does-not-show field.
An empty table never passes.

A harness pass is `SYN`. It is never written as `FRONTEND`, and a skipped or
unrun check is written in the Not run section as NOT RUN, never as PASS.

Every harness artifact in the table was rebuilt from the current source with
`make libretro test-libretro build/minibread`, and every hash was re-taken
after that rebuild and after the command in its row ran. The R0-R3 rows and
the R4 row name the current `build/minibread_libretro.dylib`; the R4 frontend
evidence is local `FRONTEND` evidence on the recorded host, not a platform
support claim.

The R5 rows were run by the Release workflow on the pushed `v0.1.0` tag
(source commit `291e2345`) on GitHub Actions `ubuntu-24.04`, and they name the
published artifacts and the hashes from the release `SHA256SUMS`. The release
workflow attaches a machine-readable `release-receipt.json`; 
`tools/claims-from-receipt.sh` turns it into the mechanical fields of a row so
the prose can be reviewed rather than retyped.

The `REL-02` rows are the same fields for the `v0.2.0-alpha.1` pre-release
(source commit `12cca784`). The other rows describe `v0.1.0` and earlier
builds; none of them is evidence about this pre-release.

## Claims

| ID | Claim | Class | Artifact | SHA-256 | Host | Command | Observed | Does not show |
|----|-------|-------|----------|---------|------|---------|----------|--------------|
| HOST-01-R0 | The packaged core exports only retro_* symbols, links only system libraries, and its generated .info agrees with VERSION. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | sh tests/libretro_artifact.sh build/minibread_libretro.dylib | PASS | Does not show guest behavior, frontend pacing, input latency or pixels. |
| HOST-01-R2 | The packaged core completes the dlopen lifecycle: init, load, two frames, unload and deinit, including the negatives, stable SRAM lifetime and pixel-format fallback. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | build/test_libretro_host --lifecycle build/minibread_libretro.dylib fixtures/play_scene.min | PASS | Does not show a real frontend's pacing, presentation or audio-device behavior. |
| HOST-01-R3 | Twelve frames through the packaged core replay the authored input script and match the headless runner's PPM frame, WAV audio and raw EEPROM payload. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | build/test_libretro_host --scenario build/minibread_libretro.dylib fixtures/play_scene.min fixtures/play_input.txt build/claims-r3 | PASS (video 12, lit 2, samples 3675, peak 16384, eeprom 0xA5) | Does not show frontend pacing, resampling, presentation or input latency; the scene is synthetic. |
| HOST-01-R4 | The current packaged core loads in RetroArch 1.22.2, runs the authored preview for 60 frames and unloads game and core with all five log markers. | FRONTEND | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | sh tests/retroarch_headless.sh build/minibread_libretro.dylib fixtures/play_scene.min | PASS (60 frames, all log markers; null video driver and frontend audio NOT RUN) | Does not show pixels, audio content or pacing; the null video driver did not complete on this host, so the gl driver was used, and frontend audio was not exercised. |
| NATIVE-01-R6-CONSUMER | An installed libfuturo consumer configures, builds and runs the supported synthetic-v1 profile through the exported CMake target. | SYN | build/consumer/mb_libfuturo_consumer | 2bd82bd2b3297aa274d8c0fa237248812298c3c53cd9f23b1b2b919c36a5e55e | Darwin 25.6.0 arm64 | sh tests/libfuturo_consumer.sh | PASS | Does not show a MiniBread-backed libfuturo profile or cross-platform libfuturo behavior. |
| NATIVE-01-R6-GAP | A smallest reproducer records that libfuturo refuses the MiniBread profile id with LF_INVALID_ARGUMENT. | SYN | build/consumer/mb_libfuturo_gap | 83945700a3435b275b556f457ab621a9e2779fd5a8cf402ac09cecb908c9ce02 | Darwin 25.6.0 arm64 | sh tests/libfuturo_consumer.sh | PASS (STATUS: LF_INVALID_ARGUMENT (1)) | Does not show an upstream fix or any consumer-side registration API; the gap is recorded, not resolved. |
| REL-01-R5-SOURCE | The tagged v0.1.0 source tarball builds byte-identically in two differently named unpack trees and its unpacked tree passes tools/check.sh with no .git. | SYN | minibread-0.1.0.tar.gz | 5452dc2fa2165c75ac1e43d79481c11cc0d1b0cf22eb8577c057754eda8d8a9e | Ubuntu 24.04 (GitHub Actions ubuntu-24.04) | push tag v0.1.0 → .github/workflows/release.yml | PASS (source commit 291e2345; two-directory cmp of CLI, library, .info and core; unpacked-tree gate) | Does not show cross-distro or cross-compiler reproducibility, nor a frontend run of the released Linux core. |
| REL-01-R5-BIN | The released binary bundle carries the CLI, static library, headers, minibread.pc, LICENSE and PROVENANCE.md, and its headers and archive link. | SYN | minibread-0.1.0-bin.tar.gz | 26cc7692a1b0007c101d28e273acdadf3623c5cb2d23ad4db7d56eb6a8841634 | Ubuntu 24.04 (GitHub Actions ubuntu-24.04) | push tag v0.1.0 → .github/workflows/release.yml | PASS | Does not show installation into a system prefix or a distro package. |
| REL-01-R5-CORE | The released Linux x86_64 core archive carries the shared core, its matching .info, LICENSE and PROVENANCE.md. | SYN | minibread_libretro-0.1.0-linux-x86_64.zip | ef8aef80ae171d211a8d616ffb069e68151acd4dee0c06372b89ae3193f13d37 | Ubuntu 24.04 (GitHub Actions ubuntu-24.04) | push tag v0.1.0 → .github/workflows/release.yml | PASS | Does not show a frontend run of the Linux core or Deck/Windows/macOS support. |
| REL-02-R5-SOURCE | The tagged v0.2.0-alpha.1 source tarball builds byte-identically in two differently named unpack trees and its unpacked tree passes tools/check.sh with no .git. | SYN | minibread-0.2.0-alpha.1.tar.gz | 7494a9a1476428ef438a21eee2f40404af610ed3450656934cb6be8afcae3b14 | ubuntu-24.04 (GitHub Actions) | push tag v0.2.0-alpha.1 → .github/workflows/release.yml | PASS (source commit 12cca784) | Does not show cross-distro or cross-compiler reproducibility, nor a frontend run of the released core. |
| REL-02-R5-BIN | The released binary bundle carries the CLI, static library, headers, minibread.pc, LICENSE and PROVENANCE.md. | SYN | minibread-0.2.0-alpha.1-bin.tar.gz | d7c771937595cdf1e841ce87c277615ff99b91414066a0ffa8becd71e17cb677 | ubuntu-24.04 (GitHub Actions) | push tag v0.2.0-alpha.1 → .github/workflows/release.yml | PASS (source commit 12cca784) | Does not show installation into a system prefix or a distro package. |
| REL-02-R5-CORE | The released core archive carries the shared core, its matching .info, LICENSE and PROVENANCE.md. | SYN | minibread_libretro-0.2.0-alpha.1-linux-x86_64.zip | f98feeb576540c6fe9cef465c8f3d62f4c06331ed58161f36a2f7596a2f3925a | ubuntu-24.04 (GitHub Actions) | push tag v0.2.0-alpha.1 → .github/workflows/release.yml | PASS (source commit 12cca784) | Does not show a frontend run of this core or cross-platform support. |

## Not run

The following checks were not executed. They are recorded as NOT RUN and are
never written as PASS.

- **R7 cross-platform claims — NOT RUN.** v0.1 claims no Windows, macOS or
  Steam Deck support. Those claims stay gated on exact release artifacts built
  and run on each named host. The macOS R4 row is local FRONTEND evidence on
  the recorded host, not a platform support claim.
- **Frontend audio — NOT RUN.** The null audio driver failed to initialize on
  the recorded host during the R4 frontend run, so frontend audio was not
  exercised. Audio content is proven separately by the R3 `SYN` scenario row.
- **Linux exact-artifact frontend run — NOT RUN.** The Linux x86_64 core was
  built and its two-directory rehearsal passed in ubuntu:24.04, but RetroArch
  was not run against that core; the R4 row names the macOS core.
- **Steam Deck checks — NOT RUN.** No Deck artifact was built or run.
- **Cross-distro and cross-compiler reproducibility — NOT RUN.** The R5 rows
  record the one toolchain the release workflow used (Ubuntu 24.04, cc 13.3.0,
  GNU ld 2.42, as recorded in the release `MANIFEST`). No other distro or
  compiler is claimed.
