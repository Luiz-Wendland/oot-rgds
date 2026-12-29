#!/usr/bin/env python3
"""Phase 3 packager/verifier tests using the read-only reference baseline runtime.

The final Phase 3 runtime is not available in this worktree yet, so this test
seals reference/baseline-player/runtime.fixed with its link-report.json into a
temporary directory. It never writes into the reference package.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools/phase3"))
from profile_table import ARCHIVE_NAME, RUNTIME_ROOT, PROFILES
from verify_phase3_zip import verify_zip

def _find_phase3_root():
    # The reference runtime is a built game binary with private assets. A public
    # clone cannot reproduce its pinned digest, so the tree is an explicit
    # external input: point RGDS_P3_REFERENCE_ROOT or P3_ROOT at it. There is no
    # hardcoded fallback path, and no assumption about another user's home.
    candidates = []
    for var in ("RGDS_P3_REFERENCE_ROOT", "P3_ROOT"):
        if os.environ.get(var):
            candidates.append(Path(os.environ[var]))
    candidates.extend([ROOT, *ROOT.parents])
    for cand in candidates:
        if (cand / "sdk/toolchain").is_dir() and (cand / "reference/baseline-player").is_dir():
            return cand
    return None


PHASE3 = _find_phase3_root()
BASELINE_RUNTIME = PHASE3 / "reference/baseline-player/runtime.fixed" if PHASE3 else None
BASELINE_LINK = PHASE3 / "reference/baseline-player/link-report.json" if PHASE3 else None
STRIP = PHASE3 / "sdk/toolchain/bin/aarch64-linux-strip" if PHASE3 else None
REFERENCE_ZIP = PHASE3 / "dist/oot-rgds-plus-phase3-reference.zip" if PHASE3 else None
EXPECTED_BASELINE_ELF = "23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def extract_preserve_modes(archive, dest):
    dest = Path(dest)
    with zipfile.ZipFile(archive) as zf:
        zf.extractall(dest)
        for info in zf.infolist():
            target = dest / info.filename
            if info.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                target.chmod((info.external_attr >> 16) & 0o777 or 0o755)
            else:
                target.chmod((info.external_attr >> 16) & 0o777)
    return dest


def rewrite_zip(src, dst, mutate):
    with zipfile.ZipFile(src) as zi, zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zo:
        for info in zi.infolist():
            data = b"" if info.is_dir() else zi.read(info)
            replacement = mutate(info, data)
            if replacement is None:
                continue
            info, data = replacement
            zo.writestr(info, data)


def reject_zip(path):
    try:
        verify_zip(path)
    except (ValueError, KeyError, TypeError, OSError, zipfile.BadZipFile, subprocess.CalledProcessError):
        return
    raise AssertionError(f"verifier accepted tampered archive: {path}")


def test_package_with_reference_runtime():
    assert PHASE3 is not None, (
        "no Phase 3 reference tree found; set RGDS_P3_REFERENCE_ROOT to a tree with "
        "sdk/toolchain and reference/baseline-player (a public clone cannot supply "
        "the private reference runtime)")
    assert BASELINE_RUNTIME.is_file() and BASELINE_LINK.is_file() and STRIP.is_file()
    before_runtime, before_link = sha(BASELINE_RUNTIME), sha(BASELINE_LINK)
    before_ref_zip = sha(REFERENCE_ZIP) if REFERENCE_ZIP.is_file() else None

    with tempfile.TemporaryDirectory(prefix="p3 pack with spaces ") as td:
        base = Path(td)
        outdir = base / "out dir"
        outdir.mkdir()
        archive = outdir / ARCHIVE_NAME
        report_path = outdir / "build-report.json"
        env = dict(os.environ)
        for var in ("RGDS_P3_PROFILE", "RGDS_P3_FALLBACK_ACTIVE"):
            env.pop(var, None)
        cmd = [
            sys.executable, str(ROOT / "tools/phase3/pack_phase3.py"),
            "--runtime", str(BASELINE_RUNTIME),
            "--link-report", str(BASELINE_LINK),
            "--strip", str(STRIP),
            "--seal-report", str(BASELINE_LINK),
            "--runtime-basis", "reference-baseline",
            "--output", str(archive), "--report", str(report_path),
        ]
        r = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=180)
        assert r.returncode == 0, (r.stdout, r.stderr)
        assert archive.is_file() and report_path.is_file()
        report = json.loads(report_path.read_text())
        assert report["status"] == "phase3_experimental_zip_built"
        assert report["runtime_basis"] == "reference-baseline"
        assert "reference baseline runtime" in report["note"]
        assert report["runtime_input"] == "unsealed-link-receipt"
        assert report["zip_sha256"] == sha(archive)
        assert report["elf_sha256"] == EXPECTED_BASELINE_ELF
        assert report["link_report_sha256"] == before_link
        assert report["seal_report_sha256"] == before_link
        audit = report["audit"]
        assert audit["recommended_profile"] == "optimized"
        assert audit["launchers"] == [spec["launcher"] for spec in PROFILES.values()]
        rt = audit["runtime"]
        assert rt["elf_sha256"] == EXPECTED_BASELINE_ELF
        assert rt["machine"] == "aarch64" and rt["elf_type"] == "ET_EXEC"
        assert rt["romfree"] is True and rt["page_size"] == 4096
        assert rt["rpath"] is False
        assert set(rt["needed"]) <= {"ld-linux-aarch64.so.1", "libSDL2-2.0.so.0", "libc.so.6", "libm.so.6"}
        assert rt["asset_sections"] == 1006 and rt["overlay_spans"] == 173
        assert rt["recipe_format"] == 2 and rt["recipe_ranges"] == 1179
        assert rt["reference_contract_sha256"] == "95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d"

        # Second independent CLI verification and closed archive member audit.
        r = subprocess.run([sys.executable, str(ROOT / "tools/phase3/verify_phase3_zip.py"),
                            str(archive), "--json"], cwd=ROOT, capture_output=True, text=True)
        assert r.returncode == 0, (r.stdout, r.stderr)
        assert json.loads(r.stdout)["zip_sha256"] == report["zip_sha256"]
        with zipfile.ZipFile(archive) as zf:
            names = [i.filename for i in zf.infolist()]
            assert ARCHIVE_NAME.endswith(".zip")
            assert "Ocarina of Time - Optimized 1024.sh" in names
            assert not any(re.search(r"(baserom|\.z64$|saves/|cache/|options\.txt$|\.srm$|\.sav$)", n, re.I)
                           for n in names)
            assert zf.testzip() is None
            modes = {i.filename: (i.external_attr >> 16) & 0o777 for i in zf.infolist() if not i.is_dir()}
            assert modes["Ocarina of Time - Optimized 1024.sh"] == 0o755
            assert modes[RUNTIME_ROOT + "/game.elf"] == 0o755
            assert modes[RUNTIME_ROOT + "/phase3-launch.sh"] == 0o755
            assert modes[RUNTIME_ROOT + "/recipe.json"] == 0o644

        # Tamper rejection: extra ROM/save, altered launcher, missing ELF, recipe hash drift,
        # non-executable ELF and path traversal.
        tamper_dir = base / "tamper"
        tamper_dir.mkdir()
        def add_extra(info, data, extra_name):
            return None
        with zipfile.ZipFile(archive) as zi:
            entries = [(zi.read(i) if not i.is_dir() else b"", i) for i in zi.infolist()]
        # extra ROM file
        bad = tamper_dir / "extra-rom.zip"
        with zipfile.ZipFile(bad, "w", zipfile.ZIP_DEFLATED) as zo:
            for data, info in entries:
                zo.writestr(info, data)
            new = zipfile.ZipInfo("baserom.z64")
            new.external_attr = (stat.S_IFREG | 0o644) << 16
            zo.writestr(new, b"not a package member")
        reject_zip(bad)
        # altered launcher
        bad = tamper_dir / "launcher.zip"
        def mutate_launcher(info, data):
            if info.filename == "Ocarina of Time - Optimized 1024.sh":
                data = data.replace(b"export RGDS_P2R_BUDGET=0", b"export RGDS_P2R_BUDGET=1")
            return info, data
        rewrite_zip(archive, bad, mutate_launcher)
        reject_zip(bad)
        # missing game.elf
        bad = tamper_dir / "missing.zip"
        rewrite_zip(archive, bad, lambda i, d: None if i.filename == RUNTIME_ROOT + "/game.elf" else (i, d))
        reject_zip(bad)
        # recipe/runtime hash mismatch
        bad = tamper_dir / "recipe.zip"
        def mutate_recipe(info, data):
            if info.filename == RUNTIME_ROOT + "/recipe.json":
                rec = json.loads(data)
                rec["runtime_sha256"] = "0" * 64
                data = (json.dumps(rec, sort_keys=True, separators=(",", ":")) + "\n").encode()
            return info, data
        rewrite_zip(archive, bad, mutate_recipe)
        reject_zip(bad)
        # non-executable ELF mode
        bad = tamper_dir / "noexec.zip"
        def mutate_mode(info, data):
            if info.filename == RUNTIME_ROOT + "/game.elf":
                info = zipfile.ZipInfo(info.filename, info.date_time)
                info.external_attr = (stat.S_IFREG | 0o644) << 16
            return info, data
        rewrite_zip(archive, bad, mutate_mode)
        reject_zip(bad)
        # traversal member
        bad = tamper_dir / "traversal.zip"
        with zipfile.ZipFile(bad, "w") as zo:
            for data, info in entries:
                zo.writestr(info, data)
            zo.writestr("../outside", b"escape")
        reject_zip(bad)

        # Clean extraction with spaces and preserved modes.
        extract_dir = base / "extract with spaces"
        extract_dir.mkdir()
        extract_preserve_modes(archive, extract_dir)
        ports = extract_dir
        root = ports / RUNTIME_ROOT
        optimized = ports / "Ocarina of Time - Optimized 1024.sh"
        assert os.access(optimized, os.X_OK) and os.access(root / "game.elf", os.X_OK)
        for spec in PROFILES.values():
            assert (ports / spec["launcher"]).is_file() and os.access(ports / spec["launcher"], os.X_OK)
        assert (root / "prep/prep_ui.py").is_file()
        assert (root / "INSTALL.md").is_file() and "Phase 3" in (root / "INSTALL.md").read_text()

        # Real prep_ui missing-ROM flow (headless dummy SDL), no game launch.
        runenv = dict(os.environ, SDL_VIDEODRIVER="dummy")
        for var in ("RGDS_P3_PROFILE", "RGDS_P3_FALLBACK_ACTIVE", "RGDS_INPUT_TRACE",
                    "RGDS_DIAG_TRACE", "PYTHONPATH"):
            runenv.pop(var, None)
        r = subprocess.run([str(optimized)], cwd=ports, env=runenv,
                           capture_output=True, text=True, timeout=60)
        assert r.returncode == 2, (r.returncode, r.stdout, r.stderr)
        data = root / "oot-rgds-native"
        log_path = data / "logs/launch.log"
        assert log_path.is_file()
        log = log_path.read_text(errors="replace")
        assert "MISSING_ROM" in log and "preparation failed status=2" in log
        assert "[launcher] profile requested=optimized effective=optimized resolution=1024x768" in log
        assert (data / "cache").is_dir() and (data / "saves").is_dir() and (data / "config").is_dir()
        assert not (data / "cache/external-data.bin").exists()

        # Wrong/incompatible ROM + invalid cache: rejected without overwriting cache.
        rom = root / "baserom.z64"
        header = bytearray(64)
        header[:4] = bytes.fromhex("80371240")
        header[0x3E] = ord("J")  # wrong region
        header[0x3F] = 0
        rom.write_bytes(header + b"x" * 64)
        bad_rom_cache = data / "cache/baserom-decompressed.z64"
        bad_bundle = data / "cache/external-data.bin"
        bad_rom_cache.write_bytes(b"invalid rom cache")
        bad_bundle.write_bytes(b"invalid bundle")
        r = subprocess.run([str(optimized)], cwd=ports, env=runenv,
                           capture_output=True, text=True, timeout=60)
        assert r.returncode == 2, (r.returncode, r.stdout, r.stderr)
        log = log_path.read_text(errors="replace")
        assert "WRONG_ROM" in log and "cache ROM=" in log and "preparation failed status=2" in log
        assert bad_rom_cache.read_bytes() == b"invalid rom cache"
        assert bad_bundle.read_bytes() == b"invalid bundle"

        # Already-sealed ELF+recipe input path.
        sealed_dir = base / "sealed inputs"
        sealed_dir.mkdir()
        # Reuse the verified sealed files from extraction (copy before tamper only).
        # The extraction tree above has the sealed game.elf/recipe.
        already_elf = sealed_dir / "game.elf"
        already_recipe = sealed_dir / "recipe.json"
        shutil.copy2(root / "game.elf", already_elf)
        shutil.copy2(root / "recipe.json", already_recipe)
        sealed_out = outdir / "sealed-path.zip"
        sealed_report = outdir / "sealed-report.json"
        r = subprocess.run([
            sys.executable, str(ROOT / "tools/phase3/pack_phase3.py"),
            "--elf", str(already_elf), "--recipe", str(already_recipe),
            "--runtime-basis", "phase3-runtime", "--output", str(sealed_out),
            "--report", str(sealed_report),
        ], cwd=ROOT, env=env, capture_output=True, text=True, timeout=120)
        assert r.returncode == 0, (r.stdout, r.stderr)
        sealed_build = json.loads(sealed_report.read_text())
        assert sealed_build["runtime_input"] == "sealed-elf"
        assert sealed_build["elf_sha256"] == EXPECTED_BASELINE_ELF
        assert "note" not in sealed_build
        assert verify_zip(sealed_out)["zip_sha256"] == sealed_build["zip_sha256"]

    assert sha(BASELINE_RUNTIME) == before_runtime
    assert sha(BASELINE_LINK) == before_link
    if before_ref_zip is not None:
        assert sha(REFERENCE_ZIP) == before_ref_zip
    print("PASS: Phase 3 packager/verifier (reference runtime in temp, tamper rejection, extraction spaces, real missing/wrong ROM flows)")


test_package_with_reference_runtime()
