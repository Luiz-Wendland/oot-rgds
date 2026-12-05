#!/usr/bin/env python3
"""Harvest checked segment-relative audio offsets and lengths, never pointers.

The native DMA path reads raw retail ROM audio ranges (not the grouped
native asset map). Require the generated MIPS layout to agree with the pinned
donor's retail audio symbol inventory; reject a mismatched reference instead
of silently using offsets for different audio bytes.
"""
import argparse
from pathlib import Path
import re
from elfmini import Elf, SHN_ABS, SHT_PROGBITS

GROUPS = {'SampleBank': 'Audiotable', 'Sequence': 'Audioseq',
          'Soundfont': 'Audiobank'}
NAME = re.compile(r'(SampleBank|Sequence|Soundfont)_[A-Za-z0-9_]+_(Start|Size)')
U32_MAX = (1 << 32) - 1

def retail_inventory_text(text):
    values = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        m = re.fullmatch(r'\s*(\w+)\s*=\s*(0x[0-9a-fA-F]+);\s*', line)
        if not m or not NAME.fullmatch(m[1]) or m[1] in values:
            raise ValueError('unexpected retail audio symbol: ' + line)
        values[m[1]] = int(m[2], 16)
    if not values:
        raise ValueError('empty retail audio symbol inventory')
    return values


def retail_inventory(path):
    return retail_inventory_text(path.read_text())


def harvest(ref, retail):
    if ref.bits != 32 or ref.e != '>' or ref.data[16:20] != b'\x00\x02\x00\x08':
        raise ValueError('expected linked big-endian ELF32 MIPS reference')
    sections = {}
    for kind, seg in GROUPS.items():
        matches = [s for s in ref.sections if s.name == '..'+seg and s.type == SHT_PROGBITS]
        if len(matches) != 1 or matches[0].addr != 0 or not matches[0].size:
            raise ValueError('missing/nonzero-based reference audio segment: '+seg)
        sections[kind] = matches[0]
    found = {}
    for name, val, _, _, bind, idx in ref.symbols():
        m = NAME.fullmatch(name)
        if not m or idx == 0 or bind not in (1, 2):
            continue
        if name in found:
            raise ValueError('duplicate reference audio symbol: '+name)
        sec = sections[m[1]]
        if m[2] == 'Size':
            if idx != SHN_ABS or not 0 < val <= U32_MAX:
                raise ValueError('invalid absolute audio size: '+name)
        else:
            # The spec links all three audio segments at VMA zero; section
            # symbols are offsets, not process addresses or file offsets.
            if idx not in (SHN_ABS, sec.idx) or not 0 <= val < sec.size:
                raise ValueError('invalid segment-relative audio offset: '+name)
        found[name] = val
    if found.keys() != retail.keys():
        raise ValueError('reference/retail audio symbol inventory differs: ' +
                         ', '.join(sorted(found.keys() ^ retail.keys())[:12]))
    for name, val in sorted(found.items()):
        if retail[name] != val:
            raise ValueError(f'{name}: reference {val:#x} != pinned retail {retail[name]:#x}')
        if name.endswith('_Start'):
            size_name = name[:-6]+'_Size'
            if size_name not in found or val + found[size_name] > sections[NAME.fullmatch(name)[1]].size:
                raise ValueError('audio range outside reference segment: '+name)
        elif name[:-5]+'_Start' not in found:
            raise ValueError('unpaired audio size: '+name)
    for kind in GROUPS:
        if not any(n.startswith(kind+'_') for n in found):
            raise ValueError('missing audio group: '+kind)
    return found

def header(values):
    return ('/* Private build output: checked MIPS reference audio constants. */\n'
            '#ifndef RGDS_AUDIO_CONSTANTS_H\n#define RGDS_AUDIO_CONSTANTS_H\n'
            '#define RGDS_AUDIO_START(name) RGDS_AUDIO_##name##_Start\n'
            '#define RGDS_AUDIO_SIZE(name) RGDS_AUDIO_##name##_Size\n' +
            ''.join(f'#define RGDS_AUDIO_{n} 0x{v:08x}u\n' for n,v in sorted(values.items())) +
            '#endif\n')

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference', type=Path, required=True)
    p.add_argument('--retail-symbols', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    values = harvest(Elf(a.reference), retail_inventory(a.retail_symbols))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    tmp = a.out.with_suffix('.tmp')
    tmp.write_text(header(values))
    tmp.replace(a.out)
    print(f'Validated {len(values)//2} segment-relative audio offset/size pairs')
if __name__ == '__main__':
    main()
