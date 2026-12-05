#!/usr/bin/env python3
"""ROM-free unit coverage for P0 evidence and independent review boundaries."""
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from native_p0_candidate import evidence_manifest, inventory_delta, verify_evidence
from native_overlay_gate import load_baseline


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("unexpected evidence acceptance")


baseline = load_baseline()
old = baseline["initializers"]
new = [dict(r) for r in old]
new[0]["build_address"] += 8
d = inventory_delta(old, new, ("object", "symbol"), "build_address")
assert len(d["moved"]) == 1
assert not d["added"] and not d["removed"] and not d["changed"]
new[1]["size"] += 8
d = inventory_delta(old, new, ("object", "symbol"), "build_address")
assert len(d["changed"]) == 1
assert len(d["moved"]) == 1
d = inventory_delta(old, new[:-1], ("object", "symbol"), "build_address")
assert len(d["removed"]) == 1
reject(lambda: inventory_delta(old, old + old[:1], ("object", "symbol"), "build_address"))
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder).resolve()
    p = root / "candidate"
    p.write_bytes(b"synthetic")
    m = evidence_manifest(root, {"candidate": p})
    assert verify_evidence(root, m)["candidate"] == p
    p.write_bytes(b"changed")
    reject(lambda: verify_evidence(root, m))
    p.write_bytes(b"synthetic")
    reject(lambda: verify_evidence(root, {"candidate": dict(m["candidate"], path="../candidate")}))
    reject(lambda: verify_evidence(root, {"candidate": dict(m["candidate"], path=str(p))}))
print("PASS: review delta classifies moves vs semantic changes; frozen evidence rejects tampering and path escapes")
