#!/usr/bin/env python3
"""Seed Phase 3 experimental saves/config from a stable install, safely.

The stable installation (`ports/oot-rgds-plus/oot-rgds-native`) is opened
read-only. The experimental tree (`ports/oot-rgds-plus-1024-phase3/oot-rgds-native`)
is separate. Import happens only when the experimental tree has no save or
config state yet. Each copied file is written to a same-directory temporary,
hash-verified, fsynced and atomically published. On failure, files created by
this run are rolled back and the stable tree remains untouched.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile
import time

STABLE_ROOT = "oot-rgds-plus"
EXPERIMENTAL_ROOT = "oot-rgds-plus-1024-phase3"
MAX_CONFIG_BYTES = 1024 * 1024
MAX_SAVE_BYTES = 1024 * 1024

# (relative source under stable oot-rgds-native, relative target under experimental)
TRANSFER = [
    ("oot-native.sram", "oot-native.sram"),
    ("saves/oot-native.sram", "saves/oot-native.sram"),
    ("saves/oot-native.sram.bak.1", "saves/oot-native.sram.bak.1"),
    ("saves/oot-native.sram.bak.2", "saves/oot-native.sram.bak.2"),
    ("saves/oot-native.sram.bak.3", "saves/oot-native.sram.bak.3"),
    ("oot-native.sram.bak", "saves/oot-native.sram.bak.1"),
    ("config/options.txt", "config/options.txt"),
]


def _fsync_dir(directory):
    try:
        fd = os.open(str(directory), os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
    except OSError:
        return
    try:
        os.fsync(fd)
    except OSError:
        pass
    finally:
        os.close(fd)


def _regular(path, limit):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    if not stat.S_ISREG(info.st_mode) or info.st_size > limit:
        return False
    return True


def _sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _atomic_copy(src, dst, created):
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.parent.is_dir() or dst.parent.is_symlink():
        raise OSError(f"unsafe destination directory: {dst.parent}")
    if os.path.lexists(dst):
        raise FileExistsError(f"destination already exists: {dst}")
    fd, tmp_name = tempfile.mkstemp(prefix=f".p3-seed-{dst.name}-", dir=dst.parent)
    tmp = Path(tmp_name)
    try:
        with os.fdopen(fd, "wb") as out, src.open("rb") as inp:
            while True:
                chunk = inp.read(1024 * 1024)
                if not chunk:
                    break
                out.write(chunk)
            out.flush()
            os.fsync(out.fileno())
        if src.stat().st_size != tmp.stat().st_size or _sha256(src) != _sha256(tmp):
            raise OSError(f"copy verification mismatch: {dst.name}")
        os.replace(tmp, dst)
        created.append(dst)
        _fsync_dir(dst.parent)
    finally:
        if os.path.lexists(tmp):
            tmp.unlink()


def has_experimental_state(data):
    for rel in ("oot-native.sram", "saves/oot-native.sram", "config/options.txt"):
        if os.path.lexists(data / rel):
            return True
    return False


def seed(ports, root=None, data=None):
    ports = Path(ports)
    root = Path(root) if root is not None else ports / EXPERIMENTAL_ROOT
    data = Path(data) if data is not None else root / "oot-rgds-native"
    stable = ports / STABLE_ROOT / "oot-rgds-native"
    if root.is_symlink() or data.is_symlink():
        raise ValueError("refusing symlinked experimental root/data directory")
    try:
        if root.resolve() == (ports / STABLE_ROOT).resolve():
            raise ValueError("experimental root aliases stable installation")
        if stable.exists() and data.exists() and data.resolve() == stable.resolve():
            raise ValueError("experimental data aliases stable data directory")
    except OSError:
        pass
    if not stable.is_dir() or stable.is_symlink():
        print("[phase3-coexist] no stable installation data; starting fresh experimental tree", flush=True)
        return {"status": "no-stable", "created": []}
    if not data.is_dir():
        data.mkdir(parents=True, exist_ok=True)
    for sub in ("saves", "config"):
        d = data / sub
        if d.is_symlink() or (d.exists() and not d.is_dir()):
            raise ValueError(f"unsafe experimental directory: {sub}")
    if has_experimental_state(data):
        print("[phase3-coexist] experimental save/config state present; stable tree untouched and no import performed", flush=True)
        return {"status": "existing", "created": []}
    planned = []
    seen_targets = set()
    for src_rel, dst_rel in TRANSFER:
        src = stable / src_rel
        dst = data / dst_rel
        limit = MAX_CONFIG_BYTES if src_rel.startswith("config/") else MAX_SAVE_BYTES
        if dst_rel in seen_targets:
            continue
        if not _regular(src, limit) or src.is_symlink():
            continue
        # Legacy `oot-native.sram.bak` maps to bak.1 only if canonical bak.1 absent.
        planned.append((src_rel, src, dst))
        seen_targets.add(dst_rel)
    if not planned:
        print("[phase3-coexist] stable tree has no regular saves/config to seed; experimental tree empty", flush=True)
        return {"status": "no-inputs", "created": []}
    created = []
    manifest = {"schema": 1, "created_at": int(time.time()), "stable_root": STABLE_ROOT,
                "experimental_root": EXPERIMENTAL_ROOT, "files": []}
    try:
        for src_rel, src, dst in planned:
            _atomic_copy(src, dst, created)
            digest = _sha256(dst)
            manifest["files"].append({"source": f"oot-rgds-native/{src_rel}",
                                       "target": dst.relative_to(data).as_posix(),
                                       "sha256": digest, "bytes": dst.stat().st_size})
        manifest_path = data / "phase3-seed-manifest.json"
        fd, tmp_name = tempfile.mkstemp(prefix=".p3-seed-manifest-", dir=data)
        tmp = Path(tmp_name)
        try:
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                json.dump(manifest, f, indent=2, sort_keys=True)
                f.write("\n")
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, manifest_path)
            _fsync_dir(data)
        finally:
            if os.path.lexists(tmp):
                tmp.unlink()
    except BaseException as exc:
        # Roll back only entries created by this run. The stable tree was never written.
        for path in reversed(created):
            try:
                path.unlink()
            except OSError:
                pass
            _fsync_dir(path.parent)
        print(f"[phase3-coexist] import failed and rolled back: {exc}", flush=True)
        raise
    print(f"[phase3-coexist] imported {len(created)} save/config files into experimental tree; stable tree untouched", flush=True)
    return {"status": "imported", "created": [p.relative_to(data).as_posix() for p in created]}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--ports", type=Path, required=True)
    p.add_argument("--root", type=Path)
    p.add_argument("--data", type=Path)
    a = p.parse_args()
    try:
        seed(a.ports, a.root, a.data)
    except (OSError, ValueError) as exc:
        print(f"[phase3-coexist] refused: {exc}", flush=True)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
