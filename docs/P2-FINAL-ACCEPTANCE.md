# P2 final physical acceptance and freeze checklist

## Immutable candidate

- Source commit: `7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1` (not the
  later documentation commit).
- Public run: https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47547379492
- Download: https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47547379492/artifacts/15943782816
- Inner archive: `oot-rgds-plus-p2-candidate.zip`. The GitHub artifact
  wraps it with package-report.json and p2-candidate-manifest.json.
- Inner ZIP SHA-256:
  `35df4c0db0816c70601a9f90f64ec6236b1e3c650953188cfe1fcacb28cc293c`
- Packaged game.elf SHA-256:
  `458d1c01165eb7b9ff88317c46df8916ace9d4f973bcd6e46dfb94b0d2fa502f`
- Feature manifest SHA-256:
  `66e129930f79a11020022a7c70c7bb047fe97752bd6d7c48c027b62824575d06`
- Host and target source-only link/archive jobs: success. Artifact
  retention until 2026-12-12. No stable release approval.

## Before replacing the installed build

Keep an offline backup of the current launcher, game.elf, recipe.json,
prep directory and user data (including saves/config and the user's ROM).
Do not share ROMs, caches, ELF or save files in benchmark evidence.
Extract the inner ZIP to the existing BananaOS Ports layout. Preserve
the user's USA 1.0 baserom.z64 and save/config paths. Do not copy the old
recipe onto the new ELF. A cache tied to another runtime is expected to
require verification or regeneration. No manual deletion of saves.
Avoid setting RGDS_P2_EXPERIMENTAL_RETIRED_POOL=1 for the main comparison.

## A. First-run and functional smoke

1. Check the actual two-screen layout, stage count, real segment/block
   counts, activity animation, elapsed time, final ready state and no
   clipping. Keep device powered on during cache publication.
2. Enter the game and load an existing save. Check HUD, map, touch,
   settings, original save system and audio. Check exit and second
   launch: matching cache is reused; no reconstruction unless needed.
3. In Kokiri, check stationary/moving particles and quick camera turns.
   Check shadows, Kakariko fog, Zoras water, Lens, pause/equipment
   preview, two screens and resume. No new save state feature.
4. Stop on abnormal shutdown, power, thermal behavior or storage error;
   record what happened and preserve logs. No kernel/governor overrides
   outside the existing launcher policy. Do not force a long test.

## B. Performance screening (short first, expand only when stable)

Match issue #3 conditions: BananaOS 0.6.0.1 if available, both screens,
overlay on, filters off, dithering on, simple_ondemand and original
profiling state where available. Record differences; do not pretend
another OS/config is identical. Keep menu/pauses outside measurements.
First check 320x240/60 and 640x480/60 in Zoras, then Kakariko and Hyrule.
If stable, check 480x360/60, 1024x768/60, 640x480/30, 1024x768/20.
Use cool-down breaks and avoid battery exhaustion. Prior shutdown cause
is unknown; no requirement to repeat all 18 passes if unsafe.

For each pass record scene, settings, exact ELF SHA, OS, governor,
drawable, warmup/measurement window and observed symptoms. Save a
separate complete launch.log before the next launch or log rotation;
save options.txt and external fdinfo samples when available. Report
logic Hz, host distinct draw and swap rates, intervals, missed slots,
audio, memory, CPU/GPU estimates and temperatures. Native p2-window
counters are per measured report window; do not add nested host pose
spans to draw time, treat swap as pure SDL, infer global GPU busy or
treat a missing counter as zero.

## C. Strict matched comparison gate (separate from screening)

Historical issue #3 is source b525845, physical ELF SHA-256
ef4e6e53fc50a3912c80ce0ece29d77f7af9bad40f3fc16522cd9a1ad5452907.
The public CI archive from the same commit contains ELF
230e9323c8b16088250a4e26a38144d769b2838754a4e0485c6f3e69766f65f0.
It is NOT the exact physical benchmark binary. Preserve the original
device copy if available. The current public candidate has the normal
native-window logs but not the original deterministic p21 collector,
scene-entry/replay/checkpoint instrumentation or its scripts. Do not
call manual routes byte-identical; do not generate artificial p21
markers. Recover the original harness and verify that its attachment
does not change production behavior before a strict A/B. If the harness
requires another build, identify it separately and retain this audited
candidate. The legacy source-only artifact is a rollback option only
after its own functional verification, not proven A/B parity.

For evidence actually produced by the original compatible collector,
use the existing strict reader:
```sh
python3 tools/p2_report.py analyze candidate-logs.zip
python3 tools/p2_report.py compare baseline.zip candidate-logs.zip \
  --baseline-sha256 5226d386e09e742a9b87556f46f921dda20780bb13c505b6f4a3cad257c3c1be
```
The reader checks p21 interval markers, options, route hashes and actual
checkpoints. It will reject ordinary unframed logs; those remain valid
for descriptive/manual screening, not the strict matched gate.

## D. P2.12 acceptance/freeze

- Host correctness/packaging: passed on the immutable candidate.
- 320x240/60 primary target: physical result pending.
- 640x480/60 optimization target: physical result pending.
- 1024x768/60 stretch target: no promise.
- Nominal 60 Hz screening: 19.8–20.2 Hz logic, >=59 host swaps/s and
  genuine distinct visible poses, no sustained cadence loss. Inspect
  p95/p99 and dropped/rejected/suppressed separately. Host rates do not
  certify physical panel scanout. For Zoras seek <=45 ms estimated
  fragment activity/update if the same valid per-client scope is used.
- No score or FPS improvement declared until measured. First-run real
  ROM, physical display, audio, saves, stability and visual fidelity
  are mandatory gates. Retain experiment default-off and freeze
  source only after physical evidence; if a stretch target fails,
  record actual limits instead of relabeling failure as success.
- Do not merge this candidate into the accepted release branch yet.
  No new SDK build just for this documentation.

## P2 preparation hotfix

The initial physical report invalidated the first-run interface gate:
upper identity visible, lower progress absent, repeated upper screen
on relaunch. Fix preparation only; preserve the exact candidate ELF
and recipe. A public repack gate checks the original inner archive
SHA, original source receipt, original runtime hash, updated prep
closure and independent archive audit. It publishes a separate
hotfix receipt (runtime source vs preparation source), not a false
claim of a newly linked executable. Retest first-run and valid-cache
relaunch before collecting performance measurements. The initial
artifact is superseded for installation after the hotfix gate passes.
