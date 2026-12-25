# P2.R — Integrated candidate acceptance and rollback

This is an acceptance checklist, not a physical test receipt. Do not
close P2.11/P2.12 or issues #5/#6 using host CI alone.

## Gate order

1. R.A: final public host regression (all-on/all-off, real donor,
   complete stacked RGBA/D24, audio/frame clock, settings publication,
   SRAM backup/fault injection, preparation, archive boundary).
2. R.6: one public source-only ARM64 candidate after the host gate.
   Verify SHA-256 of ZIP, ELF, recipe, preparation sources, link and
   package reports against p2-candidate-manifest.json. Never substitute
   the old prep-only hotfix for this integrated build. No ROM in ZIP.
3. Keep the main install untouched. Extract candidate separately and
   use tools/prep_ports_probe.py setup with the main game closed.
   This creates Ocarina of Time - Prep Test.sh and a distinct local
   ROM copy, with no main cache/save/config copy. Ensure enough
   free storage. Record candidate and BananaOS versions, panel state,
   mode, governor, settings, battery/temperature and exact scene.
4. Open the test entry via Ports with lower initially off. Photograph
   both panels during first boot and at handoff to gameplay; action,
   progress, heartbeat, error/retry/back when applicable. Exit and
   relaunch the same entry; confirmed valid cache must skip UI.
   Use report to check the cold/warm sequence and main hashes.
5. New profile deadzone 0/sensitivity 100, slow walk, fine aim and
   idle stick; explicit saved 12 survives reopen; Defaults returns 0
   and a new process retains it. Save and reload within the test
   profile; never copy or overwrite the main save.
6. **P0 physical smoke (before performance tests):** record the CI run
   URL/commit and candidate ZIP/ELF SHA-256 beside BananaOS version.
   In `launch.log`, correlate `[native-build]` and `[platform] stacked
   drawable` with that candidate; for cold preparation and warm reuse,
   retain `[launcher] launch start mode=`, `[prep-ui] reconstruction
   committed; launching game` or `[prep-ui] cache valid; launching
   without reconstruction`, `[launcher] preparation complete; starting
   game`, and `[launcher] exit=0`. `probe-report.json` is log-only:
   confirm its main-install hashes, then verify both panels in photos.
   Record logo orientation, lower-panel output, and visible/actionable
   progress on the upper panel during cold preparation; repeat warm
   launch and confirm the UI is skipped. Do not treat successful swaps
   or the report as proof of physical panel visibility.
7. Enable `RGDS_INPUT_TRACE=1` for this launch and retain the actual
   `[input-trace]` lines; also retain `[physical-input] selected=...`.
   Test A alone and Start alone, then F2+Start; require the expected
   in-game action/menu each time and correlate `[settings-game] A
   revealed` / `[settings-game] START accepted` where applicable.
   Move the stick idle and during deliberate camera input to check for
   phantom camera motion. Exercise lower-screen touch separately and
   verify the intended UI/item action. These outcomes are physical
   observations, not inferred from trace presence.
8. Listen for continuous, undistorted audio during the smoke and record
   the observation with the same launch log and timestamped photos/video.
   Retain `[audio]` and any `[native-audio-signal]` records; queue
   observations do not establish audible continuity. Test lid/suspend/
   resume and clean exit; correlate `[boot] graph returned status=...`
   and `[boot] process exit status=...`, requiring status 0 and no
   crash. Keep one log per launch so cold/warm and input/audio evidence
   cannot be conflated.

## Optional performance acceptance (after P0 smoke passes)

9. Fixed settings, no menu changes inside a measurement: 320x240/60,
   640x480/60, 1024x768/30, 1024x768/60 overload; 480x360/60 and 20
   Hz control if needed. Kokiri particles, Kakariko fog, Zora water,
   Hyrule; same route and scene dwell for comparisons. Note whether
   route is manual or deterministic. Stop if device overheats,
   power instability, repeated crash or severe audio/visual error.
10. Analyze complete windows with tools/p2r_session_report.py, retaining
    raw logs. Report host swap requests separately from physical
    scanout; logic rate, p95/p99 and peak call stalls, PCM queue
    observations, active sample minima, expired/interrupted poses,
    thermal/GPU scope. Queue observations are not ALSA xruns. Compare
    RDP visual correctness and audible continuity on device.
11. Only if evidence supports it, repeat isolated fixed-mode case
    with ONE diagnostic variable changed: audio-first=0, budget=0,
    prime=48/64, compose clear=1, keep upper depth=1, raw registers=1
    (full env names in manifest). Pool remains off. Do not silently
    change defaults or combine variables. Restore default afterward.
    320/60 goal >=59 host distinct swaps/s and 19.8–20.2 logic Hz,
    no new audible/visible regressions; 640/60 and 1024/30 targets,
    1024/60 stretch, no assertion that all are already achieved.
12. Attach only logs, report JSON and photos/captures to #5/#6.
    No ROM, ELF, reconstructed assets, saves or full directory.

## Rollback

Close the isolated game normally. The main install remains the
rollback and must retain its original hashes. Do not install an old
ELF over a newly prepared main cache or delete any main save. For a
future update keep the old launcher, matching runtime/recipe and
existing data directory together; if rollback is needed restore the
complete matching set, not only game.elf. The verified recipe cache
is tied to its runtime; keep original cache separately instead of
renaming, purging or mixing across builds. Before moving main files
make a separately verified copy of the user's own data, while closed.
The historic #3 archive ELF differs from the actual physical baseline;
do not use it as a falsely exact A/B reference. Prep-only ZIPs retain
the old P2 ELF and do not validate any new native changes.

Record any failed requirement and keep the issues/roadmap open.
No physical results have been produced by this checklist.
