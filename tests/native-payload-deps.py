#!/usr/bin/env python3
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from native_payload_deps import collect

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / 'worktree'
    (root / 'extracted/USA 1.0').mkdir(parents=True)
    (root / 'assets').mkdir()
    (root / 'build').mkdir()
    (root / 'extracted/USA 1.0/map.inc.c').write_text('7\n')
    external = Path(tmp) / 'external.h'
    external.write_text('#define PALETTE 2\n')
    (root / 'assets/alias.inc.c').symlink_to(external)
    (root / 'play.c').write_text(
        '#include "assets/alias.inc.c"\n'
        'int map[] = {\n#include "extracted/USA 1.0/map.inc.c"\n};\n')
    subprocess.run([os.environ.get('CC', 'cc'), '-MMD', '-MP', '-c', 'play.c',
                    '-o', 'build/play.o'], cwd=root, check=True)
    r = collect(root, ['build/play.o', 'build/missing.o'])
    assert r['missing_object_or_depfile'] == ['build/missing.o']
    assert r['certifies_clean_elf'] is False
    deps = r['objects_to_review'][0]
    assert deps['external_input_count'] == 1
    assert str(external) not in str(r)
    assert {x['kind'] for x in deps['suspect_inputs']} == {'inline-initializer', 'extracted-input'}
    (root / 'build/play.d').write_text('build/unrelated.o: play.c\n')
    try:
        collect(root, ['build/play.o'])
    except ValueError as exc:
        assert 'target mismatch' in str(exc)
    else:
        raise AssertionError('stale dependency rule accepted')
print('PASS: compiler dependency discovery, escaped paths, symlink origin, missing and stale rules')
