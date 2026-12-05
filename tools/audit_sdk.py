#!/usr/bin/env python3
"""Inventory the actual BananaOS rootfs ELF ABIs, without modifying it.

This verifies DSO class/machine and local NEEDED closure, not device operation.
It never treats an ARM64 DSO as an ARM32 dependency or follows a symlink
outside the supplied rootfs. A complete ARM32 inventory still needs a GPU
and SDL/two-panel runtime test before selecting that ABI.
"""
import argparse
import collections
import json
import os
from pathlib import Path
import re
import struct
import subprocess

COMMON=('libc.so.6','libEGL.so.1','libGLESv2.so.2','libgbm.so.1',
        'libdrm.so.2','libSDL2-2.0.so.0','libasound.so.2',
        'libgallium-25.0.7.so','panfrost_dri.so')
LOADERS={'armhf':'ld-linux-armhf.so.3','aarch64':'ld-linux-aarch64.so.1'}

def resolve_inside(root, path):
    root=Path(root).resolve();path=Path(path)
    parts=collections.deque(path.relative_to(root).parts);resolved=[];links=0
    while parts:
        p=parts.popleft()
        if p in ('','.'): continue
        if p=='..':
            if not resolved:raise ValueError('path escapes rootfs')
            resolved.pop();continue
        candidate=root.joinpath(*resolved,p)
        if candidate.is_symlink():
            links+=1
            if links>40:raise ValueError('symlink loop')
            dest=Path(os.readlink(candidate))
            if dest.is_absolute():resolved=[];dest=dest.relative_to('/')
            parts.extendleft(reversed(dest.parts))
        else:resolved.append(p)
    return root.joinpath(*resolved)

def abi(path):
    try:
        with Path(path).open('rb') as f:h=f.read(64)
    except OSError:return None
    if len(h)<52 or h[:4]!=b'\x7fELF' or h[5]!=1:return None
    machine=struct.unpack_from('<H',h,18)[0]
    if h[4]==2 and machine==183:return 'aarch64'
    if h[4]==1 and machine==40:
        flags=struct.unpack_from('<I',h,36)[0]
        return 'armhf' if flags&0x400 else 'arm32-unknown-float-abi'
    return None

def inventory(root):
    root=Path(root).resolve();result=collections.defaultdict(lambda:collections.defaultdict(set))
    for base in ('lib','usr/lib','lib32','usr/lib32','lib64','usr/lib64'):
        try:d=resolve_inside(root,root/base)
        except ValueError:continue
        if not d.is_dir():continue
        for where,dirs,files in os.walk(d,followlinks=False):
            for name in files:
                if '.so' not in name:continue
                try:p=resolve_inside(root,Path(where)/name)
                except ValueError:continue
                a=abi(p)
                if a:result[a][name].add(p)
    return result

def needed(path):
    proc=subprocess.run(['readelf','-dW',str(path)],capture_output=True,text=True)
    if proc.returncode:raise ValueError('readelf could not inspect '+str(path))
    return re.findall(r'\(NEEDED\).*?\[([^\]]+)\]',proc.stdout)

def assess(root,arch,entries):
    missing=[];ambiguous=[];found={};queue=list(COMMON)+( [LOADERS[arch]])
    while queue:
        name=queue.pop(0)
        if name in found or name in missing or name in ambiguous:continue
        paths=entries.get(name,set())
        if len(paths)==0:missing.append(name);continue
        if len(paths)!=1:ambiguous.append(name);continue
        p=next(iter(paths));found[name]=str(p.relative_to(root))
        queue.extend(needed(p))
    return {'complete_elf_inventory':not missing and not ambiguous,'found':found,'missing':sorted(missing),'ambiguous':sorted(ambiguous)}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rootfs',type=Path);a=p.parse_args();root=a.rootfs.resolve()
    try:
        version=resolve_inside(root,root/'etc/banana/version').read_text().strip()
        board=resolve_inside(root,root/'etc/banana/board').read_text().strip()
        if (version,board)!=('0.6.0','rgds-plus'):raise ValueError('expected extracted BananaOS 0.6.0 RG DS Plus rootfs')
        entries=inventory(root)
        report={'firmware':version,'board':board,'architectures':{k:assess(root,k,entries.get(k,{})) for k in LOADERS}}
        print(json.dumps(report,indent=2))
        # Both incomplete: this is not a usable SDK for either native ABI.
        return 0 if any(v['complete_elf_inventory'] for v in report['architectures'].values()) else 1
    except (OSError,ValueError) as e:p.exit(1,f'SDK audit: {e}\n')
if __name__=='__main__':raise SystemExit(main())
