#!/usr/bin/env python3
"""Cross-link a moved AArch64 fixture, seal WITHOUT ROM, reconstruct on host."""
import copy
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from native_asset_pack import PIN
from native_overlay_gate import BASELINE_SHA256
from native_romfree_recipe import bind,validate_contract,encoded
from native_romfree_package import seal,audit_sealed
from native_external_layout import image
from native_romfree_auth import sha
from prepare_native import prepare,verify_bundle

cc=os.environ.get("AARCH64_CC","aarch64-linux-gnu-gcc")
strip=subprocess.check_output([cc,"-print-prog-name=strip"],text=True).strip()
rom=struct.pack("<II",0x11223344,0x30010000)+b"TARGET!!"
rows=[
    dict(identity=["section",".rgds_payload_inline"],reference_address=0x30000000,size=8,
         rom_ops=[[0,0,8,1]],gfx=[[4,0,0x30010000]],scene=[],vrom=[],
         sha256=sha(rom[:8]).hex(),
         targets=[[4,4,0x30010000,["range",["section",".rgds_asset_fixture"],0]]]),
    dict(identity=["section",".rgds_asset_fixture"],reference_address=0x30010000,size=8,
         rom_ops=[[0,8,8,1]],gfx=[],scene=[],vrom=[],sha256=sha(rom[8:]).hex(),targets=[])]
data=dict(format=2,donor=PIN,reference_source="a"*40,reference_sha256="b"*64,
          reference_audit_sha256="c"*64,baseline_sha256=BASELINE_SHA256,
          inline_shape=[["fixture_inline",0,8,1]],ranges=rows)
digest=sha(encoded(data)).hex()
validate_contract(data,fixture=True)
with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    (p/"main.c").write_text(r'''
#include "native_external_load.h"
extern unsigned char fixture_inline[8],fixture_target[8];
const RgdsExternalRange gRgdsExternalRanges[]={{fixture_inline,8},{fixture_target,8}};
const size_t gRgdsExternalRangeCount=2;
int main(void){return PortRgds_ExternalBoot()?0:1;}
''')
    (p/"reserve.s").write_text(r'''
.section .rgds_payload_inline,"aw",%nobits
.balign 8
.global fixture_inline
.type fixture_inline,%object
fixture_inline: .zero 8
.size fixture_inline,8
.section .rgds_asset_fixture,"aw",%nobits
.balign 8
.global fixture_target
.type fixture_target,%object
fixture_target: .zero 8
.size fixture_target,8
.section .note.GNU-stack,"",%progbits
''')
    (p/"layout.ld").write_text('SECTIONS { .rgds_payload_inline 0x31000000 (NOLOAD) : { *(.rgds_payload_inline) } .rgds_asset_fixture 0x31010000 (NOLOAD) : { *(.rgds_asset_fixture) } }\nINSERT AFTER .bss;\n')
    elf=p/"unsealed"
    subprocess.run([cc,"-O2","-g","-fno-pie","-no-pie","-Wl,-Ttext-segment=0x20000000,-z,max-page-size=65536,--no-undefined",
        "-Wl,-T,"+str(p/"layout.ld"),"-Wl,--defsym=__rgds_external_boot=gRgdsExternalBootTrust",
        "-I"+str(ROOT/"port"),str(p/"main.c"),str(p/"reserve.s"),str(ROOT/"port/native_external_boot.c"),str(ROOT/"port/native_external_auth.c"),str(ROOT/"port/native_external_file.c"),
        str(ROOT/"port/native_external_load.c"),"-o",str(elf)],check=True)
    player=p/"game.elf"
    # Sealing is independent of ROM, even in the fixture.
    recipe=seal(elf,data,digest,strip,player,4096,fixture=True)
    assert recipe["ranges"][0]["rebase"]==[[4,4,0x30010000,0x31010000]]
    e,sections,loads=image(player)
    audit_sealed(e,sections,loads,recipe,4096,fixture_data=(data,digest))
    (p/"synthetic.rom").write_bytes(rom)
    payload=p/"external-data.bin"
    with patch("prepare_native.normalize",lambda raw:raw):
        prepare(recipe,player,p/"synthetic.rom",payload,4096)
    assert verify_bundle(payload,recipe,player,4096)==(True,"ok")
    tampered=copy.deepcopy(recipe)
    tampered["ranges"][0]["rebase"][0][3]+=4
    try:audit_sealed(e,sections,loads,tampered,4096,fixture_data=(data,digest))
    except ValueError:pass
    else:raise AssertionError("tampered symbolic binding accepted")
    altered=bytearray(payload.read_bytes())
    altered[-1]^=1
    payload.write_bytes(altered)
    assert not verify_bundle(payload,recipe,player,4096)[0]
    # This is an actual moved ELF, not a fictional relocation table.
    assert e.sections[sections[".rgds_payload_inline"].idx].addr==0x31000000
    assert rom not in player.read_bytes()
print("PASS: actual moved AArch64 source-only ELF sealed and independently rebound, prepared from ROM only after sealing; tampered bindings/cache fail")
