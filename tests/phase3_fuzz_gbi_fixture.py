#!/usr/bin/env python3
"""Regression fixture for the deterministic GBI/state/texture fuzz tool.

Verifies the checked-in fixed-seed corpus is exactly reproducible, runs the
ASan/UBSan-compiled host harness twice and checks the independent scalar
oracle inside tools/phase3/fuzz_gbi.py. No ROM/GPU/hardware.
"""
from __future__ import annotations
import hashlib
import importlib.util
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/phase3/fuzz_gbi.py"
CORPUS = ROOT / "tests/phase3_fuzz_corpus.txt"


def load_tool():
    spec = importlib.util.spec_from_file_location("fuzz_gbi", TOOL)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    mod = load_tool()
    expected = mod.gen_corpus(mod.SEEDS)
    assert CORPUS.is_file(), f"missing {CORPUS}"
    saved = CORPUS.read_text(encoding="utf-8")
    assert saved == expected, "fuzz corpus drifted from fixed seeds (regenerate intentionally and review)"
    assert len(saved.splitlines()) > 500
    for prefix in ("SH ", "PLAN ", "ALPHA ", "TEX ", "CLIP ", "PROG ", "RBEGIN", "RB "):
        assert any(line.startswith(prefix) for line in saved.splitlines()), f"missing {prefix}"

    outputs = []
    for _ in range(2):
        proc = subprocess.run([sys.executable, str(TOOL), "--corpus-file", str(CORPUS)],
                              cwd=ROOT, text=True, capture_output=True, timeout=240)
        assert proc.returncode == 0, f"fuzz tool failed:\n{proc.stdout}\n{proc.stderr}"
        m = re.search(r"PASS: fuzz_gbi .*output_sha256=([0-9a-f]{64})", proc.stdout)
        assert m, proc.stdout
        assert "sh=" in proc.stdout and "plan=" in proc.stdout and "alpha=" in proc.stdout
        assert "replay_records=6" in proc.stdout, proc.stdout
        outputs.append(m.group(1))
    assert outputs[0] == outputs[1], "fuzz output digest is not deterministic"
    corpus_sha = hashlib.sha256(saved.encode()).hexdigest()
    print(f"PASS: phase3 fuzz GBI fixture deterministic seeds/corpus "
          f"lines={len(saved.splitlines())} corpus_sha256={corpus_sha} output_sha256={outputs[0]}")


if __name__ == "__main__":
    main()
