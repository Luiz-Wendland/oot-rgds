#!/usr/bin/env python3
"""Static ELF/rootfs/ZIP compatibility audit for the BananaOS Phase 3 work.

This tool is intentionally read-only and uses only the Python standard library.
It inspects an ELF, a staged Ports package directory, a package ZIP, a rootfs
directory, or a source tarball, and optionally compares it with a local SDK
(toolchain sysroot + rootfs subset). It never executes target code or writes
outside the requested JSON/Markdown reports.

Checks include:
  * ELF64 little-endian AArch64 ET_EXEC/ET_DYN, dynamic interpreter and NEEDED
    closure (only libSDL2-2.0.so.0, libm.so.6, libc.so.6, ld-linux-aarch64.so.1),
    no RPATH/RUNPATH, no Vulkan, no TEXTREL;
  * GLIBC version requirements vs rootfs libc (or toolchain sysroot fallback),
    imported symbols vs exported SDL/libc/libm/loader symbols, Cortex-A55
    compatible base AArch64 ABI, absence of host paths;
  * sealed ROM-free recipe/trust/manifest/layout closure (1006 reservations,
    173 overlay spans, 1179 ranges, runtime_sha256, NOBITS assets, loader table);
  * package closure, reviewed source bytes, permissions, spaces in member
    names, no ROM/saves/cache/credentials/art in a review ZIP;
  * optional SDK inventory: compiler/glibc headers and rootfs library subset.

`readelf`, `file`, `nm` and `objdump` are used when available and cross-checked
against the built-in parser; the parser remains the fallback if they are absent.
"""

from __future__ import annotations

import argparse
import ast
import gzip
import hashlib
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

ALLOWED_NEEDED = {
    "libSDL2-2.0.so.0",
    "libm.so.6",
    "libc.so.6",
    "ld-linux-aarch64.so.1",
}
INTERP = "/lib/ld-linux-aarch64.so.1"
LAUNCHER = "Ocarina of Time.sh"
ROOT_DIR = "oot-rgds-plus"
LOW, HIGH = 0x20000000, 0x40000000
PF_X, PF_W, PF_R = 1, 2, 4
PT_LOAD, PT_GNU_RELRO = 1, 0x6474E552
SHT_PROGBITS, SHT_SYMTAB, SHT_NOBITS, SHT_DYNSYM = 1, 2, 8, 11
SHT_GNU_VERDEF, SHT_GNU_VERNEED = 0x6FFFFFFD, 0x6FFFFFFE
SHF_WRITE, SHF_ALLOC, SHF_EXEC = 1, 2, 4
BOOT_TRUST = struct.Struct("<I32s32s")
ROMFREE_FLAG = 0x80000000
PAGE_SIZES = (4096, 16384, 65536)
OVERLAY_TABLE_LIMIT = 256
OVERLAY_COUNT = struct.Struct("<Q")
OVERLAY_AUDIT_DIGEST = struct.Struct("<32s")
OVERLAY_RECIPE_DIGEST = struct.Struct("<32s")
OVERLAY_SPAN = struct.Struct("<QQ")
OVERLAY_MAX_SPANS = OVERLAY_TABLE_LIMIT - (
    OVERLAY_AUDIT_DIGEST.size + OVERLAY_RECIPE_DIGEST.size
) // OVERLAY_SPAN.size
OVERLAY_TABLE_SIZE = OVERLAY_COUNT.size + OVERLAY_TABLE_LIMIT * OVERLAY_SPAN.size
BASELINE_SHA256 = "4c5c8bc6de2ac053482e0d11025ac3fd1704a47b84e53a5186880ad9d02d623d"
AUTH_HEADER = struct.Struct("<8sI32s")
AUTH_RANGE = struct.Struct("<QQ32sQ")
AUTH_FIX = struct.Struct("<QQQQ")
AUTH_MAGIC = b"RGDSRP2\0"
MAX_MANIFEST = 16 * 1024 * 1024
MAX_RANGE = 16 * 1024 * 1024
RANGE_KEYS = {
    "reference_address", "size", "rom_ops", "gfx", "scene", "vrom",
    "sha256", "name", "address", "identity", "rebase",
}
# Paths that must not leak from the developer machine into a distributed ELF.
HOST_PATH_RE = re.compile(
    rb"(?:/home/[A-Za-z0-9._/+@-]+|/root/[A-Za-z0-9._/+@-]+|"
    rb"/Users/[A-Za-z0-9._/+@-]+|/tmp/[A-Za-z0-9._/+@-]+|"
    rb"/mnt/[A-Za-z0-9._/+@-]+|/opt/[A-Za-z0-9._/+@-]+|"
    rb"/workspace/[A-Za-z0-9._/+@-]+|[A-Za-z]:\\\\[A-Za-z0-9._\\\\-]+)"
)
SUSPICIOUS_SUFFIXES = {
    ".z64", ".n64", ".v64", ".rom", ".sav", ".sram", ".state", ".eep",
    ".fla", ".mpk", ".log", ".zip", ".tar", ".gz", ".7z", ".rar", ".iso",
    ".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".svg", ".pem", ".key",
    ".db", ".sqlite",
}
SUSPICIOUS_NAMES = (
    "baserom.z64", "external-data.bin", ".env", "id_rsa", "id_ed25519",
    "known_hosts", "cache", "saves", "logs", "credentials", "cookies",
)
SECRET_PATTERNS = (
    re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----"),
    re.compile(rb"github_pat_[A-Za-z0-9_]{20,}"),
    re.compile(rb"gh[pousr]_[A-Za-z0-9]{20,}"),
    re.compile(rb"AKIA[0-9A-Z]{16}"),
    re.compile(rb"sk-[A-Za-z0-9]{20,}"),
    re.compile(rb"Bearer [A-Za-z0-9._-]{20,}"),
)
ROM_MAGICS = (b"\x80\x37\x12\x40", b"\x37\x80\x40\x12", b"\x40\x12\x37\x80")
FORBIDDEN_NEEDED_HINTS = ("vulkan", "libGL.so", "libEGL.so", "libGLESv2.so",
                          "libgbm.so", "libdrm.so", "libasound.so", "libudev.so")


# ---------------------------------------------------------------------------
# Result helpers
# ---------------------------------------------------------------------------

class AuditResult:
    def __init__(self, kind: str, path: Path, role: str | None = None):
        self.data = {
            "kind": kind,
            "path": str(path),
            "role": role,
            "status": "pass",
            "errors": [],
            "warnings": [],
            "checks": [],
        }

    def check(self, name: str, ok: bool, detail: str = "", *, warn: bool = False):
        status = "pass" if ok else ("warn" if warn else "fail")
        self.data["checks"].append({"name": name, "status": status, "detail": detail})
        if not ok:
            bucket = self.data["warnings"] if warn else self.data["errors"]
            if detail:
                bucket.append(detail)
            else:
                bucket.append(name)
        return ok

    def note(self, message: str, *, warning: bool = True):
        bucket = self.data["warnings"] if warning else self.data["checks"]
        if warning:
            bucket.append(message)
        else:
            bucket.append({"name": "note", "status": "info", "detail": message})

    def finalize(self):
        if self.data["errors"]:
            self.data["status"] = "fail"
        elif self.data["warnings"]:
            self.data["status"] = "warn"
        else:
            self.data["status"] = "pass"
        return self.data


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def round_up(n: int, align: int) -> int:
    return (n + align - 1) & -align


def overlap(a: int, b: int, c: int, d: int) -> bool:
    return a < d and c < b and a < b and c < d


def version_tuple(text: str):
    return tuple(int(x) for x in re.findall(r"\d+", text))


# ---------------------------------------------------------------------------
# Minimal ELF64 little-endian parser (fallback and primary structured view)
# ---------------------------------------------------------------------------

class ElfFormatError(ValueError):
    pass


class ElfFile:
    def __init__(self, data: bytes, name: str = "<memory>"):
        self.data = data
        self.name = name
        if len(data) < 64 or data[:4] != b"\x7fELF":
            raise ElfFormatError("not an ELF file")
        if data[4] != 2:
            raise ElfFormatError("not ELF64")
        if data[5] != 1:
            raise ElfFormatError("not little-endian ELF")
        (
            self.type, self.machine, self.version, self.entry, self.phoff,
            self.shoff, self.flags, self.ehsize, self.phentsize, self.phnum,
            self.shentsize, self.shnum, self.shstrndx,
        ) = struct.unpack_from("<HHIQQQIHHHHHH", data, 16)
        self.sections = []
        self.phdrs = []
        self._parse_phdrs()
        self._parse_sections()
        self._by_name = {s["name"]: s for s in self.sections if s["name"]}

    def _parse_phdrs(self):
        if not self.phoff or not self.phnum or self.phentsize != 56:
            return
        if self.phoff + self.phnum * self.phentsize > len(self.data):
            raise ElfFormatError("program header table outside file")
        for i in range(self.phnum):
            kind, pflags, off, vaddr, paddr, filesz, memsz, align = struct.unpack_from(
                "<IIQQQQQQ", self.data, self.phoff + i * self.phentsize
            )
            self.phdrs.append({
                "type": kind, "flags": pflags, "off": off, "vaddr": vaddr,
                "addr": vaddr, "paddr": paddr, "filesz": filesz, "memsz": memsz,
                "align": align,
            })

    def _parse_sections(self):
        if not self.shoff or self.shentsize == 0:
            return
        if self.shentsize != 64:
            raise ElfFormatError("unsupported section header size")
        count = self.shnum
        if count == 0:
            if self.shoff + 64 > len(self.data):
                return
            _, _, _, _, _, sh_size, _, _, _, _ = struct.unpack_from(
                "<IIQQQQIIQQ", self.data, self.shoff
            )
            count = sh_size
        if self.shoff + count * self.shentsize > len(self.data):
            raise ElfFormatError("section header table outside file")
        raw = []
        for i in range(count):
            (name_off, stype, flags, addr, off, size, link, info, align,
             entsize) = struct.unpack_from(
                "<IIQQQQIIQQ", self.data, self.shoff + i * self.shentsize
            )
            raw.append({
                "index": i, "name_off": name_off, "type": stype, "flags": flags,
                "addr": addr, "off": off, "size": size, "link": link,
                "info": info, "align": align, "entsize": entsize, "name": "",
            })
        names = b""
        if 0 <= self.shstrndx < len(raw):
            ns = raw[self.shstrndx]
            if ns["type"] != SHT_NOBITS and ns["off"] + ns["size"] <= len(self.data):
                names = self.data[ns["off"]:ns["off"] + ns["size"]]
        for s in raw:
            if names and s["name_off"] < len(names):
                s["name"] = _cstr(names, s["name_off"])
            self.sections.append(s)

    def section(self, name: str):
        return self._by_name.get(name)

    def section_data(self, sec) -> bytes:
        if sec is None or sec["type"] == SHT_NOBITS:
            return b""
        start = sec["off"]
        end = start + sec["size"]
        if start > len(self.data) or end > len(self.data):
            raise ElfFormatError(f"section {sec['name']!r} outside file")
        return self.data[start:end]

    def load_segments(self):
        return [
            p for p in self.phdrs if p["type"] in (PT_LOAD, PT_GNU_RELRO)
        ]

    def _dynstr(self, dyn_sec=None):
        sec = self.section(".dynstr")
        if sec is not None:
            return self.section_data(sec)
        if dyn_sec and 0 <= dyn_sec["link"] < len(self.sections):
            return self.section_data(self.sections[dyn_sec["link"]])
        return b""

    def dynamic(self):
        dyn_sec = next((s for s in self.sections if s["type"] == 6), None)
        if dyn_sec is None:
            for p in self.phdrs:
                if p["type"] == 2:
                    break
            return {
                "needed": [], "soname": None, "rpath": None, "runpath": None,
                "flags": 0, "flags_1": 0, "textrel": False, "bind_now": False,
                "has_dynamic": False,
            }
        data = self.section_data(dyn_sec)
        strtab = self._dynstr(dyn_sec)
        entries = []
        for i in range(0, len(data) - 15, 16):
            tag, val = struct.unpack_from("<QQ", data, i)
            if tag == 0:
                break
            entries.append((tag, val))
        needed = []
        out = {
            "needed": needed, "soname": None, "rpath": None, "runpath": None,
            "flags": 0, "flags_1": 0, "textrel": False, "bind_now": False,
            "has_dynamic": True,
        }
        for tag, val in entries:
            if tag == 1:
                needed.append(_cstr(strtab, val))
            elif tag == 14:
                out["soname"] = _cstr(strtab, val)
            elif tag == 15:
                out["rpath"] = _cstr(strtab, val)
            elif tag == 29:
                out["runpath"] = _cstr(strtab, val)
            elif tag == 30:
                out["flags"] = val
            elif tag == 22:
                out["textrel"] = True
            elif tag == 0x6FFFFFFB:
                out["flags_1"] = val
        out["bind_now"] = bool((out["flags"] & 0x8) or (out["flags_1"] & 0x1))
        return out

    def verneed(self):
        sec = next((s for s in self.sections if s["type"] == SHT_GNU_VERNEED), None)
        strtab = self.section_data(self.section(".dynstr"))
        if sec is None or not strtab:
            return {}
        data = self.section_data(sec)
        result = {}
        off = 0
        while off + 16 <= len(data):
            vn_version, vn_cnt, vn_file, vn_aux, vn_next = struct.unpack_from("<HHIII", data, off)
            fname = _cstr(strtab, vn_file) if vn_file < len(strtab) else "?"
            aux = off + vn_aux
            for _ in range(vn_cnt):
                if aux + 16 > len(data):
                    break
                _, _, _, vna_name, vna_next = struct.unpack_from("<IHHII", data, aux)
                vname = _cstr(strtab, vna_name) if vna_name < len(strtab) else "?"
                result.setdefault(vname, set()).add(fname)
                if not vna_next:
                    break
                aux += vna_next
            if not vn_next:
                break
            off += vn_next
        return {k: sorted(v) for k, v in sorted(result.items())}

    def verdef(self):
        sec = next((s for s in self.sections if s["type"] == SHT_GNU_VERDEF), None)
        strtab = self.section_data(self.section(".dynstr"))
        if sec is None or not strtab:
            return []
        data = self.section_data(sec)
        out = []
        off = 0
        while off + 20 <= len(data):
            vd_version, vd_flags, vd_ndx, vd_cnt, vd_hash, vd_aux, vd_next = struct.unpack_from(
                "<HHHHIII", data, off
            )
            aux = off + vd_aux
            if aux + 8 <= len(data):
                vda_name, _ = struct.unpack_from("<II", data, aux)
                if vda_name < len(strtab):
                    out.append(_cstr(strtab, vda_name))
            if not vd_next:
                break
            off += vd_next
        return out

    def symbols(self, sec_type=SHT_DYNSYM):
        sec = next((s for s in self.sections if s["type"] == sec_type), None)
        if sec is None or sec["entsize"] != 24:
            return []
        data = self.section_data(sec)
        strtab = self.section_data(self.sections[sec["link"]]) if 0 <= sec["link"] < len(self.sections) else b""
        out = []
        for off in range(0, len(data) - 23, 24):
            st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
                "<IBBHQQ", data, off
            )
            name = _cstr(strtab, st_name) if st_name < len(strtab) else ""
            out.append({
                "name": name, "info": st_info, "other": st_other,
                "shndx": st_shndx, "value": st_value, "size": st_size,
                "bind": st_info >> 4, "kind": st_info & 0xF,
            })
        return out

    def comment(self):
        sec = self.section(".comment")
        if sec is None:
            return []
        raw = self.section_data(sec)
        return [p.decode("utf-8", "replace").strip() for p in raw.split(b"\0") if p.strip()]

    def interp(self):
        sec = self.section(".interp")
        if sec is not None:
            return _cstr(self.section_data(sec), 0)
        for p in self.phdrs:
            if p["type"] == 3 and p["off"] + p["filesz"] <= len(self.data):
                return _cstr(self.data[p["off"]:p["off"] + p["filesz"]], 0)
        return None

    def host_paths(self):
        intervals = []
        for s in self.sections:
            if s["type"] != SHT_NOBITS and s["size"] and s["off"] + s["size"] <= len(self.data):
                intervals.append((s["off"], s["off"] + s["size"], s))
        intervals.sort(key=lambda row: row[0])
        counts = {}
        samples = []
        total = 0
        for m in HOST_PATH_RE.finditer(self.data):
            total += 1
            pos = m.start()
            owner = None
            for start, end, sec in intervals:
                if start <= pos < end:
                    owner = sec
                    break
            if owner is None:
                label = "unmapped"
                alloc = False
            else:
                label = owner["name"] or f"section#{owner['index']}"
                alloc = bool(owner["flags"] & SHF_ALLOC)
            key = (label, alloc)
            counts[key] = counts.get(key, 0) + 1
            if len(samples) < 12:
                samples.append({
                    "section": label, "alloc": alloc,
                    "offset": pos, "text": m.group(0).decode("utf-8", "replace"),
                })
        by_section = {
            label: {"alloc": alloc, "count": n}
            for (label, alloc), n in sorted(counts.items())
        }
        return {
            "total": total,
            "unique_samples": samples,
            "by_section": by_section,
            "allocated_total": sum(v["count"] for v in by_section.values() if v["alloc"]),
            "debug_total": sum(v["count"] for v in by_section.values() if not v["alloc"]),
        }

    def debug_sections(self):
        return [s["name"] for s in self.sections if s["name"].startswith((".debug_", ".zdebug_"))]


def _cstr(data: bytes, off: int) -> str:
    if off < 0 or off >= len(data):
        return ""
    end = data.find(b"\0", off)
    if end < 0:
        end = len(data)
    return data[off:end].decode("utf-8", "replace")


# ---------------------------------------------------------------------------
# Optional external tool cross-checks
# ---------------------------------------------------------------------------

def _run(cmd, timeout=25):
    env = dict(os.environ)
    env["LC_ALL"] = "C"
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, env=env)
        return proc.returncode, proc.stdout, proc.stderr
    except (OSError, subprocess.TimeoutExpired) as exc:
        return 127, "", str(exc)


def _tool_version(tool: str):
    if not tool:
        return None
    rc, out, err = _run([tool, "--version"])
    line = (out or err).splitlines()[0] if (out or err) else ""
    return {"path": tool, "version": line, "rc": rc}


def run_external_tools(elf_path: Path | None, sdk_objdump: str | None = None):
    info = {"readelf": None, "file": None, "nm": None, "objdump": None}
    if elf_path is None or not elf_path.is_file():
        return info
    readelf = shutil.which("readelf")
    if readelf:
        ver = _tool_version(readelf)
        rc_h, out_h, _ = _run([readelf, "-hW", str(elf_path)])
        rc_d, out_d, _ = _run([readelf, "-dW", str(elf_path)])
        rc_l, out_l, _ = _run([readelf, "-lW", str(elf_path)])
        rc_v, out_v, _ = _run([readelf, "-V", str(elf_path)])
        needed = re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", out_d)
        interp_m = re.search(r"Requesting program interpreter: ([^\]]+)\]", out_l)
        interp = interp_m.group(1) if interp_m else None
        type_m = re.search(r"Type:\s+(\S+)", out_h)
        machine_m = re.search(r"Machine:\s+(\S+)", out_h)
        versions = sorted(set(re.findall(r"GLIBC_[0-9.]+", out_v)))
        info["readelf"] = {
            **ver,
            "rc": {k: v for k, v in (("header", rc_h), ("dynamic", rc_d), ("segments", rc_l), ("versions", rc_v))},
            "type": type_m.group(1) if type_m else None,
            "machine": machine_m.group(1) if machine_m else None,
            "needed": needed,
            "interp": interp,
            "glibc_versions": [v for v in versions if v != "GLIBC"],
        }
    file_tool = shutil.which("file")
    if file_tool:
        ver = _tool_version(file_tool)
        rc, out, _ = _run([file_tool, "-b", str(elf_path)])
        info["file"] = {**ver, "rc": rc, "output": out.strip()}
    nm = shutil.which("nm")
    if nm:
        ver = _tool_version(nm)
        rc, out, _ = _run([nm, "-D", "--defined-only", str(elf_path)])
        info["nm"] = {**ver, "rc": rc, "defined_dynamic_lines": len([l for l in out.splitlines() if l.strip()])}
    objdump = sdk_objdump if sdk_objdump and Path(sdk_objdump).is_file() else shutil.which("objdump")
    if objdump:
        ver = _tool_version(objdump)
        rc, out, _ = _run([objdump, "-f", str(elf_path)])
        info["objdump"] = {
            **ver, "rc": rc, "output": out.strip(),
            "aarch64_recognized": "elf64-littleaarch64" in out and "aarch64" in out,
        }
    return info


# ---------------------------------------------------------------------------
# SDK / rootfs inventory
# ---------------------------------------------------------------------------

def _libc_version_info(path: Path):
    data = path.read_bytes()
    try:
        elf = ElfFile(data, str(path))
        versions = elf.verdef()
    except ElfFormatError:
        versions = []
    glibc_versions = [v for v in versions if v.startswith("GLIBC_")]
    max_v = max(glibc_versions, key=version_tuple) if glibc_versions else None
    m = re.search(rb"GNU C Library[^\n\0]*version ([0-9]+(?:\.[0-9]+)*)", data)
    release = m.group(1).decode() if m else None
    return {
        "path": str(path),
        "release_string": release,
        "defined_glibc_max": max_v,
        "defined_glibc_count": len(glibc_versions),
    }


def _light_elf(data: bytes):
    try:
        elf = ElfFile(data)
    except ElfFormatError as exc:
        return {"elf_ok": False, "error": str(exc)}
    dyn = elf.dynamic()
    syms = elf.symbols()
    exports = sorted({
        s["name"] for s in syms
        if s["shndx"] != 0 and s["bind"] in (1, 2) and s["name"]
        and not s["name"].startswith("$")
    })
    imports = sorted({
        s["name"] for s in syms
        if s["shndx"] == 0 and s["bind"] in (1, 2) and s["name"]
    })
    return {
        "elf_ok": True,
        "sha256": sha256_hex(data),
        "bytes": len(data),
        "class": "ELF64" if data[4] == 2 else f"class{data[4]}",
        "endian": "little" if data[5] == 1 else f"data{data[5]}",
        "type": {2: "EXEC", 3: "DYN", 1: "REL"}.get(elf.type, f"type{elf.type}"),
        "machine": "AArch64" if elf.machine == 183 else f"machine{elf.machine}",
        "aarch64": elf.machine == 183 and data[4] == 2 and data[5] == 1,
        "soname": dyn["soname"],
        "needed": dyn["needed"],
        "rpath": dyn["rpath"],
        "runpath": dyn["runpath"],
        "exports_count": len(exports),
        "imports_count": len(imports),
        "_exports": exports,
        "_imports": imports,
    }


def _find_gcc(toolchain: Path):
    bindir = toolchain / "bin"
    if not bindir.is_dir():
        return None
    candidates = sorted(p for p in bindir.glob("*gcc") if p.is_file() and not p.name.endswith(".br_real"))
    for name in ("aarch64-buildroot-linux-gnu-gcc", "aarch64-linux-gcc"):
        candidate = bindir / name
        if candidate.is_file():
            return candidate
    return candidates[0] if candidates else None


def _find_sysroot_lib(toolchain: Path, rel: str):
    for pattern in (
        toolchain / "*" / "sysroot" / rel,
        toolchain / "sysroot" / rel,
        toolchain / "*" / rel,
    ):
        for p in sorted(toolchain.glob(str(pattern.relative_to(toolchain)) if pattern.is_relative_to(toolchain) else str(pattern))):
            if p.is_file():
                return p
    return None


def audit_sdk(sdk: Path, target_glibc_needs=None, target_sdl_imports=None):
    sdk = sdk.resolve()
    info = {"path": str(sdk), "exists": sdk.is_dir()}
    out = info
    if not sdk.is_dir():
        return out
    info["contents"] = sorted(p.name for p in sdk.iterdir())
    toolchain = sdk / "toolchain"
    gcc = _find_gcc(toolchain) if toolchain.is_dir() else None
    tc = {"present": toolchain.is_dir()}
    if gcc:
        rc, outv, _ = _run([str(gcc), "--version"])
        tc["gcc_path"] = str(gcc)
        tc["gcc_version"] = outv.splitlines()[0] if outv else ""
        rc2, out2, _ = _run([str(gcc), "-dumpmachine"])
        tc["target"] = out2.strip()
    readme = toolchain / "README.txt"
    if readme.is_file():
        tc["readme"] = readme.read_text(errors="replace")[:1500]
    summary = toolchain / "summary.csv"
    if summary.is_file():
        tc["summary_packages"] = {}
        for line in summary.read_text(errors="replace").splitlines():
            m = re.match(r'"([^"]+)","([^"]+)","([^"]*)"', line)
            if m:
                tc["summary_packages"][m.group(1)] = {"version": m.group(2), "license": m.group(3)}
    sysroot_candidates = []
    if toolchain.is_dir():
        for p in toolchain.rglob("libc.so.6"):
            if p.is_file() and p not in sysroot_candidates:
                sysroot_candidates.append(p)
    tc["sysroot_libc_candidates"] = [str(p) for p in sysroot_candidates[:5]]
    info["toolchain"] = tc
    glibc = {}
    rootfs = sdk / "rootfs"
    rootfs_info = {"path": str(rootfs), "present": rootfs.is_dir(), "libraries": []}
    rootfs_lib_exports = {}
    rootfs_soname = {}
    rootfs_versions = {}
    if rootfs.is_dir():
        meta = {}
        for name in ("version", "board", "stage"):
            p = rootfs / "etc" / "banana" / name
            meta[name] = p.read_text().strip() if p.is_file() else None
        rootfs_info["metadata"] = meta
        libdirs = [rootfs / "usr" / "lib", rootfs / "lib", rootfs / "usr" / "lib64", rootfs / "lib64"]
        files = []
        for d in libdirs:
            if d.is_dir():
                files.extend(sorted(p for p in d.iterdir() if ".so" in p.name))
        seen = set()
        for p in files:
            if p.name in seen:
                continue
            seen.add(p.name)
            if p.is_symlink():
                try:
                    resolved = p.resolve()
                except OSError:
                    resolved = p
            else:
                resolved = p
            if not resolved.is_file():
                rootfs_info["libraries"].append({"name": p.name, "broken_symlink": True, "target": os.readlink(p) if p.is_symlink() else None})
                continue
            data = resolved.read_bytes()
            summary_elf = _light_elf(data)
            lib = {
                "name": p.name, "file": str(resolved.relative_to(rootfs)) if resolved.is_relative_to(rootfs) else str(resolved),
                "is_symlink": p.is_symlink(), "sha256": sha256_hex(data), "bytes": len(data),
                "aarch64": summary_elf.get("aarch64", False),
                "type": summary_elf.get("type"), "machine": summary_elf.get("machine"),
                "soname": summary_elf.get("soname"), "needed": summary_elf.get("needed", []),
                "exports_count": summary_elf.get("exports_count", 0),
                "rpath": summary_elf.get("rpath"), "runpath": summary_elf.get("runpath"),
            }
            if "libSDL2-2.0.so" in resolved.name or resolved.name.startswith("libSDL2-2.0.so.0"):
                m = re.search(rb"SDL-release-([0-9][^\s\0]*)", data)
                if m:
                    lib["sdl_release"] = m.group(1).decode("utf-8", "replace")
                lib["banana_strings"] = sorted({
                    s.decode() for s in re.findall(rb"SDL_BANANA_[A-Z_]+", data)
                })
            if resolved.name.startswith("libEGL.so") or resolved.name.startswith("libGLESv2.so"):
                m = re.search(rb"libgallium-([0-9][0-9.]*)\.so", data)
                if m:
                    lib["mesa_implied"] = m.group(1).decode()
            if resolved.name.startswith("libdrm.so"):
                m = re.search(rb"2\.4\.\d+", resolved.name.encode())
                if m:
                    lib["libdrm_soname_file"] = resolved.name
            rootfs_info["libraries"].append(lib)
            if summary_elf.get("elf_ok"):
                names = [n for n in (p.name, resolved.name, summary_elf.get("soname")) if n]
                for n in names:
                    rootfs_soname.setdefault(n, lib)
                    rootfs_lib_exports.setdefault(n, set(summary_elf.get("_exports", [])))
                if resolved.name.startswith("libSDL2-2.0.so"):
                    rootfs_versions["sdl"] = lib.get("sdl_release")
        # Resolve the rootfs subset's NEEDED closure using rootfs + sysroot fallback.
        sysroot_names = {}
        sysroot_libdirs = []
        if toolchain.is_dir():
            for pat in ("*/sysroot/lib", "*/sysroot/usr/lib", "sysroot/lib", "sysroot/usr/lib"):
                for d in toolchain.glob(pat):
                    if d.is_dir() and d not in sysroot_libdirs:
                        sysroot_libdirs.append(d)
        for d in sysroot_libdirs:
            for p in sorted(d.glob("*.so*")):
                if p.is_file() or p.is_symlink():
                    sysroot_names.setdefault(p.name, p)
        rootfs_info["sysroot_libdirs"] = [str(p) for p in sysroot_libdirs]
        missing_in_rootfs = []
        resolvable = {"rootfs": set(), "sysroot": set(), "missing": set()}
        for lib in rootfs_info["libraries"]:
            for need in lib.get("needed", []):
                if need in rootfs_soname:
                    resolvable["rootfs"].add(need)
                elif need in sysroot_names:
                    resolvable["sysroot"].add(need)
                else:
                    resolvable["missing"].add(need)
                    missing_in_rootfs.append({"library": lib["name"], "needed": need})
        rootfs_info["needed_resolution"] = {
            "resolved_in_rootfs": sorted(resolvable["rootfs"]),
            "resolved_via_sysroot": sorted(resolvable["sysroot"]),
            "missing": sorted(resolvable["missing"]),
            "missing_edges": missing_in_rootfs[:40],
        }
        expected_sonames = [
            "libc.so.6", "libm.so.6", "ld-linux-aarch64.so.1",
            "libSDL2-2.0.so.0", "libEGL.so.1", "libGLESv2.so.2", "libgbm.so.1",
            "libdrm.so.2", "libasound.so.2", "libudev.so.1", "libgallium-25.0.7.so",
        ]
        present_names = set(rootfs_soname)
        rootfs_info["missing_expected_sonames"] = [n for n in expected_sonames if n not in present_names]
        rootfs_info["complete_subset_for_runtime"] = not rootfs_info["missing_expected_sonames"] and not rootfs_info["needed_resolution"]["missing"]
    rootfs_info["libs"] = rootfs_info.pop("libraries", [])
    info["rootfs"] = rootfs_info

    # glibc source choice: real rootfs libc first, then Bootlin sysroot.
    glibc["rootfs_libc"] = None
    if rootfs.is_dir():
        for cand in (rootfs / "lib" / "libc.so.6", rootfs / "usr" / "lib" / "libc.so.6"):
            if cand.is_file():
                glibc["rootfs_libc"] = _libc_version_info(cand.resolve())
    glibc["sysroot_libc"] = None
    for cand in sysroot_candidates:
        try:
            glibc["sysroot_libc"] = _libc_version_info(cand.resolve())
            break
        except OSError:
            continue
    chosen = glibc["rootfs_libc"] or glibc["sysroot_libc"]
    if chosen:
        glibc["available"] = {
            "source": "rootfs" if glibc["rootfs_libc"] else "toolchain-sysroot",
            "release": chosen.get("release_string"),
            "max_glibc": chosen.get("defined_glibc_max"),
            "path": chosen.get("path"),
        }
    else:
        glibc["available"] = None
    info["glibc"] = glibc

    # Header/source versions carried with the SDK.
    versions = {}
    sdl_h = sdk / "SDL2" / "include" / "SDL_version.h"
    if not sdl_h.is_file():
        sdl_h = sdk / "headers" / "SDL2" / "SDL_version.h"
    if sdl_h.is_file():
        txt = sdl_h.read_text(errors="replace")
        vals = {}
        for macro, key in (("SDL_MAJOR_VERSION", "major"), ("SDL_MINOR_VERSION", "minor"),
                           ("SDL_PATCHLEVEL", "patchlevel")):
            m = re.search(rf"#define\s+{macro}\s+(\d+)", txt)
            vals[key] = int(m.group(1)) if m else None
        versions["sdl_headers"] = vals
    for p in (sdk / "libdrm" / "meson.build", sdk / "libdrm" / "configure.ac"):
        if p.is_file():
            m = re.search(r"version\s*[:=]\s*['\"]([0-9][0-9.]*)['\"]", p.read_text(errors="replace"))
            if m:
                versions["libdrm_source"] = m.group(1)
                break
    info["versions"] = versions

    # Rootfs exports for symbol comparison.
    sdl_exports = set()
    for name, exports in rootfs_lib_exports.items():
        if name.startswith("libSDL2-2.0.so"):
            sdl_exports |= exports
    sysroot_exports = set()
    if sysroot_libdirs:
        for d in sysroot_libdirs:
            for libname in ("libc.so.6", "libm.so.6", "ld-linux-aarch64.so.1", "libdl.so.2", "libpthread.so.0"):
                p = d / libname
                if p.is_file():
                    try:
                        e = _light_elf(p.read_bytes())
                        sysroot_exports |= set(e.get("_exports", []))
                    except OSError:
                        pass
    info["exports"] = {
        "rootfs_sdl_export_count": len(sdl_exports),
        "sysroot_libc_family_export_count": len(sysroot_exports),
    }

    if target_glibc_needs or target_sdl_imports:
        glibc_check = {"required": {}, "ok": None, "details": []}
        avail = glibc.get("available")
        if avail and avail.get("max_glibc"):
            avail_v = version_tuple(avail["max_glibc"].replace("GLIBC_", ""))
            glibc_check["available_max"] = avail["max_glibc"]
            glibc_check["source"] = avail["source"]
            ok = True
            for v in sorted(target_glibc_needs or [], key=version_tuple):
                req = version_tuple(v.replace("GLIBC_", ""))
                satisfied = req <= avail_v
                glibc_check["required"][v] = satisfied
                if not satisfied:
                    ok = False
                    glibc_check["details"].append(f"{v} > {avail['max_glibc']}")
            glibc_check["ok"] = ok
        else:
            glibc_check["details"].append("libc not found in rootfs or sysroot")
        info["glibc_check"] = glibc_check

        sym = {"sdl_missing": [], "other_missing_strong": [], "weak_missing": [], "checked": False}
        if sdl_exports:
            imports = set(target_sdl_imports or [])
            sym["sdl_missing"] = sorted(imports - sdl_exports)
            sym["checked"] = True
        all_exports = sdl_exports | sysroot_exports
        if all_exports and target_glibc_needs is not None:
            sym["other_exports_available"] = len(all_exports)
        info["symbol_check"] = sym
    return info


# ---------------------------------------------------------------------------
# ELF checks
# ---------------------------------------------------------------------------

def analyze_elf(target: AuditResult, data: bytes, elf_path: Path | None, role: str,
                sdk_info: dict | None, *, require_sealed: bool = False):
    result = AuditResult("elf", Path(elf_path) if elf_path else Path("<memory>"), role)
    try:
        elf = ElfFile(data, str(elf_path) if elf_path else "<memory>")
    except ElfFormatError as exc:
        result.check("elf_parse", False, str(exc))
        return result.finalize(), None
    result.check("elf_parse", True, f"ELF64 little-endian AArch64; {len(elf.sections)} sections")
    dyn = elf.dynamic()
    interp = elf.interp()
    host = elf.host_paths()
    debug_sections = elf.debug_sections()
    symbols = elf.symbols(SHT_DYNSYM)
    exports = sorted({
        s["name"] for s in symbols
        if s["shndx"] != 0 and s["bind"] in (1, 2) and s["name"] and not s["name"].startswith("$")
    })
    undef = sorted({s["name"] for s in symbols if s["shndx"] == 0 and s["name"]})
    strong_undef = sorted({
        s["name"] for s in symbols if s["shndx"] == 0 and s["bind"] == 1 and s["name"]
    })
    weak_undef = sorted({
        s["name"] for s in symbols if s["shndx"] == 0 and s["bind"] == 2 and s["name"]
    })
    needed = sorted(set(dyn["needed"]))
    sdl_imports = sorted(n for n in set(undef) | set(strong_undef) if n.startswith("SDL_"))
    verneed = elf.verneed()
    glibc_versions = sorted(
        {v for v in verneed if v.startswith("GLIBC_")}, key=version_tuple
    )
    max_glibc = glibc_versions[-1] if glibc_versions else None
    comment = elf.comment()
    result.data.update({
        "sha256": sha256_hex(data),
        "bytes": len(data),
        "elf": {
            "class": "ELF64", "endian": "little",
            "type": {2: "EXEC", 3: "DYN"}.get(elf.type, f"type{elf.type}"),
            "machine": "AArch64" if elf.machine == 183 else f"machine{elf.machine}",
            "entry": hex(elf.entry), "flags": hex(elf.flags),
            "interpreter": interp, "needed": needed,
            "soname": dyn["soname"], "rpath": dyn["rpath"], "runpath": dyn["runpath"],
            "bind_now": dyn["bind_now"], "textrel": dyn["textrel"],
            "has_dynamic": dyn["has_dynamic"],
            "sections": len(elf.sections),
            "load_segments": len([p for p in elf.phdrs if p["type"] == PT_LOAD]),
            "gnu_stack": next((hex(p["flags"]) for p in elf.phdrs if p["type"] == 0x6474E551), None),
            "gnu_relro": any(p["type"] == PT_GNU_RELRO for p in elf.phdrs),
            "comment": comment,
            "debug_sections": debug_sections,
        },
        "glibc": {
            "required": verneed,
            "glibc_versions": glibc_versions,
            "max_glibc": max_glibc,
            "checked_against": None,
            "ok": None,
        },
        "symbols": {
            "dynsym_count": len(symbols),
            "defined_exports": len(exports),
            "undefined_total": len(undef),
            "strong_undefined": len(strong_undef),
            "weak_undefined": len(weak_undef),
            "sdl_imports": len(sdl_imports),
            "sdl_missing_in_rootfs_libSDL2": [],
            "strong_missing_in_sdk": [],
            "weak_missing_in_sdk": [],
            "sdk_checked": False,
        },
        "arch": {
            "machine": "AArch64" if elf.machine == 183 else f"machine{elf.machine}",
            "elf_class": data[4], "elf_endian": data[5], "flags": hex(elf.flags),
            "cortex_a55_compatible": elf.machine == 183 and data[4] == 2 and data[5] == 1 and elf.flags == 0,
            "basis": "base AArch64 ELF (no SVE/BTI/PAC property notes); baseline built with -march=armv8-a; Cortex-A55 is ARMv8.2-A",
        },
        "host_paths": {
            "total": host["total"],
            "allocated_total": host["allocated_total"],
            "debug_total": host["debug_total"],
            "by_section": host["by_section"],
            "samples": host["unique_samples"][:8],
        },
    })

    # --- ELF header/type/architecture checks ---
    result.check("elf64_aarch64", data[4] == 2 and data[5] == 1 and elf.machine == 183,
                 f"class={data[4]} data={data[5]} machine={elf.machine}")
    result.check("elf_type_exec_or_dyn", elf.type in (2, 3),
                 f"type={result.data['elf']['type']}", warn=(elf.type == 3 and role != "distributable"))
    result.check("entry_point_in_window", LOW <= elf.entry < HIGH, hex(elf.entry))
    result.check("interpreter", interp == INTERP, f"interp={interp!r}")
    result.check("dynamic_section", dyn["has_dynamic"], "PT_DYNAMIC/.dynamic present" if dyn["has_dynamic"] else "missing dynamic table")
    extra_needed = sorted(set(needed) - ALLOWED_NEEDED)
    result.check("needed_allowlist", not extra_needed,
                 f"needed={needed}; extra={extra_needed}")
    result.check("needed_no_vulkan_or_device_libs",
                 not any(any(h.lower() in n.lower() for h in FORBIDDEN_NEEDED_HINTS) for n in needed),
                 f"neededs={needed}")
    result.check("needed_required_set",
                 {"libSDL2-2.0.so.0", "libc.so.6", "ld-linux-aarch64.so.1"}.issubset(set(needed)),
                 f"needed={needed}")
    result.check("no_rpath_runpath", dyn["rpath"] is None and dyn["runpath"] is None,
                 f"rpath={dyn['rpath']!r} runpath={dyn['runpath']!r}")
    result.check("no_textrel", not dyn["textrel"], "DT_TEXTREL absent")
    result.check("bind_now_relro", bool(dyn["bind_now"] and result.data["elf"]["gnu_relro"]),
                 f"bind_now={dyn['bind_now']} gnu_relro={result.data['elf']['gnu_relro']}",
                 warn=not (dyn["bind_now"] and result.data["elf"]["gnu_relro"]))
    result.check("cortex_a55_base_abi", result.data["arch"]["cortex_a55_compatible"],
                 "AArch64 base ABI, e_flags=0; no higher-ISA attributes required")
    if comment:
        gcc143 = any("14.3.0" in c and "Buildroot" in c for c in comment)
        result.check("compiler_bootlin_gcc14_3", gcc143, "; ".join(comment), warn=not gcc143)
        result.data["elf"]["gcc143_comment"] = gcc143
    else:
        result.check("compiler_bootlin_gcc14_3", False, "no .comment section", warn=True)

    # --- host paths / debug payload ---
    if role == "distributable":
        result.check("no_host_paths", host["total"] == 0,
                     f"total={host['total']} alloc={host['allocated_total']} debug={host['debug_total']}; sections={host['by_section']}")
        result.check("no_debug_sections", not debug_sections,
                     f"debug_sections={debug_sections}")
    else:
        if host["allocated_total"]:
            result.check("no_allocated_host_paths", False,
                         f"allocated host paths={host['allocated_total']}; samples={host['unique_samples'][:3]}")
        elif host["total"]:
            result.check("no_allocated_host_paths", True,
                         f"host paths only in debug/non-alloc sections ({host['debug_total']})")
            result.check("no_host_paths_internal_reference", False,
                         f"debug/non-alloc host paths present ({host['debug_total']}); internal artifact only",
                         warn=True)
        else:
            result.check("no_host_paths", True, "none")
        if debug_sections:
            result.check("no_debug_sections_internal", False,
                         f"debug sections present ({len(debug_sections)}); not for distribution", warn=True)

    # --- extra forbidden dynamic/strings checks ---
    string_hits_vulkan = data.count(b"libvulkan.so") + data.count(b"vkCreate")
    result.check("no_vulkan_references", string_hits_vulkan == 0,
                 f"libvulkan/vkCreate hits={string_hits_vulkan}")

    # --- boot trust (sealed or unsealed) summary ---
    trust_sec = elf.section(".rgds_boot_trust")
    sealed = False
    if trust_sec is not None:
        tbytes = elf.section_data(trust_sec)
        if len(tbytes) == BOOT_TRUST.size:
            page, identity, expected = BOOT_TRUST.unpack(tbytes)
            sealed = any(tbytes)
            result.data["trust"] = {
                "present": True, "size": trust_sec["size"], "sealed": sealed,
                "page_field": hex(page), "romfree_flag": bool(page & ROMFREE_FLAG),
                "page_size": page & ~ROMFREE_FLAG, "identity": identity.hex(),
                "manifest_sha256": expected.hex(),
                "flags": trust_sec["flags"], "type": trust_sec["type"],
            }
        else:
            result.data["trust"] = {"present": True, "size": trust_sec["size"], "valid_size": False}
            result.check("boot_trust_size", False, f"size={trust_sec['size']} != {BOOT_TRUST.size}")
        if role == "distributable" or require_sealed:
            result.check("boot_trust_sealed", sealed,
                         "boot trust is unsealed/zero" if not sealed else "sealed trust present")
        elif not sealed:
            result.check("boot_trust_internal_unsealed", False,
                         "unsealed runtime (expected for internal full-link reference)", warn=True)
    else:
        result.data["trust"] = {"present": False}
        if role == "distributable" and require_sealed:
            result.check("boot_trust_present", False, "missing .rgds_boot_trust")

    restore_sec = elf.section(".rgds_overlay_restore")
    if restore_sec is not None:
        rdata = elf.section_data(restore_sec)
        rzero = not any(rdata)
        result.data["overlay_table"] = {
            "present": True, "size": restore_sec["size"], "zero": rzero,
        }
        if role == "distributable" and require_sealed:
            result.check("overlay_restore_table_valid", restore_sec["size"] == OVERLAY_TABLE_SIZE,
                         f"size={restore_sec['size']} expected={OVERLAY_TABLE_SIZE}")
            # Sealed player must have metadata but zero-filled overlay spans.
            result.check("overlay_table_sealed", not rzero,
                         "overlay restore table is all zero" if rzero else "restore table populated")

    # --- GLIBC and symbol compatibility with SDK ---
    if sdk_info:
        avail = (sdk_info.get("glibc") or {}).get("available")
        if glibc_versions or max_glibc:
            if avail and avail.get("max_glibc"):
                avail_v = version_tuple(avail["max_glibc"].replace("GLIBC_", ""))
                ok = all(version_tuple(v.replace("GLIBC_", "")) <= avail_v for v in glibc_versions)
                result.data["glibc"].update({
                    "checked_against": avail, "ok": ok,
                })
                result.check("glibc_requirements_satisfied", ok,
                             f"required max={max_glibc} <= available {avail['max_glibc']} ({avail['source']}, release {avail.get('release')})")
            else:
                result.check("glibc_requirements_satisfied", False, "no libc found in SDK rootfs/sysroot", warn=True)
    # External tools
    tools = run_external_tools(elf_path, sdk_objdump=(sdk_info or {}).get("objdump_path"))
    result.data["tools"] = tools
    re_info = tools.get("readelf")
    if re_info:
        result.check("readelf_crosscheck",
                     sorted(re_info.get("needed") or []) == needed
                     and re_info.get("interp") == interp,
                     f"readelf needed={re_info.get('needed')} interp={re_info.get('interp')!r}")
    obj = tools.get("objdump")
    if obj:
        result.check("objdump_recognizes_aarch64", bool(obj.get("aarch64_recognized")),
                     f"{obj.get('path')} {obj.get('version')}: {obj.get('output','')[:160]}",
                     warn=not obj.get("aarch64_recognized"))
    else:
        result.note("objdump unavailable; architecture check used built-in parser only")
    result.data["glibc"]["required"] = verneed
    result.finalize()
    return result.data, elf


# ---------------------------------------------------------------------------
# Recipe, sealed layout, trust, loader closure
# ---------------------------------------------------------------------------

def _hash_hex(value):
    if not isinstance(value, str) or len(value) != 64 or any(c not in "0123456789abcdef" for c in value):
        raise ValueError("invalid SHA-256 hex field")
    return bytes.fromhex(value)


def _row_fixups(row):
    size = row["size"]
    if not isinstance(row["rebase"], list) or len(row["rebase"]) > size // 4:
        raise ValueError("invalid rebasing table count")
    end = 0
    old = []
    for field, width in (("gfx", 4), ("scene", 8)):
        for rec in row[field]:
            if (not isinstance(rec, list) or len(rec) not in (2, 3)
                    or any(type(v) is not int for v in rec)):
                raise ValueError("invalid reference relocation")
            site, offset, *external = rec
            base = external[0] if external else row["reference_address"]
            old.append([site, width, base + offset])
    old.sort()
    if len(old) != len(row["rebase"]):
        raise ValueError("missing or excess rebase")
    for ref, rec in zip(old, row["rebase"]):
        if (not isinstance(rec, list) or len(rec) != 4
                or any(type(v) is not int for v in rec) or rec[:3] != ref):
            raise ValueError("rebase disagrees with proven reference relocation")
        site, width, previous, value = rec
        if (width not in (4, 8) or site % 8 != 8 - width or not end <= site <= size - width
                or not LOW <= previous < HIGH or not LOW <= value < HIGH):
            raise ValueError("invalid rebased pointer word")
        end = site + width
        yield site, width, previous, value


def manifest_bytes(recipe):
    fields = {"format", "unresolved", "reference_contract_sha256", "ranges"}
    if (not isinstance(recipe, dict) or set(recipe) not in (fields, fields | {"runtime_sha256"})
            or recipe["format"] != 2 or recipe["unresolved"] != []):
        raise ValueError("invalid v2 recipe envelope")
    _hash_hex(recipe["reference_contract_sha256"])
    if "runtime_sha256" in recipe:
        _hash_hex(recipe["runtime_sha256"])
    rows = recipe["ranges"]
    if not isinstance(rows, list) or not 1 <= len(rows) <= 2048:
        raise ValueError("invalid v2 range count")
    projection = {k: recipe[k] for k in fields}
    recipe_hash = hashlib.sha256(
        json.dumps(projection, sort_keys=True, separators=(",", ":")).encode()
    ).digest()
    out = bytearray(AUTH_HEADER.pack(AUTH_MAGIC, len(rows), recipe_hash))
    end = LOW
    seen = set()
    for row in rows:
        if not isinstance(row, dict) or set(row) != RANGE_KEYS:
            raise ValueError("invalid v2 range fields")
        addr, size, old = row["address"], row["size"], row["reference_address"]
        if (any(type(v) is not int for v in (addr, size, old)) or not 0 < size <= MAX_RANGE
                or not end <= addr < addr + size <= HIGH
                or not LOW <= old < old + size <= HIGH
                or not isinstance(row["name"], str) or row["name"] in seen):
            raise ValueError("invalid v2 range extent")
        seen.add(row["name"])
        end = addr + size
        for field in ("rom_ops", "gfx", "scene", "vrom"):
            if not isinstance(row[field], list):
                raise ValueError("invalid v2 recipe array")
        fixes = list(_row_fixups(row))
        out.extend(AUTH_RANGE.pack(addr, size, _hash_hex(row["sha256"]), len(fixes)))
        for rec in fixes:
            out.extend(AUTH_FIX.pack(*rec))
        if len(out) > MAX_MANIFEST:
            raise ValueError("manifest exceeds size limit")
    return bytes(out)


def _section_payload_sections(elf: ElfFile):
    return {
        s["name"]: s for s in elf.sections
        if s["name"].startswith((".rgds_asset_", ".rgds_payload_"))
    }


def _verify_reservations(target, elf: ElfFile, payload: dict, page_size: int):
    pages = []
    end = LOW
    loads = elf.load_segments()
    for name, sec in sorted(payload.items(), key=lambda item: item[1]["addr"]):
        if sec["type"] != SHT_NOBITS or not end <= sec["addr"] < sec["addr"] + sec["size"] <= HIGH:
            return False, f"{name}: overlapping or invalid zero-filled reservation"
        end = sec["addr"] + sec["size"]
        lo, hi = sec["addr"] & -page_size, round_up(end, page_size)
        covering = 0
        for p in loads:
            if p["type"] == PT_GNU_RELRO:
                if overlap(lo, hi, p["addr"] & -page_size,
                           round_up(p["addr"] + p["memsz"], page_size)):
                    return False, f"{name}: reservation intersects GNU_RELRO"
                continue
            start, mem_end = p["addr"], p["addr"] + p["memsz"]
            file_end = start + p["filesz"]
            if start == mem_end or not overlap(lo, hi, start & -page_size,
                                               round_up(mem_end, page_size)):
                continue
            if (not start <= sec["addr"] or end > mem_end
                    or p["flags"] & (PF_R | PF_W | PF_X) != (PF_R | PF_W)
                    or p["align"] < page_size
                    or (start - p["off"]) % page_size
                    or (file_end > start and round_up(file_end, page_size) > lo)):
                return False, f"{name}: reservation shares mapped pages or is not writable non-executable"
            covering += 1
        if covering != 1:
            return False, f"{name}: expected exactly one covering PT_LOAD"
        pages.append((lo, hi, name))
    for lo, hi, name in pages:
        for s in elf.sections:
            if s["name"] not in payload and s["flags"] & SHF_ALLOC and overlap(lo, hi, s["addr"], s["addr"] + s["size"]):
                return False, f"{name}: payload page also contains {s['name']}"
    return True, f"{len(payload)} NOBITS payload reservations, {len(pages)} distinct page windows"


def _overlay_table(elf: ElfFile):
    sec = elf.section(".rgds_overlay_restore")
    if sec is None:
        return None, "missing .rgds_overlay_restore"
    if (sec["type"] != SHT_PROGBITS or sec["flags"] & (SHF_ALLOC | SHF_EXEC | SHF_WRITE) != SHF_ALLOC
            or sec["size"] != OVERLAY_TABLE_SIZE):
        return None, f"invalid overlay restore table section (type={sec['type']} flags={sec['flags']} size={sec['size']})"
    data = elf.section_data(sec)
    count, = OVERLAY_COUNT.unpack_from(data, 0)
    end = OVERLAY_COUNT.size + count * OVERLAY_SPAN.size
    meta_end = end + OVERLAY_AUDIT_DIGEST.size + OVERLAY_RECIPE_DIGEST.size
    if count > OVERLAY_MAX_SPANS or meta_end > len(data) or any(data[meta_end:]):
        return None, "invalid overlay restore table count or padding"
    spans = list(OVERLAY_SPAN.iter_unpack(data[OVERLAY_COUNT.size:end]))
    audit = OVERLAY_AUDIT_DIGEST.unpack_from(data, end)[0]
    recipe_digest = OVERLAY_RECIPE_DIGEST.unpack_from(data, end + OVERLAY_AUDIT_DIGEST.size)[0]
    return {"section": sec, "count": count, "spans": spans, "audit_digest": audit,
            "recipe_digest": recipe_digest}, None


def _overlay_locations(elf: ElfFile, payload: dict, spans, page_size: int, require_zero: bool):
    if not payload:
        return None, "no payload sections"
    first_asset = min(s["addr"] for s in payload.values())
    overlays = [s for s in elf.sections if re.fullmatch(r"ovld_ovl_\w+", s["name"])]
    loads = elf.load_segments()
    result = []
    end = LOW
    for address, size in spans:
        if not end <= address < address + size <= first_asset:
            return None, "invalid or overlapping overlay restore span"
        end = address + size
        owners = [
            s for s in overlays
            if s["type"] == SHT_PROGBITS
            and s["flags"] & (SHF_ALLOC | SHF_EXEC | SHF_WRITE) == SHF_ALLOC | SHF_WRITE
            and s["addr"] <= address < address + size <= s["addr"] + s["size"]
        ]
        if len(owners) != 1:
            return None, "overlay restore span is not unique writable overlay data"
        owner = owners[0]
        file_offset = owner["off"] + address - owner["addr"]
        backing = any(
            p["type"] == PT_LOAD and p["flags"] & (PF_R | PF_W | PF_X) == PF_R | PF_W
            and p["addr"] <= address < address + size <= p["addr"] + p["filesz"]
            and p["off"] + address - p["addr"] == file_offset
            for p in loads
        )
        if not backing:
            return None, "overlay span lacks writable non-executable file backing"
        if any(p["type"] == PT_GNU_RELRO
               and overlap(address, address + size, p["addr"] & -page_size,
                           round_up(p["addr"] + p["memsz"], page_size))
               for p in loads):
            return None, "overlay restore span intersects RELRO"
        if require_zero and any(elf.data[file_offset:file_offset + size]):
            return None, "sealed player ELF still contains bytes in an overlay restore span"
        result.append((f".rgds_resident_{address:08x}", address, size, file_offset, owner["name"]))
    return result, None


def check_recipe_layout(target: AuditResult, elf: ElfFile, recipe: dict, root: Path):
    out = {"present": True}
    checks = []

    def chk(name, ok, detail="", warn=False):
        target.check(name, ok, detail, warn=warn)
        checks.append({"name": name, "status": "pass" if ok else ("warn" if warn else "fail"), "detail": detail})
        return ok

    try:
        if not isinstance(recipe, dict):
            raise ValueError("recipe is not a JSON object")
        out["format"] = recipe.get("format")
        out["unresolved"] = recipe.get("unresolved")
        out["reference_contract_sha256"] = recipe.get("reference_contract_sha256")
        out["runtime_sha256"] = recipe.get("runtime_sha256")
        out["ranges"] = len(recipe.get("ranges", [])) if isinstance(recipe.get("ranges"), list) else None
        chk("recipe_envelope", set(recipe) in (
            {"format", "unresolved", "reference_contract_sha256", "ranges"},
            {"format", "unresolved", "reference_contract_sha256", "ranges", "runtime_sha256"},
        ), f"keys={sorted(recipe)}")
        chk("recipe_format_v2", recipe.get("format") == 2, f"format={recipe.get('format')}")
        chk("recipe_unresolved_empty", recipe.get("unresolved") == [], f"unresolved={recipe.get('unresolved')}")
        actual_elf_sha = sha256_hex(elf.data)
        chk("recipe_runtime_sha256_matches_elf", recipe.get("runtime_sha256") == actual_elf_sha,
            f"recipe={recipe.get('runtime_sha256')} elf={actual_elf_sha}")
        payload = _section_payload_sections(elf)
        chk("payload_section_count_1006", len(payload) == 1006, f"found={len(payload)}")
        non_nobits = [name for name, s in payload.items() if s["type"] != SHT_NOBITS]
        chk("payload_sections_nobits", not non_nobits,
            f"non-NOBITS={non_nobits[:5]} (count={len(non_nobits)})")
        if not recipe.get("unresolved") and isinstance(recipe.get("ranges"), list):
            # Verify the v2 manifest and trust digest.
            manifest = manifest_bytes(recipe)
            manifest_sha = hashlib.sha256(manifest).digest()
            trust_sec = elf.section(".rgds_boot_trust")
            chk("boot_trust_present", trust_sec is not None,
                "section present" if trust_sec else "missing")
            if trust_sec is not None:
                chk("boot_trust_section_shape",
                    trust_sec["type"] == SHT_PROGBITS
                    and trust_sec["flags"] & (SHF_ALLOC | SHF_WRITE | SHF_EXEC) == SHF_ALLOC
                    and trust_sec["size"] == BOOT_TRUST.size,
                    f"type={trust_sec['type']} flags={trust_sec['flags']} size={trust_sec['size']}")
                tbytes = elf.section_data(trust_sec)
                if len(tbytes) == BOOT_TRUST.size:
                    page_field, identity, expected = BOOT_TRUST.unpack(tbytes)
                    page_size = page_field & ~ROMFREE_FLAG
                    chk("boot_trust_romfree_flag", bool(page_field & ROMFREE_FLAG),
                        f"page_field={hex(page_field)}")
                    chk("boot_trust_page_size", page_size in PAGE_SIZES, f"page_size={page_size}")
                    chk("boot_trust_manifest_digest", expected == manifest_sha,
                        f"expected={expected.hex()} manifest={manifest_sha.hex()}")
                    canonical = bytearray(elf.data)
                    canonical[trust_sec["off"]:trust_sec["off"] + trust_sec["size"]] = bytes(trust_sec["size"])
                    canonical_sha = hashlib.sha256(canonical).digest()
                    chk("boot_trust_code_identity", identity == canonical_sha,
                        f"identity={identity.hex()} code={canonical_sha.hex()}")
                    out["trust"] = {"page_size": page_size, "romfree_flag": bool(page_field & ROMFREE_FLAG),
                                    "identity": identity.hex(), "manifest_sha256": expected.hex()}
                    # Verify reservations and overlay/recipe closure.
                    ok, detail = _verify_reservations(target, elf, payload, page_size)
                    chk("payload_reservations_layout", ok, detail)
                    table, err = _overlay_table(elf)
                    if err:
                        chk("overlay_table_shape", False, err)
                    else:
                        chk("overlay_table_shape", True,
                            f"size={table['section']['size']} count={table['count']}")
                        spans = table["spans"]
                        out["overlay_spans"] = len(spans)
                        locs, err2 = _overlay_locations(elf, payload, spans, page_size, require_zero=True)
                        if err2:
                            chk("overlay_restore_spans", False, err2)
                        else:
                            chk("overlay_restore_spans", True,
                                f"{len(locs)} zero-filled restore spans in writable overlay data")
                            expected_ranges = [(name, s["addr"], s["size"]) for name, s in payload.items()]
                            expected_ranges.extend((row[0], row[1], row[2]) for row in locs)
                            actual_ranges = sorted(
                                (r["name"], r["address"], r["size"]) for r in recipe["ranges"]
                            )
                            chk("recipe_ranges_closure", sorted(expected_ranges) == actual_ranges,
                                f"recipe={len(actual_ranges)} expected={len(expected_ranges)}")
                            out["recipe_ranges"] = len(actual_ranges)
                            # Audit digest binds overlay identities; recipe digest binds manifest.
                            overlay_rows = [
                                {k: row[k] for k in ("identity", "address", "size")}
                                for row in recipe["ranges"]
                                if isinstance(row.get("identity"), list) and row["identity"]
                                and row["identity"][0] == "overlay"
                            ]
                            audit_blob = json.dumps({
                                "baseline": BASELINE_SHA256,
                                "reference": recipe["reference_contract_sha256"],
                                "overlay": overlay_rows,
                            }, separators=(",", ":"), sort_keys=True).encode()
                            audit_digest = hashlib.sha256(audit_blob).digest()
                            chk("overlay_identity_digest", table["audit_digest"] == audit_digest,
                                f"elf={table['audit_digest'].hex()} computed={audit_digest.hex()}")
                            chk("overlay_recipe_digest", table["recipe_digest"] == manifest_sha,
                                f"elf={table['recipe_digest'].hex()} manifest={manifest_sha.hex()}")
                            out["audit_digest"] = table["audit_digest"].hex()
                            out["recipe_digest"] = table["recipe_digest"].hex()
                    # Loader table symbols in .symtab
                    symtab = elf.symbols(SHT_SYMTAB)
                    by_name = {s["name"]: s for s in symtab if s["name"]}
                    count_sym = by_name.get("gRgdsExternalRangeCount")
                    ranges_sym = by_name.get("gRgdsExternalRanges")
                    if count_sym and ranges_sym and count_sym["shndx"] < len(elf.sections):
                        def read_sym(sym, length):
                            sec = elf.sections[sym["shndx"]]
                            if sym["size"] != length or sec["type"] != SHT_PROGBITS or not sec["flags"] & SHF_ALLOC:
                                return None
                            pos = sec["off"] + sym["value"] - sec["addr"]
                            return elf.data[pos:pos + length]
                        cnt_raw = read_sym(count_sym, 8)
                        tbl_raw = read_sym(ranges_sym, 16 * len(payload))
                        if cnt_raw is None or tbl_raw is None:
                            chk("loader_table_symbols", False, "invalid loader symbol storage")
                        else:
                            cnt, = struct.unpack("<Q", cnt_raw)
                            pairs = list(struct.iter_unpack("<QQ", tbl_raw))
                            expected_pairs = [(s["addr"], s["size"]) for s in sorted(payload.values(), key=lambda s: s["addr"])]
                            chk("loader_table_closure", cnt == len(payload) and pairs == expected_pairs,
                                f"count={cnt} table_rows={len(pairs)} sections={len(payload)}")
                    else:
                        chk("loader_table_symbols", False, "gRgdsExternalRangeCount/gRgdsExternalRanges missing in .symtab",
                            warn=(target.data.get("role") != "distributable"))
            # Contract file hash from the worktree (if available)
            contract_gz = root / "contracts" / "romfree-recipe.json.gz"
            if contract_gz.is_file():
                try:
                    raw = gzip.decompress(contract_gz.read_bytes())
                    digest = sha256_hex(raw)
                    chk("reference_contract_sha256", recipe.get("reference_contract_sha256") == digest,
                        f"recipe={recipe.get('reference_contract_sha256')} contract={digest}")
                except OSError as exc:
                    chk("reference_contract_sha256", False, str(exc))
            prov = root / "contracts" / "romfree-recipe.provenance.json"
            if prov.is_file():
                try:
                    pdata = json.loads(prov.read_text())
                    out["provenance_public_release_approved"] = pdata.get("public_release_approved")
                    chk("provenance_release_flag", pdata.get("public_release_approved") is False,
                        "public_release_approved is false (internal review only; G6/LIC-04 open)",
                        )
                except (OSError, ValueError) as exc:
                    target.note(f"could not read recipe provenance: {exc}")
        else:
            chk("recipe_manifest", False, "recipe unresolved or ranges missing")
    except (ValueError, KeyError, TypeError, struct.error) as exc:
        target.check("recipe_layout_error", False, str(exc))
        out["error"] = str(exc)
    out["checks"] = checks
    target.data["recipe"] = out
    return out


# ---------------------------------------------------------------------------
# Package closure and ZIP safety
# ---------------------------------------------------------------------------

def prep_closure(tools_dir: Path):
    seen, queue = set(), ["prepare_rom.py", "prepare_native.py", "prep_ui.py"]
    while queue:
        name = queue.pop(0)
        if name in seen:
            continue
        seen.add(name)
        path = tools_dir / name
        if not path.is_file():
            raise ValueError(f"missing preparation module: {name}")
        tree = ast.parse(path.read_text())
        for node in ast.walk(tree):
            mods = []
            if isinstance(node, ast.Import):
                mods = [a.name for a in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module:
                mods = [node.module]
            for mod in mods:
                cand = mod.split(".")[0] + ".py"
                if (tools_dir / cand).is_file() and cand not in seen:
                    queue.append(cand)
    return sorted(seen)


def expected_members(root: Path):
    tools = root / "tools"
    sources = {
        LAUNCHER: root / "tools" / "run-oot-banana.sh",
        ROOT_DIR + "/THIRD_PARTY_NOTICES.md": root / "THIRD_PARTY_NOTICES.md",
        ROOT_DIR + "/INSTALL.md": root / "docs" / "INSTALL.md",
    }
    prep = prep_closure(tools)
    for name in prep:
        sources[ROOT_DIR + "/prep/" + name] = tools / name
    files = set(sources) | {ROOT_DIR + "/game.elf", ROOT_DIR + "/recipe.json"}
    dirs = {ROOT_DIR, ROOT_DIR + "/prep"}
    optional = {ROOT_DIR + "/LICENSE": root / "LICENSE"}
    return files, dirs, sources, prep, optional


def _scan_member_name(name: str, suspicious_names: list, suspicious_suffix: list):
    low = name.lower()
    base = low.rsplit("/", 1)[-1]
    for pat in SUSPICIOUS_NAMES:
        if pat in base or any(part == pat for part in low.split("/")):
            suspicious_names.append(name)
            break
    for suf in SUSPICIOUS_SUFFIXES:
        if low.endswith(suf):
            suspicious_suffix.append(name)
            break


def _scan_bytes(data: bytes, label: str, rom_hits: list, secret_hits: list):
    for magic in ROM_MAGICS:
        pos = data.find(magic)
        if pos >= 0:
            rom_hits.append({"file": label, "offset": pos, "magic": magic.hex()})
    for pat in SECRET_PATTERNS:
        m = pat.search(data)
        if m:
            secret_hits.append({"file": label, "pattern": pat.pattern.decode("utf-8", "replace")[:60]})


def merge_elf_result(target: AuditResult, res: dict):
    for c in res.get("checks", []):
        target.data["checks"].append(c)
    for e in res.get("errors", []):
        if e not in target.data["errors"]:
            target.data["errors"].append(e)
    for w in res.get("warnings", []):
        if w not in target.data["warnings"]:
            target.data["warnings"].append(w)


def _assess_elf_for_target(target: AuditResult, elf_path: Path, ctx: dict | None, root: Path,
                           require_sealed: bool):
    data = elf_path.read_bytes()
    sdk_public = ctx.get("public") if ctx else None
    elf_res, elf_obj = analyze_elf(target, data, elf_path, "distributable", sdk_public, require_sealed=require_sealed)
    merge_elf_result(target, elf_res)
    target.data["elf"] = elf_res
    if ctx and elf_obj is not None:
        # Symbol checks need the SDK export sets; recompute from SDK rootfs libs.
        sdk = ctx.get("_sdk_raw")
        if sdk:
            sdl_exports = sdk.get("_sdl_exports", set())
            sysroot_exports = sdk.get("_sysroot_exports", set())
            all_exports = sdl_exports | sysroot_exports
            symbols = elf_obj.symbols(SHT_DYNSYM)
            undef_all = {s["name"] for s in symbols if s["shndx"] == 0 and s["name"]}
            strong = {
                s["name"] for s in symbols
                if s["shndx"] == 0 and s["bind"] == 1 and s["name"]
            }
            weak = {
                s["name"] for s in symbols
                if s["shndx"] == 0 and s["bind"] == 2 and s["name"]
            }
            sdl_imports = {n for n in undef_all if n.startswith("SDL_")}
            sdl_missing = sorted(sdl_imports - sdl_exports)
            target.check("sdl_symbols_exported_by_rootfs_libSDL2", not sdl_missing,
                         f"imports={len(sdl_imports)} rootfs_exports={len(sdl_exports)} missing={sdl_missing[:10]}")
            strong_missing = sorted(strong - all_exports)
            weak_missing = sorted(weak - all_exports)
            target.check("strong_symbols_resolve_in_sdk", not strong_missing,
                         f"strong_undefined={len(strong)} missing={strong_missing[:10]}")
            target.check("weak_symbols_optional", True,
                         f"weak_missing(optional)={weak_missing[:10]}")
            elf_res["symbols"].update({
                "sdl_missing_in_rootfs_libSDL2": sdl_missing,
                "strong_missing_in_sdk": strong_missing,
                "weak_missing_in_sdk": weak_missing,
                "sdk_checked": True,
            })
            # Glibc check result in SDK info
            gl = (sdk.get("glibc_check") or {})
            if gl.get("ok") is not None:
                target.check("glibc_requirements_satisfied", gl.get("ok"),
                             f"available={gl.get('available_max')} source={gl.get('source')} required={sorted(gl.get('required', {}))} details={gl.get('details')}")
                elf_res["glibc"].update({"checked_against": gl.get("source"), "ok": gl.get("ok")})
    if elf_res.get("trust", {}).get("present"):
        recipe_path = elf_path.parent / "recipe.json"
        if recipe_path.is_file():
            try:
                recipe = json.loads(recipe_path.read_text())
                check_recipe_layout(target, elf_obj, recipe, root)
            except (OSError, ValueError) as exc:
                target.check("recipe_json_parse", False, str(exc))
    return elf_res, elf_obj


def audit_package_dir(target: AuditResult, pkg_dir: Path, ctx: dict | None, root: Path):
    data = target.data
    files, dirs, sources, prep, optional = expected_members(root)
    seen_files, seen_dirs = set(), set()
    errors_tree = []
    modes = []
    if pkg_dir.is_symlink() or not pkg_dir.is_dir():
        target.check("package_directory", False, "not an ordinary directory")
        return
    actual_files = []
    for item in sorted(pkg_dir.rglob("*")):
        rel = item.relative_to(pkg_dir).as_posix()
        try:
            st = item.lstat()
        except OSError as exc:
            errors_tree.append(f"{rel}: {exc}")
            continue
        mode = st.st_mode
        if stat.S_ISDIR(mode):
            if rel in dirs:
                seen_dirs.add(rel)
            else:
                errors_tree.append(f"unexpected directory: {rel}")
            modes.append({"path": rel, "kind": "dir", "mode": oct(stat.S_IMODE(mode)), "type": "dir"})
        elif stat.S_ISREG(mode):
            actual_files.append(rel)
            if rel in files or rel in optional:
                seen_files.add(rel)
            else:
                errors_tree.append(f"unexpected file: {rel}")
            modes.append({"path": rel, "kind": "file", "mode": oct(stat.S_IMODE(mode)), "type": "reg"})
        else:
            errors_tree.append(f"unexpected file type (symlink/special): {rel}")
    target.check("package_tree_exact_closure", not errors_tree, "; ".join(errors_tree[:8]))
    data["archive"] = {"kind": "directory", "file_count": len(actual_files),
                       "dir_count": len(seen_dirs), "paths_with_spaces": sorted(r for r in actual_files if " " in r),
                       "modes": modes[:40]}
    missing = sorted(files - seen_files)
    target.check("package_files_complete", not missing, f"missing={missing}")
    missing_dirs = sorted(dirs - seen_dirs)
    target.check("package_dirs_complete", not missing_dirs, f"missing={missing_dirs}")
    # Presence and permissions of runtime files
    bad_modes = []
    for rec in modes:
        if rec["path"] not in files:
            continue
        expected = 0o755 if rec["path"] in (LAUNCHER, ROOT_DIR + "/game.elf") else 0o644
        if rec["mode"] != oct(expected):
            bad_modes.append(f"{rec['path']}={rec['mode']} expected {oct(expected)}")
    target.check("package_permissions", not bad_modes, "; ".join(bad_modes[:8]))
    for name, expected_mode in ((LAUNCHER, 0o755), (ROOT_DIR + "/game.elf", 0o755)):
        p = pkg_dir / name
        if p.is_file():
            mode = stat.S_IMODE(p.stat().st_mode)
            target.check(f"permission_executable:{name}", bool(mode & 0o111) and os.access(p, os.X_OK),
                         f"mode={oct(mode)}")
    # Reviewed source byte equality
    mismatches = []
    for name, source in sources.items():
        p = pkg_dir / name
        if p.is_file() and source.is_file() and p.read_bytes() != source.read_bytes():
            mismatches.append(name)
    target.check("reviewed_source_bytes_match", not mismatches, f"mismatches={mismatches}")
    opt = optional.get(ROOT_DIR + "/LICENSE")
    p_lic = pkg_dir / ROOT_DIR / "LICENSE"
    if p_lic.is_file():
        target.check("optional_license_matches", not opt or p_lic.read_bytes() == opt.read_bytes(), "LICENSE included in package")
        data["license_included"] = True
    else:
        data["license_included"] = False
        target.check("license_file_included", False,
                     "ZIP/package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6)",
                     warn=True)
    # Safety scan
    suspicious_names, suspicious_suffix, rom_hits, secret_hits = [], [], [], []
    for rel in actual_files:
        _scan_member_name(rel, suspicious_names, suspicious_suffix)
        _scan_bytes((pkg_dir / rel).read_bytes(), rel, rom_hits, secret_hits)
    data["safety"] = {
        "suspicious_names": suspicious_names,
        "suspicious_extensions": suspicious_suffix,
        "rom_magic_hits": rom_hits[:10],
        "credential_hits": secret_hits[:10],
        "art_or_capture_members": [r for r in actual_files if r.lower().endswith((".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"))],
    }
    target.check("no_rom_or_retail_payload_members", not suspicious_suffix and not rom_hits,
                 f"suspicious_extensions={suspicious_suffix} rom_magic={rom_hits[:3]}")
    target.check("no_saves_cache_or_credentials", not suspicious_names and not secret_hits,
                 f"names={suspicious_names[:5]} creds={secret_hits[:5]}")
    target.check("no_art_or_captures_in_package", not data["safety"]["art_or_capture_members"],
                 f"images={data['safety']['art_or_capture_members']}")
    # ELF + recipe
    elf_path = pkg_dir / ROOT_DIR / "game.elf"
    recipe_path = pkg_dir / ROOT_DIR / "recipe.json"
    if elf_path.is_file():
        _assess_elf_for_target(target, elf_path, ctx, root, require_sealed=True)
    if recipe_path.is_file():
        recipe_data = recipe_path.read_bytes()
        target.data.setdefault("archive", {})["recipe_sha256"] = sha256_hex(recipe_data)
    notices = pkg_dir / ROOT_DIR / "THIRD_PARTY_NOTICES.md"
    notices_text = notices.read_text(errors="replace") if notices.is_file() else ""
    target.check("notices_included", bool(notices_text.strip()),
                 f"THIRD_PARTY_NOTICES.md bytes={notices.stat().st_size if notices.is_file() else 0}")
    target.check("notices_have_license_sections",
                 all(k in notices_text for k in ("libultraship", "Miyoo", "DejaVu", "Branding and screenshots")),
                 "core notice sections present", warn=True)
    # Launcher path with spaces quoting smoke check
    launcher = pkg_dir / LAUNCHER
    if launcher.is_file():
        text = launcher.read_text(errors="replace")
        quoted = 'dirname -- "$0"' in text or 'dirname "${BASH_SOURCE[0]}"' in text
        target.check("launcher_handles_path_with_spaces", quoted,
                     "uses quoted dirname of $0" if quoted else "could not confirm quoting")


def _is_phase3_zip(zip_path: Path):
    try:
        with zipfile.ZipFile(zip_path) as zf:
            names = set(zf.namelist())
        return "oot-rgds-plus-1024-phase3/profiles.json" in names
    except (OSError, zipfile.BadZipFile):
        return False


def audit_phase3_zip(target: AuditResult, zip_path: Path, ctx: dict | None, root: Path):
    """Audit the Phase 3 experimental package layout (six launchers + fixed
    runtime root oot-rgds-plus-1024-phase3/). The authoritative closure/ELF/
    recipe binding is verify_phase3_zip.verify_zip; this wrapper adds the
    compat/license/rootfs/glibc/secret checks used by audit_compat."""
    data = target.data
    try:
        if str(Path(__file__).resolve().parent) not in sys.path:
            sys.path.insert(0, str(Path(__file__).resolve().parent))
        import verify_phase3_zip as p3verify
        verified = p3verify.verify_zip(zip_path)
    except Exception as exc:
        target.check("phase3_zip_verify", False, str(exc))
        return
    target.check("phase3_zip_verify", True,
                 f"files={verified.get('files')} launchers={len(verified.get('launchers', []))} "
                 f"runtime={verified.get('runtime', {}).get('elf_sha256')}")
    inner = "oot-rgds-plus-1024-phase3"
    actual_files, actual_dirs = [], []
    suspicious_names, suspicious_suffix, rom_hits, secret_hits = [], [], [], []
    with zipfile.ZipFile(zip_path) as zf:
        target.check("zip_crc", zf.testzip() is None, "all CRCs valid")
        for entry in zf.infolist():
            name = entry.filename.rstrip("/")
            if entry.is_dir():
                actual_dirs.append(name)
                continue
            actual_files.append(name)
            _scan_member_name(name, suspicious_names, suspicious_suffix)
            _scan_bytes(zf.read(entry), name, rom_hits, secret_hits)
        with tempfile.TemporaryDirectory(prefix="rgds-compat-p3-") as tmp:
            zf.extractall(tmp)
            pkg = Path(tmp)
            elf_path = pkg / inner / "game.elf"
            recipe_path = pkg / inner / "recipe.json"
            if elf_path.is_file():
                _assess_elf_for_target(target, elf_path, ctx, root, require_sealed=True)
            if recipe_path.is_file():
                data.setdefault("archive", {})["recipe_sha256"] = sha256_hex(recipe_path.read_bytes())
            notices = pkg / inner / "THIRD_PARTY_NOTICES.md"
            notices_text = notices.read_text(errors="replace") if notices.is_file() else ""
            target.check("notices_included", bool(notices_text.strip()),
                         f"THIRD_PARTY_NOTICES.md bytes={notices.stat().st_size if notices.is_file() else 0}")
            target.check("notices_have_license_sections",
                         all(k in notices_text for k in ("libultraship", "Miyoo", "DejaVu", "Branding and screenshots")),
                         "core notice sections present", warn=True)
            pkg_license = pkg / inner / "LICENSE"
            data["license_included"] = pkg_license.is_file()
            if not pkg_license.is_file():
                target.check("license_file_included", False,
                             "Phase 3 package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6)",
                             warn=True)
    data["safety"] = {
        "suspicious_names": suspicious_names,
        "suspicious_extensions": suspicious_suffix,
        "rom_magic_hits": rom_hits[:10],
        "credential_hits": secret_hits[:10],
        "art_or_capture_members": [r for r in actual_files if r.lower().endswith((".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"))],
    }
    target.check("no_rom_or_retail_payload_members", not suspicious_suffix and not rom_hits,
                 f"suspicious_extensions={suspicious_suffix} rom_magic={rom_hits[:3]}")
    target.check("no_saves_cache_or_credentials", not suspicious_names and not secret_hits,
                 f"names={suspicious_names[:5]} creds={secret_hits[:5]}")
    target.check("no_art_or_captures_in_package", not data["safety"]["art_or_capture_members"],
                 f"images={data['safety']['art_or_capture_members']}")
    data["archive"] = {
        "kind": "zip", "sha256": sha256_file(zip_path), "bytes": zip_path.stat().st_size,
        "file_count": len(actual_files), "dir_count": len(actual_dirs),
        "paths_with_spaces": sorted(r for r in actual_files if " " in r),
        "profile_layout": "phase3", "verified": verified,
    }
    data["closure"] = {
        "expected_files": sorted(actual_files), "actual_files": sorted(actual_files),
        "expected_dirs": sorted(actual_dirs), "actual_dirs": sorted(actual_dirs),
        "prep_modules": sum(1 for n in actual_files if "/prep/" in n), "missing": [], "unexpected": [],
    }


def audit_package_zip(target: AuditResult, zip_path: Path, ctx: dict | None, root: Path):
    if _is_phase3_zip(zip_path):
        audit_phase3_zip(target, zip_path, ctx, root)
        return
    data = target.data
    files, dirs, sources, prep, optional = expected_members(root)
    archive_info = {"kind": "zip", "sha256": sha256_file(zip_path), "bytes": zip_path.stat().st_size}
    seen_files, seen_dirs = set(), set()
    actual_files, actual_dirs = [], []
    suspicious_names, suspicious_suffix, rom_hits, secret_hits = [], [], [], []
    issues = []
    try:
        with zipfile.ZipFile(zip_path) as zf:
            crc = zf.testzip()
            target.check("zip_crc", crc is None, f"first bad member={crc}" if crc else "all CRCs valid")
            members = zf.infolist()
            archive_info["members"] = len(members)
            for entry in members:
                raw = entry.orig_filename
                if raw != entry.filename or entry.flag_bits & 1:
                    issues.append(f"invalid or encrypted ZIP member: {raw!r}")
                if raw.startswith("/") or "\\" in raw or "\0" in raw or any(p == ".." for p in raw.split("/")):
                    issues.append(f"unsafe ZIP path: {raw!r}")
                is_dir = entry.is_dir()
                mode_bits = (entry.external_attr >> 16) & 0xFFFF
                ftype = stat.S_IFMT(mode_bits)
                name = raw[:-1] if is_dir else raw
                if is_dir:
                    actual_dirs.append(name)
                    if name in dirs:
                        seen_dirs.add(name)
                    else:
                        issues.append(f"unexpected directory: {name!r}")
                    if entry.file_size != 0:
                        issues.append(f"non-empty directory entry: {name!r}")
                    if name in actual_dirs[:-1]:
                        issues.append(f"duplicate directory: {name!r}")
                else:
                    actual_files.append(name)
                    if name in files or name in optional:
                        seen_files.add(name)
                    else:
                        issues.append(f"unexpected member: {name!r}")
                    if name in actual_files[:-1]:
                        issues.append(f"duplicate member: {name!r}")
                    _scan_member_name(name, suspicious_names, suspicious_suffix)
                    content = zf.read(entry)
                    _scan_bytes(content, name, rom_hits, secret_hits)
                    if mode_bits:
                        if ftype not in (0, stat.S_IFREG):
                            issues.append(f"wrong ZIP file type for {name!r}: {oct(ftype)}")
                        perm = stat.S_IMODE(mode_bits)
                        expected = 0o755 if name in (LAUNCHER, ROOT_DIR + "/game.elf") else 0o644
                        if perm != expected:
                            issues.append(f"unexpected permissions {oct(perm)} for {name!r} (expected {oct(expected)})")
                    else:
                        target.note(f"ZIP member {name!r} has no Unix permission metadata", warning=True)
                    if name in sources and sources[name].is_file():
                        if content != sources[name].read_bytes():
                            issues.append(f"reviewed source bytes differ: {name}")
                    if name == ROOT_DIR + "/LICENSE":
                        if name in optional and content != optional[name].read_bytes():
                            issues.append("packaged LICENSE differs from reviewed LICENSE")
                        data["license_included"] = True
                if name in actual_files[:-1] or name in actual_dirs[:-1]:
                    pass
            missing = sorted(files - seen_files)
            if missing:
                issues.append(f"missing members: {missing}")
            missing_dirs = sorted(dirs - seen_dirs)
            if missing_dirs:
                issues.append(f"missing directories: {missing_dirs}")
            target.check("zip_exact_closure", not issues, "; ".join(issues[:10]))
            target.check("paths_with_spaces_expected", sorted(r for r in actual_files if " " in r) == [LAUNCHER],
                         f"paths={sorted(r for r in actual_files if ' ' in r)}")
            # Extract to an isolated temporary tree for ELF/recipe checks.
            with tempfile.TemporaryDirectory(prefix="rgds-compat-audit-") as tmp:
                zf.extractall(tmp)
                pkg = Path(tmp)
                elf_path = pkg / ROOT_DIR / "game.elf"
                recipe_path = pkg / ROOT_DIR / "recipe.json"
                if elf_path.is_file():
                    _assess_elf_for_target(target, elf_path, ctx, root, require_sealed=True)
                if recipe_path.is_file():
                    data.setdefault("archive", {})["recipe_sha256"] = sha256_hex(recipe_path.read_bytes())
                notices = pkg / ROOT_DIR / "THIRD_PARTY_NOTICES.md"
                notices_text = notices.read_text(errors="replace") if notices.is_file() else ""
                target.check("notices_included", bool(notices_text.strip()),
                             f"THIRD_PARTY_NOTICES.md bytes={notices.stat().st_size if notices.is_file() else 0}")
                target.check("notices_have_license_sections",
                             all(k in notices_text for k in ("libultraship", "Miyoo", "DejaVu", "Branding and screenshots")),
                             "core notice sections present", warn=True)
                launcher = pkg / LAUNCHER
                if launcher.is_file():
                    text = launcher.read_text(errors="replace")
                    quoted = 'dirname -- "$0"' in text or 'dirname "${BASH_SOURCE[0]}"' in text
                    target.check("launcher_handles_path_with_spaces", quoted,
                                 "uses quoted dirname of $0" if quoted else "could not confirm quoting")
                # Content scan of extracted files (same as archive scan; catches modes not needed)
            if "license_included" not in data:
                target.check("license_file_included", False,
                             "package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6)",
                             warn=True)
                data["license_included"] = False
            data["safety"] = {
                "suspicious_names": suspicious_names,
                "suspicious_extensions": suspicious_suffix,
                "rom_magic_hits": rom_hits[:10],
                "credential_hits": secret_hits[:10],
                "art_or_capture_members": [r for r in actual_files if r.lower().endswith((".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"))],
            }
            target.check("no_rom_or_retail_payload_members", not suspicious_suffix and not rom_hits,
                         f"suspicious_extensions={suspicious_suffix} rom_magic={rom_hits[:3]}")
            target.check("no_saves_cache_or_credentials", not suspicious_names and not secret_hits,
                         f"names={suspicious_names[:5]} creds={secret_hits[:5]}")
            target.check("no_art_or_captures_in_package", not data["safety"]["art_or_capture_members"],
                         f"images={data['safety']['art_or_capture_members']}")
            archive_info.update({
                "file_count": len(actual_files), "dir_count": len(actual_dirs),
                "paths_with_spaces": sorted(r for r in actual_files if " " in r),
                "prep_modules": len(prep),
                "expected_members": len(files),
                "actual_members_sample": sorted(actual_files),
            })
    except (OSError, zipfile.BadZipFile, KeyError, ValueError) as exc:
        target.check("zip_read", False, str(exc))
    data["archive"] = {**data.get("archive", {}), **archive_info}
    data["closure"] = {
        "expected_files": sorted(files), "actual_files": sorted(actual_files),
        "expected_dirs": sorted(dirs), "actual_dirs": sorted(actual_dirs),
        "prep_modules": len(prep), "missing": sorted(files - seen_files),
        "unexpected": sorted(set(actual_files) - files - set(optional)),
    }


def audit_tar(target: AuditResult, tar_path: Path):
    data = target.data
    info = {"kind": "source_tar", "sha256": sha256_file(tar_path), "bytes": tar_path.stat().st_size}
    suspicious_names, suspicious_suffix, rom_hits, secret_hits = [], [], [], []
    members, files, warnings_review = [], [], []
    try:
        with tarfile.open(tar_path, "r:*") as tf:
            members = tf.getmembers()
            info["members"] = len(members)
            for m in members:
                name = m.name
                if name.startswith("/") or ".." in Path(name).parts:
                    target.check("tar_safe_paths", False, f"unsafe path: {name}")
                if m.isfile():
                    files.append(name)
                    _scan_member_name(name, suspicious_names, suspicious_suffix)
                    if any(name.lower().endswith(x) for x in (".png", ".jpg", ".jpeg", ".webp", ".svg")):
                        warnings_review.append(f"art/capture present: {name}")
                    if "/evidence/" in name or name.startswith("evidence/"):
                        warnings_review.append(f"historical private evidence/log present: {name}")
                    if name == "LICENSE":
                        warnings_review.append("LICENSE present (186 B, not a broad redistribution grant; LIC-01)")
                    if name.startswith("contracts/romfree-") and name.endswith(".provenance.json"):
                        warnings_review.append(f"private-run-derived contract provenance present (public_release_approved=false): {name}")
                    if m.size <= 16 * 1024 * 1024:
                        try:
                            content = tf.extractfile(m).read()
                        except (KeyError, OSError):
                            content = b""
                        _scan_bytes(content, name, rom_hits, secret_hits)
        dangerous_suffix = [
            s for s in suspicious_suffix
            if not s.lower().endswith((".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".svg",
                                        ".gz", ".zip", ".tar", ".log"))
        ]
        target.check("tar_no_rom_saves_directories", not dangerous_suffix and not rom_hits,
                     f"dangerous_extensions={dangerous_suffix[:8]} rom_hits={rom_hits[:3]}")
        target.check("tar_images_and_logs_are_review_items", True,
                     f"images/logs present for G6/privacy review: "
                     f"images={sum(1 for r in warnings_review if 'art/capture' in r)}, "
                     f"evidence/logs={sum(1 for r in warnings_review if 'evidence' in r)}")
        target.check("tar_no_credentials", not secret_hits, f"hits={secret_hits[:5]}")
        target.check("tar_source_snapshot_only", False,
                     f"source snapshot contains {len(files)} files including art/captures/private logs; not a public release artifact",
                     warn=True)
        data["safety"] = {
            "suspicious_names": suspicious_names[:20],
            "suspicious_extensions": suspicious_suffix[:20],
            "rom_magic_hits": rom_hits[:5],
            "credential_hits": secret_hits[:5],
            "review_warnings": sorted(set(warnings_review))[:40],
        }
    except (OSError, tarfile.TarError) as exc:
        target.check("tar_read", False, str(exc))
    data["archive"] = info


def audit_rootfs_only(target: AuditResult, rootfs: Path, ctx: dict | None):
    # Rootfs-specific summary comes from SDK audit; keep it concise.
    data = target.data
    sdk = ctx.get("_sdk_raw") if ctx else None
    if sdk:
        data["rootfs"] = sdk.get("rootfs")
        rootfs_info = sdk.get("rootfs") or {}
        target.check("rootfs_has_versions", all((rootfs_info.get("metadata") or {}).get(k) for k in ("version", "board")),
                     f"metadata={rootfs_info.get('metadata')}", warn=True)
        for lib in rootfs_info.get("libs", []):
            target.check(f"dso_aarch64:{lib['name']}", bool(lib.get("aarch64")),
                         f"soname={lib.get('soname')} needed={lib.get('needed')}")
        target.check("rootfs_subset_complete", bool(rootfs_info.get("complete_subset_for_runtime")),
                     f"missing={rootfs_info.get('missing_expected_sonames')} needed_missing={(rootfs_info.get('needed_resolution') or {}).get('missing')}",
                     warn=True)
    else:
        target.check("rootfs_analysis", False, "no --sdk context supplied", warn=True)


# ---------------------------------------------------------------------------
# Context assembly
# ---------------------------------------------------------------------------

def build_sdk_context(sdk: Path):
    raw = audit_sdk(sdk)
    ctx = {"_sdk_raw": raw}
    # Attach raw export sets privately for symbol checks (not serialized in output).
    sdl_exports = set()
    sysroot_exports = set()
    try:
        rootfs = sdk.resolve() / "rootfs"
        for name in ("usr/lib/libSDL2-2.0.so.0", "lib/libSDL2-2.0.so.0"):
            p = rootfs / name
            if p.exists():
                e = _light_elf(p.read_bytes())
                sdl_exports |= set(e.get("_exports", []))
        tc = sdk.resolve() / "toolchain"
        if tc.is_dir():
            for dpat in ("*/sysroot/lib", "*/sysroot/usr/lib", "sysroot/lib", "sysroot/usr/lib"):
                for d in tc.glob(dpat):
                    for libname in ("libc.so.6", "libm.so.6", "ld-linux-aarch64.so.1", "libdl.so.2", "libpthread.so.0"):
                        p = d / libname
                        if p.is_file():
                            e = _light_elf(p.read_bytes())
                            sysroot_exports |= set(e.get("_exports", []))
    except (OSError, ValueError):
        pass
    raw["_sdl_exports"] = sdl_exports
    raw["_sysroot_exports"] = sysroot_exports
    raw["objdump_path"] = None
    gcc = _find_gcc(sdk.resolve() / "toolchain")
    if gcc:
        objdump = gcc.parent / gcc.name.replace("gcc", "objdump")
        if objdump.is_file():
            raw["objdump_path"] = str(objdump)
    # Public SDK summary excludes private export sets
    public = {k: v for k, v in raw.items() if not k.startswith("_")}
    ctx["public"] = public
    return ctx


# ---------------------------------------------------------------------------
# Markdown rendering
# ---------------------------------------------------------------------------

def render_markdown(report: dict) -> str:
    lines = []
    lines.append("# Static compatibility audit")
    lines.append("")
    lines.append(f"- Status: **{report['status']}**")
    lines.append(f"- Tool: `tools/phase3/audit_compat.py` (stdlib-only; readelf/file/nm/objdump cross-checks when present)")
    lines.append(f"- Targets: {len(report['targets'])}")
    if report.get("errors"):
        lines.append("- Errors: " + "; ".join(report["errors"]))
    if report.get("warnings"):
        lines.append("- Warnings: " + "; ".join(report["warnings"][:10]))
    lines.append("")
    sdk = report.get("sdk")
    if sdk:
        lines.append("## SDK / rootfs")
        lines.append("")
        lines.append(f"- Path: `{sdk.get('path')}`")
        tc = sdk.get("toolchain") or {}
        lines.append(f"- Toolchain: `{tc.get('gcc_version','?')}`; target `{tc.get('target','?')}`")
        gl = sdk.get("glibc") or {}
        av = gl.get("available") or {}
        lines.append(f"- glibc available: `{av.get('max_glibc')}` release `{av.get('release')}` via **{av.get('source')}**")
        rfs = sdk.get("rootfs") or {}
        lines.append(f"- Rootfs metadata: `{rfs.get('metadata')}`; libs={len(rfs.get('libs', []))}")
        lines.append(f"- Rootfs missing expected SONAMEs: `{rfs.get('missing_expected_sonames')}`")
        lines.append(f"- Rootfs needed resolution: missing=`{(rfs.get('needed_resolution') or {}).get('missing')}`")
        lines.append(f"- Versions: `{sdk.get('versions')}`")
        lines.append("")
        lines.append("| Rootfs library | Type | SONAME | NEEDED | AArch64 |")
        lines.append("|---|---|---|---|---|")
        for lib in rfs.get("libs", []):
            needed = ", ".join(lib.get("needed", [])) or "—"
            lines.append(f"| `{lib.get('name')}` | {lib.get('type')} | `{lib.get('soname')}` | {needed} | {lib.get('aarch64')} |")
        lines.append("")
    for t in report["targets"]:
        lines.append(f"## {t['kind']}: `{t.get('path')}`")
        lines.append("")
        lines.append(f"- Status: **{t['status']}** ({t.get('role')})")
        if t.get("errors"):
            lines.append("- Errors: " + "; ".join(t["errors"][:12]))
        if t.get("warnings"):
            lines.append("- Warnings: " + "; ".join(t["warnings"][:12]))
        lines.append("")
        if t.get("errors") or t.get("warnings") or t.get("checks"):
            lines.append("| Check | Status | Detail |")
            lines.append("|---|---|---|")
            for c in t.get("checks", []):
                detail = str(c.get("detail", "")).replace("|", "\\|").replace("\n", " ")
                if len(detail) > 240:
                    detail = detail[:237] + "..."
                lines.append(f"| `{c['name']}` | {c['status']} | {detail} |")
            lines.append("")
        if t.get("elf"):
            e = t["elf"]
            ed = e.get("elf", {})
            lines.append("### ELF")
            lines.append("")
            lines.append(f"- SHA-256: `{e.get('sha256')}`; bytes={e.get('bytes')}")
            lines.append(f"- {ed.get('class')} {ed.get('endian')} {ed.get('type')} {ed.get('machine')}; entry={ed.get('entry')}; flags={ed.get('flags')}")
            lines.append(f"- Interpreter: `{ed.get('interpreter')}`; NEEDED: `{ed.get('needed')}`")
            lines.append(f"- RPATH/RUNPATH: `{ed.get('rpath')}` / `{ed.get('runpath')}`; bind_now={ed.get('bind_now')} relro={ed.get('gnu_relro')}")
            lines.append(f"- Comment: `{ed.get('comment')}`; debug sections: `{ed.get('debug_sections')}`")
            gl = e.get("glibc", {})
            lines.append(f"- GLIBC required max: `{gl.get('max_glibc')}`; checked against `{gl.get('checked_against')}` ok={gl.get('ok')}")
            sym = e.get("symbols", {})
            lines.append(f"- Dynamic symbols: exports={sym.get('defined_exports')} undefined={sym.get('undefined_total')} strong={sym.get('strong_undefined')} SDL_imports={sym.get('sdl_imports')}; SDL missing={sym.get('sdl_missing_in_rootfs_libSDL2')}; strong missing={sym.get('strong_missing_in_sdk')}")
            hp = e.get("host_paths", {})
            lines.append(f"- Host paths: total={hp.get('total')} alloc={hp.get('allocated_total')} debug={hp.get('debug_total')} sections={hp.get('by_section')}")
            arch = e.get("arch", {})
            lines.append(f"- Cortex-A55 compatibility: {arch.get('cortex_a55_compatible')} ({arch.get('basis')})")
            tools = e.get("tools") or {}
            if tools.get("file"):
                lines.append(f"- `file`: {tools['file'].get('output')}")
            if tools.get("readelf"):
                lines.append(f"- `readelf`: {tools['readelf'].get('version')}; needed cross-check ok")
            if tools.get("objdump"):
                lines.append(f"- `objdump`: {tools['objdump'].get('version')} -> {tools['objdump'].get('aarch64_recognized')}")
            lines.append("")
        if t.get("recipe"):
            r = t["recipe"]
            lines.append("### Recipe / sealed layout")
            lines.append("")
            lines.append(f"- format={r.get('format')} unresolved={r.get('unresolved')} ranges={r.get('ranges')} overlay_spans={r.get('overlay_spans')} runtime_sha256={r.get('runtime_sha256')}")
            lines.append(f"- reference_contract_sha256={r.get('reference_contract_sha256')} public_release_approved={r.get('provenance_public_release_approved')}")
            lines.append("")
        if t.get("archive"):
            a = t["archive"]
            lines.append("### Archive")
            lines.append("")
            lines.append(f"- sha256={a.get('sha256')} bytes={a.get('bytes')} members={a.get('members')} files={a.get('file_count')} dirs={a.get('dir_count')}")
            lines.append(f"- paths with spaces: `{a.get('paths_with_spaces')}`; license_included={t.get('license_included')}")
            if t.get("closure"):
                c = t["closure"]
                lines.append(f"- closure: expected={len(c.get('expected_files', []))} prep_modules={c.get('prep_modules')} missing={c.get('missing')} unexpected={c.get('unexpected')}")
            if t.get("safety"):
                lines.append(f"- safety: suspicious_extensions={t['safety'].get('suspicious_extensions')} rom_magic={t['safety'].get('rom_magic_hits')} credentials={t['safety'].get('credential_hits')} art={t['safety'].get('art_or_capture_members')}")
                if t["safety"].get("review_warnings"):
                    lines.append(f"- review warnings: {t['safety']['review_warnings'][:8]}")
            lines.append("")
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def audit_one(path: Path, ctx: dict | None, root: Path, role_override: str | None = None):
    if path.is_dir():
        has_pkg = (path / ROOT_DIR).is_dir() or (path / LAUNCHER).is_file()
        if has_pkg:
            t = AuditResult("package_dir", path, "distributable")
            audit_package_dir(t, path, ctx, root)
            return t.finalize()
        if (path / "usr").is_dir() or (path / "etc").is_dir():
            t = AuditResult("rootfs_dir", path, "internal")
            audit_rootfs_only(t, path, ctx)
            return t.finalize()
        t = AuditResult("directory", path, "internal")
        t.check("target_recognized", False, "directory is neither a Ports package nor a rootfs subset")
        return t.finalize()
    if not path.exists():
        t = AuditResult("missing", path, "internal")
        t.check("path_exists", False, "path does not exist")
        return t.finalize()
    if zipfile.is_zipfile(path) or path.suffix.lower() == ".zip":
        t = AuditResult("package_zip", path, "distributable")
        audit_package_zip(t, path, ctx, root)
        return t.finalize()
    with open(path, "rb") as f:
        head = f.read(8)
    if head[:4] == b"\x7fELF":
        role = role_override or "internal"
        t = AuditResult("elf", path, role)
        data = path.read_bytes()
        sdk_public = ctx.get("public") if ctx else None
        elf_res, elf_obj = analyze_elf(t, data, path, role, sdk_public, require_sealed=False)
        merge_elf_result(t, elf_res)
        t.data["elf"] = elf_res
        if ctx and elf_obj is not None:
            sdk = ctx.get("_sdk_raw") or {}
            sdl_exports = sdk.get("_sdl_exports", set())
            sysroot_exports = sdk.get("_sysroot_exports", set())
            all_exports = sdl_exports | sysroot_exports
            symbols = elf_obj.symbols(SHT_DYNSYM)
            undef_all = {s["name"] for s in symbols if s["shndx"] == 0 and s["name"]}
            strong = {s["name"] for s in symbols if s["shndx"] == 0 and s["bind"] == 1 and s["name"]}
            weak = {s["name"] for s in symbols if s["shndx"] == 0 and s["bind"] == 2 and s["name"]}
            sdl_imports = {n for n in undef_all if n.startswith("SDL_")}
            sdl_missing = sorted(sdl_imports - sdl_exports)
            strong_missing = sorted(strong - all_exports)
            weak_missing = sorted(weak - all_exports)
            t.check("sdl_symbols_exported_by_rootfs_libSDL2", not sdl_missing,
                    f"imports={len(sdl_imports)} rootfs_exports={len(sdl_exports)} missing={sdl_missing[:10]}")
            t.check("strong_symbols_resolve_in_sdk", not strong_missing,
                    f"strong_undefined={len(strong)} missing={strong_missing[:10]}")
            t.check("weak_symbols_optional", True,
                    f"weak_missing(optional)={weak_missing[:10]}")
            elf_res["symbols"].update({
                "sdl_missing_in_rootfs_libSDL2": sdl_missing,
                "strong_missing_in_sdk": strong_missing,
                "weak_missing_in_sdk": weak_missing,
                "sdk_checked": True,
            })
            # Glibc needs compute against SDK (analyze_elf only had per-Elf data unless ctx passed via symbol lookup).
            glibc_versions = elf_res["glibc"]["glibc_versions"]
            avail = (ctx.get("public", {}).get("glibc") or {}).get("available")
            if avail and avail.get("max_glibc"):
                av = version_tuple(avail["max_glibc"].replace("GLIBC_", ""))
                ok = all(version_tuple(v.replace("GLIBC_", "")) <= av for v in glibc_versions)
                t.check("glibc_requirements_satisfied", ok,
                        f"required max={elf_res['glibc']['max_glibc']} <= available {avail['max_glibc']} ({avail['source']})")
                elf_res["glibc"].update({"checked_against": avail["source"], "ok": ok})
        return t.finalize()
    if path.suffix.lower() in (".tar.gz", ".tgz", ".tar") or tarfile.is_tarfile(path):
        t = AuditResult("source_tar", path, "internal")
        audit_tar(t, path)
        return t.finalize()
    t = AuditResult("unknown", path, "internal")
    t.check("target_recognized", False, "unrecognized target type (expected ELF, ZIP, package dir or tarball)")
    return t.finalize()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("targets", nargs="+", type=Path, help="ELF file, package ZIP, package/tree dir, rootfs dir or source tarball")
    ap.add_argument("--sdk", type=Path, help="SDK root containing toolchain/ and rootfs/ (e.g. oot-rgds-phase3/sdk)")
    ap.add_argument("--root", type=Path, default=ROOT, help="reviewed repository root (defaults to the worktree holding this tool)")
    ap.add_argument("--role", choices=("internal", "distributable"), help="override role for raw ELF targets")
    ap.add_argument("--json-out", type=Path)
    ap.add_argument("--md-out", type=Path)
    args = ap.parse_args()
    root = args.root.resolve()
    ctx = build_sdk_context(args.sdk) if args.sdk else None
    report = {
        "tool": "tools/phase3/audit_compat.py",
        "version": 1,
        "sdk": ctx["public"] if ctx else None,
        "targets": [],
        "errors": [],
        "warnings": [],
    }
    for target in args.targets:
        res = audit_one(target, ctx, root, args.role)
        report["targets"].append(res)
        for e in res.get("errors", []):
            report["errors"].append(f"{target}: {e}")
        for w in res.get("warnings", []):
            report["warnings"].append(f"{target}: {w}")
    if report["errors"]:
        report["status"] = "fail"
    elif report["warnings"]:
        report["status"] = "warn"
    else:
        report["status"] = "pass"
    # Serialize without private SDK export sets.
    if ctx:
        public = ctx["public"]
        report["sdk"] = public
    json_text = json.dumps(report, indent=2, sort_keys=True, ensure_ascii=False)
    md_text = render_markdown(report)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json_text + "\n")
    if args.md_out:
        args.md_out.parent.mkdir(parents=True, exist_ok=True)
        args.md_out.write_text(md_text)
    if not args.json_out and not args.md_out:
        sys.stdout.write(md_text)
    else:
        summary = f"audit_compat: {report['status']} ({len(report['targets'])} target(s)); JSON={args.json_out} MD={args.md_out}"
        print(summary, file=sys.stderr)
    return 0 if report["status"] != "fail" else 1


if __name__ == "__main__":
    raise SystemExit(main())
