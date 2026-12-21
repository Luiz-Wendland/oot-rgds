#!/usr/bin/env python3
"""Local-only P0 candidate collection and finalization; no uploads or emulator.

The inventory collection does NOT authorize a new baseline. The frozen link
must pass the independently reviewed production baseline before sealing.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

from elfmini import Elf
from native_asset_pack import PIN
from native_build_stamp import native_digest, render
from native_workspace import BASE_NAME
from native_external_layout import image, verify
from native_local_output import new_output
from native_overlay_gate import (
    BASELINE_SHA256, RESERVATION_COUNT, OVERLAY_SPAN_COUNT, elf_comment,
    load_baseline, normalized_initializers, verify_build_baseline,
    verify_counts, verify_initializer_baseline,
)
from native_overlay_restore import PREFIX, locations
from native_payload_deps import collect, linked_initializers
from native_rom_overlay import derive
from native_rom_recipe import inventory
from native_seal_boot import seal
from package_banana import build_zip
from audit_package import audit_zip, check_zip_members
from prepare_rom import OUTPUT_SIZE, normalize

ROOT = Path(__file__).resolve().parents[1]
PAGE = 4096  # Pinned BananaOS 0.6.0 RG DS Plus kernel page size.
GATE = "tools/native_overlay_gate.py"
BASELINE = "contracts/native-overlay-baseline.json"
PY = sys.executable
BUILD = "build/rgds-native"
PLAN = "build/rgds-native-plan/plan.json"


def digest(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def json_write(path, data):
    with new_output(path) as file:
        file.write((json.dumps(data, indent=2, sort_keys=True) + "\n").encode())


def git(*args, root=ROOT):
    return subprocess.check_output(["git", "-C", str(root), *args])


def clean_source():
    if git("status", "--porcelain", "--untracked-files=no").strip():
        raise ValueError("use a clean committed native checkout")
    if git("ls-files", "--others", "--exclude-standard", "--",
           "port", BASE_NAME, "donor.lock", "tools").strip():
        raise ValueError("untracked native build inputs; use a clean detached checkout")
    return git("rev-parse", "HEAD").decode().strip()


def run(args, cwd=ROOT, capture=False):
    env = dict(os.environ, RGDS_PRIVATE_AUTOSAVE="0")
    for name in ("MAKEFLAGS", "MFLAGS", "MAKEOVERRIDES"):
        env.pop(name, None)
    print("P0 stage:", Path(str(args[0])).name,
          str(args[1]) if len(args) > 1 else "", flush=True)
    return subprocess.run([str(a) for a in args], cwd=cwd, env=env,
                          check=True, stdout=subprocess.PIPE if capture else None)


def distinct_index(rows, keys):
    result = {}
    for row in rows:
        key = tuple(row[k] for k in keys)
        if key in result:
            raise ValueError("duplicate inventory identity: " + repr(key))
        result[key] = row
    return result


def inventory_delta(old, new, keys, address_key):
    a, b = distinct_index(old, keys), distinct_index(new, keys)
    changed, moved = [], []
    for key in sorted(a.keys() & b.keys()):
        left, right = a[key], b[key]
        if ({k: v for k, v in left.items() if k != address_key} !=
                {k: v for k, v in right.items() if k != address_key}):
            changed.append({"old": left, "new": right})
        elif left[address_key] != right[address_key]:
            moved.append({"identity": list(key), "old": left[address_key],
                          "new": right[address_key]})
    return {"removed": [a[key] for key in sorted(a.keys() - b.keys())],
            "added": [b[key] for key in sorted(b.keys() - a.keys())],
            "changed": changed, "moved": moved}


def local_path(root, name):
    path = Path(name)
    if path.is_absolute() or ".." in path.parts:
        raise ValueError("invalid private evidence path")
    result = (root / path).resolve()
    if not result.is_relative_to(root) or not result.is_file():
        raise ValueError("missing or escaped private evidence: " + name)
    return result


def evidence_manifest(root, files):
    return {key: {"path": str(path.relative_to(root)), "sha256": digest(path)}
            for key, path in files.items()}


def verify_evidence(root, rows):
    result = {}
    for key, row in rows.items():
        path = local_path(root, row["path"])
        if digest(path) != row["sha256"]:
            raise ValueError("private evidence changed: " + key)
        result[key] = path
    return result


LINK_RECEIPT = "linked-build.json"
LINK_EVIDENCE = {"private", "private_raw", "runtime", "runtime_raw",
                 "plan", "stamp", "objects"}


def validate_link_receipt_header(receipt, current, current_digest):
    if (receipt.get("format") != 1 or
            receipt.get("status") != "private_full_link_verified" or
            receipt.get("source_commit") != current or
            receipt.get("source_sha256") != current_digest or
            receipt.get("donor") != PIN or receipt.get("page_size") != PAGE or
            receipt.get("runtime_tested") is not False or
            receipt.get("package_approved") is not False or
            set(receipt.get("evidence", {})) != LINK_EVIDENCE):
        raise ValueError("missing, invalid or stale full-link evidence; collect this exact checkout")


def verify_link_files(work, files, current):
    tree = work / "donor-build"
    if git("rev-parse", "HEAD", root=tree).decode().strip() != PIN:
        raise ValueError("donor revision differs")
    if clean_source() != current or files["stamp"].read_text() != render(ROOT, tree, files["plan"]):
        raise ValueError("source, donor or asset plan differs from linked build stamp")
    objects = files["objects"].read_text().splitlines()
    if not objects or len(set(objects)) != len(objects):
        raise ValueError("empty or duplicate code object manifest")
    verify(files["private"], files["runtime"], PAGE, require_loader_table=True)
    expected = load_baseline()["compiler_comment"]
    for key in ("private", "runtime"):
        if expected not in elf_comment(Elf(files[key])):
            raise ValueError("wrong SDK compiler identity; use the approved BananaOS SDK")
    return len(objects)


def record_link_candidate(work, source, files):
    count = verify_link_files(work, files, source)
    receipt = {
        "format": 1, "status": "private_full_link_verified",
        "source_commit": source, "source_sha256": native_digest(ROOT),
        "donor": PIN, "page_size": PAGE, "code_object_count": count,
        "runtime_tested": False, "package_approved": False,
        "evidence": evidence_manifest(work, files),
    }
    json_write(work / LINK_RECEIPT, receipt)
    print("Private complete link verified for", source, flush=True)
    print("Overlay review, packaging and physical validation remain pending.", flush=True)


def verify_link_candidate(args):
    work = args.workspace.resolve()
    receipt = json.loads((work / LINK_RECEIPT).read_text())
    source = clean_source()
    validate_link_receipt_header(receipt, source, native_digest(ROOT))
    files = verify_evidence(work, receipt["evidence"])
    count = verify_link_files(work, files, source)
    if count != receipt.get("code_object_count"):
        raise ValueError("code-object manifest count differs")
    print("private_full_link_verified:", source)
    print("code objects:", count)
    print("runtime sha256:", digest(files["runtime"]))
    print("No release or physical approval implied.")


def check_review_checkout(frozen, current):
    # Approve the exact frozen ELF, never rebuild it after changing the pin.
    # Its embedded native SHA would change and invalidate the approval.
    if frozen == current:
        return
    if not re.fullmatch(r"[0-9a-f]{40}", frozen):
        raise ValueError("invalid frozen source revision")
    subprocess.run(["git", "-C", str(ROOT), "merge-base", "--is-ancestor",
                    frozen, current], check=True)
    changed = set(git("diff", "--name-only", frozen, current, "--").decode().splitlines())
    if changed - {GATE, BASELINE}:
        raise ValueError("source changed after frozen build; collect a fresh candidate")
    previous = git("show", frozen + ":" + GATE)
    pattern = rb'(?m)^BASELINE_SHA256 = "[0-9a-f]{64}"$'
    expected, count = re.subn(pattern,
        ('BASELINE_SHA256 = "' + BASELINE_SHA256 + '"').encode(), previous)
    if count != 1 or expected != (ROOT / GATE).read_bytes():
        raise ValueError("review checkout changed the gate code, not just the pin")
    # load_baseline independently checks the committed file hash and schema.
    load_baseline()


def collect_candidate(args):
    source = clean_source()
    donor, work = args.donor.resolve(), args.workspace.resolve()
    if args.workspace.is_symlink() or work.exists() or work == ROOT or work == donor:
        raise ValueError("choose a fresh private workspace")
    if (ROOT in work.parents or donor in work.parents or
            work in ROOT.parents or work in donor.parents):
        raise ValueError("workspace must be outside both source repositories")
    if any(c.isspace() for p in (ROOT, donor, work) for c in str(p)):
        raise ValueError("native source/workspace paths cannot contain whitespace")
    if git("rev-parse", PIN + "^{commit}", root=donor).decode().strip() != PIN:
        raise ValueError("pinned donor is not available")
    os.umask(0o077)
    work.mkdir(mode=0o700, parents=True)
    tree = work / "donor-build"
    flags = ["--cc", args.cc, "--objcopy", args.objcopy,
             "--sdl-cflags=" + args.sdl_cflags, "--sdl-libs=" + args.sdl_libs]
    cmd = [PY, ROOT / "tools/build_native.py", "--donor", donor,
           "--worktree", tree, "--rom", args.rom.resolve(), "--stage", "elf",
           "--jobs", args.jobs, *flags]
    if args.mips_binutils_prefix:
        cmd += ["--mips-binutils-prefix", args.mips_binutils_prefix]
    run(cmd)
    plan = tree / PLAN
    make = ["make", "-C", tree, "-f", ROOT / "Makefile.native",
            "-j" + str(args.jobs), "CC=" + args.cc, "OBJCOPY=" + args.objcopy,
            "SDL_CFLAGS=" + args.sdl_cflags, "SDL_LIBS=" + args.sdl_libs,
            "RGDS_ASSET_PLAN=" + str(plan.parent), "TARGET_PAGE_SIZE=" + str(PAGE),
            "RGDS_PRIVATE_AUTOSAVE=0", "native-external-player"]
    run(make)
    players = list((tree / BUILD).glob("external-player.*"))
    if len(players) != 1 or not players[0].is_dir():
        raise ValueError("expected exactly one freshly linked player workspace")
    player = players[0]
    ref = tree / BUILD / "oot-rgds-native.elf"
    raw = tree / BUILD / "oot-rgds-native.unfixed.elf"
    runtime = player / "runtime.fixed"
    runtime_raw = player / "runtime.raw"
    mips = tree / "build/ntsc-1.0/oot-ntsc-1.0.elf"
    rom_path = tree / "baseroms/ntsc-1.0/baserom.z64"
    stamp = tree / BUILD / "generated/rgds_build_stamp.c"
    if (clean_source() != source or
            stamp.read_text() != render(ROOT, tree, plan)):
        raise ValueError("source or build identity changed during collection")
    # Record compile/link separately from the stricter overlay and
    # distribution gates. A later inventory failure does not erase a
    # genuinely completed private link, or turn it into a release.
    record_link_candidate(work, source, {
        "private": ref, "private_raw": raw, "runtime": runtime,
        "runtime_raw": runtime_raw, "plan": plan, "stamp": stamp,
        "objects": player / "code-objects.txt",
    })
    baseline = load_baseline()
    objects = (player / "code-objects.txt").read_text().splitlines()
    if not objects or len(set(objects)) != len(objects):
        raise ValueError("empty or duplicate code object manifest")
    audit = collect(tree, objects)
    if not audit["missing_object_or_depfile"]:
        audit["linked_initializers"] = linked_initializers(
            tree, objects, audit["objects_to_review"], runtime)
    audit_path = work / "audit.json"
    json_write(audit_path, audit)
    linked = audit.get("linked_initializers", {})
    if audit["missing_object_or_depfile"] or linked.get("unmapped_initializers"):
        raise ValueError("incomplete linked initializer audit; inspect local audit.json")
    elf, reserved, loads = image(runtime)
    observed = normalized_initializers(linked["file_backed_initializers"])
    reservations = sorted(
        ({"name": s.name, "address": s.addr, "size": s.size}
         for s in reserved.values()), key=lambda row: row["name"])
    review = {
        "status": "unapproved_observations",
        "source_commit": source, "source_sha256": native_digest(ROOT),
        "baseline_sha256": BASELINE_SHA256, "donor": PIN,
        "compiler_comments": elf_comment(elf),
        "candidate_sha256": digest(runtime), "audit_sha256": digest(audit_path),
        "initializer_count": len(observed), "reservation_count": len(reservations),
        "initializer_delta": inventory_delta(baseline["initializers"], observed,
                                              ("object", "symbol"), "build_address"),
        "reservation_delta": inventory_delta(baseline["base_reservations"], reservations,
                                             ("name",), "address"),
        "observed_initializers": observed, "observed_reservations": reservations,
    }
    json_write(work / "review.json", review)
    # Never continue to a seal if the inventory is incomplete. The review
    # report is retained even when counts or reconstruction fail.
    verify_counts(len(reserved), len(observed), len(observed))
    if baseline["compiler_comment"] not in review["compiler_comments"]:
        raise ValueError("wrong SDK compiler identity; use the approved BananaOS SDK")
    with rom_path.open("rb") as f:
        rom = normalize(f.read(OUTPUT_SIZE + 1))
    plan_data = json.loads(plan.read_text())
    recipe = inventory(rom, plan_data, mips, ref, raw, tree,
                       work / "coverage.json", tree / BUILD / "grouped")
    json_write(work / "base-recipe.json", recipe)
    if recipe["unresolved"] or len(recipe["ranges"]) != RESERVATION_COUNT:
        raise ValueError("incomplete base recipe; inspect local coverage.json")
    overlay = sorted(derive(rom, tree, Elf(mips), runtime, runtime_raw,
                            audit, plan_data), key=lambda row: row["address"])
    verify_counts(len(reserved), len(observed), len(overlay))
    spans = sorted((row["build_address"], row["size"]) for row in observed)
    target = locations(elf, reserved, loads, spans, PAGE)
    original, orig_sections, orig_loads = image(ref)
    origins = locations(original, orig_sections, orig_loads, spans, PAGE)
    if [(r["name"], r["address"], r["size"]) for r in overlay] != [x[:3] for x in target]:
        raise ValueError("reconstructed overlay identities do not match linked audit")
    for dest, origin, row in zip(target, origins, overlay):
        _, _, size, off, owner = dest
        other = origin[3]
        data = elf.data[off:off + size]
        if (owner != origin[4] or data != original.data[other:other + size] or
                hashlib.sha256(data).hexdigest() != row["sha256"]):
            raise ValueError("overlay differs between matching links: " + dest[0])
    json_write(work / "overlay-observations.json", overlay)
    check = "matches_existing_pin"
    try:
        verify_build_baseline(elf, reserved, baseline)
        verify_initializer_baseline(linked, baseline)
    except ValueError:
        check = "independent_review_required"
    evidence = {
        "rom": rom_path, "mips": mips, "plan": plan, "private": ref,
        "private_raw": raw, "runtime": runtime, "runtime_raw": runtime_raw,
        "objects": player / "code-objects.txt", "stamp": stamp, "audit": audit_path,
        "base_recipe": work / "base-recipe.json",
        "overlay": work / "overlay-observations.json", "review": work / "review.json",
    }
    json_write(work / "collected.json", {
        "format": 1, "source_commit": source, "page_size": PAGE,
        "status": check, "evidence": evidence_manifest(work, evidence),
        "base_ranges": len(recipe["ranges"]), "overlay_ranges": len(overlay),
        "runtime_tested": False,
    })
    print("P0 collection:", check)
    print("Private evidence:", work / "collected.json")
    print("No seal, package, approval, runtime test or upload performed.")


def finish_candidate(args):
    os.umask(0o077)
    current = clean_source()
    work = args.workspace.resolve()
    manifest = json.loads((work / "collected.json").read_text())
    if manifest.get("format") != 1 or manifest.get("page_size") != PAGE:
        raise ValueError("invalid collection manifest")
    check_review_checkout(manifest["source_commit"], current)
    files = verify_evidence(work, manifest["evidence"])
    baseline = load_baseline()
    elf, sections, _ = image(files["runtime"])
    # Production gate, no override or fixture baseline.
    verify_build_baseline(elf, sections, baseline)
    audit = json.loads(files["audit"].read_text())
    verify_initializer_baseline(audit["linked_initializers"], baseline)
    if os.sysconf("SC_PAGESIZE") != PAGE:
        raise ValueError("fresh package preparation must run on a 4 KiB-page Linux host")
    tree = work / "donor-build"
    if git("rev-parse", "HEAD", root=tree).decode().strip() != PIN:
        raise ValueError("donor worktree changed")
    out = Path(tempfile.mkdtemp(prefix="finish-", dir=work))
    recipe_path = out / "overlay-recipe.json"
    run([PY, ROOT / "tools/native_rom_overlay.py",
         "--rom", files["rom"], "--donor", tree, "--reference", files["mips"],
         "--runtime", files["runtime"], "--runtime-raw", files["runtime_raw"],
         "--audit", files["audit"], "--plan", files["plan"],
         "--base-recipe", files["base_recipe"], "--output", recipe_path])
    recipe = json.loads(recipe_path.read_text())
    observed = [row for row in recipe["ranges"] if row["name"].startswith(PREFIX)]
    if observed != json.loads(files["overlay"].read_text()):
        raise ValueError("overlay reconstruction changed since independent review")
    with files["rom"].open("rb") as f:
        rom = normalize(f.read(OUTPUT_SIZE + 1))
    game = out / "game.elf"
    bound = seal(files["runtime"], files["private"], recipe, rom,
                 args.strip, game, PAGE, audit)
    del rom
    sealed_recipe = out / "recipe.json"
    json_write(sealed_recipe, bound)
    package = out / "oot-rgds-plus-candidate.zip"
    report, sha = build_zip(game, sealed_recipe, package)
    if audit_zip(package) != report:
        raise ValueError("archive audit differs from staged package audit")
    # Exercise exactly the packaged scripts in a clean extraction. Only
    # the original user ROM is supplied; do not copy developer caches.
    clean = out / "clean-install"
    clean.mkdir()
    with zipfile.ZipFile(package) as archive:
        check_zip_members(archive)
        archive.extractall(clean)
    app = clean / "oot-rgds-plus"
    prep = app / "prep"
    local_rom = clean / "baserom.z64"
    with files["rom"].open("rb") as src, new_output(local_rom) as dst:
        for chunk in iter(lambda: src.read(1024 * 1024), b""):
            dst.write(chunk)
    cache = clean / "cache"
    decompressed, payload = cache / "baserom-decompressed.z64", cache / "external-data.bin"
    run([PY, "-B", prep / "prepare_rom.py", local_rom, decompressed], cwd=clean)
    run([PY, "-B", prep / "prepare_native.py", "--runtime", app / "game.elf",
         "--recipe", app / "recipe.json", "--rom", decompressed,
         "--output", payload], cwd=clean)
    run([PY, "-B", "-c",
         "import json,sys; from pathlib import Path; "
         "sys.path.insert(0,sys.argv[1]); from prepare_native import verify_bundle; "
         "p=Path(sys.argv[2]); r=Path(sys.argv[3]); e=Path(sys.argv[4]); "
         "ok,why=verify_bundle(p,json.loads(r.read_text()),e,4096); "
         "print(why); sys.exit(0 if ok else 1)",
         prep, payload, app / "recipe.json", app / "game.elf"], cwd=clean)
    json_write(out / "result.json", {
        "status": "private_package_and_host_preparation_pass",
        "frozen_source_commit": manifest["source_commit"],
        "review_commit": current, "baseline_sha256": BASELINE_SHA256,
        "package_sha256": sha, "audit": report, "bundle_sha256": digest(payload),
        "game_boot_tested": False, "physical_tested": False,
        "redistribution_rights_approved": False,
    })
    print("Private package and fresh host ROM preparation verified:", out / "result.json")
    print("Physical first boot, gameplay and redistribution review remain required.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    scan = modes.add_parser("collect", help="fresh private build and unapproved inventory evidence")
    scan.add_argument("--workspace", type=Path, required=True)
    scan.add_argument("--donor", type=Path, required=True)
    scan.add_argument("--rom", type=Path, required=True)
    for opt in ("cc", "objcopy", "sdl-cflags", "sdl-libs"):
        scan.add_argument("--" + opt, required=True)
    scan.add_argument("--mips-binutils-prefix")
    scan.add_argument("--jobs", type=int, default=8)
    link = modes.add_parser("verify-link", help="recheck full private link for the exact current source")
    link.add_argument("--workspace", type=Path, required=True)
    finish = modes.add_parser("finish", help="seal only an independently pinned frozen link")
    finish.add_argument("--workspace", type=Path, required=True)
    finish.add_argument("--strip", required=True)
    args = parser.parse_args()
    try:
        if args.mode == "collect":
            if not 1 <= args.jobs <= 32:
                raise ValueError("jobs must be between 1 and 32")
            collect_candidate(args)
        elif args.mode == "verify-link":
            verify_link_candidate(args)
        else:
            finish_candidate(args)
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, "P0 stopped: " + str(exc) + "\nPrivate workspace preserved.\n")


if __name__ == "__main__":
    main()
