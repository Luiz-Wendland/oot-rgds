#!/usr/bin/env python3
"""Generate zero-only linker inputs from an ELF or strict structural metadata.

No payload bytes are copied. A metadata-only link is not provenance, runtime
or distribution approval. Export real reference layouts locally for review.
"""
import argparse
import json
from collections import defaultdict
import re
import struct

from elfmini import SHT_PROGBITS
from native_external_layout import LOW, HIGH, image


# Default GNU ld script may attribute image-boundary symbols to the
# inserted output section. The candidate's linker defines these, not us.
LINKER_BOUNDARIES = {
    "_end", "end", "__end", "__end__", "_edata", "edata",
    "__bss_start", "__bss_start__", "__bss_end__", "_bss_end__",
}


def describe(elf_path, inline_in_code_objects=False):
    e, groups, _ = image(elf_path)
    symbols = defaultdict(list)
    owners = {s.idx: s for s in groups.values()}
    seen = set()
    ordered = sorted(groups.values(), key=lambda s: s.addr)
    end = 0
    for s in ordered:
        if (s.type != SHT_PROGBITS or s.addr < end or not s.alignment or
                s.alignment & (s.alignment - 1) or s.addr % s.alignment or
                not re.fullmatch(r"\.[a-zA-Z0-9_.]+", s.name)):
            raise ValueError(f"incompatible payload section: {s.name}")
        end = s.addr + s.size
    for name, address, size, kind, binding, index in e.symbols():
        if index not in owners or binding == 0 or (kind == 0 and size == 0 and name in LINKER_BOUNDARIES):
            continue
        s = owners[index]
        if inline_in_code_objects and s.name == ".rgds_payload_inline":
            continue
        offset = address - s.addr
        if (binding not in (1, 2) or kind not in (0, 1) or name in seen or
                not re.fullmatch(r"[a-zA-Z_][a-zA-Z0-9_.$]*", name) or
                not 0 <= offset <= offset + size <= s.size):
            raise ValueError(f"unsupported or duplicate payload symbol: {name}")
        seen.add(name)
        symbols[index].append((offset, name, size, kind, binding))
    if not seen and any(not inline_in_code_objects or s.name != ".rgds_payload_inline" for s in ordered):
        raise ValueError("need an unstripped reference with native payload symbols")
    return {
        "format": 1, "abi": "aarch64-lp64",
        "inline_in_code_objects": bool(inline_in_code_objects),
        "sections": [
            {"name": s.name, "address": s.addr, "size": s.size,
             "alignment": s.alignment,
             "symbols": [dict(zip(("offset", "name", "size", "kind", "binding"), row))
                         for row in sorted(symbols[s.idx])]}
            for s in ordered
        ],
    }


def validate_layout(layout):
    """Strict allowlist: no byte strings, ELF contents, paths or directives."""
    if (not isinstance(layout, dict) or set(layout) !=
            {"format", "abi", "inline_in_code_objects", "sections"} or
            type(layout["format"]) is not int or layout["format"] != 1 or
            layout["abi"] != "aarch64-lp64" or
            type(layout["inline_in_code_objects"]) is not bool or
            not isinstance(layout["sections"], list) or
            not 1 <= len(layout["sections"]) <= 8192):
        raise ValueError("invalid reservation metadata envelope")
    names, symbols = set(), set()
    end = LOW
    for row in layout["sections"]:
        if not isinstance(row, dict) or set(row) != {"name", "address", "size", "alignment", "symbols"}:
            raise ValueError("invalid reservation section fields")
        name, addr, size, align = (row[k] for k in ("name", "address", "size", "alignment"))
        if (not isinstance(name, str) or
                not re.fullmatch(r"\.rgds_(?:asset|payload)_[A-Za-z0-9_.]+", name) or
                name in names or any(type(v) is not int for v in (addr, size, align)) or
                not end <= addr < addr + size <= HIGH or
                not 0 < align <= HIGH-LOW or align & (align-1) or addr % align or
                not isinstance(row["symbols"], list)):
            raise ValueError("invalid/overlapping reservation section")
        names.add(name)
        end = addr + size
        previous = (-1, "")
        for sym in row["symbols"]:
            if not isinstance(sym, dict) or set(sym) != {"offset", "name", "size", "kind", "binding"}:
                raise ValueError("invalid reservation symbol fields")
            offset, ident, extent, kind, binding = (sym[k] for k in ("offset", "name", "size", "kind", "binding"))
            if (not isinstance(ident, str) or
                    not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_.$]*", ident) or
                    ident in symbols or ident in LINKER_BOUNDARIES or
                    any(type(v) is not int for v in (offset, extent, kind, binding)) or
                    not 0 <= offset <= offset+extent <= size or kind not in (0, 1) or
                    binding not in (1, 2) or (offset, ident) < previous or
                    (layout["inline_in_code_objects"] and name == ".rgds_payload_inline")):
                raise ValueError("invalid/duplicate reservation symbol")
            previous = offset, ident
            symbols.add(ident)
    if not symbols and any(not layout["inline_in_code_objects"] or
                           s["name"] != ".rgds_payload_inline" for s in layout["sections"]):
        raise ValueError("empty reservation symbol inventory")
    return layout


def emit(layout, form):
    ordered = validate_layout(layout)["sections"]
    if form == "json":
        return json.dumps(layout, indent=2, sort_keys=True) + "\n"
    if form == "table":
        out = ['/* Local diagnostic table; no payload bytes. */',
               '#include "native_external_load.h"']
        for i in range(len(ordered)):
            out.append(f"extern unsigned char __rgds_external_range_{i}[];")
        out.append("const RgdsExternalRange gRgdsExternalRanges[] = {")
        for i, s in enumerate(ordered):
            out.append(f"    {{__rgds_external_range_{i}, {s['size']}u}},")
        out += ["};", "const size_t gRgdsExternalRangeCount =",
                "    sizeof(gRgdsExternalRanges) / sizeof(gRgdsExternalRanges[0]);"]
        return "\n".join(out) + "\n"
    if form == "linker":
        out = ["/* Local diagnostic layout only. */", "SECTIONS {"]
        for i, s in enumerate(ordered):
            name, addr, size = (s[k] for k in ("name", "address", "size"))
            out += [f"  {name} 0x{addr:x} (NOLOAD) : {{",
                    f"    HIDDEN(__rgds_external_range_{i} = .);",
                    f"    KEEP(*({name}))",
                    "  }",
                    f'  ASSERT(SIZEOF({name}) == 0x{size:x}, "wrong size for {name}")']
        out += ["}", "INSERT AFTER .bss;"]
        return "\n".join(out) + "\n"
    if form != "asm":
        raise ValueError("unknown reservation output")
    out = ["/* Local diagnostic reservations. No payload bytes. */"]
    for s in ordered:
        name = s["name"]
        if layout["inline_in_code_objects"] and name == ".rgds_payload_inline":
            continue
        out += [f'.section {name}, "aw", %nobits', f".balign {s['alignment']}"]
        at = 0
        for symbol in s["symbols"]:
            offset, name, size, kind, binding = (symbol[k] for k in ("offset", "name", "size", "kind", "binding"))
            if offset != at:
                out.append(f".skip {offset-at}")
                at = offset
            out.append(f".{'global' if binding == 1 else 'weak'} {name}")
            if kind == 1:
                out.append(f".type {name}, %object")
            out.extend([f"{name}:", f".size {name}, {size}"])
        if at < s["size"]:
            out.append(f".skip {s['size']-at}")
    out.append('.section .note.GNU-stack, "", %progbits')
    return "\n".join(out) + "\n"


def reservation(elf_path, form, inline_in_code_objects=False):
    return emit(describe(elf_path, inline_in_code_objects), form)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    inputs = p.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--private-elf")
    inputs.add_argument("--layout", help="reviewed JSON descriptor; no ELF needed")
    p.add_argument("--format", choices=("asm", "linker", "table", "json"), required=True)
    p.add_argument("--inline-in-code-objects", action="store_true",
                   help="keep inline placement in the link script, omit duplicate assembly reservations")
    a = p.parse_args()
    try:
        if a.layout:
            if a.inline_in_code_objects:
                raise ValueError("inline policy is fixed by the metadata")
            from pathlib import Path
            layout = json.loads(Path(a.layout).read_text())
            out = emit(layout, a.format)
        else:
            out = reservation(a.private_elf, a.format, a.inline_in_code_objects)
    except (OSError, ValueError, struct.error, IndexError) as exc:
        p.exit(1, f"Cannot generate native reservations: {exc}\n")
    print(out, end="")


if __name__ == "__main__":
    main()
