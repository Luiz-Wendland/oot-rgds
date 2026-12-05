#!/usr/bin/env python3
"""Generate scalar audio declarations from the pinned public donor.

Read tracked symbol files by exact git object, not an extracted ROM, private
MIPS ELF, or a modified worktree. This covers table offsets/sizes, not the
sample-level _Off inventory or proprietary audio content.
"""
import argparse
from pathlib import Path
import re
import subprocess

from native_audio_constants import GROUPS, NAME, U32_MAX, header, retail_inventory_text

PIN = "2e5f586466b95fd64eb82914a1fc5e83e3de3f94"
EXPECTED = {"SampleBank": 6, "Sequence": 109, "Soundfont": 38}


def public_values(audio, symbols):
    vals = retail_inventory_text(audio)
    ranges = {}
    for line in symbols.splitlines():
        m = re.fullmatch(r"\s*_(Audiotable|Audioseq|Audiobank)Segment(RomStart|RomEnd|Start|End)\s*=\s*(0x[0-9a-fA-F]+);\s*", line)
        if m:
            key = (m[1], m[2])
            if key in ranges:
                raise ValueError("duplicate public audio segment symbol")
            ranges[key] = int(m[3], 16)
    counts = dict.fromkeys(GROUPS, 0)
    for kind, seg in GROUPS.items():
        start, end, vstart, vend = (ranges[(seg, k)] for k in ("RomStart", "RomEnd", "Start", "End"))
        if not 0 <= start < end <= U32_MAX or vstart != 0 or vend != end-start:
            raise ValueError("invalid public audio segment extent")
        for name, value in vals.items():
            if not name.startswith(kind + "_"):
                continue
            m = NAME.fullmatch(name)
            if m[2] == "Start":
                size = vals.get(name[:-6] + "_Size", 0)
                if not 0 <= value < vend or not 0 < size <= vend-value:
                    raise ValueError("out-of-range audio table entry: " + name)
                counts[kind] += 1
            elif name[:-5] + "_Start" not in vals:
                raise ValueError("unpaired audio table size: " + name)
    if counts != EXPECTED or len(vals) != 2*sum(EXPECTED.values()):
        raise ValueError("unexpected pinned audio table inventory")
    return vals


def read_public(donor):
    def git(*args):
        return subprocess.check_output(["git", "-C", str(donor), *args], text=True)
    if git("rev-parse", "HEAD").strip() != PIN:
        raise ValueError("expected exact pinned donor HEAD")
    return public_values(git("show", PIN + ":port/audio_syms_stub.ld"),
                         git("show", PIN + ":port/rom_symbols.ld"))


def generate(donor):
    return header(read_public(donor)).replace("Private build output: checked MIPS reference audio constants.",
                                  "Pinned public donor audio table layout; no ROM bytes.")


def size_headers(values):
    """Match donor tools/audio/afile_sizes.c: section size == _Size symbol.
    These are retail sizes used by session_init, not expanded native fonts.
    Preserve the exact inventory (sequence aliases do not have objects).
    """
    out = {}
    for kind, stem, count in (("Sequence", "sequence", 109),
                              ("Soundfont", "soundfont", 38)):
        sizes = {n[:-5]: v for n,v in values.items()
                 if n.startswith(kind+"_") and n.endswith("_Size")}
        if (len(sizes) != count or
                any(not re.fullmatch(kind+r"_[0-9]+", name) or
                    type(v) is not int or not 0 < v <= U32_MAX
                    for name,v in sizes.items())):
            raise ValueError("invalid audio file size inventory: " + kind)
        guard = stem.upper()+"_SIZES_H_"
        rows = [f"#ifndef {guard}", f"#define {guard}"]
        rows += [f"#define {name}_SIZE 0x{v:X}" for name,v in
                 sorted(sizes.items(), key=lambda p: int(p[0].rsplit("_",1)[1]))]
        rows += [f"#define NUM_{stem.upper()}S {count}", "#endif"]
        out[f"assets/audio/{stem}_sizes.h"] = "\n".join(rows)+"\n"
    return out


def generate_sizes(donor, dest):
    files = size_headers(read_public(donor))
    for name, content in files.items():
        p = dest/name
        p.parent.mkdir(parents=True, exist_ok=True)
        if p.is_symlink():
            raise ValueError("refusing symlink audio output")
        tmp = p.with_suffix(".h.new")
        tmp.write_text(content)
        tmp.replace(p)
    return len(files)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--donor", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--sizes-root", type=Path, help="emit both afile_sizes-compatible headers below this include root")
    a = p.parse_args()
    try:
        data = generate(a.donor)
        a.out.parent.mkdir(parents=True, exist_ok=True)
        tmp = a.out.with_suffix(a.out.suffix + ".new")
        tmp.write_text(data)
        tmp.replace(a.out)
        if a.sizes_root:
            generate_sizes(a.donor, a.sizes_root)
            print("Generated 109 sequence and 38 soundfont size declarations from pinned public symbols")
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as e:
        p.exit(1, f"Public audio layout rejected: {e}\n")
    print("Generated 153 public audio offset/size pairs without a ROM or MIPS reference")


if __name__ == "__main__":
    main()
