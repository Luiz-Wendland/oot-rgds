#!/usr/bin/env python3
"""Golden hash checker for Phase III offline fidelity fixtures.

Builds and runs tests/phase3_golden_fixture.c against the real port modules
(no ROM/GPU/game) and, when a Mesa llvmpipe surfaceless EGL context is
available, tools/phase3/golden_gl_probe.py for raw RGBA8 pixel buffers.
Compares SHA-256 hashes against tools/phase3/golden_expected.json. This tool
never rewrites the expected file; --print emits the current JSON for human
review/update. Expected gaps are reported in a separate category and never
silently accepted when their hash drifts.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = ROOT / "tools/phase3/golden_expected.json"

CORE_SOURCES = [
    "port/rgds_shader_source.c", "port/rgds_replay_record.c", "port/rgds_replay_state.c",
    "port/rgds_texture_resources.c", "port/rgds_compositor.c", "port/dobra_frame.c",
    "port/rgds_render_targets.c", "port/rgds_settings.c", "port/rgds_settings_store.c",
    "port/p3_profile.c", "port/frame_clock.c", "tests/phase3_golden_fixture.c",
]

GAP_CATALOG = {
    "FID-06_gles_blend_rounding": {
        "vector": "gl_gap_blend_rounding",
        "note": "GLES blend rounds instead of RDP truncation (documented baseline FID-06); "
                "witness hash captures current approximation, not RDP parity.",
    },
    "FID-03_decal_d24_slope": {
        "vector": None,
        "note": "DEC compared by D24 + decal_slope approximation; no full RDP DZ/coverage oracle "
                "in offline fixtures (documented expected gap).",
    },
    "FID-07_coverage32_single_sample": {
        "vector": None,
        "note": "coverage32 single-sample approximation and deterministic Bayer alpha dither are "
                "documented gaps versus real N64 subpixel coverage.",
    },
    "FID-06_memory_alpha_prim_dz_rgb555_postblend": {
        "vector": None,
        "note": "memory-alpha/VISCVG/DZ and RGB555 post-blend remain outside the implemented "
                "subset and are documented expected gaps.",
    },
}


def sha_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def compile_core(build_dir: Path) -> Path:
    cc = os.environ.get("CC", "cc")
    build_dir.mkdir(parents=True, exist_ok=True)
    exe = build_dir / "phase3_golden_fixture"
    cmd = [
        cc, "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=undefined", "-fno-sanitize-recover=undefined",
        "-D_LANGUAGE_C",
        "-I" + str(ROOT / "contracts"), "-I" + str(ROOT / "port"),
        "-I" + str(ROOT / "donor/port/src/gfx"), "-I" + str(ROOT / "donor/include"),
    ] + [str(ROOT / s) for s in CORE_SOURCES] + ["-lm", "-o", str(exe)]
    subprocess.run(cmd, cwd=ROOT, check=True)
    return exe


def run_core(outdir: Path) -> dict:
    exe = compile_core(ROOT / "build")
    proc = subprocess.run([str(exe), str(outdir)], cwd=ROOT, text=True,
                          capture_output=True, timeout=120)
    if proc.returncode != 0:
        raise RuntimeError(f"golden fixture failed rc={proc.returncode}\n{proc.stdout}\n{proc.stderr}")
    if "runtime error:" in proc.stderr:
        raise RuntimeError(f"UBSan diagnostic:\n{proc.stderr}")
    vectors = {}
    for p in sorted(outdir.glob("*.bin")):
        vectors[p.stem] = sha_file(p)
    if not vectors:
        raise RuntimeError("golden fixture produced no vectors")
    return vectors


def run_gl(outdir: Path):
    probe = ROOT / "tools/phase3/golden_gl_probe.py"
    if not probe.is_file():
        return None, "probe script missing"
    proc = subprocess.run([sys.executable, str(probe), str(outdir)], cwd=ROOT,
                          text=True, capture_output=True, timeout=180)
    if proc.returncode != 0:
        return None, (proc.stderr.strip() or f"rc={proc.returncode}")
    info_path = outdir / "gl_info.bin"
    if not info_path.is_file():
        return None, "gl_info.bin missing"
    info = {}
    for line in info_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            info[k.strip()] = v.strip()
    vectors = {}
    gaps = {}
    for p in sorted(outdir.glob("gl_*.bin")):
        if p.name == "gl_info.bin":
            continue
        if p.stem.startswith("gl_gap_"):
            gaps[p.stem] = sha_file(p)
        else:
            vectors[p.stem] = sha_file(p)
    return {"renderer": info.get("renderer", "unknown"),
            "version": info.get("version", "unknown"),
            "vectors": vectors, "gaps": gaps}, None


def collect():
    with tempfile.TemporaryDirectory(prefix="phase3-golden-") as td:
        base = Path(td)
        core_dir = base / "core"; core_dir.mkdir()
        gl_dir = base / "gl"; gl_dir.mkdir()
        core = run_core(core_dir)
        gl, gl_err = run_gl(gl_dir)
        return core, gl, gl_err


def build_expected_document(core, gl):
    doc = {
        "schema": 1,
        "generated_by": "tools/phase3/golden_hashes.py --print (manual review; never auto-updated by tests)",
        "vectors": core,
    }
    if gl is not None:
        doc["gl"] = gl
    gaps = {}
    for name, spec in GAP_CATALOG.items():
        h = None
        if spec["vector"] and gl is not None:
            h = gl["gaps"].get(spec["vector"])
        gaps[name] = {"vector": spec["vector"], "hash": h, "note": spec["note"]}
    doc["expected_gaps"] = gaps
    return doc


def check(expected_path: Path):
    expected = json.loads(expected_path.read_text(encoding="utf-8"))
    core, gl, gl_err = collect()
    passed = failed = skipped = 0
    failures = []
    exp_core = expected.get("vectors", {})
    for name in sorted(set(core) | set(exp_core)):
        if name not in exp_core:
            failed += 1; failures.append(f"new vector {name} absent from expected goldens")
            print(f"FAIL {name}: unexpected new vector {core.get(name)}")
        elif name not in core:
            failed += 1; failures.append(f"vector {name} missing")
            print(f"FAIL {name}: expected vector missing from fixture output")
        elif core[name] != exp_core[name]:
            failed += 1; failures.append(f"regression {name}")
            print(f"FAIL {name}: expected={exp_core[name]} actual={core[name]}")
        else:
            passed += 1
            print(f"PASS {name} {core[name]}")

    exp_gl = expected.get("gl")
    gl_compared = False
    if exp_gl:
        if gl is None:
            skipped += 1
            print(f"SKIP GL golden vectors: {gl_err}")
        elif gl["renderer"] != exp_gl.get("renderer") or gl["version"] != exp_gl.get("version"):
            skipped += 1
            print(f"SKIP GL golden vectors: host renderer/version differs "
                  f"(host={gl['renderer']} / {gl['version']}; expected={exp_gl.get('renderer')} / {exp_gl.get('version')})")
        else:
            gl_compared = True
            ev = exp_gl.get("vectors", {})
            for name in sorted(set(gl["vectors"]) | set(ev)):
                if name not in ev:
                    failed += 1; failures.append(f"new GL vector {name}")
                    print(f"FAIL GL {name}: unexpected new vector {gl['vectors'].get(name)}")
                elif name not in gl["vectors"]:
                    failed += 1; failures.append(f"missing GL vector {name}")
                    print(f"FAIL GL {name}: expected GL vector missing")
                elif gl["vectors"][name] != ev[name]:
                    failed += 1; failures.append(f"GL regression {name}")
                    print(f"FAIL GL {name}: expected={ev[name]} actual={gl['vectors'][name]}")
                else:
                    passed += 1
                    print(f"PASS GL {name} {gl['vectors'][name]}")

    # expected_gaps: separate category, still fail on drift when compared.
    exp_gaps = expected.get("expected_gaps", {})
    for name, spec in exp_gaps.items():
        vec = spec.get("vector")
        exp_hash = spec.get("hash")
        if not vec or not exp_hash:
            print(f"DOC expected_gap {name}: {spec.get('note', '')}")
            continue
        source = None
        category = ""
        if vec in core:
            source = core[vec]; category = "core"
        elif gl is not None and vec in gl.get("gaps", {}):
            source = gl["gaps"][vec]; category = "gl"
        elif gl is None and vec.startswith("gl_"):
            skipped += 1
            print(f"SKIP expected_gap {name} ({vec}): GL unavailable ({gl_err})")
            continue
        elif exp_gl and not gl_compared and vec.startswith("gl_"):
            skipped += 1
            print(f"SKIP expected_gap {name} ({vec}): GL renderer/version differs")
            continue
        if source is None:
            failed += 1; failures.append(f"expected_gap vector missing {name}")
            print(f"FAIL expected_gap {name}: witness vector {vec} missing")
        elif source != exp_hash:
            failed += 1; failures.append(f"expected_gap drift {name}")
            print(f"FAIL expected_gap {name}: witness {vec} hash changed "
                  f"expected={exp_hash} actual={source} ({spec.get('note', '')})")
        else:
            passed += 1
            print(f"PASS expected_gap {name} {source} ({spec.get('note', '')})")

    print(f"SUMMARY golden_hashes: PASS={passed} FAIL={failed} SKIP={skipped}")
    return 0 if failed == 0 else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="compare against expected (default)")
    ap.add_argument("--expected", default=str(EXPECTED))
    ap.add_argument("--print", action="store_true", help="print current JSON document; does not write files")
    args = ap.parse_args()
    if args.print:
        core, gl, gl_err = collect()
        doc = build_expected_document(core, gl)
        if gl is None:
            print(f"SKIP GL in --print: {gl_err}", file=sys.stderr)
        print(json.dumps(doc, indent=2, sort_keys=True))
        return 0
    expected_path = Path(args.expected)
    if not expected_path.is_file():
        print(f"FAIL: expected golden file missing: {expected_path}", file=sys.stderr)
        return 2
    return check(expected_path)


if __name__ == "__main__":
    raise SystemExit(main())
