"""Private coverage report for the native ROM-to-ELF reconstruction."""
from bisect import bisect_right
from collections import Counter
import re
import struct

from elfmini import Elf, SHT_RELA


# These are discovery hints for extractor-generated declarations, never
# a license, provenance claim, or permission to generate an operation.
SYMBOL_TYPES = re.compile(
    r"Vtx|Vertices|Vertex|RoomShape|DListsEntries|AltHeaders|_Cmds|RoomList|"
    r"EnvLightSettings|TransitionActor|ActorEntry|Collision|_Col$|BgCam|WaterBox|"
    r"PathList|Skeleton|Skel|Limb|Animation|FrameData|JointIndices|"
    r"Texture|Tex|TLUT|Palette|Material|JFIF|Gfx|DL(?:_|$)|"
    r"SoundFont|Sample|Envelope|Sequence|Message|Text"
)


def format_hint(name):
    hints = SYMBOL_TYPES.findall(name)
    return hints[-1] if hints else None


def family(name, members):
    if name == ".rgds_payload_inline":
        return "inline-initializers"
    if name == ".rgds_payload_non_vrom_assets":
        return "non-vrom-mixed"
    group = name.removeprefix(".rgds_asset_")
    if group.endswith("_scene") or "_room_" in group:
        return "scene-room-collision"
    if group.startswith("object_") or group.endswith("_keep") or "animetion" in group:
        return "object-model-animation"
    if "message" in group or "font_static" in group or group == "kanji":
        return "messages-fonts"
    if any(root.startswith("assets/audio/") for root in members):
        return "audio"
    if group.startswith("vr_") or any(root.startswith("assets/textures/") for root in members):
        return "textures-materials"
    return "other-vrom"


class Inventory:
    def __init__(self, sections, fixups, grouped_objects=None):
        self.sections = sorted(sections, key=lambda section: section.addr)
        self.starts = [section.addr for section in self.sections]
        self.relocations = {section.name: [] for section in self.sections}
        for site, value in sorted(fixups.items()):
            source = self.owner(site)
            if source is None:
                continue
            target = self.owner(value)
            if value < 0x10000000:
                kind = "segmented-or-constant"
            elif target is None:
                kind = "runtime-reference"
            else:
                kind = "same-region" if target is source else "cross-region"
            self.relocations[source.name].append((site - source.addr, kind))
        self.rows = []
        self.grouped_objects = grouped_objects

    def owner(self, address):
        index = bisect_right(self.starts, address) - 1
        if index < 0:
            return None
        section = self.sections[index]
        return section if address < section.addr + section.size else None

    def add(self, section, members, recipe=None, original=None, old_align=None,
            original_symbols=None, native_symbols=None, source=None, target=None, source_width=None):
        row = {
            "region": section.name, "family": family(section.name, members),
            "status": "verified" if recipe else "unresolved",
            "size": section.size, "alignment": section.alignment,
            "original_size": len(original) if original is not None else None,
            "reference_section_alignment": old_align,
            "gfx_relocations": dict(Counter(kind for _, kind in self.relocations[section.name])),
        }
        if self.grouped_objects is not None and section.name != ".rgds_payload_inline":
            group = section.name.removeprefix(".rgds_asset_").removeprefix(".rgds_payload_")
            row["object_relocations"] = grouped_relocations(self.grouped_objects / (group + ".o"), section.name)
        if recipe:
            ops, gfx, scene, vrom = recipe
            row["transforms"] = dict(Counter(op[-1] for op in ops))
            row["verified_relocations"] = {"gfx": len(gfx), "pointers": len(scene), "vrom": len(vrom)}
        elif original_symbols is not None:
            self.classify_members(row, original_symbols, native_symbols, original, source, target, source_width)
        else:
            row["blocker"] = "no single original VROM range; trace linked inputs and source symbols"
            row["linked_inputs"] = list(members)
            row["symbols"] = [{"symbol": name, "native": [offset, size],
                               "format_hint": format_hint(name),
                               "classification": "unmapped-source"}
                              for name, (offset, size) in sorted((native_symbols or {}).items(),
                                                                 key=lambda entry: entry[1])]
        self.rows.append(row)

    def classify_members(self, row, old_symbols, native_symbols, original, source, target, source_width):
        gaps = []
        records = []
        end = 0
        relocs = self.relocations[row["region"]]
        offsets = [site for site, _ in relocs]
        for name, (dst, size) in sorted(native_symbols.items(), key=lambda member: member[1]):
            if dst > end and any(target[end:dst]):
                gaps.append([end, dst])
            src, old_size = old_symbols.get(name, (None, None))
            item = {
                "symbol": name, "format_hint": format_hint(name),
                "native": [dst, size], "original": [src, old_size],
                "gfx_relocations": dict(Counter(kind for _, kind in relocs[
                    bisect_right(offsets, dst - 1):bisect_right(offsets, dst + size - 1)])),
            }
            if src is None:
                item["classification"] = "missing-original-symbol"
            elif not 0 <= src <= len(source) - old_size or source[src:src + old_size] != original[src:src + old_size]:
                item["classification"] = "mips-symbol-bytes-differ-from-rom"
            elif old_size != size:
                item["classification"] = "layout-change"
            else:
                width = source_width(source[src:src + size], target[dst:dst + size])
                item["classification"] = "endian-or-copy-match" if width else "typed-transform-or-relocation-needed"
                item["word_width"] = width
            records.append(item)
            end = max(end, dst + size)
        if end < len(target) and any(target[end:]):
            gaps.append([end, len(target)])
        row["symbol_classes"] = dict(Counter(item["classification"] for item in records))
        row["unowned_nonzero_ranges"] = gaps
        row["symbols"] = records
        row["blocker"] = "whole-region recipe not established"

    def report(self):
        summary = {}
        for row in self.rows:
            counts = summary.setdefault(row["family"], Counter())
            status = row["status"]
            counts[status] += 1
            counts[f"{status}_bytes"] += row["size"]
        return {"families": summary, "regions": self.rows}


def grouped_relocations(path, payload):
    elf = Elf(path)
    if elf.bits != 64 or elf.e != "<" or elf.data[16:20] != b"\x01\x00\xb7\x00":
        raise ValueError("expected relocatable AArch64 asset object")
    counts = Counter()
    for section in elf.sections:
        if section.type != SHT_RELA or elf.sections[section.info].name != payload:
            continue
        for _, info, _ in struct.iter_unpack("<QQq", elf.section_bytes(section)):
            kind = info & 0xffffffff
            counts[{257: "R_AARCH64_ABS64", 258: "R_AARCH64_ABS32",
                    260: "R_AARCH64_PREL64", 261: "R_AARCH64_PREL32"}.get(kind, str(kind))] += 1
    return dict(counts)
