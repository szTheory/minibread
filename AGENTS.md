# MiniBread contributor instructions

Use phase-level diagnostics for recurring compatibility failures. When a
one-off investigation unblocks progress, retain a small regression or a
repeatable local comparison that distinguishes the failure from success.
Group related symptoms by their first divergent behavior before opening
another debug session.

Build one deterministic portable C machine behind headless, libretro and
libfuturo consumers. Keep guest clocks, bus, CPU and devices independent
of host files, UI, audio devices and wall time. Prefer small, clear
modules and flat dependencies. Document provenance for imported material.

Read the active OpenGSD roadmap, phase, and bootstrap engineering guide
when private planning is available. Keep source checks independent of it.
Run `tools/check.sh` before push. Use Linux for routine PR checks. Gate
claimed macOS, Windows and Steam Deck support on the exact release artifacts.
Measure CI queue and step time before optimizing recurring checks.

Author small guest diagnostics that fail under a known relevant fault.
Keep independent checks for audio, input, save/restart and rendering. Keep
trace collection optional and record the first unsupported operation with
its execution context. Separate synthetic, reference-emulator, actual
hardware and installed-frontend evidence in compatibility claims.

Keep proprietary firmware, retail images, owner saves and private evidence
outside source and planning Git. Use ignored local storage. Keep startup
fixtures and public tests redistributable. Do not copy implementation from
reference emulators without a documented license and provenance review.
