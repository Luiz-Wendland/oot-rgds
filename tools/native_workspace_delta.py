#!/usr/bin/env python3
"""Export an explicitly reviewed donor C/header delta to ignored local build/.

Never writes the real donor index, worktree, tracked patch series or a
remote. Two independent temporary indices prove the patch reproduces the
edited tree. This is a local review artifact, not redistribution approval.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tempfile

from native_workspace import ROOT, ensure_donor, manifest

PREFIXES=("src/","include/","port/src/","port/include/")
BLOCKED={"assets","extracted","baseroms","build","generated","src_gen"}

def require(ok,message):
    if not ok:
        raise ValueError(message)

def git(path,*args,index=None,data=None):
    env=os.environ.copy()
    env.pop("GIT_INDEX_FILE",None)
    if index is not None:
        env["GIT_INDEX_FILE"]=str(index)
    return subprocess.run(["git","-C",str(path),"--literal-pathspecs",*map(str,args)],
                          env=env,input=data,stdout=subprocess.PIPE,check=True).stdout

def identity(path,*args,index=None):
    return git(path,*args,index=index).decode("ascii").strip()

def review_path(path):
    parts=PurePosixPath(path).parts
    require(re.fullmatch(r"[A-Za-z0-9_./-]+",path) and
            str(PurePosixPath(path))==path and
            all(p not in (".","..","/") for p in parts) and
            not any(p.lower() in BLOCKED for p in parts),
            "invalid or generated/private path: "+path)
    require(path.startswith(PREFIXES) and Path(path).suffix in (".c",".h")
            and not path.endswith(".inc.c"),"not a permitted C/header path: "+path)

def names(raw):
    require(not raw or raw.endswith(b"\0"),"malformed Git path list")
    return [x.decode("utf-8") for x in raw.split(b"\0") if x]

def export_delta(donor,baseline,approved,out,source_commit,donor_commit):
    require(re.fullmatch(r"[0-9a-f]{40}",baseline) is not None,"invalid baseline tree")
    require(identity(donor,"rev-parse","HEAD")==donor_commit,"wrong donor HEAD")
    require(identity(donor,"write-tree")==baseline,
            "real donor index changed; keep reviewed edits unstaged")
    require(not git(donor,"ls-files","--others","--exclude-standard","-z"),
            "untracked source files exist")
    require(approved and len(approved)==len(set(approved)),"empty or duplicate review paths")
    for path in approved:
        review_path(path)
    changed=names(git(donor,"diff","--no-renames","--name-only","-z",baseline,"--"))
    require(set(changed)==set(approved) and len(changed)==len(approved),
            "review paths must exactly match all changed donor files")
    require(not git(donor,"diff","--no-renames","--summary",baseline,"--"),
            "creation, deletion, rename or mode change is outside this workflow")
    for name in approved:
        p=donor/name
        row=git(donor,"ls-tree","-z",baseline,"--",name)
        require(row.startswith(b"100644 blob ") or row.startswith(b"100755 blob "),
                "not an existing tracked regular source: "+name)
        require(p.is_file() and p.resolve()==p,"symlink or missing source: "+name)
        require(b"\0" not in p.read_bytes(),"binary source: "+name)
    patch=git(donor,"diff","--no-ext-diff","--no-textconv","--no-renames",
              "--full-index","--binary",baseline,"--",*sorted(approved))
    require(patch and b"GIT binary patch\n" not in patch and b"\nBinary files " not in patch,
            "empty or binary delta")
    with tempfile.TemporaryDirectory(prefix="rgds-delta-") as tmp:
        expected=Path(tmp)/"expected.index"
        replay=Path(tmp)/"replay.index"
        for index in (expected,replay):
            git(donor,"read-tree",baseline,index=index)
        # Independently capture the selected edited worktree into a new
        # index. No user index, branch, HEAD or worktree mutation.
        git(donor,"add","-u","--",*sorted(approved),index=expected)
        edited_tree=identity(donor,"write-tree",index=expected)
        git(donor,"apply","--cached","--check","--whitespace=nowarn","-",index=replay,data=patch)
        git(donor,"apply","--cached","--whitespace=nowarn","-",index=replay,data=patch)
        require(identity(donor,"write-tree",index=replay)==edited_tree and edited_tree!=baseline,
                "delta replay differs from reviewed edit tree")
    require(identity(donor,"write-tree")==baseline and
            identity(donor,"rev-parse","HEAD")==donor_commit,
            "real index or HEAD changed during export")
    require(git(donor,"diff","--no-ext-diff","--no-textconv","--no-renames",
                "--full-index","--binary",baseline,"--",*sorted(approved))==patch,
            "edited source changed during export")
    receipt={"schema":1,"status":"local_review_delta_only","native_commit":source_commit,
             "donor_commit":donor_commit,"baseline_tree":baseline,"edited_tree":edited_tree,
             "approved_paths":sorted(approved),"patch_sha256":hashlib.sha256(patch).hexdigest(),
             "public_release_approved":False}
    out.mkdir(mode=0o700,parents=False,exist_ok=False)
    try:
        for name,data in (("reviewed.patch",patch),
                          ("receipt.json",(json.dumps(receipt,indent=2,sort_keys=True)+"\n").encode())):
            with (out/name).open("xb") as f:
                os.fchmod(f.fileno(),0o600)
                f.write(data)
    except BaseException:
        shutil.rmtree(out)
        raise
    return receipt

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--donor",type=Path,default=ROOT/"donor")
    p.add_argument("--receipt",type=Path,default=ROOT/"build/native-workspace.json")
    p.add_argument("--path",action="append",required=True,help="each explicitly reviewed changed path")
    p.add_argument("--out",type=Path,required=True,help="new directory directly under ignored build/")
    a=p.parse_args()
    donor=a.donor.resolve();out=a.out.resolve();saved_path=a.receipt.resolve()
    try:
        require(out.parent==ROOT/"build" and not out.is_relative_to(donor)
                and not donor.is_relative_to(out),"output must be a new directory directly under build/")
        require(saved_path.is_relative_to(ROOT/"build"),"workspace receipt must remain in build/")
        ensure_donor(donor)
        saved=json.loads(saved_path.read_text())
        baseline=saved["baseline_tree"]
        require(saved==manifest(donor,baseline),"workspace pin or patch inputs changed")
        result=export_delta(donor,baseline,a.path,out,identity(ROOT,"rev-parse","HEAD"),saved["donor_commit"])
    except (ValueError,OSError,KeyError,subprocess.CalledProcessError) as exc:
        p.exit(1,"native reviewed delta: "+str(exc)+"\n")
    print("PASS: local reviewed delta reproduces tree "+result["edited_tree"]+"; no publication")

if __name__=="__main__":
    main()
