#!/usr/bin/env python3
"""Convert extractor-generated interface declarations to a no-content contract.

The reference exporter is a ONE-TIME local/private metadata bootstrap, not
an ordinary build prerequisite. Never copy source bodies, initializer lists,
text, audio or raw ROM data. An unknown syntax rejects the entire header.
The ROM-free consumer regenerates headers from checked structured records.
"""
import argparse
import hashlib
import gzip
import json
from pathlib import Path, PurePosixPath
import re
import subprocess

PIN = "2e5f586466b95fd64eb82914a1fc5e83e3de3f94"
IDENT = r"[A-Za-z_][A-Za-z0-9_]*"
NUMBER = r"(?:0[xX][0-9A-Fa-f]+|[0-9]+)[uUlL]*"
PATH = r"[A-Za-z0-9_./-]+\.h"
# Only type/shape expressions emitted by the pinned resource extractor.
TYPE = rf"(?:const\s+)?(?:struct\s+)?{IDENT}(?:\s+const)?(?:\s*\*+\s*(?:const\s*)?)*"
BOUND = rf"(?:{NUMBER}|{IDENT}|TEX_LEN\(\s*(?:u32|u64)\s*,\s*{IDENT}\s*,\s*{IDENT}\s*,\s*(?:4|8|16|32)\s*\)|FRAMECOUNT_{IDENT}\s*\*\s*\(PLAYER_LIMB_MAX\s*\*\s*3\s*\+\s*1\))?"
DECL = re.compile(rf"extern\s+(?P<type>{TYPE})\s*(?P<name>{IDENT})\s*(?P<bounds>(?:\[{BOUND}\]\s*)*);")
ENUM = re.compile(rf"typedef\s+enum\s+({IDENT})\s*\{{([^{{}}]*)\}}\s*({IDENT})\s*;")
MACRO = re.compile(rf"#define\s+({IDENT}_(?:WIDTH|HEIGHT|COUNT|SIZE|LEN|LENGTH)|(?:LENGTH|FRAMECOUNT)_{IDENT})\s+({NUMBER})")
INCLUDE = re.compile(rf'#include\s+"({PATH})"')
GUARD = re.compile(rf"#ifndef\s+({IDENT})")


def clean_path(name):
    if not isinstance(name, str) or not re.fullmatch(PATH, name):
        raise ValueError("invalid interface path")
    p = PurePosixPath(name)
    if p.is_absolute() or ".." in p.parts or str(p) != name:
        raise ValueError("unsafe interface path")
    return p


def header_path(name):
    p = clean_path(name)
    if (len(p.parts) < 3 or p.parts[0] != "assets" or
            p.parts[1] not in {"objects", "scenes", "textures", "misc", "code", "overlays"} or
            p.name.endswith(".inc.h")):
        raise ValueError("not an extractor interface header")
    return p


def numeric(token):
    if not re.fullmatch(NUMBER, token):
        raise ValueError("non-scalar dimension")
    raw = token.rstrip("uUlL")
    v = int(raw, 16 if raw.lower().startswith("0x") else 10)
    if not 0 <= v <= 0x1000000:
        raise ValueError("dimension out of range")
    return v


def parse_header(name, source):
    p = header_path(name)
    if len(source) > 4_000_000 or "\x00" in source or "\\" in source:
        raise ValueError("unexpected header encoding or size")
    # The pinned extractor writes plain ASCII C declarations and comments.
    # No multiline preprocessor tricks, literal payload strings or includes
    # of data fragments survive the grammar below.
    src = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    lines = [line.strip() for line in src.splitlines() if line.strip()]
    if len(lines) < 3 or lines[-1] != "#endif":
        raise ValueError("missing generated header guard")
    guard = GUARD.fullmatch(lines[0])
    if not guard or guard[1] != p.stem.upper()+"_H" or lines[1] != "#define "+guard[1]:
        raise ValueError("unexpected generated header guard")
    rows, seen = [], set()
    i = 2
    while i < len(lines)-1:
        line = lines[i]
        i += 1
        inc = INCLUDE.fullmatch(line)
        if inc:
            q = clean_path(inc[1])
            if q.name.endswith(".inc.h") or str(q).startswith(("assets/text/", "assets/audio/")):
                raise ValueError("data include in interface")
            rows.append({"kind":"include","path":str(q)})
            continue
        macro = MACRO.fullmatch(line)
        if macro:
            numeric(macro[2])
            ident = macro[1]
            row = {"kind":"dimension","name":ident,"value":macro[2]}
        elif line.startswith("typedef enum "):
            while not line.endswith(";") and i < len(lines)-1:
                line += " " + lines[i]
                i += 1
            enum = ENUM.fullmatch(line)
            if not enum or enum[1] != enum[3]:
                raise ValueError("unknown enum declaration")
            members = [x.strip() for x in enum[2].strip().rstrip(",").split(",")]
            if not members or len(members)>4096 or len(set(members))!=len(members) or any(not re.fullmatch(IDENT,x) for x in members):
                raise ValueError("non-ordinal enum member")
            ident = enum[1]
            row = {"kind":"enum","name":ident,"members":members}
        elif line.startswith("extern "):
            while not line.endswith(";") and i < len(lines)-1:
                line += " " + lines[i]
                i += 1
            # Split on the last identifier before dimensions. This preserves
            # pointer declarations without relying on C compiler heuristics.
            match = re.fullmatch(rf"extern\s+(.+?)(?:\s+|(?<=\*))({IDENT})\s*((?:\[{BOUND}\]\s*)*);",line)
            if not match or not re.fullmatch(TYPE,match[1].strip()):
                raise ValueError("unsupported extern declaration")
            ctype, ident, bounds = match[1].strip(), match[2], match[3].strip()
            for bound in re.findall(r"\[([^\]]*)\]",bounds):
                if re.fullmatch(NUMBER,bound):
                    numeric(bound)
            row = {"kind":"extern","type":ctype,"name":ident,"bounds":bounds}
        else:
            raise ValueError("unsupported interface statement")
        if ident in seen:
            raise ValueError("duplicate interface identifier")
        seen.add(ident)
        rows.append(row)
    if not any(row["kind"]=="extern" for row in rows):
        raise ValueError("empty declaration inventory")
    return rows


def render_header(name, rows):
    p = header_path(name)
    if not isinstance(rows,list) or not 1 <= len(rows) <= 100000:
        raise ValueError("invalid declaration records")
    guard = p.stem.upper()+"_H"
    out = [f"#ifndef {guard}",f"#define {guard}"]
    fields = {"include":{"kind","path"},"dimension":{"kind","name","value"},
              "enum":{"kind","name","members"},"extern":{"kind","type","name","bounds"}}
    for r in rows:
        if not isinstance(r,dict) or r.get("kind") not in fields or set(r)!=fields[r["kind"]]:
            raise ValueError("unknown declaration record")
        kind=r["kind"]
        if kind=="enum":
            if not isinstance(r["members"],list) or any(not isinstance(x,str) or not re.fullmatch(IDENT,x) for x in r["members"]):
                raise ValueError("invalid enum member record")
        for k,v in r.items():
            if k!="members" and (not isinstance(v,str) or "\n" in v or "\r" in v or "\\" in v):
                raise ValueError("invalid declaration scalar")
        if kind=="include":
            out.append(f'#include "{r["path"]}"')
        elif kind=="dimension":
            out.append(f'#define {r["name"]} {r["value"]}')
        elif kind=="enum":
            out.append(f'typedef enum {r["name"]} {{'+", ".join(r["members"])+"} "+r["name"]+";")
        else:
            out.append(f'extern {r["type"]} {r["name"]}{r["bounds"]};')
    out.append("#endif")
    result="\n".join(out)+"\n"
    if parse_header(name,result)!=rows:
        raise ValueError("noncanonical or unsafe declaration contract")
    return result


def pinned(donor):
    if subprocess.check_output(["git","-C",str(donor),"rev-parse","HEAD"],text=True).strip()!=PIN:
        raise ValueError("expected exact pinned donor")


def collect(donor):
    pinned(donor)
    base=donor/"extracted/ntsc-1.0"
    if not (base/"assets").is_dir():
        raise ValueError("expected generated reference headers")
    headers, rejected = {}, {}
    for path in sorted((base/"assets").rglob("*.h")):
        if path.is_symlink() or not path.with_suffix(".c").is_file():
            continue
        name=path.relative_to(base).as_posix()
        try:
            header_path(name)
        except ValueError:
            continue
        try:
            rows=parse_header(name,path.read_text(encoding="utf-8"))
            render_header(name,rows)
            headers[name]=rows
        except (UnicodeError,ValueError) as e:
            # Fixed diagnostic reason only: never log or copy rejected text.
            rejected[name]=str(e) if isinstance(e,ValueError) and not isinstance(e,UnicodeError) else "invalid encoding"
    if not headers:
        raise ValueError("no structural declarations recovered")
    return {"format":1,"donor":PIN,"rom_version":"ntsc-1.0","headers":headers},rejected


def load_contract(path):
    # The contract can be large. A compressed tracked contract is still a
    # deterministic source input; never fetch it from the private repo.
    limit=32*1024*1024
    with (gzip.open(path,"rb") if path.suffix==".gz" else path.open("rb")) as f:
        raw=f.read(limit+1)
    if len(raw)>limit:
        raise ValueError("declaration contract too large")
    return json.loads(raw)


def materialize(data, dest):
    if (not isinstance(data,dict) or set(data)!={"format","donor","rom_version","headers"} or
        type(data["format"]) is not int or data["format"]!=1 or data["donor"]!=PIN or
        data["rom_version"]!="ntsc-1.0" or not isinstance(data["headers"],dict) or
        not 1<=len(data["headers"])<=10000):
        raise ValueError("invalid declaration contract identity")
    # Validate every header before writing any of them.
    contents={name:render_header(name,rows) for name,rows in sorted(data["headers"].items())}
    if dest.exists() and (dest.is_symlink() or any(dest.iterdir())):
        raise ValueError("use a fresh include directory")
    dest.mkdir(parents=True,exist_ok=True)
    for name,source in contents.items():
        target=dest/name
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text(source,encoding="utf-8")
    return len(contents)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    e=sub.add_parser("export-reference",help="one-time reference, declarations only")
    e.add_argument("--donor",required=True,type=Path)
    e.add_argument("--out",required=True,type=Path)
    e.add_argument("--report",required=True,type=Path)
    c=sub.add_parser("generate",help="ROM-free regeneration from reviewed contract")
    c.add_argument("--contract",required=True,type=Path)
    c.add_argument("--out",required=True,type=Path)
    a=p.parse_args()
    if a.mode=="export-reference":
        data,rejected=collect(a.donor)
        a.out.parent.mkdir(parents=True,exist_ok=True)
        a.out.write_text(json.dumps(data,sort_keys=True,separators=(",",":"))+"\n")
        a.report.write_text(json.dumps({"donor":PIN,"accepted":len(data["headers"]),
                         "rejected":rejected,"sha256":hashlib.sha256(a.out.read_bytes()).hexdigest(),
                         "review_required":True},indent=2)+"\n")
        print(f"Declaration-only contract: {len(data['headers'])} headers; {len(rejected)} rejected; independent review required")
    else:
        print(f"Generated {materialize(load_contract(a.contract),a.out)} declaration-only headers; no payload content")


if __name__=="__main__":
    main()
