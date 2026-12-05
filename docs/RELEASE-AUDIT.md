# Final release audit

Scope: freeze the player-facing port after the menu consolidation. No
new renderer tuning, donor patches, kernel changes, additional gameplay
features, save states, private CI or repeated physical performance census.

## Existing verified candidate

- Source: 8d0b12e0de2457157b52aa7475bf54538169f507
- [Public CI 47565206737](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47565206737):
  real-donor-visual and p2-arm64-candidate succeeded.
- [Candidate artifact 15951947904](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47565206737/artifacts/15951947904):
  historical source-matched baseline for this audit; Actions artifacts expire.
- Inner ZIP SHA-256: 0bd603af87eba2d044c152abda46d638f0ac98217a84211f93fd59cfd19d1f01
- Sealed ELF SHA-256: 9016ba3bc32661e81e219c92ea150ec815c9e3f8aacfac2d88e522eefce02ed7
- Recipe SHA-256: 6c8e1c8e108b8e837ff871c86437acc4747936af3a736f8d5e6a1ad332af77be

The following alignment changes require a fresh source-matched candidate;
the above hashes must not be attributed to the new source.

## Reviewed areas

| Area | Findings and disposition |
| --- | --- |
| Menu | Shared SM64 reference cbb40533291f92dffd7a59ade339c2f2f2064175: Presets, Image, Controls, Audio, Advanced, My setup, common 320x240 painter and footer. Keep OoT Game tab, green/gold palette, 20 Hz logic, 20/30/60 targets, aiming and screen filters. Align names and selection geometry; confirm control restore; preserve last applied My setup when a draft is abandoned. Retain existing keys and mappings. |
| Code | Existing host regression covers transactional settings, input ownership, save fault handling, reconstruction and GL allocation rollback. New menu tests cover the modified behavior. No renderer or donor changes in this pass. |
| Performance | Physical P2 history indicates fragment-path pressure at high resolution; unpaired flat-RGB trials cannot isolate shader cost. Keep exact renderer, 320x240/60 target, audio-first on, predictive budget off, O2 ARMv8-A, and default overlay off. No new FPS claim or synthetic device benchmark. |
| Compatibility | ARM64 source link against pinned BananaOS 0.6.0 SDK; previous gameplay on 0.6.0.1. Expected dynamic dependencies only ld-linux-aarch64.so.1, libSDL2-2.0.so.0, libc.so.6 and libm.so.6. Real target ABI, physical touch/suspend and other firmware remain bounded by evidence. |
| Distribution | Audit passed for 1,006 asset reservations, 173 overlay spans, 1,179 recipe ranges, sealed ELF/recipe identity, executable modes, strict archive member list, CRC and no ROM/cache/save payload. Include installation guide in the audited closure. Stop automatically repacking the pinned old af161d3 runtime when new source changes. |

Mario's own implementation and license remain separate. Common behavior
is the contract; its gameplay logic, storage format, filtering controls,
hardware mapping and rumble capability are not blindly copied.

## Stop conditions

The new commit needs one public host and ARM64 candidate workflow pass.
Only the source-matched artifact from that run should be tested. Then a
single practical device acceptance: first launch/reuse, play at 320x240
target 60, switch Original and My setup, use both screens, one save/reload
and lid resume, normal exit. Do not require a complete replay or benchmark
campaign absent a specific failure.

Rumble and sharing external presets remain out of scope. Rights to
redistribute combined upstream code are not established by the ROM-free
audit or by credits alone. No public Release is approved here. A candidate
for personal verification and a rights-cleared public beta are distinct.
