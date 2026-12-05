#!/usr/bin/env python3
"""Structural LP64 VROM and reservation contracts; never copy payload bytes.

Export from a verified reference once; consume reviewed metadata using
only the pinned donor, compiler and linker. Addresses from the reference
are historical and NEVER forced into the new link.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess

from native_asset_pack import (
    PIN, LOOSE_GROUP, LOOSE_SECTION_PREFIX, LIMIT, read_constants, read_map,
    vrom_ranges, generate, inventory,
)
from native_external_reserve import describe, validate_layout, emit
from native_romfree_headers import load_contract
from native_external_layout import image, verify_reservations, verify_loader_table
from native_link_audit import verify as audit_link

IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
SYMBOL = re.compile(r"[A-Za-z_][A-Za-z0-9_.$]*")
OBJECT = re.compile(r"[A-Za-z0-9_./+-]+\.o")
FIELDS = {"donor","reference_sha256","groups","other","layout",
          "original_vrom","native_vrom","deltas"}


def object_path(value):
    if not isinstance(value,str) or not OBJECT.fullmatch(value):
        raise ValueError("invalid structural object path")
    p=PurePosixPath(value)
    if p.is_absolute() or ".." in p.parts or str(p)!=value:
        raise ValueError("unsafe structural object path")
    return value


def plan_projection(plan):
    # Deliberately copy only fields needed by native_asset_pack.generate,
    # native_message_spans and native_link_audit. No generated source/data.
    return {k: ( {n:{"same_layout":row["same_layout"]} for n,row in plan[k].items()}
                if k=="deltas" else plan[k]) for k in FIELDS}


def validate(data, order, constants):
    if (not isinstance(data,dict) or set(data)!={"format","donor","rom_version","plan","reserve"} or
        type(data["format"]) is not int or data["format"]!=1 or
        data["donor"]!=PIN or data["rom_version"]!="ntsc-1.0"):
        raise ValueError("invalid structural layout contract identity")
    p=data["plan"]
    if (not isinstance(p,dict) or set(p)!=FIELDS or p["donor"]!=PIN or
        not isinstance(p["reference_sha256"],str) or not re.fullmatch(r"[a-f0-9]{64}",p["reference_sha256"])):
        raise ValueError("invalid structural VROM plan")
    groups=p["groups"]
    if (not isinstance(groups,dict) or not groups or
        len(order)!=len(set(order)) or set(groups)!=set(order) or
        any(not isinstance(n,str) or not IDENT.fullmatch(n) for n in groups)):
        raise ValueError("VROM group inventory differs from pinned donor")
    for key in ("layout","original_vrom","native_vrom","deltas"):
        if not isinstance(p[key],dict) or set(p[key])!=set(groups):
            raise ValueError("incomplete VROM metadata: "+key)
    members=set()
    for rows in list(groups.values())+[p["other"]]:
        if not isinstance(rows,list):
            raise ValueError("invalid object inventory")
        for row in rows:
            name=object_path(row)
            if name in members:
                raise ValueError("duplicate grouped object")
            members.add(name)
    if any(not rows for rows in groups.values()):
        raise ValueError("empty VROM group")
    for n,g in p["layout"].items():
        if (not isinstance(g,dict) or set(g)!={"bytes","symbols"} or
            type(g["bytes"]) is not int or not 0<g["bytes"]<=0x1000000 or g["bytes"]%16 or
            not isinstance(g["symbols"],dict) or not g["symbols"]):
            raise ValueError("invalid VROM group extent: "+n)
        for name,pair in g["symbols"].items():
            if (not isinstance(name,str) or not SYMBOL.fullmatch(name) or not isinstance(pair,list) or
                len(pair)!=2 or any(type(v) is not int for v in pair) or
                not 0<=pair[0]<pair[0]+pair[1]<=g["bytes"]):
                raise ValueError("invalid VROM member extent")
        d=p["deltas"][n]
        if not isinstance(d,dict) or set(d)!={"same_layout"} or type(d["same_layout"]) is not bool:
            raise ValueError("invalid layout delta")
        if d["same_layout"] and p["original_vrom"][n]!=p["native_vrom"][n]:
            raise ValueError("unchanged group cannot move")
    # Recompute ranges using the original VROM-map order, not JSON key order.
    old,new=vrom_ranges({n:groups[n] for n in order},p["layout"],constants)
    if p["original_vrom"]!=old or p["native_vrom"]!=new:
        raise ValueError("VROM ranges do not reproduce pinned public layout policy")
    reserve=validate_layout(data["reserve"])
    if not reserve["inline_in_code_objects"]:
        raise ValueError("inline payload must be provided by the code-object link")
    expected=[".rgds_payload_inline"]+[".rgds_asset_"+n for n in sorted(groups)]
    if p["other"]:
        expected.append(LOOSE_SECTION_PREFIX+LOOSE_GROUP)
    if [s["name"] for s in reserve["sections"]]!=expected:
        raise ValueError("reservation order differs from shared linker layout")
    for section in reserve["sections"][1:]:
        name=section["name"]
        if name==LOOSE_SECTION_PREFIX+LOOSE_GROUP:
            n=LOOSE_GROUP
            size=section["size"]
        else:
            n=name.removeprefix(".rgds_asset_")
            size=p["layout"][n]["bytes"]
            if section["size"]!=size or section["alignment"]<16:
                raise ValueError("reservation group extent differs: "+n)
            syms={s["name"]:[s["offset"],s["size"]] for s in section["symbols"] if s["kind"]==1}
            if any(syms.get(k)!=v for k,v in p["layout"][n]["symbols"].items()):
                raise ValueError("reservation symbol extents differ: "+n)
        symbols={s["name"]:s["offset"] for s in section["symbols"]}
        prefix="__rgds_asset_"+n
        if symbols.get(prefix+"_start")!=0 or symbols.get(prefix+"_end")!=size:
            raise ValueError("reservation boundary differs: "+n)
    return p,reserve


def donor_inputs(donor):
    if subprocess.check_output(["git","-C",str(donor),"rev-parse","HEAD"],text=True).strip()!=PIN:
        raise ValueError("wrong pinned donor")
    return (read_map((donor/"port/src_gen/vrom_map.c").read_text()),
            read_constants((donor/"port/rom_symbols.ld").read_text()))


def export_reference(donor, plan, elf):
    order,constants=donor_inputs(donor)
    audit_link(elf,plan)
    data={"format":1,"donor":PIN,"rom_version":"ntsc-1.0",
          "plan":plan_projection(plan),"reserve":describe(elf,inline_in_code_objects=True)}
    validate(data,order,constants)
    return data


def materialize(data, donor, dest, cc, manifest):
    order,constants=donor_inputs(donor)
    p,reserve=validate(data,order,constants)
    groups,other=inventory(donor,manifest,cc)
    if groups!=p["groups"] or other!=p["other"]:
        raise ValueError("source asset manifest differs from structural plan")
    if dest.exists():
        raise ValueError("use a fresh VROM output directory")
    dest.mkdir(parents=True)
    generate(donor,dest,groups,p["layout"],p["original_vrom"],p["native_vrom"],p["deltas"])
    (dest/"plan.json").write_text(json.dumps(p,sort_keys=True,indent=2)+"\n")
    (dest/"reserve.s").write_text(emit(reserve,"asm"))
    return len(groups)


def verify_relinked(data, donor, elf, page_size):
    p,reserve=validate(data,*donor_inputs(donor))
    audit_link(elf,p,reservations=True)
    e,sections,loads=image(elf)
    verify_reservations(e,sections,loads,page_size)
    verify_loader_table(e,sections)
    if set(sections)!={row["name"] for row in reserve["sections"]}:
        raise ValueError("linked payload inventory differs")
    syms={}
    for name,address,size,kind,binding,index in e.symbols():
        if binding not in (1,2) or not 0<index<len(e.sections):
            continue
        section=e.sections[index]
        if section.name in sections:
            if name in syms:
                raise ValueError("duplicate linked payload symbol")
            syms[name]=(section.name,address-section.addr,size,kind,binding)
    for row in reserve["sections"]:
        sec=sections[row["name"]]
        if sec.size!=row["size"] or sec.alignment!=row["alignment"]:
            raise ValueError("linked payload extent/alignment differs: "+sec.name)
        for sym in row["symbols"]:
            if syms.get(sym["name"])!=(sec.name,sym["offset"],sym["size"],sym["kind"],sym["binding"]):
                raise ValueError("linked payload symbol differs: "+sym["name"])
    return len(sections)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    e=sub.add_parser("export-reference")
    e.add_argument("--plan",type=Path,required=True)
    e.add_argument("--elf",type=Path,required=True)
    e.add_argument("--out",type=Path,required=True)
    m=sub.add_parser("generate")
    m.add_argument("--contract",type=Path,required=True)
    m.add_argument("--manifest",type=Path,required=True)
    m.add_argument("--cc",required=True)
    m.add_argument("--out",type=Path,required=True)
    v=sub.add_parser("verify-link")
    v.add_argument("--contract",type=Path,required=True)
    v.add_argument("--elf",type=Path,required=True)
    v.add_argument("--page-size",type=int,required=True)
    for s in (e,m,v):
        s.add_argument("--donor",type=Path,required=True)
    a=p.parse_args()
    try:
        if a.mode=="export-reference":
            data=export_reference(a.donor,json.loads(a.plan.read_text()),a.elf)
            a.out.parent.mkdir(parents=True,exist_ok=True)
            with a.out.open("x") as f:
                json.dump(data,f,sort_keys=True,separators=(",",":"))
                f.write("\n")
            print("Structural layout review candidate; SHA-256:",hashlib.sha256(a.out.read_bytes()).hexdigest())
        elif a.mode=="generate":
            print("Generated",materialize(load_contract(a.contract),a.donor,a.out,a.cc,a.manifest.read_text().splitlines()),"VROM groups, no private ELF")
        else:
            print("Verified",verify_relinked(load_contract(a.contract),a.donor,a.elf,a.page_size),"symbolic reservations; no runtime approval")
    except (OSError,ValueError,KeyError,TypeError,subprocess.CalledProcessError) as e:
        p.exit(1,f"Structural layout rejected: {e}\n")


if __name__=="__main__":
    main()
