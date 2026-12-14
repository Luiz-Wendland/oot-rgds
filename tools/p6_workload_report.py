#!/usr/bin/env python3
"""P6 workload opportunity census. Descriptive, not a GPU benchmark.

Reuse the strict session parser for build, tick, timing and owner boundaries.
Counter rows are deltas per complete report window, never cumulative totals.
Never impute an unlogged counter or assign an unknown mode to a resolution.
"""
import argparse
import json
from pathlib import Path
from collections import defaultdict

from p2r_session_report import analyze, fields, uint, require

MATERIALS = ("opaque", "cutout", "blend", "decal", "keep")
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
}
TAGS = {"["+key+"]": key for key in SCHEMA}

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
        "host_swap_hz": ratio(sum(x["host_swap_requests"] for x in windows)*1e9, elapsed),
        "logic_hz": ratio(updates*1e9, elapsed),
        "host_phase_ms_per_update": {
            k: ratio(sum(x[k+"_ns"] for x in windows)/1e6, updates)
            for k in ("record", "draw", "swap", "wait")
        },
        "counters": totals,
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
        "all_complete_windows": summarize(windows, records, coverage),
        "known_steady_modes": {k: summarize(v, records, coverage) for k,v in sorted(known.items())},
        "unknown_resolution_steady_rates": {k: summarize(v, records, coverage) for k,v in sorted(unknown.items())},
        "mixed_or_owner_windows": [w["end_tick"] for w in mixed],
        "limits": [
            "Historical workload counts, not GPU time or measured savings.",
            "The dual-sampling census counts input batches/triangles; no pixel coverage is inferred.",
            "Alpha pass candidates are necessary evidence, not permission to change shader variants.",
            "Host phase spans may include driver waits; do not add nested spans or infer utilization.",
            "Unknown resolution stays unknown; this report is not a matched A/B or physical scanout measurement.",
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
