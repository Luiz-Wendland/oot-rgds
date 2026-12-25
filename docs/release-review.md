# Release review

**Current status: v1.1 Phase 3 experimental package. The archive audit does not establish rights to third-party content.**

| Field | Value |
| --- | --- |
| Tag | [v1.1](https://github.com/Luiz-Wendland/oot-rgds/releases/tag/v1.1) |
| Current asset | `oot-rgds-prebuilt.zip` (the verified Phase 3 experimental ZIP) |
| SHA-256 | `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85` |
| Source | tag `v1.1` (Phase 3 integration plus benchmark harness) |
| Device | RG DS Plus / Banana OS 0.8.1 |

The asset and `SHA256SUMS` are the verified final Phase 3 experimental package.

## Verification and remaining review

- [x] Verify the current archive locally with `sha256sum` and `unzip -t`.
- [x] Check archive inventory and run the [package audit](building.md).
- [x] Separate the verified inner installation ZIP from the outer build reports.
- [ ] Confirm there are no ROMs, generated retail assets, saves, keys, private inputs or unintended files. A source-only build does not by itself prove complete ELF/data provenance.
- [ ] Resolve redistribution terms and include all applicable notices (see [third-party notices](../THIRD_PARTY_NOTICES.md)).
- [ ] Test fresh preparation, cache reuse, normal gameplay on both screens, settings, save/reload, suspend/resume, audio and normal exit on the exact binary.
- [x] Record host logic/swap performance for 3 maps × 6 presets with the physical benchmark harness without advertising locked 60 FPS. See [Physical benchmark report](../reports/PHYSICAL_BENCHMARK_REPORT.md).
- [ ] Complete dedicated visual/manual fidelity acceptance and FID-05 external oracle.
- [x] Attach the direct installation ZIP and `SHA256SUMS` to the v1.1 release.

Do not rename internal folders in an already-built ZIP: launchers, verifiers and save paths currently depend on them. Changing paths requires coordinated packaging and migration tests.
