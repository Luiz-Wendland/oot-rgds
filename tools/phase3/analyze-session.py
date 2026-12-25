#!/usr/bin/env python3
"""Offline analysis of a Phase III RGDS diagnostic session directory.

Reads build-info.json, configuration.json, summary.json and the JSONL domains
(including at most one rotated `.1` file) and produces descriptive statistics.
Missing files/fields are reported as null/unavailable; counters are never
fabricated. `mono_ns`/`start_ns`/`end_ns` are CLOCK_MONOTONIC nanoseconds and
are never mixed with wall-clock metadata. Host swap return intervals are not
panel flips; without physical flip evidence no physical FPS is produced.
"""
import argparse
import json
import math
from pathlib import Path

SCHEMA = 1
JSONL_FILES = ("performance", "presentation", "audio", "gpu", "system")
META_FILES = ("build-info.json", "configuration.json", "summary.json", "errors.log")


def _finite(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def _numbers(values):
    return [float(v) for v in values if _finite(v)]


def _percentile(ordered, p):
    if not ordered:
        return None
    # Nearest-rank, matching the existing frame_clock/report convention.
    idx = (p * len(ordered) + 99) // 100 - 1
    idx = max(0, min(len(ordered) - 1, idx))
    return ordered[idx]


def _stats(values):
    raw = [float(v) for v in values if _finite(v)]
    out = {
        "count": len(raw),
        "mean": None, "median": None, "p95": None, "p99": None,
        "worst": None, "min": None, "stddev": None, "jitter": None,
    }
    if not raw:
        return out
    ordered = sorted(raw)
    mean = sum(raw) / len(raw)
    n = len(ordered)
    median = ordered[n // 2] if n % 2 else (ordered[n // 2 - 1] + ordered[n // 2]) / 2.0
    out.update(
        mean=mean,
        median=median,
        p95=_percentile(ordered, 95),
        p99=_percentile(ordered, 99),
        worst=max(raw),
        min=min(raw),
    )
    if len(raw) > 1:
        var = sum((x - mean) ** 2 for x in raw) / len(raw)
        out["stddev"] = math.sqrt(var)
        out["jitter"] = sum(abs(raw[i] - raw[i - 1]) for i in range(1, len(raw))) / (len(raw) - 1)
    return out


def _load_json(path):
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else None, None
    except FileNotFoundError:
        return None, "missing"
    except (OSError, ValueError) as exc:
        return None, "invalid: " + str(exc)


def _read_jsonl(base):
    records = []
    errors = []
    files = []
    for name in (base.with_name(base.name + ".1"), base):
        if not name.exists():
            continue
        files.append(str(name.name))
        try:
            with name.open("r", encoding="utf-8") as handle:
                for line_no, line in enumerate(handle, 1):
                    line = line.strip()
                    if not line:
                        continue
                    try:
                        row = json.loads(line)
                    except ValueError as exc:
                        errors.append(f"{name.name}:{line_no}: {exc}")
                        continue
                    if isinstance(row, dict):
                        records.append(row)
                    else:
                        errors.append(f"{name.name}:{line_no}: not an object")
        except OSError as exc:
            errors.append(f"{name.name}: {exc}")
    return records, files, errors


def _counter_delta(first, last, key, result, prefix=""):
    if not isinstance(first, dict) or not isinstance(last, dict):
        result[prefix + key] = None
        return
    a, b = first.get(key), last.get(key)
    if isinstance(a, (int, float)) and not isinstance(a, bool) and isinstance(b, (int, float)) and not isinstance(b, bool):
        result[prefix + key] = b - a if b >= a else None
    else:
        result[prefix + key] = None


def analyze_session(session_dir):
    session = Path(session_dir)
    out = {
        "schema": SCHEMA,
        "session_dir": str(session),
        "classification": "descriptive_diagnostic_session",
        "timestamp_domain": "CLOCK_MONOTONIC",
        "physical_flips": None,
        "physical_fps": None,
        "physical_flip_evidence": "unavailable",
        "files_present": {},
        "missing_files": [],
        "malformed_lines": {},
    }
    for name in META_FILES:
        path = session / name
        out["files_present"][name] = path.exists()
        if not path.exists():
            out["missing_files"].append(name)
    for name in JSONL_FILES:
        path = session / (name + ".jsonl")
        rot = session / (name + ".jsonl.1")
        present = path.exists() or rot.exists()
        out["files_present"][name + ".jsonl"] = present
        if not present:
            out["missing_files"].append(name + ".jsonl")
    build, build_err = _load_json(session / "build-info.json")
    config, config_err = _load_json(session / "configuration.json")
    summary, summary_err = _load_json(session / "summary.json")
    out["build_info"] = build
    out["configuration"] = config
    out["summary"] = summary
    out["metadata_errors"] = {k: v for k, v in
                              (("build-info.json", build_err), ("configuration.json", config_err),
                               ("summary.json", summary_err)) if v}
    errors_path = session / "errors.log"
    if errors_path.exists():
        try:
            text = errors_path.read_text(encoding="utf-8", errors="replace")
            out["errors_log"] = {
                "lines": len(text.splitlines()),
                "crash_records": sum(1 for line in text.splitlines() if "crash signal=" in line),
            }
        except OSError as exc:
            out["errors_log"] = {"lines": None, "crash_records": None, "error": str(exc)}
    else:
        out["errors_log"] = None

    raw = {}
    for domain in JSONL_FILES:
        records, files, errors = _read_jsonl(session / (domain + ".jsonl"))
        raw[domain] = records
        out["malformed_lines"][domain] = errors

    # ---- performance / pacing -------------------------------------------
    perf_all = raw["performance"]
    perf = [r for r in perf_all if r.get("kind") == "performance" and r.get("event") == "update"]
    perf_events = [r for r in perf_all if r.get("kind") == "event"]
    perf_out = {
        "available": bool(perf),
        "record_count": len(perf),
        "event_count": len(perf_events),
        "distinct_update_ids": None,
        "duplicate_update_ids": None,
        "logic_hz": None,
        "host_draw_hz": None,
        "host_swap_hz": None,
        "draws_per_update": None,
        "swaps_per_update": None,
        "elapsed_s": None,
        "update_interval_ms": _stats([]),
        "record_ms_per_update": _stats([]),
        "draw_ms_per_draw": _stats([]),
        "wait_ms_per_update": _stats([]),
        "swap_ms_per_swap": _stats([]),
        "swap_late_ms": _stats([]),
        "overrun_ms": _stats([]),
        "counters_delta": {},
        "counters_last": {},
        "lost_slots": {},
        "stability": {"logic_hz_coefficient_of_variation": None},
        "out_of_order_timestamps": 0,
    }
    update_ids = [r.get("update_id") for r in perf if isinstance(r.get("update_id"), int)]
    if update_ids:
        unique_ids = set(update_ids)
        perf_out["distinct_update_ids"] = len(unique_ids)
        perf_out["duplicate_update_ids"] = len(update_ids) - len(unique_ids)
    ts = [r.get("mono_ns") for r in perf if _finite(r.get("mono_ns"))]
    if ts:
        perf_out["out_of_order_timestamps"] = sum(1 for i in range(1, len(ts)) if ts[i] < ts[i - 1])
    if len(perf) >= 2:
        first, last = perf[0], perf[-1]
        elapsed_ns = (last.get("mono_ns", 0) - first.get("mono_ns", 0)) if all(
            _finite(r.get("mono_ns")) for r in (first, last)) else None
        if elapsed_ns is not None and elapsed_ns > 0:
            elapsed_s = elapsed_ns / 1e9
            perf_out["elapsed_s"] = elapsed_s
            logic_delta = (last.get("logic_updates", 0) - first.get("logic_updates", 0)) if all(
                isinstance(r.get("logic_updates"), int) for r in (first, last)) else None
            draw_delta = (last.get("draws", 0) - first.get("draws", 0)) if all(
                isinstance(r.get("draws"), int) for r in (first, last)) else None
            swap_delta = (last.get("swap_requests", 0) - first.get("swap_requests", 0)) if all(
                isinstance(r.get("swap_requests"), int) for r in (first, last)) else None
            if logic_delta is not None and logic_delta >= 0:
                perf_out["logic_hz"] = logic_delta / elapsed_s
                if logic_delta > 0 and draw_delta is not None:
                    perf_out["draws_per_update"] = draw_delta / logic_delta
            if draw_delta is not None and draw_delta >= 0:
                perf_out["host_draw_hz"] = draw_delta / elapsed_s
            if swap_delta is not None and swap_delta >= 0:
                perf_out["host_swap_hz"] = swap_delta / elapsed_s
            if logic_delta and logic_delta > 0 and swap_delta is not None:
                perf_out["swaps_per_update"] = swap_delta / logic_delta
    counter_keys = (
        "logic_updates", "draws", "canonical_draws", "interpolated_draws",
        "hidden_canonical", "swap_requests", "dropped_intermediates",
        "suppressed_intermediates", "late_intermediates", "rejected_intermediates",
        "budget_intermediates", "owner_skips", "expired_drawn_before_wait",
        "expired_drawn_after_wait", "owner_interrupted_intermediates",
        "owner_interrupted_canonical", "late_updates", "failed_canonical",
        "visible_canonical_fallbacks", "record_ns_total", "draw_ns_total",
        "wait_ns_total", "swap_ns_total", "audio_boundary_ns_total",
        "owner_boundary_ns_total", "draw_deadline_misses_total",
        "swap_deadline_misses_total", "swap_late_ns_total",
        "overrun_updates_total", "overrun_ns_total",
    )
    if perf:
        first, last = perf[0], perf[-1]
        for key in counter_keys:
            _counter_delta(first, last, key, perf_out["counters_delta"])
        perf_out["counters_last"] = {key: last.get(key) for key in counter_keys}
        d = perf_out["counters_delta"]
        dropped_keys = ("dropped_intermediates", "suppressed_intermediates",
                        "late_intermediates", "rejected_intermediates",
                        "budget_intermediates", "owner_skips")
        perf_out["lost_slots"] = {
            "dropped_intermediates_pre_draw": d.get("dropped_intermediates"),
            "breakdown": {k: d.get(k) for k in dropped_keys},
            "post_draw_unswapped": {
                "expired_before_wait": d.get("expired_drawn_before_wait"),
                "expired_after_wait": d.get("expired_drawn_after_wait"),
                "owner_interrupted_intermediates": d.get("owner_interrupted_intermediates"),
                "owner_interrupted_canonical": d.get("owner_interrupted_canonical"),
                "note": "drawn poses not swapped; not a subset of pre-draw dropped_intermediates",
            },
            "late_updates": d.get("late_updates"),
            "failed_canonical": d.get("failed_canonical"),
        }
        # Per-update/window spans for consecutive records.
        intervals, record_ms, draw_ms, wait_ms, swap_ms, swap_late_ms, overrun_ms = [], [], [], [], [], [], []
        for i in range(1, len(perf)):
            a, b = perf[i - 1], perf[i]
            if _finite(a.get("mono_ns")) and _finite(b.get("mono_ns")) and b["mono_ns"] >= a["mono_ns"]:
                dt_ms = (b["mono_ns"] - a["mono_ns"]) / 1e6
                if dt_ms > 0:
                    intervals.append(dt_ms)
            if _finite(b.get("record_ns_delta")):
                record_ms.append(b["record_ns_delta"] / 1e6)
            if _finite(b.get("wait_ns_delta")):
                wait_ms.append(b["wait_ns_delta"] / 1e6)
            if _finite(b.get("swap_late_ns_delta")):
                swap_late_ms.append(b["swap_late_ns_delta"] / 1e6)
            if _finite(b.get("overrun_ns_delta")):
                overrun_ms.append(b["overrun_ns_delta"] / 1e6)
            draws_step = None
            if isinstance(a.get("draws"), int) and isinstance(b.get("draws"), int):
                draws_step = b["draws"] - a["draws"]
            if draws_step and draws_step > 0 and _finite(b.get("draw_ns_delta")):
                draw_ms.append(b["draw_ns_delta"] / 1e6 / draws_step)
            swaps_step = None
            if isinstance(a.get("swap_requests"), int) and isinstance(b.get("swap_requests"), int):
                swaps_step = b["swap_requests"] - a["swap_requests"]
            if swaps_step and swaps_step > 0 and _finite(b.get("swap_ns_delta")):
                swap_ms.append(b["swap_ns_delta"] / 1e6 / swaps_step)
        perf_out["update_interval_ms"] = _stats(intervals)
        perf_out["record_ms_per_update"] = _stats(record_ms)
        perf_out["draw_ms_per_draw"] = _stats(draw_ms)
        perf_out["wait_ms_per_update"] = _stats(wait_ms)
        perf_out["swap_ms_per_swap"] = _stats(swap_ms)
        perf_out["swap_late_ms"] = _stats(swap_late_ms)
        perf_out["overrun_ms"] = _stats(overrun_ms)
        interval_stats = perf_out["update_interval_ms"]
        if interval_stats["mean"] and interval_stats["stddev"] is not None:
            perf_out["stability"]["logic_hz_coefficient_of_variation"] = (
                interval_stats["stddev"] / interval_stats["mean"])
    out["performance"] = perf_out

    # ---- presentation / frames / swaps -----------------------------------
    pres = raw["presentation"]
    event_counts = {}
    for row in pres:
        name = row.get("event") or "unknown"
        event_counts[name] = event_counts.get(name, 0) + 1
    pose_rows = [r for r in pres if r.get("event") in ("pose", "hidden_canonical")]
    pose_ok = [r for r in pose_rows if r.get("result") in (1, True)]
    present_rows = [r for r in pres if r.get("event") == "present"]
    present_rejected = [r for r in pres if r.get("event") == "present_rejected"]
    discard_rows = [r for r in pres if r.get("event") == "discard"]
    hidden_rows = [r for r in pres if r.get("event") == "hidden_canonical"]
    swap_ids = [r.get("swap_id") for r in present_rows if isinstance(r.get("swap_id"), int)]
    frame_ids = [r.get("frame_id") for r in pres if isinstance(r.get("frame_id"), int)]
    pose_durations = [r.get("duration_ns") / 1e6 for r in pose_ok if _finite(r.get("duration_ns"))]
    present_durations = [r.get("duration_ns") / 1e6 for r in present_rows if _finite(r.get("duration_ns"))]
    present_ts = [r.get("mono_ns") for r in present_rows if _finite(r.get("mono_ns"))]
    present_intervals = [(present_ts[i] - present_ts[i - 1]) / 1e6 for i in range(1, len(present_ts))
                         if present_ts[i] >= present_ts[i - 1]]
    pose_end_ts = [r.get("end_ns", r.get("mono_ns")) for r in pose_rows if _finite(r.get("end_ns", r.get("mono_ns")))]
    pose_end_ts.sort()
    pose_intervals = [(pose_end_ts[i] - pose_end_ts[i - 1]) / 1e6 for i in range(1, len(pose_end_ts))
                      if pose_end_ts[i] >= pose_end_ts[i - 1]]
    out["presentation"] = {
        "available": bool(pres),
        "event_counts": event_counts,
        "pose_events": len(pose_rows),
        "pose_succeeded": len(pose_ok),
        "pose_suppressed_events": event_counts.get("pose_suppressed", 0),
        "present_events": len(present_rows),
        "present_rejected_events": len(present_rejected),
        "discard_events": len(discard_rows),
        "hidden_canonical_events": len(hidden_rows),
        "distinct_frame_ids": len(set(frame_ids)) if frame_ids else None,
        "distinct_swap_ids": len(set(swap_ids)) if swap_ids else None,
        "distinct_update_ids": len(set(r.get("update_id") for r in pres
                                       if isinstance(r.get("update_id"), int))) if pres else None,
        "buffer_ids": sorted(set(r.get("buffer_id") for r in pres
                                 if isinstance(r.get("buffer_id"), int))) if pres else [],
        "pose_duration_ms": _stats(pose_durations),
        "present_call_duration_ms": _stats(present_durations),
        "present_return_interval_ms": _stats(present_intervals),
        "distinct_pose_end_interval_ms": _stats(pose_intervals),
        "physical_flip_ids_present": any(r.get("physical_flip_id") is not None for r in pres),
        "note": "present_return_interval_ms is host swap return timing, not panel flip/scanout",
    }

    # ---- audio ------------------------------------------------------------
    audio_rows = raw["audio"]
    pumps = [r for r in audio_rows if r.get("event") == "pump"]
    windows = [r for r in audio_rows if r.get("event") == "window"]
    # Prefer direct duration_ns when present; fall back to timestamps.
    pump_durations = []
    pump_starts = []
    pump_gaps = []
    for r in pumps:
        if _finite(r.get("duration_ns")):
            pump_durations.append(r["duration_ns"] / 1e6)
        elif _finite(r.get("mono_start_ns")) and _finite(r.get("mono_end_ns")) and r["mono_end_ns"] >= r["mono_start_ns"]:
            pump_durations.append((r["mono_end_ns"] - r["mono_start_ns"]) / 1e6)
        if _finite(r.get("mono_start_ns")):
            if pump_starts:
                gap = (r["mono_start_ns"] - pump_starts[-1]) / 1e6
                if gap >= 0:
                    pump_gaps.append(gap)
            pump_starts.append(r["mono_start_ns"])
    pump_intervals = []
    for i in range(1, len(pump_starts)):
        if pump_starts[i] >= pump_starts[i - 1]:
            pump_intervals.append((pump_starts[i] - pump_starts[i - 1]) / 1e6)
    legacy_cfg = config.get("legacy_telemetry_enabled") if isinstance(config, dict) else None
    telemetry_unavailable = legacy_cfg is False
    unavailable_audio = []
    if telemetry_unavailable:
        total_samples = total_low = total_empty = None
        mins = maxs = []
        signal_totals = {key: None for key in (
            "signal_generated_frames_delta", "signal_generated_nonzero_frames_delta",
            "signal_queued_frames_delta", "signal_queued_nonzero_frames_delta",
            "signal_unavailable_frames_delta", "signal_oversize_frames_delta")}
        peaks = {key: None for key in (
            "signal_generated_peak_l", "signal_generated_peak_r",
            "signal_queued_peak_l", "signal_queued_peak_r")}
        unavailable_audio.extend(["queue_samples", "queue_low_samples", "queue_empty_samples",
                                  "queue_min_frames", "queue_max_frames",
                                  "signal_totals", "signal_peaks"])
    else:
        total_samples = sum(r.get("queue_samples", 0) for r in windows if isinstance(r.get("queue_samples"), int))
        total_low = sum(r.get("queue_low_samples", 0) for r in windows if isinstance(r.get("queue_low_samples"), int))
        total_empty = sum(r.get("queue_empty_samples", 0) for r in windows if isinstance(r.get("queue_empty_samples"), int))
        mins = [r.get("queue_min_frames") for r in windows if r.get("queue_samples") and _finite(r.get("queue_min_frames"))]
        maxs = [r.get("queue_max_frames") for r in windows if r.get("queue_samples") and _finite(r.get("queue_max_frames"))]
        signal_totals = {}
        for key in ("signal_generated_frames_delta", "signal_generated_nonzero_frames_delta",
                    "signal_queued_frames_delta", "signal_queued_nonzero_frames_delta",
                    "signal_unavailable_frames_delta", "signal_oversize_frames_delta"):
            vals = [r.get(key) for r in windows if _finite(r.get(key))]
            signal_totals[key] = sum(vals) if vals else None
        peaks = {}
        for key in ("signal_generated_peak_l", "signal_generated_peak_r",
                    "signal_queued_peak_l", "signal_queued_peak_r"):
            vals = [r.get(key) for r in windows if _finite(r.get(key))]
            peaks[key] = max(vals) if vals else None
    last_window = windows[-1] if windows else None
    audio_out = {
        "available": bool(audio_rows),
        "pump_count": len(pumps),
        "window_count": len(windows),
        "pcm_scan_enabled": None if legacy_cfg is None else not telemetry_unavailable,
        "queue_observation_enabled": None if legacy_cfg is None else not telemetry_unavailable,
        "unavailable_fields": unavailable_audio,
        "pump_duration_ms": _stats(pump_durations),
        "pump_interval_ms": _stats(pump_intervals),
        "pump_start_gap_ms": _stats(pump_gaps),
        "boundary_pumps": sum(1 for r in pumps if r.get("boundary") == 1),
        "wait_pumps": sum(1 for r in pumps if r.get("boundary") == 0),
        "queue_samples": None if telemetry_unavailable else (total_samples if windows else None),
        "queue_low_samples": None if telemetry_unavailable else (total_low if windows else None),
        "queue_empty_samples": None if telemetry_unavailable else (total_empty if windows else None),
        "queue_min_frames": min(mins) if mins else None,
        "queue_max_frames": max(maxs) if maxs else None,
        "signal_totals": signal_totals,
        "signal_peaks": peaks,
        "signal_nonzero_ratio": None,
        "submitted_frames_total": last_window.get("submitted_frames_total") if last_window else None,
        "rejected_frames_total": last_window.get("rejected_frames_total") if last_window else None,
        "resyncs_total": last_window.get("resyncs_total") if last_window else None,
        "prime_completions_total": last_window.get("prime_completions_total") if last_window else None,
        "empty_queue_observations_total": last_window.get("empty_queue_observations_total") if last_window else None,
        "rejected_submissions_total": last_window.get("rejected_submissions_total") if last_window else None,
        "note": "queue observations are at scheduled mixer points, not ALSA xruns or device latency",
    }
    gen = signal_totals.get("signal_generated_frames_delta")
    nz = signal_totals.get("signal_generated_nonzero_frames_delta")
    if _finite(gen) and _finite(nz) and gen > 0:
        audio_out["signal_nonzero_ratio"] = nz / gen
    out["audio"] = audio_out

    # ---- GPU / system samples --------------------------------------------
    def sample_domain(domain, event_name, fields):
        rows = [r for r in raw[domain] if r.get("event") == event_name]
        res = {"available": bool(rows), "samples": len(rows), "fields": {}, "unavailable_fields": []}
        for field in fields:
            vals = [r.get(field) for r in rows if _finite(r.get(field))]
            if vals:
                res["fields"][field] = _stats(vals)
            else:
                res["fields"][field] = None
                res["unavailable_fields"].append(field)
        return res

    out["gpu"] = sample_domain("gpu", "gpu", (
        "gpu_clock_mhz", "gpu_max_mhz", "gpu_temp_c", "gpu_fragment_pct",
        "gpu_tiler_pct", "gpu_mem_total_mib", "gpu_mem_resident_mib",
        "gpu_mem_active_mib", "gpu_mem_shared_mib", "gpu_mem_purgeable_mib",
    ))
    out["gpu"]["profiling_samples"] = [r.get("gpu_profiling") for r in raw["gpu"]
                                       if r.get("event") == "gpu" and r.get("gpu_profiling") is not None]
    out["system"] = sample_domain("system", "system", (
        "cpu_process_pct", "cpu_system_pct", "rss_mib", "mem_total_mib",
        "mem_available_mib", "cpu_policy0_mhz", "cpu_temp_c",
    ))

    # ---- latency ----------------------------------------------------------
    latency_values = []
    for domain in JSONL_FILES:
        for row in raw[domain]:
            for key in ("input_to_present_ms", "latency_ms"):
                if _finite(row.get(key)):
                    latency_values.append(row[key])
    out["latency"] = {
        "available": bool(latency_values),
        "input_to_present_ms": _stats(latency_values),
        "note": None if latency_values else
        "unavailable: diagnostic records carry no input timestamp or physical flip completion",
    }
    out["missing_summary_fields"] = {
        "physical_flips": out["physical_flips"] is None,
        "physical_fps": out["physical_fps"] is None,
    }
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("session", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    result = analyze_session(args.session)
    text = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    else:
        print(text, end="")


if __name__ == "__main__":
    main()
