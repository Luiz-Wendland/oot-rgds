#!/usr/bin/env python3
"""ROM-free native host integration: real boot restore then donor overlay reset.

Synthetic sections and trust record, no production baseline changes, ROM,
QEMU, game ELF, or device. The actual donor reset TU is compiled as-is.
Run with the same patched donor used for the native compile census.
"""
import hashlib
import os
from pathlib import Path
import resource
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DONOR = Path(sys.argv[1]).resolve()
PAGE = os.sysconf("SC_PAGE_SIZE")
assert PAGE in (4096, 16384, 65536)
assert struct.calcsize("P") == 8 and sys.byteorder == "little"
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

# These are synthetic positions inside the production loader's verified
# 32-bit data window. Do not use MAP_FIXED or borrow a real candidate layout.
BASE = 0x24000000
ranges = [(BASE + 4, b"ABCD"), (BASE + PAGE + 2, b"XYZ"),
          (BASE + 4 * PAGE, b"asset")]
identity = hashlib.sha256(b"rgds-native-overlay-host-fixture-v1").digest()
payload = (struct.pack("<8sII32s", b"RGDSXP1\0", PAGE, len(ranges), identity)
           + b"".join(struct.pack("<QQ32s", addr, len(data), hashlib.sha256(data).digest())
                       for addr, data in ranges)
           + b"".join(data for _, data in ranges))
trust = struct.pack("<I", PAGE) + identity + hashlib.sha256(payload).digest()
# Production boot table: size_t count followed by 256 LP64 range records.
restore = (struct.pack("<Q", 2)
           + b"".join(struct.pack("<QQ", addr, len(data)) for addr, data in ranges[:2])
           + bytes(16 * 254))

main_source = (ROOT / "port/banana_main.c").read_text()
assert main_source.count("if (!PortRgds_ExternalBoot()) { free(rom); return 2; }") == 1
assert main_source.count("    PortOverlayStatics_Init();") == 1
assert main_source.index("if (!PortRgds_ExternalBoot())") < main_source.index("    PortOverlayStatics_Init();")

def run(args, cwd):
    subprocess.run([str(a) for a in args], cwd=cwd, check=True, timeout=90)

with tempfile.TemporaryDirectory(prefix="rgds-host-ovl-") as directory:
    temp = Path(directory)
    (temp / "src").mkdir()
    (temp / "src_gen").mkdir()
    shutil.copyfile(DONOR / "port/src/overlay_statics.c", temp / "src/overlay_statics.c")
    # Only the linker-generated table is a fixture. All reset code is donor.
    # Two full data ranges with partly scrubbed initializers, a BSS-only
    # overlay and an empty overlay. Independent VROM identities.
    table = r'''
static const OverlayStatics sOverlayStatics[] = {
    {0x1000, (char*)(uintptr_t)BASE, (char*)(uintptr_t)(BASE+12),
             (char*)(uintptr_t)(BASE+2*PAGE), (char*)(uintptr_t)(BASE+2*PAGE+8)},
    {0x2000, (char*)(uintptr_t)(BASE+PAGE), (char*)(uintptr_t)(BASE+PAGE+8),
             NULL, NULL},
    {0x3000, NULL, NULL, (char*)(uintptr_t)(BASE+3*PAGE),
                        (char*)(uintptr_t)(BASE+3*PAGE+6)},
    {0x4000, NULL, NULL, NULL, NULL}
};
'''
    (temp / "src_gen/overlay_statics_table.inc").write_text(table)
    source = r'''
#define _GNU_SOURCE
#include "native_external_load.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define PTR(n) ((unsigned char*)(uintptr_t)(BASE+(n)*PAGE))
void PortOverlayStatics_Init(void);
void PortOverlayStatics_Reset(uintptr_t vromStart);
const RgdsExternalRange gRgdsExternalRanges[]={{PTR(4),5}};
const size_t gRgdsExternalRangeCount=1;
static unsigned forgot_a,forgot_b;
void Cutscene_ForgetNormalizedRange(void* start,void* end){
    if(start==PTR(0)){assert(end==PTR(0)+12);forgot_a++;}
    else {assert(start==PTR(1)&&end==PTR(1)+8);forgot_b++;}
}
static void all_bytes(const unsigned char* p,size_t n,unsigned char value){
    for(size_t i=0;i<n;i++)assert(p[i]==value);
}
int main(int argc,char** argv){
    assert(argc==2&&sysconf(_SC_PAGESIZE)==PAGE);
    assert(mmap(PTR(0),5*PAGE,PROT_READ|PROT_WRITE,
        MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==PTR(0));
    /* Model actual scrubbed .data: retained non-payload bytes must survive. */
    memcpy(PTR(0),"left\0\0\0\0tail",12);
    memcpy(PTR(1),"uv\0\0\0wxy",8);
    memset(PTR(4),0x77,5);
    unsigned char initial_a[12],initial_b[8];
    memcpy(initial_a,PTR(0),12);memcpy(initial_b,PTR(1),8);
    assert(PortRgds_ExternalBootRequired());
    if(strcmp(argv[1],"accepted")){
        assert(!PortRgds_ExternalBoot());
        assert(!memcmp(PTR(0),initial_a,12)&&!memcmp(PTR(1),initial_b,8));
        all_bytes(PTR(4),5,0x77);
        assert(!forgot_a&&!forgot_b);
        puts("PASS: rejected external data leaves every destination untouched");
        return 0;
    }
    assert(PortRgds_ExternalBoot());
    assert(!memcmp(PTR(0),"leftABCDtail",12));
    assert(!memcmp(PTR(1),"uvXYZwxy",8));
    assert(!memcmp(PTR(4),"asset",5));
    /* Same order as banana_main.c: authenticate/restore BEFORE snapshot. */
    PortOverlayStatics_Init();
    memset(PTR(0),0xa1,12);memset(PTR(1),0xb2,8);
    memset(PTR(2),0xc3,9);memset(PTR(3),0xd4,7);
    PortOverlayStatics_Reset(0x9999);
    all_bytes(PTR(0),12,0xa1);all_bytes(PTR(1),8,0xb2);
    assert(!forgot_a&&!forgot_b);
    PortOverlayStatics_Reset(0x1000);
    assert(!memcmp(PTR(0),"leftABCDtail",12));all_bytes(PTR(2),8,0);
    all_bytes(PTR(2)+8,1,0xc3);all_bytes(PTR(1),8,0xb2);
    all_bytes(PTR(3),7,0xd4);assert(forgot_a==1&&!forgot_b);
    PortOverlayStatics_Reset(0x2000);
    assert(!memcmp(PTR(1),"uvXYZwxy",8));assert(forgot_b==1);
    PortOverlayStatics_Reset(0x3000);
    all_bytes(PTR(3),6,0);all_bytes(PTR(3)+6,1,0xd4);
    PortOverlayStatics_Reset(0x4000);
    for(unsigned i=0;i<32;i++){
        memset(PTR(0),i,12);memset(PTR(2),i+1,8);
        PortOverlayStatics_Reset(0x1000);
        assert(!memcmp(PTR(0),"leftABCDtail",12));all_bytes(PTR(2),8,0);
        assert(!memcmp(PTR(1),"uvXYZwxy",8));
    }
    assert(forgot_a==33&&forgot_b==1&&!memcmp(PTR(4),"asset",5));
    assert(munmap(PTR(0),5*PAGE)==0);
    puts("PASS: authenticated external restore then real donor reset, mixed .data, .bss, unknown VROM, isolation, repeat reload and cutscene invalidation");
    return 0;
}
'''
    (temp / "fixture.c").write_text(source)
    (temp / "trust").write_bytes(trust)
    (temp / "restore").write_bytes(restore)
    cc = shutil.which("cc")
    objcopy = shutil.which("objcopy")
    assert cc and objcopy, "native GCC and GNU objcopy required"
    run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fno-pie", "-no-pie",
         f"-DBASE={BASE}u", f"-DPAGE={PAGE}u", "-I", ROOT / "port",
         "-Wl,--defsym=__rgds_external_boot=gRgdsExternalBootTrust",
         "fixture.c", "src/overlay_statics.c", ROOT / "port/native_external_boot.c", ROOT / "port/native_external_auth.c", ROOT / "port/native_external_file.c",
         ROOT / "port/native_external_load.c", "-o", "unsealed"], temp)
    run([objcopy, "--update-section", ".rgds_boot_trust=trust",
         "--update-section", ".rgds_overlay_restore=restore",
         "unsealed", "sealed"], temp)
    # Missing bundle, unsealed trust, and forged payload must never initialize
    # snapshots or change a single destination. Success is a fresh process.
    run(["./unsealed", "rejected"], temp)
    run(["./sealed", "rejected"], temp)
    (temp / "external-data.bin").write_bytes(payload[:-1] + bytes([payload[-1] ^ 1]))
    run(["./sealed", "rejected"], temp)
    (temp / "external-data.bin").write_bytes(payload)
    run(["./sealed", "accepted"], temp)
