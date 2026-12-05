#!/usr/bin/env python3
"""ROM-free regression for reporting boundaries, not a private build test."""
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from native_romfree_census import census_verdict, census_exit
from native_p0_candidate import (
    LINK_EVIDENCE, PIN, PAGE, evidence_manifest, verify_evidence,
    validate_link_receipt_header,
)

def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("unexpected acceptance")

partial = census_verdict(718, {"compiled": 322, "needs-generated-input": 396},
                         {"status": "ok", "count": 322})
assert partial["status"] == "blocked-generated-input"
assert partial["compiled_units"] == 322 and partial["blocked_generated_units"] == 396
assert partial["complete_source_census"] is False and partial["full_build_verified"] is False
assert census_exit(partial) == 2 and census_exit(partial, True) == 0
complete = census_verdict(718, {"compiled": 718}, {"status": "ok", "count": 718})
assert complete["complete_source_census"] and not complete["full_build_verified"]
assert census_exit(complete) == 0
for counts, link in (
    ({"compiled": 717, "error": 1}, {"status": "ok", "count": 717}),
    ({"compiled": 717, "timeout": 1}, {"status": "ok", "count": 717}),
    ({"compiled": 717, "missing-other-include": 1}, {"status": "ok", "count": 717}),
    ({"compiled": 717, "unknown": 1}, {"status": "ok", "count": 717}),
    ({"compiled": 718}, {"status": "error", "count": 718}),
    ({"compiled": 718}, {"status": "ok", "count": 717}),
    ({"compiled": 717}, {"status": "ok", "count": 717}),
    ({"needs-generated-input": 718}, {"status": "ok", "count": 0}),
):
    verdict = census_verdict(718, counts, link)
    assert verdict["status"] == "failed" and census_exit(verdict, True) == 1
    assert not verdict["full_build_verified"]

# This synthetic header verifies only the gate's refusal semantics. It
# must never call verify_link_files or produce a real link receipt.
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    files = {key: root/key for key in LINK_EVIDENCE}
    for key, path in files.items():
        path.write_text("synthetic " + key)
    source, source_digest = "a"*40, "b"*64
    receipt = dict(format=1, status="private_full_link_verified", source_commit=source,
                   source_sha256=source_digest, donor=PIN, page_size=PAGE,
                   runtime_tested=False, package_approved=False,
                   evidence=evidence_manifest(root, files))
    validate_link_receipt_header(receipt, source, source_digest)
    reject(lambda: validate_link_receipt_header(receipt, "c"*40, source_digest))
    reject(lambda: validate_link_receipt_header(receipt, source, "d"*64))
    reject(lambda: validate_link_receipt_header(partial, source, source_digest))
    reject(lambda: validate_link_receipt_header(dict(receipt, package_approved=True),
                                                source, source_digest))
    incomplete = dict(receipt, evidence={})
    reject(lambda: validate_link_receipt_header(incomplete, source, source_digest))
    assert verify_evidence(root, receipt["evidence"]) == files
    files["runtime"].write_text("changed")
    reject(lambda: verify_evidence(root, receipt["evidence"]))
# The blocker inventory is diagnostic only, even for a successful census.
from native_romfree_blockers import inventory
rep = dict(source_commit="a"*40, total=3, counts={"compiled":1,"needs-generated-input":2},
           results=[{"source":"ok.c","status":"compiled"},
                    {"source":"a.c","status":"needs-generated-input","missing":["assets/objects/object_x/object_x.h"]},
                    {"source":"b.c","status":"needs-generated-input","missing":["assets/objects/object_x/object_x.h","assets/audio/samplebank_table.h"]}],
           partial_link={"unresolved_partial_only":["asset_x"]})
inv = inventory(rep, {"assets/xml/objects/object_x.xml"})
assert inv["blocked_units"] == 2 and inv["first_observed_missing_includes"] == 2
assert inv["category_counts"] == {"asset-declarations-with-xml":2,"audio-declarations-or-data":1}
assert not inv["full_build_verified"]
reject(lambda: inventory(dict(rep, total=4), set()))
print("PASS: partial census blocks strict mode; real errors fail diagnostic mode; stale/tampered local link evidence rejected; observed blockers counted without pretending a full link")
