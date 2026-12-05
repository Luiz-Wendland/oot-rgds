# Release review

**Current status: private device-test candidate. Public redistribution has not been approved.**

| Field | Value |
| --- | --- |
| Tag | [v1.0.0](https://github.com/Luiz-Wendland/oot-rgds/releases/tag/v1.0.0) |
| Current asset | `oot-rgds-release-1.0.zip` |
| SHA-256 (GitHub asset metadata) | `e7150a6a7529311101b53681a48d9ce5cd89d9b39a081ad47a53a82cb8daa94d` |
| Original source | [`45db199`](https://github.com/Luiz-Wendland/oot-rgds-native/commit/45db199f39602d969aca70f3393a5c0a2aec13d7) |
| Initial release snapshot | [`5b74639`](https://github.com/Luiz-Wendland/oot-rgds/commit/5b7463962fa8bd7fd521d4dfccc96aa801cbcb18) |
| Device | RG DS Plus / Banana OS 0.6.0.1 |

The hash above was obtained from GitHub metadata, not recalculated from the downloaded archive.

## Maintainer checks before public distribution

- [ ] Verify the current archive locally with `sha256sum` and `unzip -t`.
- [ ] Check archive inventory and run the exact source-matched verifier from [Building](building.md).
- [ ] Separate the verified inner installation ZIP from the outer build reports.
- [ ] Confirm there are no ROMs, generated retail assets, saves, keys, private inputs or unintended files. A source-only build does not by itself prove complete ELF/data provenance.
- [ ] Resolve redistribution terms and include all applicable notices (see [third-party notices](../THIRD_PARTY_NOTICES.md)).
- [ ] Test fresh preparation, cache reuse, normal gameplay on both screens, settings, save/reload, suspend/resume, audio and normal exit on the exact binary.
- [ ] Record actual performance at 320 × 240, 640 × 480 and higher resolutions without advertising locked 60 FPS. See [Performance](performance.md).
- [ ] Once reviewed, distribute a direct installation ZIP named `oot-rgds-prebuilt.zip` and its own `SHA256SUMS`, with accurate release notes. Generate checksums from the final uploaded bytes, not the old archive.

Do not rename internal folders in an already-built ZIP: launchers, verifiers and save paths currently depend on them. Changing paths requires coordinated packaging and migration tests.
