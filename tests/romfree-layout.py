#!/usr/bin/env python3
"""Exercise actual VROM placement and independent AArch64 link, no ROM/QEMU."""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_romfree_layout import validate, PIN
from native_asset_pack import generate, vrom_ranges
from native_external_reserve import emit
from native_link_layout import generate as link_layout
from native_external_layout import image, verify_reservations, verify_loader_table
from native_link_audit import verify

groups={"fixture":["assets/objects/fixture/fixture.o"]}
layout={"fixture":{"bytes":32,"symbols":{"fixture_value":[8,8]}}}
constants={"_fixtureSegmentRomStart":0x1000,"_fixtureSegmentRomEnd":0x1010,
           "_fixtureSegmentRomSize":16,"_fixtureSegmentStart":0,"_fixtureSegmentEnd":16}
old,new=vrom_ranges(groups,layout,constants)
p={"donor":PIN,"reference_sha256":"a"*64,"groups":groups,"other":[],
   "layout":layout,"original_vrom":old,"native_vrom":new,"deltas":{"fixture":{"same_layout":False}}}
def sym(name,offset,size,kind):
    return dict(name=name,offset=offset,size=size,kind=kind,binding=1)
r={"format":1,"abi":"aarch64-lp64","inline_in_code_objects":True,"sections":[
    {"name":".rgds_payload_inline","address":0x30000000,"size":16,"alignment":16,"symbols":[]},
    {"name":".rgds_asset_fixture","address":0x30000010,"size":32,"alignment":16,
     "symbols":[sym("__rgds_asset_fixture_start",0,0,0),sym("fixture_value",8,8,1),
                sym("__rgds_asset_fixture_end",32,0,0)]}]}
data={"format":1,"donor":PIN,"rom_version":"ntsc-1.0","plan":p,"reserve":r}
p,r=validate(data,["fixture"],constants)
for mutate in (
    lambda x:x["plan"].update(raw_payload="not allowed"),
    lambda x:x["plan"]["layout"]["fixture"]["symbols"].update(fixture_value=[8,40]),
    lambda x:x["plan"]["native_vrom"].update(fixture=[0x1100,0x1120]),
    lambda x:x["plan"]["groups"].update(fixture=["../unsafe.o"]),
    lambda x:x["reserve"]["sections"][1]["symbols"][1].update(offset=16),
):
    bad=copy.deepcopy(data);mutate(bad)
    try:validate(bad,["fixture"],constants)
    except ValueError:pass
    else:raise AssertionError("invalid VROM layout accepted")
with tempfile.TemporaryDirectory() as d:
    root=Path(d)
    donor=root/"donor"
    (donor/"port/include").mkdir(parents=True)
    (donor/"port/include/3ds_segment_consts.h").write_text(
        "".join(f"#define {k} ((u8*)0x{v:08x}u)\n" for k,v in constants.items()))
    (donor/"port/rom_symbols.ld").write_text("".join(f"{k} = 0x{v:08x};\n" for k,v in constants.items()))
    out=root/"plan";out.mkdir()
    generate(donor,out,groups,layout,old,new,p["deltas"])
    (root/"reserve.s").write_text(emit(r,"asm")+
        '.section .rgds_payload_inline,"aw",%nobits\n.balign 16\n.skip 16\n')
    (root/"link.ld").write_text(link_layout(p,[],"linker"))
    (root/"table.s").write_text(link_layout(p,[],"table"))
    (root/"main.c").write_text("extern unsigned char fixture_value[]; int main(void){return fixture_value[0];}\n")
    cc=os.environ.get("AARCH64_CC","aarch64-linux-gnu-gcc")
    subprocess.run([cc,"-fno-pie","-no-pie","-Wl,-Ttext-segment=0x20000000,-z,max-page-size=65536,--no-undefined",
        "-Wl,-T,"+str(root/"link.ld"),str(root/"main.c"),str(root/"reserve.s"),str(root/"table.s"),
        str(out/"generated/native_vrom_map.c"),"-o",str(root/"runtime.elf")],check=True)
    elf=root/"runtime.elf"
    verify(elf,p,reservations=True)
    e,sections,loads=image(elf)
    verify_reservations(e,sections,loads,4096)
    verify_loader_table(e,sections)
    assert sections[".rgds_asset_fixture"].addr!=r["sections"][1]["address"],"reference VA accidentally forced"
print("PASS: structural VROM regeneration and relocated AArch64 reservations/loader table, no reference ELF or ROM")
