# Phase III — Runtime Diagnostics / Telemetry Session Report

**Date:** 2026-12-25  
**Branch:** `p3/runtime` in `/home/luiz/dev/oot-rgds-phase3/work/wt-runtime`, base `187bb92`  
**Classification:** C2 (implementation) + C3 (host fixtures); device behavior/overhead is C6 not measured.

## 1. Session activation and environment flags

| Flag | Default | Effect |
|---|---|---|
| `RGDS_P3_DIAG` | unset/0 | `1` opens a diagnostic session; `0` hard-disables even if profile=diagnostic. |
| `RGDS_P3_PROFILE` | default | `diagnostic` enables diagnostics; `performance`/`benchmark`/`low_overhead` imply `RGDS_P3_TELEMETRY=0` unless explicitly set. |
| `RGDS_P3_TELEMETRY` | `1` | `0` suppresses periodic legacy stderr report windows, PCM signal scan/log and queue-distribution observation (unless `RGDS_INPUT_TRACE=1`), keeping errors/crash/counters. Existing schema preserved at default `1`. |
| `RGDS_P3_BACKEND` | unset | Requested backend label recorded in `configuration.json`; no backend switching implemented. |
| `RGDS_P3_DIAG_FILE_LIMIT_BYTES` | `2097152` | Per-JSONL rotation threshold (min 512, max 64 MiB); rotates current file to `.1`. |
| `RGDS_P3_DIAG_SESSION_LIMIT_BYTES` | `16777216` | Total JSONL bytes budget per session; once reached further records are dropped and `truncated:true` is recorded (min 1024). |
| `RGDS_P3_DIAG_MAX_SESSIONS` | `8` | Completed/recovered sessions pruned oldest-first before/at next start (only schema-owned files removed). |

Session path: `<data-dir>/logs/diagnostics/session-NNNN/` (the native runtime passes `data_dir=NULL` after `chdir` to its private data dir; no absolute user path is written into session metadata). No ROM bytes, save data, input history, command line, credentials, or screenshots are included.

## 2. Files and schema

All JSONL event timestamps use `"domain":"CLOCK_MONOTONIC"` in nanoseconds (`CLOCK_MONOTONIC`, same base as `PortRgds_MonotonicNs`). Wall UTC appears only in metadata files. Fields unavailable from the platform are JSON `null` (never estimated), and physical flip evidence is explicitly `null`/`unavailable`.

| File | Content |
|---|---|
| `build-info.json` | schema, session id, UTC generation time, arch, `build_id`, `native_commit`, `source_sha256`, `donor_commit`, `donor_diff_sha256`, `plan_sha256`, raw identity string. Parsed from `gRgdsBuildIdentity`; missing fields null. |
| `configuration.json` | requested/effective profile, legacy telemetry enabled, build id, backend requested/effective/fallback/renderer, display desktop/window/drawable/panel/stacked geometry, mode target Hz (plus requested FPS/resolution presets and effective resolution), logic target 20 Hz, overlay, `budget_admission`, `audio_first`, limits, clock domains, `physical_flip_source:"unavailable"`. Rewritten atomically on mode/backend/platform updates. |
| `performance.jsonl` | `kind:"performance"`, `event:"update"` per completed logic step (hooked after `rgds_runtime_report_update`): update/epoch/present Hz, counters totals and per-update timing deltas, loss breakdown, deadline misses/overruns, swap lead. Also `kind:"event"` for policy/suspend/resume/menu/step-stopped/session lifecycle. |
| `presentation.jsonl` | pose / pose_suppressed / hidden_canonical / present / present_rejected / discard events with start/end/mono/duration, update/frame/pose ids, swap/token id, result, explicit `physical_flip_id:null`, `physical_flip_ns:null`, `buffer_id:null`. |
| `audio.jsonl` | `pump` events (start/end/duration, update id, boundary, audio_first) and `window` events every 100 updates (pump schedule totals, queue window distribution, prime/submitted/rejected/resync counts, signal deltas/peaks when telemetry scan enabled). |
| `gpu.jsonl` | ~1 Hz sample: devfreq panfrost clock/max if readable, GPU thermal zone if readable, profiling flag, fdinfo panfrost client memory totals and fragment/tiler engine percentage when the same client has valid delta timestamps; otherwise null. |
| `system.jsonl` | ~1 Hz sample: process CPU% (CLOCK_PROCESS_CPUTIME_ID/monotonic delta), aggregate `/proc/stat` system busy%, RSS, MemTotal/MemAvailable (`/proc/meminfo`), cpufreq policy0 MHz, CPU/soc thermal zone temp; unavailable null. |
| `errors.log` | unbuffered minimal error/recovery/crash records (`[p3-diag] ...`); crash handler writes async-signal-safe bounded line with signal/code/address/pc/stage/update, then chains to previously installed handler. |
| `summary.json` | clean-stop summary: status (`completed`/`failed`), exit status, start/end duration, profiles, telemetry, recovered/pruned count, per-domain counts, last ids, file bytes/rotations/truncated, explicit `physical_flips:null`, `physical_fps:null`, `physical_flip_source:"unavailable"`. |
| `.active` | Present while session is running; removed on clean stop. On next start, an existing `.active` triggers minimal recovery `summary.json` (`status:interrupted`, `recovered:true`, no fabricated counters), keeps partial JSONL, appends to `errors.log`, removes marker. |

Buffering/rotation: JSONL files use 32 KiB stdio buffering, one `.1` rotation per domain on file-limit overflow, and a session byte budget; `errors.log` is unbuffered for crash durability and has its own size rotation. Tools read `.1` before `.jsonl`.

## 3. Offline tools

- `tools/phase3/analyze-session.py` — reads metadata/JSONL (missing files/fields become `null` and `unavailable_fields`/`missing_files`); reports mean/median/P95/P99/worst/jitter for update interval, record/draw/wait/swap spans, pose duration and present-return interval; logic/host-draw/host-swap rates; distinct update/frame/swap IDs; lost pre-draw/dropped and post-draw/unswapped counters; stability CV; audio pump/queue/signal stats; GPU/system numeric field stats; latency only if a `latency_ms`/`input_to_present_ms` field exists; always `physical_flips:null`, `physical_fps:null`.
- `tools/phase3/compare-sessions.py` — A/B by matching build + flattened configuration + identical update IDs; emits `paired:true` only when all match with no duplicate IDs; otherwise `paired:false` with explicit `warnings`/`configuration_mismatches`. Side-by-side summary metrics are descriptive; no host swap→physical FPS conversion.
- `tools/phase3/generate-report.py` — Markdown table/JSON report for one or more sessions, optional `--compare` for two sessions; marks unavailable fields and physical proof limits.
- `tools/phase3/test_diag.sh` — wrapper compiling fixtures with host gcc and running all checks without editing `Makefile`.

Example:

```bash
RGDS_P3_DIAG=1 ./oot-rgds-native --rom /private/rom.z64 --data-dir /private/oot-rgds-native
python3 tools/phase3/analyze-session.py <data-dir>/logs/diagnostics/session-0001
python3 tools/phase3/compare-sessions.py <data-dir>/logs/diagnostics/session-0001 <data-dir>/logs/diagnostics/session-0002 --output compare.json
python3 tools/phase3/generate-report.py session-0001 session-0002 --compare --out report.md --json-out report.json
```

## 4. Tests executed (C3)

- `bash tools/phase3/test_diag.sh` — PASS:
  - diagnostic off does not create directories; explicit session writes all files; build identity hashes/commit parsed; backend/profile/resolution/policy config recorded; performance/presentation/audio/system/gpu/summary content verified; clean stop removes `.active`.
  - interrupted session recovery (`status:interrupted`, `recovered:true`) and JSONL rotation/truncation verified; max-sessions pruning verified; profile=diagnostic activation verified.
  - crash child raises SIGSEGV → exit 139, `errors.log` records `[p3-diag] crash signal=11 ... stage=7 update=42`.
  - telemetry gate fixture verifies default schema + silent `RGDS_P3_TELEMETRY=0` + diagnostic JSONL live.
  - audio telemetry fixture verifies PCM scan/log gate preserves queueing/counters.
  - Python tool fixture verifies stats (mean/median/P95/P99/worst/jitter), missing fields, paired/unpaired warnings, no physical FPS, Markdown/JSON report; real C-generated session smoke analysis/compare/report passes.
- `make test` — PASS on the worktree after changes.
- Modified source files host-compiled: `port/p3_diag.c`, `port/runtime_telemetry.c`, `port/banana_audio.c`, `port/banana_game_loop.c` (with donor headers only for syntax check), `port/banana_main.c` (same; pre-existing format warning on host x86-64).

## 5. Integration items for the lead (not applied here)

1. `Makefile.native`: add `p3_diag` to `NATIVE_MODULES`; it has no new external library dependency (POSIX libc only). Existing hooks are already in `banana_main.c`, `banana_game_loop.c`, `runtime_telemetry.c`.
2. `Makefile` test targets (optional): add `tests/p3_diag_fixture`, `tests/p3_telemetry_fixture`, `tests/p3_audio_telemetry_fixture`, and `python3 tests/p3_diag_tools_fixture.py`, or invoke `bash tools/phase3/test_diag.sh` from the suite. Makefile was intentionally not edited.
3. Keep telemetry default `1` for existing parsers; benchmark runs should use `RGDS_P3_TELEMETRY=0` (or profile performance) and diagnostics OFF. Do not combine diagnostic mode with benchmark claims.
4. `platform_display.c`/SDL/DRM flip completion instrumentation (OP-11) remains with its owner; when real flip fields are added, extend `presentation.jsonl` (`physical_flip_id`/`physical_flip_ns`) and update analyzer/compare to accept physical evidence explicitly.
5. R2-072 config-path `stat` cache remains with settings/platform-ui owner; R2-071 renderer/donor counters (`note_geometry`/`REPLAY_GL`/`PROF_SET`) remain with their owners.

## 6. Limitations (C6)

No RG DS Plus hardware, DRM page-flip timestamps, GPU hardware counters, ALSA xrun/capture or physical latency measurement was performed. Diagnostic sysfs/fdinfo/proc reads run at ~1 Hz and only under explicit opt-in; their device overhead and exFAT stall contribution are unmeasured. Sysfs/fdinfo availability can differ on the device; unavailable GPU/system fields are `null`, not inferred. Diagnostic output never claims physical FPS or panel flip cadence.
