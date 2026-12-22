#!/usr/bin/env python3
"""ROM-free host tests for Phase 1 distribution robustness, prep UI, and storage."""
import errno
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from audit_package import check_package_tree, expected_members
from native_bundle_format import ENTRY, HEADER, MAGIC
import native_local_output
import prepare_native
import prep_storage
from native_local_output import new_output
from package_banana import prep_closure
from prepare_native import verify_bundle, write_bundle
from prepare_rom import OUTPUT_SIZE, verify_decompressed_rom
from prep_storage import (
    MAX_LOG_FILES,
    MAX_SAVE_BACKUPS,
    PrepError,
    check_dependencies,
    check_free_space,
    inspect_rom,
    migrate_legacy_layout,
    recover_interrupted_prep,
    rotate_logs,
    set_prep_marker,
    sync_saves_and_rotate_backups,
)


def make_synthetic_elf(path, sections_spec):
    """Build a minimal 64-bit little-endian AArch64 ELF with given NOBITS sections."""
    # sections_spec: list of (name, addr, size)
    shstr_parts = [b"\x00"]
    name_offsets = []
    for name, _, _ in sections_spec:
        name_offsets.append(sum(len(p) for p in shstr_parts))
        shstr_parts.append(name.encode("ascii") + b"\x00")
    shstr_name_off = sum(len(p) for p in shstr_parts)
    shstr_parts.append(b".shstrtab\x00")
    shstrtab = b"".join(shstr_parts)

    ehdr_size = 64
    phdr_size = 56
    shdr_size = 64
    num_phdrs = len(sections_spec)
    shstr_off = ehdr_size + num_phdrs * phdr_size
    shoff = shstr_off + len(shstrtab)
    num_shdrs = 2 + len(sections_spec)  # null + sections + .shstrtab

    buf = bytearray(shoff + num_shdrs * shdr_size)
    # Elf64_Ehdr
    buf[0:16] = b"\x7fELF\x02\x01\x01" + bytes(9)
    struct.pack_into("<HHIQQQIHHHHHH", buf, 16,
                     2, 183, 1, 0x400000, ehdr_size, shoff, 0,
                     ehdr_size, phdr_size, num_phdrs, shdr_size, num_shdrs, num_shdrs - 1)
    # Elf64_Phdr (PT_LOAD RW)
    for i, (_, addr, size) in enumerate(sections_spec):
        struct.pack_into("<IIQQQQQQ", buf, ehdr_size + i * phdr_size,
                         1, 6, 0, addr, addr, 0, size, 0x1000)
    # .shstrtab bytes
    buf[shstr_off:shstr_off + len(shstrtab)] = shstrtab
    # Elf64_Shdr
    for i, (_, addr, size) in enumerate(sections_spec):
        # SHT_NOBITS=8, SHF_WRITE|SHF_ALLOC=3
        struct.pack_into("<IIQQQQIIQQ", buf, shoff + (1 + i) * shdr_size,
                         name_offsets[i], 8, 3, addr, shoff, size, 0, 0, 0x1000, 0)
    # .shstrtab Shdr (SHT_STRTAB=3)
    struct.pack_into("<IIQQQQIIQQ", buf, shoff + (1 + len(sections_spec)) * shdr_size,
                     shstr_name_off, 3, 0, 0, shstr_off, len(shstrtab), 0, 0, 1, 0)
    path.write_bytes(buf)
    return hashlib.sha256(buf).digest()


def test_local_output_and_stale_cleanup(td):
    target = td / "out.bin"
    stale = td / ".rgds-prepare-out.bin-stale123"
    stale.write_bytes(b"leftover")
    with new_output(target) as f:
        f.write(b"hello")
    assert not stale.exists(), "stale temp file was not cleaned"
    assert target.read_bytes() == b"hello"
    try:
        with new_output(target, replace=False) as f:
            f.write(b"fail")
    except FileExistsError:
        pass
    else:
        raise AssertionError("replace=False allowed overwrite")
    with new_output(target, replace=True) as f:
        f.write(b"updated")
    assert target.read_bytes() == b"updated"
    print("PASS: atomic output, stale temp cleanup, and replace flag")


def test_recovery_waits_for_active_writer(td):
    directory = td / "recovery-race"
    directory.mkdir()
    target = directory / "bundle.bin"
    writer = new_output(target, replace=True)
    output = writer.__enter__()
    output.write(b"complete bundle")
    temps = list(directory.glob(".rgds-prepare-bundle.bin-*"))
    assert len(temps) == 1 and temps[0].is_file()

    flock_entered = threading.Event()
    recovery_done = threading.Event()
    result = []
    real_flock = native_local_output.fcntl.flock

    def observed_flock(fd, operation):
        if operation & native_local_output.fcntl.LOCK_EX:
            flock_entered.set()
        return real_flock(fd, operation)

    def recover():
        try:
            result.append(recover_interrupted_prep(directory))
        finally:
            recovery_done.set()

    with patch.object(native_local_output.fcntl, "flock", observed_flock):
        thread = threading.Thread(target=recover)
        thread.start()
        assert flock_entered.wait(5), "recovery did not reach destination lock"
        assert not recovery_done.is_set()
        assert temps[0].is_file(), "recovery removed an active writer's temp"
        writer.__exit__(None, None, None)
        assert recovery_done.wait(5), "recovery remained blocked after publication"
        thread.join()

    assert result == [False]
    assert target.read_bytes() == b"complete bundle"
    assert not list(directory.glob(".rgds-prepare-bundle.bin-*"))
    print("PASS: recovery waits for active atomic writer and preserves its publication")


def test_storage_migration_saves_logs_and_checks(td):
    data = td / "oot-rgds-native"
    data.mkdir()
    (data / "baserom-decompressed.z64").write_bytes(b"ROMDATA")
    (data / "external-data.bin").write_bytes(b"BUNDLEDATA")
    (data / "options.txt").write_text("resolution=2\n")
    (data / "oot-native.sram").write_bytes(b"S1" * 16384)
    (data / "oot-native.sram.bak").write_bytes(b"S0" * 16384)
    (data / "launch.log.abc").write_text("old log\n")

    migrated = migrate_legacy_layout(data)
    assert "options.txt" in migrated and "oot-native.sram" in migrated
    assert (data / "cache/baserom-decompressed.z64").read_bytes() == b"ROMDATA"
    assert (data / "cache/external-data.bin").read_bytes() == b"BUNDLEDATA"
    assert (data / "config/options.txt").read_text() == "resolution=2\n"
    assert (data / "saves/oot-native.sram").read_bytes() == b"S1" * 16384
    assert (data / "saves/oot-native.sram.bak.1").read_bytes() == b"S0" * 16384
    assert not (data / "launch.log.abc").exists()

    # Rotating save backups only on change
    assert not sync_saves_and_rotate_backups(data)
    for i in range(2, 6):
        (data / "oot-native.sram").write_bytes(bytes([i]) * 32768)
        assert sync_saves_and_rotate_backups(data)
    assert (data / "saves/oot-native.sram.bak.1").exists()
    assert (data / "saves/oot-native.sram.bak.2").exists()
    assert (data / "saves/oot-native.sram.bak.3").exists()
    assert not (data / f"saves/oot-native.sram.bak.{MAX_SAVE_BACKUPS + 1}").exists()

    import fcntl
    def snapshots():
        return {p.name: p.read_bytes() for p in (data / "saves").iterdir()}
    before = snapshots()
    live = data / "oot-native.sram"
    live.write_bytes(b"truncated")
    for operation in (migrate_legacy_layout, sync_saves_and_rotate_backups):
        operation(data)
        assert snapshots() == before and live.read_bytes() == b"truncated"
    proc = subprocess.run([sys.executable, str(ROOT / "tools/prep_storage.py"),
                           "--sync-saves", str(data)], capture_output=True)
    assert proc.returncode and b"Invalid SRAM image" in proc.stderr and snapshots() == before
    live.write_bytes(b"x" * 32768)
    with (data / ".oot-native.sram.lock").open("r+") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        for operation in (migrate_legacy_layout, sync_saves_and_rotate_backups):
            try:
                operation(data)
            except BlockingIOError:
                pass
            else:
                raise AssertionError("ignored native SRAM lock")
    assert snapshots() == before
    assert sync_saves_and_rotate_backups(data)

    # Bounded log rotation
    logs = data / "logs"
    (logs / "launch.log").write_bytes(b"L" * 1024)
    rotate_logs(logs, max_bytes=512, max_files=MAX_LOG_FILES)
    assert (logs / "launch.log.1").exists()

    # Free space check
    try:
        check_free_space(data, 10 ** 18)
    except PrepError as e:
        assert e.code == "LOW_SPACE"
    else:
        raise AssertionError("excessive space request not rejected")

    # Interrupted prep marker recovery
    cache = data / "cache"
    set_prep_marker(cache, True)
    (cache / ".rgds-prepare-partial").write_bytes(b"123")
    assert recover_interrupted_prep(cache)
    assert not (cache / ".rgds-prepare-partial").exists()
    set_prep_marker(cache, False)
    assert not recover_interrupted_prep(cache)
    print("PASS: migration, rotating save backups, bounded logs, space check, interrupted prep recovery")


def test_migration_with_only_active_sram(td):
    data = td / "sram-only"
    data.mkdir()
    cache = data / "cache"
    cache.mkdir()
    cached_rom = cache / "baserom-decompressed.z64"
    cached_rom.write_bytes(b"existing synthetic cache")
    active = bytes(range(256)) * 128
    (data / "oot-native.sram").write_bytes(active)

    migrated = migrate_legacy_layout(data)

    assert "oot-native.sram" in migrated
    assert (data / "saves/oot-native.sram").read_bytes() == active
    assert (data / "oot-native.sram").read_bytes() == active
    assert not (data / "saves/oot-native.sram.bak.1").exists()
    assert cached_rom.read_bytes() == b"existing synthetic cache"
    assert not (data / "cache/external-data.bin").exists()
    print("PASS: active-only SRAM migration preserves existing cache without inventing a backup")


def test_storage_backup_faults(td):
    """Exercise save rotation failures using only distinct synthetic SRAM bytes."""
    size = 32768

    def make_save_tree(name):
        data = td / name
        saves = data / "saves"
        saves.mkdir(parents=True)
        canonical = saves / "oot-native.sram"
        backups = [saves / f"oot-native.sram.bak.{i}" for i in range(1, 4)]
        contents = [bytes([value]) * size for value in (0x11, 0x22, 0x33, 0x44)]
        canonical.write_bytes(contents[0])
        for path, content in zip(backups, contents[1:]):
            path.write_bytes(content)
        (data / "oot-native.sram").write_bytes(bytes([0x55]) * size)
        return data, canonical, backups, contents

    def read_backups(backups):
        return [path.read_bytes() for path in backups]

    # ENOSPC while staging the canonical or any backup must not publish any
    # partially prepared rotation, and all temporary copies must be removed.
    for failure_call in range(1, 5):
        data, canonical, backups, contents = make_save_tree(f"enospc-{failure_call}")
        before = [canonical.read_bytes(), *read_backups(backups)]
        real_stage = prep_storage._stage_copy
        calls = []

        def fail_stage(src, dst):
            calls.append(dst)
            if len(calls) == failure_call:
                raise OSError(errno.ENOSPC, "synthetic no space")
            return real_stage(src, dst)

        for _ in range(3):
            calls.clear()
            try:
                with patch.object(prep_storage, "_stage_copy", side_effect=fail_stage):
                    sync_saves_and_rotate_backups(data)
            except OSError as exc:
                assert exc.errno == errno.ENOSPC
            else:
                raise AssertionError("synthetic ENOSPC was not propagated")
            assert [canonical.read_bytes(), *read_backups(backups)] == before
            assert not list((data / "saves").glob(".rgds-migrate-*"))
            assert len(calls) == failure_call

    # Fail inside staging after the temporary has received all its bytes.
    data, canonical, backups, contents = make_save_tree("staging-flush")
    with patch.object(os, "fsync", side_effect=OSError(errno.ENOSPC, "flush")):
        try:
            sync_saves_and_rotate_backups(data)
        except OSError as exc:
            assert exc.errno == errno.ENOSPC
        else:
            raise AssertionError("temporary sync failure ignored")
    assert [canonical.read_bytes(), *read_backups(backups)] == contents
    assert not list(canonical.parent.glob(".rgds-migrate-*"))

    # A sync fault can leave a visible rename. Retrying from any boundary
    # must converge to the same history as a single successful rotation.
    for owner, operation in ((os, "replace"), (prep_storage, "_sync_directory")):
        original = getattr(owner, operation)
        for boundary in range(1, 5):
            data, canonical, backups, contents = make_save_tree(f"{operation}-{boundary}")
            count = 0

            def fail_once(*args):
                nonlocal count
                count += 1
                if count == boundary:
                    raise OSError(errno.EIO, "synthetic publication error")
                return original(*args)

            try:
                with patch.object(owner, operation, side_effect=fail_once):
                    sync_saves_and_rotate_backups(data)
            except OSError as exc:
                assert exc.errno == errno.EIO
            else:
                raise AssertionError("publication failure was not propagated")
            assert not list(canonical.parent.glob(".rgds-migrate-*"))
            sync_saves_and_rotate_backups(data)
            assert read_backups(backups) == contents[:3]
            assert canonical.read_bytes() == bytes([0x55]) * size

    # Successful rotation has the same exact byte contract for all 3 backups.
    data, canonical, backups, contents = make_save_tree("successful-rotation")
    assert sync_saves_and_rotate_backups(data)
    assert read_backups(backups) == [contents[0], contents[1], contents[2]]
    assert canonical.read_bytes() == bytes([0x55]) * size
    assert not list((data / "saves").glob(".rgds-migrate-*"))
    data, canonical, backups, contents = make_save_tree("history-gap")
    backups[0].unlink()
    assert sync_saves_and_rotate_backups(data)
    assert read_backups(backups) == [contents[0], contents[2], contents[3]]

    data, canonical, backups, contents = make_save_tree("invalid-backup")
    backups[0].write_bytes(b"truncated")
    before = [canonical.read_bytes(), *read_backups(backups)]
    try:
        sync_saves_and_rotate_backups(data)
    except ValueError as exc:
        assert backups[0].name in str(exc)
    else:
        raise AssertionError("invalid backup overwritten")
    assert [canonical.read_bytes(), *read_backups(backups)] == before
    assert not list(canonical.parent.glob(".rgds-migrate-*"))
    print("PASS: save backup staging, retry publication, and temporary cleanup under synthetic faults")


def test_migration_sync_failure_keeps_source(td):
    data = td / "sync-failure"
    data.mkdir()
    source = data / "options.txt"
    destination = data / "config" / "options.txt"
    source.write_bytes(b"synthetic source must survive")
    real_sync = prep_storage._sync_directory

    def fail_destination_sync(directory):
        if Path(directory) == destination.parent:
            raise OSError(5, "synthetic destination sync failure")
        return real_sync(directory)

    try:
        with patch.object(prep_storage, "_sync_directory", side_effect=fail_destination_sync):
            prep_storage._migrate_file(source, destination)
    except OSError as exc:
        assert exc.errno == 5
    else:
        raise AssertionError("destination sync failure was not propagated")
    assert source.read_bytes() == b"synthetic source must survive"
    assert destination.read_bytes() == b"synthetic source must survive"
    assert not list(destination.parent.glob(".rgds-migrate-*"))
    print("PASS: failed destination sync does not remove migrated source")


def test_rom_and_bundle_verification(td):
    # ROM inspection errors
    missing = td / "missing.z64"
    for fn, expected in [
        (lambda: inspect_rom(missing), "MISSING_ROM"),
    ]:
        try:
            fn()
        except PrepError as e:
            assert e.code == expected
        else:
            raise AssertionError(f"expected {expected}")

    v64 = td / "bad.v64"
    v64.write_bytes(b"\x37\x80\x40\x12" + bytes(60))
    try:
        inspect_rom(v64)
    except PrepError as e:
        assert e.code == "WRONG_ROM"
    else:
        raise AssertionError("v64 accepted")

    eur = td / "eur.z64"
    h = bytearray(64)
    h[:4] = b"\x80\x37\x12\x40"
    h[0x3E] = ord("P")
    eur.write_bytes(h)
    try:
        inspect_rom(eur)
    except PrepError as e:
        assert e.code == "WRONG_ROM"
    else:
        raise AssertionError("PAL ROM accepted")

    bad_crc = td / "bad_crc.z64"
    h[0x3E] = ord("E")
    h[0x3F] = 0
    bad_crc.write_bytes(h)
    try:
        inspect_rom(bad_crc)
    except PrepError as e:
        assert e.code == "INCOMPATIBLE_ROM"
    else:
        raise AssertionError("bad USA 1.0 ROM accepted")

    ok, reason = verify_decompressed_rom(bad_crc)
    assert not ok and "truncated" in reason

    # Bundle verification
    elf_path = td / "runtime.elf"
    payload_bytes = b"TESTPAYLOAD01234"
    payload_sha = hashlib.sha256(payload_bytes).hexdigest()
    runtime_digest = make_synthetic_elf(elf_path, [(".rgds_payload_vrom_0", 0x20000000, len(payload_bytes))])
    recipe = {
        "format": 1,
        "unresolved": [],
        "runtime_sha256": runtime_digest.hex(),
        "ranges": [{
            "name": ".rgds_payload_vrom_0",
            "address": 0x20000000,
            "size": len(payload_bytes),
            "sha256": payload_sha,
            "rom_ops": [[0, 0, len(payload_bytes), 1]],
        }],
    }
    bundle_path = td / "external-data.bin"
    with bundle_path.open("wb") as f:
        write_bundle(f, recipe["ranges"], payload_bytes, runtime_digest, 4096)

    ok, reason = verify_bundle(bundle_path, recipe, elf_path, 4096)
    assert ok, f"valid bundle rejected: {reason}"

    # Corrupt a byte in payload
    raw = bytearray(bundle_path.read_bytes())
    raw[-1] ^= 0xFF
    bundle_path.write_bytes(raw)
    ok, reason = verify_bundle(bundle_path, recipe, elf_path, 4096)
    assert not ok and "corrupt" in reason

    # Truncated bundle
    bundle_path.write_bytes(raw[:-3])
    ok, reason = verify_bundle(bundle_path, recipe, elf_path, 4096)
    assert not ok and "truncated" in reason

    # ELF mismatch
    with bundle_path.open("wb") as f:
        write_bundle(f, recipe["ranges"], payload_bytes, runtime_digest, 4096)
    make_synthetic_elf(elf_path, [(".rgds_payload_vrom_0", 0x20001000, len(payload_bytes))])
    ok, reason = verify_bundle(bundle_path, recipe, elf_path, 4096)
    assert not ok

    # A valid portable-cache check must authenticate the ELF/manifest once,
    # not once in verify_recipe and again before reading the cache.
    portable_bundle = td / "portable.bin"
    row = {"address": 0x20000000, "size": 4, "sha256": "00" * 32}
    recipe2 = {"format": 2, "ranges": [row]}
    manifest = b"synthetic manifest"
    identity = b"I" * 32
    portable_bundle.write_bytes(bytes(HEADER.size + ENTRY.size + row["size"] + len(manifest)))
    with patch.object(prepare_native, "verify_recipe",
                      return_value=(object(), b"R" * 32, [row])) as recipe_check, \
         patch.object(prepare_native.portable, "verify_trust",
                      return_value=(identity, manifest)) as trust_check, \
         patch.object(prepare_native.portable, "verify_cache"):
        ok, reason = verify_bundle(portable_bundle, recipe2, elf_path, 4096)
    assert ok, reason
    assert recipe_check.call_count == 1 and trust_check.call_count == 1
    print("PASS: ROM error classification and bundle corruption/truncation/ELF mismatch detection")


def test_prep_ui_and_closure(td):
    closure = prep_closure()
    assert "prep_storage.py" in closure and "prep_ui.py" in closure

    # Exercise the exact package boundary, not the retired partial audit.
    # ELF and recipe here are placeholders; the release gates check provenance.
    stage = td / "closure-check"
    stage.mkdir()
    files, directories, sources = expected_members()
    for directory in sorted(directories):
        (stage / directory).mkdir()
    for name in sorted(files):
        if name in sources:
            shutil.copy2(sources[name], stage / name)
        else:
            (stage / name).write_bytes(b"synthetic")
    assert check_package_tree(stage) == closure

    # Run prep_ui.py in headless dummy mode for missing ROM -> exit 2
    data_dir = td / "ui-data"
    data_dir.mkdir()
    game_elf = td / "game.elf"
    game_elf.write_text("#!/bin/sh\nexit 0\n")
    game_elf.chmod(0o755)
    recipe_json = td / "recipe.json"
    recipe_json.write_text(json.dumps({"format": 1, "unresolved": [], "runtime_sha256": "00" * 32, "ranges": []}))

    env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    proc = subprocess.run([
        sys.executable, str(ROOT / "tools/prep_ui.py"),
        "--rom", str(td / "missing.z64"),
        "--decompressed", str(data_dir / "cache/baserom-decompressed.z64"),
        "--game", str(game_elf),
        "--recipe", str(recipe_json),
        "--output", str(data_dir / "cache/external-data.bin"),
        "--data-dir", str(data_dir),
        "--non-interactive",
    ], env=env, capture_output=True, text=True)
    assert proc.returncode == 2 and "BASEROM.Z64 NOT FOUND" in proc.stderr
    print("PASS: prep_ui headless error handling and package prep_closure check")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        td = Path(tmp)
        test_local_output_and_stale_cleanup(td)
        test_recovery_waits_for_active_writer(td)
        test_storage_migration_saves_logs_and_checks(td)
        test_migration_with_only_active_sram(td)
        test_storage_backup_faults(td)
        test_migration_sync_failure_keeps_source(td)
        test_rom_and_bundle_verification(td)
        test_prep_ui_and_closure(td)
    print("PASS: all Phase 1 distribution & prep fixtures passed")


if __name__ == "__main__":
    main()
