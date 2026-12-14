#!/usr/bin/env python3
"""Fail closed on feature drift and bind a public P2 candidate to its exact ZIP."""
import argparse
import hashlib
import json
import re
import subprocess
import zipfile
from pathlib import Path
from audit_package import audit_zip, check_zip_members, expected_members, ROOT_DIR, LAUNCHER

ROOT=Path(__file__).resolve().parent.parent
MANIFEST=ROOT/"docs/P2-FEATURES.json"

def require(ok,message):
    if not ok:
        raise ValueError(message)

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def check_p6_defaults(vertices,renderer,native_build,launcher):
    require(re.findall(r"^#define RGDS_P6_VERTEX_PACK (\d+)$",vertices,re.M)==["0"],
            "P6 vertex pack must remain the reference default")
    require('getenv("RGDS_P6_BATCH_CENSUS")' in renderer and
            'rec.census_enabled=census&&strcmp(census,"1")==0;' in renderer,
            "P6 batch census must remain explicit opt-in")
    for name in ("RGDS_P6_VERTEX_PACK","RGDS_P6_BATCH_CENSUS"):
        require(name not in native_build and name not in launcher,
                "experimental P6 policy injected into production build/launcher: "+name)

def load_manifest():
    data=json.loads(MANIFEST.read_text())
    rows=data["compile_switches"]
    names=[x["name"] for x in rows]
    require(len(set(names))==len(names),"duplicate feature")
    declared=dict(re.findall(r"^#define (RGDS_P2_\w+) ([01])$", (ROOT/"port/gfx_rgds_gles.h").read_text(),re.M))
    require(declared=={x["name"]:str(x["default"]) for x in rows},"feature declaration drift")
    host=set(re.findall(r"-D(RGDS_P2_\w+)=0\b",(ROOT/"Makefile").read_text()))
    require(host==set(names)-{"RGDS_P2_DEFER_TMEM_GATHER"},"host reference switch coverage")
    donor=(ROOT/"tools/test-donor-renderer.sh").read_text()
    for x in rows:
        require(x["default"]==1 and x["reference"]==0 and x["scope"] and x["fallback"],"invalid switch contract")
        require(set(x["prerequisites"])<=set(names)-{x["name"]},"invalid prerequisite")
        if "isolated donor" in x["reference_gate"]:
            require("-D"+x["name"]+"=0" in donor,"missing isolated donor switch")
    build=(ROOT/"Makefile.native").read_text()
    require(re.search(r"^ARCH := -march=armv8-a$",build,re.M),"ARM64 ISA baseline changed")
    opt=re.search(r"^OPT := (.*)$",build,re.M)
    require(opt and "-O2" in opt[1].split() and not any(x in opt[1] for x in ("-O3","-flto","-ffast-math","-Ofast","-march=native")),"unsafe optimization profile")
    renderer=(ROOT/"port/gfx_rgds_gles.c").read_text()
    require('getenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL")' in renderer and 'textures.pool_enabled=pool&&strcmp(pool,"1")==0;' in renderer,"retired pool no longer explicit opt-in")
    loop=(ROOT/"port/banana_game_loop.c").read_text()
    audio=(ROOT/"port/banana_audio.c").read_text()
    settings=(ROOT/"port/rgds_settings.c").read_text()
    policies={
        "RGDS_P2R_AUDIO_FIRST":("1","0",loop,'audio_first=!audio_env||strcmp(audio_env,"0")!=0;'),
        "RGDS_P2R_BUDGET":("0","1",loop,'budget_admission=budget_env&&strcmp(budget_env,"1")==0;'),
        "RGDS_P2R_PRIME_MS":("32",None,audio,'#define START_FRAMES 1024u'),
        "RGDS_P2R_COMPOSE_CLEAR":("0","1",renderer,'compositor.force_compose_clear=clear&&strcmp(clear,"1")==0;'),
        "RGDS_P2R_KEEP_UPPER_DEPTH":("0","1",renderer,'targets.keep_upper_depth=keep&&strcmp(keep,"1")==0;'),
        "RGDS_P2R_RAW_REGISTERS":("0","1",renderer,'s.raw_registers=raw&&strcmp(raw,"1")==0;'),
    }
    rows=data["runtime_policies"]
    require(len(rows)==len(policies) and {x["name"] for x in rows}==set(policies),"runtime policy inventory drift")
    launcher=(ROOT/"tools/run-oot-banana.sh").read_text()
    check_p6_defaults((ROOT/"port/rgds_replay_vertices.h").read_text(),renderer,build,launcher)
    for row in rows:
        name=row["name"]
        default,reference,source,expression=policies[name]
        require(row["default"]==default and row.get("reference")==reference and row["scope"] and row["acceptance"],"runtime policy contract drift: "+name)
        require('getenv("'+name+'")' in source and expression in source,"runtime policy source drift: "+name)
        require(name not in launcher,"launcher silently changes diagnostic policy: "+name)
        if name=="RGDS_P2R_PRIME_MS":
            require(row["alternatives"]==["48","64"] and 'if(!value||!strcmp(value,"32"))return 1024;' in audio
                    and 'if(!strcmp(value,"48"))return 1536;' in audio and 'if(!strcmp(value,"64"))return 2048;' in audio,
                    "prime policy drift")
    require(data["runtime_settings"]=={"new_profile_deadzone":0,"sensitivity":100,"existing_saved_values_preserved":True}
            and "[RGDS_DEADZONE]=0,[RGDS_SENSITIVITY]=100," in settings,"input default drift")
    require("RGDS_P2_EXPERIMENTAL_RETIRED_POOL" not in launcher,"launcher enables retired pool")
    probe=data["gpu_probe"]
    require(probe["name"]=="RGDS_P2_GPU_PROBE" and probe["default"]=="exact" and
            probe["alternatives"]==["flat-rgb","dec-alias","dec-main"] and
            probe["scope"] and probe["physical_status"],"GPU probe contract drift")
    require('getenv("RGDS_P2_GPU_PROBE")' in renderer and
            'if(!probe||!strcmp(probe,"exact"))s.gpu_probe=GPU_PROBE_EXACT;' in renderer and
            'RGDS_P2_GPU_PROBE' not in launcher,"GPU diagnostic must remain explicit opt-in")
    baseline=data["baseline"]
    require(baseline["identity_match"]==(baseline["physical_elf_sha256"]==baseline["archive_elf_sha256"]),"baseline identity misclassified")
    print(f"PASS: {len(rows)} explicit P2 switches, host and isolated donor references, conservative ARM64 profile, pool off by default")
    return data

def archive_identity(archive):
    _,_,sources=expected_members()
    with zipfile.ZipFile(archive) as z:
        check_zip_members(z)
        reviewed={}
        for name,source in sorted(sources.items()):
            payload=z.read(name)
            require(payload==source.read_bytes(),"archive reviewed source mismatch: "+name)
            reviewed[name]=hashlib.sha256(payload).hexdigest()
        for name in (LAUNCHER,ROOT_DIR+"/game.elf"):
            require((z.getinfo(name).external_attr>>16)&0o111==0o111,"non-executable candidate member: "+name)
        elf=hashlib.sha256(z.read(ROOT_DIR+"/game.elf")).hexdigest()
        raw=z.read(ROOT_DIR+"/recipe.json")
        recipe=json.loads(raw)
        require(recipe.get("runtime_sha256")==elf,"recipe/runtime mismatch")
        require(recipe.get("format")==2 and recipe.get("unresolved")==[] and len(recipe.get("ranges",[]))==1179,
                "incomplete v2 recipe")
        reference=recipe.get("reference_contract_sha256","")
        require(re.fullmatch(r"[0-9a-f]{64}",reference),"invalid reference recipe identity")
        return {"elf_sha256":elf,"recipe_sha256":hashlib.sha256(raw).hexdigest(),
                "reference_contract_sha256":reference,"reviewed_sources_sha256":reviewed}

def verify_receipts(data,p,l,commit,archive_sha,identity,audit):
    require(p["source_commit"]==l["source_commit"]==commit,"candidate source mismatch")
    require(p["status"]=="source_only_zip_review_candidate" and l["status"]=="source_only_full_link_verified_unsealed","wrong acceptance level")
    require(p["zip_sha256"]==archive_sha,"candidate ZIP identity mismatch")
    require(all(p[k] is False for k in ("runtime_reconstruction_verified","physical_test","public_release_approved")) and
            all(l[k] is False for k in ("runtime_reconstruction_verified","physical_test","package_approved")),"invalid acceptance claim")
    require(p["audit"]==audit and audit["elf_sha256"]==identity["elf_sha256"],"archive audit/ELF receipt mismatch")
    require(p["reference_contract_sha256"]==identity["reference_contract_sha256"],"reference recipe receipt mismatch")
    require(l["reservations"]==audit["asset_sections"]==1006 and audit["overlay_spans"]==173 and
            audit["recipe_ranges"]==1179 and audit["recipe_format"]==2 and audit["page_size"]==4096,
            "candidate shape drift")
    require(re.fullmatch(r"[0-9a-f]{64}",l["runtime_sha256"]) and l["runtime_sha256"]!=identity["elf_sha256"] and
            type(l["runtime_bytes"]) is int and l["runtime_bytes"]>0,"invalid unsealed link identity")
    require(identity["elf_sha256"]!=data["baseline"]["physical_elf_sha256"],"candidate is same ELF as physical baseline")
    require(identity["elf_sha256"]!=data["baseline"]["archive_elf_sha256"],"candidate is same ELF as archived P1.10")

def candidate(archive,package,link,out):
    data=load_manifest()
    p=json.loads(package.read_text())
    l=json.loads(link.read_text())
    commit=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    identity=archive_identity(archive)
    # Audit the actual archive, never trust an input receipt on its own.
    actual=audit_zip(archive)
    verify_receipts(data,p,l,commit,digest(archive),identity,actual)
    report={"schema":2,"status":"p2_candidate_archive_audited_device_pending","source_commit":commit,
            "feature_manifest_sha256":digest(MANIFEST),"candidate_zip_sha256":p["zip_sha256"],"candidate_elf_sha256":identity["elf_sha256"],
            "candidate_recipe_sha256":identity["recipe_sha256"],"reference_contract_sha256":identity["reference_contract_sha256"],
            "reviewed_sources_sha256":identity["reviewed_sources_sha256"],
            "package_receipt_sha256":digest(package),"link_receipt_sha256":digest(link),
            "unsealed_runtime_sha256":l["runtime_sha256"],"runtime_policies":data["runtime_policies"],
            "runtime_settings":data["runtime_settings"],"build":data["build"],"baseline":data["baseline"],"archive_audit":actual,
            "physical_validation":False,"public_release_approved":False}
    with out.open("x") as receipt:receipt.write(json.dumps(report,indent=2,sort_keys=True)+"\n")
    print("PASS: candidate manifest binds exact source, ELF, ZIP and independent historical baseline")
    print(json.dumps(report,indent=2,sort_keys=True))

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--candidate",nargs=4,type=Path,metavar=("ZIP","PACKAGE","LINK","OUT"))
    a=ap.parse_args()
    if a.candidate:
        candidate(*a.candidate)
    else:
        load_manifest()
