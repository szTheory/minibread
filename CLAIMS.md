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
support claim. The R5 tagged-source rehearsal is not run: the `v0.1.0` tag is
an owner decision and is absent, so the pre-fix `dist/` tarball cannot be
regenerated and its earlier PASS is not restated.

## Claims

| ID | Claim | Class | Artifact | SHA-256 | Host | Command | Observed | Does not show |
|----|-------|-------|----------|---------|------|---------|----------|--------------|
| HOST-01-R0 | The packaged core exports only retro_* symbols, links only system libraries, and its generated .info agrees with VERSION. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | sh tests/libretro_artifact.sh build/minibread_libretro.dylib | PASS | Does not show guest behavior, frontend pacing, input latency or pixels. |
| HOST-01-R2 | The packaged core completes the dlopen lifecycle: init, load, two frames, unload and deinit, including the negatives, stable SRAM lifetime and pixel-format fallback. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | build/test_libretro_host --lifecycle build/minibread_libretro.dylib fixtures/play_scene.min | PASS | Does not show a real frontend's pacing, presentation or audio-device behavior. |
| HOST-01-R3 | Twelve frames through the packaged core replay the authored input script and match the headless runner's PPM frame, WAV audio and raw EEPROM payload. | SYN | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | build/test_libretro_host --scenario build/minibread_libretro.dylib fixtures/play_scene.min fixtures/play_input.txt build/claims-r3 | PASS (video 12, lit 2, samples 3675, peak 16384, eeprom 0xA5) | Does not show frontend pacing, resampling, presentation or input latency; the scene is synthetic. |
| HOST-01-R4 | The current packaged core loads in RetroArch 1.22.2, runs the authored preview for 60 frames and unloads game and core with all five log markers. | FRONTEND | build/minibread_libretro.dylib | e84771fd3c7d505e930197f57501b871ec88d95e157bc3c6f686052c522655a2 | Darwin 25.6.0 arm64 | sh tests/retroarch_headless.sh build/minibread_libretro.dylib fixtures/play_scene.min | PASS (60 frames, all log markers; null video driver and frontend audio NOT RUN) | Does not show pixels, audio content or pacing; the null video driver did not complete on this host, so the gl driver was used, and frontend audio was not exercised. |
| NATIVE-01-R6-CONSUMER | An installed libfuturo consumer configures, builds and runs the supported synthetic-v1 profile through the exported CMake target. | SYN | build/consumer/mb_libfuturo_consumer | 2bd82bd2b3297aa274d8c0fa237248812298c3c53cd9f23b1b2b919c36a5e55e | Darwin 25.6.0 arm64 | sh tests/libfuturo_consumer.sh | PASS | Does not show a MiniBread-backed libfuturo profile or cross-platform libfuturo behavior. |
| NATIVE-01-R6-GAP | A smallest reproducer records that libfuturo refuses the MiniBread profile id with LF_INVALID_ARGUMENT. | SYN | build/consumer/mb_libfuturo_gap | 83945700a3435b275b556f457ab621a9e2779fd5a8cf402ac09cecb908c9ce02 | Darwin 25.6.0 arm64 | sh tests/libfuturo_consumer.sh | PASS (STATUS: LF_INVALID_ARGUMENT (1)) | Does not show an upstream fix or any consumer-side registration API; the gap is recorded, not resolved. |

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
- **R5 tagged-source tarball rehearsal — NOT RUN.** The `v0.1.0` tag is an
  owner decision and is absent from this checkout, so `make dist` cannot
  regenerate `dist/minibread-0.1.0.tar.gz`. The previously recorded PASS was
  taken against a pre-fix artifact and is not reproducible from the current
  tree, so it is not restated as PASS. The two-directory rehearsal stays gated
  on the owner tagging the release.
- **Cross-distro and cross-compiler reproducibility — NOT RUN.** The R5
  rehearsal is not run, so no reproducibility claim is made. Only the
  toolchain recorded in dist/MANIFEST was exercised by the earlier run.
