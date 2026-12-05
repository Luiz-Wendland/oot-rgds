#!/usr/bin/env python3
"""Extend a complete USA 1.0 recipe with audited in-place overlay spans."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct
import subprocess

from elfmini import Elf
from native_asset_pack import PIN, read_constants
from native_external_layout import image
from native_gfx_fixups import checked_link, patched_bytes
from native_local_output import new_output
from native_overlay_gate import (
    BASELINE_SHA256, load_baseline, verify_build_baseline, verify_initializer_baseline,
)
from native_overlay_restore import PREFIX
from native_rom_inline import addresses_for_resources, gfx_piece
from native_rom_recipe import (
    ANIMATION, CURVE_ANIMATION, CURVE_KNOTS, CURVE_LIMB, SCENE_POINTERS, SKELETON, VERTEX,
    donor_config, external_gfx_resolver, reconstruct, source_width, structure_transform, transform,
)
from prepare_rom import OUTPUT_SIZE, normalize


def retail_symbols(elf):
    symbols = defaultdict(dict)
    for name, address, size, kind, _, index in elf.symbols():
        if kind == 1 and size and 0 < index < len(elf.sections):
            section = elf.sections[index]
            if section.name.startswith(".."):
                extent = address - section.addr, size
                if name in symbols[index] and symbols[index][name] != extent:
                    symbols[index][name] = None
                else:
                    symbols[index][name] = extent
    return {index: {name: extent for name, extent in entries.items() if extent is not None}
            for index, entries in symbols.items()}


def rom_origin(rom, reference, section, symbol, size, start, stop):
    if symbol is not None:
        offset, extent = symbol
        if extent == size and 0 <= offset <= min(stop - start, section.size) - size:
            position = start + offset
            if rom[position:position + size] == reference.data[section.off + offset:section.off + offset + size]:
                return position, stop, section.addr + offset
    return None


def assign_generated(rom, entries, fixups, constants, overlays):
    def assign(group, name, pointer, source_size):
        rom_start = constants[f"_{group}SegmentRomStart"]
        vram_start = constants[f"_{group}SegmentStart"]
        descriptor = overlays[group]
        start = rom_start + pointer - vram_start
        limit = rom_start + descriptor["end_offset"]
        if not rom_start + descriptor["start_offset"] <= start <= limit - source_size:
            raise ValueError("generated overlay asset points outside its ROM input")
        address, expected, previous = entries[group][name]
        origin = start, limit, pointer
        if previous is not None and (previous[0] != start or previous[2] != pointer):
            raise ValueError("generated overlay asset disagrees with its XML")
        entries[group][name] = address, expected, origin

    # The curve skeleton's limb table is emitted by the extractor from
    # its pointer and count, and has no separate XML node.
    wind = "ovl_Magic_Wind"
    _, _, (start, _, _) = entries[wind]["sSkel"]
    table, limbs = struct.unpack_from(">IB", rom, start)
    if len(entries[wind]["sSkel_Limbs_"][1]) != limbs * 8:
        raise ValueError("curve skeleton limb count differs between layouts")
    assign(wind, "sSkel_Limbs_", table, limbs * 4)

    # The compiler includes the palette under the texture's resource
    # filename. Find its retail address via the checked G_SETTIMG site.
    ganon = "ovl_Boss_Ganon"
    palette = "ovl_Boss_Ganon_00001150_TLUT"
    address, display, (start, _, _) = entries[ganon]["gGanondorfWindowShardMaterialDL"]
    palette_address, palette_bytes, _ = entries[ganon][palette]
    sites = [site for site in range(4, len(display), 8)
             if fixups.get(address + site) == palette_address and rom[start + site - 4] == 0xfd]
    if len(sites) != 1:
        raise ValueError("missing or ambiguous ROM palette pointer")
    previous, = struct.unpack_from(">I", rom, start + sites[0])
    if previous - constants[f"_{ganon}SegmentStart"] != overlays[ganon]["start_offset"] + 0x1150:
        raise ValueError("palette pointer disagrees with its extracted resource")
    assign(ganon, palette, previous, len(palette_bytes))
    return limbs


def derive(rom, donor, reference, runtime, raw_runtime, report, plan):
    def pinned(path):
        return subprocess.check_output(["git", "-C", str(donor), "show", f"{PIN}:{path}"], text=True)

    if plan["donor"] != PIN or plan["reference_sha256"] != hashlib.sha256(reference.data).hexdigest():
        raise ValueError("MIPS reference differs from the pinned plan")
    elf, sections, _ = image(runtime)
    audit = report["linked_initializers"]
    if (audit["candidate_sha256"] != hashlib.sha256(elf.data).hexdigest() or
            audit["unmapped_initializers"] or report["missing_object_or_depfile"]):
        raise ValueError("linked initializer audit is incomplete or stale")
    raw, records = checked_link(raw_runtime, [(s.addr, s.addr + s.size) for s in sections.values()])
    if patched_bytes(raw, records) != elf.data:
        raise ValueError("unsealed player does not match the checked Gfx link")
    fixups = {site: value for site, (value, _) in records.items()}
    constants = read_constants(pinned("port/rom_symbols.ld"))
    overlays = {row["name"].removeprefix("overlays/"): row for row in donor_config(donor, PIN)["assets"]
                if row["name"].startswith("overlays/")}
    original_sections = {section.name: section for section in reference.sections}
    original_symbols = retail_symbols(reference)
    resolve_asset = external_gfx_resolver(sections, original_sections, original_symbols, plan)

    residents = audit["file_backed_initializers"]
    sources = []
    for item in residents:
        for path in item["sources"]:
            if path.startswith("assets/") and path.endswith(".inc.c") and ".tlut." not in path:
                group, resource = path[7:-6].rsplit("/", 1)
                sources.append((item["object"], item["symbol"], group, resource))
    descriptors = addresses_for_resources(sources, pinned, constants)
    native_sections = {section.name: section for section in elf.sections}
    entries = defaultdict(dict)
    for item in residents:
        name, address, size, region = (item[key] for key in ("symbol", "address", "size", "section"))
        overlay = region.removeprefix("ovld_")
        section = native_sections[region]
        offset = address - section.addr
        if not 0 <= offset <= section.size - size or name in entries[overlay]:
            raise ValueError("invalid or ambiguous linked overlay initializer: " + name)
        expected = elf.section_bytes(section)[offset:offset + size]
        origin = descriptors[name].get(item["object"])
        if origin is None:
            original = original_sections[".." + overlay]
            origin = rom_origin(rom, reference, original, original_symbols.get(original.idx, {}).get(name), size,
                                constants[f"_{overlay}SegmentRomStart"], constants[f"_{overlay}SegmentRomEnd"])
        entries[overlay][name] = address, expected, origin
    limbs = assign_generated(rom, entries, fixups, constants, overlays)

    def resolve(old, new):
        for group in entries.values():
            for address, expected, origin in group.values():
                if origin and 0 <= new - address < len(expected) and origin[2] + new - address == old:
                    return 0, new
        return resolve_asset(old, new)

    types = {
        "ovl_En_Sth": {"sChildDanceAnim": (ANIMATION, 16), "sParentDanceAnim": (ANIMATION, 16)},
        "ovl_Magic_Wind": {"sAnim": (CURVE_ANIMATION, 16), "sSkel": (SKELETON, 8),
                           "sSkel_Limbs_": (SCENE_POINTERS, limbs * 4),
                           **{name: (CURVE_LIMB, 12) for name in
                              ("sRootLimb", "sInnerCylinderLimb", "sOuterCylinderLimb")}},
    }
    for overlay, symbols in entries.items():
        if any(origin is None or origin[2] is None for _, _, origin in symbols.values()):
            raise ValueError("unattributed overlay initializer in " + overlay)
        base = native_sections["ovld_" + overlay].addr
        old_links = {origin[2]: name for name, (_, _, origin) in symbols.items()}
        old_layout = {name: (origin[0], len(data)) for name, (_, data, origin) in symbols.items()}
        layout = {name: (address - base, len(data)) for name, (address, data, _) in symbols.items()}
        for name, (address, expected, (start, limit, _)) in symbols.items():
            yield recipe_row(rom, overlay, name, address, expected, start, limit, types.get(overlay, {}).get(name),
                             (old_links, old_layout, layout, base), fixups, resolve)


def recipe_row(rom, overlay, name, address, expected, start, limit, typed, layouts, fixups, resolve):
    size = len(expected)
    kind, length = typed or (None, size)
    if not 0 <= start <= limit - length <= len(rom) - length:
        raise ValueError("overlay source outside its ROM span: " + name)
    source = rom[start:start + length]
    gfx, pointers = [], []
    if typed:
        converted = structure_transform(overlay, name, source, expected, *layouts, kind)
        if not converted:
            raise ValueError("overlay typed reconstruction differs: " + name)
        width, records = converted
        pointers = [[site, offset, layouts[-1]] for site, offset in records]
    else:
        width = source_width(source, expected)
        if width is None and size % VERTEX == 0 and ("_Vtx_" in name or name.endswith("Vtx")):
            if transform(source, VERTEX) == expected:
                width = VERTEX
        if width is None and name == "sAnim_8095D5D0_InterpolationData":
            if transform(source, CURVE_KNOTS) == expected:
                width = CURVE_KNOTS
        if width is None:
            gfx = gfx_piece(source, expected, address, fixups, resolve, transform)
            if not gfx:
                raise ValueError("overlay reconstruction differs: " + name)
            width = 4
    digest = hashlib.sha256(expected).hexdigest()
    ops = [[0, start, length, width]]
    reconstruct(rom, size, ops, digest, address, gfx, pointers)
    return {"name": PREFIX + f"{address:08x}", "address": address, "size": size, "rom_ops": ops,
            "gfx": gfx, "scene": pointers, "vrom": [], "sha256": digest}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("rom", "donor", "reference", "runtime", "runtime-raw", "audit", "plan", "base-recipe", "output"):
        parser.add_argument("--" + argument, type=Path, required=True)
    args = parser.parse_args()
    try:
        recipe = json.loads(args.base_recipe.read_text())
        if recipe["format"] != 1 or recipe["unresolved"] or any(r["name"].startswith(PREFIX) for r in recipe["ranges"]):
            raise ValueError("expected a complete base recipe without overlay spans")
        with args.rom.open("rb") as file:
            rom = normalize(file.read(OUTPUT_SIZE + 1))
        baseline = load_baseline()
        audit = json.loads(args.audit.read_text())
        runtime_elf, runtime_sections, _ = image(args.runtime)
        verify_build_baseline(runtime_elf, runtime_sections, baseline)
        verify_initializer_baseline(audit["linked_initializers"], baseline)
        ranges = list(derive(rom, args.donor, Elf(args.reference), args.runtime, args.runtime_raw,
                             audit, json.loads(args.plan.read_text())))
        recipe["ranges"] = sorted(recipe["ranges"] + ranges, key=lambda row: row["address"])
        linked_audit = audit["linked_initializers"]
        recipe["overlay_provenance"] = {
            "format": 1,
            "donor": PIN,
            "baseline_sha256": BASELINE_SHA256,
            # MIPS ELF used for ROM-byte provenance, not the sealer's
            # private ARM64 reference ELF.
            "mips_reference_sha256": hashlib.sha256(Elf(args.reference).data).hexdigest(),
            "candidate_runtime_sha256": linked_audit["candidate_sha256"],
            "linked_initializer_audit": linked_audit,
            "initializer_audit_sha256": hashlib.sha256(
                json.dumps(linked_audit, separators=(",", ":"), sort_keys=True).encode()
            ).hexdigest(),
            "initializer_count": len(linked_audit["file_backed_initializers"]),
            "span_count": len(ranges),
        }
        with new_output(args.output) as file:
            file.write(json.dumps(recipe, separators=(",", ":"), sort_keys=True).encode())
    except (OSError, ValueError, KeyError, TypeError, struct.error, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Overlay recipe rejected: {exc}\n")
    print(f"Reconstructed {len(ranges)} overlay spans from the ROM.")


if __name__ == "__main__":
    main()
