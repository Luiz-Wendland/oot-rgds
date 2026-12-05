#!/usr/bin/env python3
"""P1.6 host-only paired A/B report; never promote Mesa timings to Mali FPS."""
from pathlib import Path
import json
import math
import statistics
import sys

root = Path(sys.argv[1])
modes = ("point", "filter", "churn")
versions = {"p14": "af1fcbe7a18aca7118ee6846097cee34238d2af8",
            "p15": "03a693447a33bef1f8a0731459d31709471a67d0"}
counts = ("draws", "triangles", "geometry_bytes", "state_calls", "input_batches",
          "merged_batches", "compositions", "texture_uploads", "texture_bytes",
          "texture_selects", "shader_creates", "shader_lookups")
times = ("wall_ms", "cpu_ms", "record_p50_ms", "record_p95_ms", "pose_p50_ms",
         "pose_p95_ms", "pose_p99_ms", "tick_p95_ms")
rows = {}
for mode in modes:
    rows[mode] = {}
    for version in versions:
        trials = []
        for i in range(3):
            lines = (root / f"{version}-{mode}-{i}.log").read_text().splitlines()
            payloads = [line.removeprefix("P16_BENCH ") for line in lines
                        if line.startswith("P16_BENCH ")]
            if len(payloads) != 1:
                raise ValueError(f"missing/ambiguous result: {version} {mode} {i}")
            t = json.loads(payloads[0])
            if t["mode"] != mode or t["updates"] != 32 or t["poses"] != 96 or t["compositions"] != 96:
                raise ValueError("incomplete workload")
            if any(not isinstance(t[k], int) or t[k] < 0 for k in counts):
                raise ValueError("invalid counter")
            if any(not isinstance(t[k], (float,int)) or not math.isfinite(t[k]) or t[k] < 0 for k in times):
                raise ValueError("invalid time")
            if t["wall_ms"] <= 0 or t["geometry_bytes"] <= 0 or t["triangles"] <= 0:
                raise ValueError("empty workload")
            trials.append(t)
        for key in counts:
            if len({t[key] for t in trials}) != 1:
                raise ValueError(f"nondeterministic counter {version} {mode} {key}")
        rows[mode][version] = {"trials": trials,
                               "medians": {key: statistics.median(t[key] for t in trials)
                                           for key in (*counts, *times)}}
    a,b = (rows[mode][v]["medians"] for v in versions)
    # The paired workload must submit the same real geometry and composition.
    for key in ("triangles", "geometry_bytes", "compositions"):
        if a[key] != b[key]:
            raise ValueError(f"workload diverged: {mode} {key}")
    rows[mode]["delta_percent"] = {
        k: ((b[k] / a[k] - 1) * 100 if a[k] else None) for k in (*counts,*times)
    }

report = {"scope": "host Mesa software GLES, synthetic GBI, no hardware FPS",
          "source_commits": versions, "trials_per_case": 3, "cases": rows,
          "hardware_validation": False, "package_approved": False}
(root / "report.json").write_text(json.dumps(report, indent=2) + "\n")
print("## P1.6 paired host measurements")
print("Synthetic donor GBI, 32 records / 96 real poses per trial; same runner; medians of three trials.")
print("Timing includes host work/swap request, not physical scanout or Mali GPU time.")
print("| Case | Record p95 ms (P1.4 → P1.5) | Pose p95 ms | Texture uploads | State calls |")
print("|---|---:|---:|---:|---:|")
for mode in modes:
    a,b = (rows[mode][v]["medians"] for v in versions)
    print(f"| {mode} | {a['record_p95_ms']:.3f} → {b['record_p95_ms']:.3f} | "
          f"{a['pose_p95_ms']:.3f} → {b['pose_p95_ms']:.3f} | "
          f"{a['texture_uploads']} → {b['texture_uploads']} | "
          f"{a['state_calls']} → {b['state_calls']} |")
print("No timing pass/fail threshold on shared runners; investigate measured deltas, then verify on physical hardware.")
