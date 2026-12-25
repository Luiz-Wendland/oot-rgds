#!/usr/bin/env python3
"""Receipt/identity gate with synthetic payload, no actual ROM or ELF."""
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import stat
import sys
import tempfile
import zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from audit_package import expected_members,ROOT_DIR,LAUNCHER
from p2_candidate_gate import archive_identity,verify_receipts,load_manifest,digest,check_p6_defaults

def reject(fn):
    try:fn()
    except ValueError:return
    raise AssertionError("invalid candidate accepted")

data=load_manifest()
root=Path(__file__).resolve().parents[1]
vertices=(root/"port/rgds_replay_vertices.h").read_text()
renderer=(root/"port/gfx_rgds_gles.c").read_text()
native=(root/"Makefile.native").read_text()
launcher=(root/"tools/run-oot-banana.sh").read_text()
check_p6_defaults(vertices,renderer,native,launcher)
reject(lambda:check_p6_defaults(vertices.replace("#define RGDS_P6_VERTEX_PACK 0","#define RGDS_P6_VERTEX_PACK 1"),renderer,native,launcher))
reject(lambda:check_p6_defaults(vertices,renderer.replace('rec.census_enabled=census&&strcmp(census,"1")==0;','rec.census_enabled=1;'),native,launcher))
reject(lambda:check_p6_defaults(vertices,renderer,native+"\nHOST_FLAGS += -DRGDS_P6_VERTEX_PACK=1\n",launcher))
reject(lambda:check_p6_defaults(vertices,renderer,native,launcher+"\nexport RGDS_P6_BATCH_CENSUS=1\n"))
files,_,sources=expected_members()
elf=b"synthetic runtime, not a player"
sha=hashlib.sha256(elf).hexdigest()
recipe={"format":2,"runtime_sha256":sha,"reference_contract_sha256":"b"*64,
        "ranges":[{} for _ in range(1179)],"unresolved":[]}
with tempfile.TemporaryDirectory() as td:
    path=Path(td)/"candidate.zip"
    def build(alter=None,noexec=False,recipe_change=None):
        with zipfile.ZipFile(path,"w") as z:
            for name in sorted(files):
                i=zipfile.ZipInfo(name);i.create_system=3
                mode=0o755 if name in (LAUNCHER,ROOT_DIR+"/game.elf") and not noexec else 0o644
                i.external_attr=(stat.S_IFREG|mode)<<16
                if name in sources:
                    payload=sources[name].read_bytes()
                    if name==alter:payload=bytes([payload[0]^1])+payload[1:]
                elif name.endswith("/game.elf"):payload=elf
                else:
                    rec=deepcopy(recipe)
                    if recipe_change:rec.update(recipe_change)
                    payload=json.dumps(rec).encode()
                z.writestr(i,payload)
    build()
    identity=archive_identity(path)
    assert identity["elf_sha256"]==sha and len(identity["reviewed_sources_sha256"])==len(sources)
    audit={"elf_sha256":sha,"asset_sections":1006,"overlay_spans":173,"recipe_ranges":1179,"recipe_format":2,"page_size":4096}
    commit="a"*40
    p={"source_commit":commit,"status":"source_only_zip_review_candidate","zip_sha256":digest(path),
       "audit":audit,"reference_contract_sha256":"b"*64,"runtime_reconstruction_verified":False,
       "physical_test":False,"public_release_approved":False}
    l={"source_commit":commit,"status":"source_only_full_link_verified_unsealed","runtime_sha256":"c"*64,
       "runtime_bytes":123,"reservations":1006,"runtime_reconstruction_verified":False,"physical_test":False,"package_approved":False}
    verify_receipts(data,p,l,commit,digest(path),identity,audit)
    for key,val in (("physical_test",0),("public_release_approved",True),("source_commit","d"*40),
                    ("zip_sha256","0"*64),("reference_contract_sha256","0"*64),("audit",dict(audit,overlay_spans=172))):
        bad=dict(p);bad[key]=val
        reject(lambda:verify_receipts(data,bad,l,commit,digest(path),identity,audit))
    for key,val in (("package_approved",True),("physical_test",None),("reservations",1005),
                    ("runtime_sha256",sha),("runtime_bytes",0)):
        bad=dict(l);bad[key]=val
        reject(lambda:verify_receipts(data,p,bad,commit,digest(path),identity,audit))
    build(alter=LAUNCHER);reject(lambda:archive_identity(path))
    build(noexec=True);reject(lambda:archive_identity(path))
    build(recipe_change={"runtime_sha256":"0"*64});reject(lambda:archive_identity(path))
    build(recipe_change={"ranges":[]});reject(lambda:archive_identity(path))
print("PASS: candidate identity, exact reviewed source, executable bits, recipe/ELF binding and forged acceptance receipts")
