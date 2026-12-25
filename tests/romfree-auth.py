#!/usr/bin/env python3
"""Host execution tests for the exact portable C startup restore path.

No QEMU, ROM, actual game assets or developer reference needed. Build
a non-PIE host ELF at the same address window as the target.
"""
import copy
import hashlib
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from native_romfree_auth import manifest_bytes, sha, write_bundle, verify_cache, ROMFREE_FLAG
from native_bundle_format import HEADER, ENTRY, BOOT_TRUST

page=os.sysconf("SC_PAGESIZE")
old=0x30000010
new=0x30010000
rom=struct.pack("<II",0x12345678,old)+b"SECOND!!"
rows=[
    dict(name=".rgds_asset_fixture1",identity=["section",".rgds_asset_fixture1"],
         address=0x30000000,size=8,reference_address=0x30000000,
         rom_ops=[[0,0,8,1]],gfx=[[4,0,old]],scene=[],vrom=[],
         sha256=sha(rom[:8]).hex(),rebase=[[4,4,old,new]]),
    dict(name=".rgds_asset_fixture2",identity=["section",".rgds_asset_fixture2"],
         address=new,size=8,reference_address=old,
         rom_ops=[[0,8,8,1]],gfx=[],scene=[],vrom=[],
         sha256=sha(rom[8:]).hex(),rebase=[]),
]
recipe=dict(format=2,unresolved=[],reference_contract_sha256="a"*64,ranges=rows)
manifest=manifest_bytes(recipe)
identity=sha(b"synthetic new executable")
output=io.BytesIO()
write_bundle(output,rows,rom,identity,page,manifest)
original=output.getvalue()
verify_cache(io.BytesIO(original),rows,identity,page,manifest)
payload_start=HEADER.size+2*ENTRY.size
assert struct.unpack_from("<I",original,payload_start+4)[0]==new

def reject_cache(data):
    try:verify_cache(io.BytesIO(data),rows,identity,page,manifest)
    except ValueError:return
    raise AssertionError("bad portable cache accepted")

def forge_byte(offset):
    data=bytearray(original)
    data[payload_start+offset]^=1
    i=offset//8
    pos=HEADER.size+i*ENTRY.size+16
    start=payload_start+i*8
    data[pos:pos+32]=sha(data[start:start+8])
    return bytes(data)

bad=[forge_byte(0),forge_byte(4),forge_byte(8),
     original[:-1],original+b"\0",original[:-1]+bytes([original[-1]^1])]
for data in bad:reject_cache(data)
wrong=copy.deepcopy(recipe)
wrong["ranges"][0]["rebase"][0][2]+=4
try:manifest_bytes(wrong)
except ValueError:pass
else:raise AssertionError("mismatching reference pointer accepted")

with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    (p/"test.c").write_text(r'''
#include "native_external_load.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
extern unsigned char first[8],second[8];
const RgdsExternalRange gRgdsExternalRanges[]={{first,8},{second,8}};
const size_t gRgdsExternalRangeCount=2;
int main(int argc,char **argv){
    assert(argc==2);
    int accepted=!strcmp(argv[1],"accept");
    memset(first,0x55,8);memset(second,0x55,8);
    assert(PortRgds_ExternalBoot()==accepted);
    if(accepted){
        uint32_t v;
        memcpy(&v,first+4,4);
        assert(v==0x30010000);
        assert(!memcmp(second,"SECOND!!",8));
    }else{
        for(unsigned i=0;i<8;++i)assert(first[i]==0x55 && second[i]==0x55);
    }
    return 0;
}
''')
    (p/"link.ld").write_text('SECTIONS { .rgds_asset_fixture1 0x30000000 (NOLOAD) : { first = .; . += 8; } .rgds_asset_fixture2 0x30010000 (NOLOAD) : { second = .; . += 8; } }\nINSERT AFTER .bss;\n')
    cc=os.environ.get("CC","gcc")
    subprocess.run([cc,"-std=c11","-O2","-Wall","-Wextra","-Werror","-fno-pie","-no-pie",
        "-Wl,-Ttext-segment=0x20000000","-Wl,-T,"+str(p/"link.ld"),
        "-Wl,--defsym=__rgds_external_boot=gRgdsExternalBootTrust","-I"+str(ROOT/"port"),
        str(p/"test.c"),str(ROOT/"port/native_external_load.c"),str(ROOT/"port/native_external_boot.c"),str(ROOT/"port/native_external_auth.c"),str(ROOT/"port/native_external_file.c"),
        "-o",str(p/"unsealed")],check=True)
    (p/"trust").write_bytes(BOOT_TRUST.pack(page|ROMFREE_FLAG,identity,sha(manifest)))
    subprocess.run(["objcopy","--update-section",".rgds_boot_trust="+str(p/"trust"),str(p/"unsealed"),str(p/"player")],check=True)
    cache=p/"external-data.bin"
    cache.write_bytes(original)
    subprocess.run([str(p/"player"),"accept"],cwd=p,check=True)
    for data in bad:
        cache.write_bytes(data)
        subprocess.run([str(p/"player"),"reject"],cwd=p,check=True)
    # An attacker who re-hashes both a changed range and the manifest
    # cannot replace the digest already embedded in the ELF.
    tampered=bytearray(forge_byte(0))
    pos=len(original)-len(manifest)+44+16
    tampered[pos:pos+32]=sha(tampered[payload_start:payload_start+8])
    cache.write_bytes(tampered)
    subprocess.run([str(p/"player"),"reject"],cwd=p,check=True)
    cache.write_bytes(original)
    subprocess.run([str(p/"unsealed"),"reject"],cwd=p,check=True)
print("PASS: v2 Python/C exact rebasing, old reference hashes, tampered pointers, forged table hashes, manifest and length; no writes on rejection")
