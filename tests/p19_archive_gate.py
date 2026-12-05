#!/usr/bin/env python3
"""Audit the exact ZIP, source receipt and launcher installation boundary."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from audit_package import audit_zip, check_zip_members, LAUNCHER, ROOT_DIR

archive, package_path, link_path = map(Path, sys.argv[1:])
report = json.loads(package_path.read_text())
link = json.loads(link_path.read_text())
commit = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD"], text=True).strip()
assert report["source_commit"] == link["source_commit"] == commit
assert report["status"] == "source_only_zip_review_candidate"
assert link["status"] == "source_only_full_link_verified_unsealed"
assert report["zip_sha256"] == hashlib.sha256(archive.read_bytes()).hexdigest()
assert report["runtime_reconstruction_verified"] is False
assert report["physical_test"] is False
assert report["public_release_approved"] is False
audit = audit_zip(archive)
assert audit == report["audit"]
assert audit["recipe_format"] == 2 and audit["recipe_ranges"] == 1179
assert audit["asset_sections"] == 1006 and audit["overlay_spans"] == 173
with zipfile.ZipFile(archive) as z:
    check_zip_members(z)
    for name in (LAUNCHER, ROOT_DIR + "/game.elf"):
        assert (z.getinfo(name).external_attr >> 16) & 0o111 == 0o111, name
    assert not any(x.filename.endswith(("/baserom.z64", "/external-data.bin", "/oot-native.sram")) for x in z.infolist())
    assert z.testzip() is None
    with tempfile.TemporaryDirectory() as d:
        z.extractall(d)
        subprocess.run(["bash", "-n", str(Path(d) / LAUNCHER)], check=True)
print("PASS: exact source/ZIP identity, independent audit, executable bits, shell syntax, archive CRCs, no ROM/cache/save")
