#!/usr/bin/env python3
"""One-time ROM-provenance export and source-only symbolic recipe rebinding.

The reference exporter consumes a complete, locally verified P0 collection.
The contract stores offsets, transform IDs, digests and symbolic identities,
never ROM/asset bytes. Every old recipe must reconstruct byte-for-byte.
The ordinary rebinder has no ROM or reference ELF argument.
"""
import argparse
from bisect import bisect_right
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

from elfmini import SHF_ALLOC, SHF_EXEC, SHT_NOBITS, SHT_PROGBITS
from native_asset_pack import PIN
from native_external_layout import image, LOW, HIGH, verify_reservations, verify_loader_table
from native_overlay_gate import load_baseline, normalized_initializers, verify_counts, BASELINE_SHA256
from native_overlay_restore import PREFIX, locations
from native_rom_recipe import reconstruct, TRANSFORMS

MAX_RANGE = 0x1000000
HEX = re.compile(r"[0-9a-f]{64}")
SECTION = re.compile(r"\.(?:rgds_asset_|rgds_payload_)[A-Za-z0-9_.]+")
OVERLAY = re.compile(r"ovld_ovl_[A-Za-z0-9_]+")
SYMBOL = re.compile(r"[A-Za-z_][A-Za-z0-9_.$]*")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encoded(data):
    return json.dumps(data, sort_keys=True, separators=(",", ":")).encode()


def key(row):
    return tuple(row["identity"])


def identity_shape(identity):
    if (not isinstance(identity,list) or not identity or
            any(not isinstance(v,str) for v in identity)):
        raise ValueError("invalid range identity")
    if len(identity)==2 and identity[0]=="section" and SECTION.fullmatch(identity[1]):
        return
    if len(identity)==3 and identity[0]=="overlay" and OVERLAY.fullmatch(identity[1]) and SYMBOL.fullmatch(identity[2]):
        return
    raise ValueError("invalid range identity")


def pointer_records(row):
    out=[]
    for field,width in (("gfx",4),("scene",8)):
        for record in row[field]:
            if (not isinstance(record,list) or len(record) not in (2,3) or
                    any(type(x) is not int for x in record)):
                raise ValueError("invalid old relocation record")
            site,offset,*external=record
            base=external[0] if external else row["reference_address"]
            if (not 0<=offset<MAX_RANGE or (not external and offset>=row["size"]) or
                    not LOW<=base<=base+offset<HIGH or
                    site%8!=8-width or not 0<=site<=row["size"]-width):
                raise ValueError("old relocation outside audited range")
            out.append((site,width,base+offset))
    out.sort()
    end=0
    for site,width,_ in out:
        if site<end:raise ValueError("overlapping old relocation")
        end=site+width
    return out


def symbol_index(elf):
    result=defaultdict(list)
    for name,addr,size,kind,bind,idx in elf.symbols():
        if kind!=1 or bind not in (0,1,2) or not size or not 0<idx<len(elf.sections) or not SYMBOL.fullmatch(name):
            continue
        sec=elf.sections[idx]
        if (sec.flags&SHF_ALLOC and not sec.flags&SHF_EXEC and
                sec.addr<=addr<addr+size<=sec.addr+sec.size):
            result[(sec.name,name,bind,size)].append(addr)
    return result


def inline_shape(elf,sections):
    sec=sections[".rgds_payload_inline"]
    return sorted([name,addr-sec.addr,size,bind] for name,addr,size,kind,bind,idx in elf.symbols()
                  if idx==sec.idx and kind==1 and size)


def baseline_shapes():
    rows=load_baseline()["initializers"]
    return {(r["section"],r["symbol"]):r["size"] for r in rows}


def validate_contract(data, *, fixture=False):
    if (not isinstance(data,dict) or set(data)!={"format","donor","reference_source","reference_sha256",
                "reference_audit_sha256","baseline_sha256","inline_shape","ranges"} or
            data["format"]!=2 or data["donor"]!=PIN or
            not re.fullmatch(r"[0-9a-f]{40}",data["reference_source"]) or
            any(not isinstance(data[n],str) or not HEX.fullmatch(data[n]) for n in
                ("reference_sha256","reference_audit_sha256","baseline_sha256")) or
            data["baseline_sha256"]!=BASELINE_SHA256):
        raise ValueError("invalid portable reconstruction contract identity")
    rows=data["ranges"]
    if not isinstance(rows,list) or not 1<=len(rows)<=2048:
        raise ValueError("invalid recipe range inventory")
    by_key={}
    end=LOW
    overlay={}
    for row in rows:
        if (not isinstance(row,dict) or set(row)!={"identity","reference_address","size","rom_ops","gfx",
                    "scene","vrom","sha256","targets"}):
            raise ValueError("invalid portable recipe row fields")
        identity_shape(row["identity"])
        k=key(row)
        addr,size=row["reference_address"],row["size"]
        if (k in by_key or type(addr) is not int or type(size) is not int or
                not 0<size<=MAX_RANGE or not end<=addr<addr+size<=HIGH or
                not isinstance(row["sha256"],str) or not HEX.fullmatch(row["sha256"])):
            raise ValueError("invalid reference recipe extent/identity")
        by_key[k]=row;end=addr+size
        if k[0]=="overlay":overlay[k[1:]]=size
        for field in ("rom_ops","gfx","scene","vrom","targets"):
            if not isinstance(row[field],list):raise ValueError("invalid recipe array")
        last=-1
        for op in row["rom_ops"]:
            if (not isinstance(op,list) or len(op)!=4 or any(type(x) is not int for x in op)):
                raise ValueError("invalid ROM operation")
            dst,src,n,transform=op
            if (not last<dst<size or not 0<=src<src+n<=0x4000000 or
                    transform not in TRANSFORMS):
                raise ValueError("invalid ROM operation bound")
            last=dst
        if not row["rom_ops"]:raise ValueError("range has no ROM provenance")
        last=-1
        for rec in row["vrom"]:
            if (not isinstance(rec,list) or len(rec)!=3 or any(type(x) is not int for x in rec) or
                    not last<rec[0]<=size-16 or rec[0]%8 or not 0<=rec[1]<rec[2]<0x10000000):
                raise ValueError("invalid VROM relocation")
            last=rec[0]+15
        old=pointer_records(row)
        if len(old)!=len(row["targets"]):raise ValueError("missing symbolic pointer target")
        for (site,width,value),t in zip(old,row["targets"]):
            if (not isinstance(t,list) or len(t)!=4 or t[:3]!=[site,width,value] or
                    not isinstance(t[3],list) or not t[3]):
                raise ValueError("portable pointer identity differs from proven relocation")
            target=t[3]
            if target[0]=="range":
                if len(target)!=3 or type(target[2]) is not int or target[2]<0:
                    raise ValueError("invalid range target")
                identity_shape(target[1])
            elif target[0]=="symbol":
                if (len(target)!=6 or any(not isinstance(x,str) for x in target[1:3]) or
                        not re.fullmatch(r"[.A-Za-z_][A-Za-z0-9_.]*",target[1]) or
                        not SYMBOL.fullmatch(target[2]) or type(target[3]) is not int or target[3] not in (0,1,2) or
                        any(type(x) is not int for x in target[4:]) or not 0<=target[5]<target[4]<=MAX_RANGE):
                    raise ValueError("invalid external data symbol target")
            else:raise ValueError("unsupported symbolic target")
    for row in rows:
        for _,_,old,target in row["targets"]:
            if target[0]=="range":
                r=by_key.get(tuple(target[1]))
                if r is None or target[2]>=r["size"] or r["reference_address"]+target[2]!=old:
                    raise ValueError("symbolic target does not reproduce original pointer")
    shapes=data["inline_shape"]
    if not isinstance(shapes,list) or any(
            not isinstance(s,list) or len(s)!=4 or not isinstance(s[0],str) or not SYMBOL.fullmatch(s[0]) or
            any(type(v) is not int for v in s[1:]) or not 0<=s[1]<s[1]+s[2]<=MAX_RANGE or s[3] not in (0,1,2)
            for s in shapes):
        raise ValueError("invalid inline symbol inventory")
    if shapes!=sorted(shapes) or len({tuple(s) for s in shapes})!=len(shapes):
        raise ValueError("duplicate or unsorted inline identity")
    if not fixture:
        verify_counts(sum(k[0]=="section" for k in by_key),len(overlay),len(overlay))
        if overlay!=baseline_shapes() or len(shapes)!=175:
            raise ValueError("portable inventory differs from audited P0 shapes")
    return by_key


def export_reference(work):
    # Import private build helpers only in the developer exporter.
    from native_p0_candidate import verify_evidence
    from prepare_rom import normalize, OUTPUT_SIZE
    from native_overlay_gate import elf_comment
    manifest=json.loads((work/"collected.json").read_text())
    if manifest.get("format")!=1 or manifest.get("page_size")!=4096:
        raise ValueError("invalid complete reference collection")
    files=verify_evidence(work,manifest["evidence"])
    ref,sections,_=image(files["private"])
    audit=json.loads(files["audit"].read_text())
    findings=audit["linked_initializers"]
    if audit["missing_object_or_depfile"] or findings["unmapped_initializers"]:
        raise ValueError("reference audit is incomplete")
    if findings["candidate_sha256"]!=digest(files["runtime"].read_bytes()):
        raise ValueError("reference audit candidate mismatch")
    baseline=load_baseline()
    if baseline["compiler_comment"] not in elf_comment(ref):
        raise ValueError("reference SDK compiler identity mismatch")
    # Reuse the independently audited identity/source list, not its old
    # fixed addresses or candidate hash. Any shape/source drift is fatal.
    def shapes(rows):
        return [{k:v for k,v in r.items() if k!="build_address"} for r in rows]
    if shapes(normalized_initializers(findings["file_backed_initializers"]))!=shapes(baseline["initializers"]):
        raise ValueError("reference overlay identity/source inventory changed")
    base=json.loads(files["base_recipe"].read_text())
    if base["format"]!=1 or base["unresolved"]:raise ValueError("reference base recipe incomplete")
    overlay=json.loads(files["overlay"].read_text())
    verify_counts(len(sections),len(findings["file_backed_initializers"]),len(overlay))
    owners={(r["address"],r["size"]):r for r in findings["file_backed_initializers"]}
    ref_sections={s.name:s for s in ref.sections}
    rows=[]
    rom=normalize(files["rom"].read_bytes()[:OUTPUT_SIZE+1])
    for row in sorted(base["ranges"]+overlay,key=lambda r:r["address"]):
        addr,size=row["address"],row["size"]
        if row["name"].startswith(PREFIX):
            item=owners[(addr,size)]
            sec=ref_sections[item["section"]]
            identity=["overlay",item["section"],item["symbol"]]
        else:
            sec=sections[row["name"]]
            if (addr,size)!=(sec.addr,sec.size):raise ValueError("reference base extent mismatch")
            identity=["section",sec.name]
        if sec.type!=SHT_PROGBITS or not sec.addr<=addr<addr+size<=sec.addr+sec.size:
            raise ValueError("reference range not file-backed")
        old=ref.section_bytes(sec)[addr-sec.addr:addr-sec.addr+size]
        actual=reconstruct(rom,size,row["rom_ops"],row["sha256"],addr,
                           row.get("gfx",()),row.get("scene",()),row.get("vrom",()))
        if actual!=old:raise ValueError("reference reconstruction parity failed: "+row["name"])
        rows.append(dict(identity=identity,reference_address=addr,size=size,
                         rom_ops=row["rom_ops"],gfx=row.get("gfx",[]),scene=row.get("scene",[]),
                         vrom=row.get("vrom",[]),sha256=row["sha256"],targets=[]))
    starts=[r["reference_address"] for r in rows]
    syms=symbol_index(ref)
    external=sorted((a,a+k[3],k) for k,addresses in syms.items() if len(addresses)==1 for a in addresses)
    for row in rows:
        for site,width,value in pointer_records(row):
            i=bisect_right(starts,value)-1
            if i>=0 and value<starts[i]+rows[i]["size"]:
                target=["range",rows[i]["identity"],value-starts[i]]
            else:
                matches=[(start,k) for start,end,k in external if start<=value<end]
                # Prefer an exact object base; aliases are ambiguous and
                # require explicit review instead of a guessed name.
                exact=[m for m in matches if m[0]==value]
                matches=exact or matches
                if len(matches)!=1:
                    raise ValueError(f"unresolved/ambiguous external relocation target {value:#x}: {len(matches)}")
                start,k=matches[0]
                target=["symbol",*k,value-start]
            row["targets"].append([site,width,value,target])
    data={"format":2,"donor":PIN,"reference_source":manifest["source_commit"],
          "reference_sha256":digest(ref.data),"reference_audit_sha256":digest(files["audit"].read_bytes()),
          "baseline_sha256":BASELINE_SHA256,"inline_shape":inline_shape(ref,sections),"ranges":rows}
    validate_contract(data)
    return data


def bind(data,elf,sections,loads,page_size, *, fixture=False):
    by_key=validate_contract(data,fixture=fixture)
    verify_reservations(elf,sections,loads,page_size)
    if not fixture:verify_loader_table(elf,sections)
    if inline_shape(elf,sections)!=data["inline_shape"]:
        raise ValueError("linked inline symbol layout differs from proven recipe")
    syms=symbol_index(elf)
    places={}
    for k,row in by_key.items():
        if k[0]=="section":
            sec=sections[k[1]]
            if sec.size!=row["size"]:raise ValueError("linked base size mismatch")
            places[k]=sec.addr
        else:
            addresses=[a for (section,name,bind,size),values in syms.items()
                       if (section,name,size)==(k[1],k[2],row["size"]) for a in values]
            if len(addresses)!=1:raise ValueError("missing/ambiguous overlay symbol: "+k[2])
            places[k]=addresses[0]
    if {k[1] for k in by_key if k[0]=="section"}!=set(sections):
        raise ValueError("linked base inventory mismatch")
    spans=sorted((places[k],row["size"]) for k,row in by_key.items() if k[0]=="overlay")
    locations(elf,sections,loads,spans,page_size,zero=True)
    result=[]
    for k,row in by_key.items():
        address=places[k]
        name=k[1] if k[0]=="section" else PREFIX+f"{address:08x}"
        bound={n:row[n] for n in ("reference_address","size","rom_ops","gfx","scene","vrom","sha256")}
        bound.update(name=name,address=address,identity=list(k),rebase=[])
        for site,width,old,target in row["targets"]:
            if target[0]=="range":
                value=places[tuple(target[1])]+target[2]
            else:
                addresses=syms.get(tuple(target[1:5]),[])
                if len(addresses)!=1:raise ValueError("missing/ambiguous linked data symbol: "+target[2])
                value=addresses[0]+target[5]
            if not LOW<=value<HIGH:raise ValueError("rebased pointer outside game address window")
            bound["rebase"].append([site,width,old,value])
        result.append(bound)
    return sorted(result,key=lambda r:r["address"]),spans


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--workspace",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    a=p.parse_args()
    try:
        data=export_reference(a.workspace.resolve())
        with a.out.open("xb") as f:f.write(encoded(data)+b"\n")
        print("Portable recipe candidate:",len(data["ranges"]),"ranges;",
              sum(len(r["targets"]) for r in data["ranges"]),"symbolic relocations;",
              "metadata SHA-256",digest(a.out.read_bytes()),"; independent review required")
    except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as e:
        p.exit(1,"Portable recipe rejected: "+str(e)+"\n")


if __name__=="__main__":
    main()
