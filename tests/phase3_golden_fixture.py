#!/usr/bin/env python3
"""Golden hash regression fixture (Phase III).

Checks checked-in expected hashes, repeated deterministic runs, byte-for-byte
equality of raw buffers, separated expected_gap handling and that a fabricated
mismatch is actually detected (never masked). Uses real port modules and, when
available, a Mesa llvmpipe surfaceless EGL context; no ROM/GPU hardware.
"""
from __future__ import annotations
import copy
import hashlib
import importlib.util
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/phase3/golden_hashes.py"
EXPECTED = ROOT / "tools/phase3/golden_expected.json"


def load_tool():
    spec = importlib.util.spec_from_file_location("golden_hashes", TOOL)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run_check(expected_path=None):
    cmd = [sys.executable, str(TOOL), "--check"]
    if expected_path is not None:
        cmd += ["--expected", str(expected_path)]
    return subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True, timeout=300)


def dir_bytes(d: Path):
    return {p.name: p.read_bytes() for p in sorted(d.glob("*.bin"))}


def main():
    expected_path = EXPECTED
    assert expected_path.is_file()
    before = expected_path.read_bytes()
    expected = json.loads(before.decode())

    # 1. Checked-in run and repeated --print must be deterministic and match.
    r = run_check()
    assert r.returncode == 0, f"golden check failed:\n{r.stdout}\n{r.stderr}"
    last = r.stdout.strip().splitlines()[-1]
    assert "SUMMARY golden_hashes:" in last and "FAIL=0" in last, last

    prints = []
    for _ in range(2):
        p = subprocess.run([sys.executable, str(TOOL), "--print"], cwd=ROOT,
                           text=True, capture_output=True, timeout=300)
        assert p.returncode == 0, p.stderr
        doc = json.loads(p.stdout)
        assert doc == expected, "current fixture hashes differ from checked-in golden expected (review required; not auto-updated)"
        prints.append(json.dumps(doc, sort_keys=True))
    assert prints[0] == prints[1], "repeated golden fixture print is not deterministic"
    assert expected_path.read_bytes() == before, "golden expected file was modified by tool"

    # 2. Byte-for-byte comparison across two fresh runs (core + GL raw buffers).
    mod = load_tool()
    with tempfile.TemporaryDirectory(prefix="golden-fixture-a-") as a, \
         tempfile.TemporaryDirectory(prefix="golden-fixture-b-") as b:
        a, b = Path(a), Path(b)
        ca = a / "core"; cb = b / "core"; ca.mkdir(); cb.mkdir()
        core_a = mod.run_core(ca); core_b = mod.run_core(cb)
        assert core_a == core_b
        ba, bb = dir_bytes(ca), dir_bytes(cb)
        assert ba.keys() == bb.keys() and ba
        for name in ba:
            assert ba[name] == bb[name], f"byte mismatch in core vector {name}"
        ga = a / "gl"; gb = b / "gl"; ga.mkdir(); gb.mkdir()
        gl_a, err_a = mod.run_gl(ga)
        gl_b, err_b = mod.run_gl(gb)
        if gl_a is None or gl_b is None:
            print(f"SKIP: GL byte-compare unavailable ({err_a or err_b})")
        else:
            gba, gbb = dir_bytes(ga), dir_bytes(gb)
            assert gba.keys() == gbb.keys() and gba
            for name in gba:
                assert gba[name] == gbb[name], f"byte mismatch in GL vector {name}"
            assert gl_a["vectors"] == gl_b["vectors"] and gl_a["gaps"] == gl_b["gaps"]
            assert len(gl_a["vectors"]) == 5 and "gl_gap_blend_rounding" in gl_a["gaps"]

    # 3. Negative tests: fabricated strict regression and gap drift must fail.
    with tempfile.TemporaryDirectory(prefix="golden-negative-") as td:
        td = Path(td)
        bad = copy.deepcopy(expected)
        name = "alpha_proof"
        bad["vectors"][name] = "0" * 64
        p = td / "bad-strict.json"; p.write_text(json.dumps(bad))
        res = run_check(p)
        assert res.returncode != 0 and "FAIL alpha_proof" in res.stdout, res.stdout

        bad2 = copy.deepcopy(expected)
        gap = "FID-06_gles_blend_rounding"
        if bad2.get("expected_gaps", {}).get(gap, {}).get("hash"):
            bad2["expected_gaps"][gap]["hash"] = "1" * 64
            p2 = td / "bad-gap.json"; p2.write_text(json.dumps(bad2))
            res2 = run_check(p2)
            assert res2.returncode != 0, res2.stdout
            assert "FAIL expected_gap FID-06_gles_blend_rounding" in res2.stdout, res2.stdout
        else:
            print("SKIP: GL expected_gap witness unavailable for negative test")

    # 4. Expected_gaps are structurally separate from strict vectors.
    assert set(expected["expected_gaps"]) >= {"FID-03_decal_d24_slope", "FID-06_gles_blend_rounding",
                                               "FID-07_coverage32_single_sample"}
    assert not any(k.startswith("FID-") for k in expected["vectors"])
    assert len(expected["vectors"]) == 12
    n_gl = len(expected.get("gl", {}).get("vectors", {}))
    print(f"PASS: phase3 golden fixture deterministic repeated runs, byte-identical buffers "
          f"core_vectors={len(expected['vectors'])} gl_vectors={n_gl} "
          f"expected_gaps={len(expected['expected_gaps'])}")


if __name__ == "__main__":
    main()
