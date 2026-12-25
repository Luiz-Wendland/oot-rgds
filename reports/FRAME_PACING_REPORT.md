# Phase III — Frame Pacing / Presentation Diagnostics Report

**Date:** 2026-12-25  
**Worktree/branch:** `/home/luiz/dev/oot-rgds-phase3/work/wt-runtime` (`p3/runtime`, base `187bb92`)  
**Classification:** C2 (code) + C3 (host fixtures/tools); device behavior is **C6 not verified**. No hardware, SSH, or physical flip/scanout timestamps were collected in this phase.

## 1. What was added for pacing evidence

The optional diagnostic session (`RGDS_P3_DIAG=1` or `RGDS_P3_PROFILE=diagnostic`) writes `CLOCK_MONOTONIC`-nanosecond JSONL under `<data-dir>/logs/diagnostics/session-NNNN/`:

- `performance.jsonl` — one record per update with cumulative and delta frame-clock counters: logic updates, canonical/interpolated/hidden draws, swap requests, dropped/suppressed/late/rejected/budget/owner-skips, expired-drawn-before/after-wait, owner-interrupted draws, deadline misses, overrun counters, `record_ns`/`draw_ns`/`wait_ns`/`swap_ns`/`audio_boundary_ns`/`owner_boundary_ns`, swap lead, target Hz, resolution, `audio_first`, `budget_admission`.
- `presentation.jsonl` — `pose`, `pose_suppressed`, `hidden_canonical`, `present`, `present_rejected`, `discard` events with `start_ns`/`mono_ns`/`duration_ns`, `update_id`, `frame_id`, `pose_num`/`pose_den`, `swap_id`/`token_id`, result and explicit `physical_flip_id: null` / `physical_flip_ns: null`.
- `audio.jsonl` — per-pump duration and window queue/schedule counters (also summarized by the audio report).
- `gpu.jsonl`, `system.jsonl` — ~1 Hz samples from readable `/proc`/sysfs/fdinfo sources; unavailable fields are JSON `null`.
- `errors.log`, `build-info.json`, `configuration.json`, `summary.json` — crash/error notes, build/commit identity, requested/effective profile/backend/mode/limits and completion summary.

Hooks are minimal and guarded by `rgds_p3_diag_enabled()` (one global load/branch when OFF): update/present/pose/discard in `port/banana_game_loop.c`, audio window in `port/runtime_telemetry.c`, session start/backend/platform/teardown in `port/banana_main.c`. No P2.R policy was changed: `RGDS_P2R_BUDGET` remains default **OFF**, timer queries were not re-enabled, frame-in-flight/token policy was not increased, and existing stderr/overlay paths remain unchanged when diagnostics/telemetry are at defaults.

## 2. Current pacing findings and limits (C2 + cited C1/C3)

- The host `swap_requests` / `host_swap_hz` values are successful `present` callbacks, **not** panel page flips or scanout. `rgds_platform_present_pose()`/`SDL_GL_SwapWindow` expose no completion status; SDL/DRM flip timestamps and `bp_wait_flips`/`PAGE_FLIP` separation are outside this agent's ownership (`platform_display.c` was read-only). Therefore analyzer/compare/report never emit physical FPS; `physical_flips` and `physical_fps` are `null` with `physical_flip_evidence: "unavailable"`.
- `record_ms`, `draw_ms`, `wait_ms`, `swap_ms` are host timestamps around the existing frame-clock callbacks (CPU submission, not GPU execution/scanout). Presentation intervals are host present-return intervals, not flip intervals.
- `performance.jsonl` exposes explicit loss accounting instead of hiding overload: `dropped_intermediates` (pre-draw omissions with breakdown) is kept distinct from post-draw unswapped poses (`expired_drawn_before/after_wait`, `owner_interrupted_*`, `owner_skips`). No catch-up/frame duplication was added.
- Input-to-photon latency is reported unavailable: no input event timestamp or physical scanout exists in this diagnostic stream. The analyzer supports `input_to_present_ms`/`latency_ms` only if a future session records such a field.
- Historical device numbers (320/480/640/1024, swap/interval/queue/stall) remain as cited in the Phase 2 audits (`/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit/PACING_AND_PRESENTATION.md` and `AUDIO_AND_THREADING.md`); they are not repeated as current HEAD measurements. The modeled `sim_clock` results are C3/C5 with hypothetical costs, not A55/Mali measurements.

## 3. Offline tools and usage

```bash
# Host fixtures + tools smoke test (no Makefile edits required)
bash tools/phase3/test_diag.sh

# Analyze one session (missing files/fields become null/unavailable)
python3 tools/phase3/analyze-session.py <data-dir>/logs/diagnostics/session-0001 --output analysis.json

# A/B comparison: pairs matching build/config + update IDs, warns on mismatches
python3 tools/phase3/compare-sessions.py session-a session-b --output compare.json

# Markdown + JSON report (optionally paired)
python3 tools/phase3/generate-report.py session-a session-b --compare \
    --out reports/generated.md --json-out reports/generated.json
```

`analyze-session.py` reports mean/median/P95/P99/worst/jitter for update interval, record/draw/wait/swap spans, pose durations and present-return intervals; logic/host draw/host swap rates; distinct update/frame/swap IDs; lost/unswapped slot counters; audio pump/queue/signal summaries; GPU/CPU/memory/frequency/temperature samples with unavailable fields listed; stability CV; and latency only when present. `compare-sessions.py` marks `paired=false` with warnings for configuration/build/update-ID differences and never converts host swaps to physical FPS. `generate-report.py` renders Markdown/JSON from the same analyses.

## 4. Tests run (host, C3)

- `make test` — **PASS** (baseline suite green after changes).
- `bash tools/phase3/test_diag.sh` — **PASS**:
  - `p3_diag_fixture`: files/schema, profile, recovery of interrupted `.active`, rotation/session limit, clean stop summary.
  - crash child: exit 139 and `errors.log` contains `[p3-diag] crash signal=11 ... stage=7 update=42`.
  - `p3_telemetry_fixture`: default legacy schema preserved; `RGDS_P3_TELEMETRY=0` removes periodic stderr while diagnostic JSONL remains live.
  - `p3_audio_telemetry_fixture`: PCM scan/log gate preserves queueing/counters.
  - `p3_diag_tools_fixture.py`: synthetic statistics, missing fields, paired/unpaired warnings, report generation.
  - real-session smoke: generated session → analysis → self-compare paired=true → report; no physical FPS emitted.

## 5. Limitations / not done (C6 + ownership boundaries)

- No DRM flip completion/CRTC/vblank timestamps, no `eglSwapBuffers`/`lock_front`/`bp_wait_flips`/`PAGE_FLIP` split (`platform_display.c` read-only; SDL/DRM patches outside scope). R2-091/092 remain only partially served by host timing/probe data.
- No device A55/GPU measurements; diagnostic sysfs/fdinfo/proc sampling and JSONL writes are opt-in and their device overhead/jitter is not measured. The analyzer reports `gpu_fragment_pct`/`tiler_pct` only if fdinfo provides engine timestamps for the same client; otherwise `null`.
- `PROF_SET`/donor GBI (`rgds_shader*`/donor not owned), renderer `note_geometry`/`REPLAY_GL` and profile-specific `stderr` buffering were not changed here; telemetry gate on the owned path removes periodic reports and PCM scans, but render/donor counters remain out of this branch.
- `rgds_settings_default_path()` `stat("config")` caching (R2-072) is not in this ownership (`rgds_settings_store.c`/`platform_ui.c`); no `ppoll`/poll coalescing or thread changes were made.
- Physical suspend/resume, long run and actual flip cadence require the RG DS Plus hardware campaign (C6).
