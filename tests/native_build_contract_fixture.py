#!/usr/bin/env python3
"""Negative controls for native build/ELF contract checks, no ROM required."""
from pathlib import Path
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_build_contract import (ContractError,PLAN_ONLY,NATIVE_ONLY,DONOR_HOST,FUNCTIONS,TABLES,
    rows,verify_inventory,expected_objects,validate_objects,check_dependency,check_bridge_symbols)

def rejects(fn,*args):
    try:
        fn(*args)
    except ContractError:
        return
    raise AssertionError("unexpected contract acceptance: "+fn.__name__)

def main():
    available=PLAN_ONLY|NATIVE_ONLY|{"core"}
    host=["port/core.c"]
    base=sorted(DONOR_HOST|{"native/"+x+".c" for x in available-PLAN_ONLY})
    planned=sorted(DONOR_HOST|{"native/"+x+".c" for x in available})
    assert verify_inventory(available,host,base,planned,planned)["port_c_units"]==len(available)
    rejects(rows,"x\nx\n")
    rejects(rows," x\n")
    rejects(verify_inventory,available,host,base,planned,planned[:-1])
    rejects(verify_inventory,available,host,planned,planned,planned)
    rejects(verify_inventory,available,[],base,planned,planned)
    expected=expected_objects(["src/game.c"],planned)
    validate_objects(expected,sorted(expected))
    rejects(validate_objects,expected,sorted(expected)[1:])
    rejects(validate_objects,expected,sorted(expected)+[sorted(expected)[0]])
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp)/"repo"; donor=Path(temp)/"donor"
        obj=donor/"build/native/core.o";source=root/"port/core.c"
        header=donor/"port/src/gfx/gfx_rendering_api.h"
        good=f"build/native/core.o: {source} \\\n {header}\n{header}:\n"
        assert check_dependency(good,root,donor,obj,source,("port/src/gfx/gfx_rendering_api.h",))==2
        rejects(check_dependency,good,root,donor,obj,source,("wrong.h",))
        rejects(check_dependency,good.replace(str(header),str(root/"contracts/gfx_rendering_api.h")),root,donor,obj,source)
        rejects(check_dependency,good.replace(str(source),str(root/"port/other.c")),root,donor,obj,source)
        rejects(check_dependency,good.replace("build/native/core.o:","wrong.o:"),root,donor,obj,source)
    sym=[(n,1,8,2,1,1) for n in sorted(FUNCTIONS)]
    sym += [(n,1,s,1,1,2) for n,s in TABLES.items()]
    sym += [(n,1,8,1,1,2) for n in ("gPortVersion","gRgdsBuildIdentity")]
    assert check_bridge_symbols(sym)["functions"]==len(FUNCTIONS)
    rejects(check_bridge_symbols,sym[1:])
    rejects(check_bridge_symbols,sym+[sym[0]])
    rejects(check_bridge_symbols,[(n,v,s+8 if n=="gfx_rgds_gles_api" else s,k,b,i) for n,v,s,k,b,i in sym])
    rejects(check_bridge_symbols,[(n,v,s,1 if n in FUNCTIONS else k,b,i) for n,v,s,k,b,i in sym])
    print("PASS: native build contract negative controls (inventory, object list, dependencies, linked bridge)")

if __name__=="__main__":
    main()
