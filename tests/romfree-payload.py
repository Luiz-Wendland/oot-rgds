#!/usr/bin/env python3
"""Actual ARM64 compiler fixture: source-only symbols, scope, shape, zero storage."""
import copy
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_romfree_payload import marked, generated, instrument, read_shapes, rewrite_source, validate_unit, individual_storage, overlay_names, debug_only_marked
from elfmini import Elf

name="src/overlays/actors/ovl_Fixture/z_fixture.c"
source="""
typedef unsigned int u32;
#define RGDS_ROM_PAYLOAD __attribute__((section(".rgds_payload_inline")))
static u32 fixture[] RGDS_ROM_PAYLOAD = {
#include "assets/overlays/ovl_Fixture/fixture.inc.c"
};
u32 fixture_read(void){return fixture[2];}
"""
rows=marked(source,name)
assert len(rows)==1
cc=os.environ.get("AARCH64_CC","aarch64-linux-gnu-gcc")
with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    inc=p/"assets/overlays/ovl_Fixture";inc.mkdir(parents=True)
    (inc/"fixture.inc.c").write_text("11,22,0x7a7a7a7a,44\n")
    original=p/"reference.c"
    original.write_text(instrument(source,rows))
    obj=p/"reference.o"
    subprocess.run([cc,"-O2","-fno-toplevel-reorder","-I"+str(p),"-c",str(original),"-o",str(obj)],check=True)
    found,inline=read_shapes(obj,[r for _,_,r in rows])
    unit={"source_sha256":hashlib.sha256(source.encode()).hexdigest(),"inline":inline,
          "marked":list(found.values()),"overlays":{}}
    assert unit["marked"][0]["count"]==4
    assert unit["marked"][0]["size"]==16
    (inc/"fixture.inc.c").unlink()
    rewritten=p/"source_only.c"
    rewritten.write_text(rewrite_source(name,source,unit))
    out=p/"source_only.o"
    subprocess.run([cc,"-O2","-fno-toplevel-reorder","-c",str(rewritten),"-o",str(out)],check=True)
    e=Elf(out)
    s=next(x for x in e.sections if x.name==".rgds_payload_inline")
    assert s.size==inline["size"] and s.alignment==inline["alignment"]
    assert not any(e.section_bytes(s))
    assert any(n=="fixture" and b==0 and z==16 and idx==s.idx for n,v,z,k,b,idx in e.symbols())
    # Compiler must read the storage, not replace the read with a known
    # initializer constant. The actual code relocation proves this.
    readelf=subprocess.check_output([cc,"-print-prog-name=readelf"],text=True).strip()
    reloc=subprocess.check_output([readelf,"-rW",str(out)],text=True)
    assert ".rgds_payload_inline" in reloc or "fixture" in reloc
    assert b"\x7a\x7a\x7a\x7a" not in out.read_bytes()
    broken=copy.deepcopy(unit);broken["marked"][0]["count"]=1000
    try:validate_unit(name,broken)
    except ValueError:pass
    else:raise AssertionError("invalid array extent accepted")
includes,defs=generated('#include "ovl_Fixture.h"\nstatic u32 x[2] = {\n#include "assets/overlays/ovl_Fixture/x.inc.c"\n};\nu32 padding[4] = { 0 };\n',"assets/overlays/ovl_Fixture/ovl_Fixture.c")
assert includes==["assets/overlays/ovl_Fixture/ovl_Fixture.h"]
assert [r["name"] for _,_,r in defs]==["x","padding"]
print("PASS: compiler-measured inline reservations retain type, local binding and actual code references without source values")

assert not overlay_names('#if PLATFORM_IQUE\n#include "assets/overlays/ovl_En_Mag/ovl_En_Mag.c"\n#endif\n')
assert overlay_names('#include "assets/overlays/ovl_En_Mag/ovl_En_Mag.c"\n')==["assets/overlays/ovl_En_Mag/ovl_En_Mag.c"]


# Shape equality with the independent P0 inventory must not silently add
# or lose a resident overlay span; it does not approve new ELF addresses.
from native_romfree_build import verify_overlay_shape_inventory
from native_overlay_gate import load_baseline
baseline=load_baseline()
contract={"units":{}}
for row in baseline["initializers"]:
    source_path=row["object"].removeprefix("build/rgds-native/").removesuffix(".o")+".c"
    unit=contract["units"].setdefault(source_path,{"overlays":{"fixture":{"definitions":[]}}})
    unit["overlays"]["fixture"]["definitions"].append(
        {"name":row["symbol"],"size":row["size"],"section":".data"})
assert verify_overlay_shape_inventory(contract)==173
first=next(iter(contract["units"].values()))["overlays"]["fixture"]["definitions"]
first.append({"name":"synthetic_bss","size":16,"section":".bss"})
assert verify_overlay_shape_inventory(contract)==173
for change in (
    lambda rows:rows.pop(0),
    lambda rows:rows[0].update(size=rows[0]["size"]+8),
    lambda rows:rows.append({"name":"unreviewed_data","size":16,"section":".data"}),
):
    broken=copy.deepcopy(contract)
    rows=next(iter(broken["units"].values()))["overlays"]["fixture"]["definitions"]
    change(rows)
    try:verify_overlay_shape_inventory(broken)
    except ValueError:pass
    else:raise AssertionError("P0 overlay shape drift was accepted")
print("PASS: all 173 audited P0 file-backed identities preserved; missing, added or resized storage fails")

debug_name="src/overlays/actors/ovl_Elf_Msg/z_elf_msg.c"
guarded="#if DEBUG_ASSETS\n"+source+"\n#endif\n"
assert debug_only_marked(debug_name,guarded,marked(guarded,debug_name),[])
try:debug_only_marked(debug_name,source,marked(source,debug_name),[])
except ValueError:pass
else:raise AssertionError("active marked data incorrectly skipped")
assert not debug_only_marked(name,source,marked(source,name),[])
print("PASS: exact retail debug-only exemptions require guarded marked definitions")
