#!/usr/bin/env python3
"""Create/verify an isolated Ports entry; no physical result inferred.
Run setup with the game closed. Copy only the user's own ROM locally.
Never upload the isolated directory, ROM, save files, or cache.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
from prep_device_probe import snapshot_main,digest

MAIN="oot-rgds-plus"
TEST="oot-rgds-plus-prep-test"
ENTRY="Ocarina of Time - Prep Test.sh"
LAUNCHER="Ocarina of Time.sh"

def setup(ports,candidate):
    ports=ports.resolve(strict=True);candidate=candidate.resolve(strict=True)
    main=ports/MAIN;dest=ports/TEST;entry=ports/ENTRY
    if not main.is_dir() or main.is_symlink():raise ValueError("main installation missing or symlinked")
    if dest.exists() or dest.is_symlink() or entry.exists() or entry.is_symlink():
        raise ValueError("test already exists; keep it for the warm launch")
    if candidate==ports or ports in candidate.parents or candidate in ports.parents:
        raise ValueError("unpack candidate in a separate directory")
    source=candidate/MAIN
    # Refuse symlink inputs and clone only reviewed code/recipe and
    # a separate copy of the user's ROM; never copy existing data.
    if not source.is_dir() or source.is_symlink():raise ValueError("candidate root missing")
    prep=source/"prep"
    if not prep.is_dir() or prep.is_symlink():raise ValueError("candidate prep directory missing")
    required=[source/"game.elf",source/"recipe.json",source/"THIRD_PARTY_NOTICES.md",
              candidate/LAUNCHER,main/"baserom.z64"]
    scripts=sorted(prep.glob("*.py"))
    if not scripts or not all((prep/x).is_file() for x in ("prep_ui.py","prep_view.py","prep_font.py")):
        raise ValueError("new prep layout required")
    if any(not x.is_file() or x.is_symlink() for x in required+scripts):
        raise ValueError("missing/non-regular/symlinked input")
    if "Ocarina of Time - Prep Test.sh" not in (candidate/LAUNCHER).read_text():
        raise ValueError("candidate launcher lacks fixed test entry")
    if json.loads((source/"recipe.json").read_text())["runtime_sha256"]!=digest(source/"game.elf"):
        raise ValueError("recipe/runtime mismatch")
    before=snapshot_main(main)
    dest.mkdir(mode=0o700)
    (dest/"prep").mkdir(mode=0o700)
    for x in required[:3]:shutil.copy2(x,dest/x.name)
    for x in scripts:shutil.copy2(x,dest/"prep"/x.name)
    shutil.copy2(main/"baserom.z64",dest/"baserom.z64")
    # No main data directory is copied; the real Ports launcher creates
    # the empty cache/saves/config/logs itself.
    if snapshot_main(main)!=before:raise ValueError("main changed during setup")
    (dest/"probe-before.json").write_text(json.dumps(before,sort_keys=True))
    shutil.copy2(candidate/LAUNCHER,entry);entry.chmod(0o755)
    return entry

def report(ports):
    ports=ports.resolve(strict=True);main=ports/MAIN;dest=ports/TEST
    if main.is_symlink() or dest.is_symlink():raise ValueError("symlinked root")
    if not dest.is_dir():raise ValueError("test installation missing")
    if any(x.is_symlink() for x in (dest/"oot-rgds-native",dest/"oot-rgds-native/logs",dest/"probe-before.json",dest/"probe-report.json")):
        raise ValueError("symlinked test evidence")
    before=json.loads((dest/"probe-before.json").read_text())
    after=snapshot_main(main)
    logdir=dest/"oot-rgds-native/logs"
    lines=[]
    for name in ("launch.log.3","launch.log.2","launch.log.1","launch.log"):
        file=logdir/name
        if file.is_file():lines.extend(file.read_text(errors="replace").splitlines())
    sessions=[]
    for line in lines:
        if line.startswith("[launcher] launch start mode="):sessions.append([])
        if sessions:sessions[-1].append(line)
    def ordered(s,*needles):
        pos=0
        for needle in needles:
            match=next((i for i in range(pos,len(s)) if needle in s[i]),None)
            if match is None:return False
            pos=match+1
        return True
    cold=[i for i,s in enumerate(sessions) if ordered(s,
          "[launcher] launch start mode="+TEST,
          "[prep-ui] reconstruction committed; launching game",
          "[launcher] preparation complete; starting game","[launcher] exit=0")
          and any("[prep-ui] first swap completed:" in l for l in s)]
    warm=[i for i,s in enumerate(sessions) if ordered(s,
          "[launcher] launch start mode="+TEST,
          "[prep-ui] cache valid; launching without reconstruction",
          "[launcher] preparation complete; starting game","[launcher] exit=0")
          and not any("[prep-ui] first swap completed:" in l or "reconstruction committed; launching game" in l for l in s)]
    result={"main_unchanged":before==after,"changed_main_files":sorted(k for k in before.keys()|after.keys() if before.get(k)!=after.get(k)),
        "cold_reconstruction_and_handoff":bool(cold),
        "warm_cache_skip_and_handoff":any(w>c for c in cold for w in warm),
        "physical_panels_verified":False,"photos_required":True,
        "note":"Log-only gate. Manually confirm both physical panels, cold progress and warm launch."}
    (dest/"probe-report.json").write_text(json.dumps(result,indent=2,sort_keys=True)+"\n")
    print(json.dumps(result,indent=2,sort_keys=True))
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=("setup","report"))
    p.add_argument("--ports",required=True,type=Path)
    p.add_argument("--candidate",type=Path,help="separate unpacked candidate ZIP directory")
    a=p.parse_args()
    if a.action=="setup":
        if not a.candidate:p.error("--candidate required")
        print("New Ports entry:",setup(a.ports,a.candidate))
        print("Launch with lower panel initially off, photograph both panels, exit, then launch again.")
    else:
        r=report(a.ports)
        return 0 if all(r[k] for k in ("main_unchanged","cold_reconstruction_and_handoff","warm_cache_skip_and_handoff")) else 1
    return 0

if __name__=="__main__":sys.exit(main())
