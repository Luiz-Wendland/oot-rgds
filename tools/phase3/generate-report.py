#!/usr/bin/env python3
"""Generate Markdown and JSON reports from Phase III diagnostic sessions."""
import argparse
import importlib.util
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent


def _load(name, filename):
    spec = importlib.util.spec_from_file_location(name, HERE / filename)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _fmt(value, digits=3):
    if value is None:
        return "unavailable"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        if abs(value) >= 100:
            return f"{value:.1f}"
        return f"{value:.{digits}f}"
    return str(value)


def _stat_line(label, stat):
    if not stat or not stat.get("count"):
        return f"| {label} | unavailable | unavailable | unavailable | unavailable | unavailable | unavailable |"
    return (f"| {label} | {_fmt(stat.get('mean'))} | {_fmt(stat.get('median'))} | "
            f"{_fmt(stat.get('p95'))} | {_fmt(stat.get('p99'))} | {_fmt(stat.get('worst'))} | "
            f"{_fmt(stat.get('jitter'))} |")


def _session_markdown(session_dir, analysis):
    cfg = analysis.get("configuration") or {}
    build = analysis.get("build_info") or {}
    perf = analysis.get("performance") or {}
    pres = analysis.get("presentation") or {}
    audio = analysis.get("audio") or {}
    gpu = analysis.get("gpu") or {}
    system = analysis.get("system") or {}
    lines = []
    title = cfg.get("session_id") or Path(session_dir).name
    lines.append(f"## Session `{title}`")
    lines.append("")
    lines.append(f"- Directory: `{session_dir}`")
    lines.append(f"- Build ID: `{build.get('build_id')}` (native `{build.get('native_commit')}`, source `{build.get('source_sha256')}`)")
    lines.append(f"- Profile requested/effective: `{cfg.get('requested_profile')}` / `{cfg.get('effective_profile')}`")
    lines.append(f"- Legacy telemetry enabled: `{_fmt(cfg.get('legacy_telemetry_enabled'))}`")
    backend = cfg.get("backend") or {}
    mode = cfg.get("mode") or {}
    lines.append(f"- Backend requested/effective/fallback: `{_fmt(backend.get('requested'))}` / "
                 f"`{_fmt(backend.get('effective'))}` / `{_fmt(backend.get('fallback_reason'))}` (renderer `{_fmt(backend.get('renderer'))}`)")
    lines.append(f"- Effective mode: target `{_fmt(mode.get('presentation_target_hz'))}` Hz, "
                 f"resolution preset `{_fmt(mode.get('resolution_preset_effective'))}` = "
                 f"`{_fmt(mode.get('width'))}x{_fmt(mode.get('height'))}`, budget_admission `{_fmt(mode.get('budget_admission'))}`, "
                 f"audio_first `{_fmt(mode.get('audio_first'))}`")
    lines.append(f"- Physical proof: flips `{_fmt(analysis.get('physical_flips'))}`, FPS `{_fmt(analysis.get('physical_fps'))}` "
                 f"({analysis.get('physical_flip_evidence')})")
    if analysis.get("missing_files"):
        lines.append("- Missing files: " + ", ".join(f"`{x}`" for x in analysis["missing_files"]))
    malformed = {k: len(v) for k, v in (analysis.get("malformed_lines") or {}).items() if v}
    if malformed:
        lines.append("- Malformed JSONL lines: " + ", ".join(f"{k}={v}" for k, v in sorted(malformed.items())))
    lines.append("")
    lines.append("### Performance / timing summary")
    lines.append("")
    lines.append("| Metric | Mean | Median | P95 | P99 | Worst | Jitter |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|")
    lines.append(_stat_line("Update interval (ms)", perf.get("update_interval_ms")))
    lines.append(_stat_line("Record per update (ms)", perf.get("record_ms_per_update")))
    lines.append(_stat_line("Draw per draw (ms)", perf.get("draw_ms_per_draw")))
    lines.append(_stat_line("Wait per update (ms)", perf.get("wait_ms_per_update")))
    lines.append(_stat_line("Swap per swap (ms)", perf.get("swap_ms_per_swap")))
    lines.append(_stat_line("Pose duration (ms)", pres.get("pose_duration_ms")))
    lines.append(_stat_line("Present return interval (ms, not flip)", pres.get("present_return_interval_ms")))
    lines.append("")
    lines.append(f"- Logic Hz (host updates/wall): `{_fmt(perf.get('logic_hz'))}`; "
                 f"host draw Hz: `{_fmt(perf.get('host_draw_hz'))}`; "
                 f"host swap request Hz: `{_fmt(perf.get('host_swap_hz'))}` (not physical FPS)")
    lines.append(f"- Distinct update IDs: `{_fmt(perf.get('distinct_update_ids'))}`; "
                 f"distinct frame IDs: `{_fmt(pres.get('distinct_frame_ids'))}`; "
                 f"distinct swap/token IDs: `{_fmt(pres.get('distinct_swap_ids'))}`")
    lost = perf.get("lost_slots") or {}
    lines.append(f"- Pre-draw dropped intermediates delta: `{_fmt(lost.get('dropped_intermediates_pre_draw'))}`; "
                 f"breakdown `{json.dumps(lost.get('breakdown'), sort_keys=True)}`; "
                 f"post-draw unswapped `{json.dumps(lost.get('post_draw_unswapped'), sort_keys=True)}`")
    lines.append(f"- Stability: update-interval CV `{_fmt((perf.get('stability') or {}).get('logic_hz_coefficient_of_variation'))}`; "
                 f"out-of-order timestamps `{_fmt(perf.get('out_of_order_timestamps'))}`")
    lines.append("")
    lines.append("### Presentation")
    lines.append("")
    lines.append(f"- Events: `{json.dumps(pres.get('event_counts'), sort_keys=True)}`")
    lines.append(f"- Poses `{pres.get('pose_events')}` (ok `{pres.get('pose_succeeded')}`), hidden `{pres.get('hidden_canonical_events')}`, "
                 f"present `{pres.get('present_events')}`, rejected `{pres.get('present_rejected_events')}`, discards `{pres.get('discard_events')}`")
    lines.append(f"- Physical flip IDs present: `{_fmt(pres.get('physical_flip_ids_present'))}`; "
                 f"buffer IDs `{json.dumps(pres.get('buffer_ids'))}`")
    lines.append("")
    lines.append("### Audio")
    lines.append("")
    lines.append("| Metric | Mean | Median | P95 | P99 | Worst | Jitter |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|")
    lines.append(_stat_line("Mixer pump duration (ms)", audio.get("pump_duration_ms")))
    lines.append(_stat_line("Mixer pump interval (ms)", audio.get("pump_interval_ms")))
    lines.append("")
    lines.append(f"- Pumps `{audio.get('pump_count')}` (boundary `{audio.get('boundary_pumps')}`, wait `{audio.get('wait_pumps')}`); "
                 f"windows `{audio.get('window_count')}`; queue samples `{_fmt(audio.get('queue_samples'))}`, "
                 f"low `{_fmt(audio.get('queue_low_samples'))}`, empty `{_fmt(audio.get('queue_empty_samples'))}`, "
                 f"min/max frames `{_fmt(audio.get('queue_min_frames'))}`/`{_fmt(audio.get('queue_max_frames'))}`")
    lines.append(f"- Signal totals: `{json.dumps(audio.get('signal_totals'), sort_keys=True)}`; "
                 f"non-zero ratio `{_fmt(audio.get('signal_nonzero_ratio'))}`; "
                 f"submitted/rejected/resyncs `{_fmt(audio.get('submitted_frames_total'))}`/"
                 f"`{_fmt(audio.get('rejected_frames_total'))}`/`{_fmt(audio.get('resyncs_total'))}`")
    lines.append("")
    lines.append("### GPU / System / Latency")
    lines.append("")
    for label, block in (("GPU", gpu), ("System", system)):
        fields = block.get("fields") or {}
        parts = []
        for name, stat in fields.items():
            parts.append(f"{name}={_fmt(stat.get('mean') if stat else None)}")
        lines.append(f"- {label} samples `{_fmt(block.get('samples'))}`: " + ", ".join(parts))
        if block.get("unavailable_fields"):
            lines.append(f"- {label} unavailable fields: " + ", ".join(f"`{x}`" for x in block["unavailable_fields"]))
    latency = analysis.get("latency") or {}
    lines.append(f"- Latency input->present: available `{_fmt(latency.get('available'))}`; "
                 f"{latency.get('note') or _fmt((latency.get('input_to_present_ms') or {}).get('mean'))}")
    if analysis.get("errors_log"):
        lines.append(f"- errors.log lines `{analysis['errors_log'].get('lines')}`, crash records `{analysis['errors_log'].get('crash_records')}`")
    lines.append("")
    return lines


def generate(sessions, do_compare=False):
    analyzer = _load("rgds_p3_analyze", "analyze-session.py")
    analyses = [analyzer.analyze_session(s) for s in sessions]
    comparison = None
    if do_compare:
        if len(sessions) != 2:
            raise SystemExit("--compare requires exactly two sessions")
        compare_mod = _load("rgds_p3_compare", "compare-sessions.py")
        comparison = compare_mod.compare_sessions(sessions[0], sessions[1])
    report_json = {
        "schema": 1,
        "classification": "offline_diagnostic_report",
        "physical_fps": None,
        "physical_flip_evidence": "unavailable",
        "notes": [
            "All intra-session timestamps are CLOCK_MONOTONIC nanoseconds.",
            "Host swap requests/return intervals are not panel flips; no physical FPS is inferred.",
            "Missing files/fields are reported as unavailable/null and are never imputed.",
        ],
        "sessions": analyses,
        "comparison": comparison,
    }
    lines = [
        "# Phase III RX DS Diagnostic Report",
        "",
        "Generated offline from JSONL session data. No physical FPS/flip claim is made: "
        "these diagnostics do not contain DRM page-flip completion timestamps.",
        "",
    ]
    for session_dir, analysis in zip(sessions, analyses):
        lines.extend(_session_markdown(session_dir, analysis))
    if comparison is not None:
        lines.append("## A/B comparison")
        lines.append("")
        lines.append(f"- Paired: `{_fmt(comparison['paired'])}`; configuration match `{_fmt(comparison['configuration_match'])}`; "
                     f"build match `{_fmt(comparison['build_match'])}`")
        if comparison.get("warnings"):
            lines.append("- Warnings:")
            for warning in comparison["warnings"]:
                lines.append(f"  - {warning}")
        lines.append(f"- Physical FPS conversion: `{comparison['flip_conversion']}`")
        lines.append("")
        lines.append("| Metric | A | B | B-A |")
        lines.append("|---|---:|---:|---:|")
        for key, row in sorted((comparison.get("side_by_side_summary_metrics") or {}).items()):
            lines.append(f"| {key} | {_fmt(row.get('a'))} | {_fmt(row.get('b'))} | {_fmt(row.get('delta_b_minus_a'))} |")
        paired = comparison.get("paired_metrics_b_minus_a")
        if paired:
            lines.append("")
            lines.append("Paired per-update differences (B-A, ns unless noted):")
            lines.append("")
            lines.append("| Field | Count | Mean diff | Median diff | Min | Max | Mean abs |")
            lines.append("|---|---:|---:|---:|---:|---:|---:|")
            for key, stat in sorted(paired.items()):
                if stat:
                    lines.append(f"| {key} | {stat['count']} | {_fmt(stat['mean_diff'], 2)} | "
                                 f"{_fmt(stat['median_diff'], 2)} | {_fmt(stat['min_diff'], 2)} | "
                                 f"{_fmt(stat['max_diff'], 2)} | {_fmt(stat['mean_abs_diff'], 2)} |")
                else:
                    lines.append(f"| {key} | unavailable | unavailable | unavailable | unavailable | unavailable | unavailable |")
        lines.append("")
    return report_json, "\n".join(lines) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sessions", nargs="+", type=Path)
    p.add_argument("--compare", action="store_true", help="emit A/B section (two sessions)")
    p.add_argument("--out", type=Path, help="Markdown output path (default stdout)")
    p.add_argument("--json-out", type=Path, help="JSON output path")
    args = p.parse_args()
    report_json, markdown = generate(args.sessions, args.compare)
    if args.json_out:
        args.json_out.write_text(json.dumps(report_json, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    if args.out:
        args.out.write_text(markdown, encoding="utf-8")
    else:
        print(markdown, end="")


if __name__ == "__main__":
    main()
