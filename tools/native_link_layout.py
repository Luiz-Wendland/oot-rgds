#!/usr/bin/env python3
"""Generate the shared ARM64 placement and restore table from build metadata."""
import argparse
import json
from pathlib import Path
import re

from native_asset_pack import LOOSE_GROUP, LOOSE_SECTION_PREFIX, NAME, PIN


def generate(plan, objects, form):
    if plan["donor"] != PIN or not plan["groups"]:
        raise ValueError("expected the pinned native VROM plan")
    groups = sorted(plan["groups"])
    if any(not re.fullmatch(NAME, group) for group in groups):
        raise ValueError("invalid VROM group name")
    payload = [".rgds_payload_inline"] + [f".rgds_asset_{name}" for name in groups]
    if plan["other"]:
        payload.append(LOOSE_SECTION_PREFIX + LOOSE_GROUP)

    if form == "table":
        lines = [
            '.section .rodata.rgds_external_ranges,"a",%progbits',
            ".balign 8",
            ".global gRgdsExternalRanges, gRgdsExternalRangeCount",
            ".type gRgdsExternalRanges, %object",
            "gRgdsExternalRanges:",
        ]
        for i in range(len(payload)):
            lines.extend([f"  .xword __rgds_external_range_{i}", f"  .xword __rgds_external_size_{i}"])
        lines.extend([
            ".size gRgdsExternalRanges, . - gRgdsExternalRanges",
            ".type gRgdsExternalRangeCount, %object",
            "gRgdsExternalRangeCount:",
            f"  .xword {len(payload)}",
            ".size gRgdsExternalRangeCount, . - gRgdsExternalRangeCount",
            '.section .note.GNU-stack,"",%progbits',
        ])
        return "\n".join(lines) + "\n"

    overlays = sorted({
        match[1] for obj in objects
        if (match := re.search(r"/src/overlays/[^/]+/(ovl_[a-zA-Z0-9_]+)/[^/]+\.o$", obj))
    })
    lines = ["SECTIONS {"]
    for overlay in overlays:
        section = f"ovlb_{overlay}"
        lines.append(f"  {section} : {{ *({section}) }}")
    # One page boundary for the whole payload, not for each VROM interval.
    for i, section in enumerate(payload):
        start = " ALIGN(CONSTANT(MAXPAGESIZE))" if i == 0 else ""
        lines.extend([
            f"  {section}{start} : {{",
            f"    HIDDEN(__rgds_external_range_{i} = .);",
            f"    KEEP(*({section}))",
            "  }",
            f"  HIDDEN(__rgds_external_size_{i} = SIZEOF({section}));",
            f'  ASSERT(SIZEOF({section}) > 0, "empty payload section: {section}")',
        ])
    # Link-time records do not occupy process memory or shift runtime addresses.
    lines.extend(["  .oot_gfx_fixups (INFO) : { KEEP(*(.oot_gfx_fixups)) }",
                  "}", "INSERT AFTER .bss;"])
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plan", required=True, type=Path)
    parser.add_argument("--format", required=True, choices=("linker", "table"))
    parser.add_argument("objects", nargs="*")
    args = parser.parse_args()
    print(generate(json.loads(args.plan.read_text()), args.objects, args.format), end="")


if __name__ == "__main__":
    main()
