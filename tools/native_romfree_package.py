#!/usr/bin/env python3
"""Seal/package a source-only ARM64 candidate without access to the ROM.

This is the new v2 review-candidate path. The existing v1 independent
reference/baseline gate is NOT bypassed or modified. v2 uses the same
independent P0 symbol/source inventory, a byte-verified portable reference
contract, exact actual link symbol bindings and authenticated rebasing.
No public release approval; ROM/device acceptance remains separate.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from elfmini import Elf, SHF_ALLOC, SHF_WRITE, SHF_EXEC, SHT_PROGBITS
from native_bundle_format import BOOT_TRUST, PAGE_SIZES
from native_external_layout import image, verify_loader_table, verify_reservations
from native_gfx_fixups import dynamic_relocations
from native_local_output import new_output
from native_overlay_gate import BASELINE_SHA256, load_baseline, elf_comment, verify_counts
from native_overlay_restore import (
    COUNT, SPAN, AUDIT_DIGEST, RECIPE_DIGEST, MAX_SEALED_SPANS,
    read_spans, read_audit_digest, read_recipe_digest, table, locations)
from native_romfree_auth import ROMFREE_FLAG, manifest_bytes, verify_trust, sha
from native_romfree_recipe import bind, validate_contract, encoded
from native_romfree_build import source_contract, KINDS

ROOT=Path(__file__).resolve().parents[1]


def reference_contract(root):
    data,digest=source_contract(root,"recipe")
    validate_contract(data)
    return data,digest


def trust_section(elf):
    rows=[s for s in elf.sections if s.name==".rgds_boot_trust"]
    if len(rows)!=1:
        raise ValueError("expected exactly one startup trust section")
    sec=rows[0]
    if (sec.type!=SHT_PROGBITS or sec.size!=BOOT_TRUST.size or
            sec.flags&(SHF_ALLOC|SHF_WRITE|SHF_EXEC)!=SHF_ALLOC):
        raise ValueError("startup trust is not immutable file-backed data")
    aliases=Counter(addr for name,addr,*_ in elf.symbols() if name=="__rgds_external_boot")
    if aliases!={sec.addr:1}:
        raise ValueError("source-only runtime does not enable external startup")
    return sec


def overlay_identity_digest(recipe):
    rows=[{k:r[k] for k in ("identity","address","size")} for r in recipe["ranges"]
          if r["identity"][0]=="overlay"]
    return sha(encoded({"baseline":BASELINE_SHA256,
                        "reference":recipe["reference_contract_sha256"],
                        "overlay":rows}))


def check_compiler(elf):
    if load_baseline()["compiler_comment"] not in elf_comment(elf):
        raise ValueError("wrong BananaOS compiler identity")


def make_bound(data,digest,elf,sections,loads,page_size, *, fixture=False):
    rows,spans=bind(data,elf,sections,loads,page_size,fixture=fixture)
    if not fixture:
        verify_counts(len(sections),len(spans),len(spans))
    if len(spans)>MAX_SEALED_SPANS:
        raise ValueError("too many overlay restore spans")
    recipe={"format":2,"unresolved":[],"reference_contract_sha256":digest,"ranges":rows}
    manifest_bytes(recipe)
    return recipe,spans


def audit_sealed(elf,sections,loads,recipe,page_size,contracts=None, *, fixture_data=None):
    """Independently rebind every actual packaged ELF symbol (not a receipt).

    fixture_data is internal to tests, not accepted by the production CLI.
    Production always checks the tracked contract and existing P0 baseline.
    """
    fixture=fixture_data is not None
    data,digest=fixture_data if fixture else reference_contract(contracts or ROOT/"contracts")
    if not fixture:check_compiler(elf)
    sec=trust_section(elf)
    bound,spans=make_bound(data,digest,elf,sections,loads,page_size,fixture=fixture)
    bound["runtime_sha256"]=sha(elf.data).hex()
    if recipe!=bound:
        raise ValueError("packaged recipe differs from independently rebound reference")
    if read_spans(elf)!=spans:
        raise ValueError("overlay restore table differs from audited symbolic spans")
    if read_audit_digest(elf)!=overlay_identity_digest(recipe):
        raise ValueError("overlay restore table not bound to audited identities")
    identity,manifest=verify_trust(elf,recipe,page_size)
    if read_recipe_digest(elf)!=sha(manifest):
        raise ValueError("overlay restore table not bound to the exact v2 recipe")
    canonical=bytearray(elf.data)
    canonical[sec.off:sec.off+sec.size]=bytes(sec.size)
    if sha(canonical)!=identity:
        raise ValueError("sealed executable identity does not match exact packaged code")
    if any(s.name.startswith((".debug_",".zdebug_")) for s in elf.sections):
        raise ValueError("candidate contains unexpected debug payload")
    return locations(elf,sections,loads,spans,page_size,zero=True)


def seal(unsealed,data,digest,strip,out,page_size, *, fixture=False):
    elf,sections,loads=image(unsealed)
    if not fixture:check_compiler(elf)
    sec=trust_section(elf)
    restore=table(elf)
    if any(elf.section_bytes(sec)) or restore is None or any(elf.section_bytes(restore)):
        raise ValueError("expected fresh unsealed code-only runtime and restore table")
    recipe,spans=make_bound(data,digest,elf,sections,loads,page_size,fixture=fixture)
    relocs=tuple(dynamic_relocations(elf))
    if any(r<addr+size and addr<r+8 for addr,size in spans for r in relocs):
        raise ValueError("dynamic relocation overlaps an overlay restore span")
    manifest=manifest_bytes(recipe)
    raw=bytearray(elf.data)
    COUNT.pack_into(raw,restore.off,len(spans))
    for i,(addr,size) in enumerate(spans):
        SPAN.pack_into(raw,restore.off+COUNT.size+i*SPAN.size,addr,size)
    off=restore.off+COUNT.size+len(spans)*SPAN.size
    AUDIT_DIGEST.pack_into(raw,off,overlay_identity_digest(recipe))
    RECIPE_DIGEST.pack_into(raw,off+AUDIT_DIGEST.size,sha(manifest))
    # Retain non-debug symbol identities so the archive auditor can
    # independently resolve every pointer in the *actual packaged ELF*.
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/"player"
        stage.write_bytes(raw)
        subprocess.run([strip,"--strip-debug",str(stage)],check=True)
        e,parts,loads=image(stage)
        s=trust_section(e)
        if any(e.section_bytes(s)):raise ValueError("stripping changed trust record")
        identity=sha(e.data)
        final=bytearray(e.data)
        final[s.off:s.off+s.size]=BOOT_TRUST.pack(page_size|ROMFREE_FLAG,identity,sha(manifest))
        stage.write_bytes(final)
        recipe["runtime_sha256"]=sha(final).hex()
        e,parts,loads=image(stage)
        audit_sealed(e,parts,loads,recipe,page_size,fixture_data=(data,digest) if fixture else None)
        with new_output(out) as f:
            f.write(final)
    out.chmod(0o700)
    return recipe


def verify_link_receipt(receipt,runtime,root):
    commit=subprocess.check_output(["git","-C",str(ROOT),"rev-parse","HEAD"],text=True).strip()
    if (receipt.get("status")!="source_only_full_link_verified_unsealed" or
        receipt.get("source_commit")!=commit or
        receipt.get("runtime_sha256")!=sha(runtime.read_bytes()).hex() or
        receipt.get("runtime_bytes")!=runtime.stat().st_size or
        receipt.get("reservations")!=1006 or
        receipt.get("package_approved") is not False or receipt.get("physical_test") is not False or
        receipt.get("runtime_reconstruction_verified") is not False or
        receipt.get("contracts")!={kind:source_contract(root,kind)[1] for kind in KINDS}):
        raise ValueError("stale or mismatched complete source-only link receipt")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--runtime",type=Path,required=True)
    p.add_argument("--link-report",type=Path,required=True)
    p.add_argument("--strip",required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--report",type=Path,required=True)
    a=p.parse_args()
    try:
        from package_banana import build_zip
        from audit_package import audit_zip
        root=ROOT/"contracts"
        verify_link_receipt(json.loads(a.link_report.read_text()),a.runtime,root)
        data,digest=reference_contract(root)
        with tempfile.TemporaryDirectory(dir=a.output.parent) as tmp:
            temp=Path(tmp)
            game=temp/"game.elf"
            recipe=seal(a.runtime,data,digest,a.strip,game,4096)
            recipe_path=temp/"recipe.json"
            recipe_path.write_bytes(encoded(recipe)+b"\n")
            report,zip_sha=build_zip(game,recipe_path,a.output)
            if audit_zip(a.output)!=report:raise ValueError("staged and ZIP audit disagree")
        proof={"status":"source_only_zip_review_candidate",
               "source_commit":json.loads(a.link_report.read_text())["source_commit"],
               "zip_sha256":zip_sha,"reference_contract_sha256":digest,"audit":report,
               "runtime_reconstruction_verified":False,"physical_test":False,
               "public_release_approved":False}
        with new_output(a.report) as f:f.write(encoded(proof)+b"\n")
        print("ROM-free ZIP built and archive-audited (private review candidate):",zip_sha)
    except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as exc:
        p.exit(1,"Source-only package rejected: "+str(exc)+"\n")


if __name__=="__main__":
    main()
