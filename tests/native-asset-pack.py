#!/usr/bin/env python3
import os
import pathlib
import sys
import tempfile
import subprocess
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from native_asset_pack import LOOSE_GROUP, LOOSE_SECTION_PREFIX, PIN, group_link, vrom_ranges, read_map, parse_spec, reference_delta
from native_link_audit import verify
import copy
from elfmini import Elf
CC=os.environ.get('AARCH64_CC','aarch64-linux-gnu-gcc')

with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td);(p/'groups').mkdir()
    # Real AArch64 objects, order intentionally opposite to filename order.
    # The native pointer-bearing record expands from 8 to 16 bytes.
    (p/'z.c').write_text('unsigned int first[4]={1,2,3,4};\n')
    (p/'a.c').write_text('extern unsigned int first[]; struct S { unsigned int tag; void *p; }; struct S expanded={7,first};\n')
    (p/'sound.c').write_text('unsigned int sound_fixture[4] __attribute__((aligned(8)))={10,20,30,40};\n')
    for n in ('z','a','sound'):
        subprocess.run([CC,'-O2','-fno-pie','-fno-zero-initialized-in-bss','-c',str(p/(n+'.c')),'-o',str(p/(n+'.o'))],check=True)
    layout,obj=group_link(CC,'fixture',p,['z.o','a.o'],p/'groups')
    assert next(s for s in Elf(p/'sound.o').sections if s.name=='.data').alignment==8
    try:group_link(CC,'align_failure',p,['sound.o'],p/'groups',objcopy='/bin/true')
    except ValueError as exc:assert 'still lacks 16-byte alignment' in str(exc)
    else:raise AssertionError('no-op objcopy accepted for an underaligned group')
    _,loose=group_link(CC,LOOSE_GROUP,p,['sound.o'],p/'groups',LOOSE_SECTION_PREFIX)
    assert layout['bytes']==32 and layout['symbols']['first']==[0,16] and layout['symbols']['expanded']==[16,16],layout
    assert any(s.name.startswith('.rela.rgds_asset_fixture') for s in Elf(obj).sections)
    assert next(s for s in Elf(obj).sections if s.name=='.rgds_asset_fixture').alignment>=16
    assert next(s for s in Elf(loose).sections if s.name==LOOSE_SECTION_PREFIX+LOOSE_GROUP).alignment>=16
    constants={'_fixtureSegmentRomStart':0x100,'_fixtureSegmentRomEnd':0x118,'_otherSegmentRomEnd':0x200}
    old,new=vrom_ranges({'fixture':['z.o','a.o']},{'fixture':layout},constants)
    assert old['fixture']==[0x100,0x118] and new['fixture']==[0x200,0x220]
    assert read_map('VromMapEntry gVromMap[] = {\n{ _fooSegmentRomStart, _fooSegmentRomEnd, (char*)base - 0x8 }, /* comment */\n};\nunsigned int gVromMapCount = 1;')==['foo']
    assert parse_spec('beginseg\n name "foo"\n include "$(BUILD_DIR)/assets/z.o"\n include "$(BUILD_DIR)/assets/a.o"\nendseg')['foo']==['assets/z.o','assets/a.o']
    # Link an actual AArch64 ELF with the same table ABI as the generator.
    (p/'map.c').write_text("""
#include <stdint.h>
extern unsigned char __rgds_asset_fixture_start[];
struct Map {void *start,*end,*native;};
struct Range {uintptr_t start,end;unsigned changed;};
struct Map gVromMap[]={{(void*)0x200,(void*)0x220,__rgds_asset_fixture_start}};
unsigned gVromMapCount=1;
const struct Range gRgdsVromRanges[]={{0x200,0x220,1}};
const struct Range gRgdsRetiredVrom[]={{0x100,0x118,1}};
const unsigned gRgdsRetiredVromCount=1;
struct Expanded { unsigned int tag; void *ptr; };
extern volatile struct Expanded expanded;
extern volatile unsigned int first[];
__attribute__((noreturn)) void fixture_entry(void){
    register long status __asm__("x0") =
        (expanded.tag!=7 || expanded.ptr!=(void *)first || first[3]!=4);
    register long nr __asm__("x8") = 93; /* Linux AArch64 exit */
    __asm__ volatile("svc 0" : : "r"(status), "r"(nr) : "memory");
    __builtin_unreachable();
}
""")
    final=p/'final.elf'
    subprocess.run([CC,'-fno-pie','-no-pie','-nostdlib',
        '-Wl,-Ttext-segment=0x20000000,-e,fixture_entry',str(p/'map.c'),str(obj),'-o',str(final)],check=True)
    plan={'donor':PIN,'layout':{'fixture':layout},'native_vrom':new,
          'original_vrom':old,'deltas':{'fixture':{'same_layout':False}}}
    assert verify(final,plan)==(1,2)
    with_loose=p/'with-loose.elf'
    subprocess.run([CC,'-fno-pie','-no-pie','-nostdlib',
        '-Wl,-Ttext-segment=0x20000000,-e,fixture_entry',str(p/'map.c'),str(obj),str(loose),'-o',str(with_loose)],check=True)
    loose_plan={**plan,'other':['sound.o']}
    assert verify(with_loose,loose_plan)==(1,2)
    if qemu:=os.environ.get('QEMU_AARCH64'):
        for binary in (final,with_loose):
            subprocess.run([qemu,str(binary)],check=True)
        print('PASS: QEMU AArch64 executes and checks grouped pointer relocations')
    try:verify(final,loose_plan)
    except ValueError as exc:assert 'missing or duplicate non-VROM asset payload' in str(exc)
    else:raise AssertionError('missing non-VROM assets accepted')
    # Corrupt a real table entry in the linked file, not just the manifest.
    e=Elf(final)
    (_,value,size,kind,bind,idx),=[s for s in e.symbols() if s[0]=='gVromMap']
    sec=e.sections[idx];off=sec.off+value-sec.addr
    bad=bytearray(e.data);bad[off+16]^=16
    broken=p/'bad.elf';broken.write_bytes(bad)
    try:verify(broken,plan)
    except ValueError as exc:assert 'VROM table' in str(exc)
    else:raise AssertionError('incorrect linked map pointer accepted')
    badplan=copy.deepcopy(plan);badplan['layout']['fixture']['symbols']['expanded'][0]=8
    try:verify(final,badplan)
    except ValueError as exc:assert 'symbol differs' in str(exc)
    else:raise AssertionError('incorrect member offset accepted')
    print('PASS: final AArch64 linked asset boundaries, members and actual VROM table bytes; corrupted pointer/offset rejected')
    # Real reference symbol comparison can run locally against the user's MIPS ELF.
    # No synthetic MIPS/game bytes are presented as a real asset report.
print('PASS: AArch64 grouped asset order, expanded native layout, preserved relocations and VROM relocation')
