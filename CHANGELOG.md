# Changelog

## v1.1.1 (2026-12-29) — independent platform modules

- Replaced the vendored Dobra files (`port/dobra.h`, `port/dobra_frame.c`, `port/dobra_frame.h`) with the first-party module `port/panel_frame.c`/`port/panel_frame.h`. Layout, retained panels, cadence and touch mapping are byte-identical in behaviour (normalised source diff shows only an added provenance comment); the unused Dobra presentation backend (`dobra_present`, `DobraOutput`, `DobraBackend`, `DobraMetrics`, `DobraResult`) was removed because the port owns its display backend.
- Removed the last references to the private `dobra-rgds` and `rgds64` repositories from code, tools and CI lists. No other project checkout is needed to build or test this port.
- Attribution for the derived dual-panel code moved to `THIRD_PARTY_NOTICES.md`.
- `make test`: 178 PASS, RC=0, same count as before the change. `make test-presentation`, `make test-sanitizers` and `tools/native_architecture_gate.py` also pass.

## v1.1 (2026-12-25) — Phase 3 experimental package and benchmark

- Integrated the Phase 3 native runtime with six launcher profiles (Optimized, Reference, Experimental GLES, Direct KMS, Max Experimental and Diagnostic), bounded diagnostics, save reliability hardening and an on-device 3-map × 6-preset benchmark harness.
- Physical validation on RG DS Plus / BananaOS 0.8.1: 18/18 benchmark passes valid. Host metrics improved over the historical P2.1.1 baseline, notably Zora's Domain at 640×480/60 (+28% logic/swaps), Zora's Domain 1024×768/60 (+23% logic/+43% swaps), and Kakariko 1024×768/60 (+13% logic/+27% swaps); 1024×768/60 still stays below the 20 Hz logic target.
- Offline validation: `make test-all` RC=0, 329 PASS lines and fidelity gate 42 PASS / 0 FAIL / 0 SKIP (offline host scope; FID-05 external oracle remains pending).
- Optimized profile keeps the conservative graphics path (`SHADER_EXACT=0`, `TEXTURE_CONST=0`, SDL, exact GPU probe); Graph/KMS/shader/texture experimental options remain opt-in.
- Limits: host swap rates are not measured panel FPS; full pixel-acceptance on hardware and G6 third-party provenance/licensing review remain open. Package layout is `oot-rgds-plus-1024-phase3/` with six launch scripts; keep saves/config/cache during updates.

## v1.0.1 — Experimental original RG DS support

- Accept stacked 640×960 displays alongside the existing 1024×1536 Plus mode on Banana OS.
- Recognize both board names and retain one package and data layout for both devices.
- Thanks to [@Malboury](https://github.com/Luiz-Wendland/oot-rgds/issues/1) for the diagnosis and initial hardware test on a modified v1.0.0 build.

## v1.0.0 (2026-12-05) — Device-test build

- Dual-screen gameplay with map, status and item shortcuts.
- English first-launch preparation with lower-screen progress.
- Green-and-gold handheld menu with remembered image presets, controller remapping and audio settings.
- 20, 30 and 60 FPS presentation targets, with original 20 Hz game logic.

Package source: `45db199f39602d969aca70f3393a5c0a2aec13d7`.

Public release approval remains pending; see [release review](docs/release-review.md).
