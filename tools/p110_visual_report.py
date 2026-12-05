#!/usr/bin/env python3
"""Summarize P1.10 material-state diagnostics; never certify physical fidelity."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path

FIELDS = 'tick slot skip other_h other_l geom combine prim_alpha env_alpha blend_alpha tile fmt siz uls ult lrs lrt'.split()
HEX = {'other_h': 8, 'other_l': 8, 'geom': 8, 'combine': 14}
# Pinned donor gbi.h: both cloud blender selectors, Z_CMP, IM_RD,
# CVG_DST_SAVE, FORCE_BL, ZMODE_XLU; alpha compare bits excluded.
CLOUD = 0x00504B50


def pairs(line):
    out = {}
    for token in line.split():
        key, sep, value = token.partition('=')
        if not sep or not value or key in out:
            raise ValueError('malformed or duplicate field: ' + token)
        out[key] = value
    return out


def summarize(lines, expected_native):
    if not re.fullmatch(r'[0-9a-f]{40}', expected_native):
        raise ValueError('expected native commit must be a full SHA')
    identities, rows, enabled = set(), [], False
    for line in lines:
        line = line.strip()
        if line.startswith('[native-build] '):
            ident = pairs(line[len('[native-build] '):])
            identities.add(ident.get('native'))
        elif line == '[p110-trace] enabled=1 cap=256':
            enabled = True
        elif line.startswith('[p110-mote] '):
            raw = pairs(line[len('[p110-mote] '):])
            if set(raw) != set(FIELDS):
                raise ValueError('unexpected material trace fields')
            row = {}
            for k in FIELDS:
                pattern = '[0-9a-f]{%d}' % HEX[k] if k in HEX else '[0-9]+'
                if not re.fullmatch(pattern, raw[k]):
                    raise ValueError('invalid trace value: ' + k)
                row[k] = int(raw[k], 16 if k in HEX else 10)
            if not (row['tick'] > 0 and 0 <= row['slot'] < 64 and row['skip'] in (0, 1)
                    and all(row[k] <= 255 for k in ('prim_alpha', 'env_alpha', 'blend_alpha'))
                    and row['tile'] < 8 and row['fmt'] <= 7 and row['siz'] <= 3
                    and all(row[k] <= 4095 for k in ('uls', 'ult', 'lrs', 'lrt'))):
                raise ValueError('trace value outside GBI bounds')
            rows.append(row)
    if identities != {expected_native}:
        raise ValueError('missing, mixed or incorrect native build identity')
    if not enabled or not rows or len(rows) > 256:
        raise ValueError('missing trace enable marker, empty or oversized trace; use one fresh launch log')
    if any(b['tick'] < a['tick'] for a, b in zip(rows, rows[1:])):
        raise ValueError('non-monotonic trace; use one fresh launch log')
    states = Counter((r['other_h'], r['other_l'], r['geom'], r['combine'], r['fmt'], r['siz']) for r in rows)
    signatures = []
    for (hi, lo, gm, cc, fmt, siz), count in sorted(states.items()):
        signatures.append(dict(other_h=f'{hi:08x}', other_l=f'{lo:08x}', geom=f'{gm:08x}', combine=f'{cc:014x}',
                               fmt=fmt, siz=siz, samples=count, z_compare=bool(lo & 0x10),
                               z_write=bool(lo & 0x20), z_mode=(lo >> 10) & 3, alpha_compare=lo & 3,
                               alpha_dither=(hi >> 4) & 3, rgb_dither=(hi >> 6) & 3,
                               cloud_mode_match=(lo & ~3) == CLOUD,
                               clip_mode_preconditions=((lo & ~3) == CLOUD and (hi & 0x380000) == 0x80000
                                                        and (gm & 0x10601) == 1)))
    return dict(native=expected_native, trace_rows=len(rows), ticks=sorted({r['tick'] for r in rows}),
                slots=sorted({r['slot'] for r in rows}), skipped=sum(r['skip'] for r in rows),
                blend_refs=sorted({r['blend_alpha'] for r in rows}), states=signatures,
                physical_acceptance='NOT_EVALUATED', note='Mode match is not geometric eligibility, image or performance evidence.')


def self_test():
    sha = 'a' * 40
    trace = '[p110-mote] tick=1 slot=32 skip=0 other_h=00082010 other_l=00504b51 geom=00200005 combine=00000000000000 prim_alpha=80 env_alpha=80 blend_alpha=8 tile=0 fmt=4 siz=0 uls=0 ult=0 lrs=252 lrt=120'
    valid = ['[native-build] native=' + sha, '[p110-trace] enabled=1 cap=256', trace]
    report = summarize(valid, sha)
    assert report['states'][0]['cloud_mode_match'] and report['states'][0]['clip_mode_preconditions']
    assert report['states'][0]['z_compare'] and not report['states'][0]['z_write']
    assert report['physical_acceptance'] == 'NOT_EVALUATED'
    for lines in (valid[:2], valid[1:], valid + [trace.replace('slot=32', 'slot=64')],
                  valid + ['[native-build] native=' + 'b'*40], valid + [trace + ' slot=33'],
                  valid + [trace]*256, [valid[0], valid[2]],
                  valid + [trace.replace('combine=00000000000000', 'combine=bad')]):
        try:
            summarize(lines, sha)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid evidence accepted')
    print('PASS: material state report, exact identity and eight negative cases; no physical pass inferred')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--self-test', action='store_true')
    p.add_argument('--native')
    p.add_argument('log', nargs='?', type=Path)
    a = p.parse_args()
    if a.self_test:
        self_test()
        return
    if not a.native or not a.log:
        p.error('--native and a fresh single-launch log are required')
    try:
        with a.log.open(encoding='utf-8', errors='replace') as f:
            print(json.dumps(summarize(f, a.native), indent=2))
    except (ValueError, OSError) as e:
        p.exit(2, 'P1.10 trace rejected: ' + str(e) + '\n')


if __name__ == '__main__':
    main()
