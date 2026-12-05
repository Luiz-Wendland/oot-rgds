"""Identify object assets in the mixed audio/object section by their MIPS owner."""
from collections import defaultdict
from pathlib import PurePosixPath

from native_rom_audio import recipe_operations


def object_ranges(rom, target, section, members, symbols, reference, reference_sections, rom_symbols,
                  native_symbols, vertices, models, fixups, resolve, convert):
    groups = {PurePosixPath(path).parent.name for path in members if path.startswith("assets/objects/")}
    owners = defaultdict(set)
    for group in groups:
        original = reference_sections[".." + group]
        for name in symbols[original.idx]:
            owners[name].add(group)
    layouts = defaultdict(dict)
    for name, extent in native_symbols.items():
        if name.startswith("SF") and not owners[name]:
            continue
        if len(owners[name]) != 1:
            raise ValueError("missing or ambiguous non-VROM object owner: " + name)
        group, = owners[name]
        layouts[group][name] = extent

    pieces, unresolved = [], []
    for group in sorted(groups):
        original = reference_sections[".." + group]
        start, stop = (rom_symbols[f"_{group}SegmentRom{bound}"] for bound in ("Start", "End"))
        if not 0 <= start < stop <= len(rom) or stop - start != original.size:
            raise ValueError("invalid non-VROM original range: " + group)
        layout = layouts[group]
        if not layout:
            unresolved.append(group)
            continue
        first = min(offset for offset, _ in layout.values())
        last = max(offset + size for offset, size in layout.values())
        local = {name: (offset - first, size) for name, (offset, size) in layout.items()}
        recipe = convert(rom, start, reference.section_bytes(original), symbols[original.idx],
                         target[first:last], local, original.addr, section.addr + first,
                         fixups, vertices.get(group), group, resolve_external_gfx=resolve,
                         models=models.get(group), resolve_external_data=resolve)
        if recipe is None:
            unresolved.append(group)
            continue
        ops, gfx, pointers, _ = recipe
        pieces.append({"group": group, "offset": first, "size": last - first,
                       "rom_ops": ops, "gfx": gfx, "scene": pointers})
    return sorted(pieces, key=lambda piece: piece["offset"]), unresolved


def aggregate_recipe(target, object_pieces, audio):
    operations, pointers = recipe_operations(audio["pieces"])
    gfx = []
    covered = bytearray(len(target))
    # Soundfont book and loop headers can alias an identically sized symbol.
    extents = list({(piece["destination_offset"], piece["size"]) for piece in audio["pieces"]})
    extents.extend((piece["offset"], piece["size"]) for piece in object_pieces)
    end = 0
    for offset, size in sorted(extents):
        if not end <= offset < offset + size <= len(target):
            raise ValueError("overlapping or invalid non-VROM reconstruction ranges")
        end = offset + size
        covered[offset:end] = b"\1" * size
    missing = sum(bool(value) for value, verified in zip(target, covered) if not verified)
    if missing or audio["soundfont_verified_bytes"] != audio["soundfont_symbol_bytes"]:
        return None, missing
    for piece in object_pieces:
        offset = piece["offset"]
        operations.extend([offset + pos, src, size, kind] for pos, src, size, kind in piece["rom_ops"])
        for records, output in ((piece["gfx"], gfx), (piece["scene"], pointers)):
            for pos, dest, *base in records:
                output.append([offset + pos, dest, *base] if base else [offset + pos, offset + dest])
    return (sorted(operations), sorted(gfx), sorted(pointers), []), missing
