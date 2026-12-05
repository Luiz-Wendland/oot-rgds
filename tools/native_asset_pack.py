#!/usr/bin/env python3
"""Plan and link private LP64 assets in the donor's actual ROM spec order.

Adapted from the segment grouping/VROM relocation approach in oot-rgds-test.
Here the native donor links assets into its ELF, so partial links preserve
unresolved references until the final game link. No ROM or game bytes are
uploaded, and this tool never certifies a changed layout for gameplay.
"""
import argparse
import hashlib
import json
import re
import shlex
import subprocess
from pathlib import Path
from elfmini import Elf, SHF_ALLOC, SHF_EXEC, SHT_PROGBITS

PIN = '2e5f586466b95fd64eb82914a1fc5e83e3de3f94'
NAME = r'[A-Za-z_]\w*'
LIMIT = 0x10000000
GPK = 'port/src_gen/gameplay_keep_blob.o'
LOOSE_GROUP = 'non_vrom_assets'
LOOSE_SECTION_PREFIX = '.rgds_payload_'
DEFS = ['-DPLATFORM_N64=1','-DPLATFORM_GC=0','-DPLATFORM_IQUE=0',
        '-DOOT_VERSION=NTSC_1_0','-DOOT_REGION=REGION_US',
        '-DOOT_REVISION=0','-DDEBUG_FEATURES=0']

def align(v):
    return (v+15)&~15

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def parse_spec(text):
    segments = {}
    current = None
    for raw in text.splitlines():
        line = raw.strip()
        if line == 'beginseg':
            if current is not None:
                raise ValueError('nested spec')
            current = [None, []]
        elif line == 'endseg':
            if current is None or not current[0] or current[0] in segments:
                raise ValueError('invalid or duplicate spec segment')
            segments[current[0]] = current[1]
            current = None
        elif current is not None:
            m = re.fullmatch(r'name\s+"('+NAME+r')"',line)
            if m:
                if current[0] is not None:
                    raise ValueError('duplicate spec name')
                current[0]=m[1]
            m = re.fullmatch(r'include\s+"\*?\$\(BUILD_DIR\)/([^"]+)"',line)
            if m:
                p=Path(m[1])
                if p.is_absolute() or '..' in p.parts or p.suffix!='.o':
                    raise ValueError('invalid spec member')
                current[1].append(p.as_posix())
            elif line.startswith('include '):
                raise ValueError('unsupported spec include '+line)
    if current is not None or not segments:
        raise ValueError('incomplete spec')
    return segments

def read_map(text):
    body=text.split('VromMapEntry gVromMap[] = {',1)[1].split('};',1)[0]
    rows=[]
    for line in body.splitlines():
        line=line.strip()
        if not line:
            continue
        m=re.fullmatch(r'\{\s*_('+NAME+r')SegmentRomStart,\s*_\1SegmentRomEnd,\s*[^{}]+\s*\},(?:\s*/\*.*\*/)?',line)
        if not m:
            raise ValueError('unknown VROM map row: '+line)
        rows.append(m[1])
    n=re.search(r'gVromMapCount\s*=\s*(\d+)',text)
    if not n or int(n[1])!=len(rows) or len(rows)!=len(set(rows)):
        raise ValueError('VROM map inventory mismatch')
    return rows

def canonical(path):
    p=Path(path)
    if p.is_absolute() or '..' in p.parts or p.suffix!='.o':
        raise ValueError('invalid native object '+path)
    if p.parts[:2] in (('extracted','ntsc-1.0'),('build','ntsc-1.0')):
        p=Path(*p.parts[2:])
    return p.as_posix()

def inventory(donor, manifest, cc):
    if subprocess.check_output(['git','rev-parse','HEAD'],cwd=donor,text=True).strip()!=PIN:
        raise ValueError('wrong donor revision')
    spec_text=subprocess.check_output([cc,*DEFS,'-E','-P','-x','c','-I'+str(donor),str(donor/'spec/spec')],text=True)
    spec=parse_spec(spec_text)
    rows=read_map((donor/'port/src_gen/vrom_map.c').read_text())
    lookup={}
    for path in manifest:
        key=canonical(path)
        if key in lookup:
            raise ValueError('duplicate native object '+key)
        lookup[key]=path
    groups={}
    used=set()
    for name in rows:
        if name not in spec or not spec[name]:
            raise ValueError('missing spec group '+name)
        if name=='gameplay_keep':
            expected=spec[name]
            blob=(donor/'port/src_gen/gameplay_keep_blob.c').read_text()
            actual=[str(Path(s).with_suffix('.o')) for s in re.findall(r'^#include "([^"]+\.c)"',blob,re.M)]
            if expected!=actual:
                raise ValueError('gameplay_keep blob order differs from spec')
            members=[GPK]
        else:
            members=spec[name]
        missing=[s for s in members if s not in lookup]
        if missing:
            raise ValueError(name+': missing native member '+', '.join(missing[:5]))
        if used.intersection(members):
            raise ValueError(name+': member belongs to multiple VROM groups')
        used.update(members)
        groups[name]=[lookup[m] for m in members]
    return groups,[lookup[k] for k in sorted(lookup.keys()-used)]

def elf_object(path):
    e=Elf(path)
    if e.bits!=64 or e.e!='<' or e.data[16:20]!=b'\x01\x00\xb7\x00':
        raise ValueError('expected AArch64 relocatable object: '+str(path))
    return e

def group_link(cc, name, root, members, out, section_prefix='.rgds_asset_', objcopy=None):
    if not re.fullmatch(NAME,name) or not members:
        raise ValueError('invalid group name/members')
    secname=section_prefix+name
    prefix='__rgds_asset_'+name
    paths=[]
    for member in members:
        path=(root/member).resolve(strict=True)
        if not path.is_relative_to(root):
            raise ValueError('asset path escapes object root')
        e=elf_object(path)
        for s in e.sections:
            if not s.size or not s.flags&SHF_ALLOC:
                continue
            if (s.type!=SHT_PROGBITS or s.flags&SHF_EXEC or
                not (s.name=='.oot_gfx_fixups' or
                     s.name.startswith(('.data','.rodata','.sdata')))):
                raise ValueError(f'{member}: unsupported allocated section {s.name}')
        paths.append(path)
    script=out/(name+'.ld')
    output=out/(name+'.o')
    # Explicit member order from spec. Do not sort by filename.
    script.write_text('SECTIONS {\n  '+secname+' ALIGN(16) : {\n    '+prefix+'_start = .;\n'+
        ''.join('    "'+str(p)+'"(.data .data.* .rodata .rodata.* .sdata .sdata.*)\n' for p in paths)+
        '    . = ALIGN(16);\n    '+prefix+'_end = .;\n  }\n'
        '  .oot_gfx_fixups : { *(.oot_gfx_fixups) }\n}\n')
    response=out/(name+'.rsp')
    response.write_text('\n'.join(shlex.quote(str(p)) for p in paths)+'\n')
    cmd=[cc,'-nostdlib','-no-pie','-r','-Wl,-T,'+str(script),'-o',str(output),'@'+str(response)]
    subprocess.run(cmd,check=True)
    # ALIGN(16) gives the partial link the correct offsets, but GNU ld can
    # still carry forward an 8-byte sh_addralign from the inputs. The final
    # link must place the group at the 16-byte boundary promised by VROM.
    e=elf_object(output)
    def grouped_section(elf):
        sections=[s for s in elf.sections if s.name==secname]
        if len(sections)!=1 or sections[0].addr or not 0<sections[0].size<=0x1000000 or sections[0].size%16:
            raise ValueError(name+': invalid grouped section')
        return sections[0]
    sec=grouped_section(e)
    if sec.alignment<16:
        if objcopy is None:
            objcopy=subprocess.check_output([cc,'-print-prog-name=objcopy'],text=True).strip()
        subprocess.run([objcopy,'--set-section-alignment',secname+'=16',str(output)],check=True)
        e=elf_object(output)
        sec=grouped_section(e)
        if sec.alignment<16:
            raise ValueError(name+': grouped section still lacks 16-byte alignment after objcopy')
    for s in e.sections:
        if s.size and s.flags&SHF_ALLOC and s.name not in (secname,'.oot_gfx_fixups'):
            raise ValueError(name+': orphan allocated section '+s.name)
    symbols={}
    bounds={}
    for n,v,z,k,b,s in e.symbols():
        if s!=sec.idx or b not in (1,2):
            continue
        if n in (prefix+'_start',prefix+'_end'):
            bounds[n]=v
        elif k==1 and z:
            if n in symbols or v+z>sec.size:
                raise ValueError(name+': invalid native symbol '+n)
            symbols[n]=[v,z]
    if bounds!={prefix+'_start':0,prefix+'_end':sec.size} or not symbols:
        raise ValueError(name+': group boundary/symbol inventory mismatch')
    return {'bytes':sec.size,'symbols':symbols},output

def read_constants(text):
    return {m[1]:int(m[2],16) for m in re.finditer(r'^('+NAME+r')\s*=\s*(0x[0-9a-fA-F]+);',text,re.M)}

def vrom_ranges(groups, layout, constants):
    end=max(v for k,v in constants.items() if k.endswith('SegmentRomEnd'))
    next_addr=align(end)
    old_ranges={}
    new_ranges={}
    for name in groups:
        pre='_'+name+'SegmentRom'
        a,b=constants[pre+'Start'],constants[pre+'End']
        n=layout[name]['bytes']
        if not 0<=a<b<=LIMIT or not 0<n<=0x1000000:
            raise ValueError(name+': invalid VROM bounds')
        old_ranges[name]=[a,b]
        if n==b-a:
            new_ranges[name]=[a,b]
        else:
            new_ranges[name]=[next_addr,next_addr+n]
            next_addr=align(next_addr+n)
        if next_addr>=LIMIT:
            raise ValueError('native VROM range exhausted')
    for ranges in (old_ranges,new_ranges):
        spans=sorted(ranges.values())
        if any(a[1]>b[0] for a,b in zip(spans,spans[1:])):
            raise ValueError('overlapping VROM ranges')
    return old_ranges,new_ranges

def reference_delta(ref, name, native, old_range):
    sections=[s for s in ref.sections if s.name=='..'+name and s.type==SHT_PROGBITS]
    if len(sections)!=1:
        return {'error':'missing reference asset section'}
    s=sections[0]
    if s.size!=old_range[1]-old_range[0]:
        return {'error':'reference segment size differs from pinned VROM','reference_bytes':s.size}
    old={n:[v-s.addr,z] for n,v,z,k,b,idx in ref.symbols()
         if idx==s.idx and b==1 and k==1 and z}
    if not old or any(o<0 or o+z>s.size for o,z in old.values()):
        return {'error':'invalid reference symbol inventory'}
    cur=native['symbols']
    missing=sorted(old.keys()-cur.keys())
    moved={n:{'old':old[n],'native':cur[n]} for n in sorted(old.keys()&cur.keys()) if old[n]!=cur[n]}
    return {'missing':missing,'moved':moved,'native_only':sorted(cur.keys()-old.keys()),
            'same_layout':not missing and not moved and s.size==native['bytes']}

def changes_for(name, old, new, constants):
    pre='_'+name+'Segment'
    result={pre+'RomStart':new[0],pre+'RomEnd':new[1],pre+'RomSize':new[1]-new[0]}
    if new[1]-new[0]!=old[1]-old[0] and pre+'Start' in constants and pre+'End' in constants:
        start,end=constants[pre+'Start'],constants[pre+'End']
        if end-start==old[1]-old[0]:
            n=new[1]-new[0]
            result.update({pre+'End':start+n,pre+'Size':n})
            # These aliases are moved only when they actually described the
            # full original segment or its terminal boundary.
            for suffix in ('DataEnd','RoDataEnd','BssStart','BssEnd'):
                if constants.get(pre+suffix)==end:
                    result[pre+suffix]=start+n
            for suffix in ('DataSize','RoDataSize'):
                if constants.get(pre+suffix)==end-start:
                    result[pre+suffix]=n
    return result

def generate(donor, out, groups, layout, old, new, delta):
    header=(donor/'port/include/3ds_segment_consts.h').read_text()
    ldtext=(donor/'port/rom_symbols.ld').read_text()
    constants=read_constants(ldtext)
    changes={}
    for name in groups:
        changes.update(changes_for(name,old[name],new[name],constants))
    seen=set()
    def header_sub(m):
        n=m[1]
        if n not in changes:
            return m[0]
        seen.add(n)
        return '#define '+n+' ((u8*)0x%08xu)'%changes[n]
    header=re.sub(r'^#define ('+NAME+r') \(\(u8\*\)0x[0-9a-fA-F]+u\)$',header_sub,header,flags=re.M)
    if not {k for k in changes if k.endswith(('RomStart','RomEnd','RomSize'))}.issubset(seen):
        raise ValueError('missing VROM header constants')
    ldtext=re.sub(r'^('+NAME+r')\s*=\s*0x[0-9a-fA-F]+;',lambda m:
                  m[1]+' = 0x%08x;'%changes[m[1]] if m[1] in changes else m[0],ldtext,flags=re.M)
    generated=out/'generated';generated.mkdir(exist_ok=False)
    (generated/'3ds_segment_consts.h').write_text(header)
    (generated/'rom_symbols.ld').write_text(ldtext)
    groups=sorted(groups,key=lambda n:new[n][0])
    c=['#include <stdint.h>','typedef struct { void* romStart; void* romEnd; void* native; } VromMapEntry;',
       'typedef struct { uintptr_t start,end; unsigned changed; } RgdsVromRange;']
    c += ['extern unsigned char __rgds_asset_'+n+'_start[];' for n in groups]
    c += ['VromMapEntry gVromMap[] = {']
    c += ['{(void*)(uintptr_t)0x%x,(void*)(uintptr_t)0x%x,__rgds_asset_%s_start},'%(*new[n],n) for n in groups]
    c += ['};','unsigned int gVromMapCount = %du;'%len(groups),
          'const RgdsVromRange gRgdsVromRanges[] = {']
    c += ['{0x%x,0x%x,%d},'%(*new[n],not delta[n].get('same_layout',False)) for n in groups]
    c += ['};','const RgdsVromRange gRgdsRetiredVrom[] = {']
    retired=sorted(old[n] for n in groups if old[n]!=new[n])
    c += ['{0x%x,0x%x,1},'%tuple(x) for x in retired] or ['{0,0,0},']
    c += ['};','const unsigned int gRgdsRetiredVromCount = %du;'%len(retired)]
    (generated/'native_vrom_map.c').write_text('\n'.join(c)+'\n')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('mode',choices=['census','plan','regroup'])
    p.add_argument('--donor',type=Path,required=True)
    p.add_argument('--manifest',type=Path,required=True)
    p.add_argument('--cc',required=True)
    p.add_argument('--object-root',type=Path)
    p.add_argument('--out',type=Path)
    p.add_argument('--reference',type=Path)
    p.add_argument('--plan',type=Path)
    a=p.parse_args()
    donor=a.donor.resolve(strict=True)
    manifest=[x.strip() for x in a.manifest.read_text().splitlines() if x.strip()]
    groups,other=inventory(donor,manifest,a.cc)
    print(f'{len(groups)} VROM groups; {sum(map(len,groups.values()))} grouped objects; {len(other)} non-VROM objects',flush=True)
    if a.mode=='census':
        return 0
    if a.object_root is None or a.out is None:
        p.error('object-root and out required')
    root=a.object_root.resolve(strict=True);out=a.out.resolve()
    if not out.is_relative_to(donor/'build') or out==root:
        p.error('private build subdirectory required')
    if a.mode=='plan':
        if a.reference is None:
            p.error('reference MIPS ELF required')
        ref=Elf(a.reference)
        if ref.bits!=32 or ref.e!='>' or ref.data[18:20]!=b'\x00\x08':
            raise ValueError('expected original MIPS reference ELF')
        out.mkdir(parents=True,exist_ok=False)
    else:
        if a.plan is None:
            p.error('first-pass plan required')
        oldplan=json.loads(a.plan.read_text())
        if oldplan['groups']!=groups or oldplan['other']!=other:
            raise ValueError('second-pass source inventory changed')
        out.mkdir(parents=True,exist_ok=True)
    layout={}
    objects=[]
    objcopy=subprocess.check_output([a.cc,'-print-prog-name=objcopy'],text=True).strip()
    for name,members in groups.items():
        layout[name],obj=group_link(a.cc,name,root,members,out,objcopy=objcopy)
        objects.append(obj)
    if a.mode=='regroup':
        if oldplan['layout']!=layout:
            raise ValueError('native segment layout changed between first and final link')
        if other:
            # These are still game assets even though they have no VROM row.
            # Label them separately so they cannot disappear into ELF .data.
            _,obj=group_link(a.cc,LOOSE_GROUP,root,other,out,LOOSE_SECTION_PREFIX,objcopy)
            objects.append(obj)
        response=out/'groups.rsp'
        response.write_text('\n'.join(shlex.quote(str(p)) for p in objects)+'\n')
        print('Second-pass native layout identical; final link response written.')
        return 0
    constants=read_constants((donor/'port/rom_symbols.ld').read_text())
    old,new=vrom_ranges(groups,layout,constants)
    delta={n:reference_delta(ref,n,layout[n],old[n]) for n in groups}
    report={'donor':PIN,'reference_sha256':sha(a.reference),'groups':groups,'other':other,
            'layout':layout,'original_vrom':old,'native_vrom':new,'deltas':delta}
    (out/'plan.json').write_text(json.dumps(report,indent=2,sort_keys=True)+'\n')
    errors=[n for n,d in delta.items() if 'error' in d or d.get('missing')]
    print(f'{sum(old[n]!=new[n] for n in groups)} moved VROM ranges; '
          f'{sum(not d.get("same_layout") for d in delta.values())} groups require semantic review; '
          f'{len(errors)} missing/invalid reference inventories',flush=True)
    if errors:
        raise ValueError('reference coverage incomplete: '+', '.join(errors[:10]))
    generate(donor,out,groups,layout,old,new,delta)
    print('Private native VROM definitions and map generated; not gameplay certified.')
    return 0

if __name__=='__main__':
    raise SystemExit(main())
