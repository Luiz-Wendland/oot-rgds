#!/usr/bin/env python3
"""P6 workload opportunity census. Descriptive, not a GPU benchmark.

Reuse the strict session parser for build, tick, timing and owner boundaries.
Counter rows are deltas per complete report window, never cumulative totals.
Never impute an unlogged counter or assign an unknown mode to a resolution.
"""
import argparse
import json
import re
from pathlib import Path
from collections import defaultdict

from p2r_session_report import analyze, fields, uint, finite, require

MATERIALS = ("opaque", "cutout", "blend", "decal", "keep")
BATCH_BINS = ((1,1),(2,2),(3,8),(9,32),(33,128),(129,341),(342,87381))
BATCH_INPUT = ("input_ineligible", "input_mismatch", "input_equal")
BATCH_CLASSES = BATCH_INPUT + ("sealed",)
SCHEMA = {
    "p2-work": ("geometry_draws", "triangles", "canonical_draws", "upper_draws",
        "preview_draws", "canonical_triangles", "upper_triangles", "preview_triangles",
        "fbo_binds", "fbo_read_only_binds", "fbo_attachments", "fbo_checks",
        "rgba_read_calls", "rgba_read_bytes", "donor_tex_uploads", "donor_tex_bytes",
        "donor_tex_images", "donor_tex_subimages", "donor_tex_renames", "compositions"),
    "p2-material": tuple(k+"_"+v for v in ("draws", "triangles") for k in MATERIALS)
        + ("dual_sampler_draws", "fog_draws", "discard_draws"),
    "p2-overdraw": ("dual_sampler_blend_draws", "coverage_draws", "depth_write_draws",
        "early_depth_candidate_draws", "empty_scissor_draws_elided",
        "empty_scissor_triangles_elided", "const_alpha_draws_elided", "const_alpha_triangles_elided"),
    "p2-texture": ("small_uploads", "small_bytes", "npot_uploads", "npot_bytes",
        "same_size_renames", "pool_retained", "pool_reuses", "pool_reuse_bytes"),
    "p2-tex-cache": ("hits", "misses", "shadow_hits", "shadow_misses",
        "source_bytes", "shadow_bytes_avoided"),
    "p2-sampling": tuple(k+"_"+v for v in ("batches", "triangles")
        for k in ("dual", "generation", "sampler", "uv")),
    "p2r-alpha-pass": ("examined_batches", "candidate_batches", "candidate_triangles"),
    "p6-batch-census": ("records", "program_runs", "target_runs", "descriptor_bytes", "vertex_bytes")
        + tuple(f"{c}_{kind}{i}" for c in BATCH_CLASSES for i in range(len(BATCH_BINS)) for kind in ("b","t")),
}
TAGS = {"["+key+"]": key for key in SCHEMA}
FILTER_MODES = ("point", "triangular", "strip_x", "strip_y")
SCHEMA["p6-sampler-filters"] = tuple(
    f"sampler{unit}_{mode}_{metric}"
    for unit in range(2) for mode in FILTER_MODES for metric in ("batches", "triangles")
)

def collect(raw, windows):
    """Only rows belonging to known, contiguous complete windows.
    A partially emitted counter family is not a comparable sample.
    """
    expected = [w["end_tick"] for w in windows]
    allowed = set(expected)
    records = {}
    current = {}
    index = 0
    for line in raw.decode("utf-8").splitlines():
        tag = line.split(" ", 1)[0]
        if tag in TAGS:
            key = TAGS[tag]
            row = fields(line)
            tick = uint(row, "end_tick")
            require(index < len(expected) and tick == expected[index] and tick in allowed,
                    "counter outside current complete window: "+key)
            require(key not in current, "duplicate workload row: "+key)
            if key == "p6-batch-census":
                require(uint(row,"schema")==1,"unsupported batch census schema")
                filter_fields = SCHEMA["p6-sampler-filters"]
                if any(k in row for k in filter_fields):
                    current["p6-sampler-filters"] = {k: uint(row, k) for k in filter_fields}
            current[key] = {k: uint(row, k) for k in SCHEMA[key]}
        elif line.startswith("[native-frame] logic="):
            tick = uint(fields(line), "logic")
            require(index < len(expected) and tick == expected[index], "window order mismatch")
            records[tick] = current
            current = {}
            index += 1
    require(index == len(expected) and not current, "incomplete workload window")
    coverage = {key: sum(key in row for row in records.values()) for key in SCHEMA}
    for key, count in coverage.items():
        require(count in (0, len(expected)), "partial counter family: "+key)
    for row in records.values():
        validate(row)
    return records, coverage

def validate(row):
    w, m = row.get("p2-work"), row.get("p2-material")
    o, t, s = (row.get(k) for k in ("p2-overdraw", "p2-texture", "p2-sampling"))
    if w is not None:
        for k in ("draws", "triangles"):
            total = w["geometry_draws" if k == "draws" else "triangles"]
            require(sum(w[x+"_"+k] for x in ("canonical", "upper", "preview")) == total,
                    "target partition: "+k)
        require(w["donor_tex_uploads"] == w["donor_tex_images"]+w["donor_tex_subimages"],
                "texture upload partition")
        require(w["donor_tex_renames"] <= w["donor_tex_uploads"], "rename count")
        if m is not None:
            for k in ("draws", "triangles"):
                require(sum(m[x+"_"+k] for x in MATERIALS) ==
                        w["geometry_draws" if k == "draws" else "triangles"], "material partition: "+k)
            require(all(m[k] <= w["geometry_draws"] for k in
                        ("dual_sampler_draws", "fog_draws", "discard_draws")), "material traits")
        if o is not None:
            require(all(o[k] <= w["geometry_draws"] for k in
                        ("coverage_draws", "depth_write_draws", "early_depth_candidate_draws",
                         "dual_sampler_blend_draws")), "draw trait count")
        if t is not None:
            for prefix in ("small", "npot"):
                require(t[prefix+"_uploads"] <= w["donor_tex_uploads"] and
                        t[prefix+"_bytes"] <= w["donor_tex_bytes"], "texture traits")
    if m is not None and o is not None:
        require(o["dual_sampler_blend_draws"] <= m["blend_draws"], "blend trait count")
    if s is not None:
        for k in ("batches", "triangles"):
            require(0 <= s["uv_"+k] <= s["sampler_"+k] <= s["generation_"+k] <= s["dual_"+k],
                    "sampling census nesting: "+k)
    a = row.get("p2r-alpha-pass")
    if a is not None:
        require(a["candidate_batches"] <= a["examined_batches"] and
                a["candidate_triangles"] >= a["candidate_batches"], "alpha census nesting")

    census = row.get("p6-batch-census")
    if census is not None:
        counts, triangles = batch_totals(census)
        for c in BATCH_CLASSES:
            for i,(lo,hi) in enumerate(BATCH_BINS):
                b,t = census[f"{c}_b{i}"],census[f"{c}_t{i}"]
                require(b*lo<=t<=b*hi,"batch size bounds: "+c)
        input_batches = sum(counts[c] for c in BATCH_INPUT)
        input_triangles = sum(triangles[c] for c in BATCH_INPUT)
        require(input_triangles==triangles["sealed"] and counts["sealed"]<=input_batches,
                "batch census input/sealed partition")
        require(census["records"]<=census["target_runs"]<=census["program_runs"]<=counts["sealed"],
                "batch census run partition")
        require(bool(census["records"])==bool(counts["sealed"]),"batch census record partition")
        require(census["vertex_bytes"]==240*input_triangles,"batch census vertex bytes")
        require((counts["sealed"] and census["descriptor_bytes"]>0 and
                 census["descriptor_bytes"]%counts["sealed"]==0) or
                (not counts["sealed"] and not census["descriptor_bytes"]),"batch census descriptor bytes")
        filters = row.get("p6-sampler-filters")
        if filters is not None:
            for unit in range(2):
                batches = [filters[f"sampler{unit}_{mode}_batches"] for mode in FILTER_MODES]
                tris = [filters[f"sampler{unit}_{mode}_triangles"] for mode in FILTER_MODES]
                require(sum(batches) <= counts["sealed"] and sum(tris) <= triangles["sealed"] and
                        all(b <= t and bool(b) == bool(t) for b, t in zip(batches, tris)),
                        "invalid sealed sampler filter counts")

def batch_totals(census):
    return tuple({c:sum(census[f"{c}_{kind}{i}"] for i in range(len(BATCH_BINS)))
                  for c in BATCH_CLASSES} for kind in ("b","t"))

def batch_summary(census):
    if census is None:
        return None
    counts, triangles = batch_totals(census)
    n = sum(counts[c] for c in BATCH_INPUT)
    total_triangles = sum(triangles[c] for c in BATCH_INPUT)
    return {
        "bins_triangles": BATCH_BINS, "input_batches": n, "input_triangles": total_triangles,
        "sealed_batches": counts["sealed"], "merged_batches": n-counts["sealed"],
        "input_small_batch_fraction": ratio(sum(census[f"{c}_b{i}"] for c in BATCH_INPUT for i in (0,1)),n),
        "input_small_triangle_fraction": ratio(sum(census[f"{c}_t{i}"] for c in BATCH_INPUT for i in (0,1)),total_triangles),
        "eligible_batch_fraction": ratio(counts["input_mismatch"]+counts["input_equal"],n),
        "eligible_triangle_fraction": ratio(triangles["input_mismatch"]+triangles["input_equal"],total_triangles),
        "merge_fraction": ratio(n-counts["sealed"],n),
        "program_runs_per_sealed_batch": ratio(census["program_runs"],counts["sealed"]),
        "target_runs_per_sealed_batch": ratio(census["target_runs"],counts["sealed"]),
        "descriptor_payload_bytes": census["descriptor_bytes"], "vertex_payload_bytes": census["vertex_bytes"],
        "counts_by_class": counts, "triangles_by_class": triangles
    }

def ratio(num, den):
    # Missing families and zero denominators are unknown, never zero.
    return None if not den else num/den

def summarize(windows, records, coverage):
    totals = {k: None for k in SCHEMA}
    updates = sum(w["end_tick"]-w["start_tick"] for w in windows)
    elapsed = sum(w["elapsed_ns"] for w in windows)
    for key, count in coverage.items():
        if count:
            totals[key] = {f: sum(records[w["end_tick"]][key][f] for w in windows)
                           for f in SCHEMA[key]}
    w, m, s, a, cache = (totals[k] for k in
        ("p2-work", "p2-material", "p2-sampling", "p2r-alpha-pass", "p2-tex-cache"))
    return {
        "windows": len(windows), "updates": updates, "elapsed_ns": elapsed,
        "audio": {
            "empty_queue_observations": sum(w["empty_queue_observations"] for w in windows),
            "rejected_frames": sum(w["rejected_frames"] for w in windows),
            "pump_gap_max_ms": max((w["pump_gap_max_ms"] for w in windows), default=None),
        },
        "host_swap_hz": ratio(sum(x["host_swap_requests"] for x in windows)*1e9, elapsed),
        "logic_hz": ratio(updates*1e9, elapsed),
        "host_phase_ms_per_update": {
            k: ratio(sum(x[k+"_ns"] for x in windows)/1e6, updates)
            for k in ("record", "draw", "swap", "wait")
        },
        "counters": totals,
        "batch_distribution": batch_summary(totals["p6-batch-census"]),
        "opportunities": {
            "same_uv_fraction_of_dual_batches": ratio(s["uv_batches"], s["dual_batches"]) if s else None,
            "same_uv_fraction_of_dual_triangles": ratio(s["uv_triangles"], s["dual_triangles"]) if s else None,
            "constant_alpha_pass_fraction_of_examined_batches":
                ratio(a["candidate_batches"], a["examined_batches"]) if a else None,
            "blend_fraction_of_geometry_draws": ratio(m["blend_draws"], w["geometry_draws"]) if m and w else None,
            "discard_fraction_of_geometry_draws": ratio(m["discard_draws"], w["geometry_draws"]) if m and w else None,
            "texture_cache_hit_fraction": ratio(cache["hits"], cache["hits"]+cache["misses"]) if cache else None,
            "uploaded_texture_bytes_per_update": ratio(w["donor_tex_bytes"], updates) if w else None,
            "considered_texture_source_bytes_per_update": ratio(cache["source_bytes"], updates) if cache else None,
        }
    }

def gpu_evidence(raw):
    status="unrequested_or_missing"
    summary=None
    scope=None
    for line in raw.decode("utf-8").splitlines():
        if not line.startswith("[native-gpu] "):
            continue
        row=fields(line)
        if "timer" in row:
            require(status=="unrequested_or_missing" and row["timer"] in ("enabled","unavailable"),
                    "invalid GPU timer session")
            status=row["timer"]
        else:
            scope=row.get("scope")
            require(status=="enabled" and summary is None and scope in ("visible_pose","composition"),
                    "unexpected GPU summary")
            count,total,peak,rejected,pending=(uint(row,k) for k in
                ("samples","total_ns","peak_ns","rejected","pending"))
            require(pending<=1 and ((count==0 and total==peak==0) or
                    (count>0 and 0<peak<=total<=peak*count)), "invalid GPU duration")
            summary={"samples":count,"rejected":rejected,"pending":pending,
                     "mean_ms":total/count/1e6 if count else None,
                     "peak_ms":peak/1e6 if count else None}
    evidence={"timer":status,"visible_pose":None}
    if scope is not None:
        evidence[scope]=summary
    return evidence

def device_evidence(raw, window_count):
    sensors = {name: [] for name in ("rss_mib", "ram_used_mib", "gpu_resident_mib",
                                      "cpu_game_pct", "fragment_pct", "tiler_pct")}
    panels = []
    pending = None
    for line in raw.decode("utf-8").splitlines():
        if line.startswith("[p2-sensor] "):
            row = fields(line)
            for name, values in sensors.items():
                if row.get(name, "ND") != "ND":
                    values.append(finite(row, name))
        elif line.startswith("[native-panel-phase] "):
            require(pending is None, "duplicate panel row")
            row = fields(line)
            pending = {k: uint(row, k) for k in ("updates", "hud_redraws", "uploads")}
        elif line.startswith("[native-frame] logic="):
            if pending is not None:
                panels.append(pending)
            pending = None
    require(pending is None and len(panels) in (0, window_count), "partial panel coverage")
    return {
        "session_sensor_peaks": {k: {"samples": len(v), "max": max(v, default=None)}
                                 for k, v in sensors.items()},
        "panel_complete_windows": {k: sum(p[k] for p in panels) for k in panels[0]} if panels else None,
    }

def display_evidence(raw):
    # Prep and runtime may both open SDL. Scope to the last runtime open.
    marker = b"[native-display] stack=1 "
    _, found, tail = raw.rpartition(marker)
    request = tail.split(b"\n", 1)[0] if found else b""
    rows = [line for line in tail.splitlines() if line.startswith(b"[bananapanels] ")]
    failures = sum(b"failed:" in line for line in rows)
    fallback = any(b"zero-copy given up, read-back" in line for line in rows)
    surface = any(re.fullmatch(rb"\[bananapanels\] gbm surface \d+x\d+ 0x[1-9a-fA-F][0-9a-fA-F]*", line)
                  for line in rows)
    state = "unknown"
    if fallback:
        state = "readback_fallback"
    elif b"readback_requested=1" in request:
        state = "readback_requested"
    elif surface:
        state = "gbm_surface_created"
    return {"scope": "last_runtime" if found else "unscoped_log",
            "setup": state, "reported_drm_errors": failures if rows else None,
            "scanout_verified": False}

def report(raw):
    session = analyze(raw)
    windows = session["windows"]
    records, coverage = collect(raw, windows)
    known = defaultdict(list)
    unknown = defaultdict(list)
    mixed = []
    for w in windows:
        if not w["stable_rate"] or w["owner_or_settings_event"]:
            mixed.append(w)
        elif w["resolution"] is None:
            unknown[str(w["target_at_end"])].append(w)
        else:
            known[w["resolution"]+"@"+str(w["target_at_end"])].append(w)
    return {
        "schema": 1, "classification": "descriptive_workload_not_matched_replay",
        "input_sha256": session["input_sha256"], "build": session["build"],
        "coverage_windows": coverage,
        "display": display_evidence(raw),
        "gpu": gpu_evidence(raw),
        "device": device_evidence(raw, len(windows)),
        "all_complete_windows": summarize(windows, records, coverage),
        "known_steady_modes": {k: summarize(v, records, coverage) for k,v in sorted(known.items())},
        "unknown_resolution_steady_rates": {k: summarize(v, records, coverage) for k,v in sorted(unknown.items())},
        "mixed_or_owner_windows": [w["end_tick"] for w in mixed],
        "limits": [
            "Sensor peaks include the whole session; unavailable samples are excluded. Queue observations do not establish ALSA underruns.",
            "Only optional visible-pose GPU queries measure GPU elapsed time. They exclude swap and hidden poses, and can perturb timing.",
            "The dual-sampling census counts input batches/triangles; no pixel coverage is inferred.",
            "Alpha pass candidates are necessary evidence, not permission to change shader variants.",
            "Host phase spans may include driver waits; do not add nested spans or infer utilization.",
            "Unknown resolution stays unknown; this report is not a matched A/B or physical scanout measurement.",
            "Batch census counts only successfully sealed records. Program/target runs are not GL calls or cache misses.",
            "Missing counter families and zero denominators remain null."
        ]
    }

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("log", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    rendered = json.dumps(report(args.log.read_bytes()), indent=2, sort_keys=True)+"\n"
    if args.output:
        args.output.write_text(rendered)
    else:
        print(rendered, end="")

if __name__ == "__main__":
    main()
