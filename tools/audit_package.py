#!/usr/bin/env python3
"""Audit a BananaOS Ocarina of Time candidate package (directory or ZIP)."""
import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import stat
import subprocess
import tempfile
import zipfile

from elfmini import Elf, SHT_NOBITS
from native_bundle_format import BOOT_TRUST, PAGE_SIZES
from native_external_layout import image, verify_reservations
from native_overlay_restore import locations, read_spans
from native_overlay_gate import verify_distribution_inventory
from native_romfree_auth import ROMFREE_FLAG

ALLOWED_NEEDED = {"libSDL2-2.0.so.0", "libm.so.6", "libc.so.6", "ld-linux-aarch64.so.1"}
LAUNCHER = "Ocarina of Time.sh"
ROOT_DIR = "oot-rgds-plus"
# Deliberately generous limits for source-only runtime and structural
# recipe; reviewed Python/launcher/notices have exact source lengths.
MAX_RUNTIME_BYTES = 128 * 1024 * 1024
MAX_RECIPE_BYTES = 128 * 1024 * 1024


ROOT = Path(__file__).resolve().parents[1]


def prep_closure():
    tools = ROOT / "tools"
    seen, queue = set(), ["prepare_rom.py", "prepare_native.py", "prep_ui.py"]
    while queue:
        name = queue.pop(0)
        if name in seen:
            continue
        seen.add(name)
        tree = ast.parse((tools / name).read_text())
        for node in ast.walk(tree):
            mods = []
            if isinstance(node, ast.Import):
                mods = [alias.name for alias in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module:
                mods = [node.module]
            for mod in mods:
                cand = mod.split(".")[0] + ".py"
                if (tools / cand).is_file() and cand not in seen:
                    queue.append(cand)
    return sorted(seen)


def expected_members():
    """Exact package closure derived from trusted preparation sources."""
    sources = {
        LAUNCHER: ROOT / "tools/run-oot-banana.sh",
        ROOT_DIR + "/THIRD_PARTY_NOTICES.md": ROOT / "THIRD_PARTY_NOTICES.md",
        ROOT_DIR + "/INSTALL.md": ROOT / "docs/INSTALL.md",
    }
    for name in prep_closure():
        sources[ROOT_DIR + "/prep/" + name] = ROOT / "tools" / name
    files = set(sources) | {ROOT_DIR + "/game.elf", ROOT_DIR + "/recipe.json"}
    directories = {ROOT_DIR, ROOT_DIR + "/prep"}
    return files, directories, sources


def check_package_tree(pkg_dir):
    pkg_dir = Path(pkg_dir)
    if pkg_dir.is_symlink() or not pkg_dir.is_dir():
        raise ValueError("expected an ordinary package directory")
    files, directories, sources = expected_members()
    seen_files, seen_dirs = set(), set()
    for item in pkg_dir.rglob("*"):
        rel = item.relative_to(pkg_dir).as_posix()
        mode = item.lstat().st_mode
        if stat.S_ISDIR(mode) and rel in directories:
            seen_dirs.add(rel)
        elif stat.S_ISREG(mode) and rel in files:
            seen_files.add(rel)
        else:
            raise ValueError(f"unexpected package entry or file type: {rel}")
    if seen_files != files or seen_dirs != directories:
        raise ValueError("package tree is not the exact required closure")
    # Compare against the review checkout, never imports declared by an
    # untrusted archive. Appending bytes to an approved .py is not allowed.
    for name, source in sources.items():
        if (pkg_dir / name).read_bytes() != source.read_bytes():
            raise ValueError(f"packaged source differs from reviewed source: {name}")
    return prep_closure()


def check_runtime_permissions(pkg_dir):
    """Require the two files invoked directly by Ports to be executable.

    Use the effective access check used by the runtime preflight rather than
    inspecting Unix mode bits: filesystems such as exFAT may synthesize access
    permissions from mount options.
    """
    pkg_dir = Path(pkg_dir)
    for name in (LAUNCHER, ROOT_DIR + "/game.elf"):
        path = pkg_dir / name
        if not os.access(path, os.X_OK):
            raise ValueError(f"package file is not executable: {name}")


def check_zip_members(archive):
    files, dirs, sources = expected_members()
    seen_files, seen_dirs = set(), set()
    for entry in archive.infolist():
        # Reject aliases, duplicate members, traversal, symlinks and special
        # Unix file types before extraction. orig_filename retains NUL suffixes
        # which ZipInfo.filename would otherwise silently discard.
        raw = entry.orig_filename
        if raw != entry.filename or entry.flag_bits & 1:
            raise ValueError("invalid or encrypted ZIP member")
        directory = entry.is_dir()
        mode = stat.S_IFMT(entry.external_attr >> 16)
        name = raw[:-1] if directory else raw
        allowed, seen = (dirs, seen_dirs) if directory else (files, seen_files)
        expected_type = stat.S_IFDIR if directory else stat.S_IFREG
        if (name not in allowed or name in seen or mode not in (0, expected_type)
                or (directory and entry.file_size != 0)):
            raise ValueError(f"unexpected or duplicate ZIP member: {raw!r}")
        if not directory:
            if name in sources:
                if entry.file_size != sources[name].stat().st_size:
                    raise ValueError(f"unexpected reviewed source size: {name}")
            else:
                limit = MAX_RUNTIME_BYTES if name.endswith("/game.elf") else MAX_RECIPE_BYTES
                if not 0 < entry.file_size <= limit:
                    raise ValueError(f"invalid bounded payload size: {name}")
        seen.add(name)
    if seen_files != files:
        raise ValueError("ZIP does not contain the complete required file closure")


def audit_zip(path):
    with tempfile.TemporaryDirectory(prefix="rgds-package-audit-") as tmp:
        with zipfile.ZipFile(path) as zf:
            check_zip_members(zf)
            zf.extractall(tmp)
        # ZipInfo mode bits are not restored by zipfile.extractall(). ZIP
        # permissions are checked from the archive metadata by its CI gates.
        return audit_dir(Path(tmp), check_permissions=False)


def audit_dir(pkg_dir, *, check_permissions=True):
    pkg_dir = Path(pkg_dir)
    prep_mods = check_package_tree(pkg_dir)
    if check_permissions:
        check_runtime_permissions(pkg_dir)

    launcher = pkg_dir / LAUNCHER
    if not launcher.is_file():
        raise ValueError(f"missing launcher: {LAUNCHER}")
    launcher_text = launcher.read_text()
    if "simple_ondemand" not in launcher_text or "prep_ui.py" not in launcher_text:
        raise ValueError("launcher missing required GPU governor or first-boot prep steps")

    root = pkg_dir / ROOT_DIR
    elf_path = root / "game.elf"
    recipe_path = root / "recipe.json"
    notices_path = root / "THIRD_PARTY_NOTICES.md"
    for req in (elf_path, recipe_path, notices_path):
        if not req.is_file() or req.stat().st_size == 0:
            raise ValueError(f"missing or empty package file: {req.relative_to(pkg_dir)}")

    elf, sections, loads = image(elf_path)
    trust_secs = [s for s in elf.sections if s.name == ".rgds_boot_trust"]
    if len(trust_secs) != 1 or trust_secs[0].size != BOOT_TRUST.size:
        raise ValueError("invalid .rgds_boot_trust section in game.elf")
    trust_bytes = elf.section_bytes(trust_secs[0])
    if not any(trust_bytes):
        raise ValueError("game.elf .rgds_boot_trust is unsealed")
    page_size, _, _ = BOOT_TRUST.unpack(trust_bytes)
    portable = bool(page_size & ROMFREE_FLAG)
    page_size &= ~ROMFREE_FLAG
    if page_size not in PAGE_SIZES:
        raise ValueError(f"invalid sealed page size: {page_size}")

    verify_reservations(elf, sections, loads, page_size)
    if any(s.type != SHT_NOBITS for s in sections.values()):
        raise ValueError("game.elf contains non-NOBITS asset section")
    spans = read_spans(elf)
    locs = locations(elf, sections, loads, spans, page_size, zero=True)
    recipe = json.loads(recipe_path.read_text())
    if portable:
        from native_romfree_package import audit_sealed
        audit_sealed(elf, sections, loads, recipe, page_size)
    else:
        verify_distribution_inventory(elf, sections, loads, recipe, page_size)

    proc = subprocess.run(["readelf", "-dW", str(elf_path)], capture_output=True, text=True, check=True)
    needed = set(re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", proc.stdout))
    extra = needed - ALLOWED_NEEDED
    if extra:
        raise ValueError(f"unexpected dynamic dependencies in game.elf: {sorted(extra)}")

    if recipe.get("format") != (2 if portable else 1) or recipe.get("unresolved"):
        raise ValueError("recipe.json is incomplete or invalid format")
    elf_sha = hashlib.sha256(elf_path.read_bytes()).hexdigest()
    if recipe.get("runtime_sha256") != elf_sha:
        raise ValueError("recipe.json runtime_sha256 does not match game.elf")
    expected_ranges = [(s.name, s.addr, s.size) for s in sections.values()] + [row[:3] for row in locs]
    actual_ranges = [(r["name"], r["address"], r["size"]) for r in sorted(recipe["ranges"], key=lambda r: r["address"])]
    if actual_ranges != sorted(expected_ranges, key=lambda row: row[1]):
        raise ValueError("recipe.json ranges do not match game.elf reservations + overlay spans")

    return {
        "elf_sha256": elf_sha,
        "page_size": page_size,
        "needed": sorted(needed),
        "asset_sections": len(sections),
        "overlay_spans": len(locs),
        "overlay_provenance": True,
        "recipe_format": recipe["format"],
        "recipe_ranges": len(actual_ranges),
        "prep_modules": len(prep_mods),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("target", type=Path, help="Extracted package directory or .zip archive")
    args = p.parse_args()
    try:
        if args.target.is_dir():
            report = audit_dir(args.target)
        elif args.target.is_file() and args.target.suffix == ".zip":
            report = audit_zip(args.target)
        else:
            raise ValueError("target must be a directory or .zip file")
    except (OSError, ValueError, KeyError, TypeError, struct.error, subprocess.CalledProcessError, zipfile.BadZipFile) as exc:
        p.exit(1, f"Package audit failed: {exc}\n")
    print(json.dumps(report, separators=(",", ":"), sort_keys=True))


if __name__ == "__main__":
    main()
