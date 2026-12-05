#!/usr/bin/env python3
"""Emit only message offsets/sizes from the verified, private asset plan."""
import argparse
import json
import re
from pathlib import Path

def render(plan):
    out = ['/* Exact native message bounds, not ROM bytes. */']
    for lang in ('jpn', 'nes', 'staff'):
        name = lang + '_message_data_static'
        group = plan['layout'][name]
        size = group['bytes']
        if not isinstance(size, int) or not 0 < size <= 0x1000000:
            raise ValueError('bad group size: '+name)
        rows = []
        for sym, pair in group['symbols'].items():
            if not re.fullmatch(r'_message_0x[0-9a-fA-F]{4}_'+lang, sym):
                continue
            off, length = pair
            if not isinstance(off,int) or not isinstance(length,int) or not 0 <= off < size or not 0 < length <= size-off:
                raise ValueError('bad message span: '+sym)
            if lang == 'jpn' and length % 2:
                raise ValueError('odd wide message length: '+sym)
            rows.append((off,length,sym))
        rows.sort()
        if not rows or any(a[0]+a[1] > b[0] for a,b in zip(rows,rows[1:])):
            raise ValueError('empty or overlapping message spans: '+name)
        if lang == 'jpn' and not any(row[2].lower() == '_message_0xfffc_jpn' for row in rows):
            raise ValueError('ordered font message missing')
        out += [f'extern const unsigned char __rgds_asset_{name}_start[], __rgds_asset_{name}_end[];',
                f'static const struct Span {lang}_spans[] = {{']
        out += [f'    {{{off}u,{length}u}},' for off,length,_ in rows]
        out += ['};', f'#define {lang.upper()}_GROUP_BYTES {size}u']
    return '\n'.join(out)+'\n'

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--plan', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    content = render(json.loads(a.plan.read_text()))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    tmp = a.out.with_suffix('.tmp')
    tmp.write_text(content)
    tmp.replace(a.out)
    print('Validated native message spans in three retail banks')

if __name__ == '__main__':
    main()
