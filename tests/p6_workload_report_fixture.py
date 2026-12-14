#!/usr/bin/env python3
"""Pinned real physical evidence, plus deliberately mutated synthetic negatives."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/"tools"))
from p2r_session_report import EvidenceError
from p6_workload_report import report

def reject(raw):
    try:
        report(raw)
    except EvidenceError:
        return
    raise AssertionError("invalid workload evidence accepted")

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--physical", type=Path, required=True)
    args = p.parse_args()
    raw = args.physical.read_bytes()
    result = report(raw)
    assert result["classification"] == "descriptive_workload_not_matched_replay"
    assert result["build"]["native"] == "7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1"
    all_ = result["all_complete_windows"]
    assert all_["windows"] == 34 and all_["updates"] == 3400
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
    print("PASS: P6 physical workload census, exact partitions, unknown counters/modes and five rejected mutations")

if __name__ == "__main__":
    main()
