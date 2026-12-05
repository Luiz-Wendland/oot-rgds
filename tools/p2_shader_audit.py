#!/usr/bin/env python3
"""Inventory actual linked programs submitted by the real donor fixture.

All geometry and texture pixels are synthetic. Draw/triangle counts and
full-target bounds rank fixture workloads, not real scene prevalence or
GPU invocations. Active uniform locations come from the real Mesa link.
GLSL source bytes/ordering are not machine instruction counts.
"""
import argparse
import json
from pathlib import Path
import re

ALPHA_CYCLE0=1<<18
ALPHA_THRESHOLD=1<<9
CC9=1<<17
COPY_ALPHA=1<<26
ALPHA_PATTERN=1<<22
DEPTH_ONLY=1<<28

def check(condition,message):
    if not condition:
        raise ValueError(message)

def audit(directory, require_deferred=True):
    directory=Path(directory)
    rows=[json.loads(line) for line in (directory/"census.jsonl").read_text().splitlines() if line]
    check(0<len(rows)<=1024,"program pool count")
    names=set()
    drawn=[]
    eligible=0
    for row in rows:
        key,flags=row["key"],row["flags"]
        check(re.fullmatch(r"[0-9a-f]{16}",key) and re.fullmatch(r"[0-9a-f]{8}",flags),"invalid identity")
        name=key+"-"+flags+".frag"
        check(name not in names,"duplicate program identity")
        names.add(name)
        source=(directory/name).read_bytes()
        check(len(source)==row["source_bytes"] and 0<len(source)<8192,"source bytes")
        text=source.decode("ascii")
        check("void main()" in text,"missing main")
        body=text.split("void main()",1)[1]
        mask=row["late_tex_mask"]
        live=row["live_samplers"]
        f=int(flags,16)
        check(type(mask) is int and 0<=mask<=3 and type(live) is int and 0<=live<=3,"sampler mask")
        check(type(row["filter_pairs"]) is int and 0<=row["filter_pairs"]<65536,"filter pairs")
        check(0<=row["active_material_uniforms"]<=13,"uniform count")
        if mask and not (f&DEPTH_ONLY and "first_raw" not in body):
            # Independent decode of the first alpha lane: the initial
            # COMBINED is zero; cancellation removes the multiply.
            mux=int(key,16)
            x,y,z,q=((mux>>(16+4*i))&15 for i in range(4))
            sources={q}
            if x!=y and z not in (0,14,15):
                sources.update((x,y,z))
            first=(1 if sources&{2,4} else 0)|(2 if sources&{3,5} else 0)
            check(not mask&first,"deferred texture is a first-alpha dependency")
            need=ALPHA_CYCLE0|ALPHA_THRESHOLD|CC9
            check(f&need==need and not f&(COPY_ALPHA|ALPHA_PATTERN),"invalid deferred path")
            split=body.index("if(first_alpha<alpha_ref)discard;")
            check("textureLod(t,uv,0.0)" in text,"requires explicit LOD")
            for unit in range(2):
                match=re.search(r"vec4 b"+str(unit)+r"=sample_n64_byte\(",body)
                if match:
                    check((match.start()>split)==bool(mask&(1<<unit)),"sample/threshold ordering")
                else:
                    check(not mask&(1<<unit),"missing deferred sample")
            if row["draws"] and mask&live:
                eligible+=1
        check(0<=row["scissor_triangle_pixel_bound"]<=row["full_target_triangle_pixel_bound"],"scissor bound")
        for metric in ("natural_early_depth_draws","depth_write_draws","blended_draws"):
            check(0<=row[metric]<=row["draws"],"invalid depth/blend trait")
        if row["draws"]:
            check(row["triangles"]>=row["draws"] and row["full_target_triangle_pixel_bound"]>=row["triangles"]*320*240,
                  "invalid geometry totals")
            check(row["filter_pairs"]>0,"missing effective filter state")
            for pair in range(16):
                if row["filter_pairs"]&(1<<pair):
                    check((live&1 or pair//4==0) and (live&2 or pair%4==0),"inactive filter state")
            drawn.append(row)
        else:
            check(row["triangles"]==row["full_target_triangle_pixel_bound"]==row["filter_pairs"]==0,
                  "unsubmitted shader has work")
        row["observed_filter_pairs"]=row["filter_pairs"].bit_count()
    check(names=={p.name for p in directory.glob("*.frag")},"unexpected or missing source dump")
    check(eligible>0 if require_deferred else eligible==0,"unexpected live delayed sample census")
    check(any(r["live_samplers"]==3 for r in drawn),"no two-sampler fixture")
    ranked=sorted(drawn,key=lambda r:(r["scissor_triangle_pixel_bound"],r["draws"]),reverse=True)
    return {"schema":1,"scope":"synthetic real donor GBI and Mesa host linker; not physical scene census",
            "programs":len(rows),"drawn_programs":len(drawn),
            "draws":sum(r["draws"] for r in drawn),"triangles":sum(r["triangles"] for r in drawn),
            "drawn_programs_with_live_deferred_sample":eligible,
            "observed_program_filter_pairs":sum(r["observed_filter_pairs"] for r in drawn),
            "natural_early_depth_candidate_draws":sum(r["natural_early_depth_draws"] for r in drawn),
            "dual_sampler_blended_draws":sum(r["blended_draws"] for r in drawn if r["live_samplers"]==3),
            "ranked_drawn_materials":ranked,
            "all_programs":rows,
            "compiler_scope":"GLSL bytes and actual linked active uniforms only; no Mali ISA/register/cycle claim"}

def compare_isolated(optimized_dir, reference_dir, optimized, reference):
    """Only move selected texture declarations, never change another
    byte in GLSL. Same linked pool, samplers, uniforms and fixture work."""
    old={(r["key"],r["flags"]):r for r in reference["all_programs"]}
    new={(r["key"],r["flags"]):r for r in optimized["all_programs"]}
    check(old.keys()==new.keys(),"isolated switch changed program identities")
    changed=0
    for key,current in new.items():
        prior=old[key]
        for field in ("live_samplers","active_material_uniforms","draws","triangles",
                      "full_target_triangle_pixel_bound","scissor_triangle_pixel_bound",
                      "natural_early_depth_draws","depth_write_draws","blended_draws","filter_pairs","source_bytes"):
            check(prior[field]==current[field],"isolated switch changed "+field+" "+str(key))
        check(prior["late_tex_mask"]==0,"reference unexpectedly deferred")
        name="-".join(key)+".frag"
        before=(Path(reference_dir)/name).read_text()
        after=(Path(optimized_dir)/name).read_text()
        mask=current["late_tex_mask"]
        if before==after:
            check(mask==0,"claimed sample move did not change source")
            continue
        check(mask!=0,"unexpected unrelated source change")
        for unit in range(2):
            if mask&(1<<unit):
                pattern=r"^vec4 b"+str(unit)+r"=sample_n64_byte\([^\n]+\);\n"
                x=re.findall(pattern,before,re.M)
                y=re.findall(pattern,after,re.M)
                check(len(x)==len(y)==1 and x==y,"sample expression changed")
                before=re.sub(pattern,"",before,flags=re.M)
                after=re.sub(pattern,"",after,flags=re.M)
        check(before==after,"non-sample source changed")
        changed+=1
    check(changed>0,"no isolated GLSL differences")
    return {"same_linked_programs":len(new),"only_reordered_source_programs":changed,
            "same_fixture_draws_triangles_filter_pairs":True}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory");p.add_argument("--output",required=True)
    p.add_argument("--reference")
    args=p.parse_args()
    report=audit(args.directory)
    if args.reference:
        reference=audit(args.reference,require_deferred=False)
        report["isolated_switch_comparison"]=compare_isolated(args.directory,args.reference,report,reference)
        print("PASS: isolated shader source order, unchanged linked program pool and fixture work")
    Path(args.output).write_text(json.dumps(report,indent=2,sort_keys=True)+"\n")
    print("PASS: P2.3 donor shader inventory: %d linked, %d drawn, %d with live delayed sample, %d observed filter pairs"%
          (report["programs"],report["drawn_programs"],report["drawn_programs_with_live_deferred_sample"],report["observed_program_filter_pairs"]))
