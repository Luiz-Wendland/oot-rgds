#!/usr/bin/env python3
"""Meta-fixture for the Phase III test-infrastructure deliverables.

Validates tooling syntax, fixed-seed corpus reproducibility, golden metadata
separation, mutation pattern integrity and gate discovery contract without
re-running the heavy suites (the gate invokes each phase3_* fixture directly).
"""
from __future__ import annotations
import hashlib
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools/phase3"

EXPECTED_FILES = [
    "tools/phase3/fuzz_gbi.py",
    "tools/phase3/golden_hashes.py",
    "tools/phase3/golden_gl_probe.py",
    "tools/phase3/golden_expected.json",
    "tools/phase3/mutation_check.py",
    "tests/phase3_fuzz_gbi_fixture.py",
    "tests/phase3_fuzz_fixture.c",
    "tests/phase3_fuzz_corpus.txt",
    "tests/phase3_golden_fixture.py",
    "tests/phase3_golden_fixture.c",
    "tests/phase3_lifecycle_fixture.py",
    "tests/phase3_lifecycle_fixture.c",
]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    for rel in EXPECTED_FILES:
        p = ROOT / rel
        assert p.is_file(), f"missing deliverable {rel}"
        if p.suffix == ".py":
            compile(p.read_text(encoding="utf-8"), str(p), "exec")
            assert p.read_text(encoding="utf-8").startswith("#!/usr/bin/env python3"), f"missing shebang {rel}"

    fuzz = load("fuzz_gbi_meta", TOOLS / "fuzz_gbi.py")
    assert len(fuzz.SEEDS) == 4
    generated = fuzz.gen_corpus(fuzz.SEEDS)
    saved = (ROOT / "tests/phase3_fuzz_corpus.txt").read_text(encoding="utf-8")
    assert generated == saved, "fixed-seed corpus not reproducible"
    lines = saved.splitlines()
    for category in ("SH ", "PLAN ", "ALPHA ", "TEX ", "CLIP ", "RBEGIN", "RBEND"):
        if category == "RBEND":
            assert sum(1 for l in lines if l == "REND") == 6
        else:
            assert any(l.startswith(category) for l in lines), f"corpus missing {category}"

    expected = json.loads((TOOLS / "golden_expected.json").read_text(encoding="utf-8"))
    assert expected["schema"] == 1
    assert len(expected["vectors"]) == 12
    assert expected["gl"]["renderer"].startswith("llvmpipe"), expected["gl"]["renderer"]
    assert len(expected["gl"]["vectors"]) == 5
    assert set(expected["expected_gaps"]) >= {
        "FID-03_decal_d24_slope", "FID-06_gles_blend_rounding",
        "FID-07_coverage32_single_sample",
    }
    assert not (set(expected["expected_gaps"]) & set(expected["vectors"]))

    mut = load("mutation_meta", TOOLS / "mutation_check.py")
    assert len(mut.MUTANTS) >= 12
    for m in mut.MUTANTS:
        target = ROOT / m["file"]
        assert target.is_file(), f"mutation target missing: {m['file']}"
        text = target.read_text(encoding="utf-8")
        assert text.count(m["old"]) == 1, f"mutation pattern stale/ambiguous: {m['name']}"
        assert m["old"] != m["new"] and m["justification"]

    gate = (TOOLS / "run_fidelity_gate.sh").read_text(encoding="utf-8")
    assert 'for t in "$WORKTREE"/tests/phase3_*.py' in gate

    corpus_sha = hashlib.sha256(saved.encode()).hexdigest()
    print(f"PASS: phase3 test infrastructure metadata/syntax/corpus/mutation patterns "
          f"files={len(EXPECTED_FILES)} mutants={len(mut.MUTANTS)} corpus_sha256={corpus_sha}")
    print("INTEGRATION: run_fidelity_gate.sh already discovers tests/phase3_*.py; "
          "for make test-all integration lead should add explicit targets for "
          "tests/phase3_fuzz_gbi_fixture.py, tests/phase3_golden_fixture.py, "
          "tests/phase3_lifecycle_fixture.py and tools/phase3/mutation_check.py (optional slower gate).")


if __name__ == "__main__":
    main()
