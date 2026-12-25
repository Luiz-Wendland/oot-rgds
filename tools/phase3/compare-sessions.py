#!/usr/bin/env python3
"""Compare two Phase III diagnostic sessions (A/B).

Pairing is by identical build/configuration and identical update IDs.
Configuration/build/count/ID mismatches produce explicit warnings and
`paired=false`; unpaired summaries are never presented as matched evidence.
Host swap return intervals are never converted into physical FPS because
these sessions carry no physical flip/scanout timestamps.
"""
import argparse
import importlib.util
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent


def _load_analyzer():
    path = HERE / "analyze-session.py"
    spec = importlib.util.spec_from_file_location("rgds_p3_analyze", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _flatten(obj, prefix=""):
    out = {}
    if isinstance(obj, dict):
        for key, value in obj.items():
            name = f"{prefix}.{key}" if prefix else key
            if isinstance(value, dict):
                out.update(_flatten(value, name))
            elif isinstance(value, list):
                out[name] = json.dumps(value, sort_keys=True)
            else:
                out[name] = value
    return out


def _session_update_records(session):
    analyzer = _load_analyzer()
    records, _, errors = analyzer._read_jsonl(Path(session) / "performance.jsonl")
    updates = {}
    duplicates = []
    for row in records:
        if row.get("kind") != "performance" or row.get("event") != "update":
            continue
        uid = row.get("update_id")
        if not isinstance(uid, int) or isinstance(uid, bool):
            continue
        if uid in updates:
            duplicates.append(uid)
        else:
            updates[uid] = row
    return updates, duplicates, errors


def _difference_metrics(a_rows, b_rows):
    keys = (
        "record_ns_delta", "draw_ns_delta", "wait_ns_delta", "swap_ns_delta",
        "audio_boundary_ns_delta", "owner_boundary_ns_delta",
        "swap_late_ns_delta", "overrun_ns_delta",
    )
    common = sorted(set(a_rows) & set(b_rows))
    result = {"common_update_ids": len(common), "metrics": {}}
    if not common:
        return result
    for key in keys:
        diffs = []
        for uid in common:
            av = a_rows[uid].get(key)
            bv = b_rows[uid].get(key)
            if isinstance(av, (int, float)) and not isinstance(av, bool) and \
               isinstance(bv, (int, float)) and not isinstance(bv, bool):
                diffs.append(bv - av)
        if not diffs:
            result["metrics"][key] = None
            continue
        ordered = sorted(diffs)
        n = len(diffs)
        a_vals = [a_rows[uid].get(key) for uid in common]
        b_vals = [b_rows[uid].get(key) for uid in common]
        result["metrics"][key] = {
            "count": n,
            "mean_diff": sum(diffs) / n,
            "median_diff": ordered[(50 * n + 99) // 100 - 1],
            "min_diff": min(diffs),
            "max_diff": max(diffs),
            "mean_abs_diff": sum(abs(x) for x in diffs) / n,
            "mean_a": sum(float(v) for v in a_vals if isinstance(v, (int, float)) and not isinstance(v, bool)) / n,
            "mean_b": sum(float(v) for v in b_vals if isinstance(v, (int, float)) and not isinstance(v, bool)) / n,
        }
    return result


def _summary_metric(analysis, path):
    cur = analysis
    for part in path.split("."):
        if not isinstance(cur, dict):
            return None
        cur = cur.get(part)
    return cur if isinstance(cur, (int, float)) and not isinstance(cur, bool) and math.isfinite(cur) else None


def compare_sessions(session_a, session_b):
    analyzer = _load_analyzer()
    a = analyzer.analyze_session(session_a)
    b = analyzer.analyze_session(session_b)
    warnings = []
    config_a = _flatten(a.get("configuration") or {})
    config_b = _flatten(b.get("configuration") or {})
    ignore = {"session_id", "updated_at_utc"}
    keys = sorted((set(config_a) | set(config_b)) - ignore)
    mismatches = []
    for key in keys:
        if config_a.get(key) != config_b.get(key):
            mismatches.append({"key": key, "a": config_a.get(key), "b": config_b.get(key)})
    config_match = not mismatches
    if mismatches:
        warnings.append("configuration_mismatch: %d field(s) differ; paired comparison invalid" % len(mismatches))
    build_a = (a.get("build_info") or {}).get("build_id")
    build_b = (b.get("build_info") or {}).get("build_id")
    build_match = build_a == build_b and build_a is not None
    if not build_match:
        warnings.append(f"build_mismatch: a={build_a!r} b={build_b!r}")
    updates_a, dup_a, errors_a = _session_update_records(session_a)
    updates_b, dup_b, errors_b = _session_update_records(session_b)
    if dup_a:
        warnings.append(f"duplicate_update_ids_in_a: {sorted(set(dup_a))[:8]}")
    if dup_b:
        warnings.append(f"duplicate_update_ids_in_b: {sorted(set(dup_b))[:8]}")
    ids_a, ids_b = set(updates_a), set(updates_b)
    common = sorted(ids_a & ids_b)
    missing_in_b = len(ids_a - ids_b)
    missing_in_a = len(ids_b - ids_a)
    if missing_in_a or missing_in_b or len(ids_a) != len(ids_b):
        warnings.append(
            "unpaired_update_ids: only_a=%d only_b=%d common=%d updates_a=%d updates_b=%d"
            % (missing_in_b, missing_in_a, len(common), len(ids_a), len(ids_b)))
    if not common:
        warnings.append("no_common_update_ids: no paired samples")
    paired = bool(config_match and build_match and not dup_a and not dup_b
                  and ids_a == ids_b and len(common) > 0)
    paired_metrics = _difference_metrics(updates_a, updates_b)["metrics"] if paired else None
    common_metrics = _difference_metrics(updates_a, updates_b)["metrics"] if common else None
    metric_paths = (
        "performance.logic_hz", "performance.host_draw_hz", "performance.host_swap_hz",
        "performance.draws_per_update", "performance.swaps_per_update",
        "performance.record_ms_per_update.mean", "performance.record_ms_per_update.p95",
        "performance.draw_ms_per_draw.mean", "performance.draw_ms_per_draw.p95",
        "performance.wait_ms_per_update.mean", "performance.swap_ms_per_swap.mean",
        "performance.swap_ms_per_swap.p95", "performance.update_interval_ms.jitter",
        "audio.pump_duration_ms.mean", "audio.pump_duration_ms.p95",
        "audio.pump_interval_ms.p95", "audio.signal_nonzero_ratio",
        "gpu.fields.gpu_fragment_pct.mean", "gpu.fields.gpu_temp_c.mean",
        "system.fields.cpu_process_pct.mean", "system.fields.rss_mib.mean",
    )
    side_by_side = {}
    for path in metric_paths:
        va = _summary_metric(a, path)
        vb = _summary_metric(b, path)
        side_by_side[path] = {
            "a": va, "b": vb,
            "delta_b_minus_a": (vb - va) if va is not None and vb is not None else None,
        }
    return {
        "schema": 1,
        "classification": "paired_ab_comparison" if paired else "unpaired_descriptive_comparison",
        "paired": paired,
        "configuration_match": config_match,
        "build_match": build_match,
        "configuration_mismatches": mismatches,
        "warnings": warnings,
        "update_id_pairing": {
            "common": len(common), "only_a": missing_in_b, "only_b": missing_in_a,
            "updates_a": len(ids_a), "updates_b": len(ids_b),
            "duplicate_ids_a": sorted(set(dup_a)), "duplicate_ids_b": sorted(set(dup_b)),
        },
        "paired_metrics_b_minus_a": paired_metrics,
        "common_id_metrics_b_minus_a_unpaired": None if paired else common_metrics,
        "side_by_side_summary_metrics": side_by_side,
        "physical_flips": None,
        "physical_fps": None,
        "physical_flip_evidence": "unavailable",
        "flip_conversion": "not_performed_without_physical_flip_evidence",
        "session_a": {
            "dir": str(session_a), "build_id": build_a,
            "summary": {k: v for k, v in a.items() if k in
                        ("performance", "presentation", "audio", "gpu", "system", "latency")},
        },
        "session_b": {
            "dir": str(session_b), "build_id": build_b,
            "summary": {k: v for k, v in b.items() if k in
                        ("performance", "presentation", "audio", "gpu", "system", "latency")},
        },
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("session_a", type=Path)
    p.add_argument("session_b", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    result = compare_sessions(args.session_a, args.session_b)
    text = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    else:
        print(text, end="")


if __name__ == "__main__":
    main()
