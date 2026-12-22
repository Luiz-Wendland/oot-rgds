#!/usr/bin/env python3
"""Storage layout, migration, save backups, log rotation, and preflight checks."""
import ctypes
import errno
import fcntl
import functools
import stat
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile

from check_rom import DECOMPRESSED, RETAIL
from native_local_output import cleanup_stale_temps_locked

SRAM_FILE = "oot-native.sram"
SRAM_BYTES = 0x8000
SRAM_BAK = "oot-native.sram.bak"
OPTIONS_FILE = "options.txt"
DECOMPRESSED_FILE = "baserom-decompressed.z64"
BUNDLE_FILE = "external-data.bin"
PREP_MARKER = ".prep-in-progress"
MAX_SAVE_BACKUPS = 3
MAX_LOG_BYTES = 262_144
MAX_LOG_FILES = 3


class PrepError(Exception):
    """Typed preparation error for specific user-facing diagnostics."""

    def __init__(self, code, title, line1, line2=""):
        super().__init__(f"{code}: {line1} {line2}".strip())
        self.code = code
        self.title = title
        self.line1 = line1
        self.line2 = line2


def layout_paths(data_dir):
    """Return structured subdirectories under oot-rgds-native/."""
    data_dir = Path(data_dir)
    return {
        "data": data_dir,
        "cache": data_dir / "cache",
        "saves": data_dir / "saves",
        "config": data_dir / "config",
        "logs": data_dir / "logs",
    }


def ensure_layout(data_dir):
    """Create structured subdirectories and verify writeability."""
    paths = layout_paths(data_dir)
    for key in ("data", "cache", "saves", "config", "logs"):
        try:
            paths[key].mkdir(parents=True, exist_ok=True)
        except OSError as exc:
            raise _classify_os_error(exc, f"DIRECTORY {paths[key].name.upper()}") from exc
    return paths


def _classify_os_error(exc, context):
    if exc.errno == errno.ENOSPC:
        return PrepError("LOW_SPACE", "LOW DISK SPACE", f"NO SPACE LEFT FOR {context}", "FREE AT LEAST 120 MIB AND RETRY")
    if exc.errno in (errno.EACCES, errno.EPERM, errno.EROFS):
        return PrepError("PERMISSION_ERROR", "STORAGE PERMISSION ERROR", f"CANNOT WRITE {context}", "CHECK SD CARD LOCK OR PERMISSIONS")
    return PrepError("IO_ERROR", "STORAGE READ/WRITE ERROR", f"I/O ERROR ON {context}", str(exc).upper()[:44])


def _sync_directory(directory):
    """Confirm directory-entry durability; a failed sync is an uncertain commit."""
    fd = os.open(directory, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def _stage_copy(src, dst):
    """Write, sync, and verify a same-directory temporary without publishing it."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    h_src = hashlib.sha256()
    fd, tmp_name = tempfile.mkstemp(prefix=f".rgds-migrate-{dst.name}-", dir=dst.parent)
    tmp_path = Path(tmp_name)
    try:
        with os.fdopen(fd, "wb") as fout, src.open("rb") as fin:
            while True:
                chunk = fin.read(1024 * 1024)
                if not chunk:
                    break
                h_src.update(chunk)
                fout.write(chunk)
            fout.flush()
            os.fsync(fout.fileno())
        h_dst = hashlib.sha256()
        with tmp_path.open("rb") as fchk:
            while True:
                chunk = fchk.read(1024 * 1024)
                if not chunk:
                    break
                h_dst.update(chunk)
        if h_src.digest() != h_dst.digest():
            raise OSError(errno.EIO, "migration verification mismatch")
        return tmp_path
    except BaseException:
        try:
            tmp_path.unlink()
        except OSError:
            pass
        raise


def _publish_staged(tmp_path, dst):
    """Atomically publish a verified temp and sync its directory."""
    try:
        os.replace(tmp_path, dst)
        # A successful rename without this sync is visible, not confirmed durable.
        _sync_directory(dst.parent)
    finally:
        if tmp_path.exists():
            try:
                tmp_path.unlink()
            except OSError:
                pass


def _copy_atomic_verified(src, dst):
    """Copy src to dst atomically with byte-length, hash, and directory sync."""
    tmp_path = _stage_copy(src, dst)
    _publish_staged(tmp_path, dst)


def _migrate_file(src, dst, remove_src=True):
    """Safely migrate a legacy file to its structured directory."""
    if not src.is_file() or dst.exists():
        return False
    _copy_atomic_verified(src, dst)
    if remove_src:
        # The destination directory itself may have just been created.
        _sync_directory(dst.parent.parent)
        src.unlink()
        _sync_directory(src.parent)
    return True


def _locked_storage(operation):
    """Share the game's stable lock inode; never race a native commit."""
    @functools.wraps(operation)
    def locked(data_dir, **kwargs):
        data = Path(data_dir)
        data.mkdir(parents=True, exist_ok=True)
        fd = os.open(data / ".oot-native.sram.lock",
                     os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            return operation(data, **kwargs)
        finally:
            os.close(fd)
    return locked


def _image_exists(path):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    if not stat.S_ISREG(info.st_mode) or info.st_size != SRAM_BYTES:
        raise ValueError(f"Invalid SRAM image: {path.name}")
    return True


def _live_image(data, allow_recovery=True):
    try:
        return _image_exists(data / SRAM_FILE)
    except ValueError:
        # The native loader owns recovery. Never rotate a damaged primary.
        if allow_recovery and _image_exists(data / SRAM_BAK):
            return False
        raise


@_locked_storage
def migrate_legacy_layout(data_dir):
    """Migrate flat oot-rgds-native/ files into cache/, saves/, config/, logs/."""
    paths = ensure_layout(data_dir)
    data = paths["data"]
    migrated = []

    # Cache files (regenerable, safe to move after copy+verify)
    if _migrate_file(data / DECOMPRESSED_FILE, paths["cache"] / DECOMPRESSED_FILE):
        migrated.append(DECOMPRESSED_FILE)
    if _migrate_file(data / BUNDLE_FILE, paths["cache"] / BUNDLE_FILE):
        migrated.append(BUNDLE_FILE)

    # Config file (never delete if destination failed)
    if _migrate_file(data / OPTIONS_FILE, paths["config"] / OPTIONS_FILE):
        migrated.append(OPTIONS_FILE)

    # Permanent saves: keep canonical copy in saves/ and working copy in data/ if needed
    legacy_sram = data / SRAM_FILE
    saved_sram = paths["saves"] / SRAM_FILE
    if _live_image(data) and not _image_exists(saved_sram):
        _copy_atomic_verified(legacy_sram, saved_sram)
        migrated.append(SRAM_FILE)
    elif not os.path.lexists(legacy_sram) and _image_exists(saved_sram):
        _copy_atomic_verified(saved_sram, legacy_sram)

    legacy_bak = data / SRAM_BAK
    if not (paths["saves"] / f"{SRAM_FILE}.bak.1").exists() and _image_exists(legacy_bak):
        _copy_atomic_verified(legacy_bak, paths["saves"] / f"{SRAM_FILE}.bak.1")
        migrated.append(SRAM_BAK)

    # Prune old flat launch.log.* files into bounded logs/
    old_logs = sorted(data.glob("launch.log*"), key=lambda p: p.stat().st_mtime, reverse=True)
    for idx, old_log in enumerate(old_logs):
        if old_log.is_file():
            if idx == 0 and not (paths["logs"] / "launch.log").exists():
                try:
                    _copy_atomic_verified(old_log, paths["logs"] / "launch.log")
                except OSError:
                    pass
            try:
                old_log.unlink()
            except OSError:
                pass
    rotate_logs(paths["logs"])
    return migrated


@_locked_storage
def sync_saves_and_rotate_backups(data_dir, *, allow_recovery=True):
    """Sync active SRAM into saves/ and keep rotating backups when content changes."""
    paths = ensure_layout(data_dir)
    live = paths["data"] / SRAM_FILE
    canonical = paths["saves"] / SRAM_FILE
    if not _live_image(paths["data"], allow_recovery):
        if not os.path.lexists(live) and _image_exists(canonical):
            _copy_atomic_verified(canonical, live)
        return False

    live_bytes = live.read_bytes()
    canonical_exists = _image_exists(canonical)
    if canonical_exists and canonical.read_bytes() == live_bytes:
        # A previous run may have published the file but failed its directory sync.
        _sync_directory(canonical.parent)
        return False

    backup_paths = [paths["saves"] / f"{SRAM_FILE}.bak.{i}"
                    for i in range(1, MAX_SAVE_BACKUPS + 1)]
    # Publish oldest first. An interrupted shift leaves adjacent duplicates
    # (e.g. A,A,B); collapse those on retry so B is not rotated out twice.
    history = []
    if canonical_exists:
        for src in [canonical, *backup_paths]:
            if not _image_exists(src):
                continue
            content = src.read_bytes()
            if not history or history[-1][1] != content:
                history.append((src, content))
            if len(history) == MAX_SAVE_BACKUPS:
                break

    # Reserve and verify all copies before the first rename. No files move
    # when a temporary write fails, even on repeated ENOSPC.
    staged = []
    try:
        staged.append((_stage_copy(live, canonical), canonical))
        for (src, content), dst in zip(history, backup_paths):
            if not _image_exists(dst) or dst.read_bytes() != content:
                staged.append((_stage_copy(src, dst), dst))
        for tmp_path, dst in reversed(staged):
            _publish_staged(tmp_path, dst)
    finally:
        for tmp_path, _ in staged:
            tmp_path.unlink(missing_ok=True)
    return True


def rotate_logs(logs_dir, max_bytes=MAX_LOG_BYTES, max_files=MAX_LOG_FILES):
    """Keep launch.log bounded in size and count."""
    logs_dir = Path(logs_dir)
    logs_dir.mkdir(parents=True, exist_ok=True)
    current = logs_dir / "launch.log"
    if current.is_file() and current.stat().st_size > max_bytes:
        for i in range(max_files, 1, -1):
            src = logs_dir / ("launch.log" if i - 1 == 0 else f"launch.log.{i - 1}")
            dst = logs_dir / f"launch.log.{i}"
            if src.is_file():
                os.replace(src, dst)
        if current.is_file():
            os.replace(current, logs_dir / "launch.log.1")
    for extra in sorted(logs_dir.glob("launch.log.*")):
        suffix = extra.name.removeprefix("launch.log.")
        if not suffix.isdigit() or int(suffix) > max_files:
            try:
                extra.unlink()
            except OSError:
                pass


def check_free_space(target_dir, needed_bytes):
    """Ensure target filesystem has enough free space before writing cache."""
    if needed_bytes <= 0:
        return
    usage = shutil.disk_usage(target_dir)
    if usage.free < needed_bytes:
        need_mib = max(1, (needed_bytes + (1024 * 1024 - 1)) // (1024 * 1024))
        free_mib = usage.free // (1024 * 1024)
        raise PrepError(
            "LOW_SPACE",
            "LOW DISK SPACE",
            f"NEED {need_mib} MIB FREE ({free_mib} MIB AVAILABLE)",
            "FREE SPACE ON SD CARD AND RETRY",
        )


def check_dependencies(game_elf, recipe_path, data_dir):
    """Verify required runtime files, BananaOS libraries, and write permissions."""
    game_elf = Path(game_elf)
    recipe_path = Path(recipe_path)
    data_dir = Path(data_dir)
    if not game_elf.is_file():
        raise PrepError("MISSING_DEP", "MISSING RUNTIME", "GAME.ELF NOT FOUND", "REINSTALL OOT-RGDS-PLUS PACKAGE")
    if not os.access(game_elf, os.X_OK):
        raise PrepError("PERMISSION_ERROR", "PERMISSION ERROR", "GAME.ELF IS NOT EXECUTABLE", "CHECK FILE PERMISSIONS")
    if not recipe_path.is_file():
        raise PrepError("MISSING_DEP", "MISSING RECIPE", "RECIPE.JSON NOT FOUND", "REINSTALL OOT-RGDS-PLUS PACKAGE")
    try:
        recipe = json.loads(recipe_path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        raise PrepError("CORRUPT_FILE", "CORRUPT RECIPE", "RECIPE.JSON IS UNREADABLE", str(exc).upper()[:44]) from exc

    if os.path.exists("/etc/banana/board"):
        for lib in ("libSDL2-2.0.so.0", "libGLESv2.so.2"):
            try:
                ctypes.CDLL(lib)
            except OSError as exc:
                raise PrepError("MISSING_DEP", "MISSING BANANAOS LIB", f"CANNOT LOAD {lib.upper()}", "UPDATE OR REPAIR BANANAOS") from exc

    if not os.access(data_dir, os.W_OK):
        raise PrepError("PERMISSION_ERROR", "PERMISSION ERROR", "DATA DIRECTORY IS READ-ONLY", "CHECK SD CARD MOUNT OR PERMISSIONS")
    return recipe


def inspect_rom(rom_path):
    """Identify player ROM and return metadata dict or raise specific PrepError."""
    rom_path = Path(rom_path)
    if not rom_path.is_file():
        raise PrepError("MISSING_ROM", "ROM NOT FOUND", "BASEROM.Z64 NOT FOUND", "PLACE USA 1.0 ROM IN OOT-RGDS-PLUS")
    try:
        size = rom_path.stat().st_size
        with rom_path.open("rb") as f:
            header = f.read(64)
            if len(header) < 64:
                raise PrepError("INCOMPATIBLE_ROM", "CORRUPT ROM", "ROM FILE IS TRUNCATED", "COPY VALID 32 MIB USA 1.0 .Z64")
            magic = header[:4]
            if magic in (b"\x37\x80\x40\x12", b"\x40\x12\x37\x80"):
                raise PrepError("WRONG_ROM", "WRONG ROM FORMAT", "BYTE-SWAPPED V64/N64 NOT SUPPORTED", "CONVERT TO BIG-ENDIAN .Z64 (USA 1.0)")
            if magic != b"\x80\x37\x12\x40":
                raise PrepError("WRONG_ROM", "INVALID ROM", "NOT A VALID N64 .Z64 ROM", "SUPPLY OOT USA 1.0 (.Z64)")
            region = chr(header[0x3E]) if 32 <= header[0x3E] < 127 else "?"
            rev = header[0x3F]
            if region != "E" or rev != 0:
                raise PrepError("WRONG_ROM", "WRONG ROM VERSION", f"DETECTED REGION {region} REV 1.{rev}", "USE USA 1.0 ROM ONLY (CZLE REV 1.0)")
            f.seek(0)
            md5 = hashlib.file_digest(f, "md5").hexdigest()
    except OSError as exc:
        raise _classify_os_error(exc, "BASEROM.Z64") from exc

    if md5 == RETAIL and size == 33_554_432:
        return {"format": "USA 1.0 RETAIL (.Z64)", "size_mib": 32, "md5": md5, "decompressed": False}
    if md5 == DECOMPRESSED:
        return {"format": "USA 1.0 DECOMPRESSED", "size_mib": size // (1024 * 1024), "md5": md5, "decompressed": True}
    raise PrepError("INCOMPATIBLE_ROM", "INCOMPATIBLE ROM", "USA 1.0 CHECKSUM MISMATCH", "ROM MAY BE PATCHED OR CORRUPTED")


def recover_interrupted_prep(cache_dir):
    """Detect interrupted prep marker and clean stale temporary files."""
    cache_dir = Path(cache_dir)
    marker = cache_dir / PREP_MARKER
    was_interrupted = marker.is_file()
    removed = cleanup_stale_temps_locked(cache_dir)
    removed += cleanup_stale_temps_locked(cache_dir.parent)
    return was_interrupted or removed > 0


def set_prep_marker(cache_dir, active):
    marker = Path(cache_dir) / PREP_MARKER
    if active:
        marker.write_text("in-progress\n")
    elif marker.exists():
        marker.unlink()


if __name__ == "__main__":
    import argparse
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--sync-saves", type=Path, help="Sync live SRAM to saves/ with rotating backups")
    a = p.parse_args()
    if a.sync_saves:
        sync_saves_and_rotate_backups(a.sync_saves, allow_recovery=False)
