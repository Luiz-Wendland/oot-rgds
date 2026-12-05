"""Validate the sealed in-place restore table for file-backed overlay data."""
import hashlib
import json
import re
import struct

from elfmini import SHF_ALLOC, SHF_EXEC, SHF_WRITE, SHT_PROGBITS
from native_external_layout import LOW, PF_R, PF_W, PF_X, PT_GNU_RELRO, PT_LOAD, overlap, round_up


SECTION = ".rgds_overlay_restore"
PREFIX = ".rgds_resident_"
COUNT = struct.Struct("<Q")
AUDIT_DIGEST = struct.Struct("<32s")
RECIPE_DIGEST = struct.Struct("<32s")
SPAN = struct.Struct("<QQ")
LIMIT = 256
MAX_SEALED_SPANS = LIMIT - (AUDIT_DIGEST.size + RECIPE_DIGEST.size) // SPAN.size
TABLE_SIZE = COUNT.size + LIMIT * SPAN.size


def table(elf):
    matches = [section for section in elf.sections if section.name == SECTION]
    if not matches:
        return None
    if len(matches) != 1:
        raise ValueError("ambiguous overlay restore table")
    section, = matches
    if (section.type != SHT_PROGBITS or section.flags & (SHF_ALLOC | SHF_EXEC | SHF_WRITE) != SHF_ALLOC or
            section.size != TABLE_SIZE):
        raise ValueError("invalid read-only overlay restore table")
    return section


def locations(elf, sections, loads, spans, page_size, *, zero=False):
    first_asset = min(section.addr for section in sections.values())
    overlays = [section for section in elf.sections if re.fullmatch(r"ovld_ovl_\w+", section.name)]
    result = []
    end = LOW
    for address, size in spans:
        if not end <= address < address + size <= first_asset:
            raise ValueError("invalid or overlapping overlay restore span")
        end = address + size
        owners = [section for section in overlays if section.type == SHT_PROGBITS and
                  section.flags & (SHF_ALLOC | SHF_EXEC | SHF_WRITE) == SHF_ALLOC | SHF_WRITE and
                  section.addr <= address < end <= section.addr + section.size]
        if len(owners) != 1:
            raise ValueError("overlay restore span is not unique writable overlay data")
        owner, = owners
        file_offset = owner.off + address - owner.addr
        if not any(kind == PT_LOAD and flags & (PF_R | PF_W | PF_X) == PF_R | PF_W and
                   start <= address < end <= file_end and off + address - start == file_offset
                   for kind, flags, off, start, file_end, _, _ in loads):
            raise ValueError("overlay span lacks writable non-executable file backing")
        if any(kind == PT_GNU_RELRO and overlap(address, end, start & -page_size, round_up(mem_end, page_size))
               for kind, _, _, start, _, mem_end, _ in loads):
            raise ValueError("overlay restore span intersects RELRO")
        if zero and any(elf.data[file_offset:file_offset + size]):
            raise ValueError("player ELF still contains bytes in an overlay restore span")
        result.append((PREFIX + f"{address:08x}", address, size, file_offset, owner.name))
    return result


def read_spans(elf):
    section = table(elf)
    if section is None:
        return []
    data = elf.section_bytes(section)
    count, = COUNT.unpack_from(data)
    end = COUNT.size + count * SPAN.size
    metadata_end = end + AUDIT_DIGEST.size + RECIPE_DIGEST.size
    if count > MAX_SEALED_SPANS or metadata_end > len(data) or any(data[metadata_end:]):
        raise ValueError("invalid overlay restore table count or padding")
    return list(SPAN.iter_unpack(data[COUNT.size:end]))


def read_audit_digest(elf):
    section = table(elf)
    if section is None:
        return bytes(AUDIT_DIGEST.size)
    data = elf.section_bytes(section)
    count, = COUNT.unpack_from(data)
    if count > MAX_SEALED_SPANS:
        raise ValueError("too many overlay spans for provenance table")
    return AUDIT_DIGEST.unpack_from(data, COUNT.size + count * SPAN.size)[0]


def overlay_recipe_digest(recipe):
    rows = sorted((row for row in recipe.get("ranges", [])
                   if row.get("name", "").startswith(PREFIX)),
                  key=lambda row: (row.get("address", -1), row.get("name", "")))
    provenance = dict(recipe.get("overlay_provenance", {}))
    provenance.pop("sealed_runtime_sha256", None)
    encoded = json.dumps(
        {"ranges": rows, "overlay_provenance": provenance},
        separators=(",", ":"), sort_keys=True
    ).encode()
    return hashlib.sha256(encoded).digest()


def read_recipe_digest(elf):
    section = table(elf)
    if section is None:
        return bytes(RECIPE_DIGEST.size)
    data = elf.section_bytes(section)
    count, = COUNT.unpack_from(data)
    if count > MAX_SEALED_SPANS:
        raise ValueError("too many overlay spans for provenance table")
    return RECIPE_DIGEST.unpack_from(
        data, COUNT.size + count * SPAN.size + AUDIT_DIGEST.size
    )[0]
