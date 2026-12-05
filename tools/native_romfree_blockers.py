#!/usr/bin/env python3
"""Group the observed first missing generated includes, not guessed stubs.

A row is a first observed dependency, not an exhaustive transitive graph.
Keep real compiler errors distinct. This report is not a full-build gate.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path, PurePosixPath
import subprocess
from xml.etree import ElementTree

PIN = "2e5f586466b95fd64eb82914a1fc5e83e3de3f94"


def classify(name, tracked):
    p = PurePosixPath(name)
    if p.is_absolute() or ".." in p.parts:
        return "unsafe/unclassified", None
    if name in {"rgds_audio_constants.h", "rgds_message_spans.h"}:
        return "native-generated-metadata", None
    if p.name in {"message_data.h", "message_data_staff.h"} or name.startswith("assets/text/"):
        return "message-tables", None
    if name.startswith("assets/audio/"):
        return "audio-declarations-or-data", None
    if p.suffix == ".h" and name.startswith("assets/"):
        # Match the pinned XML descriptor by directory/basename. A match
        # is evidence of public descriptions, not sufficient type coverage:
        # display-list lengths and generated limb enumerations can need ROM.
        tail = PurePosixPath(*p.parts[1:])
        candidates = [
            str(PurePosixPath("assets/xml") / tail.with_suffix(".xml")),
            str(PurePosixPath("assets/xml") / tail.parent.with_suffix(".xml")),
        ]
        for candidate in dict.fromkeys(candidates):
            if candidate in tracked:
                return "asset-declarations-with-xml", candidate
        return "asset-declarations-unmatched", None
    if name.endswith((".inc.c", ".inc.h", ".inc")):
        return "inline-or-generated-data", None
    return "other-generated-input", None


def inventory(report, tracked):
    results = report["results"]
    if len(results) != report["total"] or len({r["source"] for r in results}) != len(results):
        raise ValueError("incomplete/duplicate source census")
    counts = Counter(r["status"] for r in results)
    if dict(counts) != report["counts"]:
        raise ValueError("census count mismatch")
    by_include = defaultdict(set)
    blocked = set()
    for row in results:
        if row["status"] != "needs-generated-input":
            continue
        if not row.get("missing"):
            raise ValueError("generated input missing without a diagnostic")
        blocked.add(row["source"])
        for name in row["missing"]:
            by_include[name].add(row["source"])
    groups = defaultdict(set)
    entries = []
    for name, sources in sorted(by_include.items()):
        kind, xml = classify(name, tracked)
        groups[kind].update(sources)
        entries.append({"include": name, "category": kind, "public_xml": xml,
                        "blocked_sources": sorted(sources)})
    if set().union(*groups.values()) != blocked:
        raise ValueError("blocked source coverage mismatch")
    return {
        "source_commit": report["source_commit"],
        "public_inputs": report.get("public_inputs", False),
        "counts": report["counts"],
        "blocked_units": len(blocked),
        "first_observed_missing_includes": len(entries),
        "category_counts": {k: len(v) for k,v in sorted(groups.items())},
        "first_observed_dependencies": entries,
        "unresolved_partial_only": report["partial_link"].get("unresolved_partial_only", []),
        "full_build_verified": False,
        "note": "Categories can overlap; a first missing include is not a complete dependency graph."
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--report", type=Path, required=True)
    p.add_argument("--donor", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    a = p.parse_args()
    def git(*args):
        return subprocess.check_output(["git", "-C", str(a.donor), *args], text=True)
    if git("rev-parse", "HEAD").strip() != PIN:
        p.error("expected pinned donor")
    tracked = set(git("ls-tree", "-r", "--name-only", PIN, "--", "assets/xml").splitlines())
    data = inventory(json.loads(a.report.read_text()), tracked)
    a.out.write_text(json.dumps(data, indent=2) + "\n")
    print("## ROM-free blockers (observed, not full link)")
    print(f"{data['blocked_units']} blocked TUs, {data['first_observed_missing_includes']} distinct first missing includes.")
    print("| Category | TUs affected |")
    print("|---|---:|")
    for k,v in data["category_counts"].items():
        print(f"| {k} | {v} |")
    print(data["note"])
    print("Complete AArch64 player build and package approval: NOT VERIFIED.")


if __name__ == "__main__":
    main()
