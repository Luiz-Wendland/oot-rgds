#!/usr/bin/env python3
"""Host tests for isolation/identity; not physical device evidence."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import prep_device_probe as p

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)/"installed"
    (root/"prep").mkdir(parents=True)
    (root/"oot-rgds-native/saves").mkdir(parents=True)
    (root/"baserom.z64").write_bytes(b"synthetic input")
    (root/"game.elf").write_bytes(b"synthetic runtime")
    (root/"game.elf").chmod(0o700)
    (root/"recipe.json").write_text(json.dumps({"runtime_sha256":p.digest(root/"game.elf")}))
    for name in p.HOTFIX_BLOBS:(root/"prep"/name).write_text("pass\n")
    (root/"oot-rgds-native/saves/test.sav").write_bytes(b"synthetic save")
    original=p.snapshot_main(root)
    assert p.inputs(root,"candidate")["elf_sha256"]==p.digest(root/"game.elf")
    try:p.inputs(root,"049977d")
    except ValueError:pass
    else:raise AssertionError("incorrect hotfix accepted")
    for parent in (root,root/"nested"):
        try:p.new_case(root,parent,"lower-off")
        except ValueError:pass
        else:raise AssertionError("in-installation test root accepted")
    # Resolved symlink into the installation must also be rejected.
    alias=Path(tmp)/"alias";alias.symlink_to(root,target_is_directory=True)
    try:p.new_case(root,alias/"nested","lower-on")
    except ValueError:pass
    else:raise AssertionError("symlink escape accepted")
    a,d=p.new_case(root,Path(tmp)/"evidence","lower-on")
    b,e=p.new_case(root,Path(tmp)/"evidence","lower-off")
    assert a!=b and d.name==e.name=="oot-rgds-native"
    assert not list((d/"cache").iterdir()) and not list((e/"cache").iterdir())
    (d/"cache/new.bin").write_bytes(b"synthetic output")
    assert p.snapshot_main(root)==original
    # Previously these could be omitted from the manifest and yield a
    # false 'unchanged' receipt. Fail closed rather than follow aliases.
    link=root/"oot-rgds-native/saves/linked.sav"
    link.symlink_to(root/"baserom.z64")
    try:p.snapshot_main(root)
    except ValueError:pass
    else:raise AssertionError("linked main file silently skipped")
    link.unlink()
    link.symlink_to(root/"prep",target_is_directory=True)
    try:p.snapshot_main(root)
    except ValueError:pass
    else:raise AssertionError("linked main directory silently skipped")
    link.unlink()
    assert p.snapshot_main(root)==original
    assert p.git_blob(root/"prep/prep_ui.py")==hashlib.sha1(b"blob 5\0pass\n").hexdigest()
print("PASS: pinned identity, fresh isolated cold cases, symlink containment, main inputs unchanged")
