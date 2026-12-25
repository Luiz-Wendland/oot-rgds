#!/usr/bin/env python3
"""First-run setup: worker owns cache preparation; main thread owns SDL/GLES."""
import argparse
import concurrent.futures
import ctypes as C
import errno
import fcntl
import os
import re
from pathlib import Path
import struct
import sys
import threading
import time

from native_local_output import new_output
from prepare_native import prepare as prepare_native_bundle, verify_bundle
from prepare_rom import OUTPUT_SIZE, normalize as normalize_rom, verify_decompressed_rom
from prep_storage import (PrepError, check_dependencies, check_free_space, inspect_rom,
    migrate_legacy_layout, recover_interrupted_prep, set_prep_marker,
    sync_saves_and_rotate_backups)
from prep_view import State, replace, WIDTH, HEIGHT, panel_rects, hit_button, panels

# Same mappings as port/banana_physical_input.h; A/B on the physical pad
# differ from the raw Linux button indices. Use SDL controller events.
_PAD_BINDINGS=",retrogame_joypad,a:b1,b:b0,back:b8,guide:b10,dpdown:b14,dpleft:b15,dpright:b16,dpup:b13,leftshoulder:b4,leftstick:b11,lefttrigger:b6,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b12,righttrigger:b7,start:b9,x:b2,y:b3,platform:Linux,"
_PAD_GUIDS=("190000004b4800000111000000010000","19009b4d4b4800000111000000010000")


class Progress:
    def __init__(self):
        self.start=time.monotonic()
        self.lock=threading.Lock()
        self.state=State()
        self.logged_at=0.0
        # Verification is not reconstruction. A valid-cache launch
        # remains silent even if hashing takes several seconds.
        self.needs_ui=threading.Event()

    def snapshot(self):
        with self.lock:
            return self.state

    def update(self,step,detail,done=0,total=0,unit="",reused=None,ready=False):
        if not 0<=step<4 or not 0<=done<=total or (total and not unit):
            raise ValueError("invalid preparation progress")
        with self.lock:
            old=self.state
            self.state=State(step,detail,done,total,unit,
                             old.reused if reused is None else tuple(reused),ready)
            now=time.monotonic()
            if step!=old.step or detail!=old.detail or ready or now-self.logged_at>=1 or (total and done==total):
                print(f"[prep-ui] step={step+1}/4 {detail} {done}/{total} {unit}".strip(),
                      file=sys.stderr,flush=True)
                self.logged_at=now


def release_panel_policy(marker=Path("/run/banana/panel-off"),classdir=Path("/sys/class/backlight")):
    """Mirror port/banana_backlight.h only after a stacked context exists.
    Do not touch brightness, DRM modes, or arbitrary paths. An absent
    marker means firmware owns both outputs; do not guess a backlight.
    """
    marker=Path(marker)
    try:
        with marker.open("rb") as f:
            data=f.read(257)
    except FileNotFoundError:
        return "no-marker"
    # v0.6.0 and v0.7.0 write one line; dae0cb4a adds the optional
    # connector after v0.7.0. Match the C limits (255 bytes total,
    # 62 connector bytes); the first line alone selects the backlight.
    match=re.fullmatch(rb"/sys/class/backlight/([A-Za-z0-9._-]+)\n(?:([A-Za-z0-9._-]{1,62})\n)?",data)
    if len(data)>255 or not match or match[1] in (b".",b".."):
        raise ValueError("invalid BananaOS panel-off marker")
    name=match[1].decode("ascii")
    fd=os.open(Path(classdir)/name/"bl_power",os.O_WRONLY)
    try:
        # The launcher/bananad marker is the single-panel policy.
        # Release it before the single power-on write, as in the game.
        marker.unlink()
        if os.write(fd,b"0\n")!=2:
            raise OSError("short backlight power write")
    finally:
        os.close(fd)
    # Readback is diagnostic only: bl_power=0 does not prove physical
    # panel scanout or that bananad will not subsequently change policy.
    try:
        power=(Path(classdir)/name/"bl_power").read_text().strip()
        print(f"[prep-ui] backlight {name} bl_power={power}",file=sys.stderr,flush=True)
    except OSError as exc:
        print(f"[prep-ui] backlight readback unavailable: {exc}",file=sys.stderr,flush=True)
    return name


def protect_zero_copy():
    """The BananaOS SDL treats even READBACK=0 as a forced fallback."""
    if os.environ.get("RGDS_DIAG_READBACK")=="1":
        os.environ["SDL_BANANA_READBACK"]="1"
        print("[prep-ui] explicit diagnostic readback override",file=sys.stderr,flush=True)
    elif os.environ.pop("SDL_BANANA_READBACK",None) is not None:
        print("[prep-ui] clearing inherited SDL_BANANA_READBACK",file=sys.stderr,flush=True)


def lower_panel_visible(dt=Path("/proc/device-tree"),
                        classdir=Path("/sys/class/backlight"),
                        marker=Path("/run/banana/panel-off")):
    """Read-only DSI-1 backlight probe, matching Mario's panel identity.

    Return True only for an unambiguous, powered and illuminated lower
    backlight. False means off; None means unknown. Never guess backlight
    numbers, infer visibility from drawable size, or change panel policy.
    """
    try:
        Path(marker).lstat()
    except FileNotFoundError:
        pass
    except OSError:
        return None
    else:
        return False
    try:
        dt=Path(dt)
        wanted=(dt/"dsi@fe060000/panel@0/backlight").read_bytes()
        if len(wanted)!=4 or wanted in (b"\x00"*4,b"\xff"*4):return None
        matches=[]
        for phandle in dt.glob("backlight*/phandle"):
            if phandle.read_bytes()==wanted:
                matches.append(phandle.parent.name)
        if len(matches)!=1:return None
        device=Path(classdir)/matches[0]
        def number(name):
            raw=(device/name).read_text(encoding="ascii").strip()
            if not re.fullmatch(r"[0-9]+",raw):raise ValueError("invalid backlight value")
            return int(raw)
        if number("bl_power")!=0:return False
        return number("actual_brightness")>0
    except (OSError,ValueError):
        return None


class DisplayMode(C.Structure):
    _fields_=[("format",C.c_uint32),("w",C.c_int),("h",C.c_int),
              ("refresh_rate",C.c_int),("driverdata",C.c_void_p)]


def bind(lib,name,ret,args):
    f=getattr(lib,name)
    f.restype=ret
    f.argtypes=args
    return f


class PanelBlitter:
    """One nearest RGBA texture per panel; no per-glyph GLES commands."""
    def __init__(self,gl):
        self.gl=gl
        U,I,P=C.c_uint,C.c_int,C.c_void_p
        signatures={
            "glCreateShader":(U,[U]),"glShaderSource":(None,[U,I,C.POINTER(C.c_char_p),C.POINTER(I)]),
            "glCompileShader":(None,[U]),"glGetShaderiv":(None,[U,U,C.POINTER(I)]),
            "glDeleteShader":(None,[U]),"glCreateProgram":(U,[]),
            "glAttachShader":(None,[U,U]),"glLinkProgram":(None,[U]),
            "glGetProgramiv":(None,[U,U,C.POINTER(I)]),"glDeleteProgram":(None,[U]),
            "glUseProgram":(None,[U]),"glGetUniformLocation":(I,[U,C.c_char_p]),
            "glUniform1i":(None,[I,I]),"glGenTextures":(None,[I,C.POINTER(U)]),
            "glDeleteTextures":(None,[I,C.POINTER(U)]),"glActiveTexture":(None,[U]),
            "glBindTexture":(None,[U,U]),"glTexParameteri":(None,[U,U,I]),
            "glTexImage2D":(None,[U,I,I,I,I,I,U,U,P]),
            "glTexSubImage2D":(None,[U,I,I,I,I,I,U,U,P]),
            "glGenVertexArrays":(None,[I,C.POINTER(U)]),
            "glDeleteVertexArrays":(None,[I,C.POINTER(U)]),"glBindVertexArray":(None,[U]),
            "glDrawArrays":(None,[U,I,I]),"glViewport":(None,[I,I,I,I]),
            "glClearColor":(None,[C.c_float]*4),"glClear":(None,[U]),
            "glDisable":(None,[U]),"glGetError":(U,[]),
        }
        for name,(ret,args) in signatures.items():
            bind(gl,name,ret,args)
        self.program=0
        self.vao=U(0)
        self.textures=(U*2)()
        self.previous=[None,None]
        vs=fs=0
        try:
            vs=self.shader(0x8B31,b"#version 300 es\nout vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=vec2(p.x,1.0-p.y);gl_Position=vec4(p*2.0-1.0,0,1);}")
            fs=self.shader(0x8B30,b"#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D panel;out vec4 color;void main(){color=texture(panel,uv);}")
            self.program=gl.glCreateProgram()
            if not self.program:raise RuntimeError("cannot create setup program")
            gl.glAttachShader(self.program,vs)
            gl.glAttachShader(self.program,fs)
            gl.glLinkProgram(self.program)
            ok=I()
            gl.glGetProgramiv(self.program,0x8B82,C.byref(ok))
            if not ok.value:raise RuntimeError("cannot link setup program")
            gl.glUseProgram(self.program)
            gl.glUniform1i(gl.glGetUniformLocation(self.program,b"panel"),0)
            gl.glGenVertexArrays(1,C.byref(self.vao))
            gl.glBindVertexArray(self.vao)
            gl.glGenTextures(2,self.textures)
            gl.glActiveTexture(0x84C0)
            for tex in self.textures:
                gl.glBindTexture(0x0DE1,tex)
                for param,value in ((0x2801,0x2600),(0x2800,0x2600),(0x2802,0x812F),(0x2803,0x812F)):
                    gl.glTexParameteri(0x0DE1,param,value)
                gl.glTexImage2D(0x0DE1,0,0x8058,WIDTH,HEIGHT,0,0x1908,0x1401,None)
            self.check()
        except Exception:
            self.close()
            raise
        finally:
            if vs:gl.glDeleteShader(vs)
            if fs:gl.glDeleteShader(fs)

    def check(self):
        error=self.gl.glGetError()
        if error:raise RuntimeError(f"setup GLES error 0x{error:x}")

    def shader(self,kind,source):
        gl=self.gl
        shader=gl.glCreateShader(kind)
        if not shader:raise RuntimeError("cannot create setup shader")
        src=C.c_char_p(source)
        gl.glShaderSource(shader,1,C.byref(src),None)
        gl.glCompileShader(shader)
        ok=C.c_int()
        gl.glGetShaderiv(shader,0x8B81,C.byref(ok))
        if not ok.value:
            gl.glDeleteShader(shader)
            raise RuntimeError("cannot compile setup shader")
        return shader

    def draw(self,height,rects,images):
        gl=self.gl
        if len(rects)!=len(images) or not 1<=len(images)<=2:
            raise ValueError("invalid panel layout")
        for cap in (0x0C11,0x0BE2,0x0B71,0x0BD0,0x0B44):
            gl.glDisable(cap)
        gl.glClearColor(0.035,0.047,0.035,1)
        gl.glClear(0x4000)
        gl.glUseProgram(self.program)
        gl.glBindVertexArray(self.vao)
        gl.glActiveTexture(0x84C0)
        for i,((x,y,w,h),data) in enumerate(zip(rects,images)):
            if len(data)!=WIDTH*HEIGHT*4:raise ValueError("invalid panel image")
            gl.glBindTexture(0x0DE1,self.textures[i])
            if data!=self.previous[i]:
                buf=C.c_char_p(data)
                gl.glTexSubImage2D(0x0DE1,0,0,0,WIDTH,HEIGHT,0x1908,0x1401,C.cast(buf,C.c_void_p))
                self.previous[i]=data
            gl.glViewport(x,height-y-h,w,h)
            gl.glDrawArrays(0x0004,0,3)
        self.check()

    def close(self):
        gl=self.gl
        if self.program:gl.glDeleteProgram(self.program)
        self.program=0
        if self.vao.value:gl.glDeleteVertexArrays(1,C.byref(self.vao))
        self.vao.value=0
        gl.glDeleteTextures(2,self.textures)
        self.textures=(C.c_uint*2)()


def is_upper_touch(touch_id,readlink=os.readlink):
    """SDL 2.32.10 evdev uses fd as touch ID; Banana stacks both touches low."""
    if not 0<=touch_id<=0x7fffffff:return False
    try:
        node=readlink(f"/proc/self/fd/{touch_id}")
        if not re.fullmatch(r"/dev/input/event[0-9]+",node):return False
        sysfs=readlink("/sys/class/input/"+node.rsplit("/",1)[1])
        return "/fe5c0000.i2c/" in sysfs
    except (OSError,ValueError):
        return False


def decode_action(event,window,drawable,rect):
    """SDL2 public ABI; no raw controller button-index assumptions."""
    kind=struct.unpack_from("=I",event)[0]
    if kind==0x100:return "exit"
    if kind==0x300:
        if event[13]:return None  # repeated key
        sym=struct.unpack_from("=i",event,20)[0]
        return "retry" if sym in (13,32) else "exit" if sym in (27,8) else None
    if kind==0x651 and event[13]==1:
        button=event[12]
        return "retry" if button==0 else "exit" if button in (1,6) else None
    if kind==0x401 and event[16]==1 and event[17]==1:
        x,y=struct.unpack_from("=ii",event,20)
        ww,wh=window
        dw,dh=drawable
        if ww>0 and wh>0:return hit_button(x*dw/ww,y*dh/wh,rect)
    if kind==0x700:
        x,y=struct.unpack_from("=ff",event,24)
        dw,dh=drawable
        return hit_button(x*dw,y*dh,rect)
    return None


class StatusScreen:
    def __init__(self,driver=None,non_interactive=False,desktop=False,desktop_size=(640,480),desktop_stack=False):
        self.driver=driver
        self.non_interactive=non_interactive
        self.desktop=desktop
        self.desktop_size=desktop_size
        self.sdl=self.gl=self.win=self.ctx=self.blitter=None
        self.initialized=False
        self.controllers=[]
        self.rects=()
        self.window=(0,0)
        self.drawable=(0,0)
        self.last=None
        self.first_swap_done=False
        self.lower_visible=None
        self.last_panel_probe=None
        self.exit_requested=False
        self.stack=not desktop or desktop_stack

    def try_panel_policy(self,stage):
        if self.desktop or len(self.rects)!=2:return
        try:
            result=release_panel_policy()
            print(f"[prep-ui] panel policy stage={stage} result={result}",file=sys.stderr,flush=True)
        except (OSError,ValueError) as exc:
            # Unknown/off visibility keeps progress on the upper panel.
            # Do not guess names or override a later suspend/lid policy.
            print(f"[prep-ui] panel policy stage={stage} failed: {exc}",file=sys.stderr,flush=True)

    def ensure_open(self):
        if self.initialized:return
        self.initialized=True
        if self.non_interactive or self.driver=="dummy" or (
            not self.desktop and not os.path.exists("/etc/banana/board")):
            print("[prep-ui] display skipped: headless/non-BananaOS mode",file=sys.stderr,flush=True)
            return
        try:
            if not self.desktop:
                # Match game startup: an inherited surfaceless setting
                # must not accidentally suppress physical setup output.
                if os.environ.pop("EGL_PLATFORM",None) is not None:
                    print("[prep-ui] clearing inherited EGL_PLATFORM",file=sys.stderr,flush=True)
                protect_zero_copy()
                os.environ["SDL_VIDEODRIVER"]="offscreen"
                os.environ["SDL_BANANA_PANELS"]="stack"
                if os.environ.get("RGDS_DIAG_TRACE")=="1":
                    os.environ["SDL_BANANA_TRACE"]="1"
            self.sdl=C.CDLL("libSDL2-2.0.so.0")
            self.gl=C.CDLL("libGLESv2.so.2")
            P,I,U=C.c_void_p,C.c_int,C.c_uint
            sig={
                "SDL_Init":(I,[U]),"SDL_Quit":(None,[]),"SDL_GetError":(C.c_char_p,[]),
                "SDL_GetCurrentDisplayMode":(I,[I,C.POINTER(DisplayMode)]),
                "SDL_GL_SetAttribute":(I,[I,I]),"SDL_CreateWindow":(P,[C.c_char_p,I,I,I,I,U]),
                "SDL_GL_CreateContext":(P,[P]),"SDL_GL_DeleteContext":(None,[P]),
                "SDL_GL_SwapWindow":(None,[P]),"SDL_GL_SetSwapInterval":(I,[I]),"SDL_DestroyWindow":(None,[P]),
                "SDL_GL_GetDrawableSize":(None,[P,C.POINTER(I),C.POINTER(I)]),
                "SDL_GetWindowSize":(None,[P,C.POINTER(I),C.POINTER(I)]),
                "SDL_PumpEvents":(None,[]),"SDL_SetHint":(I,[C.c_char_p,C.c_char_p]),
                "SDL_PollEvent":(I,[P]),"SDL_NumJoysticks":(I,[]),
                "SDL_IsGameController":(I,[I]),"SDL_GameControllerOpen":(P,[I]),
                "SDL_GameControllerClose":(None,[P]),"SDL_GameControllerAddMapping":(I,[C.c_char_p]),
            }
            for name,(ret,args) in sig.items():bind(self.sdl,name,ret,args)
            self.sdl.SDL_SetHint(b"SDL_TOUCH_MOUSE_EVENTS",b"0")
            self.sdl.SDL_SetHint(b"SDL_MOUSE_TOUCH_EVENTS",b"0")
            # BananaOS 0.8.1 SDL 0004 gives the offscreen window mouse focus but
            # not keyboard focus; allow background joystick events before init
            # so gamepad-driven UI/retry stays responsive (honor explicit env).
            if not os.environ.get("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"):
                self.sdl.SDL_SetHint(b"SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS",b"1")
            if self.sdl.SDL_Init(0x6020)<0:raise RuntimeError("SDL_Init failed: "+self.sdl.SDL_GetError().decode(errors="replace"))
            mode=DisplayMode()
            w,h=(640,480)
            if self.sdl.SDL_GetCurrentDisplayMode(0,C.byref(mode))==0 and mode.w>0 and mode.h>0:
                w,h=mode.w,mode.h
            if self.desktop:w,h=self.desktop_size
            for attr,value in ((21,4),(17,3),(18,0),(0,8),(1,8),(2,8),(3,8),(13,0),(5,1)):
                self.sdl.SDL_GL_SetAttribute(attr,value)
            flags=0x00000004|0x00000002|(0 if self.desktop else 1)
            self.win=self.sdl.SDL_CreateWindow(b"Ocarina of Time - Setup",0x1FFF0000,0x1FFF0000,w,h,flags)
            if not self.win:raise RuntimeError("SDL_CreateWindow failed")
            self.ctx=self.sdl.SDL_GL_CreateContext(self.win)
            if not self.ctx:raise RuntimeError("SDL_GL_CreateContext failed")
            self.blitter=PanelBlitter(self.gl)
            for guid in _PAD_GUIDS:
                self.sdl.SDL_GameControllerAddMapping((guid+_PAD_BINDINGS).encode("ascii"))
            self.refresh_controllers()
            self.dimensions()
            print(f"[prep-ui] display mode={w}x{h} window={self.window} drawable={self.drawable} panels={len(self.rects)}",file=sys.stderr,flush=True)
            self.try_panel_policy("context-open")
            if not self.desktop:
                if len(self.rects)!=2:
                    print(f"[prep-ui] single-panel drawable={self.drawable}; stacked output unavailable",file=sys.stderr,flush=True)
                if self.sdl.SDL_GL_SetSwapInterval(1)<0:
                    print("[prep-ui] swap interval unavailable",file=sys.stderr,flush=True)
        except (OSError,AttributeError,RuntimeError) as exc:
            print(f"[prep-ui] display unavailable: {exc}",file=sys.stderr,flush=True)
            self.close()

    def refresh_controllers(self):
        for handle in self.controllers:self.sdl.SDL_GameControllerClose(handle)
        self.controllers=[]
        for index in range(max(0,self.sdl.SDL_NumJoysticks())):
            if self.sdl.SDL_IsGameController(index):
                handle=self.sdl.SDL_GameControllerOpen(index)
                if handle:self.controllers.append(handle)

    def dimensions(self):
        w,h=C.c_int(),C.c_int()
        self.sdl.SDL_GetWindowSize(self.win,C.byref(w),C.byref(h))
        self.window=(w.value,h.value)
        self.sdl.SDL_GL_GetDrawableSize(self.win,C.byref(w),C.byref(h))
        self.drawable=(w.value,h.value)
        self.rects=panel_rects(*self.drawable,self.stack)

    def probe_lower(self):
        if len(self.rects)!=2:
            self.lower_visible=None
            self.last_panel_probe=None
            return
        now=time.monotonic()
        if self.last_panel_probe is not None and now-self.last_panel_probe<1.0:return
        first=self.last_panel_probe is None
        self.last_panel_probe=now
        # Desktop stacked mode is a fixture, not physical backlight evidence.
        visible=True if self.desktop else lower_panel_visible()
        if first or visible!=self.lower_visible:
            self.lower_visible=visible
            status="on" if visible is True else "off" if visible is False else "unknown"
            print(f"[prep-ui] lower backlight={status} upper={'cover' if visible is True else 'progress fallback'}",
                  file=sys.stderr,flush=True)

    def draw(self,state,elapsed,activity):
        if not self.ctx:return
        self.dimensions()
        if not self.rects:return
        self.probe_lower()
        # Visibility is part of the render key so transitions repaint even
        # when the worker is stalled or a terminal state is already shown.
        key=(state,0,activity if not state.ready and not state.error else 0,self.rects,self.lower_visible)
        if key==self.last:return
        # At most four busy refreshes per second except phase/terminal
        # transitions or drawable changes. Keep the UI work bounded.
        if self.last and not state.ready and not state.error:
            previous,_,phase,old_rects,old_visible=self.last
            if previous.step==state.step and not previous.ready and not previous.error and phase==activity and old_rects==self.rects and old_visible==self.lower_visible:
                return
        try:
            self.sdl.SDL_PumpEvents()
            self.blitter.draw(self.drawable[1],self.rects,panels(state,elapsed,activity,len(self.rects)==2,self.lower_visible))
            self.sdl.SDL_GL_SwapWindow(self.win)
            if not self.first_swap_done:
                self.first_swap_done=True
                print(f"[prep-ui] first swap completed: panels={len(self.rects)}",file=sys.stderr,flush=True)
                # One bounded recheck after the real first presentation:
                # a late firmware marker or a failed pre-swap open may
                # now be resolvable. Never continuously force power.
                self.try_panel_policy("first-swap")
                # The bounded firmware restore may have changed visibility.
                # Re-read on the next draw, without another power write.
                self.last_panel_probe=None
            self.last=key
        except (ValueError,RuntimeError) as exc:
            print(f"[prep-ui] display disabled: {exc}",file=sys.stderr,flush=True)
            self.close()

    def events(self,allow_actions=False):
        if not self.ctx:return None
        event=(C.c_ubyte*64)()
        while self.sdl.SDL_PollEvent(C.byref(event)):
            raw=bytes(event)
            kind=struct.unpack_from("=I",raw)[0]
            if kind in (0x653,0x654):self.refresh_controllers()
            if kind==0x100:
                self.exit_requested=True
                if allow_actions:return "exit"
            if allow_actions and self.rects:
                if kind==0x700 and not self.desktop and is_upper_touch(struct.unpack_from("=q",raw,8)[0]):
                    continue
                for rect in reversed(self.rects):
                    action=decode_action(raw,self.window,self.drawable,rect)
                    if action:return action
        return None

    def wait_error_action(self,state,elapsed):
        self.ensure_open()
        if not self.ctx or self.non_interactive or self.exit_requested:return "exit"
        # Discard input that occurred during preparation; require a new press.
        self.events()
        while self.ctx and not self.exit_requested:
            self.draw(state,elapsed,0)
            action=self.events(True)
            if action:return action
            time.sleep(0.05)
        return "exit"

    def close(self):
        if self.blitter:
            self.blitter.close()
            self.blitter=None
        if self.sdl:
            for handle in self.controllers:self.sdl.SDL_GameControllerClose(handle)
            self.controllers=[]
            if self.ctx:self.sdl.SDL_GL_DeleteContext(self.ctx)
            if self.win:self.sdl.SDL_DestroyWindow(self.win)
            if hasattr(self.sdl,"SDL_Quit"):self.sdl.SDL_Quit()
        self.ctx=self.win=self.sdl=self.gl=None
        self.last=None
        self.first_swap_done=False
        self.lower_visible=None
        self.last_panel_probe=None


def _run_once(args,progress):
    data_dir=args.data_dir or args.output.parent
    progress.update(0,"Checking local files and storage")
    recipe=check_dependencies(args.game,args.recipe,data_dir)
    migrated=migrate_legacy_layout(data_dir)
    if migrated:print(f"[prep-ui] migrated legacy files: {', '.join(migrated)}",file=sys.stderr,flush=True)
    sync_saves_and_rotate_backups(data_dir)
    interrupted=recover_interrupted_prep(args.output.parent)
    if interrupted:
        progress.update(0,"Recovering interrupted preparation")
    progress.update(0,"Verifying ROM cache")
    rom_ok,rom_reason=verify_decompressed_rom(args.decompressed)
    page_size=os.sysconf("SC_PAGESIZE")
    progress.update(0,"Verifying reconstructed assets")
    bundle_ok,bundle_reason=verify_bundle(args.output,recipe,args.game,page_size)
    reused=tuple(i for i,ok in ((1,rom_ok),(2,bundle_ok)) if ok)
    print(f"[prep-ui] cache ROM={rom_reason} bundle={bundle_reason}",file=sys.stderr,flush=True)
    if rom_ok and bundle_ok:
        if interrupted:
            set_prep_marker(args.output.parent,False)
        progress.update(3,"Verified existing game data",reused=reused,ready=True)
        print("[prep-ui] cache valid; launching without reconstruction",file=sys.stderr,flush=True)
        return True

    # Only open setup after determining that an actual repair/build is
    # needed. Missing ROM, low storage, etc. use the explicit error path.
    progress.update(0,"Preparing missing or outdated game data",reused=reused)
    progress.needs_ui.set()
    needed_bytes=0
    if not rom_ok:needed_bytes+=OUTPUT_SIZE+4*1024*1024
    if not bundle_ok:
        needed_bytes+=sum(r["size"] for r in recipe.get("ranges",[]))+4*1024*1024
        if recipe.get("format")==2:
            from native_romfree_auth import manifest_bytes
            needed_bytes+=len(manifest_bytes(recipe))+48*(1+len(recipe["ranges"]))
    progress.update(0,"Checking available SD card space",reused=reused)
    check_free_space(args.output.parent,needed_bytes)
    if not rom_ok:
        progress.update(0,"Verifying USA 1.0 ROM")
        inspect_rom(args.rom)
    set_prep_marker(args.output.parent,True)
    try:
        if not rom_ok:
            progress.update(1,"Reading verified ROM")
            try:raw=args.rom.read_bytes()
            except OSError as exc:
                raise PrepError("IO_ERROR","ROM read error","Failed to read baserom.z64",str(exc)) from exc
            def on_rom(done,total):
                progress.update(1,"Decompressing ROM segments",done,total,"segments")
            data=normalize_rom(raw[:OUTPUT_SIZE+1],progress_cb=on_rom)
            progress.update(1,"Saving verified ROM cache")
            with new_output(args.decompressed,replace=True) as out:out.write(data)
        if not bundle_ok:
            progress.update(2,"Preparing verified reconstruction recipe")
            def on_bundle(done,total,name):
                # Names are retained in the log, not a raw technical UI.
                progress.update(2,"Reconstructing and checking assets",done,total,"blocks")
                if done==total:progress.update(3,"Saving verified game data")
            prepare_native_bundle(recipe,args.game,args.decompressed,args.output,page_size,
                                  progress_cb=on_bundle,replace=True)
        progress.update(3,"Finishing local preparation")
    finally:
        set_prep_marker(args.output.parent,False)
    progress.update(3,"Game data verified",ready=True)
    print("[prep-ui] reconstruction committed; launching game",file=sys.stderr,flush=True)
    return False


def run_attempt(args,ui,progress):
    # No SDL calls on the worker; no cancellation during atomic publication.
    # Quiet valid-cache launches never open a setup window for hashing alone.
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as executor:
        future=executor.submit(_run_once,args,progress)
        while not future.done():
            state=progress.snapshot()
            elapsed=time.monotonic()-progress.start
            if not args.quiet_if_valid or progress.needs_ui.is_set():
                ui.ensure_open()
            if ui.ctx:
                ui.draw(state,elapsed,int(elapsed*4))
                ui.events()
            time.sleep(0.08)
        cached=future.result()
    if not cached or not args.quiet_if_valid:
        ui.ensure_open()
    if ui.ctx and not ui.exit_requested:
        ui.draw(progress.snapshot(),time.monotonic()-progress.start,0)
        # Bounded final acknowledgement; never delay an invisible cached launch.
        end=time.monotonic()+0.35
        while time.monotonic()<end and not ui.exit_requested:
            ui.events()
            time.sleep(0.05)
    return 1 if ui.exit_requested else 0


def error_details(exc):
    if isinstance(exc,PrepError):
        code=2 if exc.code in ("MISSING_ROM","WRONG_ROM","INCOMPATIBLE_ROM") else 1
        return code,(exc.title,exc.line1,exc.line2)
    if isinstance(exc,OSError):
        if exc.errno==errno.ENOSPC:return 1,("Low disk space","No space left on device.","Free space on the SD card and retry.")
        if exc.errno in (errno.EACCES,errno.EPERM,errno.EROFS):
            return 1,("Permission error","Storage is read-only.","Check SD card permissions and retry.")
        return 1,("Storage error","Could not read or write game data.","Check the SD card and retry.")
    return 1,("Preparation error","Game data could not be verified.","Check the ROM and package. See launch.log.")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("rom","decompressed","game","recipe","output"):
        p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--data-dir",type=Path,default=None)
    p.add_argument("--quiet-if-valid",action="store_true")
    p.add_argument("--non-interactive",action="store_true")
    args=p.parse_args()
    ui=StatusScreen(os.environ.get("SDL_VIDEODRIVER"),args.non_interactive)
    # Serialize the whole recovery/verification/publication transaction.
    # A quick relaunch must not clean another live worker's temporary
    # files or open a competing setup display.
    try:
        args.output.parent.mkdir(parents=True,exist_ok=True)
        lock=(args.output.parent/".prep-session.lock").open("a+b")
    except OSError as exc:
        print(f"[prep-ui] preparation lock unavailable: {exc}",file=sys.stderr,flush=True)
        return 1
    with lock:
        try:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:
            print("[prep-ui] previous preparation still running; no cache files touched",file=sys.stderr,flush=True)
            return 1
        try:
            while True:
                progress=Progress()
                try:return run_attempt(args,ui,progress)
                except (PrepError,OSError,ValueError,KeyError,TypeError,struct.error) as exc:
                    print(f"[prep-ui] preparation failed: {exc}",file=sys.stderr,flush=True)
                    code,details=error_details(exc)
                    state=replace(progress.snapshot(),error=details,ready=False)
                    if ui.wait_error_action(state,time.monotonic()-progress.start)=="retry":
                        continue
                    return code
        finally:ui.close()


if __name__=="__main__":
    raise SystemExit(main())
