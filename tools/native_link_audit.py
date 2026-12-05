#!/usr/bin/env python3
"""Audit actual linked native asset sections and VROM table bytes, locally."""
import argparse
import json
import struct
from pathlib import Path
from elfmini import Elf, SHF_ALLOC, SHF_EXEC, SHT_NOBITS, SHT_PROGBITS
from native_asset_pack import LOOSE_GROUP, LOOSE_SECTION_PREFIX, PIN

def verify(path, plan, reservations=False):
    e = Elf(path)
    if e.bits != 64 or e.e != '<' or e.data[16:20] != b'\x02\x00\xb7\x00':
        raise ValueError('expected linked AArch64 ET_EXEC')
    if plan.get('donor') != PIN:
        raise ValueError('asset plan donor mismatch')
    payload_type = SHT_NOBITS if reservations else SHT_PROGBITS
    layout = plan['layout']
    new, old = plan['native_vrom'], plan['original_vrom']
    if not layout or set(layout) != set(new) or set(layout) != set(old) or set(layout) != set(plan['deltas']):
        raise ValueError('incomplete asset plan inventory')
    symbols = {}
    for name, value, size, kind, bind, idx in e.symbols():
        if bind not in (1, 2) or not 0 < idx < len(e.sections):
            continue
        if name in symbols:
            raise ValueError('ambiguous linked symbol: '+name)
        symbols[name] = (value, size, kind, idx)
    def symbol(name):
        if name not in symbols:
            raise ValueError('missing linked symbol: '+name)
        return symbols[name]
    def data(name, expected):
        value, size, kind, idx = symbol(name)
        sec = e.sections[idx]
        if (kind != 1 or size != expected or sec.type != SHT_PROGBITS or
                not sec.flags & SHF_ALLOC or not sec.addr <= value <= sec.addr+sec.size-size):
            raise ValueError('invalid linked table: '+name)
        off = sec.off+value-sec.addr
        return e.data[off:off+size]
    sections = {}
    for s in e.sections:
        if s.name.startswith('.rgds_asset_'):
            name = s.name[len('.rgds_asset_'):]
            if name in sections:
                raise ValueError('duplicate linked asset section: '+name)
            sections[name] = s
    if set(sections) != set(layout):
        raise ValueError('linked asset section inventory differs from plan')
    loose=[s for s in e.sections if s.name==LOOSE_SECTION_PREFIX+LOOSE_GROUP]
    if plan.get('other'):
        if len(loose)!=1:
            raise ValueError('missing or duplicate non-VROM asset payload')
        sec=loose[0]
        if (sec.type!=payload_type or not sec.flags&SHF_ALLOC or sec.flags&SHF_EXEC or
                sec.addr%16 or not 0x20000000<=sec.addr<sec.addr+sec.size<=0x40000000):
            raise ValueError('invalid non-VROM asset payload bounds')
        for suffix,value in (('start',sec.addr),('end',sec.addr+sec.size)):
            actual,_,_,idx=symbol('__rgds_asset_'+LOOSE_GROUP+'_'+suffix)
            if actual!=value or idx!=sec.idx:
                raise ValueError('linked non-VROM payload boundary differs: '+suffix)
    elif loose:
        raise ValueError('unexpected non-VROM asset payload')
    for name, group in layout.items():
        sec = sections[name]
        if (sec.type != payload_type or not sec.flags & SHF_ALLOC or sec.flags & SHF_EXEC or
                sec.addr % 16 or not 0x20000000 <= sec.addr < sec.addr+sec.size <= 0x40000000 or
                sec.size != group['bytes']):
            raise ValueError('linked asset section bounds differ: '+name)
        for suffix, value in (('start',sec.addr),('end',sec.addr+sec.size)):
            actual, _, _, idx = symbol('__rgds_asset_'+name+'_'+suffix)
            if actual != value or idx != sec.idx:
                raise ValueError('linked group boundary differs: '+name+' '+suffix)
        for member, (offset, size) in group['symbols'].items():
            value, actual_size, kind, idx = symbol(member)
            if (idx != sec.idx or kind != 1 or value != sec.addr+offset or actual_size != size or
                    not 0 <= offset < offset+size <= sec.size):
                raise ValueError('linked asset symbol differs: '+member)
    ordered = sorted(layout,key=lambda name:new[name][0])
    count = struct.unpack('<I',data('gVromMapCount',4))[0]
    if count != len(ordered):
        raise ValueError('linked VROM count differs')
    maps = struct.iter_unpack('<QQQ',data('gVromMap',count*24))
    ranges = struct.iter_unpack('<QQI4x',data('gRgdsVromRanges',count*24))
    end = 0
    for name, row, bounds in zip(ordered,maps,ranges):
        a,b = new[name]
        if not end <= a < b <= 0x10000000 or b-a != sections[name].size:
            raise ValueError('invalid planned VROM bounds: '+name)
        end = b
        changed = int(not plan['deltas'][name].get('same_layout',False))
        if row != (a,b,sections[name].addr) or bounds != (a,b,changed):
            raise ValueError('linked VROM table differs: '+name)
    retired = sorted(tuple(old[name]) for name in ordered if old[name]!=new[name])
    n = struct.unpack('<I',data('gRgdsRetiredVromCount',4))[0]
    expected = [(*x,1) for x in retired] or [(0,0,0)]
    if n != len(retired) or list(struct.iter_unpack('<QQI4x',data('gRgdsRetiredVrom',len(expected)*24))) != expected:
        raise ValueError('linked retired VROM table differs')
    return len(layout),sum(len(x['symbols']) for x in layout.values())

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--elf',type=Path,required=True)
    p.add_argument('--plan',type=Path,required=True)
    p.add_argument('--reservations', action='store_true',
                   help='require zero-file-data VROM reservations instead of linked assets')
    a=p.parse_args()
    try:
        groups, members=verify(a.elf,json.loads(a.plan.read_text()),a.reservations)
    except (ValueError, OSError, KeyError, TypeError, struct.error) as exc:
        p.exit(1,'Native linked asset audit failed: '+str(exc)+'\n')
    print(f'Checked final AArch64 ELF: {groups} asset groups, {members} linked symbols, VROM tables match plan.')

if __name__=='__main__':
    main()
