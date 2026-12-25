OoT RGDS v1.1 packages the integrated Phase 3 native runtime for BananaOS Ports. It is an experimental build: the archive audit does not establish rights to third-party content, and host benchmark rates are not measured panel FPS.

## What changed

- Phase 3 native runtime with six launch profiles: **Optimized 1024** (recommended evaluation profile), **Reference 1024**, **Experimental GLES**, **Direct KMS**, **Max Experimental** and **Diagnostic**.
- Optimized keeps the conservative graphics path: SDL, `SHADER_EXACT=0`, `TEXTURE_CONST=0`, exact GPU probe. Experimental shader/texture/KMS paths stay opt-in and separate.
- Bounded diagnostic logs and an on-device automated benchmark harness (3 maps × 6 resolution/FPS presets = 18 passes) were added to the source tree.
- Preserved the RC2 native follow-camera and right-stick settings on the original RG DS, plus save/recovery, input-latch, panel-restore and exit-confirmation hardening from the release candidates.

## Tests and physical benchmark

- Offline host validation: `make test-all` RC=0, 329 PASS lines, 0 FAIL/ERROR; fidelity gate 42 PASS / 0 FAIL / 0 SKIP (offline host scope).
- Physical RG DS Plus / BananaOS 0.8.1 benchmark: **18/18 passes valid** on the two stacked 1024×768 panels, with direct scene boot, tick-exact route replay, 200 warm-up + 400 measured logic updates.
- Average host logic/swaps per preset (Phase 3 vs historical P2.1.1 baseline):
  - 320×240/60: 19.78 Hz / 59.23 swaps (baseline 19.82 / 59.42; ~equal)
  - 480×360/60: 19.64 / 58.85 (baseline 19.17 / 57.47; +2.5%)
  - 640×480/30: 19.89 / 29.78 (baseline 19.41 / 29.10; +2.5%)
  - 640×480/60: 18.26 / 54.72 (baseline 16.24 / 48.70; +12.4%)
  - 1024×768/20: 19.85 / 19.85 (baseline 19.04 / 19.04; +4.3%)
  - 1024×768/60: 12.43 / 34.13 (baseline 10.92 / 26.12; +13.8% logic / +30.7% swaps)
- Zora's Domain 640×480/60 improved about 28% (`13.29 → 17.07 Hz`, `39.82 → 51.06 swaps/s`); 1024×768/60 still does not sustain the 20 Hz logic target (`11.36–13.53 Hz` observed).
- Results are host logic/swap rates, not physical scanout flips or panel FPS. The historical comparison is not a strict A/B (BananaOS 0.6.0.1 vs 0.8.1, different builds, old profiling active).
- Visual/manual fidelity acceptance and the FID-05 independent external oracle remain pending; the Optimized profile does not activate experimental shader/texture approximations, but universal retail/Mali fidelity is not claimed.

Full report: [reports/PHYSICAL_BENCHMARK_REPORT.md](https://github.com/Luiz-Wendland/oot-rgds/blob/v1.1/reports/PHYSICAL_BENCHMARK_REPORT.md)

## Installation

The v1.1 ZIP extracts six `Ocarina of Time - *.sh` launchers and the `oot-rgds-plus-1024-phase3/` folder into `/data/roms/ports/`. Put your own legally obtained USA 1.0 ROM at `/data/roms/ports/oot-rgds-plus-1024-phase3/baserom.z64`. No ROM is included.

Launch **Ocarina of Time - Optimized 1024** first (SDL, experimental shader/texture/KMS flags off). To update from an earlier package, back up your ROM, `oot-rgds-native/` saves/settings/cache and keep them when extracting the new package. The Phase 3 folder is separate from an older stable `oot-rgds-plus/` installation and does not overwrite it.

Installation guide: [docs/installation.md](https://github.com/Luiz-Wendland/oot-rgds/blob/v1.1/docs/installation.md)

## Asset

- `oot-rgds-prebuilt.zip` — SHA-256 `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`
- `SHA256SUMS` — verify with `sha256sum -c SHA256SUMS`

See [docs/release-review.md](https://github.com/Luiz-Wendland/oot-rgds/blob/v1.1/docs/release-review.md) for outstanding provenance and validation checks.
