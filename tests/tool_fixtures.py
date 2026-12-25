#!/usr/bin/env python3
from pathlib import Path
import hashlib
import runpy
import tempfile
import struct
import sys
import zipfile
import subprocess
ROOT=Path(__file__).resolve().parents[1]
sdk=runpy.run_path(str(ROOT/'tools/audit_sdk.py'))
rom=runpy.run_path(str(ROOT/'tools/check_rom.py'))
with tempfile.TemporaryDirectory() as td:
    root=Path(td);(root/'lib').mkdir();(root/'usr').mkdir();(root/'usr/lib').mkdir()
    for name,cls,machine,flags,expected in [('aarch64.so',2,183,0,'aarch64'),('armhf.so',1,40,0x5000400,'armhf'),('soft.so',1,40,0x5000200,'arm32-unknown-float-abi')]:
        h=bytearray(64);h[:6]=b'\x7fELF'+bytes([cls,1]);struct.pack_into('<H',h,18,machine);struct.pack_into('<I',h,36 if cls==1 else 48,flags);p=root/'usr/lib'/name;p.write_bytes(h);assert sdk['abi'](p)==expected
    (root/'lib'/'aarch64.so.1').symlink_to('/usr/lib/aarch64.so')
    assert sdk['resolve_inside'](root,root/'lib/aarch64.so.1')==root/'usr/lib/aarch64.so'
    (root/'lib'/'bad.so').symlink_to('../../../../etc/passwd')
    try:sdk['resolve_inside'](root,root/'lib/bad.so')
    except ValueError:pass
    else:raise AssertionError('rootfs escape accepted')
    assert 'aarch64.so.1' in sdk['inventory'](root)['aarch64']
    dump=root/'test.z64';h=bytearray(64);h[:4]=bytes.fromhex('80371240');h[0x3e]=ord('E');h[0x3f]=1;dump.write_bytes(h)
    try:rom['identify'](dump)
    except ValueError as e:assert 'revision 1.0' in str(e)
    else:raise AssertionError('1.1 header accepted')
    h[0x3f]=0;dump.write_bytes(h)
    try:rom['identify'](dump)
    except ValueError as e:assert 'checksum' in str(e)
    else:raise AssertionError('incorrect US 1.0 data accepted')
    sys.path.insert(0, str(ROOT/'tools'))
    from native_overlay_gate import verify_counts
    verify_counts(1006, 173, 173)
    for incomplete in ((1005, 173, 173), (1006, 172, 173), (1006, 173, 172)):
        try:
            verify_counts(*incomplete)
        except ValueError:
            pass
        else:
            raise AssertionError(f'incomplete distribution overlay inventory accepted: {incomplete}')
    print('PASS: distribution gate rejects omitted reservations, ELF overlay spans, and recipe spans')
    from prepare_rom import normalize, yaz0
    yaz0_header = b'Yaz0' + struct.pack('>I', 6) + bytes(8)
    assert yaz0(yaz0_header + b'\xe0abc\x10\x02', 6) == b'abcabc'
    assert yaz0(yaz0_header + b'\x80a\x30\x00', 6) == b'aaaaaa'
    for invalid in (b'', b'\xe0abc\x10', b'\x00\x10\x00', b'\x80a\xf0\x00'):
        try: yaz0(yaz0_header + invalid, 6)
        except ValueError: pass
        else: raise AssertionError('invalid Yaz0 segment accepted')
    try: normalize(bytes(h))
    except ValueError: pass
    else: raise AssertionError('unverified first-run ROM accepted')
    print('PASS: local ROM normalization checks Yaz0 size, bounds and overlapped copies')
    from native_rom_recipe import ROM_FILES, ROOM_SHAPE, SCENE_COMMAND, VERTEX, reconstruct, vrom_operations
    from native_rom_recipe import PLAYER_ANIMATION, SKELETON, STANDARD_LIMB
    from native_rom_recipe import F3DEX_DISPLAY_LIST, SKIN_LIMB, SKIN_TRANSFORMS, indirect_model_descriptors, transform
    from native_rom_audio import AUDIO_POINTER, recipe_operations
    source = b'\x01\x02\x03\x04abcd'
    target = b'abcd\x00\x00\x00\x00\x02\x01\x04\x03'
    recipe = vrom_operations(source, 0, source, {'a': (0, 4), 'b': (4, 4)},
                             target, {'a': (8, 4), 'b': (0, 4)})
    assert recipe == ([[0, 4, 4, 1], [8, 0, 4, 2]], [], [], [])
    recipe, _, _, _ = recipe
    digest = hashlib.sha256(target).hexdigest()
    assert reconstruct(source, len(target), recipe, digest) == target
    for invalid in (recipe[::-1], [[0, 7, 2, 1]], [[0, 0, 3, 2]], recipe[:1]):
        try:
            reconstruct(source, len(target), invalid, digest)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid or incomplete ROM preparation accepted')
    assert vrom_operations(source, 0, source, {'a': (0, 4), 'b': (4, 4)},
                           target.replace(b'abcd', b'nope'), {'a': (8, 4), 'b': (0, 4)}) is None
    old_addr, native_addr = 0x01000000, 0x21000000
    source = struct.pack('>II', 0xfd700000, old_addr + 8) + b'textures'
    target = struct.pack('<II', 0xfd700000, native_addr + 8) + b'textures'
    symbols = {'display': (0, 8), 'texture': (8, 8)}
    assert vrom_operations(source, 0, source, symbols, target, symbols, old_addr, native_addr) is None
    ops, gfx, _, _ = vrom_operations(source, 0, source, symbols, target, symbols, old_addr, native_addr,
                               {native_addr + 4: native_addr + 8})
    assert gfx == [[4, 8]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(), native_addr, gfx) == target
    source = struct.pack('>II', 0xfd700000, old_addr + 12) + b'textures'
    target = struct.pack('<II', 0xfd700000, native_addr + 12) + b'textures'
    ops, gfx, _, _ = vrom_operations(source, 0, source, symbols, target, symbols, old_addr, native_addr,
                               {native_addr + 4: native_addr + 12})
    assert gfx == [[4, 12]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(), native_addr, gfx) == target
    external_addr = 0x22000000
    source = struct.pack('>II', 0xfd700000, old_addr + 32)
    target = struct.pack('<II', 0xfd700000, external_addr + 16)
    ops, gfx, _, _ = vrom_operations(
        source, 0, source, {'display': (0, 8)}, target, {'display': (0, 8)}, old_addr, native_addr,
        {native_addr + 4: external_addr + 16},
        resolve_external_gfx=lambda old, new: (16, external_addr)
        if (old, new) == (old_addr + 32, external_addr + 16) else None)
    assert gfx == [[4, 16, external_addr]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(), native_addr, gfx) == target
    source = struct.pack('>H2xI', 51, old_addr + 32)
    target = struct.pack('<H6xQ', 51, external_addr + 16)
    ops, gfx, pointers, _ = vrom_operations(
        source, 0, source, {'anim': (0, 8)}, target, {'anim': (0, 16)}, old_addr, native_addr,
        models={'anim': (0, PLAYER_ANIMATION)},
        resolve_external_data=lambda old, new: (16, external_addr)
        if (old, new) == (old_addr + 32, external_addr + 16) else None)
    assert not gfx and pointers == [[8, 16, external_addr]]
    assert reconstruct(source, 16, ops, hashlib.sha256(target).hexdigest(), native_addr, gfx, pointers) == target
    retail = struct.pack('>II', 0xda380003, 0x800FEDB0)
    mips = struct.pack('>II', 0xda380003, 0x800FEE50)
    target = struct.pack('<II', 0xda380003, external_addr)
    def resolve_matrix(rom_word, native_word, mips_word=None):
        if (rom_word, native_word) == (0x800FEDB0, external_addr) and mips_word in (None, 0x800FEE50):
            return 0, external_addr
    symbols = {'display': (0, 8)}
    fixups = {native_addr + 4: external_addr}
    for bad_mips in (mips[:-1] + b'\x51', b'\xdb' + mips[1:]):
        assert vrom_operations(retail, 0, bad_mips, symbols, target, symbols,
                               old_addr, native_addr, fixups, resolve_external_gfx=resolve_matrix) is None
    ops, gfx, _, _ = vrom_operations(retail, 0, mips, symbols, target, symbols,
                                     old_addr, native_addr, fixups, resolve_external_gfx=resolve_matrix)
    assert reconstruct(retail, 8, ops, hashlib.sha256(target).hexdigest(), native_addr, gfx) == target
    source = bytes(range(16))
    target = bytes((1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 12, 13, 14, 15))
    symbols = {'vertex': (0, 16)}
    assert vrom_operations(source, 0, source, symbols, target, symbols) is None
    ops, gfx, _, _ = vrom_operations(source, 0, source, symbols, target, symbols, vertices=symbols)
    assert ops == [[0, 0, 16, VERTEX]] and not gfx
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest()) == target
    source = struct.pack('>BBBBI', 1, 1, 0, 0, old_addr + 16) + b'\x14' + bytes(7) + b'actors!!'
    target = struct.pack('<BB6xQ', 1, 1, native_addr + 32) + b'\x14' + bytes(15) + b'actors!!'
    old_symbols = {'demo_scene': (0, 16), 'actors': (16, 8)}
    new_symbols = {'demo_scene': (0, 32), 'actors': (32, 8)}
    ops, gfx, scene, _ = vrom_operations(source, 0, source, old_symbols, target, new_symbols,
                                     old_addr, native_addr, group='demo_scene')
    assert ops[0] == [0, 0, 16, SCENE_COMMAND] and not gfx and scene == [[8, 32]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(), native_addr,
                       gfx, scene) == target
    from native_rom_audio import reconstruct_record
    source = struct.pack('>IIII', 0xA5000123, 0x5678, 0x40, 0x80)
    target = struct.pack('<I4xQQQ', 0x1239A, 0x5678, native_addr + 0x100, native_addr + 0x120)
    record = {'label': 'SAMPLE_0_1_HEADER', 'rom_span': [0, len(source)], 'size': len(target),
              'range': [native_addr, native_addr + 0x200], 'pointers': [[16, 0x100], [24, 0x120]],
              'sha256': hashlib.sha256(target).hexdigest()}
    from native_rom_recipe import transform
    assert reconstruct_record(source, record, transform) == target
    source = struct.pack('>II', 0x1000, 0x1080)
    target = struct.pack('<QQ', 0x2000, 0x2090)
    ops, gfx, scene, vrom = vrom_operations(
        source, 0, source, {'demo_RoomList': (0, 8)}, target, {'demo_RoomList': (0, 16)},
        group='demo_scene', vrom_plan={(0x1000, 0x1080): (0x2000, 0x2090)})
    assert ops == [[0, 0, 8, ROM_FILES]] and not gfx and not scene
    assert vrom == [[0, 0x2000, 0x2090]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(),
                       vrom_relocations=vrom) == target
    source = struct.pack('>BB2xII', 0, 1, old_addr + 12, old_addr + 20) + bytes(8) + b'xyz!'
    target = struct.pack('<BB6xQQ', 0, 1, native_addr + 24, native_addr + 40) + bytes(16) + b'xyz!'
    old_symbols = {'demo_room_0_RoomShapeNormal': (0, 12),
                   'demo_room_0_DListsEntries': (12, 8), 'tail': (20, 4)}
    new_symbols = {'demo_room_0_RoomShapeNormal': (0, 24),
                   'demo_room_0_DListsEntries': (24, 16), 'tail': (40, 4)}
    ops, gfx, scene, _ = vrom_operations(source, 0, source, old_symbols, target, new_symbols,
                                     old_addr, native_addr, group='demo_room_0')
    assert ops[0] == [0, 0, 12, ROOM_SHAPE] and not gfx and scene == [[8, 24], [16, 40]]
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(), native_addr,
                       gfx, scene) == target
    source = (struct.pack('>hhhBBI', 100, -50, 25, 255, 255, 0) +
              struct.pack('>IIB3x', old_addr, old_addr + 12, 1))
    target = (struct.pack('<hhhBBQ', 100, -50, 25, 255, 255, 0) +
              struct.pack('<QQB7x', native_addr, native_addr + 16, 1))
    old_symbols = {'limb': (0, 12), 'table': (12, 4), 'skeleton': (16, 8)}
    new_symbols = {'limb': (0, 16), 'table': (16, 8), 'skeleton': (24, 16)}
    models = {'skeleton': (16, SKELETON, STANDARD_LIMB)}
    assert vrom_operations(source, 0, source, old_symbols, target, new_symbols,
                           old_addr, native_addr, models={}) is None
    ops, gfx, scene, vrom = vrom_operations(source, 0, source, old_symbols, target, new_symbols,
                                           old_addr, native_addr, models=models)
    assert reconstruct(source, len(target), ops, hashlib.sha256(target).hexdigest(),
                       native_addr, gfx, scene, vrom) == target
    skin = (struct.pack('>hhhBBII', 0, 0, 0, 255, 255, 4, old_addr + 16) +
            struct.pack('>HHII', 1, 1, old_addr + 28, 0) +
            struct.pack('>HHH2xII', 0, 1, 0, 0, old_addr + 44) +
            struct.pack('>BxhhhBx', 2, 300, -100, 150, 75))
    originals = {'limb': (0, 16), 'animated': (16, 12), 'mods': (28, 16), 'transform': (44, 10)}
    addresses = {old_addr + offset: name for name, (offset, _) in originals.items()}
    models = {'limb': (0, SKIN_LIMB)}
    assert indirect_model_descriptors(skin, originals, addresses, models)['transform'] == (44, SKIN_TRANSFORMS)
    wrong_count = skin[:30] + b'\0\2' + skin[32:]
    assert 'transform' not in indirect_model_descriptors(wrong_count, originals, addresses, models)
    f3dex = struct.pack('>IIIIII', 0x0402103f, old_addr, 0xb6000000, 0x200, 0xb8000000, 0)
    f3dex2 = struct.pack('<IIIIII', 0x0100400a, old_addr, 0xd9dfffff, 0, 0xdf000000, 0)
    assert transform(f3dex, F3DEX_DISPLAY_LIST) == f3dex2
    try:
        transform(b'\x99' + f3dex[1:], F3DEX_DISPLAY_LIST)
    except ValueError:
        pass
    else:
        raise AssertionError('unknown F3DEX opcode accepted')
    records = [
        {'label': 'SAMPLE_0_BOOK', 'destination_offset': 0, 'rom_span': [0, 12], 'size': 8, 'pointers': []},
        {'label': 'SAMPLE_0_BOOK_HEADER', 'destination_offset': 0, 'rom_span': [0, 8], 'size': 8, 'pointers': []},
        {'label': 'INSTRUMENT_PTR', 'destination_offset': 8, 'rom_span': [12, 16], 'size': 8,
         'pointers': [[0, 0]]},
    ]
    ops, pointers = recipe_operations(records)
    assert ops == [[0, 0, 8, 4], [8, 12, 4, AUDIO_POINTER]] and pointers == [[8, 0]]
    source = struct.pack('>IIII', 2, 4, 0, 0x10)
    target = struct.pack('<IIQ', 2, 4, native_addr)
    assert reconstruct(source, 16, ops, hashlib.sha256(target).hexdigest(),
                       native_addr, scene_relocations=pointers) == target
    print('PASS: room for ROM-provenance ranges only; invalid or unmatched data fail closed')
    from native_build_stamp import render, write_if_changed
    native=root/'native-source';native.mkdir()
    base=native/'native-base.diff';base.write_text('base\n')
    (native/'Makefile.native').write_text('all:\\n')
    (native/'port').mkdir();unit=native/'port/unit.c';unit.write_text('int x;')
    donor=root/'donor-source';donor.mkdir()
    subprocess.run(['git','init','-q',str(donor)],check=True)
    (donor/'unit.c').write_text('int y;')
    subprocess.run(['git','-C',str(donor),'add','unit.c'],check=True)
    subprocess.run(['git','-C',str(donor),'-c','user.name=Fixture','-c','user.email=fixture@example.invalid','commit','-qm','fixture'],check=True)
    plan=root/'plan.json';plan.write_text('{}')
    import native_workspace as workspace
    from unittest.mock import patch
    head=workspace.git(donor,'rev-parse','HEAD',capture=True)
    pristine=workspace.git(donor,'write-tree',capture=True)
    (native/'donor.lock').write_text('commit='+head+'\n')
    with patch.object(workspace,'ROOT',native), patch.object(workspace,'BASE_TREE',pristine):
        try: workspace.materialize(donor)
        except ValueError as exc: assert 'unexpected delta' in str(exc)
        else: raise AssertionError('stale delta accepted')
        base.unlink()
        assert workspace.materialize(donor)==pristine
        assert workspace.manifest(donor,pristine)['base_sha256'] is None
        with patch('native_build_stamp.BASE_TREE',pristine):
            clean_stamp=render(native,donor,plan)
        try: render(native,donor,plan)
        except ValueError as exc: assert 'requires its delta' in str(exc)
        else: raise AssertionError('missing required delta accepted')
        base.write_text('base\n')
    first=render(native,donor,plan)
    assert first != clean_stamp
    (native/'patches').mkdir()
    (native/'patches/0001-history.patch').write_text('unused\n')
    assert first==render(native,donor,plan)
    base.write_text('changed\n');assert first!=render(native,donor,plan)
    base.write_text('base\n')
    assert first==render(native,donor,plan) and str(root) not in first
    dest=root/'stamp.c';write_if_changed(dest,first)
    before=dest.stat().st_mtime_ns;write_if_changed(dest,first)
    assert dest.stat().st_mtime_ns==before
    unit.write_text('int z;');second=render(native,donor,plan)
    assert second!=first
    (donor/'unit.c').write_text('int changed;');third=render(native,donor,plan)
    assert third!=second
    plan.write_text('{"changed":true}');assert render(native,donor,plan)!=third
    print('PASS: build identity tracks native sources, donor diff and asset plan without rewriting an unchanged stamp')
    from build_native import read_retail
    from mips_toolchain import check_prefix, resolve_prefix
    for candidate in ('', 'prefix with spaces-', str(root/'absent-mips-')):
        try: check_prefix(candidate)
        except ValueError: pass
        else: raise AssertionError('invalid or missing MIPS prefix accepted')
    try: resolve_prefix(str(root/'absent-mips-'))
    except ValueError: pass
    else: raise AssertionError('explicit missing toolchain accepted')
    try: read_retail(dump)
    except ValueError as e: assert '32 MiB' in str(e)
    else: raise AssertionError('short retail ROM accepted')
    archive=root/'private.zip'
    with zipfile.ZipFile(archive,'w') as z:
        z.writestr('../fake.z64',bytes(h))
    try: read_retail(archive)
    except ValueError as e: assert 'exactly one' in str(e)
    else: raise AssertionError('invalid archive accepted')
    # A syntactically valid USA 1.0 header and exact size are not sufficient.
    with dump.open('r+b') as f: f.truncate(32*1024*1024)
    try: read_retail(dump)
    except ValueError as e: assert 'pinned USA 1.0' in str(e)
    else: raise AssertionError('incorrect retail digest accepted')
print('PASS: local-build ROM and ZIP rejection')
print('PASS: ELF ABI inventory, rooted symlinks, ROM 1.1 and invalid 1.0 rejection')
print('PASS: invalid and missing MIPS toolchain prefix rejection')
