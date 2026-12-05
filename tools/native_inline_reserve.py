#!/usr/bin/env python3
"""Replace the marked inline section in one private AArch64 code object.

This preserves local symbol and relocation targets, not asset provenance.
"""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

from elfmini import Elf, SHF_ALLOC, SHF_EXEC, SHT_NOBITS, SHT_PROGBITS, SHT_REL, SHT_RELA

INLINE = ".rgds_payload_inline"


def view(path):
    e = Elf(path)
    if e.bits != 64 or e.e != "<" or e.data[16:20] != b"\x01\x00\xb7\x00":
        raise ValueError("expected relocatable AArch64 ELF object")
    ranges = [s for s in e.sections if s.name == INLINE]
    if len(ranges) != 1 or not ranges[0].size or not ranges[0].flags & SHF_ALLOC or ranges[0].flags & SHF_EXEC:
        raise ValueError("expected one non-executable marked inline section")
    return e, ranges[0]


def content_signature(e):
    # Relocation section indices may change when objcopy drops debug sections.
    return Counter((s.name, s.type, s.size, s.flags, s.alignment,
                    hashlib.sha256(e.section_bytes(s)).digest() if s.type != SHT_NOBITS else None)
                   for s in e.sections if s.flags & SHF_ALLOC and s.name != INLINE)


def inline_symbols(e, sec):
    return Counter((name, value, size, kind, binding)
                   for name, value, size, kind, binding, idx in e.symbols() if idx == sec.idx)


def convert(objcopy, source, destination):
    if source.resolve() == destination.resolve():
        raise ValueError("refusing to overwrite the private input object")
    if destination.exists() or destination.is_symlink():
        raise ValueError("choose a new output object")
    original, marked = view(source)
    if marked.type != SHT_PROGBITS:
        raise ValueError("expected file-backed private inline data")
    with tempfile.TemporaryDirectory(prefix=".inline-reserve-", dir=destination.parent) as tmp:
        root = Path(tmp)
        zeros = root / "zeros"
        with zeros.open("wb") as out:
            out.truncate(marked.size)
        clean = root / "zero.o"
        subprocess.run([
            objcopy, "--strip-debug", f"--remove-relocations={INLINE}",
            "--update-section", f"{INLINE}={zeros}", str(source.resolve()), str(clean)
        ], check=True)
        e, section = view(clean)
        if ((section.flags, section.size, section.alignment) != (marked.flags, marked.size, marked.alignment) or
                content_signature(original) != content_signature(e) or
                inline_symbols(original, marked) != inline_symbols(e, section) or
                any(s.type in (SHT_REL, SHT_RELA) and s.info == section.idx and s.size for s in e.sections)):
            raise ValueError("objcopy changed section layout, other allocated bytes, symbols or inline relocations")
        if section.type != SHT_PROGBITS or any(e.section_bytes(section)):
            raise ValueError("objcopy did not zero the complete payload")
        # BFD keeps updated ELF sections file-backed; zero the bytes above
        # *before* changing sh_type. Linkers will not copy this range.
        shoff, = struct.unpack_from("<Q", e.data, 0x28)
        shentsize, = struct.unpack_from("<H", e.data, 0x3a)
        data = bytearray(e.data)
        struct.pack_into("<I", data, shoff + section.idx * shentsize + 4, SHT_NOBITS)
        clean.write_bytes(data)
        after, out_section = view(clean)
        if out_section.type != SHT_NOBITS or content_signature(after) != content_signature(original):
            raise ValueError("failed to produce an equivalent object with an inline reservation")
        clean.chmod(0o600)
        # Same filesystem, never overwrite an existing output (including races).
        destination.hardlink_to(clean)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--objcopy", required=True)
    p.add_argument("--input", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    try:
        convert(a.objcopy, a.input, a.output)
    except (OSError, ValueError, struct.error, IndexError, subprocess.CalledProcessError) as exc:
        p.exit(1, f"Inline reservation rejected: {exc}\n")


if __name__ == "__main__":
    main()
