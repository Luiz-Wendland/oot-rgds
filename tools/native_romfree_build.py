#!/usr/bin/env python3
"""Prepare and verify an actual independent ARM64 link (not a release).

No ROM arguments, no private repo checkout, no generated asset contents,
no MIPS or prior ARM64 ELF. Every required input is a tracked, reviewed
structural contract. Existing P0 sealing remains a separate mandatory gate.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

from elfmini import Elf, SHT_NOBITS, SHT_PROGBITS
from native_asset_pack import PIN
from native_romfree_headers import materialize as headers
from native_romfree_layout import validate, donor_inputs, materialize as layout, verify_relinked
from native_romfree_audio import generate, generate_sizes
from native_romfree_tables import materialize as tables
from native_romfree_payload import materialize as payload, validate_contract, INLINE
from native_external_layout import image
from native_gfx_fixups import checked_link, write_patched

ROOT=Path(__file__).resolve().parents[1]
KINDS=("declarations","layout","tables","payload")


def digest(b):
    return hashlib.sha256(b).hexdigest()


def clean_donor(donor):
    if subprocess.check_output(["git","-C",str(donor),"rev-parse","HEAD"],text=True).strip()!=PIN:
        raise ValueError("wrong donor revision")
    for path in ("extracted","build/ntsc-1.0","baseroms/ntsc-1.0/baserom.z64",
                 "baseroms/ntsc-1.0/baserom-decompressed.z64"):
        if (donor/path).exists() or (donor/path).is_symlink():
            raise ValueError("source-only build refuses reference inputs: "+path)


def source_contract(root,kind):
    base=root/("romfree-"+kind)
    raw_path=base.with_suffix(".json")
    gz=base.with_suffix(".json.gz")
    proof=json.loads(base.with_suffix(".provenance.json").read_text())
    if gz.is_file():
        packed=gz.read_bytes()
        if digest(packed)!=proof["gzip_sha256"]:
            raise ValueError("compressed contract hash mismatch: "+kind)
        raw=gzip.decompress(packed)
    else:
        raw=raw_path.read_bytes()
    if len(raw)>32*1024*1024 or digest(raw)!=proof["source_sha256"] or len(raw)!=proof["raw_bytes" if "raw_bytes" in proof else "source_bytes"]:
        raise ValueError("structural contract raw identity mismatch: "+kind)
    data=json.loads(raw)
    if data["donor"]!=PIN or proof["donor"]!=PIN:
        raise ValueError("structural contract donor mismatch")
    return data,digest(raw)


def verify_overlay_shape_inventory(data, baseline=None):
    """Match independently audited P0 symbol identities before any game link.

    The old baseline's virtual addresses and candidate hash remain pinned:
    shape equality here is necessary, not the independent release audit.
    Zero-initialized BSS declarations do not have file-backed ROM spans.
    """
    from native_overlay_gate import load_baseline
    baseline=load_baseline() if baseline is None else baseline
    expected={}
    for r in baseline["initializers"]:
        key=(r["object"],r["symbol"])
        if key in expected or r["scope_object"]!=r["object"]:
            raise ValueError("ambiguous independently audited overlay identity")
        expected[key]=(r["section"],r["size"])
    actual={}
    for source,unit in data["units"].items():
        obj="build/rgds-native/"+str(Path(source).with_suffix(".o"))
        owner=Path(source).parent.name
        for overlay in unit["overlays"].values():
            for row in overlay["definitions"]:
                if row["section"]!=".data":
                    continue
                key=(obj,row["name"])
                if key in actual:
                    raise ValueError("ambiguous source-only overlay identity")
                actual[key]=("ovld_"+owner,row["size"])
    absent=sorted(set(expected)-set(actual))
    extra=sorted(set(actual)-set(expected))
    changed=sorted(k for k in set(actual)&set(expected) if actual[k]!=expected[k])
    if absent or extra or changed:
        raise ValueError("P0 file-backed overlay shape inventory differs: "
                         f"missing={len(absent)} extra={len(extra)} changed={len(changed)}; "
                         f"first identities={ (absent+extra+changed)[:4] }")
    return len(actual)


def prepare(donor,plan,cc,root):
    clean_donor(donor)
    if plan.exists() or plan.is_symlink():
        raise ValueError("choose a fresh source-only build plan")
    contracts,hashes={},{}
    for kind in KINDS:
        contracts[kind],hashes[kind]=source_contract(root,kind)
    data=contracts["layout"]
    validate_contract(contracts["payload"])
    overlay_count=verify_overlay_shape_inventory(contracts["payload"])
    print("Matched independently audited P0 file-backed overlay storage identities:",overlay_count)
    vrom,_=validate(data,*donor_inputs(donor))
    manifest=[member for group in vrom["groups"].values() for member in group]+vrom["other"]
    # The exact asset-member identities are from the reviewed contract,
    # cross-checked by inventory() against the public donor spec. We
    # never make or inspect a compiled asset object.
    layout(data,donor,plan,cc,manifest)
    generated=plan/"generated"
    headers(contracts["declarations"],plan/"declarations")
    tables(contracts["tables"],donor,generated)
    (generated/"rgds_audio_constants.h").write_text(generate(donor))
    generate_sizes(donor,generated)
    payload(contracts["payload"],donor,plan/"sources",generated)
    # Bind the exact contract bytes to the plan digest in the normal
    # gRgdsBuildIdentity. No asset bytes in this plan.
    plan_data=json.loads((plan/"plan.json").read_text())
    plan_data["romfree_contract_sha256"]=hashes
    (plan/"plan.json").write_text(json.dumps(plan_data,sort_keys=True,indent=2)+"\n")
    (plan/"payload.json").write_text(json.dumps(contracts["payload"],sort_keys=True,separators=(",",":"))+"\n")
    (plan/"layout.json").write_text(json.dumps(data,sort_keys=True,separators=(",",":"))+"\n")
    (plan/"romfree-inputs.stamp").write_text(json.dumps(hashes,sort_keys=True)+"\n")
    clean_donor(donor)
    print("Source-only plan ready:",len(vrom["groups"]),"VROM groups; all four structural contracts verified")


def object_path(donor,value):
    p=Path(value)
    if p.is_absolute() or ".." in p.parts or not p.is_relative_to("build/rgds-romfree") or p.suffix!=".o":
        raise ValueError("unexpected source-only code-object path: "+value)
    return (donor/p).resolve(strict=True)


def verify_objects(donor,plan,manifest):
    clean_donor(donor)
    data=json.loads((plan/"payload.json").read_text())
    validate_contract(data)
    verify_overlay_shape_inventory(data)
    paths=manifest.read_text().splitlines()
    if not paths or len(paths)!=len(set(paths)):
        raise ValueError("empty or duplicate source-only code object manifest")
    expected={"build/rgds-romfree/"+str(Path(n).with_suffix(".o")):u for n,u in data["units"].items()}
    if not set(expected)<=set(paths):
        raise ValueError("missing affected game code object")
    inline_total=overlay_total=0
    for name in paths:
        p=object_path(donor,name)
        if not p.is_relative_to(donor):
            raise ValueError("object outside donor worktree")
        e=Elf(p)
        if e.bits!=64 or e.e!="<" or e.data[16:20]!=b"\x01\x00\xb7\x00":
            raise ValueError("expected AArch64 code object")
        unit=expected.get(name)
        inline=[s for s in e.sections if s.name==INLINE]
        if not unit or not unit["marked"]:
            if inline:
                raise ValueError("untracked inline data section: "+name)
        else:
            spec=unit["inline"]
            if len(inline)!=1 or (inline[0].size,inline[0].alignment)!=(spec["size"],spec["alignment"]):
                raise ValueError("inline section extent changed: "+name)
            sec=inline[0]
            if sec.type!=SHT_PROGBITS or any(e.section_bytes(sec)) or e.relocs_for(sec):
                raise ValueError("nonzero or relocated inline payload: "+name)
            actual={(n,v,z,b) for n,v,z,k,b,i in e.symbols() if k==1 and i==sec.idx}
            want={(r["name"],r["offset"],r["size"],0 if r["local"] else 1) for r in unit["marked"]}
            if actual!=want:
                raise ValueError("inline symbol identity changed: "+name)
            inline_total+=len(want)
        if not unit:continue
        for overlay in unit["overlays"].values():
            for r in overlay["definitions"]:
                matches=[s for s in e.symbols() if s[0]==r["name"] and s[2]==r["size"] and
                         s[3]==1 and s[4]==(0 if r["local"] else 1) and 0<s[5]<len(e.sections)]
                if len(matches)!=1:
                    raise ValueError("missing or ambiguous overlay storage: "+name+":"+r["name"])
                _,offset,size,_,_,idx=matches[0]
                sec=e.sections[idx]
                owner=Path(name).parent.name
                wanted=("ovld_" if r["section"]==".data" else "ovlb_")+owner
                if sec.name!=wanted or sec.type!=(SHT_PROGBITS if r["section"]==".data" else SHT_NOBITS) or offset%r["alignment"] or offset+size>sec.size:
                    raise ValueError("overlay storage section mismatch: "+r["name"])
                if sec.type==SHT_PROGBITS and any(e.section_bytes(sec)[offset:offset+size]):
                    raise ValueError("nonzero overlay storage: "+r["name"])
                if any(off<offset+size and offset<off+8 for off in e.relocs_for(sec)):
                    raise ValueError("relocation overlaps overlay storage: "+r["name"])
                overlay_total+=1
    print("Source-only object audit:",len(paths),"code objects;",inline_total,"inline;",overlay_total,"overlay reservations")


def verify_link(donor,plan,elf,out,page_size,report):
    clean_donor(donor)
    data=json.loads((plan/"layout.json").read_text())
    count=verify_relinked(data,donor,elf,page_size)
    e,sections,_=image(elf)
    reservations=[(s.addr,s.addr+s.size) for s in sections.values()]
    checked,sites=checked_link(elf,reservations)
    # The runtime must fail closed until recipe/provenance review, sealing
    # and clean player-supplied ROM reconstruction. No release assertion.
    trust=[s for s in e.symbols() if s[0]=="gRgdsExternalBootTrust" and s[3]==1]
    if len(trust)!=1:
        raise ValueError("missing external boot trust symbol")
    _,address,size,_,_,idx=trust[0]
    sec=e.sections[idx]
    off=sec.off+address-sec.addr
    if sec.type!=SHT_PROGBITS or size!=68 or not 0<=off<=len(e.data)-size or any(e.data[off:off+size]):
        raise ValueError("source-only executable unexpectedly sealed")
    write_patched(checked,sites,out)
    verify_relinked(data,donor,out,page_size)
    result={"status":"source_only_full_link_verified_unsealed",
            "source_commit":subprocess.check_output(["git","-C",str(ROOT),"rev-parse","HEAD"],text=True).strip(),
            "contracts":json.loads((plan/"romfree-inputs.stamp").read_text()),
            "runtime_sha256":digest(out.read_bytes()),"runtime_bytes":out.stat().st_size,
            "reservations":count,"checked_code_gfx_records":len(sites),
            "runtime_reconstruction_verified":False,"package_approved":False,"physical_test":False}
    with report.open("x") as f:json.dump(result,f,indent=2);f.write("\n")
    print("Source-only full ARM64 link verified (unsealed):",result["runtime_sha256"])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    a=sub.add_parser("prepare")
    a.add_argument("--cc",required=True)
    a.add_argument("--contracts",type=Path,default=ROOT/"contracts")
    b=sub.add_parser("verify-objects")
    b.add_argument("--manifest",type=Path,required=True)
    c=sub.add_parser("verify-link")
    c.add_argument("--elf",type=Path,required=True)
    c.add_argument("--out",type=Path,required=True)
    c.add_argument("--page-size",type=int,required=True)
    c.add_argument("--report",type=Path,required=True)
    for s in (a,b,c):
        s.add_argument("--donor",type=Path,required=True)
        s.add_argument("--plan",type=Path,required=True)
    args=p.parse_args()
    try:
        donor,plan=args.donor.resolve(),args.plan.resolve()
        if args.mode=="prepare":prepare(donor,plan,args.cc,args.contracts.resolve())
        elif args.mode=="verify-objects":verify_objects(donor,plan,args.manifest)
        else:verify_link(donor,plan,args.elf,args.out,args.page_size,args.report)
    except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as e:
        p.exit(1,"Source-only build rejected: "+str(e)+"\n")


if __name__=="__main__":
    main()
