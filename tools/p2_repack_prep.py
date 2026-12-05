#!/usr/bin/env python3
"""Repackage a hash-pinned audited P2 ELF with reviewed preparation fixes."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile
from audit_package import audit_zip, ROOT_DIR, check_zip_members
from package_banana import build_zip

ROOT=Path(__file__).resolve().parents[1]
# Exact integrated candidate physically tested in issues #6/#7.
BASE_COMMIT="af161d39cedc1e083de0a61f67e2c44f959cde44"
BASE_ZIP="f886fdf32f5398462f7e61b4fb80356c4756cd960d417ebc2c161b930176eeb8"
ELF_SHA="7d5a7d427569ee2718fa46d3eb8d49c5d6377df4815ea8ce9777616ea884f134"
RECIPE_SHA="1bad9f4b7f8cfaf9f90925bedf32aa75a26e56849a01c6297be3494b60f5dd27"
PACKAGE_RECEIPT_SHA="231bdb8cd3fcdd2bef25ccdfad02ffa941e9a84904296b544ed1ebcb25be7d22"
LINK_RECEIPT_SHA="0cd67836966f9b2edf6fcb3624d03d5dadac9f184b86332b97cae124bee4055e"

def sha(data):
    return hashlib.sha256(data).hexdigest()

def require(ok,message):
    if not ok:raise ValueError(message)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("base",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("receipt",type=Path)
    a=p.parse_args()
    original=a.base/"oot-rgds-plus-p2-candidate.zip"
    package_raw=(a.base/"package-report.json").read_bytes()
    link_raw=(a.base/"link-report.json").read_bytes()
    base_report=json.loads(package_raw)
    manifest=json.loads((a.base/"p2-candidate-manifest.json").read_text())
    require(manifest["schema"]==2,"incorrect base manifest schema")
    require(sha(package_raw)==PACKAGE_RECEIPT_SHA==manifest["package_receipt_sha256"],"base package receipt mismatch")
    require(sha(link_raw)==LINK_RECEIPT_SHA==manifest["link_receipt_sha256"],"base link receipt mismatch")
    require(manifest["candidate_recipe_sha256"]==RECIPE_SHA,"base recipe receipt mismatch")
    require(manifest["physical_validation"] is False and manifest["public_release_approved"] is False,"incorrect manifest acceptance")
    require(sha(original.read_bytes())==BASE_ZIP==base_report["zip_sha256"]==manifest["candidate_zip_sha256"],"base ZIP identity mismatch")
    require(base_report["source_commit"]==manifest["source_commit"]==BASE_COMMIT,"base source mismatch")
    require(base_report["audit"]["elf_sha256"]==manifest["candidate_elf_sha256"]==ELF_SHA,"base ELF receipt mismatch")
    require(base_report["status"]=="source_only_zip_review_candidate" and not base_report["runtime_reconstruction_verified"] and not base_report["physical_test"],"incorrect base acceptance")
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        with zipfile.ZipFile(original) as z:
            # The exact pinned whole-archive digest authenticates the
            # original closure. Read only the two reviewed members.
            require(z.testzip() is None,"base ZIP CRC failure")
            elf=z.read(ROOT_DIR+"/game.elf")
            recipe=z.read(ROOT_DIR+"/recipe.json")
        require(sha(elf)==ELF_SHA,"base ELF identity mismatch")
        require(sha(recipe)==RECIPE_SHA and json.loads(recipe)["runtime_sha256"]==ELF_SHA,"base recipe identity mismatch")
        (work/"game.elf").write_bytes(elf)
        (work/"recipe.json").write_bytes(recipe)
        report,digest=build_zip(work/"game.elf",work/"recipe.json",a.output)
    require(report==audit_zip(a.output) and report["elf_sha256"]==ELF_SHA,"hotfix archive audit mismatch")
    with zipfile.ZipFile(a.output) as z:
        check_zip_members(z)
        require(z.testzip() is None,"hotfix CRC failure")
        require(z.read(ROOT_DIR+"/game.elf")==elf and z.read(ROOT_DIR+"/recipe.json")==recipe,"runtime/recipe changed")
    receipt={"schema":1,"status":"p2_prep_hotfix_archive_audited_device_pending",
             "runtime_source_commit":BASE_COMMIT,
             "preparation_source_commit":subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip(),
             "base_zip_sha256":BASE_ZIP,"zip_sha256":digest,"elf_sha256":ELF_SHA,
             "recipe_sha256":sha(recipe),"base_package_receipt_sha256":PACKAGE_RECEIPT_SHA,
             "base_link_receipt_sha256":LINK_RECEIPT_SHA,"audit":report,"runtime_reconstruction_verified":False,
             "physical_test":False,"public_release_approved":False}
    a.receipt.write_text(json.dumps(receipt,indent=2,sort_keys=True)+"\n")
    print("PASS: exact same P2 game ELF and recipe, reviewed preparation closure, independent ROM-free ZIP audit")
    print(json.dumps(receipt,indent=2,sort_keys=True))

if __name__=="__main__":
    main()
