#!/usr/bin/env python3
"""Create a real surfaceless GLES3 context; execute the C fixture."""
import ctypes as c
import os
import sys
os.environ.setdefault('EGL_PLATFORM','surfaceless')
os.environ.setdefault('LIBGL_ALWAYS_SOFTWARE','1')
E=c.CDLL('libEGL.so.1')
P=c.c_void_p; I=c.c_int; U=c.c_uint

def fn(name, ret, args):
    f=getattr(E,name);f.restype=ret;f.argtypes=args;return f
get_display=fn('eglGetDisplay',P,[P]);init=fn('eglInitialize',U,[P,c.POINTER(I),c.POINTER(I)])
bind=fn('eglBindAPI',U,[U]);choose=fn('eglChooseConfig',U,[P,c.POINTER(I),c.POINTER(P),I,c.POINTER(I)])
pbuffer=fn('eglCreatePbufferSurface',P,[P,P,c.POINTER(I)]);create=fn('eglCreateContext',P,[P,P,P,c.POINTER(I)])
current=fn('eglMakeCurrent',U,[P,P,P,P]);proc=fn('eglGetProcAddress',P,[c.c_char_p]);terminate=fn('eglTerminate',U,[P])
destroy_context=fn('eglDestroyContext',U,[P,P]);destroy_surface=fn('eglDestroySurface',U,[P,P]);err=fn('eglGetError',I,[])
def attrs(*v):return (I*(len(v)+1))(*v,0x3038)
def require(x):
    if not x:raise RuntimeError(f'EGL error 0x{err():x}')
    return x
d=require(get_display(None));major=I();minor=I();require(init(d,c.byref(major),c.byref(minor)))
require(bind(0x30A0));cfg=P();n=I();require(choose(d,attrs(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8),c.byref(cfg),1,c.byref(n)));require(n.value)
s=require(pbuffer(d,cfg,attrs(0x3057,320,0x3056,480)));ctx=require(create(d,cfg,None,attrs(0x3098,3)));require(current(d,s,s,ctx))
lib=c.CDLL(sys.argv[1]);GET=c.CFUNCTYPE(P,c.c_char_p);cb=GET(proc);lib.run_fixture.argtypes=[GET];lib.run_fixture.restype=I
lib.run_p2_composition_fixture.argtypes=[GET,I,I];lib.run_p2_composition_fixture.restype=I
try:
    rc=lib.run_fixture(cb)
    if rc==0 and os.environ.get("RGDS_P6_ALPHA_PASS_GATE")=="1":
        lib.run_p6_alpha_pass_fixture.argtypes=[GET]
        lib.run_p6_alpha_pass_fixture.restype=I
        rc=lib.run_p6_alpha_pass_fixture(cb)
    if rc==0 and os.environ.get("RGDS_P2_GPU_PROBE_GATE")=="1":
        lib.run_p2_gpu_probe_fixture.argtypes=[GET]
        lib.run_p2_gpu_probe_fixture.restype=I
        rc=lib.run_p2_gpu_probe_fixture(cb)
    if rc==0 and os.environ.get("RGDS_P2R_TRANSITION_GATE")=="1":
        lib.run_p2r_register_reference_fixture.argtypes=[GET]
        lib.run_p2r_register_reference_fixture.restype=I
        rc=lib.run_p2r_register_reference_fixture(cb)
    if rc==0:
        # Exact drawable sizes including bars and odd dimensions.
        for w,h in ((320,480),(304,456),(320,481),(319,480),(318,480),(320,478),(640,960),(1024,1536)):
            other=require(pbuffer(d,cfg,attrs(0x3057,w,0x3056,h)))
            try:
                require(current(d,other,other,ctx))
                rc=lib.run_p2_composition_fixture(cb,w,h)
            finally:
                require(current(d,s,s,ctx))
                destroy_surface(d,other)
            if rc:break
    if rc==0 and os.environ.get("RGDS_P2R_TRANSITION_GATE")=="1":
        # Actual Plus-shaped framebuffer; not physical panel scanout.
        other=require(pbuffer(d,cfg,attrs(0x3057,1024,0x3056,1536)))
        try:
            require(current(d,other,other,ctx))
            lib.run_p2r_transition_fixture.argtypes=[GET,I,I]
            lib.run_p2r_transition_fixture.restype=I
            rc=lib.run_p2r_transition_fixture(cb,1024,1536)
        finally:
            require(current(d,s,s,ctx))
            destroy_surface(d,other)
finally:current(d,None,None,None);destroy_context(d,ctx);destroy_surface(d,s);terminate(d)
raise SystemExit(rc)
