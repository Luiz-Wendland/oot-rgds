"""Identify byte-exact inline initializers without exporting cartridge bytes."""
from bisect import bisect_right
from collections import Counter, defaultdict
import hashlib
import re
import struct
from xml.etree import ElementTree

from elfmini import SHT_PROGBITS
from native_asset_pack import read_constants
from native_rom_recipe import BG_CAM, COLLISION_HEADER, structure_transform


DECLARATION = re.compile(
    r'^[ \t]*(?:static[ \t]+)?\w+\s+(\w+)(?:\[[^;\]{}]*\])?'
    r'[ \t]+RGDS_ROM_PAYLOAD\s*=\s*\{\n[ \t]*#include "assets/(.+)/([^/]+)\.inc\.c"',
    re.MULTILINE)


def addresses_for_declarations(inline_patch, pinned, segment_symbols):
    declarations = []
    for part in re.split(r"^--- a/", inline_patch, flags=re.MULTILINE)[1:]:
        name = part.split("\n", 1)[0].rsplit("/", 1)[-1]
        owner = name.removesuffix(".c") + ".o.fixed.i"
        postimage = "\n".join(line[1:] for line in part.splitlines()[2:] if line.startswith((" ", "+")))
        declarations.extend((owner, *row) for row in DECLARATION.findall(postimage))
    return addresses_for_resources(declarations, pinned, segment_symbols)


def addresses_for_resources(resources, pinned, segment_symbols):
    # Only the developer audits pinned XML. Player reconstruction never reads YAML.
    import yaml

    configuration = yaml.safe_load(pinned("baseroms/ntsc-1.0/config.yml"))
    sets = {entry["name"]: entry for entry in configuration["assets"]}
    declarations = defaultdict(dict)
    descriptors = {}
    for owner, symbol, asset_set, resource in resources:
        metadata = sets.get(asset_set)
        if metadata is None:
            continue
        if asset_set not in descriptors:
            descriptors[asset_set] = ElementTree.fromstring(pinned(metadata["xml_path"]))
        for file in descriptors[asset_set].findall("File"):
            segment = "_" + file.get("Name", "") + "SegmentRom"
            start, stop = (segment_symbols.get(segment + bound) for bound in ("Start", "End"))
            virtual = segment_symbols.get(segment.removesuffix("Rom") + "Start")
            if start is None or stop is None:
                continue
            for item in file:
                extracted = item.get("Name", "")
                if extracted != resource and extracted != resource.split(".", 1)[0]:
                    continue
                try:
                    offset = int(item.attrib["Offset"], 0)
                except (ValueError, KeyError):
                    continue
                origin = start + metadata.get("start_offset", 0) + offset
                limit = min(stop, start + metadata.get("end_offset", stop - start))
                if start <= origin < limit:
                    linked = None if virtual is None else virtual + origin - start
                    previous = declarations[symbol].setdefault(owner, (origin, limit, linked))
                    if previous != (origin, limit, linked):
                        raise ValueError("ambiguous pinned XML origin for " + owner + ":" + symbol)
    return declarations


def declared_origin(name, owner, declarations):
    possible = declarations[name]
    if not owner and len(possible) == 1:
        return next(iter(possible.values()))
    return possible.get(owner)


def gfx_piece(data, expected, address, fixups, resolve, transform):
    if len(data) % 8 or address % 8:
        return None
    result = bytearray(transform(data, 4))
    relocations = []
    for site in range(4, len(result), 8):
        pointer = fixups.get(address + site)
        if pointer is None:
            continue
        previous, = struct.unpack_from(">I", data, site)
        target = resolve(previous, pointer)
        if target is None:
            continue
        struct.pack_into("<I", result, site, pointer)
        relocations.append([site, *target])
    return relocations if relocations and result == expected else None


def collision_sources(rom, declarations, symbols):
    layouts = defaultdict(dict)
    for name, dest, size, owner in symbols:
        layouts[owner][name] = (dest, size)
    typed = {}
    for owner, (start, limit, virtual) in declarations["sCol"].items():
        if virtual is None or not 0 <= start <= limit - 44 <= len(rom) - 44:
            continue
        header = rom[start:start + 44]
        vertices, polygons = struct.unpack_from(">H6xH", header, 12)
        original = {"sCol": (start, 44)}
        native = layouts[owner]
        fields = (("sVtxList", 16, vertices * 6), ("sPolyList", 24, polygons * 16),
                  ("sSurfaceTypes", 28, native.get("sSurfaceTypes", (0, 0))[1]), ("sBgCamList", 32, 8))
        for name, field, size in fields:
            pointer, = struct.unpack_from(">I", header, field)
            offset = start + pointer - virtual
            if name not in native or not pointer or not size or not 0 <= offset <= limit - size:
                break
            original[name] = (offset, size)
        else:
            links = {virtual + offset - start: name for name, (offset, _) in original.items()}
            for name, (offset, _) in original.items():
                declarations[name][owner] = (offset, limit, virtual + offset - start)
            typed[owner] = (original, links, native)
    return typed


def coverage(rom, reference, native, section, rom_symbols, inline_patch, transform, source_width, pinned,
             fixups, resolve_external):
    segment_symbols = read_constants(rom_symbols)
    vertex_names = set(re.findall(r"^\+\s*(?:static\s+)?Vtx\s+(\w+)\[.*RGDS_ROM_PAYLOAD", inline_patch,
                                  flags=re.MULTILINE))
    candidates = defaultdict(list)
    for name, address, size, kind, _, index in reference.symbols():
        if kind != 1 or not size or not 0 < index < len(reference.sections):
            continue
        original = reference.sections[index]
        if not original.name.startswith("..") or original.type != SHT_PROGBITS:
            continue
        tag = "_" + original.name[2:] + "SegmentRom"
        start, stop = (segment_symbols.get(tag + suffix) for suffix in ("Start", "End"))
        offset = address - original.addr
        if start is None or stop is None or not 0 <= offset <= min(stop - start, original.size) - size:
            continue
        candidates[name].append((start + offset, size, original.off + offset))
    declarations = addresses_for_declarations(inline_patch, pinned, segment_symbols)
    symbols = []
    owner = ""
    for name, address, size, kind, binding, index in native.symbols():
        if kind == 4:  # STT_FILE owns the following local symbols
            owner = name
        if index == section.idx and kind == 1 and size:
            symbols.append((name, address - section.addr, size, owner if binding == 0 else ""))
    counts = Counter(name for name, _, _, _ in symbols)
    collision = collision_sources(rom, declarations, symbols)
    owners = []
    for name, dest, size, owner in symbols:
        origin = declared_origin(name, owner, declarations)
        if origin is not None and origin[2] is not None:
            owners.append((section.addr + dest, size, origin[2]))
    owners.sort()
    starts = [address for address, _, _ in owners]

    def resolve(old, new):
        if section.addr <= new < section.addr + section.size:
            index = bisect_right(starts, new) - 1
            if index >= 0:
                address, size, virtual = owners[index]
                if new - address < size and virtual + new - address == old:
                    return new - section.addr, section.addr
            return None
        return resolve_external(old, new)

    target = native.section_bytes(section)
    covered = bytearray(section.size)
    matches = []
    unresolved = []
    for name, dest, size, owner in sorted(symbols, key=lambda entry: entry[1]):
        if not 0 <= dest <= section.size - size:
            raise ValueError("inline symbol outside its counted section")
        origins = candidates[name]
        origin = declared_origin(name, owner, declarations)
        expected = target[dest:dest + size]
        structs = collision.get(owner)
        source_size = structs[0].get(name, (0, size))[1] if structs is not None else size
        if origin is not None and origin[0] + source_size <= origin[1] <= len(rom):
            src = origin[0]
            data = rom[src:src + source_size]
            reason = "XML source needs typed reconstruction or relocation"
        elif len(origins) != 1 or counts[name] != 1:
            reason = "ambiguous symbol; resolve by translation unit" if origins else "missing MIPS symbol"
            data = None
        else:
            src, old_size, offset = origins[0]
            data = rom[src:src + size]
            if old_size != size:
                reason = "native symbol extent differs"
                data = None
            elif data != reference.data[offset:offset + size]:
                reason = "MIPS source bytes disagree with retail ROM"
                data = None
            else:
                reason = "needs typed reconstruction or relocation"
        if data is not None:
            width = source_width(data, expected)
            relocations = []
            pointers = []
            if width is None and structs is not None and name in ("sCol", "sBgCamList"):
                old, links, new = structs
                converted = structure_transform("", name, data, expected, links, old, new, section.addr,
                                                COLLISION_HEADER if name == "sCol" else BG_CAM)
                if converted is not None:
                    width, pointers = converted
            if width is None and name in vertex_names and size % 16 == 0 and transform(data, 16) == expected:
                width = 16
            if width is None:
                relocations = gfx_piece(data, expected, section.addr + dest, fixups, resolve, transform)
                if relocations:
                    width = 4
            if width is not None:
                covered[dest:dest + size] = b"\1" * size
                matches.append({"symbol": name, "owner": owner, "rom_op": [dest, src, len(data), width],
                                "size": size, "address": section.addr + dest, "gfx": relocations,
                                "scene": [[site, offset, section.addr] for site, offset in pointers],
                                "sha256": hashlib.sha256(expected).hexdigest()})
                continue
        unresolved.append({"symbol": name, "offset": dest, "size": size, "reason": reason})
    return {"verified_bytes": sum(covered), "pieces": matches, "unresolved": unresolved,
            "unattributed_nonzero_bytes": sum(bool(value) for value, checked in zip(target, covered)
                                             if not checked)}
