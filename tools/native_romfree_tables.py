#!/usr/bin/env python3
"""Build-only scalar audio and message metadata, never message/audio payloads.

The one-time reference exporter reads just the verified retail table
records. The ordinary compiler consumes the checked scalar contract and
the pinned public donor, not the ROM, its extracted files, or an ELF.
"""
import argparse
import json
import re
import struct
import subprocess
from pathlib import Path

from native_romfree_audio import PIN, read_public
from native_asset_pack import read_constants

MEDIA = ("MEDIUM_RAM", "MEDIUM_UNK", "MEDIUM_CART", "MEDIUM_DISK_DRIVE")
CACHE = ("CACHE_LOAD_PERMANENT", "CACHE_LOAD_PERSISTENT", "CACHE_LOAD_TEMPORARY",
         "CACHE_LOAD_EITHER", "CACHE_LOAD_EITHER_NOSYNC")
BOX_TYPES = {0:"BLACK", 1:"WOODEN", 2:"BLUE", 3:"OCARINA",
             4:"NONE_BOTTOM", 5:"NONE_NO_SHADOW", 11:"CREDITS"}
POSITIONS = ("VARIABLE", "TOP", "MIDDLE", "BOTTOM")
MESSAGE_TABLES = {"jpn":"sJpnMessageEntryTable", "nes":"sNesMessageEntryTable",
                  "staff":"sStaffMessageEntryTable"}
BANK_TABLE = "gSampleBankTable"
FONT_TABLE = "gSoundFontTable"
NAMES = {*MESSAGE_TABLES.values(), BANK_TABLE, FONT_TABLE}


def pinned(donor, name):
    return subprocess.check_output(["git","-C",str(donor),"show",PIN+":"+name],text=True)


def offsets(config, constants):
    values={}
    for name, number in re.findall(r"(?m)^  (\w+): (0x[0-9A-Fa-f]+)\s*$",config):
        if name in NAMES:
            if name in values:
                raise ValueError("duplicate public table location")
            values[name]=int(number,16)
    if set(values)!=NAMES:
        raise ValueError("missing public table locations")
    start=constants["_codeSegmentStart"]
    size=constants["_codeSegmentRomEnd"]-constants["_codeSegmentRomStart"]
    result={name:addr-start for name,addr in values.items()}
    if any(not 0<=off<size-16 or off%4 for off in result.values()):
        raise ValueError("table location outside original code segment")
    return result


def actual_audio(code, offset):
    if not 0<=offset<=len(code)-16:
        raise ValueError("audio table header outside segment")
    count,medium,base=struct.unpack_from(">hhI",code,offset)
    if not 0<count<=256 or medium or base or any(code[offset+8:offset+16]):
        raise ValueError("unexpected retail audio table header")
    end=offset+16+16*count
    if end>len(code):
        raise ValueError("audio table outside segment")
    return list(struct.iter_unpack(">IIBBHHH",code[offset+16:end]))


def identities(public, prefix):
    pairs={}
    for name,size in public.items():
        m=re.fullmatch(prefix+r"_(\d+)_Size",name)
        if m:
            index=int(m[1])
            if index in pairs:
                raise ValueError("duplicate public audio index")
            pairs[index]=(public[name[:-5]+"_Start"],size)
    if not pairs:
        raise ValueError("missing public audio identities")
    return pairs


def audio_rows(code, loc, public):
    banks=identities(public,"SampleBank")
    fonts=identities(public,"Soundfont")
    bs=actual_audio(code,loc[BANK_TABLE])
    fs=actual_audio(code,loc[FONT_TABLE])
    if len(bs)!=max(banks)+1 or len(fs)!=len(fonts):
        raise ValueError("retail/public audio table count mismatch")
    result_b=[]
    for i,(off,size,medium,cache,a,b,c) in enumerate(bs):
        if any((a,b,c)):
            raise ValueError("unexpected samplebank short metadata")
        if i in banks:
            if (off,size)!=banks[i]:
                raise ValueError("samplebank layout mismatch")
            alias=None
        else:
            if size or off not in banks:
                raise ValueError("invalid samplebank alias")
            alias=off
        result_b.append([i,alias,medium,cache])
    result_f=[]
    for i,(off,size,medium,cache,a,b,c) in enumerate(fs):
        if (off,size)!=fonts.get(i):
            raise ValueError("soundfont layout mismatch")
        result_f.append([i,medium,cache,a>>8,a&255,b>>8,b&255,c])
    return {"banks":result_b,"fonts":result_f}


def message_rows(code, offset, segment_size):
    found={}
    previous=-1
    for pos in range(offset,len(code)-7,8):
        ident,info,addr=struct.unpack_from(">HBxI",code,pos)
        if ident==0xffff:
            if not found:
                raise ValueError("empty retail message table")
            return [[i,*found[i]] for i in sorted(found)]
        text_offset=addr & ~0x0f000000
        if (ident in found or not previous<=text_offset<segment_size or
            info>>4 not in BOX_TYPES or info&15>=len(POSITIONS)):
            raise ValueError("invalid retail message table entry")
        found[ident]=(info>>4,info&15)
        previous=text_offset
    raise ValueError("unterminated message table")


def export(donor, rom):
    # Import the normalizer only on the private export path.
    from prepare_rom import normalize, OUTPUT_SIZE
    public=read_public(donor)
    constants=read_constants(pinned(donor,"port/rom_symbols.ld"))
    loc=offsets(pinned(donor,"baseroms/ntsc-1.0/config.yml"),constants)
    with rom.open("rb") as f:
        data=normalize(f.read(OUTPUT_SIZE+1))
    code=memoryview(data)[constants["_codeSegmentRomStart"]:constants["_codeSegmentRomEnd"]]
    audio=audio_rows(code,loc,public)
    messages={}
    for lang,name in MESSAGE_TABLES.items():
        prefix="_"+lang+"_message_data_staticSegmentRom"
        messages[lang]=message_rows(code,loc[name],constants[prefix+"End"]-constants[prefix+"Start"])
    result={"format":1,"donor":PIN,"rom_version":"ntsc-1.0",
            "audio":audio,"messages":messages}
    render(result,public)
    return result


def ints(row,n):
    return isinstance(row,list) and len(row)==n and all(type(v) is int for v in row)


def render(data,public):
    if (not isinstance(data,dict) or set(data)!={"format","donor","rom_version","audio","messages"} or
        type(data["format"]) is not int or data["format"]!=1 or data["donor"]!=PIN or
        data["rom_version"]!="ntsc-1.0"):
        raise ValueError("invalid game table contract identity")
    audio=data["audio"]
    if not isinstance(audio,dict) or set(audio)!={"banks","fonts"}:
        raise ValueError("invalid audio table inventory")
    banks,fonts=identities(public,"SampleBank"),identities(public,"Soundfont")
    bankrows,fontrows=audio["banks"],audio["fonts"]
    if (not isinstance(bankrows,list) or len(bankrows)!=max(banks)+1 or
        not isinstance(fontrows,list) or len(fontrows)!=len(fonts)):
        raise ValueError("audio table count differs from public symbols")
    out={}
    rows=[]
    for i,row in enumerate(bankrows):
        if (not isinstance(row,list) or len(row)!=4 or
            not ints([row[0],row[2],row[3]],3)):
            raise ValueError("invalid samplebank row")
        index,alias,medium,cache=row
        if index!=i or not 0<=medium<len(MEDIA) or not 0<=cache<len(CACHE):
            raise ValueError("invalid samplebank enum/index")
        if i in banks and alias is None:
            rows.append(f"DEFINE_SAMPLE_BANK(SampleBank_{i}, {MEDIA[medium]}, {CACHE[cache]})")
        elif i not in banks and type(alias) is int and alias in banks:
            rows.append(f"DEFINE_SAMPLE_BANK_PTR({alias}, {MEDIA[medium]}, {CACHE[cache]})")
        else:
            raise ValueError("invalid samplebank alias inventory")
    out["assets/audio/samplebank_table.h"]="\n".join(rows)+"\n"
    rows=[]
    for i,row in enumerate(fontrows):
        if not ints(row,8):
            raise ValueError("invalid soundfont row")
        index,medium,cache,normal,dd,inst,drums,sfx=row
        if (index!=i or i not in fonts or not 0<=medium<len(MEDIA) or not 0<=cache<len(CACHE) or
            any(bank!=255 and not 0<=bank<len(bankrows) for bank in (normal,dd)) or
            not 0<=inst<=255 or not 0<=drums<=255 or not 0<=sfx<=65535):
            raise ValueError("invalid soundfont scalar metadata")
        rows.append(f"DEFINE_SOUNDFONT(Soundfont_{i}, {MEDIA[medium]}, {CACHE[cache]}, {normal}, {dd}, {inst}, {drums}, {sfx})")
    out["assets/audio/soundfont_table.h"]="\n".join(rows)+"\n"
    messages=data["messages"]
    if not isinstance(messages,dict) or set(messages)!=set(MESSAGE_TABLES):
        raise ValueError("invalid message table inventory")
    parsed={}
    for lang,rows in messages.items():
        if not isinstance(rows,list) or not 1<=len(rows)<=8192:
            raise ValueError("invalid message table count")
        prev=-1
        parsed[lang]={}
        for row in rows:
            if not ints(row,3):
                raise ValueError("invalid message row")
            ident,box,pos=row
            if not prev<ident<0xffff or box not in BOX_TYPES or not 0<=pos<len(POSITIONS):
                raise ValueError("invalid message id or textbox enum")
            parsed[lang][ident]=(box,pos)
            prev=ident
    def message(macro,ident,shape,staff=False):
        box,pos=shape
        # The native game table and declarations discard all message body
        # arguments. Actual text is reconstructed by the existing ROM loader.
        args="MSG()" if staff else "MSG(), MSG(), MSG(), MSG()"
        return f"{macro}(0x{ident:04X}, TEXTBOX_TYPE_{BOX_TYPES[box]}, TEXTBOX_POS_{POSITIONS[pos]}, {args})"
    jpn,nes=parsed["jpn"],parsed["nes"]
    if 0xfffc not in jpn or 0xfffd not in jpn or 0xfffd not in nes:
        raise ValueError("expected original message terminal identities")
    rows=[]
    for ident in sorted(set(jpn)|set(nes)):
        if ident in (0xfffc,0xfffd):
            continue # The pinned tracked donor appends these two records.
        if ident in jpn and ident in nes and jpn[ident]==nes[ident]:
            rows.append(message("DEFINE_MESSAGE",ident,jpn[ident]))
        else:
            if ident in jpn:rows.append(message("DEFINE_MESSAGE_JPN",ident,jpn[ident]))
            if ident in nes:rows.append(message("DEFINE_MESSAGE_NES",ident,nes[ident]))
    out["text/message_data.h"]="\n".join(rows)+"\n"
    out["text/message_data_staff.h"]="\n".join(message("DEFINE_MESSAGE",i,shape,True)
        for i,shape in parsed["staff"].items())+"\n"
    return out


def materialize(data,donor,dest):
    for name,source in render(data,read_public(donor)).items():
        p=dest/name
        p.parent.mkdir(parents=True,exist_ok=True)
        with p.open("x") as f:
            f.write(source)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    e=sub.add_parser("export-reference")
    e.add_argument("--rom",required=True,type=Path)
    e.add_argument("--out",required=True,type=Path)
    c=sub.add_parser("generate")
    c.add_argument("--contract",required=True,type=Path)
    c.add_argument("--out",required=True,type=Path)
    for s in (e,c):s.add_argument("--donor",required=True,type=Path)
    a=p.parse_args()
    try:
        if a.mode=="export-reference":
            data=export(a.donor,a.rom)
            with a.out.open("x") as f:
                json.dump(data,f,sort_keys=True,separators=(",",":"));f.write("\n")
            print("Scalar table metadata only:",len(data["audio"]["banks"]),"banks;",
                  len(data["audio"]["fonts"]),"fonts;",{k:len(v) for k,v in data["messages"].items()},"message IDs")
        else:
            materialize(json.loads(a.contract.read_text()),a.donor,a.out)
            print("Generated four scalar table headers; no ROM or body data")
    except (OSError,ValueError,KeyError,TypeError,struct.error,subprocess.CalledProcessError) as exc:
        p.exit(1,"Game tables rejected: "+str(exc)+"\n")


if __name__=="__main__":
    main()
