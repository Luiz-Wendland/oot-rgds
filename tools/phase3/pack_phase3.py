#!/usr/bin/env python3
"""Build the Phase 3 experimental BananaOS ZIP with profiles and launchers.

Inputs are either an already sealed ROM-free runtime + recipe.json, or an
unsealed link runtime + link-report.json + AArch64 strip binary (the same
independent sealing path used by tools/native_romfree_package.py). The
archive is verified by tools/phase3/verify_phase3_zip.py before the optional
build report is written. No ROM, saves, cache or credentials are packaged.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(HERE))

from audit_package import prep_closure
from native_local_output import new_output
from native_romfree_build import source_contract, KINDS
from native_romfree_package import reference_contract, seal
from native_romfree_recipe import encoded
from profile_table import RUNTIME_ROOT, PROFILES, launcher_text
from verify_phase3_zip import expected_profiles_json, verify_zip

ZIP_DATE = (2026, 1, 1, 0, 0, 0)


def file_sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def git_head():
    return subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD"], text=True).strip()


def verify_link_receipt(receipt, runtime, contracts_root, *, allow_ancestor=False):
    """Like native_romfree_package.verify_link_receipt. For a real Phase 3
    runtime the receipt must be from the exact HEAD being packaged; an
    ancestor receipt is accepted only for the explicit read-only reference
    baseline packaging test (runtime_basis=reference-baseline)."""
    head = git_head()
    commit = receipt.get("source_commit")
    if not isinstance(commit, str) or len(commit) != 40:
        raise ValueError("invalid or missing link receipt source_commit")
    if commit != head:
        if not allow_ancestor:
            raise ValueError(
                "link receipt source_commit does not match HEAD for a Phase 3 runtime; "
                "rebuild the runtime from this exact commit (ancestor receipts accepted "
                "only for runtime_basis=reference-baseline)")
        proc = subprocess.run(["git", "-C", str(ROOT), "merge-base", "--is-ancestor", commit, head],
                              capture_output=True)
        if proc.returncode != 0:
            raise ValueError("link receipt source_commit is not HEAD or an ancestor of HEAD")
    if (receipt.get("status") != "source_only_full_link_verified_unsealed" or
        receipt.get("runtime_sha256") != file_sha(runtime) or
        receipt.get("runtime_bytes") != Path(runtime).stat().st_size or
        receipt.get("reservations") != 1006 or
        receipt.get("package_approved") is not False or
        receipt.get("physical_test") is not False or
        receipt.get("runtime_reconstruction_verified") is not False or
        receipt.get("contracts") != {kind: source_contract(contracts_root, kind)[1] for kind in KINDS}):
        raise ValueError("stale or mismatched complete source-only link receipt")
    return commit


def prepare_sealed_recipe(runtime, link_report, strip, work, *, allow_ancestor=False):
    receipt = json.loads(Path(link_report).read_text())
    verify_link_receipt(receipt, runtime, ROOT / "contracts", allow_ancestor=allow_ancestor)
    data, digest = reference_contract(ROOT / "contracts")
    game = work / "game.elf"
    recipe = seal(Path(runtime), data, digest, str(strip), game, 4096)
    recipe_path = work / "recipe.json"
    recipe_path.write_bytes(encoded(recipe) + b"\n")
    return game, recipe_path, receipt


def copy_file(src, dst, mode):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dst)
    dst.chmod(mode)


def stage_package(stage, elf, recipe):
    app = stage / RUNTIME_ROOT
    prep = app / "prep"
    prep.mkdir(parents=True)

    # Launchers live at the Ports root beside the fixed experimental folder.
    for name, spec in PROFILES.items():
        src = HERE / "launchers" / spec["launcher"]
        text = launcher_text(name, spec)
        if src.read_bytes().decode() != text:
            raise ValueError(f"static launcher drift: {src.name}")
        copy_file(src, stage / spec["launcher"], 0o755)
        (stage / spec["launcher"]).chmod(0o755)

    copy_file(elf, app / "game.elf", 0o755)
    copy_file(recipe, app / "recipe.json", 0o644)
    copy_file(ROOT / "THIRD_PARTY_NOTICES.md", app / "THIRD_PARTY_NOTICES.md", 0o644)
    copy_file(HERE / "INSTALL_PHASE3.md", app / "INSTALL.md", 0o644)
    copy_file(HERE / "README_PHASE3.md", app / "README-PHASE3.md", 0o644)
    (app / "profiles.json").write_bytes(expected_profiles_json())
    (app / "profiles.json").chmod(0o644)
    copy_file(HERE / "phase3-launch.sh", app / "phase3-launch.sh", 0o755)
    copy_file(HERE / "coexist.py", app / "phase3_coexist.py", 0o755)
    for name in prep_closure():
        copy_file(TOOLS / name, prep / name, 0o644)
    return stage


def write_zip(stage, output):
    with new_output(output) as raw:
        with zipfile.ZipFile(raw, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            for path in sorted(stage.rglob("*")):
                rel = path.relative_to(stage).as_posix()
                if path.is_dir():
                    info = zipfile.ZipInfo(rel.rstrip("/") + "/", date_time=ZIP_DATE)
                    info.external_attr = ((stat.S_IFDIR | 0o755) << 16) | 0x10
                    zf.writestr(info, b"")
                else:
                    info = zipfile.ZipInfo(rel, date_time=ZIP_DATE)
                    mode = stat.S_IMODE(path.stat().st_mode) & 0o777
                    info.external_attr = (stat.S_IFREG | mode) << 16
                    zf.writestr(info, path.read_bytes())


def build_phase3_zip(elf, recipe, output, *, report=None, runtime_basis="phase3-runtime",
                     runtime_input="sealed-elf", source_commit=None,
                     link_report=None, seal_report=None):
    output = Path(output)
    elf = Path(elf)
    recipe = Path(recipe)
    if not elf.is_file() or not recipe.is_file():
        raise ValueError("runtime and recipe files are required")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="rgds-p3-pack-") as tmp:
        stage = stage_package(Path(tmp), elf, recipe)
        write_zip(stage, output)
    try:
        audit = verify_zip(output)
    except Exception:
        try:
            output.unlink()
        except OSError:
            pass
        raise

    result = {
        "schema": 1,
        "status": "phase3_experimental_zip_built",
        "archive": output.name,
        "zip_sha256": audit["zip_sha256"],
        "zip_bytes": output.stat().st_size,
        "runtime_basis": runtime_basis,
        "runtime_input": runtime_input,
        "elf_sha256": audit["runtime"]["elf_sha256"],
        "recipe_sha256": audit["runtime"]["recipe_sha256"],
        "reference_contract_sha256": audit["runtime"]["reference_contract_sha256"],
        "source_commit": source_commit or git_head(),
        "link_report_sha256": file_sha(link_report) if link_report else None,
        "seal_report_sha256": file_sha(seal_report) if seal_report else None,
        "audit": audit,
        "physical_test": False,
        "package_approved": False,
        "public_release_approved": False,
        "runtime_reconstruction_verified": False,
    }
    if runtime_basis == "reference-baseline":
        result["note"] = ("Offline packaging test used the read-only reference baseline runtime "
                          "(reference/baseline-player/runtime.fixed + link-report.json); "
                          "the real reference package was not modified. Replace with the integrated "
                          "Phase 3 runtime before device testing.")
    if report:
        report = Path(report)
        if report.exists():
            raise ValueError(f"report already exists: {report}")
        with new_output(report) as f:
            f.write((json.dumps(result, indent=2, sort_keys=True) + "\n").encode())
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    src = p.add_mutually_exclusive_group(required=True)
    src.add_argument("--elf", type=Path, help="already sealed ROM-free game.elf")
    src.add_argument("--runtime", type=Path, help="unsealed runtime.fixed for link-receipt sealing")
    p.add_argument("--recipe", type=Path, help="recipe.json matching --elf")
    p.add_argument("--link-report", type=Path, help="unsealed link receipt for --runtime")
    p.add_argument("--strip", type=Path, help="AArch64 strip for --runtime sealing")
    p.add_argument("--output", type=Path, required=True, help="output experimental ZIP")
    p.add_argument("--report", type=Path, help="optional build/audit report output (new file)")
    p.add_argument("--seal-report", type=Path, help="optional sealing/link report metadata input")
    p.add_argument("--runtime-basis", default="phase3-runtime",
                   help="provenance label, e.g. phase3-runtime or reference-baseline")
    a = p.parse_args()
    try:
        if a.seal_report and not a.seal_report.is_file():
            raise ValueError("--seal-report file not found")
        if a.elf:
            if not a.recipe:
                raise ValueError("--elf requires --recipe")
            result = build_phase3_zip(a.elf, a.recipe, a.output, report=a.report,
                                      runtime_basis=a.runtime_basis,
                                      runtime_input="sealed-elf",
                                      seal_report=a.seal_report)
        else:
            if not a.link_report or not a.strip:
                raise ValueError("--runtime requires --link-report and --strip")
            with tempfile.TemporaryDirectory(prefix="rgds-p3-seal-") as tmp:
                work = Path(tmp)
                game, recipe_path, receipt = prepare_sealed_recipe(
                    a.runtime, a.link_report, a.strip, work,
                    allow_ancestor=(a.runtime_basis == "reference-baseline"))
                result = build_phase3_zip(game, recipe_path, a.output, report=a.report,
                                          runtime_basis=a.runtime_basis,
                                          runtime_input="unsealed-link-receipt",
                                          source_commit=receipt["source_commit"],
                                          link_report=a.link_report,
                                          seal_report=a.seal_report)
        print(f"Built Phase 3 experimental ZIP: {a.output} (sha256={result['zip_sha256']}, "
              f"basis={result['runtime_basis']})")
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError,
            zipfile.BadZipFile) as exc:
        p.exit(1, f"Phase 3 package build failed: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
