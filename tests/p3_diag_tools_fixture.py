#!/usr/bin/env python3
"""Synthetic fixture for the offline Phase III session analysis tools."""
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools" / "phase3"


def load(name, filename):
    spec = importlib.util.spec_from_file_location(name, TOOLS / filename)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def write_json(path, obj):
    path.write_text(json.dumps(obj, sort_keys=True) + "\n", encoding="utf-8")


def write_jsonl(path, rows):
    path.write_text("".join(json.dumps(r, sort_keys=True) + "\n" for r in rows), encoding="utf-8")


def make_session(root, name, build_id="build-aaaa", target=60,
                 record_deltas=(10_000_000, 12_000_000, 14_000_000, 16_000_000),
                 update_ids=(1, 2, 3, 4, 5), latency=False, legacy_telemetry=True):
    d = root / name
    d.mkdir()
    write_json(d / "build-info.json", {
        "schema": 1, "session_id": name, "build_id": build_id,
        "native_commit": "a" * 40, "source_sha256": "b" * 64,
        "timestamp_domain": "CLOCK_MONOTONIC",
    })
    write_json(d / "configuration.json", {
        "schema": 1, "session_id": name, "build_id": build_id,
        "requested_profile": "diagnostic", "effective_profile": "diagnostic",
        "legacy_telemetry_enabled": legacy_telemetry,
        "backend": {"requested": "sdl-handheld", "effective": "offscreen", "fallback_reason": None,
                    "renderer": "panfrost"},
        "display": {"desktop": False, "drawable_w": 640, "drawable_h": 960},
        "mode": {"available": True, "presentation_target_hz": target,
                 "resolution_preset_effective": 2, "width": 640, "height": 480,
                 "logic_target_hz": 20, "budget_admission": False, "audio_first": True},
        "physical_flip_source": "unavailable",
    })
    write_json(d / "summary.json", {"schema": 1, "session_id": name, "status": "completed",
                                    "physical_flips": None, "physical_fps": None})
    perf_rows = []
    mono = 1_000_000_000
    draws = 0
    swaps = 0
    canonical = 0
    interp = 0
    dropped = 0
    for i, uid in enumerate(update_ids):
        mono += 50_000_000 if i else 0
        record_delta = record_deltas[i % len(record_deltas)]
        draws_step = 3
        swaps_step = 3 if i > 0 else 0
        draws += draws_step
        swaps += swaps_step
        canonical += 1
        interp += 2
        if i == 3:
            dropped += 1
        row = {
            "schema": 1, "kind": "performance", "event": "update",
            "domain": "CLOCK_MONOTONIC", "mono_ns": mono, "update_id": uid,
            "target_hz": target, "resolution": "640x480", "resolution_preset": 2,
            "presentation_epoch": 1, "present_hz": target, "half_cadence": 0,
            "audio_first": 1, "budget_admission": 0,
            "logic_updates": uid, "draws": draws, "canonical_draws": canonical,
            "interpolated_draws": interp, "hidden_canonical": 0, "swap_requests": swaps,
            "dropped_intermediates": dropped, "suppressed_intermediates": dropped,
            "late_intermediates": 0, "rejected_intermediates": 0,
            "budget_intermediates": 0, "owner_skips": 0,
            "expired_drawn_before_wait": 0, "expired_drawn_after_wait": 0,
            "owner_interrupted_intermediates": 0, "owner_interrupted_canonical": 0,
            "late_updates": 0, "failed_canonical": 0, "visible_canonical_fallbacks": 0,
            "record_ns_total": sum(record_deltas[:i + 1]),
            "draw_ns_total": 3_000_000 * (i + 1) * 3,
            "wait_ns_total": 2_000_000 * (i + 1),
            "swap_ns_total": 1_000_000 * swaps,
            "audio_boundary_ns_total": 4_000_000 * (i + 1),
            "owner_boundary_ns_total": 0,
            "draw_deadline_misses_total": 0, "swap_deadline_misses_total": 0,
            "swap_late_ns_total": 0, "overrun_updates_total": 0, "overrun_ns_total": 0,
            "record_ns_delta": record_delta,
            "draw_ns_delta": 9_000_000,
            "wait_ns_delta": 2_000_000,
            "swap_ns_delta": 3_000_000 if i else 0,
            "audio_boundary_ns_delta": 4_000_000,
            "owner_boundary_ns_delta": 0,
            "draw_deadline_misses_delta": 0, "swap_deadline_misses_delta": 0,
            "swap_late_ns_delta": 0, "overrun_updates_delta": 0, "overrun_ns_delta": 0,
            "swap_lead_ns": 500_000, "swap_lead_valid": 1,
        }
        if latency and i == 2:
            row["input_to_present_ms"] = 55.5
        perf_rows.append(row)
    write_jsonl(d / "performance.jsonl", perf_rows)
    pres_rows = []
    swap_id = 0
    for i, uid in enumerate(update_ids):
        for pose in (1, 2, 3):
            start = mono - 50_000_000 + (i * 0) + pose * 1_000_000
            ok = 0 if (uid == 4 and pose == 2) else 1
            pres_rows.append({
                "schema": 1, "kind": "presentation", "event": "pose",
                "domain": "CLOCK_MONOTONIC", "mono_ns": start + 500_000,
                "start_ns": start, "duration_ns": 500_000,
                "update_id": uid, "frame_id": uid, "pose_num": pose, "pose_den": 3,
                "hidden": 0, "result": ok, "swap_id": None, "token_id": None,
                "buffer_id": None, "physical_flip_id": None, "physical_flip_ns": None,
            })
            if uid == 4 and pose == 2:
                pres_rows.append({
                    "schema": 1, "kind": "presentation", "event": "pose_suppressed",
                    "domain": "CLOCK_MONOTONIC", "mono_ns": start + 200_000,
                    "start_ns": start, "duration_ns": 200_000,
                    "update_id": uid, "frame_id": uid, "pose_num": pose, "pose_den": 3,
                    "hidden": 0, "result": 0, "swap_id": None, "token_id": None,
                    "buffer_id": None, "physical_flip_id": None, "physical_flip_ns": None,
                })
                continue
            if ok:
                swap_id += 1
                pres_rows.append({
                    "schema": 1, "kind": "presentation", "event": "present",
                    "domain": "CLOCK_MONOTONIC", "mono_ns": start + 900_000 + (swap_id % 2) * 80_000,
                    "start_ns": start + 800_000, "duration_ns": 180_000,
                    "update_id": uid, "frame_id": uid, "pose_num": pose, "pose_den": 3,
                    "hidden": 0, "result": 1, "swap_id": swap_id, "token_id": swap_id,
                    "buffer_id": None, "physical_flip_id": None, "physical_flip_ns": None,
                })
                if i == 2 and pose == 1:
                    pres_rows.append({
                        "schema": 1, "kind": "presentation", "event": "discard",
                        "domain": "CLOCK_MONOTONIC", "mono_ns": start + 950_000,
                        "start_ns": None, "duration_ns": None,
                        "update_id": uid, "frame_id": uid, "pose_num": pose, "pose_den": 3,
                        "hidden": 0, "result": 0, "swap_id": None, "token_id": None,
                        "buffer_id": None, "physical_flip_id": None, "physical_flip_ns": None,
                    })
    write_jsonl(d / "presentation.jsonl", pres_rows)
    audio_rows = []
    for i, uid in enumerate(update_ids):
        audio_rows.append({
            "schema": 1, "kind": "audio", "event": "pump", "domain": "CLOCK_MONOTONIC",
            "mono_start_ns": mono + 50_000_000 - 40_000_000 + i * 16_000_000,
            "mono_end_ns": mono + 50_000_000 - 40_000_000 + i * 16_000_000 + 2_000_000,
            "duration_ns": 2_000_000, "update_id": uid, "boundary": 1 if i % 2 == 0 else 0,
            "audio_first": 1,
        })
    audio_window = {
        "schema": 1, "kind": "audio", "event": "window", "domain": "CLOCK_MONOTONIC",
        "mono_ns": mono, "update_id": update_ids[-1], "signal_reset": 0,
        "audio_pumps_total": len(update_ids), "queue_samples": 10, "queue_low_samples": 2,
        "queue_empty_samples": 0, "queue_min_frames": 420, "queue_max_frames": 900,
        "prime_target_frames": 1024, "queued_frames": 600, "device_buffer_frames": 512,
        "started": 1, "submitted_frames_total": 4096, "rejected_frames_total": 0,
        "resyncs_total": 0, "prime_completions_total": 1,
        "empty_queue_observations_total": 0, "rejected_submissions_total": 0,
        "signal_generated_frames_delta": 4000, "signal_generated_nonzero_frames_delta": 2000,
        "signal_generated_peak_l": 12000, "signal_generated_peak_r": 9000,
        "signal_queued_frames_delta": 4000, "signal_queued_nonzero_frames_delta": 2000,
        "signal_queued_peak_l": 12000, "signal_queued_peak_r": 9000,
        "signal_unavailable_frames_delta": 0, "signal_oversize_frames_delta": 0,
    }
    if not legacy_telemetry:
        audio_window.update({"queue_samples": 0, "queue_low_samples": 0,
                             "queue_empty_samples": 0, "queue_min_frames": 0,
                             "queue_max_frames": 0})
        for k in list(audio_window):
            if k.startswith("signal_") and k != "signal_reset":
                audio_window[k] = 0
    audio_rows.append(audio_window)
    write_jsonl(d / "audio.jsonl", audio_rows)
    write_jsonl(d / "gpu.jsonl", [
        {"schema": 1, "kind": "sample", "event": "gpu", "domain": "CLOCK_MONOTONIC",
         "mono_ns": mono, "gpu_clock_mhz": 800.0, "gpu_max_mhz": None,
         "gpu_temp_c": 45.5, "gpu_fragment_pct": None, "gpu_tiler_pct": None,
         "gpu_mem_total_mib": None, "gpu_mem_resident_mib": None,
         "gpu_mem_active_mib": None, "gpu_mem_shared_mib": None,
         "gpu_mem_purgeable_mib": None, "gpu_profiling": None},
    ])
    write_jsonl(d / "system.jsonl", [
        {"schema": 1, "kind": "sample", "event": "system", "domain": "CLOCK_MONOTONIC",
         "mono_ns": mono, "cpu_process_pct": 44.0, "cpu_system_pct": 12.0,
         "rss_mib": 180.0, "mem_total_mib": 4096.0, "mem_available_mib": 2500.0,
         "cpu_policy0_mhz": 1992.0, "cpu_temp_c": 46.0, "cpu_sensor": "cpu-thermal"},
    ])
    (d / "errors.log").write_text("", encoding="utf-8")
    return d


def main():
    analyzer = load("rgds_p3_analyze", "analyze-session.py")
    compare = load("rgds_p3_compare", "compare-sessions.py")
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        a = make_session(root, "session-a", record_deltas=(10_000_000, 12_000_000, 14_000_000, 16_000_000))
        b = make_session(root, "session-b", record_deltas=(8_000_000, 10_000_000, 12_000_000, 14_000_000))
        c = make_session(root, "session-c", target=30, update_ids=(1, 2))
        d_missing = root / "session-missing"
        d_missing.mkdir()
        write_json(d_missing / "build-info.json", {"build_id": "build-aaaa"})
        res_a = analyzer.analyze_session(a)
        assert res_a["physical_fps"] is None and res_a["physical_flips"] is None
        assert res_a["physical_flip_evidence"] == "unavailable"
        perf = res_a["performance"]
        assert perf["available"] and perf["distinct_update_ids"] == 5
        assert perf["record_count"] == 5
        # record_ns_delta values for records 1..4: 12,14,16,10 ms
        st = perf["record_ms_per_update"]
        assert abs(st["mean"] - 13.0) < 1e-9
        assert abs(st["median"] - 13.0) < 1e-9
        assert abs(st["p95"] - 16.0) < 1e-9
        assert abs(st["p99"] - 16.0) < 1e-9
        assert abs(st["worst"] - 16.0) < 1e-9
        assert st["jitter"] is not None and st["jitter"] > 0
        assert perf["logic_hz"] is not None and perf["host_swap_hz"] is not None
        assert perf["lost_slots"]["dropped_intermediates_pre_draw"] == 1
        assert perf["stability"]["logic_hz_coefficient_of_variation"] is not None
        pres = res_a["presentation"]
        assert pres["pose_events"] == 15
        assert pres["pose_suppressed_events"] == 1
        assert pres["present_events"] == 14
        assert pres["discard_events"] == 1
        assert pres["distinct_frame_ids"] == 5
        assert pres["physical_flip_ids_present"] is False
        audio = res_a["audio"]
        assert audio["pump_count"] == 5 and audio["window_count"] == 1
        assert audio["queue_samples"] == 10 and audio["queue_empty_samples"] == 0
        assert abs(audio["signal_nonzero_ratio"] - 0.5) < 1e-9
        assert abs(audio["pump_duration_ms"]["mean"] - 2.0) < 1e-9
        # Telemetry=0 sessions carry zeros in JSONL; analyzer must expose them
        # as unavailable/null instead of reporting a silent zero-PCM session.
        no_t = make_session(root, "session-notel", legacy_telemetry=False)
        no_t_audio = analyzer.analyze_session(no_t)["audio"]
        assert no_t_audio["pcm_scan_enabled"] is False
        assert no_t_audio["queue_samples"] is None and no_t_audio["queue_empty_samples"] is None
        assert all(v is None for v in no_t_audio["signal_totals"].values())
        assert "queue_samples" in no_t_audio["unavailable_fields"]
        gpu = res_a["gpu"]
        assert gpu["fields"]["gpu_clock_mhz"]["mean"] == 800.0
        assert gpu["fields"]["gpu_fragment_pct"] is None
        assert "gpu_fragment_pct" in gpu["unavailable_fields"]
        sysdom = res_a["system"]
        assert sysdom["fields"]["cpu_process_pct"]["mean"] == 44.0
        assert res_a["latency"]["available"] is False
        # Synthetic latency field is summarized when present.
        lat = make_session(root, "session-latency", latency=True)
        assert analyzer.analyze_session(lat)["latency"]["input_to_present_ms"]["mean"] == 55.5
        # Missing files/fields stay unavailable.
        missing = analyzer.analyze_session(d_missing)
        assert "performance.jsonl" in missing["missing_files"]
        assert missing["performance"]["available"] is False
        assert missing["performance"]["logic_hz"] is None
        assert missing["audio"]["pump_count"] == 0
        assert missing["gpu"]["available"] is False
        # Paired A/B by matching config/build/update IDs.
        ab = compare.compare_sessions(a, b)
        assert ab["paired"] is True and ab["classification"] == "paired_ab_comparison"
        assert ab["physical_fps"] is None and ab["flip_conversion"] == "not_performed_without_physical_flip_evidence"
        diff = ab["paired_metrics_b_minus_a"]["record_ns_delta"]
        assert abs(diff["mean_diff"] - (-2_000_000)) < 1e-9
        # Unpaired config / ID differences must warn and not claim pairing.
        ac = compare.compare_sessions(a, c)
        assert ac["paired"] is False
        assert any("configuration_mismatch" in w for w in ac["warnings"])
        assert any("unpaired_update_ids" in w for w in ac["warnings"])
        assert ac["paired_metrics_b_minus_a"] is None
        assert ac["physical_fps"] is None
        # CLI tools work and emit Markdown + JSON.
        out_json = root / "analysis.json"
        subprocess.run([sys.executable, str(TOOLS / "analyze-session.py"), str(a),
                        "--output", str(out_json)], check=True)
        assert json.loads(out_json.read_text())["performance"]["record_count"] == 5
        cmp_json = root / "compare.json"
        subprocess.run([sys.executable, str(TOOLS / "compare-sessions.py"), str(a), str(b),
                        "--output", str(cmp_json)], check=True)
        assert json.loads(cmp_json.read_text())["paired"] is True
        md_out = root / "report.md"
        json_out = root / "report.json"
        subprocess.run([sys.executable, str(TOOLS / "generate-report.py"), str(a), str(b),
                        "--compare", "--out", str(md_out), "--json-out", str(json_out)], check=True)
        md = md_out.read_text()
        assert "Physical proof" in md and "unavailable" in md and "A/B comparison" in md
        assert "Physical FPS conversion" in md
        rep = json.loads(json_out.read_text())
        assert rep["physical_fps"] is None and rep["comparison"]["paired"] is True
        # Missing-fields report also renders without crashing.
        md2 = subprocess.run([sys.executable, str(TOOLS / "generate-report.py"), str(d_missing)],
                             check=True, capture_output=True, text=True).stdout
        assert "unavailable" in md2
    print("PASS: p3 diagnostic analysis, paired/unpaired comparison and report generation fixtures")


if __name__ == "__main__":
    main()
