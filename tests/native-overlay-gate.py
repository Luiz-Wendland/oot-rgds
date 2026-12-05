#!/usr/bin/env python3
"""Distribution overlay gate rejects each omitted inventory entry."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

from native_overlay_gate import load_baseline, verify_counts, verify_initializer_baseline


def rejected(*counts):
    try:
        verify_counts(*counts)
    except ValueError:
        return
    raise AssertionError(f"gate accepted incomplete inventory: {counts}")


verify_counts(1006, 173, 173)
rejected(1005, 173, 173)
rejected(1006, 172, 173)
rejected(1006, 173, 172)

baseline = load_baseline()
assert len(baseline["initializers"]) == 173
assert len(baseline["base_reservations"]) == 1006
audit = {
    "candidate_sha256": baseline["source_candidate_sha256"],
    "unmapped_initializers": [],
    "file_backed_initializers": [{
        "object": row["object"], "scope_object": row["scope_object"],
        "symbol": row["symbol"], "section": row["section"],
        "size": row["size"], "sources": row["sources"],
        "address": row["build_address"], "scope": row["scope_object"],
    } for row in baseline["initializers"]],
}
verify_initializer_baseline(audit, baseline)
for field, replacement in (
    ("object", "changed.o"),
    ("scope_object", "changed.o"),
    ("symbol", "substituted_symbol"),
    ("section", "ovld_ovl_Substituted"),
    ("size", audit["file_backed_initializers"][0]["size"] + 1),
    ("sources", ["assets/overlays/substituted.inc.c"]),
    ("address", audit["file_backed_initializers"][0]["address"] + 8),
):
    mutated = {
        "candidate_sha256": audit["candidate_sha256"],
        "unmapped_initializers": [],
        "file_backed_initializers": [dict(row) for row in audit["file_backed_initializers"]],
    }
    mutated["file_backed_initializers"][0][field] = replacement
    try:
        verify_initializer_baseline(mutated, baseline)
    except ValueError:
        pass
    else:
        raise AssertionError(f"independent baseline accepted changed {field}")

print("PASS: distribution gate rejects omitted reservation, ELF span, or recipe span")
print("PASS: independent baseline rejects changed object/scope/symbol/source/section/size/address")
