#!/usr/bin/env python3
"""Report potential extern/macro collisions, including inactive target branches.

This is a source inventory, not a preprocessor or a claim that all matches
are errors. Run with the actual generated header for private plan auditing.
"""
import argparse
from pathlib import Path
import re

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("donor", type=Path)
p.add_argument("--header", type=Path)
a = p.parse_args()
header = a.header or a.donor / "port/include/3ds_segment_consts.h"
names = set(re.findall(r"(?m)^#define\s+(\w+)\s+\(\(u8\*\)", header.read_text()))
if "_buffersSegmentEnd" not in names:
    raise SystemExit("segment header missing expected macro inventory")
count = 0
for root in ("src", "include", "port"):
    for path in sorted((a.donor / root).rglob("*")):
        if path.suffix not in (".c", ".h") or "src_gen" in path.parts:
            continue
        text = path.read_text(errors="replace")
        for m in re.finditer(r"\bextern\b[^;{}#]*;", text):
            for name in sorted(names.intersection(re.findall(r"\b\w+\b", m[0]))):
                count += 1
                print(f"{path.relative_to(a.donor)}:{text.count(chr(10), 0, m.start())+1}: {name}")
print(f"Potential extern/macro matches: {count} (includes guarded/inactive declarations)")
