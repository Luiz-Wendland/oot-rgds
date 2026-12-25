#!/usr/bin/env python3
"""Verify a packaged Phase 3 experimental ZIP (offline, no ROM/hardware).

Checks archive integrity and exact closure, clean extraction with spaces in
the path, executable permissions, launcher/profile mapping, Phase 3 AArch64
sealed ELF audit, recipe/runtime hash binding, dynamic NEEDED whitelist,
absence of RPATH/RUNPATH, and absence of ROM/saves/cache/credentials.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(HERE))

from audit_package import ALLOWED_NEEDED, MAX_RECIPE_BYTES, MAX_RUNTIME_BYTES, prep_closure
from elfmini import SHT_NOBITS
from native_bundle_format import BOOT_TRUST, PAGE_SIZES
from native_external_layout import image, verify_reservations
from native_overlay_restore import read_spans, locations
from native_romfree_auth import ROMFREE_FLAG
from native_romfree_package import audit_sealed
from profile_table import (
    RECOMMENDED_PROFILE, RUNTIME_ROOT, PROFILES, PLANNED_FLAGS, launcher_text,
)

ARCHIVE_BASENAME = "oot-rgds-plus-1024-phase3-experimental.zip"
EXECUTABLE_SUFFIXES = (".sh",)
FORBIDDEN_NAMES = re.compile(
    r"(^|/)(baserom\.z64|baserom-decompressed\.z64|external-data\.bin|"
    r"oot-rgds-native/(saves|cache|logs|config)|saves/|cache/|logs/)", re.I)
FORBIDDEN_SUFFIXES = (".z64", ".n64", ".v64", ".sav", ".srm", ".sra", ".rtc",
                      ".state", ".ppf", ".ips", ".bps", ".log", ".bin")


def expected_profiles_json():
    data = {
        "schema": 1,
        "package": "oot-rgds-plus-1024-phase3-experimental",
        "runtime_root": RUNTIME_ROOT,
        "recommended": RECOMMENDED_PROFILE,
        "resolution": {"width": 1024, "height": 768, "target_hz": 60,
                       "logic_hz": 20, "interpolation_poses": 3, "two_panels": True},
        "planned_flags": PLANNED_FLAGS,
        "profiles": [],
    }
    for name, spec in PROFILES.items():
        data["profiles"].append({
            "name": name,
            "label": spec["label"],
            "launcher": spec["launcher"],
            "description": spec["description"],
            "recommended": spec["recommended"],
            "display": spec["display"],
            "sdl_fallback": spec["sdl_fallback"],
            "collect_logs": spec["collect_logs"],
            "env": dict(spec["env"]),
        })
    return (json.dumps(data, indent=2, sort_keys=True) + "\n").encode()


def expected_files():
    """Exact file closure -> (bytes source or None, mode)."""
    files = {}
    for name, spec in PROFILES.items():
        files[spec["launcher"]] = (launcher_text(name, spec).encode(), 0o755)
    inner = RUNTIME_ROOT
    files[inner + "/game.elf"] = (None, 0o755)
    files[inner + "/recipe.json"] = (None, 0o644)
    files[inner + "/THIRD_PARTY_NOTICES.md"] = ((ROOT / "THIRD_PARTY_NOTICES.md").read_bytes(), 0o644)
    files[inner + "/INSTALL.md"] = ((HERE / "INSTALL_PHASE3.md").read_bytes(), 0o644)
    files[inner + "/README-PHASE3.md"] = ((HERE / "README_PHASE3.md").read_bytes(), 0o644)
    files[inner + "/profiles.json"] = (expected_profiles_json(), 0o644)
    files[inner + "/phase3-launch.sh"] = ((HERE / "phase3-launch.sh").read_bytes(), 0o755)
    files[inner + "/phase3_coexist.py"] = ((HERE / "coexist.py").read_bytes(), 0o755)
    for name in prep_closure():
        files[inner + "/prep/" + name] = ((TOOLS / name).read_bytes(), 0o644)
    return files


def expected_directories():
    return {RUNTIME_ROOT + "/", RUNTIME_ROOT + "/prep/"}


def _mode(entry):
    return (entry.external_attr >> 16) & 0xFFFF


def check_zip_boundary(archive):
    files = expected_files()
    dirs = expected_directories()
    seen_files, seen_dirs = set(), set()
    problems = []
    for entry in archive.infolist():
        raw = entry.orig_filename
        if raw != entry.filename or entry.flag_bits & 1:
            problems.append(f"invalid/encrypted member name: {raw!r}")
            continue
        if "\\" in raw or raw.startswith("/") or "\x00" in raw:
            problems.append(f"unsafe member name: {raw!r}")
            continue
        parts = raw.rstrip("/").split("/")
        if any(part in ("", ".", "..") for part in parts):
            problems.append(f"non-canonical member path: {raw!r}")
            continue
        directory = raw.endswith("/")
        mode = _mode(entry)
        file_type = stat.S_IFMT(mode)
        if FORBIDDEN_NAMES.search(raw) or any(raw.lower().endswith(s) for s in FORBIDDEN_SUFFIXES):
            problems.append(f"forbidden ROM/save/cache/log member: {raw}")
        if directory:
            if raw not in dirs or raw in seen_dirs:
                problems.append(f"unexpected or duplicate directory: {raw}")
            if entry.file_size != 0 or file_type not in (0, stat.S_IFDIR):
                problems.append(f"invalid directory member: {raw}")
            seen_dirs.add(raw)
        else:
            if raw not in files or raw in seen_files:
                problems.append(f"unexpected or duplicate file: {raw}")
                continue
            if file_type != stat.S_IFREG or (mode & 0o777) != files[raw][1]:
                problems.append(f"wrong file type/mode for {raw}: {oct(mode & 0o7777)}")
            expected_mode_has_exec = files[raw][1] == 0o755
            if expected_mode_has_exec and not (mode & 0o111):
                problems.append(f"missing executable bit: {raw}")
            if expected_mode_has_exec is False and (mode & 0o111):
                problems.append(f"unexpected executable bit: {raw}")
            if raw.endswith("/game.elf"):
                limit = MAX_RUNTIME_BYTES
            elif raw.endswith("/recipe.json"):
                limit = MAX_RECIPE_BYTES
            else:
                limit = len(files[raw][0])
            if not 0 < entry.file_size <= limit:
                problems.append(f"invalid payload size: {raw}")
            elif files[raw][0] is not None and entry.file_size != len(files[raw][0]):
                problems.append(f"source size drift: {raw}")
            seen_files.add(raw)
    if seen_files != set(files):
        problems.append("ZIP missing required files: " + ", ".join(sorted(set(files) - seen_files)))
    if seen_dirs != dirs:
        problems.append("ZIP missing required directories: " + ", ".join(sorted(dirs - seen_dirs)))
    if problems:
        raise ValueError("; ".join(problems[:12]))


def audit_elf_recipe(elf_path, recipe_path):
    elf, sections, loads = image(elf_path)
    if elf.bits != 64 or elf.e != "<":
        raise ValueError("game.elf is not little-endian ELF64")
    machine, = struct.unpack_from("<H", elf.data, 18)
    e_type, = struct.unpack_from("<H", elf.data, 16)
    if machine != 183 or e_type != 2:
        raise ValueError("game.elf is not AArch64 ET_EXEC")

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
    if not portable:
        raise ValueError("Phase 3 package requires a ROM-free sealed runtime")

    verify_reservations(elf, sections, loads, page_size)
    if any(s.type != SHT_NOBITS for s in sections.values()):
        raise ValueError("game.elf contains non-NOBITS asset section")
    spans = read_spans(elf)
    locations(elf, sections, loads, spans, page_size, zero=True)

    recipe = json.loads(recipe_path.read_text())
    if recipe.get("format") != 2 or recipe.get("unresolved"):
        raise ValueError("recipe.json is not a complete v2 ROM-free recipe")
    elf_sha = hashlib.sha256(elf_path.read_bytes()).hexdigest()
    if recipe.get("runtime_sha256") != elf_sha:
        raise ValueError("recipe.json runtime_sha256 does not match game.elf")
    audit_sealed(elf, sections, loads, recipe, page_size)
    locs = locations(elf, sections, loads, read_spans(elf), page_size, zero=True)
    expected_ranges = [(s.name, s.addr, s.size) for s in sections.values()] + [row[:3] for row in locs]
    actual_ranges = [(r["name"], r["address"], r["size"])
                     for r in sorted(recipe["ranges"], key=lambda r: r["address"])]
    if actual_ranges != sorted(expected_ranges, key=lambda row: row[1]):
        raise ValueError("recipe.json ranges do not match sealed ELF reservations + overlay spans")

    c_env = {**os.environ, "LC_ALL": "C"}
    proc = subprocess.run(["readelf", "-dW", str(elf_path)],
                          capture_output=True, text=True, check=True, env=c_env)
    needed = set(re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", proc.stdout))
    extra = needed - ALLOWED_NEEDED
    if extra:
        raise ValueError(f"unexpected dynamic dependencies in game.elf: {sorted(extra)}")
    if any(tag in proc.stdout for tag in ("(RPATH)", "(RUNPATH)")):
        raise ValueError("game.elf contains RPATH/RUNPATH")
    if "(SONAME)" in proc.stdout:
        raise ValueError("game.elf unexpectedly defines SONAME")
    ph = subprocess.run(["readelf", "-lW", str(elf_path)],
                        capture_output=True, text=True, check=True, env=c_env)
    m = re.search(r"Requesting program interpreter:\s*([^\]]+)\]", ph.stdout)
    interp = m.group(1).strip() if m else None
    if interp != "/lib/ld-linux-aarch64.so.1":
        raise ValueError(f"unexpected ELF interpreter: {interp!r}")
    hdr = subprocess.run(["readelf", "-hW", str(elf_path)],
                         capture_output=True, text=True, check=True, env=c_env)
    fm = re.search(r"Flags:\s*0x([0-9a-fA-F]+)", hdr.stdout)
    e_flags = int(fm.group(1), 16) if fm else None
    if e_flags != 0:
        raise ValueError(f"unexpected AArch64 e_flags: {e_flags}")
    ver = subprocess.run(["readelf", "-VW", str(elf_path)],
                         capture_output=True, text=True, check=True, env=c_env)
    glibc_vers = sorted(set(re.findall(r"\bGLIBC_(\d+)\.(\d+)\b", ver.stdout)),
                        key=lambda x: (int(x[0]), int(x[1])))
    glibc_max = ("%s.%s" % glibc_vers[-1]) if glibc_vers else None
    if glibc_vers and tuple(int(x) for x in glibc_vers[-1]) > (2, 34):
        raise ValueError(f"ELF requires GLIBC_{glibc_max}, above baseline-compatible 2.34")
    return {
        "elf_sha256": elf_sha,
        "recipe_sha256": hashlib.sha256(recipe_path.read_bytes()).hexdigest(),
        "needed": sorted(needed),
        "interpreter": interp,
        "e_flags": e_flags,
        "glibc_max": glibc_max,
        "rpath": False,
        "page_size": page_size,
        "romfree": portable,
        "asset_sections": len(sections),
        "overlay_spans": len(spans),
        "recipe_format": recipe["format"],
        "recipe_ranges": len(actual_ranges),
        "reference_contract_sha256": recipe.get("reference_contract_sha256"),
        "machine": "aarch64",
        "elf_type": "ET_EXEC",
    }


def verify_zip(path):
    path = Path(path)
    if not path.is_file():
        raise ValueError("target must be a .zip file")
    if path.suffix != ".zip":
        raise ValueError("target must have .zip suffix")
    with zipfile.ZipFile(path) as zf:
        bad = zf.testzip()
        if bad is not None:
            raise ValueError(f"corrupt ZIP member: {bad}")
        check_zip_boundary(zf)
        files = expected_files()
        with tempfile.TemporaryDirectory(prefix="rgds p3 verify ") as td:
            dest = Path(td)
            zf.extractall(dest)
            # zipfile does not restore permissions; verify contents and pack metadata.
            for entry in zf.infolist():
                if entry.is_dir():
                    continue
                target = dest / entry.filename
                if target.is_symlink() or not target.is_file():
                    raise ValueError(f"extracted member is not a regular file: {entry.filename}")
                if target.resolve().is_relative_to(dest.resolve()) is False:
                    raise ValueError(f"path escape while extracting: {entry.filename}")
                payload = target.read_bytes()
                if entry.filename in files and files[entry.filename][0] is not None:
                    if payload != files[entry.filename][0]:
                        raise ValueError(f"reviewed source differs from package: {entry.filename}")
                    if len(payload) != entry.file_size:
                        raise ValueError(f"extracted size mismatch: {entry.filename}")
            # Cache hashes before chmod for shell syntax check only (metadata already checked).
            launchers = [dest / spec["launcher"] for spec in PROFILES.values()]
            core = dest / RUNTIME_ROOT / "phase3-launch.sh"
            for script in launchers + [core]:
                subprocess.run(["bash", "-n", str(script)], check=True,
                               capture_output=True, text=True)
            for py in [dest / RUNTIME_ROOT / "phase3_coexist.py"] + [
                    dest / RUNTIME_ROOT / "prep" / name for name in prep_closure()]:
                compile(py.read_text(), str(py), "exec")

            # Parse launcher exports and confirm exact mapping from profile table.
            for name, spec in PROFILES.items():
                text = (dest / spec["launcher"]).read_text()
                exported = dict(re.findall(r"^export ([A-Z0-9_]+)=([^\n]+)$", text, re.M))
                expected_env = dict(spec["env"])
                if exported != expected_env:
                    raise ValueError(f"launcher env drift: {spec['launcher']}")
                if f"oot-rgds-plus-1024-phase3/phase3-launch.sh" not in text:
                    raise ValueError(f"launcher does not call Phase 3 core: {spec['launcher']}")

            inner = dest / RUNTIME_ROOT
            for required in ("game.elf", "recipe.json", "THIRD_PARTY_NOTICES.md",
                             "INSTALL.md", "README-PHASE3.md", "profiles.json",
                             "phase3-launch.sh", "phase3_coexist.py"):
                p = inner / required
                if not p.is_file() or p.stat().st_size == 0:
                    raise ValueError(f"missing or empty package file: {required}")
            if "Phase 3" not in (inner / "INSTALL.md").read_text():
                raise ValueError("INSTALL.md is not the Phase 3 guide")

            elf_audit = audit_elf_recipe(inner / "game.elf", inner / "recipe.json")
            profile_info = json.loads((inner / "profiles.json").read_text())
            if profile_info.get("recommended") != RECOMMENDED_PROFILE:
                raise ValueError("profiles.json recommended profile drift")
            if len(profile_info.get("profiles", [])) != len(PROFILES):
                raise ValueError("profiles.json profile count drift")
            for p in profile_info["profiles"]:
                env = p["env"]
                if env.get("RGDS_P3_NATIVE_DEFAULT") != "1":
                    raise ValueError("profile missing NATIVE 1024 default flag")
                if env.get("RGDS_P3_PROFILE") != p["name"]:
                    raise ValueError("profile env/profile name mismatch")
                if "RGDS_P3_PROFILE" not in env:
                    raise ValueError("profile missing RGDS_P3_PROFILE")

    zip_sha = hashlib.sha256(path.read_bytes()).hexdigest()
    report = {
        "schema": 1,
        "status": "phase3_archive_verified",
        "zip": path.name,
        "zip_sha256": zip_sha,
        "files": len(expected_files()),
        "directories": len(expected_directories()),
        "launchers": [spec["launcher"] for spec in PROFILES.values()],
        "recommended_profile": RECOMMENDED_PROFILE,
        "profiles": list(PROFILES),
        "planned_flags": sorted(PLANNED_FLAGS),
        "runtime": elf_audit,
        "physical_test": False,
        "public_release_approved": False,
    }
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive", type=Path)
    p.add_argument("--json", action="store_true", help="print compact JSON report")
    p.add_argument("--report", type=Path, help="write JSON report to this new path")
    a = p.parse_args()
    try:
        report = verify_zip(a.archive)
    except (OSError, ValueError, KeyError, TypeError, struct.error,
            subprocess.CalledProcessError, zipfile.BadZipFile) as exc:
        p.exit(1, f"Phase 3 ZIP verification failed: {exc}\n")
    text = json.dumps(report, indent=2, sort_keys=True)
    if a.report:
        if a.report.exists():
            p.exit(1, f"report already exists: {a.report}\n")
        a.report.write_text(text + "\n")
    print(json.dumps(report, separators=(",", ":"), sort_keys=True) if a.json else text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
