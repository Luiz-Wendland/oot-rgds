#!/usr/bin/env python3
"""Exercise real launcher ordering and helper with isolated host stubs."""
from pathlib import Path
import os
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
script=(root/"tools/run-oot-banana.sh").read_text()
assert script.index("restore_lower_panel before-prepare")<script.index('python3 -sB "$root/prep/prep_ui.py"')
assert "restore_lower_panel after-prepare" not in script
assert "if [[ -e /run/banana/panel-off ]]; then\n        restore_lower_panel" in script
assert "Ocarina of Time - Prep Test.sh" in script
marker_fn=script[script.index("panel_marker_valid() {"):script.index("printf '[launcher] launch start")]
with tempfile.TemporaryDirectory(prefix="launcher fixture with spaces ") as td:
    marker=Path(td)/"panel marker"
    def marker_ok(raw,expected):
        marker.write_bytes(raw)
        result=subprocess.run(["bash","-eu","-c",marker_fn+'\npanel_marker_valid "$1"',"fixture",str(marker)],
                              capture_output=True)
        assert (result.returncode==0)==(expected==0),result.stderr
    marker_ok(b"/sys/class/backlight/backlight-lower\n",0)
    marker_ok(b"/sys/class/backlight/backlight-lower\nDSI-1\n",0)
    marker_ok(b"/sys/class/backlight/backlight-lower\nDSI-1\nextra\n",1)
    marker_ok(b"/sys/class/backlight/../escape\n",1)
    marker_ok(b"/sys/class/backlight/backlight-lower\nDSI/1\n",1)
    marker_ok(b"/sys/class/backlight/backlight-lower",1)
    marker.unlink()
    marker.mkdir()  # open succeeds even as root; reading a directory raises IsADirectoryError.
    result=subprocess.run(["bash","-eu","-c",marker_fn+'\npanel_marker_valid "$1"',"fixture",str(marker)],
                          capture_output=True)
    assert result.returncode!=0,result.stderr
fn=script[script.index("restore_lower_panel() {"):script.index("printf '[launcher] launch start")]
with tempfile.TemporaryDirectory() as td:
    d=Path(td);helper=d/"one-panel";log=d/"calls";power=d/"bl_power"
    helper.write_text('one_panel_dark(){ printf "dark %s <%s>\\n" "$1" "$2" >> "$CALLS"; printf "4\\n" > "$POWER"; if [ "$2" = follow ]; then printf "follow\\n" >> "$CALLS"; fi; return "${DARK_RC:-0}"; }\none_panel_restore(){ printf "restore\\n" >> "$CALLS"; printf "0\\n" > "$POWER"; }\n')
    env=dict(os.environ,CALLS=str(log),POWER=str(power),BANANA_SECOND="1")
    def run(extra,second="1"):
        result=subprocess.run(["bash","-eu","-c",fn+'\nrestore_lower_panel before-prepare "$1"',"fixture",str(helper)],env=dict(env,BANANA_SECOND=second,**extra),capture_output=True,text=True)
        assert result.returncode==0,(result.returncode,result.stdout,result.stderr)
        assert not result.stderr,result.stderr
        assert power.read_text()=="0\n",power.read_text()
    run({})
    assert log.read_text()=="dark top <>\nrestore\n"
    log.unlink()
    run({},second="0");assert not log.exists()
    run({"DARK_RC":"1"})
    assert log.read_text()=="dark top <>\nrestore\n"
    log.unlink();helper.unlink()
    run({});assert not log.exists()
# Exercise the actual diagnostic launcher, not a duplicate of the
# preflight. Unsafe test trees must fail before even opening launch.log.
with tempfile.TemporaryDirectory() as td:
    d=Path(td);ports=d/"ports with spaces";ports.mkdir()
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
with tempfile.TemporaryDirectory() as td:
    d=Path(td)
    (d/"available_governors").write_text("performance simple_ondemand\n")
    (d/"prep").mkdir()
    (d/"prep/prep_storage.py").write_text(
        'import sys\nassert sys.argv[1]=="--sync-saves"\n'
        'with open("events","a") as f: f.write("sync\\n")\n')
    child=d/"game.elf"
    child.write_text("""#!/usr/bin/env bash
set -eu
[[ $(cat governor) == simple_ondemand ]]
trap 'echo flush >> events; exit 0' TERM INT HUP
kill -s "$TEST_SIGNAL" 0
exit 42
""")
    child.chmod(0o755)
    tail=script[script.index("original=\nrestore_gpu"):]
    for sig,status in (("TERM",143),("INT",130),("HUP",129)):
        (d/"governor").write_text("performance\n")
        (d/"events").write_text("")
        proc=subprocess.run(["bash","-eu","-c",tail],cwd=d,start_new_session=True,
            env=dict(os.environ,root=td,data=td,gpu=td,rom="unused",TEST_SIGNAL=sig),timeout=5)
        assert proc.returncode==status,(sig,proc.returncode)
        assert (d/"events").read_text()=="flush\nsync\n"
        assert (d/"governor").read_text()=="performance\n"
    child.write_text("#!/usr/bin/env bash\nexit 0\n")
    (d/"prep/prep_storage.py").write_text("raise SystemExit(1)\n")
    proc=subprocess.run(["bash","-eu","-c",tail],cwd=d,start_new_session=True,
        env=dict(os.environ,root=td,data=td,gpu=td,rom="unused"),timeout=5,capture_output=True)
    assert proc.returncode==1 and b"save backup sync failed" in proc.stderr
    assert (d/"governor").read_text()=="performance\n"
def trace_case(marker_kind,inherited,expected,child_value):
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);ports=d/"ports with spaces";rootdir=ports/"oot-rgds-plus"
        (rootdir/"prep").mkdir(parents=True)
        launcher=ports/"Ocarina of Time.sh"
        launcher.write_text(script);launcher.chmod(0o755)
        (rootdir/"recipe.json").write_text("{}")
        (rootdir/"prep/prep_ui.py").write_text("pass\n")
        (rootdir/"prep/prep_storage.py").write_text("pass\n")
        child=rootdir/"game.elf"
        child.write_text(
            '#!/usr/bin/env bash\n'
            'printf "[fixture-game] input_trace=%s\\n" "${RGDS_INPUT_TRACE-unset}"\n')
        child.chmod(0o755)
        marker=rootdir/".rgds-input-trace"
        if marker_kind=="empty":
            marker.touch()
        elif marker_kind=="nonempty":
            marker.write_text("not empty")
        elif marker_kind=="symlink":
            target=rootdir/"empty-target";target.touch();marker.symlink_to(target)
        env=dict(os.environ,SDL_VIDEODRIVER="dummy")
        env.pop("RGDS_INPUT_TRACE",None)
        if inherited is not None:env["RGDS_INPUT_TRACE"]=inherited
        result=subprocess.run(["bash",str(launcher)],cwd=d,env=env,
                              capture_output=True,text=True)
        assert result.returncode==0,(result.returncode,result.stdout,result.stderr)
        log=(rootdir/"oot-rgds-native/logs/launch.log").read_text()
        assert f"[launcher] input_trace={expected}\n" in log,log
        assert f"[fixture-game] input_trace={child_value}\n" in log,log
trace_case("absent",None,0,"unset")
trace_case("empty","0",1,"1")
trace_case("symlink","0",0,"0")
trace_case("nonempty","0",0,"0")
trace_case("absent","1",1,"1")
print("PASS: single panel handoff, isolated paths, trace opt-in and group shutdown with simulated flush, sync and governor restore")
