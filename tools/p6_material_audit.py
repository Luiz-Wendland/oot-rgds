#!/usr/bin/env python3
"""Offline material-key opportunity audit over the real donor shader dump.

No runtime cache changes. Exact generated source and flag identity are
mandatory; never merge programs across flags or infer driver/ISA savings.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
import subprocess

from p2_shader_audit import audit, check

def report(directory, probe):
    directory=Path(directory)
    rows=audit(directory)["all_programs"]
    requests="".join(f"{r['key']} {r['flags']}\n" for r in rows)
    response=subprocess.run([str(Path(probe).resolve()),"--stream"],
                            input=requests,text=True,check=True,capture_output=True).stdout.splitlines()
    check(len(response)==len(rows),"incomplete material probe")
    groups=defaultdict(list)
    exact=defaultdict(list)
    changed=0
    for r,line in zip(rows,response):
        parts=line.split()
        check(len(parts)==5,"material probe protocol")
        key,flags,normalized,mask,encoded=parts
        check((key,flags)==(r["key"],r["flags"]),"material probe identity")
        check(re.fullmatch(r"[0-9a-f]{16}",normalized) is not None,"invalid normalized identity")
        check(int(mask)==r["late_tex_mask"],"material probe changed late mask")
        src=(directory/(key+"-"+flags+".frag")).read_bytes()
        check(bytes.fromhex(encoded)==src,"observed shader differs from probe source")
        if key!=normalized:
            changed+=1
        groups[(normalized,flags)].append((r,src))
        exact[(flags,src)].append(r)
    collisions=[]
    for (key,flags),members in sorted(groups.items()):
        first,src=members[0]
        for row,other in members[1:]:
            check(other==src,"normalized key aliases distinct sources")
            for field in ("live_samplers","active_material_uniforms","late_tex_mask"):
                check(row[field]==first[field],"normalized key changes linked "+field)
        if len(members)>1:
            collisions.append({
                "normalized_key":key,"flags":flags,"original_keys":[r["key"] for r,_ in members],
                "programs":len(members),"draws":sum(r["draws"] for r,_ in members),
                "triangles":sum(r["triangles"] for r,_ in members)})
    # Exact bytes within the same flags are a broader upper bound,
    # not an instruction to remove those other donor identities.
    check(len(exact)<=len(groups)<=len(rows),"group partition")
    return {"schema":1,"scope":"synthetic real donor GBI/Mesa source and linked uniform inventory",
            "original_programs":len(rows),"changed_keys":changed,
            "normalized_groups":len(groups),"potential_redundant_programs":len(rows)-len(groups),
            "same_flags_exact_source_groups":len(exact),
            "same_flags_exact_source_redundancy_upper_bound":len(rows)-len(exact),
            "normalized_collision_groups":collisions,
            "limits":["No runtime key, draw order, flag, source or cache change.",
                      "Source equivalence does not quantify shader creation time, memory savings or GPU work.",
                      "Fixture materials are synthetic, not an inventory of actual game scenes."]}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory",type=Path);p.add_argument("--probe",required=True,type=Path)
    p.add_argument("--output",required=True,type=Path)
    args=p.parse_args()
    data=report(args.directory,args.probe)
    args.output.write_text(json.dumps(data,indent=2,sort_keys=True)+"\n")
    print("PASS: P6 material identity audit: %d linked, %d normalized groups, %d potentially redundant programs, %d same-flags exact-source groups"%
          (data["original_programs"],data["normalized_groups"],data["potential_redundant_programs"],data["same_flags_exact_source_groups"]))

if __name__=="__main__":
    main()
