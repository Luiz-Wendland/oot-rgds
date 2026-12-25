# Phase III — Audio Telemetry / Gate Optimization Report

**Date:** 2026-12-25  
**Worktree/branch:** `/home/luiz/dev/oot-rgds-phase3/work/wt-runtime` (`p3/runtime`, base `187bb92`)  
**Classification:** C2 + C3 host evidence; improvement magnitude on RG DS Plus is **C6 not measured**. No PCM, mixer, rate/format, prime/watermark, SDL queue policy, thread, or suspend/resume behavior was changed.

## 1. Current gate and telemetry state

### `RGDS_P3_TELEMETRY` (default `1`, preserving the existing schema)

- `1` (or unset): existing `[native-audio-signal]`, `[native-player]`/`[p2-*]`/`[native-*]` report windows, `[perf-overlay]` and `[p2-sensor]` emits are preserved byte-for-byte in format.
- `0` (or `RGDS_P3_PROFILE=performance|benchmark|low_overhead` when the variable is unset):
  - `banana_audio.c` skips the per-sample `measure_signal()` PCM scan (`pcm_abs` + 4 counters/sample; historical ~32k frames/s at 1× generation and queue) and suppresses `report_signal()` `[native-audio-signal]` lines. Valid-size check, SDL queueing, underrun/drop/rejected counters, resync, prime logic, and final minimal `[audio] empty_queue_observations=... drops=...` summary on close remain.
  - `rgds_audio_observe_queue()` skips the extra `SDL_GetQueuedAudioSize` distribution read unless `RGDS_INPUT_TRACE=1` also requests it; this observation only served telemetry/trace (`queue_empty` is not a scheduling input). `Port3ds_AudioSubmit` still performs its own queue read for underrun/max-cap decisions, so audio scheduling/ordering/drop behavior is unchanged.
  - `runtime_audio.c` scheduling, due-time calculation, stall notes and pump cost counters are unchanged.
  - `runtime_telemetry.c` stops the periodic 100-tick stderr schema window and `[p2-sensor]` line. Error/crash paths, `rgds_diag_install()` crash handler, SDL error logs, `[audio]` init/close minimal lines and overlay/audio counters (`rgds_perf_overlay_set_audio/update`) are kept. `rgds_p3_telemetry_reload()` exists for host tests; production reads env once.
- Explicit diagnostic sessions (`RGDS_P3_DIAG=1` or `RGDS_P3_PROFILE=diagnostic`) add JSONL records in `audio.jsonl`:
  - `pump` events: monotonic start/end/duration, update tick, boundary flag, `audio_first` (hooked in game loop around `rgds_runtime_audio_pump`).
  - `window` events every 100 updates: cumulative pump/schedule counters, queue window samples/min/max/low/empty, prime/submitted/rejected/resync/underrun observations, signal frame/nonzero/peak deltas when the PCM scan is enabled. If `RGDS_P3_TELEMETRY=0`, signal deltas are zero because the scan is skipped; `configuration.json` records `legacy_telemetry_enabled:false` so offline tools do not mistake this for silence.
- Existing `RGDS_P3_TELEMETRY` defaults preserve all existing parsers (`tools/p2r_session_report.py`, `p6_workload_report.py`) without schema drift; no existing log format was changed under a flag.

### Findings from the existing code (C2, references)

- `port/banana_audio.c`: `measure_signal()` is O(frames) on every accepted/submitted AI buffer; `report_signal()` emits a 12-field stderr line roughly once per 32,000 generated frames; `rgds_audio_observe_queue()` adds another `SDL_GetQueuedAudioSize` per scheduled pump. The Phase 2 audio audit (`/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit/AUDIO_AND_THREADING.md`, R2-071/R2-AUD-03) notes this scan is modest in CPU (~64k abs/compare ops/s at 32 kHz stereo), cannot by itself explain the historical 0.65→3.0–3.4 ms/pump active audio cost, and that `fprintf(stderr)` is an unbuffered write per line on the device filesystem. This phase gates the owned scan/report/queue-observation paths but does not claim a measured ms saving.
- `port/runtime_telemetry.c`: ~20 `[p2-*]`/`[native-*]` lines per 100-tick (~5 s) window, including `[native-frame]` and `[p2r-audio-queue]`; previously always emitted. Gate is applied outside the existing format.
- `port/banana_main.c`: `setvbuf(stderr,NULL,_IONBF,0)` remains intentional so error/crash ordering is unchanged; the crash handler writes directly with `write(2)`. We did not switch to `_IOFBF` because delayed error visibility/ordering needs device validation and R2-071's schema/crash constraints; with telemetry=0 the periodic lines are gone, leaving only minimal diagnostics.
- `port/runtime_audio.c`: pump timing and `rgds_stall_note` are kept (they feed existing overlay/telemetry and schedule-independent diagnostics); only the 100-tick stderr emit is gated.
- Not changed in this branch: `refresh_ranges()` `/proc/self/maps` cache (R2-077, donor/game-loop ABI), mixer NEON/prototype or opcode split (R2-078/079), `audio_microcode.c`, prime 32/48/64 trade-off (R2-080), ALSA/EQ firmware (R2-081), worker threads (R2-082/REJECTED by policy), and `rgds_settings_default_path()` stat cache (R2-072, settings owner).

## 2. Files changed for audio/telemetry

- `port/banana_audio.c` — `p3_gate.h` pure parser, cached telemetry/trace flags, gate around PCM scan / signal report / queue observation, `rgds_p3_audio_telemetry_reload()` test hook; no change to queueing, underrun/drop counters or PCM bytes.
- `port/runtime_telemetry.c/.h` — telemetry gate and reduced-overhead branch; diagnostic audio window hook when diagnostics are active; exported `rgds_p3_telemetry_enabled()`/`rgds_p3_telemetry_reload()`.
- `port/banana_game_loop.c` — diag audio-pump timing hook (opt-in only) plus minimal diagnostics hooks.
- `port/banana_main.c` — diagnostic session start/stop and backend/platform metadata; existing stderr unbuffered behavior kept.
- `port/p3_diag.*`, `tools/phase3/*`, tests, and reports — see `reports/DIAGNOSTICS_REPORT.md`.

## 3. Host tests and results

```bash
bash tools/phase3/test_diag.sh
```

Observed results (host x86-64 / SDL dummy audio, C3 only):

- `PASS: telemetry gate preserves default schema, eliminates periodic stderr at 0, and keeps diagnostic JSONL live`
  - default env emits `[p2-window] schema=1` and `[native-frame] logic=100`;
  - `RGDS_P3_TELEMETRY=0` produces zero bytes on stderr from `rgds_runtime_report_update` while still calling overlay update/set-audio, and with `RGDS_P3_DIAG=1` writes `audio.jsonl` window with `queue_samples=2` and pump totals.
- `PASS: RGDS_P3_TELEMETRY=0 skips PCM scan/log while preserving SDL queueing, counters and signal schema on re-enable`
  - telemetry off keeps submitted frames increasing and resync count; `signal_stats.generated/queued` stay unchanged (no scan), `stderr` capture is empty during 6×6400-frame submits, oversize rejection remains tracked, and re-enabling restores `[native-audio-signal]` with the existing fields.
- `PASS: p3 diagnostic session files, recovery, limits/rotation, profile and clean stop`
- `PASS: p3 diagnostic analysis, paired/unpaired comparison and report generation fixtures`
- `make test` — PASS (baseline suite unaffected).

## 4. Equivalence and limitations

- Equivalence demonstrated on host fixtures: PCM bytes/queue calls/underrun-drop counters are untouched by the gate; only telemetry-only scan/report/queue-distribution reads are skipped. `RGDS_INPUT_TRACE=1` keeps queue observations for the existing trace.
- Telemetry off with diagnostics on: audio signal statistics are unavailable (zero deltas, not fabricated); pump/queue/schedule telemetry remain.
- Device A/B (`pump_avg_ms`, `pump_max_ms`, audio glitches, exFAT write stalls, CPU%) is required to assign any C6 magnitude; none was run here. Do not treat this gate as a substitute for R2-077/078/079/082 or claim a guaranteed FPS gain.
- Diagnostic mode itself adds opt-in overhead (`audio.jsonl` writes and ~1 Hz proc/sysfs sampling) and should be kept OFF for benchmark runs.
