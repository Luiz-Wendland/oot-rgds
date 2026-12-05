# Release review

**Current status: private device-test candidate. Public redistribution has not been approved.**

| Field | Value |
| --- | --- |
| Tag | [v1.0.0](https://github.com/Luiz-Wendland/oot-rgds/releases/tag/v1.0.0) |
| Current asset | `oot-rgds-prebuilt.zip` |
| SHA-256 (GitHub asset metadata) | `b37740ff34245afd56dd53647503096dc53f2dc19dc82db6f5adf81e3c88d000` |
| Original source | `45db199` ([local provenance](development/README.md)) |
| Initial release snapshot | [`5b74639`](https://github.com/Luiz-Wendland/oot-rgds/commit/5b7463962fa8bd7fd521d4dfccc96aa801cbcb18) |
| Device | RG DS Plus / Banana OS 0.6.0.1 |

The hash was calculated locally and matched against the GitHub asset digest. The release includes `SHA256SUMS`.

## Maintainer checks before public distribution

- [x] Verify the current archive locally with `sha256sum` and `unzip -t`.
- [x] Check archive inventory and run the [package audit](building.md).
- [x] Separate the verified inner installation ZIP from the outer build reports.
- [ ] Confirm there are no ROMs, generated retail assets, saves, keys, private inputs or unintended files. A source-only build does not by itself prove complete ELF/data provenance.
- [ ] Resolve redistribution terms and include all applicable notices (see [third-party notices](../THIRD_PARTY_NOTICES.md)).
- [ ] Test fresh preparation, cache reuse, normal gameplay on both screens, settings, save/reload, suspend/resume, audio and normal exit on the exact binary.
- [ ] Record actual performance at 320 × 240, 640 × 480 and higher resolutions without advertising locked 60 FPS. See [Performance](performance.md).
- [x] Attach the direct installation ZIP and `SHA256SUMS` to the private device-test release.

Do not rename internal folders in an already-built ZIP: launchers, verifiers and save paths currently depend on them. Changing paths requires coordinated packaging and migration tests.
