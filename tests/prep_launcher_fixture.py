#!/usr/bin/env python3
"""Exercise real launcher ordering and helper with isolated host stubs."""
from pathlib import Path
import os
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
script=(root/"tools/run-oot-banana.sh").read_text()
assert script.index("restore_lower_panel before-prepare")<script.index('python3 -sB "$root/prep/prep_ui.py"')
assert script.index("restore_lower_panel after-prepare")>script.index("--quiet-if-valid")
assert script.index("restore_lower_panel after-prepare")<script.index('"$root/game.elf" "$@"')
assert "Ocarina of Time - Prep Test.sh" in script
fn=script[script.index("restore_lower_panel() {"):script.index("printf '[launcher] launch start")]
with tempfile.TemporaryDirectory() as td:
    d=Path(td);helper=d/"one-panel";log=d/"calls"
    helper.write_text('one_panel_dark(){ printf "dark %s\\n" "$1" >> "$CALLS"; return "${DARK_RC:-0}"; }\none_panel_restore(){ printf "restore\\n" >> "$CALLS"; }\n')
    env=dict(os.environ,CALLS=str(log),BANANA_SECOND="1")
    def run(extra,second="1"):
        subprocess.run(["bash","-eu","-c",fn+'\nrestore_lower_panel before-prepare "$1"\nrestore_lower_panel after-prepare "$1"',"fixture",str(helper)],env=dict(env,BANANA_SECOND=second,**extra),check=True)
    run({})
    assert log.read_text()=="dark top\nrestore\ndark top\nrestore\n"
    log.unlink()
    run({},second="0");assert not log.exists()
    run({"DARK_RC":"1"})
    assert log.read_text()=="dark top\nrestore\ndark top\nrestore\n"
    log.unlink();helper.unlink()
    run({});assert not log.exists()
# Exercise the actual diagnostic launcher, not a duplicate of the
# preflight. Unsafe test trees must fail before even opening launch.log.
with tempfile.TemporaryDirectory() as td:
    d=Path(td);ports=d/"ports";ports.mkdir()
    main=ports/"oot-rgds-plus";main.mkdir()
    sentinel=main/"main.sav";sentinel.write_bytes(b"never write")
    launcher=ports/"Ocarina of Time - Prep Test.sh"
    launcher.write_text(script);launcher.chmod(0o755)
    test=ports/"oot-rgds-plus-prep-test"
    def reject():
        r=subprocess.run(["bash",str(launcher)],env=dict(os.environ,SDL_VIDEODRIVER="dummy"),
                         capture_output=True,text=True)
        assert r.returncode==2,(r.returncode,r.stdout,r.stderr)
        assert "[launcher]" in r.stderr,r.stderr
        assert sentinel.read_bytes()==b"never write"
        assert not (test/"oot-rgds-native/logs/launch.log").exists()
    test.symlink_to(main,target_is_directory=True);reject();test.unlink()
    test.mkdir()
    nested=test/"oot-rgds-native/saves";nested.mkdir(parents=True)
    alias=nested/"main.sav"
    alias.symlink_to(sentinel);reject();alias.unlink()
    os.link(sentinel,alias);reject();alias.unlink()
    alias.symlink_to(main/"missing");reject();alias.unlink()
    os.mkfifo(alias);reject();alias.unlink()
    # A valid plain directory reaches the normal missing-runtime
    # error, AFTER creating its own isolated logs. This is not prep.
    r=subprocess.run(["bash",str(launcher)],env=dict(os.environ,SDL_VIDEODRIVER="dummy"),
                     capture_output=True,text=True)
    assert r.returncode==2 and (test/"oot-rgds-native/logs/launch.log").is_file()
    assert sentinel.read_bytes()==b"never write"
print("PASS: same Mario helper order, both handoffs, disabled/missing helper, and fail-closed test path isolation")
