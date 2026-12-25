#!/usr/bin/env python3
"""Source-only UI, worker/transaction and actual offscreen GLES tests."""
import argparse
import ctypes as C
import errno
import os
from pathlib import Path
import struct
import sys
import tempfile
import time
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import prep_ui as u
import prep_view as v
from audit_package import prep_closure


def layouts():
    assert len(v.panel_rects(1024,1536,True))==2
    assert len(v.panel_rects(640,960,True))==2
    for w,h,stack in ((1024,1536,True),(640,960,True),(320,480,True),(319,481,True),(640,480,True),(800,480,False)):
        rects=v.panel_rects(w,h,stack)
        assert rects
        for x,y,rw,rh in rects:
            assert x>=0 and y>=0 and x+rw<=w and y+rh<=h
            assert abs(rw/rh-4/3)<0.02
        if len(rects)==2:assert rects[0][1]+rects[0][3]<=rects[1][1]
        r=rects[-1]
        for action,(x,y,bw,bh) in zip(("retry","exit"),v.BUTTONS):
            px=r[0]+(x+bw/2)*r[2]/v.WIDTH
            py=r[1]+(y+bh/2)*r[3]/v.HEIGHT
            assert v.hit_button(px,py,r)==action
        assert v.hit_button(r[0],r[1],r) is None
    assert len(v.panel_rects(640,480,True))==1
    raw=bytearray(64)
    struct.pack_into("=I",raw,0,0x651)
    raw[12]=0;raw[13]=1
    assert u.decode_action(raw,(640,480),(640,480),(0,0,640,480))=="retry"
    raw[13]=0
    assert u.decode_action(raw,(640,480),(640,480),(0,0,640,480)) is None
    raw[12]=1;raw[13]=1
    assert u.decode_action(raw,(640,480),(640,480),(0,0,640,480))=="exit"
    raw=bytearray(64);struct.pack_into("=I",raw,0,0x401);raw[16]=1;raw[17]=1
    struct.pack_into("=ii",raw,20,170,385)
    assert u.decode_action(raw,(640,480),(1280,960),(0,0,1280,960))=="retry"
    raw[17]=0
    assert u.decode_action(raw,(640,480),(1280,960),(0,0,1280,960)) is None
    raw[17]=1
    struct.pack_into("=ii",raw,20,170,200)
    assert u.decode_action(raw,(640,480),(1280,960),(0,0,1280,960)) is None
    raw=bytearray(64);struct.pack_into("=I",raw,0,0x700);struct.pack_into("=ff",raw,24,0.75,0.8)
    assert u.decode_action(raw,(640,480),(640,480),(0,0,640,480))=="exit"
    def fake_readlink(path):
        paths={"/proc/self/fd/7":"/dev/input/event8",
               "/proc/self/fd/9":"/dev/input/event2",
               "/proc/self/fd/11":"/dev/input/event4 (deleted)",
               "/sys/class/input/event8":"../../devices/platform/fe5c0000.i2c/i2c-3/3-0014/input/input8/event8",
               "/sys/class/input/event2":"../../devices/platform/fe5e0000.i2c/i2c-5/5-0014/input/input2/event2"}
        if path not in paths:raise FileNotFoundError(path)
        return paths[path]
    assert u.is_upper_touch(7,fake_readlink)
    assert not u.is_upper_touch(9,fake_readlink)
    assert not u.is_upper_touch(11,fake_readlink)
    assert not u.is_upper_touch(13,fake_readlink)
    assert not u.is_upper_touch(-1,fake_readlink)
    print("PASS: fitted dual/single layouts, exact SDL2 hitboxes and physical upper-touch rejection")


def backlight():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        marker=root/"panel-off"
        device=root/"backlight-lower"
        device.mkdir()
        power=device/"bl_power"
        power.write_bytes(b"4\n")
        assert u.release_panel_policy(marker,root)=="no-marker"
        assert power.read_bytes()==b"4\n"
        # BananaOS after v0.7.0 one_panel_dark ... follow records the dark
        # panel's DRM connector on a second line for bananad; the
        # released backlight still comes from the first line alone.
        for raw in (b"/sys/class/backlight/../bad\n",b"/sys/class/backlight/.\n",
                    b"/sys/class/backlight/backlight-lower\n\n",b"/etc/passwd\n",
                    b"/sys/class/backlight/backlight-lower",b"x"*300,
                    b"/sys/class/backlight/backlight-lower\nDSI-1",
                    b"/sys/class/backlight/backlight-lower\nDSI 1\n",
                    b"/sys/class/backlight/backlight-lower\nDSI/1\n",
                    b"/sys/class/backlight/backlight-lower\nDSI-1\nDSI-2\n",
                    b"/sys/class/backlight/backlight-lower\nHDMI-A-1 extra\n",
                    b"/sys/class/backlight/backlight-lower\n"+b"0"*63+b"\n",
                    b"/sys/class/backlight/"+b"a"*171+b"\n"+b"0"*62+b"\n",
                    b"/sys/class/backlight/backlight-lower\nDSI-1\n\0"):
            marker.write_bytes(raw)
            try:u.release_panel_policy(marker,root)
            except ValueError:pass
            else:raise AssertionError("unsafe marker accepted")
            assert marker.read_bytes()==raw and power.read_bytes()==b"4\n"
        marker.write_bytes(b"/sys/class/backlight/missing\n")
        try:u.release_panel_policy(marker,root)
        except FileNotFoundError:pass
        else:raise AssertionError("missing backlight accepted")
        assert marker.exists() and power.read_bytes()==b"4\n"
        marker.write_bytes(b"/sys/class/backlight/backlight-lower\n")
        assert u.release_panel_policy(marker,root)=="backlight-lower"
        assert not marker.exists() and power.read_bytes()==b"0\n"
        for conn in (b"DSI-1",b"DSI-2",b"HDMI-A-1",b"0"*62):
            power.write_bytes(b"4\n")
            marker.write_bytes(b"/sys/class/backlight/backlight-lower\n"+conn+b"\n")
            assert u.release_panel_policy(marker,root)=="backlight-lower"
            assert not marker.exists() and power.read_bytes()==b"0\n"
        name="a"*170
        (root/name).mkdir()
        long_power=root/name/"bl_power"
        long_power.write_bytes(b"4\n")
        raw=b"/sys/class/backlight/"+name.encode()+b"\n"+b"0"*62+b"\n"
        assert len(raw)==255
        marker.write_bytes(raw)
        assert u.release_panel_policy(marker,root)==name
        assert not marker.exists() and long_power.read_bytes()==b"0\n"
        assert u.release_panel_policy(marker,root)=="no-marker"
    print("PASS: one/two-line markers, matching C bounds, invalid paths untouched")


def zero_copy_environment():
    for inherited in ("","0","1"):
        with patch.dict(os.environ,{"SDL_BANANA_READBACK":inherited,"RGDS_DIAG_READBACK":"0"},clear=True):
            u.protect_zero_copy()
            assert "SDL_BANANA_READBACK" not in os.environ
    with patch.dict(os.environ,{"RGDS_DIAG_READBACK":"1"},clear=True):
        u.protect_zero_copy()
        assert os.environ["SDL_BANANA_READBACK"]=="1"
    print("PASS: readback requires explicit diagnostic opt-in")


def visibility():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        dt=root/"device-tree";sys=root/"backlight";marker=root/"panel-off"
        panel=dt/"dsi@fe060000/panel@0"
        panel.mkdir(parents=True);sys.mkdir()
        lower=dt/"backlight0";upper=dt/"backlight1"
        lower.mkdir();upper.mkdir()
        (lower/"phandle").write_bytes(b"\x00\x00\x00\x02")
        (upper/"phandle").write_bytes(b"\x00\x00\x00\x03")
        link=panel/"backlight"
        link.write_bytes(b"\x00\x00\x00\x02")
        device=sys/"backlight0";device.mkdir()
        other=sys/"backlight1";other.mkdir()
        (other/"bl_power").write_text("0\n")
        (other/"actual_brightness").write_text("666\n")
        power=device/"bl_power";brightness=device/"actual_brightness"
        probe=lambda:u.lower_panel_visible(dt,sys,marker)
        assert probe() is None
        power.write_text("0\n")
        assert probe() is None
        brightness.write_text("666\n")
        assert probe() is True
        brightness.write_text("0\n")
        assert probe() is False
        brightness.write_text("666\n")
        power.write_text("4\n")
        assert probe() is False
        power.write_text("invalid")
        assert probe() is None
        power.write_text("0\n")
        brightness.write_text("-1\n")
        assert probe() is None
        brightness.write_text("666\n")
        marker.write_text("unknown marker")
        assert probe() is False and marker.read_text()=="unknown marker"
        marker.unlink()
        assert probe() is True
        # Ambiguous or broken device-tree identity must not select a cover.
        (upper/"phandle").write_bytes(link.read_bytes())
        assert probe() is None
        (upper/"phandle").write_bytes(b"\x00\x00\x00\x03")
        link.write_bytes(b"\x01")
        assert probe() is None
        link.write_bytes(b"\x00\x00\x00\x09")
        assert probe() is None
        link.unlink()
        assert probe() is None
        assert power.read_text()=="0\n" and brightness.read_text()=="666\n"
    print("PASS: read-only lower-panel identity, on/off/unknown and ambiguous phandle fallback")


def states():
    return {
        "checking":v.State(0,"Verifying reconstructed assets"),
        "decompress":v.State(1,"Decompressing ROM segments",320,1200,"segments"),
        "assets":v.State(2,"Reconstructing and checking assets",640,1000,"blocks"),
        "finalizing":v.State(3,"Saving verified game data",reused=(1,)),
        "ready":v.State(3,"Verified",reused=(1,2),ready=True),
        "missing-rom":v.State(error=("ROM not found","baserom.z64 not found","Place a USA 1.0 ROM in oot-rgds-plus.")),
        "storage-error":v.State(error=("Low disk space","No space left on device.","Free space on the SD card and retry.")),
    }


def snapshots(out):
    # All public labels for first-launch work are English; unknown details
    # are intentionally summarized rather than leaking a worker message.
    assert v.action(states()["checking"])==("Verifying","game data")
    assert v.action(states()["decompress"])==("Decompressing","ROM segments")
    assert v.action(states()["assets"])==("Rebuilding","game assets")
    assert v.action(states()["ready"])==("Ready","Starting game")
    assert v.action(v.State(2,"internal-worker-label"))==("Rebuilding","game data")
    assert all(s.isascii() for pair in v._ACTIONS.values() for s in pair)
    from PIL import Image
    out.mkdir(parents=True,exist_ok=True)
    for name,state in states().items():
        images=v.panels(state,84,5,True,True)
        assert len(images)==2 and all(len(i)==v.WIDTH*v.HEIGHT*4 for i in images)
        both=Image.new("RGBA",(v.WIDTH,v.HEIGHT*2))
        for n,raw in enumerate(images):both.paste(Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),raw),(0,n*v.HEIGHT))
        both.save(out/(name+".png"))
    Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),v.bottom_panel(states()["assets"],84,5,True)).save(out/"single.png")
    assert v.top_panel(states()["checking"],0)!=v.top_panel(states()["assets"],0)
    assert v.top_panel(states()["assets"],0)!=v.top_panel(states()["ready"],0)
    assert v.top_panel(states()["missing-rom"],0)!=v.top_panel(states()["checking"],0)
    assert v.State(2,"",640,1000,"blocks").percent==64
    assert v.State(3,"Saving").percent is None
    assert v.bottom_panel(states()["checking"],84,0)!=v.bottom_panel(states()["checking"],84,1)
    first=v.bottom_panel(states()["assets"],84,0)
    second=v.bottom_panel(states()["assets"],84,1)
    assert first!=second
    # Same logical layout and font as the pinned simplified Mario.
    assert (v.WIDTH,v.HEIGHT)==(320,240) and v.BAR==(28,137,264,13)
    assert v.BUTTONS==((20,170,136,32),(164,170,136,32))
    assert v.width("OCARINA OF TIME",2)<=239
    row=lambda pixels,y:pixels[y*v.WIDTH*4:(y+1)*v.WIDTH*4]
    def pixel(p,x,y):return p[(y*v.WIDTH+x)*4:(y*v.WIDTH+x)*4+4]
    x,y,w,h=v.BAR
    assert all(row(first,j)==row(second,j) for j in range(y,y+h))
    assert pixel(first,x+w*640//1000-1,y)==bytes((*v.GOLD,255))
    assert pixel(first,x+w*640//1000,y)==bytes((*v.TRACK,255))
    # Upper has independent real progress only when lower is dark or unknown.
    upper_a=v.top_panel(states()["assets"],0,84)
    upper_b=v.top_panel(states()["assets"],1,85)
    assert upper_a!=upper_b
    assert all(row(upper_a,j)==row(upper_b,j)==row(first,j) for j in range(y,y+h))
    assert any(row(upper_a,j)!=row(upper_b,j) for j in range(205,209))
    # No displayed time; no checklist or aggregate/fake percentage.
    assert v.top_panel(states()["assets"],0,84)==v.top_panel(states()["assets"],0,999)
    assert first==v.bottom_panel(states()["assets"],999,0)
    assert v.top_panel(states()["checking"],0)!=v.top_panel(states()["checking"],1)
    assert v.top_panel(states()["ready"],0)==v.top_panel(states()["ready"],10)
    assert v.top_panel(states()["missing-rom"])==v.bottom_panel(states()["missing-rom"])
    assert v.panels(states()["assets"],84,0,False)==(upper_a,)
    # The actual dual-panel path is a static cover plus live progress.
    # Compare across different stages, counts and activity, not just a title.
    cover=v.cover_panel()
    assert cover!=upper_a and cover!=first
    assert v.panels(states()["checking"],84,0,True,True)[0]==cover
    assert v.panels(states()["assets"],84,1,True,True)==(cover,second)
    assert v.panels(states()["assets"],84,0,True,False)==(upper_a,first)
    assert v.panels(states()["assets"],84,0,True,None)==(upper_a,first)
    assert v.panels(states()["ready"],84,0,True,True)[0]==v.cover_panel(True)!=cover
    for flag in (True,False,None):
        error=v.panels(states()["missing-rom"],84,0,True,flag)
        assert error[0]==error[1]==v.error_panel(states()["missing-rom"])
    Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),cover).save(out/"upper-cover.png")
    Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),upper_a).save(out/"upper-fallback.png")
    for flag,label in ((False,"off"),(None,"unknown")):
        both=Image.new("RGBA",(v.WIDTH,v.HEIGHT*2))
        for n,raw in enumerate(v.panels(states()["assets"],84,0,True,flag)):
            both.paste(Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),raw),(0,n*v.HEIGHT))
        both.save(out/("fallback-"+label+".png"))
    import re
    from prep_font import WIDTHS,OFFSETS,ALPHA
    header=(Path(__file__).resolve().parents[1]/"port/rgds_menu_font.h").read_text()
    for name,data in (("width",WIDTHS),("offset",OFFSETS),("alpha",ALPHA)):
        body=re.search(r"rgds_menu_"+name+r"\[\d*\]\s*=\s*\{([^}]+)\}",header)[1]
        assert list(data)==list(map(int,re.findall(r"\d+",body)))
    for n,state in states().items():
        Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),v.panels(state,84,5,True,True)[0]).save(out/("upper-"+n+".png"))
        Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),v.bottom_panel(state,84,5)).save(out/("lower-"+n+".png"))
    print("PASS: static cover, live lower progress, off/unknown upper fallback, dual errors and honest progress")


def flow():
    from contextlib import contextmanager
    with tempfile.TemporaryDirectory() as tmp:
        d=Path(tmp)
        args=SimpleNamespace(data_dir=d,output=d/"bundle",decompressed=d/"rom-cache",
            game=d/"game",recipe=d/"recipe",rom=d/"baserom",quiet_if_valid=True)
        args.rom.write_bytes(b"fixture")
        recipe={"format":1,"ranges":[{"size":4}]}
        calls=[]
        @contextmanager
        def output(path,replace=False):
            calls.append("write-enter")
            with path.open("wb") as f:yield f
            calls.append("write-committed")
        def norm(raw,progress_cb):
            calls.append("normalize")
            progress_cb(1,2);progress_cb(2,2)
            return b"normalized"
        def prepare(recipe,game,rom,dest,page_size,progress_cb,replace):
            calls.append("reconstruct")
            progress_cb(1,2,"a");progress_cb(2,2,"b")
            assert p.snapshot().step==3 and not p.snapshot().ready
            calls.append("bundle-committed")
        for rok,bok in ((False,False),(True,False),(False,True),(True,True)):
            p=u.Progress();calls.clear()
            with patch.object(u,"check_dependencies",return_value=recipe),patch.object(u,"migrate_legacy_layout",return_value=[]),patch.object(u,"sync_saves_and_rotate_backups"),patch.object(u,"recover_interrupted_prep",return_value=True),patch.object(u,"verify_decompressed_rom",return_value=(rok,"fixture")),patch.object(u,"verify_bundle",return_value=(bok,"fixture")),patch.object(u,"check_free_space"),patch.object(u,"inspect_rom"),patch.object(u,"set_prep_marker",side_effect=lambda path,active:calls.append(("marker",active))),patch.object(u,"normalize_rom",side_effect=norm),patch.object(u,"new_output",side_effect=output),patch.object(u,"prepare_native_bundle",side_effect=prepare):
                assert u._run_once(args,p)==(rok and bok)
            assert p.snapshot().ready and p.snapshot().reused==tuple(i for i,ok in ((1,rok),(2,bok)) if ok)
            assert ("normalize" in calls)==(not rok)
            assert ("reconstruct" in calls)==(not bok)
            assert calls[-1]==("marker",False)
            assert p.needs_ui.is_set()==(not(rok and bok))
        p=u.Progress();calls.clear()
        with patch.object(u,"check_dependencies",return_value=recipe),patch.object(u,"migrate_legacy_layout",return_value=[]),patch.object(u,"sync_saves_and_rotate_backups"),patch.object(u,"recover_interrupted_prep",return_value=False),patch.object(u,"verify_decompressed_rom",return_value=(True,"ok")),patch.object(u,"verify_bundle",return_value=(False,"bad")),patch.object(u,"check_free_space"),patch.object(u,"set_prep_marker",side_effect=lambda path,active:calls.append(active)),patch.object(u,"prepare_native_bundle",side_effect=OSError(errno.ENOSPC,"fixture")):
            try:u._run_once(args,p)
            except OSError as exc:assert u.error_details(exc)[1][0]=="Low disk space"
            else:raise AssertionError("expected failure")
        assert calls==[True,False] and not p.snapshot().ready
        assert {"prep_view.py","prep_font.py"}<=set(prep_closure())
    # Main thread still ticks while a worker does an indeterminate operation.
    class FakeUI:
        ctx=False
        exit_requested=False
        def __init__(self):self.frames=[];self.opens=0;self.ctx=False
        def ensure_open(self):self.opens+=1;self.ctx=True
        def draw(self,state,elapsed,activity):self.frames.append((state.step,state.ready,activity))
        def events(self):pass
    ui=FakeUI();p=u.Progress()
    def work(args,progress):
        progress.update(2,"Slow synthetic operation")
        progress.needs_ui.set()
        time.sleep(0.65)
        progress.update(3,"Done",ready=True)
        return False
    with patch.object(u,"_run_once",side_effect=work):
        assert u.run_attempt(SimpleNamespace(quiet_if_valid=True),ui,p)==0
    assert len({a for step,ready,a in ui.frames if step==2 and not ready})>=2
    # Slow successful verification must not open the first-time UI.
    def cached_work(args,progress):
        progress.update(0,"Verifying existing assets")
        time.sleep(0.75)
        progress.update(3,"Verified existing game data",ready=True,reused=(1,2))
        return True
    cached_ui=FakeUI()
    with patch.object(u,"_run_once",side_effect=cached_work):
        assert u.run_attempt(SimpleNamespace(quiet_if_valid=True),cached_ui,u.Progress())==0
    assert cached_ui.opens==0 and not cached_ui.frames
    print("PASS: four cache states, interruption cleanup, failed publication, responsive worker and silent slow cache-hit launch")


def gles():
    from PIL import Image
    for size,stack in (((640,480),False),((640,960),True),((1024,1536),True)):
        ui=u.StatusScreen("offscreen",desktop=True,desktop_size=size,desktop_stack=stack)
        ui.ensure_open()
        assert ui.ctx and ui.blitter
        try:
            ui.dimensions()
            w,h=ui.drawable
            assert (w,h)==size and len(ui.rects)==(2 if stack else 1)
            gl=ui.gl
            read=u.bind(gl,"glReadPixels",None,[C.c_int,C.c_int,C.c_int,C.c_int,C.c_uint,C.c_uint,C.c_void_p])
            for n,name in enumerate(("checking","assets","ready","missing-rom")):
                state=states()[name]
                images=v.panels(state,84,n,stack,True if stack else None)
                ui.blitter.draw(h,ui.rects,images)
                expected=Image.new("RGBA",(w,h))
                for rect,data in zip(ui.rects,images):
                    x,y,rw,rh=rect
                    panel=Image.frombytes("RGBA",(v.WIDTH,v.HEIGHT),data)
                    expected.paste(panel.resize((rw,rh),Image.Resampling.NEAREST),(x,y))
                buf=(C.c_ubyte*(w*h*4))()
                read(0,0,w,h,0x1908,0x1401,buf)
                raw=bytes(buf)
                assert b"".join(raw[y*w*4:(y+1)*w*4] for y in range(h-1,-1,-1))==expected.tobytes(),(size,name)
                ui.sdl.SDL_GL_SwapWindow(ui.win)
            if stack:
                # Actual GLES swaps, with only the firmware side mocked.
                # A simulated late marker is rechecked on the first
                # swap once; subsequent busy/ready frames do not force power.
                ui.desktop=False
                with patch.object(u,"release_panel_policy",side_effect=["no-marker","backlight-lower"]) as policy, \
                     patch.object(u,"lower_panel_visible",side_effect=[None,True,False,None]) as probe:
                    ui.try_panel_policy("context-open")
                    state=states()["assets"]
                    # The same worker state/activity must repaint on a
                    # visibility change, even after the first-swap recheck.
                    ui.draw(state,85,0)
                    assert ui.blitter.previous==list(v.panels(state,85,0,True,None))
                    ui.draw(state,85,0)
                    assert ui.blitter.previous==list(v.panels(state,85,0,True,True))
                    ui.draw(state,85,0)
                    assert probe.call_count==2
                    ui.last_panel_probe=None
                    ui.draw(state,85,0)
                    assert ui.blitter.previous==list(v.panels(state,85,0,True,False))
                    ui.last_panel_probe=None
                    ui.draw(state,85,0)
                    assert ui.blitter.previous==list(v.panels(state,85,0,True,None))
                    assert probe.call_count==4 and policy.call_count==2 and ui.first_swap_done
                ui.desktop=True
            print(f"PASS: actual GLES3 {w}x{h} {len(ui.rects)} panels, four successive frames byte-exact, bounded first-swap policy recheck")
        finally:ui.close()


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--snapshots",type=Path,required=True)
    p.add_argument("--gles",action="store_true")
    a=p.parse_args()
    layouts();backlight();zero_copy_environment();visibility();snapshots(a.snapshots);flow()
    if a.gles:gles()
