#!/usr/bin/env python3
"""Stage a candidate code-object response without touching the private build."""
import argparse
from pathlib import Path
import shlex
import struct
import tempfile

from elfmini import Elf
from native_inline_reserve import INLINE, convert
from subprocess import CalledProcessError


def stage(manifest, worktree, objcopy, out):
    worktree = worktree.resolve(strict=True)
    out = out.resolve(strict=True)
    objects = [worktree / line for line in manifest.read_text().splitlines()]
    if not objects:
        raise ValueError("empty code-object inventory")
    seen, response = set(), []
    with tempfile.TemporaryDirectory(prefix="code-staging-", dir=out) as tmp:
        paths = Path(tmp)
        for i, raw in enumerate(objects):
            obj = raw.resolve(strict=True)
            if (not obj.is_relative_to(worktree) or obj.suffix != ".o" or obj in seen or
                    obj.is_relative_to(out) or "\n" in str(obj)):
                raise ValueError(f"invalid or duplicate code-object path: {raw}")
            seen.add(obj)
            e = Elf(obj)
            if e.bits != 64 or e.e != "<" or e.data[16:20] != b"\x01\x00\xb7\x00":
                raise ValueError(f"expected AArch64 ET_REL: {raw}")
            if any(s.name == INLINE for s in e.sections):
                converted = paths / f"{i}.o"
                convert(objcopy, obj, converted)
                target = out / converted.name
                response.append(target)
            else:
                response.append(obj)
        staging = paths / "candidate-objects.rsp"
        staging.write_text("".join(shlex.quote(str(p)) + "\n" for p in response))
        # Publish the response last; the caller supplies a fresh private directory.
        for obj in paths.glob("*.o"):
            (out / obj.name).hardlink_to(obj)
        (out / staging.name).hardlink_to(staging)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--manifest", required=True, type=Path)
    p.add_argument("--worktree", required=True, type=Path)
    p.add_argument("--objcopy", required=True)
    p.add_argument("--stage", required=True, type=Path)
    a = p.parse_args()
    try:
        stage(a.manifest, a.worktree, a.objcopy, a.stage)
    except (OSError, ValueError, struct.error, IndexError, CalledProcessError) as exc:
        p.exit(1, f"Candidate object staging rejected: {exc}\n")


if __name__ == "__main__":
    main()
