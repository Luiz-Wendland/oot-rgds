#!/usr/bin/env python3
"""Check a proposed external-data layout against a private AArch64 link.

This is a layout gate, not a data-provenance or release attestation.
"""
import argparse
import struct

from elfmini import Elf, SHF_ALLOC, SHF_EXEC, SHF_WRITE, SHT_NOBITS, SHT_PROGBITS

LOW, HIGH = 0x20000000, 0x40000000
PF_X, PF_W, PF_R = 1, 2, 4
PT_LOAD, PT_GNU_RELRO = 1, 0x6474E552


def overlap(a, b, c, d):
    return a < d and c < b and a < b and c < d


def round_up(n, alignment):
    return (n + alignment - 1) & -alignment


def image(path):
    e = Elf(path)
    if e.bits != 64 or e.e != "<" or e.data[16:20] != b"\x02\x00\xb7\x00":
        raise ValueError("expected non-PIE AArch64 ET_EXEC")
    offset, = struct.unpack_from("<Q", e.data, 32)
    entsize, count = struct.unpack_from("<HH", e.data, 54)
    if not count or count == 0xffff or entsize != 56 or offset + entsize * count > len(e.data):
        raise ValueError("invalid program header table")
    segments = []
    for i in range(count):
        kind, flags, off, start, _, file_len, mem_len, align = struct.unpack_from(
            "<IIQQQQQQ", e.data, offset + i * entsize)
        if kind not in (PT_LOAD, PT_GNU_RELRO):
            continue
        if kind == PT_LOAD and (file_len > mem_len or off + file_len > len(e.data) or
                                not LOW <= start < HIGH or start + mem_len > HIGH):
            raise ValueError("invalid or out-of-window PT_LOAD")
        segments.append((kind, flags, off, start, start + file_len, start + mem_len, align))
    sections = {}
    for s in e.sections:
        if not s.name.startswith((".rgds_asset_", ".rgds_payload_")):
            continue
        if s.name in sections or not s.size or not s.flags & SHF_ALLOC or s.flags & SHF_EXEC:
            raise ValueError(f"invalid or duplicate payload section: {s.name}")
        sections[s.name] = s
    if not sections:
        raise ValueError("no known payload sections")
    return e, sections, segments


def verify_loader_table(e, sections):
    ranges = sorted(sections.values(), key=lambda s: s.addr)

    def read_object(name, expected):
        rows = [(addr, size, idx) for sym, addr, size, kind, bind, idx in e.symbols()
                if sym == name and kind == 1 and bind == 1]
        if len(rows) != 1:
            raise ValueError(f"missing or ambiguous compiled loader symbol: {name}")
        addr, size, idx = rows[0]
        if size != expected or not 0 < idx < len(e.sections):
            raise ValueError(f"wrong compiled loader symbol size: {name}")
        s = e.sections[idx]
        if (s.type != SHT_PROGBITS or not s.flags & SHF_ALLOC or s.flags & SHF_EXEC or
                not s.addr <= addr <= s.addr + s.size - size):
            raise ValueError(f"loader symbol is not file-backed data: {name}")
        pos = s.off + addr - s.addr
        return e.data[pos:pos+size]

    count, = struct.unpack("<Q", read_object("gRgdsExternalRangeCount", 8))
    table = read_object("gRgdsExternalRanges", 16 * len(ranges))
    if count != len(ranges) or list(struct.iter_unpack("<QQ", table)) != [(s.addr, s.size) for s in ranges]:
        raise ValueError("compiled loader table differs from verified ranges")


def verify_reservations(candidate, sections, loads, page_size):
    if page_size not in (4096, 16384, 65536):
        raise ValueError("page size must be 4096, 16384, or 65536")
    pages = []
    end = LOW
    for name, t in sorted(sections.items(), key=lambda item: item[1].addr):
        if t.type != SHT_NOBITS or not end <= t.addr < t.addr + t.size <= HIGH:
            raise ValueError(f"{name}: overlapping or invalid zero-filled reservation")
        end = t.addr + t.size
        lo, hi = t.addr & -page_size, round_up(end, page_size)
        covering = 0
        for kind, flags, off, start, file_end, mem_end, align in loads:
            if kind == PT_GNU_RELRO:
                if overlap(lo, hi, start & -page_size, round_up(mem_end, page_size)):
                    raise ValueError(f"{name}: reservation intersects GNU_RELRO")
                continue
            if start == mem_end or not overlap(lo, hi, start & -page_size, round_up(mem_end, page_size)):
                continue
            if (not start <= t.addr or end > mem_end or flags & (PF_R | PF_W | PF_X) != (PF_R | PF_W) or
                    align < page_size or (start - off) % page_size or (file_end > start and round_up(file_end, page_size) > lo)):
                raise ValueError(f"{name}: reservation shares mapped pages or is not writable non-executable")
            covering += 1
        if covering != 1:
            raise ValueError(f"{name}: expected exactly one covering PT_LOAD")
        pages.append((lo, hi, name))
    # A data page may hold several adjacent payload groups, but no ordinary
    # allocated section; protect it after loading without changing code/data permissions.
    for lo, hi, name in pages:
        for s in candidate.sections:
            if s.name not in sections and s.flags & SHF_ALLOC and overlap(lo, hi, s.addr, s.addr + s.size):
                raise ValueError(f"{name}: payload page also contains {s.name}")


def verify(private_path, candidate_path, page_size, require_loader_table=False):
    _, old, old_loads = image(private_path)
    candidate, new, new_loads = image(candidate_path)
    if old.keys() != new.keys():
        raise ValueError("candidate payload inventory differs from private reference")
    for name, s in sorted(old.items()):
        t = new[name]
        end = s.addr + s.size
        if (s.type != SHT_PROGBITS or t.type != SHT_NOBITS or
                (s.addr, s.size, s.alignment) != (t.addr, t.size, t.alignment)):
            raise ValueError(f"{name}: require matching data extent from PROGBITS to NOBITS")
        if not any(kind == PT_LOAD and not flags & PF_X and start <= s.addr and end <= file_end and
                   s.off == off + s.addr - start for kind, flags, off, start, file_end, _, _ in old_loads):
            raise ValueError(f"{name}: private bytes not in a non-executable load segment")
    verify_reservations(candidate, new, new_loads, page_size)
    if require_loader_table:
        verify_loader_table(candidate, new)
    print(f"Layout gate passed for {len(new)} known payload sections; not a release attestation.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--private-elf", required=True)
    parser.add_argument("--runtime-elf", required=True)
    parser.add_argument("--page-size", type=int, required=True)
    parser.add_argument("--require-loader-table", action="store_true")
    args = parser.parse_args()
    try:
        verify(args.private_elf, args.runtime_elf, args.page_size, args.require_loader_table)
    except (OSError, ValueError, struct.error, IndexError) as exc:
        parser.exit(1, f"External layout rejected: {exc}\n")


if __name__ == "__main__":
    main()
