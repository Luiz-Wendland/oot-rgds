#!/usr/bin/env python3
"""Link all *real* structural reservations using no gameplay or private input.

This is a layout/loader contract test, NOT the complete game build.
The real inline extent is represented as one synthetic NOBITS section
only in this isolated link. Normal game builds must compile the typed
code-object reservations and verify their actual layout instead.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from native_romfree_build import clean_donor, source_contract
from native_romfree_layout import materialize, verify_relinked
from native_link_layout import generate as linker
from native_external_layout import image

donor=Path(sys.argv[1]).resolve()
cc=os.environ.get("AARCH64_CC","aarch64-linux-gnu-gcc")
clean_donor(donor)
data,_=source_contract(ROOT/"contracts","layout")
p=data["plan"]
manifest=[member for group in p["groups"].values() for member in group]+p["other"]
with tempfile.TemporaryDirectory(prefix="rgds-real-layout-") as td:
    root=Path(td);plan=root/"plan"
    assert materialize(data,donor,plan,cc,manifest)==len(p["groups"])
    inline=data["reserve"]["sections"][0]
    assert inline["name"]==".rgds_payload_inline"
    (root/"inline.s").write_text(
        '.section .rgds_payload_inline,"aw",%nobits\n'
        f'.balign {inline["alignment"]}\n.skip {inline["size"]}\n'
        '.section .note.GNU-stack,"",%progbits\n')
    (root/"link.ld").write_text(linker(p,[],"linker"))
    (root/"table.s").write_text(linker(p,[],"table"))
    (root/"main.c").write_text("int main(void){return 0;}\n")
    elf=root/"layout-only.elf"
    subprocess.run([cc,"-fno-pie","-no-pie",
        "-Wl,-Ttext-segment=0x20000000,-z,max-page-size=65536,--no-undefined",
        "-Wl,-T,"+str(root/"link.ld"),str(root/"main.c"),str(root/"inline.s"),
        str(plan/"reserve.s"),str(root/"table.s"),
        str(plan/"generated/native_vrom_map.c"),"-o",str(elf)],check=True)
    count=verify_relinked(data,donor,elf,4096)
    assert count==len(data["reserve"]["sections"])
    assert elf.stat().st_size<16*1024*1024
    _,sections,_=image(elf)
    assert any(sections[s["name"]].addr!=s["address"] for s in data["reserve"]["sections"])
    # Also test the literal commands that GNU make hands the shell. -n
    # expands recipes without compiling or needing the payload contract.
    cmd=["make","-n","-f",str(ROOT/"Makefile.native"),"CC="+cc,
         "OBJCOPY=aarch64-linux-gnu-objcopy","RGDS_ROMFREE=1",
         "RGDS_ASSET_PLAN="+str(plan),"TARGET_PAGE_SIZE=4096",
         "SDL_CFLAGS=-Iunused","SDL_LIBS=-lSDL2"]
    # Supply non-payload prerequisites for the dry-run only.
    (plan/"romfree-inputs.stamp").write_text("{}\n")
    rendered=subprocess.check_output(cmd+["native-romfree-player"],cwd=donor,text=True)
    for token in ('"$d/runtime.raw"','"$d/code-objects.txt"','"$d/candidate-objects.rsp"','"$input"','$quote'):
        assert token in rendered,token
    assert "make setup" not in rendered
    assert "native_audio_constants.py --reference" not in rendered
    assert "native_audio_offsets.py --reference" not in rendered
    assert "native_asset_pack.py regroup" not in rendered
clean_donor(donor)
print("PASS: real source-only VROM spec, all "+str(count)+" relocated reservations, loader table, and complete-link recipe expansion; no game-link claim")
