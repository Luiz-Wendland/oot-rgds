#!/usr/bin/env python3
"""Export only checked bank-relative absolute sample offsets from the MIPS ELF.

The samplebank compiler emits <bank>_<sample>_Abs (a label) and
<bank>_<sample>_Off (.set symbol, . - $start). The latter is not a
native address. AArch64 soundfont data objects need exactly that scalar.
The runtime font64 decoder still uses original ROM bytes.
"""
import argparse
from pathlib import Path
import re

from elfmini import Elf, SHN_ABS, SHT_PROGBITS
from native_audio_constants import harvest, retail_inventory

def offsets(ref, retail):
    tables = harvest(ref, retail)
    section = next(s for s in ref.sections if s.name == '..Audiotable' and s.type == SHT_PROGBITS)
    banks = sorted((n[:-6] for n in tables if n.startswith('SampleBank_') and n.endswith('_Start')),
                   key=len, reverse=True)
    symbols = {}
    for n, v, z, k, b, idx in ref.symbols():
        if idx == 0 or b not in (1, 2) or not n.startswith('SampleBank_'):
            continue
        if n.endswith(('_Off', '_Abs')):
            if n in symbols:
                raise ValueError('duplicate sample symbol: '+n)
            symbols[n] = (v, idx)
    out = {}
    for name, (value, idx) in sorted(symbols.items()):
        if not name.endswith('_Off'):
            continue
        if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*', name):
            raise ValueError('unsafe linker symbol: '+name)
        bank = next((b for b in banks if name.startswith(b+'_')), None)
        if bank is None:
            raise ValueError('sample has no verified bank: '+name)
        start, size = tables[bank+'_Start'], tables[bank+'_Size']
        if idx != SHN_ABS or not 0 <= value < size:
            raise ValueError('invalid absolute bank-relative sample offset: '+name)
        absolute = symbols.get(name[:-4]+'_Abs')
        if absolute is None or absolute[1] != section.idx or absolute[0] != start+value:
            raise ValueError('sample label/offset disagreement: '+name)
        out[name] = value
    if not out:
        raise ValueError('no sample offset symbols in reference ELF')
    for name in symbols:
        if name.endswith('_Abs') and name[:-4]+'_Off' not in out:
            raise ValueError('sample label missing offset: '+name)
    return out

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference', type=Path, required=True)
    p.add_argument('--retail-symbols', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    values = offsets(Elf(a.reference), retail_inventory(a.retail_symbols))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    tmp = a.out.with_suffix('.tmp')
    tmp.write_text('/* Private absolute sample offsets from checked MIPS ELF. */\n' +
                   ''.join(f'{name} = 0x{value:08x};\n' for name,value in values.items()))
    tmp.replace(a.out)
    print(f'Validated {len(values)} bank-relative sample offsets')

if __name__ == '__main__':
    main()
