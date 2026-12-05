#!/usr/bin/env python3
"""Private acceptance of an exact, already built ROM-free ZIP.

Never used during compilation or package generation. Supply the player's
retail ROM only after extracting the audited package into a clean folder.
Exercise the actual packaged first-boot scripts on a Linux host. No
game execution, QEMU, hardware/FPS claim or protected output publication.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

from audit_package import audit_zip, check_zip_members
from native_local_output import new_output

PAYLOAD_LIMIT=256*1024*1024
PY=sys.executable


def digest(p):
    h=hashlib.sha256()
    with p.open("rb") as f:
        for data in iter(lambda:f.read(1024*1024),b""):h.update(data)
    return h.hexdigest()


def acceptance(archive,rom,workspace):
    audit=audit_zip(archive)
    if audit["recipe_format"]!=2 or audit["recipe_ranges"]!=1179:
        raise ValueError("expected complete v2 ROM-free candidate")
    if os.sysconf("SC_PAGESIZE")!=audit["page_size"]:
        raise ValueError("acceptance host page size differs from target")
    if workspace.exists():
        raise ValueError("use a fresh private acceptance workspace")
    workspace.mkdir(mode=0o700)
    with zipfile.ZipFile(archive) as z:
        check_zip_members(z)
        z.extractall(workspace)
    app=workspace/"oot-rgds-plus"
    prep=app/"prep"
    game,recipe=app/"game.elf",app/"recipe.json"
    game.chmod(0o700)
    user_rom=app/"baserom.z64"
    shutil.copyfile(rom,user_rom)
    cache=app/"oot-rgds-native/cache"
    data=cache.parent
    cache.mkdir(parents=True)
    for name in ("saves","config","logs"):(data/name).mkdir()
    normalized,payload=cache/"baserom-decompressed.z64",cache/"external-data.bin"
    if normalized.exists() or payload.exists():
        raise ValueError("clean ZIP unexpectedly contains prepared data")
    # Use only the exact archive's preparation sources; not developer
    # imports. Dummy video prevents a GUI dependency on the CI host.
    env=dict(os.environ,SDL_VIDEODRIVER="dummy",PYTHONNOUSERSITE="1")
    env.pop("PYTHONPATH",None)
    launcher=[PY,"-sB",str(prep/"prep_ui.py"),"--rom",str(user_rom),
              "--decompressed",str(normalized),"--game",str(game),
              "--recipe",str(recipe),"--output",str(payload),
              "--data-dir",str(data),"--non-interactive","--quiet-if-valid"]
    def run(args):
        subprocess.run(args,cwd=workspace,env=env,check=True)
    run(launcher)
    if not normalized.is_file() or not payload.is_file() or not 0<payload.stat().st_size<=PAYLOAD_LIMIT:
        raise ValueError("clean first-run failed to create complete cache")
    original=digest(payload)
    rom_hash=digest(normalized)
    stamp=payload.stat().st_mtime_ns
    # Re-run without the original ROM: valid prepared caches must be
    # reused. The exact packaged UI handles interrupted setup markers.
    user_rom.rename(app/"hidden-for-repeat-test.z64")
    run(launcher)
    if digest(payload)!=original or digest(normalized)!=rom_hash or payload.stat().st_mtime_ns!=stamp:
        raise ValueError("second run rewrote a verified cache")
    (app/"hidden-for-repeat-test.z64").rename(user_rom)

    # Run assertions in a clean process whose import path is strictly the
    # actual packaged prep directory, not the developer source checkout.
    probe=r'''
import hashlib,json,struct,sys
from pathlib import Path
sys.path.insert(0,sys.argv[1])
from prepare_native import prepare,verify_bundle
from native_bundle_format import HEADER,ENTRY
from native_romfree_auth import manifest_bytes
from prep_storage import set_prep_marker,recover_interrupted_prep
prep,game,recipe_file,rom,cache,payload=map(Path,sys.argv[1:])
recipe=json.loads(recipe_file.read_text())
page=4096
assert verify_bundle(payload,recipe,game,page)==(True,"ok")
original=payload.read_bytes()
assert len(original)<256*1024*1024
def reject(candidate):
    probe=cache/"corrupt-test.bin"
    probe.write_bytes(candidate)
    assert not verify_bundle(probe,recipe,game,page)[0]
    probe.unlink()
rows=recipe["ranges"]
base=HEADER.size+len(rows)*ENTRY.size
starts=[]
at=base
for row in rows:
    starts.append(at)
    at+=row["size"]
assert original[at:]==manifest_bytes(recipe)
# Even a forged correct entry hash cannot authorize changed payload or
# changed pointer. Test one of each against the embedded manifest.
def forged(index,offset):
    out=bytearray(original)
    start=starts[index]
    out[start+offset]^=1
    digest=hashlib.sha256(out[start:start+rows[index]["size"]]).digest()
    pos=HEADER.size+index*ENTRY.size+16
    out[pos:pos+32]=digest
    return out
idx=next(i for i,row in enumerate(rows) if not row["rebase"])
reject(forged(idx,0))
idx=next(i for i,row in enumerate(rows) if row["rebase"])
reject(forged(idx,rows[idx]["rebase"][0][0]))
reject(original[:-1])
reject(original+b"\0")
tampered=bytearray(original);tampered[-1]^=1;reject(tampered)
# An interrupted atomic replacement may not damage a previously valid
# cache; stale prep marker and temp files are recovered by actual code.
class Interrupted(RuntimeError):pass
def stop(*args):raise Interrupted()
try:prepare(recipe,game,rom,payload,page,progress_cb=stop,replace=True)
except Interrupted:pass
else:raise AssertionError("interrupted prep did not stop")
assert payload.read_bytes()==original
assert verify_bundle(payload,recipe,game,page)==(True,"ok")
set_prep_marker(cache,True)
assert recover_interrupted_prep(cache)
set_prep_marker(cache,False)
# ROM validation must reject modified retail input before a cache can
# replace the verified one. No mutated ROM or bundle leaves this workspace.
bad=cache/"wrong.rom"
raw=bytearray(rom.read_bytes());raw[-1]^=1;bad.write_bytes(raw)
del raw
try:prepare(recipe,game,bad,payload,page,replace=True)
except ValueError:pass
else:raise AssertionError("modified ROM accepted")
bad.unlink()
assert payload.read_bytes()==original
assert verify_bundle(payload,recipe,game,page)==(True,"ok")
print("PASS: packaged verifier rejects forged data/relocation/manifest/length; interrupted replacement and wrong ROM preserve verified cache")
'''
    run([PY,"-sB","-c",probe,str(prep),str(game),str(recipe),str(normalized),str(cache),str(payload)])
    return {"status":"clean_first_boot_preparation_verified",
            "zip_sha256":digest(archive),"runtime_sha256":digest(game),
            "cache_sha256":original,"ranges":audit["recipe_ranges"],
            "first_run":True,"repeat_cache_reuse":True,
            "corrupted_cache_rejected":True,"wrong_rom_rejected":True,
            "interrupted_replacement_preserved_cache":True,
            "game_executed":False,"physical_test":False,
            "public_release_approved":False}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--zip",type=Path,required=True)
    p.add_argument("--rom",type=Path,required=True)
    p.add_argument("--report",type=Path,required=True)
    a=p.parse_args()
    try:
        os.umask(0o077)
        with tempfile.TemporaryDirectory(prefix="rgds-private-acceptance-") as tmp:
            report=acceptance(a.zip.resolve(),a.rom.resolve(),Path(tmp)/"clean")
        with new_output(a.report) as f:
            f.write(json.dumps(report,sort_keys=True,separators=(",",":")).encode()+b"\n")
        print(json.dumps(report,sort_keys=True))
    except (OSError,ValueError,KeyError,TypeError,subprocess.CalledProcessError) as e:
        p.exit(1,"Clean preparation acceptance rejected: "+str(e)+"\n")


if __name__=="__main__":
    main()
