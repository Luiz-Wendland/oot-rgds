#!/usr/bin/env python3
import json
from pathlib import Path
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import prep_ports_probe as p
from prep_device_probe import digest,snapshot_main
with tempfile.TemporaryDirectory() as td:
    root=Path(td);ports=root/"ports";main=ports/p.MAIN;source=root/"candidate";candidate=source/p.MAIN
    (main/"oot-rgds-native/saves").mkdir(parents=True)
    (main/"oot-rgds-native/saves/test.sav").write_bytes(b"synthetic save")
    (main/"baserom.z64").write_bytes(b"synthetic ROM")
    (candidate/"prep").mkdir(parents=True)
    (candidate/"game.elf").write_bytes(b"synthetic game")
    (candidate/"recipe.json").write_text(json.dumps({"runtime_sha256":digest(candidate/"game.elf")}))
    (candidate/"THIRD_PARTY_NOTICES.md").write_text("fixture")
    (source/p.LAUNCHER).write_text("#!/bin/bash\n# "+p.ENTRY+"\n")
    for name in ("prep_ui.py","prep_view.py","prep_font.py"):(candidate/"prep"/name).write_text("pass\n")
    before=snapshot_main(main)
    entry=p.setup(ports,source);dest=ports/p.TEST
    assert entry.is_file() and not (dest/"oot-rgds-native").exists()
    assert (dest/"baserom.z64").read_bytes()==(main/"baserom.z64").read_bytes()
    assert (dest/"baserom.z64").stat().st_ino!=(main/"baserom.z64").stat().st_ino
    try:p.setup(ports,source)
    except ValueError:pass
    else:raise AssertionError("test overwritten")
    logs=dest/"oot-rgds-native/logs";logs.mkdir(parents=True)
    prefix="[launcher] launch start mode="+p.TEST+"\n"
    end="[launcher] preparation complete; starting game\n[launcher] exit=0\n"
    cold=prefix+"[prep-ui] first swap completed: panels=2\n[prep-ui] reconstruction committed; launching game\n"+end
    warm=prefix+"[prep-ui] cache valid; launching without reconstruction\n"+end
    file=logs/"launch.log"
    file.write_text(warm+cold)
    assert not p.report(ports)["warm_cache_skip_and_handoff"]
    file.write_text(cold+warm.replace("[launcher] exit=0","[launcher] exit=1"))
    assert not p.report(ports)["warm_cache_skip_and_handoff"]
    file.write_text(cold+warm)
    result=p.report(ports)
    assert result["main_unchanged"] and result["cold_reconstruction_and_handoff"] and result["warm_cache_skip_and_handoff"]
    assert not result["physical_panels_verified"] and snapshot_main(main)==before
print("PASS: isolated Ports entry, distinct ROM inode, empty data root, no overwrite, cold/warm log gate")
