#!/usr/bin/env python3
"""Export exact inline/overlay storage shapes once; compile without asset values.

The exporter runs only on a disposable private reference with generated
donor assets. It uses the real C compiler for sizeof, alignment and ELF
storage identities, not guesses from XML or zero-filled initializer counts.
The consumer never sees private C initializers. It declares external
storage to C and defines local/global symbols with assembler reservations,
so the compiler cannot constant-fold fabricated asset values into code.
The output remains unsealed until the existing P0 restore/audit succeeds.
"""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import tempfile

from elfmini import Elf, SHT_PROGBITS, SHT_NOBITS
from native_gfx_fixups import lower
from native_romfree_headers import PIN, parse_header, render_header, clean_path, load_contract
from native_romfree_layout import validate, donor_inputs
from native_asset_pack import generate

IDENT = r"[A-Za-z_][A-Za-z0-9_]*"
CTYPE = rf"(?:const[ \t]+)?(?:struct[ \t]+)?{IDENT}(?:[ \t]+const)?(?:[ \t]*\*+[ \t]*(?:const[ \t]*)?)*"
DECL = rf"(?P<local>static\s+)?(?P<type>{CTYPE})(?:\s+|(?<=\*))(?P<name>{IDENT})\s*(?P<bound>\[[^\[\]{{}};#]*\])?"
MARKED = re.compile(rf"(?m)^[ \t]*{DECL}\s*=\s*\{{\s*#include\s+\"(?P<include>assets/[A-Za-z0-9_./+-]+\.inc\.c)\"\s*\}}\s*;")
OVERLAY = re.compile(r'(?m)^[ \t]*#include "((?:assets/overlays/ovl_[A-Za-z0-9_]+/)(?:ovl_[A-Za-z0-9_]+)\.c)"')
INC = re.compile(r'(?m)^[ \t]*#include[ \t]+"([^"\r\n]+)"[ \t]*$')
SOURCE = re.compile(r"(?:src/code|src/overlays(?:/[A-Za-z0-9_]+)+)/[A-Za-z0-9_]+\.c")
GENPATH = re.compile(r"assets/overlays/(ovl_[A-Za-z0-9_]+)/\1\.c")
INLINE = ".rgds_payload_inline"
SHAPE = ".rgds_shape_records"
SHAPE_PREFIX = "__rgds_shape_"
SECTIONS = {".data": ("aw","progbits"), ".bss": ("aw","nobits"),
            INLINE: ("aw","progbits")}
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*|[{}()\[\];]|[^{}()\[\];/"\']+|.',re.S)


def require_path(s, pattern):
    if not isinstance(s,str) or not pattern.fullmatch(s):
        raise ValueError("invalid source storage identity")
    p=PurePosixPath(s)
    if p.is_absolute() or ".." in p.parts or str(p)!=s:
        raise ValueError("unsafe source storage identity")
    return p


def row_for(m, path, ordinal):
    name=m["name"]
    # The key identifies the exact source occurrence, including inactive
    # NTSC/PAL alternatives sharing a C name.
    key=hashlib.sha256(f"{path}:{ordinal}:{name}".encode()).hexdigest()[:24]
    return {"key":key,"name":name,"type":m["type"].strip(),
            "local":m["local"] is not None,"array":m["bound"] is not None}


def marked(text,path):
    matches=list(MARKED.finditer(text))
    occurrences=len(re.findall(r'(?m)^[ \t]*#include\s+"assets/[^"\n]+\.inc\.c"',text))
    if len(matches)!=occurrences:
        raise ValueError("unclassified marked initializer in "+path)
    return [(m.start(),m.end(),row_for(m,path,i)) for i,m in enumerate(matches)]


def private_sections(text):
    """Place embedded asset definitions in the private ELF's counted section."""
    def place(m):
        return f'__attribute__((section("{INLINE}"))) ' + m[0]
    return MARKED.sub(place,text)


def generated(text,path):
    """Parse the extractor's definition-only C file, never its values."""
    # Replace comments with spaces, preserving offsets for instrumentation.
    clean=re.sub(r"/\*.*?\*/|//[^\n]*",lambda m:re.sub(r"[^\n]"," ",m[0]),text,flags=re.S)
    includes,defs=[],[]
    at=0
    while at<len(clean):
        space=re.match(r"\s*",clean[at:]);at+=space.end()
        if at==len(clean):break
        inc=re.match(r'#include\s+"([^"\r\n]+)"[ \t]*(?:\n|$)',clean[at:])
        if inc:
            if defs:
                raise ValueError("unexpected top-level include after definitions: "+path)
            name=inc[1]
            if name.startswith("extracted/ntsc-1.0/"):
                name=name.removeprefix("extracted/ntsc-1.0/")
            if name==PurePosixPath(path).with_suffix(".h").name:
                name=PurePosixPath(path).with_suffix(".h").as_posix()
            includes.append(clean_path(name).as_posix())
            at+=inc.end();continue
        m=re.match(rf"{DECL}\s*=",clean[at:])
        if not m:
            raise ValueError("unsupported extractor storage declaration: "+path)
        start=at
        stack=[]
        stop=None
        for token in TOKEN.finditer(clean,at+m.end()):
            word=token[0]
            if word in ("{","(","["):
                stack.append({"{":"}","(":")","[":"]"}[word])
            elif word in ("}",")","]"):
                if not stack or stack.pop()!=word:
                    raise ValueError("unbalanced extractor initializer: "+path)
            elif word==";" and not stack:
                stop=token.end();break
        if stop is None:
            raise ValueError("unterminated extractor initializer: "+path)
        defs.append((start,stop,row_for(m,path,len(defs))))
        at=stop
    if not defs or len({r["name"] for _,_,r in defs})!=len(defs):
        raise ValueError("empty or duplicate extractor definitions: "+path)
    return includes,defs


def overlay_names(text):
    # Exact inactive USA 1.0 conditional; no other waiver.
    lines=text.splitlines()
    skip=('#if PLATFORM_IQUE', '#include "assets/overlays/ovl_En_Mag/ovl_En_Mag.c"', '#endif')
    cleaned=[]
    i=0
    while i<len(lines):
        if tuple(x.strip() for x in lines[i:i+3])==skip:
            i+=3
        else:
            cleaned.append(lines[i])
            i+=1
    return OVERLAY.findall("\n".join(cleaned))


RETAIL_DEBUG_ONLY = {
    "src/overlays/actors/ovl_Elf_Msg/z_elf_msg.c",
    "src/overlays/actors/ovl_Elf_Msg2/z_elf_msg2.c",
}


def debug_only_marked(name,text,rows,incs):
    if name not in RETAIL_DEBUG_ONLY:
        return False
    # On the pinned donor, these debug-drawing definitions are guarded
    # by DEBUG_ASSETS, disabled for the USA 1.0 production configuration.
    # Never exempt a whole TU based on its name alone: require each
    # initializer to be inside the exact unambiguous guarded block.
    stack=[]
    spans=[]
    for m in re.finditer(r"(?m)^[ \t]*#(if|ifdef|ifndef|elif|else|endif)\b([^\n]*)",text):
        op,arg=m[1],m[2].strip()
        if op in ("if","ifdef","ifndef"):
            stack.append([m.end(),op=="if" and arg=="DEBUG_ASSETS"])
        elif op in ("else","elif"):
            if not stack:raise ValueError("unbalanced debug guard: "+name)
            stack[-1][1]=False
        else:
            if not stack:raise ValueError("unbalanced debug guard: "+name)
            start,guard=stack.pop()
            if guard:spans.append((start,m.start()))
    if stack or incs or not rows or not all(any(lo<=a<b<=hi for lo,hi in spans) for a,b,_ in rows):
        raise ValueError("debug-only source no longer matches pinned guards: "+name)
    return True


def discover(donor):
    result={}
    overlays={}
    for folder in ("src/code","src/overlays"):
        for p in sorted((donor/folder).rglob("*.c")):
            if p.name.endswith(".inc.c"):continue
            text=p.read_text()
            name=p.relative_to(donor).as_posix()
            rows=marked(text,name)
            includes=overlay_names(text)
            if debug_only_marked(name,text,rows,includes):
                continue
            if rows or includes:
                require_path(name,SOURCE)
                for inc in includes:
                    require_path(inc,GENPATH)
                    if inc in overlays and overlays[inc]!=name:
                        raise ValueError("generated overlay has multiple owners: "+inc)
                    overlays[inc]=name
                result[name]=(text,rows,sorted(set(includes)))
    if len(result)!=36 or len(overlays)!=9:
        raise ValueError(f"retail payload inventory differs: {len(result)} TUs, {len(overlays)} whole overlay includes; expected 36/9")
    return result,overlays


def instrument(text, rows):
    for start,end,r in reversed(rows):
        n=r["name"]
        element=f"sizeof({n}[0])" if r["array"] else f"sizeof({n})"
        probe=(f"\nstatic const unsigned long {SHAPE_PREFIX}{r['key']}[3] "
               f'__attribute__((used,section("{SHAPE}"),aligned(8))) = '
               f"{{sizeof({n}), __alignof__({n}), {element}}};\n")
        text=text[:end]+probe+text[end:]
    return text


def read_shapes(path, rows):
    elf=Elf(path)
    if elf.bits!=64 or elf.e!="<" or elf.data[16:20]!=b"\x01\x00\xb7\x00":
        raise ValueError("expected AArch64 relocatable probe")
    records={r["key"]:r for r in rows}
    shapes=[s for s in elf.sections if s.name==SHAPE]
    if len(shapes)!=1 or shapes[0].type!=SHT_PROGBITS:
        raise ValueError("missing compiler shape section")
    sec=shapes[0]
    symbols=list(elf.symbols())
    output={}
    inline_sections=[s for s in elf.sections if s.name==INLINE]
    if len(inline_sections)>1:
        raise ValueError("duplicate inline section")
    for name,off,extent,kind,bind,idx in symbols:
        if idx!=sec.idx or not name.startswith(SHAPE_PREFIX):
            continue
        key=name.removeprefix(SHAPE_PREFIX)
        if key not in records or key in output or extent!=24 or off%8 or off+24>sec.size:
            raise ValueError("invalid or unknown compiler shape record")
        row=dict(records[key])
        size,align,element=struct.unpack_from("<QQQ",elf.data,sec.off+off)
        matches=[s for s in symbols if s[0]==row["name"] and s[3]==1 and s[4]==(0 if row["local"] else 1) and 0<s[5]<len(elf.sections)]
        if len(matches)!=1:
            raise ValueError("compiler storage symbol absent or ambiguous: "+row["name"])
        _,address,symbol_size,_,_,section_index=matches[0]
        section=elf.sections[section_index]
        if (size!=symbol_size or not 0<element<=size<=0x1000000 or size%element or
            not 0<align<=65536 or align&(align-1) or address%align or
            section.name not in SECTIONS or address+size>section.size or
            section.type!=(SHT_NOBITS if section.name==".bss" else SHT_PROGBITS)):
            raise ValueError("compiler shape/storage disagreement: "+row["name"])
        if not row["array"] and element!=size:
            raise ValueError("scalar size differs")
        row.update(size=size,alignment=align,count=size//element if row["array"] else None,
                   section=section.name,offset=address)
        output[key]=row
    if not output:
        raise ValueError("no active compiler storage shapes")
    if inline_sections:
        section=inline_sections[0]
        actual={(name,off,size) for name,off,size,kind,bind,idx in symbols
                if idx==section.idx and kind==1}
        captured={(r["name"],r["offset"],r["size"]) for r in output.values() if r["section"]==INLINE}
        if actual!=captured:
            raise ValueError("incomplete marked inline compiler inventory")
        inline={"size":section.size,"alignment":section.alignment}
    else:
        inline=None
    return output,inline


def prepare_includes(donor, paths):
    targets=set()
    for text in paths:
        for name in INC.findall(text):
            if not name.startswith("assets/") or not name.endswith(".inc.c"):
                continue
            if any((donor/root/name).is_file() for root in ("","build/ntsc-1.0","extracted/ntsc-1.0")):
                continue
            stem=name.removesuffix(".inc.c")
            candidates=[stem+".png",stem] if stem.endswith((".bin",".jpg")) else [stem+".png"]
            if any((donor/root/candidate).is_file() for root in ("","extracted/ntsc-1.0") for candidate in candidates):
                targets.add("build/ntsc-1.0/"+name)
    if targets:
        subprocess.run(["make","-j4","VERSION=ntsc-1.0",*sorted(targets)],cwd=donor,check=True)


def export_reference(donor,native_root,cc,layout_contract,jobs):
    sources,owners=discover(donor)
    base=donor/"extracted/ntsc-1.0"
    overlays={}
    for name,owner in owners.items():
        p=base/name
        text=p.read_text()
        includes,rows=generated(text,name)
        header=PurePosixPath(name).with_suffix(".h").as_posix()
        # Only extractor static forward declarations are changed to extern;
        # assembler retains each original local/global ELF binding.
        h=re.sub(r"(?m)^static\s+","extern ",(base/header).read_text())
        hr=parse_header(header,h)
        overlays[name]=(text,includes,rows,header,hr,owner)
    prepare_includes(donor,[s[0] for s in sources.values()]+[s[0] for s in overlays.values()])
    with tempfile.TemporaryDirectory(prefix="rgds-shape-probe-") as td:
        work=Path(td)
        plan=work/"plan";plan.mkdir()
        actual,_=validate(load_contract(layout_contract),*donor_inputs(donor))
        generate(donor,plan,actual["groups"],actual["layout"],actual["original_vrom"],
                 actual["native_vrom"],actual["deltas"])
        flags=subprocess.check_output(["make","-s","--no-print-directory","-f",str(native_root/"Makefile.native"),
                    "CC="+cc,"RGDS_ASSET_PLAN="+str(plan),"native-game-flags"],cwd=donor,text=True).splitlines()
        def compile_one(item):
            name,(text,marked_rows,incs)=item
            path=donor/name
            known=[r for _,_,r in marked_rows]
            for inc in incs:
                known += [r for _,_,r in overlays[inc][2]]
            # Only this disposable source and its exclusively owned generated
            # overlay are edited; restore originals even on compiler failure.
            original={path:text}
            for inc in incs:
                original[base/inc]=overlays[inc][0]
            with tempfile.TemporaryDirectory(dir=work,prefix="unit-") as d:
                tmp=Path(d)
                raw,fixed,obj=[tmp/n for n in ("raw.i","fixed.i","unit.o")]
                try:
                    path.write_text(private_sections(instrument(text,marked_rows)))
                    for inc in incs:
                        (base/inc).write_text(instrument(overlays[inc][0],overlays[inc][2]))
                    subprocess.run([cc,*flags,"-DPORT_RGDS_STATIC_FIXUPS","-E","-P",name,"-o",str(raw)],
                                   cwd=donor,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
                    lowered,_=lower(raw.read_text())
                    fixed.write_text(lowered)
                    subprocess.run([cc,*flags,"-g0","-x","cpp-output","-c",str(fixed),"-o",str(obj)],
                                   cwd=donor,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
                    try:
                        found,inline=read_shapes(obj,known)
                    except ValueError as e:
                        raise ValueError(name+": "+str(e)) from None
                except subprocess.CalledProcessError as e:
                    # Do not print preprocessed private initializer excerpts.
                    reason=(e.stderr or b"").decode(errors="replace").splitlines()
                    safe=[line[:500] for line in reason if re.search(r"(?:fatal error|error):",line)]
                    raise ValueError("probe compiler failed for "+name+": "+"; ".join(safe[:4])) from None
                finally:
                    for file,content in original.items():file.write_text(content)
            result={"source_sha256":hashlib.sha256(text.encode()).hexdigest(),
                    "inline":inline,"marked":[found[r["key"]] for _,_,r in marked_rows if r["key"] in found],
                    "overlays":{}}
            for inc in incs:
                _,includes,rows,header,hr,_=overlays[inc]
                if not all(r["key"] in found for _,_,r in rows):
                    raise ValueError("incomplete active generated overlay: "+inc)
                items=[found[r["key"]] for _,_,r in rows]
                # Make incomplete extern array declarations complete where
                # the private compiler proved the exact number of elements.
                by_name={r["name"]:r for r in items}
                header_rows=[]
                for r in hr:
                    r=dict(r)
                    if r["kind"]=="extern" and r["name"] in by_name:
                        v=by_name[r["name"]]
                        if v["array"]:r["bounds"]=f"[{v['count']}]"
                    header_rows.append(r)
                render_header(header,header_rows)
                result["overlays"][inc]={"includes":includes,"header":header_rows,"definitions":items}
            validate_unit(name,result)
            return name,result
        # Finish the entire targeted probe and retain every sanitized
        # failure identity, rather than repeat setup for one error at a time.
        def probe(item):
            try:
                name,unit=compile_one(item)
                return name,unit,None
            except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as e:
                return item[0],None,str(e)[:1000]
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
            results=list(pool.map(probe,sorted(sources.items())))
        failures=[(name,error) for name,_,error in results if error is not None]
        for name,error in failures:
            print("Storage contract rejected: "+name+": "+error,flush=True)
        if failures:
            raise ValueError(f"{len(failures)}/{len(results)} targeted retail TUs failed")
        units={name:unit for name,unit,_ in results}
    result={"format":1,"donor":PIN,"rom_version":"ntsc-1.0","units":units}
    validate_contract(result)
    return result


def validate_row(row,section=None):
    keys={"key","name","type","local","array","size","alignment","count","section","offset"}
    if not isinstance(row,dict) or set(row)!=keys:
        raise ValueError("invalid storage record fields")
    if (not isinstance(row["key"],str) or not re.fullmatch(r"[a-f0-9]{24}",row["key"]) or
        not isinstance(row["name"],str) or not re.fullmatch(IDENT,row["name"]) or
        not isinstance(row["type"],str) or not re.fullmatch(CTYPE,row["type"]) or
        type(row["local"]) is not bool or type(row["array"]) is not bool or
        any(type(row[k]) is not int for k in ("size","alignment","offset")) or
        not 0<row["size"]<=0x1000000 or not 0<row["alignment"]<=65536 or
        row["alignment"]&(row["alignment"]-1) or not 0<=row["offset"]<0x10000000 or
        row["offset"]%row["alignment"] or row["section"] not in SECTIONS or
        (section is not None and row["section"]!=section)):
        raise ValueError("invalid storage identity/type/extent")
    if row["array"]:
        if type(row["count"]) is not int or not 0<row["count"]<=row["size"] or row["size"]%row["count"]:
            raise ValueError("invalid compiled array count")
    elif row["count"] is not None:
        raise ValueError("scalar must not have an array count")


def validate_unit(name,unit):
    require_path(name,SOURCE)
    if (not isinstance(unit,dict) or set(unit)!={"source_sha256","inline","marked","overlays"} or
        not isinstance(unit["source_sha256"],str) or not re.fullmatch(r"[a-f0-9]{64}",unit["source_sha256"]) or
        not isinstance(unit["marked"],list) or not isinstance(unit["overlays"],dict)):
        raise ValueError("invalid source unit")
    rows=unit["marked"]
    if rows:
        inline=unit["inline"]
        if (not isinstance(inline,dict) or set(inline)!={"size","alignment"} or
            any(type(v) is not int for v in inline.values()) or
            not 0<inline["size"]<=0x1000000 or not 0<inline["alignment"]<=65536 or
            inline["alignment"]&(inline["alignment"]-1)):
            raise ValueError("invalid inline object extent")
        end=0
        for row in sorted(rows,key=lambda r:r["offset"]):
            validate_row(row,INLINE)
            if not end<=row["offset"]<row["offset"]+row["size"]<=inline["size"]:
                raise ValueError("overlapping inline symbols")
            end=row["offset"]+row["size"]
    elif unit["inline"] is not None:
        raise ValueError("unaccounted inline reservation")
    all_rows=list(rows)
    for inc,o in unit["overlays"].items():
        require_path(inc,GENPATH)
        if not isinstance(o,dict) or set(o)!={"includes","header","definitions"} or not isinstance(o["includes"],list) or not isinstance(o["definitions"],list) or not o["definitions"]:
            raise ValueError("invalid generated overlay contract")
        for h in o["includes"]:clean_path(h)
        render_header(PurePosixPath(inc).with_suffix(".h").as_posix(),o["header"])
        for row in o["definitions"]:
            validate_row(row)
            if row["section"]==INLINE:
                raise ValueError("generated overlay unexpectedly marked inline")
        all_rows.extend(o["definitions"])
    if not all_rows or len({r["key"] for r in all_rows})!=len(all_rows) or len({r["name"] for r in all_rows})!=len(all_rows):
        raise ValueError("empty or duplicate active storage symbols")


def validate_contract(data):
    if (not isinstance(data,dict) or set(data)!={"format","donor","rom_version","units"} or
        type(data["format"]) is not int or data["format"]!=1 or data["donor"]!=PIN or data["rom_version"]!="ntsc-1.0" or
        not isinstance(data["units"],dict) or not 1<=len(data["units"])<=128):
        raise ValueError("invalid source-only payload contract")
    for name,unit in data["units"].items():validate_unit(name,unit)


def declaration(r):
    array=f"[{r['count']}]" if r["array"] else ""
    n=r["name"]
    return (f"extern {r['type']} {n}{array};\n"
            f"typedef char __rgds_size_{r['key']}[(sizeof({n})=={r['size']}u)?1:-1];\n")


def asm(lines):
    return "__asm__("+json.dumps("\n".join(lines)+"\n")+");\n"


def symbol_lines(r):
    name=r["name"]
    return [f".{'local' if r['local'] else 'global'} {name}",f".type {name}, %object",
            name+":",f".zero {r['size']}",f".size {name}, {r['size']}"]


def individual_storage(r):
    flags,kind=SECTIONS[r["section"]]
    return asm([f'.pushsection {r["section"]},"{flags}",%{kind}',f".balign {r['alignment']}",
                *symbol_lines(r),".popsection"])


def inline_storage(unit):
    if not unit["marked"]:return ""
    spec=unit["inline"]
    lines=[f'.pushsection {INLINE},"aw",%progbits',f".balign {spec['alignment']}"]
    end=0
    for r in sorted(unit["marked"],key=lambda r:r["offset"]):
        if r["offset"]>end:lines.append(f".zero {r['offset']-end}")
        lines.extend(symbol_lines(r))
        end=r["offset"]+r["size"]
    if spec["size"]>end:lines.append(f".zero {spec['size']-end}")
    lines.append(".popsection")
    return asm(lines)


def rewrite_source(name,text,unit):
    validate_unit(name,unit)
    if hashlib.sha256(text.encode()).hexdigest()!=unit["source_sha256"]:
        raise ValueError("patched donor changed since storage review: "+name)
    active={r["key"]:r for r in unit["marked"]}
    found=set()
    for start,end,shape in reversed(marked(text,name)):
        if shape["key"] not in active:continue
        r=active[shape["key"]]
        if any(r[k]!=shape[k] for k in shape):
            raise ValueError("marked source identity mismatch")
        found.add(r["key"])
        # Preserve preprocessor branch structure. Only actual active
        # declarations are replaced, not inactive version-specific data.
        text=text[:start]+declaration(r)+text[end:]
    if found!=set(active) or set(overlay_names(text))!=set(unit["overlays"]):
        raise ValueError("source payload occurrence inventory changed")
    locals_={r["name"] for r in unit["marked"] if r["local"]}
    locals_.update(r["name"] for o in unit["overlays"].values() for r in o["definitions"] if r["local"])
    # Convert matching file-scope tentative forward declarations only.
    forward=re.compile(rf"(?m)^[ \t]*{DECL}\s*;")
    def change(m):
        if m["local"] and m["name"] in locals_:
            return re.sub(r"\bstatic\b","extern",m[0],count=1)
        return m[0]
    return forward.sub(change,text)+"\n"+inline_storage(unit)


def materialize(data,donor,sources_out,includes_out):
    validate_contract(data)
    current,_=discover(donor)
    if set(current)!=set(data["units"]):
        raise ValueError("patched donor source storage inventory differs")
    # Validate all outputs before writing anything.
    outputs={}
    for name,unit in data["units"].items():
        outputs[sources_out/name]=rewrite_source(name,current[name][0],unit)
        for inc,overlay in unit["overlays"].items():
            header=PurePosixPath(inc).with_suffix(".h").as_posix()
            outputs[includes_out/header]=render_header(header,overlay["header"])
            text="".join(f'#include "{h}"\n' for h in overlay["includes"])
            text+="".join(declaration(r) for r in overlay["definitions"])
            text+="".join(individual_storage(r) for r in overlay["definitions"])
            outputs[includes_out/inc]=text
    if any(p.exists() or p.is_symlink() for p in outputs):
        raise ValueError("refusing to overwrite generated storage inputs")
    for p,content in outputs.items():
        p.parent.mkdir(parents=True,exist_ok=True)
        with p.open("x") as f:f.write(content)
    return len(data["units"]),sum(len(u["marked"]) for u in data["units"].values()),sum(len(o["definitions"]) for u in data["units"].values() for o in u["overlays"].values())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    private=sub.add_parser("private-sections")
    private.add_argument("source",type=Path)
    e=sub.add_parser("export-reference")
    e.add_argument("--native-root",type=Path,required=True)
    e.add_argument("--cc",required=True)
    e.add_argument("--layout",type=Path,required=True)
    e.add_argument("--jobs",type=int,default=4)
    e.add_argument("--out",type=Path,required=True)
    m=sub.add_parser("generate")
    m.add_argument("--contract",type=Path,required=True)
    m.add_argument("--sources-out",type=Path,required=True)
    m.add_argument("--includes-out",type=Path,required=True)
    for s in (e,m):s.add_argument("--donor",type=Path,required=True)
    a=p.parse_args()
    try:
        if a.mode=="private-sections":
            text=a.source.read_text()
            marked(text,str(a.source))
            print(private_sections(text),end="")
        elif a.mode=="export-reference":
            if not 1<=a.jobs<=8:raise ValueError("invalid probe concurrency")
            data=export_reference(a.donor.resolve(),a.native_root.resolve(),a.cc,a.layout,a.jobs)
            with a.out.open("x") as f:json.dump(data,f,sort_keys=True,separators=(",",":"));f.write("\n")
            print("Compiler storage contract:",len(data["units"]),"source units;",
                  sum(len(u["marked"]) for u in data["units"].values()),"marked objects;",
                  sum(len(o["definitions"]) for u in data["units"].values() for o in u["overlays"].values()),"generated overlay objects")
        else:
            print("Source-only typed reservations:",materialize(load_contract(a.contract),a.donor,a.sources_out,a.includes_out))
    except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as e:
        p.exit(1,"Storage contract rejected: "+str(e)+"\n")


if __name__=="__main__":
    main()
