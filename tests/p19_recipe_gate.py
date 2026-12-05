#!/usr/bin/env python3
"""Require the real independently verified recipe, never a fixture substitute."""
from pathlib import Path
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from native_romfree_build import source_contract
from native_romfree_recipe import validate_contract

p = ROOT / "contracts"
proof = json.loads((p / "romfree-recipe.provenance.json").read_text())
data, digest = source_contract(p, "recipe")
validate_contract(data)
assert proof["status"] == "structural_reconstruction_metadata_private_review_only"
assert proof["public_release_approved"] is False
assert digest == "95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d"
assert proof["gzip_sha256"] == "52b2d8c43172771793801e35b8b75b668265415e595559b9ece70968223c880e"
assert data["reference_source"] == proof["reference_source"]
assert len(data["ranges"]) == proof["ranges"] == 1179
assert sum(r["identity"][0] == "section" for r in data["ranges"]) == proof["base_sections"] == 1006
assert sum(r["identity"][0] == "overlay" for r in data["ranges"]) == proof["overlay_spans"] == 173
assert len(data["inline_shape"]) == proof["inline_symbols"] == 175
assert sum(len(r["targets"]) for r in data["ranges"]) == proof["symbolic_relocations"] == 92407
print("PASS: pinned real reconstruction recipe, 1179 ranges, 92407 symbolic relocations, P0 inventory preserved")
