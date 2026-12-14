#!/usr/bin/env python3
"""Synthetic Git source-only review workspace; no donor or private data."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_workspace_delta import export_delta,git,identity,review_path

def reject(fn):
    try:
        fn()
    except (ValueError,OSError,subprocess.CalledProcessError):
        return
    raise AssertionError("forbidden delta accepted")

def main():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);donor=root/"donor";donor.mkdir()
        git(donor,"init","-q")
        git(donor,"config","user.name","fixture")
        git(donor,"config","user.email","fixture@example.invalid")
        for name,data in (("src/a.c","int a(void){return 1;}\n"),
                          ("port/include/a.h","int a(void);\n"),
                          ("port/src_gen/asset.c","/* synthetic */\n"),
                          ("assets/asset.h","/* synthetic */\n")):
            p=donor/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(data)
        (donor/".gitignore").write_text("local.bin\n")
        git(donor,"add",".");git(donor,"commit","-qm","baseline")
        head=identity(donor,"rev-parse","HEAD");tree=identity(donor,"write-tree")
        (donor/"src/a.c").write_text("int a(void){return 2;}\n")
        (donor/"port/include/a.h").write_text("int a(void);\nint b(void);\n")
        (donor/"local.bin").write_bytes(b"synthetic ignored input")
        status=git(donor,"status","--porcelain","-z")
        paths=["src/a.c","port/include/a.h"]
        def export(out,approved=paths):
            return export_delta(donor,tree,approved,root/out,"a"*40,head)
        reject(lambda:export("missing",paths[:1]))
        reject(lambda:export("duplicate",paths+[paths[0]]))
        reject(lambda:export("extra",paths+["src/other.c"]))
        (donor/"src/new.c").write_text("int new_code;\n")
        reject(lambda:export("untracked"));(donor/"src/new.c").unlink()
        git(donor,"add","src/a.c")
        reject(lambda:export("staged"))
        git(donor,"reset","-q","HEAD","--","src/a.c")
        for p in ("../src/a.c","assets/asset.h","port/src_gen/asset.c","src/private.inc.c",
                  "/src/a.c","src//a.c","src/./a.c"):
            reject(lambda:review_path(p))
        r=export("review")
        patch=(root/"review/reviewed.patch").read_bytes()
        assert r==json.loads((root/"review/receipt.json").read_text())
        assert r["edited_tree"]!=tree and r["patch_sha256"]==hashlib.sha256(patch).hexdigest()
        assert r["approved_paths"]==sorted(paths) and r["public_release_approved"] is False
        assert b"local.bin" not in patch and b"synthetic ignored input" not in patch
        assert git(donor,"status","--porcelain","-z")==status
        assert identity(donor,"write-tree")==tree and identity(donor,"rev-parse","HEAD")==head
        reject(lambda:export("review"))
        # Tracked deletion, mode-only and generated/private edits remain
        # rejected, even when explicitly enumerated.
        p=donor/"src/a.c";data=p.read_bytes();p.unlink()
        reject(lambda:export("deleted"));p.write_bytes(data)
        p.chmod(0o755);reject(lambda:export("mode"));p.chmod(0o644)
        p=donor/"port/src_gen/asset.c";p.write_text("/* changed synthetic */\n")
        reject(lambda:export("generated",paths+["port/src_gen/asset.c"]))
        p.write_text("/* synthetic */\n")
        p=donor/"src/a.c";p.write_bytes(b"int a;\x00")
        reject(lambda:export("binary"));p.write_bytes(data)
        assert sorted(p.name for p in root.iterdir())==["donor","review"]
    print("PASS: reviewed C delta exact tree replay, unchanged source/index, rejected scope and private/generated mutations")

if __name__=="__main__":
    main()
