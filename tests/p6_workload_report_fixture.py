#!/usr/bin/env python3
"""Pinned real physical evidence, plus deliberately mutated synthetic negatives."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/"tools"))
from p2r_session_report import EvidenceError
from p6_workload_report import display_evidence, gpu_evidence, report, SCHEMA

def reject(raw):
    try:
        report(raw)
    except EvidenceError:
        return
    raise AssertionError("invalid workload evidence accepted")

def main():
    gbm = b"[bananapanels] gbm surface 640x960 0x123\n"
    runtime = b"[native-display] stack=1 readback_requested=0 trace=1\n"
    assert display_evidence(gbm + runtime)["setup"] == "unknown"
    assert display_evidence(runtime + gbm)["setup"] == "gbm_surface_created"
    assert display_evidence(runtime + gbm.replace(b"0x123", b"(nil)"))["setup"] == "unknown"
    assert display_evidence(runtime.replace(b"requested=0", b"requested=1"))["setup"] == "readback_requested"
    assert display_evidence(runtime + gbm + b"[bananapanels] zero-copy given up, read-back\n")["setup"] == "readback_fallback"
    assert display_evidence(gbm + b"[bananapanels] flip 0 failed: busy\n")["reported_drm_errors"] == 1
    p = argparse.ArgumentParser()
    p.add_argument("--physical", type=Path, required=True)
    args = p.parse_args()
    raw = args.physical.read_bytes()
    result = report(raw)
    assert result["gpu"]["visible_pose"] is None
    timer=b"[native-gpu] timer=enabled\n[native-gpu] scope=visible_pose samples=2 total_ns=6000000 peak_ns=4000000 rejected=1 pending=1\n"
    assert gpu_evidence(timer)["visible_pose"]["mean_ms"]==3
    assert gpu_evidence(b"[native-gpu] timer=unavailable\n")["visible_pose"] is None
    composition=gpu_evidence(timer.replace(b"scope=visible_pose",b"scope=composition"))
    assert composition["visible_pose"] is None and composition["composition"]["mean_ms"]==3
    reject(raw+b"\n"+timer.replace(b"samples=2",b"samples=0"))
    assert result["classification"] == "descriptive_workload_not_matched_replay"
    assert result["build"]["native"] == "7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1"
    all_ = result["all_complete_windows"]
    assert all_["windows"] == 34 and all_["updates"] == 3400
    assert result["device"]["session_sensor_peaks"]["rss_mib"]["samples"] > 0
    assert result["device"]["panel_complete_windows"]["updates"] > 0
    assert all_["audio"]["pump_gap_max_ms"] > 0
    reject(raw.replace(b"[native-panel-phase]", b"[missing-panel]", 1))
    c = all_["counters"]
    assert c["p2-work"]["geometry_draws"] == 935255
    assert c["p2-work"]["triangles"] == 12640920
    assert c["p2-work"]["donor_tex_uploads"] == 3538
    assert c["p2-work"]["donor_tex_bytes"] == 7068480
    assert c["p2-material"]["blend_draws"] == 362161
    assert c["p2-material"]["discard_draws"] == 324416
    assert c["p2-sampling"]["dual_batches"] == 34580
    assert c["p2-sampling"]["generation_batches"] == c["p2-sampling"]["sampler_batches"] == 3443
    assert c["p2-sampling"]["uv_batches"] == c["p2-sampling"]["uv_triangles"] == 0
    assert c["p2-tex-cache"]["hits"] == 380001 and c["p2-tex-cache"]["misses"] == 3538
    assert c["p2r-alpha-pass"] is None and result["coverage_windows"]["p2r-alpha-pass"] == 0
    assert all_["opportunities"]["constant_alpha_pass_fraction_of_examined_batches"] is None
    assert all_["opportunities"]["same_uv_fraction_of_dual_batches"] == 0
    assert not result["known_steady_modes"]  # No explicit resolution marker in this log.
    assert sum(v["windows"] for v in result["unknown_resolution_steady_rates"].values()) + len(result["mixed_or_owner_windows"]) == 34
    lines = raw.splitlines(keepends=True)
    sampling = next(x for x in lines if x.startswith(b"[p2-sampling] "))
    work = next(x for x in lines if x.startswith(b"[p2-work] "))
    reject(raw.replace(sampling, b"", 1))
    reject(raw.replace(sampling, sampling+sampling, 1))
    reject(raw.replace(sampling, sampling.replace(b"end_tick=100", b"end_tick=200"), 1))
    reject(raw.replace(sampling, sampling.replace(b"uv_batches=0", b"uv_batches=1601"), 1))
    reject(raw.replace(work, work.replace(b"geometry_draws=6524", b"geometry_draws=6525"), 1))
    # A complete absent family is unknown, not 0.
    absent = report(b"".join(x for x in lines if not x.startswith(b"[p2-sampling] ")))
    assert absent["all_complete_windows"]["counters"]["p2-sampling"] is None
    assert absent["all_complete_windows"]["opportunities"]["same_uv_fraction_of_dual_batches"] is None
    assert all_["batch_distribution"] is None
    # Explicit synthetic additions exercise the new schema, not a claim
    # that historical hardware produced these batch distributions.
    rows = []
    for line in lines:
        if line.startswith(b"[native-frame] logic="):
            tick = int(line.split(b"logic=",1)[1].split()[0])
            census = dict.fromkeys(SCHEMA["p6-batch-census"],0)
            census.update(records=1,program_runs=2,target_runs=1,descriptor_bytes=320,
                          vertex_bytes=720,input_ineligible_b0=2,input_ineligible_t0=2,
                          input_mismatch_b0=1,input_mismatch_t0=1,sealed_b0=1,sealed_t0=1,
                          sealed_b1=1,sealed_t1=2)
            rows.append((f"[p6-batch-census] schema=1 end_tick={tick} "+
                         " ".join(f"{k}={v}" for k,v in census.items())+"\n").encode())
        rows.append(line)
    synthetic = b"".join(rows)
    dist = report(synthetic)["all_complete_windows"]["batch_distribution"]
    assert dist["input_batches"]==102 and dist["sealed_batches"]==68 and dist["merged_batches"]==34
    assert dist["input_small_batch_fraction"]==1 and dist["eligible_batch_fraction"]==1/3
    assert dist["program_runs_per_sealed_batch"]==1 and dist["vertex_payload_bytes"]==24480
    row = next(x for x in rows if x.startswith(b"[p6-batch-census] "))
    reject(synthetic.replace(row,b"",1))
    reject(synthetic.replace(row,row.replace(b"schema=1",b"schema=2"),1))
    reject(synthetic.replace(row,row.replace(b"vertex_bytes=720",b"vertex_bytes=721"),1))
    reject(synthetic.replace(row,row.replace(b"input_ineligible_t0=2",b"input_ineligible_t0=3"),1))
    reject(synthetic.replace(row,row.replace(b"program_runs=2",b"program_runs=3"),1))
    assert report(synthetic)["all_complete_windows"]["counters"]["p6-sampler-filters"] is None
    filters = dict.fromkeys(SCHEMA["p6-sampler-filters"], 0)
    filters.update(sampler0_point_batches=2, sampler0_point_triangles=3,
                   sampler1_strip_x_batches=1, sampler1_strip_x_triangles=2)
    suffix = (" " + " ".join(f"{k}={v}" for k, v in filters.items()) + "\n").encode()
    with_filters = b"".join(line[:-1]+suffix if line.startswith(b"[p6-batch-census] ") else line
                            for line in rows)
    totals = report(with_filters)["all_complete_windows"]["counters"]["p6-sampler-filters"]
    assert totals["sampler0_point_batches"] == 68 and totals["sampler1_strip_x_triangles"] == 68
    reject(with_filters.replace(b" sampler1_strip_x_triangles=2", b"", 1))
    reject(with_filters.replace(b"sampler0_point_batches=2", b"sampler0_point_batches=3", 1))
    print("PASS: P6 historical workload, sealed batch and sampler census, partitions and rejected mutations")

if __name__ == "__main__":
    main()
