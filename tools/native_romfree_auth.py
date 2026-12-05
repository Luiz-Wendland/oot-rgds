"""ROM-free v2 cache authentication, shared by the sealer and first boot.

A trusted digest in the ELF authenticates a manifest of original reference
range hashes and exact old/new pointer words. The cache itself cannot
choose either the expected digest or an allowed relocation. Every byte
is verified, including rebased words, before the C loader writes memory.
The legacy whole-bundle digest format stays unchanged.
"""
import hashlib
import json
import struct

from native_bundle_format import HEADER, ENTRY, MAGIC, BOOT_TRUST, PAGE_SIZES
from native_rom_recipe import reconstruct

ROMFREE_FLAG = 0x80000000
AUTH_MAGIC = b"RGDSRP2\0"
AUTH_HEADER = struct.Struct("<8sI32s")
AUTH_RANGE = struct.Struct("<QQ32sQ")
AUTH_FIX = struct.Struct("<QQQQ")
MAX_MANIFEST = 16*1024*1024
MAX_RANGE = 16*1024*1024
LOW,HIGH=0x20000000,0x40000000


def sha(data):
    return hashlib.sha256(data).digest()


def hash_hex(s):
    if not isinstance(s,str) or len(s)!=64 or any(c not in "0123456789abcdef" for c in s):
        raise ValueError("invalid reference digest")
    return bytes.fromhex(s)


def fixups(row):
    size=row["size"]
    if not isinstance(row["rebase"],list) or len(row["rebase"])>size//4:
        raise ValueError("invalid rebasing table count")
    end=0
    old=[]
    for field,width in (("gfx",4),("scene",8)):
        for rec in row[field]:
            if (not isinstance(rec,list) or len(rec) not in (2,3) or
                    any(type(v) is not int for v in rec)):
                raise ValueError("invalid reference relocation")
            site,offset,*external=rec
            base=external[0] if external else row["reference_address"]
            old.append([site,width,base+offset])
    old.sort()
    if len(old)!=len(row["rebase"]):
        raise ValueError("missing or excess rebase")
    for ref,rec in zip(old,row["rebase"]):
        if (not isinstance(rec,list) or len(rec)!=4 or any(type(v) is not int for v in rec)
                or rec[:3]!=ref):
            raise ValueError("rebase disagrees with proven reference relocation")
        site,width,previous,value=rec
        if (width not in (4,8) or site%8!=8-width or not end<=site<=size-width or
                not LOW<=previous<HIGH or not LOW<=value<HIGH):
            raise ValueError("invalid rebased pointer word")
        end=site+width
        yield site,width,previous,value


def manifest_bytes(recipe):
    """Exact deterministic manifest; no payload values outside pointer words."""
    fields={"format","unresolved","reference_contract_sha256","ranges"}
    if not isinstance(recipe,dict) or set(recipe) not in (fields,fields|{"runtime_sha256"}) or recipe["format"]!=2 or recipe["unresolved"]!=[]:
        raise ValueError("invalid v2 recipe envelope")
    hash_hex(recipe["reference_contract_sha256"])
    if "runtime_sha256" in recipe:hash_hex(recipe["runtime_sha256"])
    rows=recipe["ranges"]
    if not isinstance(rows,list) or not 1<=len(rows)<=2048:
        raise ValueError("invalid v2 range count")
    # Commit to the full recipe, not just the pointer words and range hashes.
    # The post-seal runtime digest is excluded to avoid a circular digest.
    projection={k:recipe[k] for k in fields}
    recipe_hash=sha(json.dumps(projection,sort_keys=True,separators=(",",":")).encode())
    out=bytearray(AUTH_HEADER.pack(AUTH_MAGIC,len(rows),recipe_hash))
    end=LOW
    seen=set()
    for row in rows:
        keys={"reference_address","size","rom_ops","gfx","scene","vrom","sha256",
              "name","address","identity","rebase"}
        if not isinstance(row,dict) or set(row)!=keys:
            raise ValueError("invalid v2 range fields")
        addr,size,old=row["address"],row["size"],row["reference_address"]
        if (any(type(v) is not int for v in (addr,size,old)) or not 0<size<=MAX_RANGE or
                not end<=addr<addr+size<=HIGH or not LOW<=old<old+size<=HIGH or
                not isinstance(row["name"],str) or row["name"] in seen):
            raise ValueError("invalid v2 range extent")
        seen.add(row["name"]);end=addr+size
        for field in ("rom_ops","gfx","scene","vrom"):
            if not isinstance(row[field],list):raise ValueError("invalid v2 recipe array")
        fixes=list(fixups(row))
        out.extend(AUTH_RANGE.pack(addr,size,hash_hex(row["sha256"]),len(fixes)))
        for rec in fixes:out.extend(AUTH_FIX.pack(*rec))
        if len(out)>MAX_MANIFEST:raise ValueError("manifest exceeds size limit")
    return bytes(out)


def verify_trust(elf,recipe,page_size):
    rows=[s for s in elf.sections if s.name==".rgds_boot_trust"]
    if len(rows)!=1 or rows[0].size!=BOOT_TRUST.size:
        raise ValueError("missing portable startup trust")
    page,identity,expected=BOOT_TRUST.unpack(elf.section_bytes(rows[0]))
    manifest=manifest_bytes(recipe)
    if (page_size not in PAGE_SIZES or page!=page_size|ROMFREE_FLAG or
            not any(identity) or expected!=sha(manifest)):
        raise ValueError("portable recipe differs from the ELF trust manifest")
    return identity,manifest


def rebase_range(row,rom):
    original=reconstruct(rom,row["size"],row["rom_ops"],row["sha256"],
                         row["reference_address"],row["gfx"],row["scene"],row["vrom"])
    for site,width,old,new in fixups(row):
        if int.from_bytes(original[site:site+width],"little")!=old:
            raise ValueError("reference pointer word differs from the verified recipe")
        original[site:site+width]=new.to_bytes(width,"little")
    return original


def verify_range(row,data,actual_digest):
    if len(data)!=row["size"] or sha(data)!=actual_digest:
        raise ValueError("corrupt actual range: "+row["name"])
    # Undo ONLY the exact trusted relocation words. No ignored bytes:
    # every new pointer value must match and all other bytes hash as before.
    original=bytearray(data)
    for site,width,old,new in fixups(row):
        if int.from_bytes(original[site:site+width],"little")!=new:
            raise ValueError("corrupt rebased pointer: "+row["name"])
        original[site:site+width]=old.to_bytes(width,"little")
    if sha(original)!=hash_hex(row["sha256"]):
        raise ValueError("canonical reference digest differs: "+row["name"])


def write_bundle(file,rows,rom,identity,page_size,manifest,progress_cb=None):
    # The actual per-range hashes can only be calculated from the player's
    # ROM. Reserve the table, stream reconstructed data, then fill the table.
    file.write(HEADER.pack(MAGIC,page_size,len(rows),identity))
    table_start=file.tell()
    file.write(bytes(len(rows)*ENTRY.size))
    records=[]
    for i,row in enumerate(rows,1):
        data=rebase_range(row,rom)
        actual=sha(data)
        verify_range(row,data,actual)
        records.append(ENTRY.pack(row["address"],row["size"],actual))
        file.write(data)
        if progress_cb is not None:
            progress_cb(i,len(rows),row["name"])
    file.write(manifest)
    stop=file.tell()
    file.seek(table_start)
    file.write(b"".join(records))
    file.seek(stop)


def verify_cache(file,rows,identity,page_size,manifest):
    if file.read(HEADER.size)!=HEADER.pack(MAGIC,page_size,len(rows),identity):
        raise ValueError("portable cache identity mismatch")
    records=[]
    for row in rows:
        raw=file.read(ENTRY.size)
        if len(raw)!=ENTRY.size:raise ValueError("truncated portable cache table")
        addr,size,digest=ENTRY.unpack(raw)
        if (addr,size)!=(row["address"],row["size"]):
            raise ValueError("portable cache range identity mismatch")
        records.append(digest)
    for row,digest in zip(rows,records):
        verify_range(row,file.read(row["size"]),digest)
    if file.read(len(manifest))!=manifest or file.read(1):
        raise ValueError("portable cache trust manifest mismatch")
