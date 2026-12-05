#!/usr/bin/env python3
"""Prepare and check a LOCAL experimental data file from private build artifacts.

This is not a ROM extractor, a loader, or a release tool.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import tempfile

from elfmini import SHT_NOBITS
from native_external_layout import image
from native_gfx_fixups import checked_link, patch_reserved, write_patched
from native_bundle_format import ENTRY, HEADER, MAGIC, PAGE_SIZES


def section_order(sections):
    return sorted(sections.values(), key=lambda s: s.addr)


def sha(data):
    return hashlib.sha256(data).digest()


def prepare(private_raw, runtime_raw, runtime_fixed, page_size, output):
    with tempfile.TemporaryDirectory(prefix=".external-data-", dir=output.parent) as tmp:
        root = Path(tmp)
        trial = root / "expected-runtime.elf"
        patch_reserved(private_raw, runtime_raw, trial, page_size)
        runtime = runtime_fixed.read_bytes()
        if trial.read_bytes() != runtime:
            raise ValueError("candidate runtime differs from the verified fixed link")
        private, sites = checked_link(private_raw)
        fixed = root / "materialized.elf"
        write_patched(private, sites, fixed)
        material, sections, _ = image(fixed)
        entries = section_order(sections)
        staged = root / "external-data.bin"
        with staged.open("xb") as f:
            f.write(HEADER.pack(MAGIC, page_size, len(entries), sha(runtime)))
            for s in entries:
                f.write(ENTRY.pack(s.addr, s.size, sha(material.section_bytes(s))))
            for s in entries:
                f.write(material.section_bytes(s))
        verify(runtime_fixed, staged, page_size)
        staged.chmod(0o600)
        output.hardlink_to(staged)
    return len(entries)


def verify(runtime_fixed, path, page_size):
    if page_size not in PAGE_SIZES:
        raise ValueError("invalid target page size")
    e, sections, _ = image(runtime_fixed)
    ordered = section_order(sections)
    if any(s.type != SHT_NOBITS for s in ordered):
        raise ValueError("runtime still contains file-backed payload")
    with path.open("rb") as f:
        magic, page, count, runtime_hash = HEADER.unpack(f.read(HEADER.size))
        if (magic, page, count, runtime_hash) != (MAGIC, page_size, len(ordered), sha(e.data)):
            raise ValueError("wrong data format, page size, entry count or runtime identity")
        expected = []
        end = 0
        for s in ordered:
            address, size, digest = ENTRY.unpack(f.read(ENTRY.size))
            if (address, size) != (s.addr, s.size) or address < end:
                raise ValueError("data range does not match a unique runtime reservation")
            expected.append((size, digest))
            end = address + size
        for size, digest in expected:
            data = f.read(size)
            if len(data) != size or sha(data) != digest:
                raise ValueError("data length or checksum mismatch")
        if f.read(1):
            raise ValueError("extra bytes at end of data file")
    return len(ordered)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="command", required=True)
    create = sub.add_parser("prepare-private")
    create.add_argument("--private-raw", required=True, type=Path)
    create.add_argument("--runtime-raw", required=True, type=Path)
    create.add_argument("--private-output", required=True, type=Path)
    check = sub.add_parser("verify-private")
    check.add_argument("--data", required=True, type=Path)
    for parser in (create, check):
        parser.add_argument("--runtime-fixed", required=True, type=Path)
        parser.add_argument("--page-size", required=True, type=int)
    a = p.parse_args()
    try:
        if a.command == "prepare-private":
            count = prepare(a.private_raw, a.runtime_raw, a.runtime_fixed, a.page_size, a.private_output)
        else:
            count = verify(a.runtime_fixed, a.data, a.page_size)
    except (OSError, ValueError, struct.error, IndexError) as exc:
        p.exit(1, f"Private external-data file rejected: {exc}\n")
    print(f"Checked {count} private data ranges. Not a release artifact.")


if __name__ == "__main__":
    main()
