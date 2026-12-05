#!/usr/bin/env python3
"""Local physical prep test. Never upload ROM/cache/save/ELF data.

Run on the RG DS Plus only, with the main game closed. This is a
diagnostic entry point, not the normal BananaOS launcher.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import stat
import sys
import tempfile
import time

HOTFIX_ELF="458d1c01165eb7b9ff88317c46df8916ace9d4f973bcd6e46dfb94b0d2fa502f"
HOTFIX_BLOBS={
    "prep_ui.py":"116fbf344754ff01acc9d489cb2f65e950423b88",
    "prep_view.py":"44b2a73acc2b872473d3338a3607e4b92d27508f",
}

def digest(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream,"sha256").hexdigest()

def git_blob(path):
    data=Path(path).read_bytes()
    return hashlib.sha1(f"blob {len(data)}\0".encode()+data).hexdigest()

def inputs(root,variant):
    rom=root/"baserom.z64"
    elf=root/"game.elf"
    recipe=root/"recipe.json"
    prep=root/"prep"
    for path in (rom,elf,recipe,prep/"prep_ui.py",prep/"prep_view.py"):
        if not path.is_file():raise ValueError(f"missing required input: {path.name}")
    if not os.access(elf,os.X_OK):raise ValueError("game.elf is not executable")
    identity={"elf_sha256":digest(elf),"recipe_sha256":digest(recipe),
              "prep_blobs":{name:git_blob(prep/name) for name in HOTFIX_BLOBS}}
    if json.loads(recipe.read_text())["runtime_sha256"]!=identity["elf_sha256"]:
        raise ValueError("recipe/runtime mismatch")
    if variant=="049977d" and (identity["elf_sha256"]!=HOTFIX_ELF or identity["prep_blobs"]!=HOTFIX_BLOBS):
        raise ValueError("not the exact 049977d hotfix; choose the actual installed variant")
    return identity

def snapshot_main(root):
    # A skipped link/inaccessible directory is not proof of preservation.
    # The diagnostic helper fails closed on non-regular inputs, without
    # touching them. Ordinary Ports launches are unaffected.
    root=Path(root)
    def file_digest(path):
        entry=path.lstat()
        if not stat.S_ISREG(entry.st_mode):
            raise ValueError("cannot certify main input: "+str(path))
        return digest(path)
    def onerror(exc):
        raise exc
    result={"baserom.z64":file_digest(root/"baserom.z64")}
    data=root/"oot-rgds-native"
    try:
        entry=data.lstat()
    except FileNotFoundError:
        return result
    if not stat.S_ISDIR(entry.st_mode):
        raise ValueError("cannot certify main data root: "+str(data))
    for directory,dirs,files in os.walk(data,followlinks=False,onerror=onerror):
        for name in dirs:
            path=Path(directory)/name
            if not stat.S_ISDIR(path.lstat().st_mode):
                raise ValueError("cannot certify main directory: "+str(path))
        for name in files:
            path=Path(directory)/name
            result[str(path.relative_to(root))]=file_digest(path)
    return result

def new_case(root,parent,case):
    root=root.resolve()
    parent=parent.resolve()
    if parent==root or root in parent.parents:
        raise ValueError("evidence directory must be outside the installed game")
    parent.mkdir(parents=True,exist_ok=True)
    session=Path(tempfile.mkdtemp(prefix=case+"-",dir=parent))
    data=session/"oot-rgds-native"
    for sub in ("cache","config","saves","logs"):
        (data/sub).mkdir(parents=True)
    return session,data

def panel_state(stage):
    out={"stage":stage,"monotonic_ns":time.monotonic_ns(),"marker":None,"backlights":{}}
    marker=Path("/run/banana/panel-off")
    try:out["marker"]=marker.read_text()[:255].strip()
    except OSError as exc:out["marker_error"]=str(exc)
    for path in sorted(Path("/sys/class/backlight").glob("*/bl_power")):
        try:out["backlights"][path.parent.name]=path.read_text().strip()
        except OSError as exc:out["backlights"][path.parent.name]=str(exc)
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--installed",type=Path,required=True,help="existing oot-rgds-plus")
    p.add_argument("--output-parent",type=Path,required=True,help="separate local evidence directory")
    p.add_argument("--case",choices=("lower-on","lower-off"),required=True,
                   help="manual initial physical panel observation, not a verified state")
    p.add_argument("--variant",choices=("049977d","candidate"),default="049977d")
    p.add_argument("--prepare-only",action="store_true")
    a=p.parse_args()
    if not Path("/etc/banana/board").exists() or os.environ.get("SDL_VIDEODRIVER")=="dummy":
        p.error("physical BananaOS required; SDL dummy cannot test panel output")
    root=a.installed.resolve(strict=True)
    ident=inputs(root,a.variant)
    before=snapshot_main(root)
    session,data=new_case(root,a.output_parent,a.case)
    cache=data/"cache"
    env=dict(os.environ)
    for k in ("PYTHONPATH","EGL_PLATFORM"):env.pop(k,None)
    env.update(SDL_VIDEODRIVER="offscreen",SDL_BANANA_PANELS="stack",SDL_BANANA_TRACE="1")
    metadata={"variant":a.variant,"requested_case":a.case,"physical_observation_verified":False,
              "identity":ident,"panel_states":[panel_state("before-prep")]}
    prep=[sys.executable,"-sBu",str(root/"prep/prep_ui.py"),
          "--rom",str(root/"baserom.z64"),"--decompressed",str(cache/"baserom-decompressed.z64"),
          "--game",str(root/"game.elf"),"--recipe",str(root/"recipe.json"),
          "--output",str(cache/"external-data.bin"),"--data-dir",str(data),"--quiet-if-valid"]
    game=[str(root/"game.elf"),"--rom",str(cache/"baserom-decompressed.z64"),"--data-dir",str(data)]
    print(f"Local session: {session}",flush=True)
    print("Photograph both physical screens during prep and after the game starts; exit normally.",flush=True)
    print("Do not share the session directory, only launch.log, report.json and photos.",flush=True)
    status=1
    try:
        with (session/"launch.log").open("x",encoding="utf-8") as log:
            print("[prep-probe] "+json.dumps(metadata,sort_keys=True),file=log,flush=True)
            status=subprocess.run(prep,cwd=data,env=env,stdout=log,stderr=subprocess.STDOUT).returncode
            metadata["prep_status"]=status
            metadata["panel_states"].append(panel_state("after-prep-before-game"))
            print("[prep-probe] "+json.dumps(metadata["panel_states"][-1]),file=log,flush=True)
            if status==0 and not a.prepare_only:
                status=subprocess.run(game,cwd=data,env=env,stdout=log,stderr=subprocess.STDOUT).returncode
                metadata["game_status"]=status
                metadata["panel_states"].append(panel_state("after-game-exit"))
                print("[prep-probe] "+json.dumps(metadata["panel_states"][-1]),file=log,flush=True)
            if status==0:
                # Same isolated cache, same inputs. The second prep must
                # verify and reuse; no second game launch is required.
                status=subprocess.run(prep,cwd=data,env=env,stdout=log,stderr=subprocess.STDOUT).returncode
                metadata["warm_prep_status"]=status
    finally:
        after=snapshot_main(root)
        metadata["main_inputs_unchanged"]=before==after
        metadata["changed_main_files"]=sorted(k for k in before.keys()|after.keys() if before.get(k)!=after.get(k))
        metadata["status"]=status
        (session/"report.json").write_text(json.dumps(metadata,indent=2,sort_keys=True)+"\n")
        print(f"Evidence: {session}/launch.log and report.json; main unchanged={before==after}",flush=True)
    return status if metadata["main_inputs_unchanged"] else 1

if __name__=="__main__":
    raise SystemExit(main())
