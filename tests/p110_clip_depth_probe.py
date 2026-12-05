#!/usr/bin/env python3
"""Synthetic GLES3 clipping, depth and blend regression; no ROM or SDK."""
import ctypes as C
import os
import numpy as np

os.environ.setdefault('EGL_PLATFORM', 'surfaceless')
os.environ.setdefault('LIBGL_ALWAYS_SOFTWARE', '1')
E = C.CDLL('libEGL.so.1')
P, I, U, F = C.c_void_p, C.c_int, C.c_uint, C.c_float

def egl(name, result, *args):
    f = getattr(E, name); f.restype = result; f.argtypes = args; return f

d = egl('eglGetDisplay', P, P)(None)
assert egl('eglInitialize', I, P, P, P)(d, None, None)
assert egl('eglBindAPI', I, U)(0x30A0)
cfg, n = P(), I()
attrs = (I * 15)(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3025,24,0x3038)
assert egl('eglChooseConfig', I, P,P,P,I,P)(d, attrs, C.byref(cfg), 1, C.byref(n)) and n.value
surf = egl('eglCreatePbufferSurface', P, P,P,P)(d,cfg,(I*5)(0x3057,640,0x3056,480,0x3038))
ctx = egl('eglCreateContext', P, P,P,P,P)(d,cfg,None,(I*3)(0x3098,3,0x3038))
assert surf and ctx and egl('eglMakeCurrent', I,P,P,P,P)(d,surf,surf,ctx)
get = egl('eglGetProcAddress', P, C.c_char_p)

def gl(name, result, *args):
    addr = get(name.encode()); assert addr, name
    return C.CFUNCTYPE(result, *args)(addr)

def shader(kind, code):
    s=gl('glCreateShader',U,U)(kind); src=C.c_char_p(code.encode())
    gl('glShaderSource',None,U,I,P,P)(s,1,C.byref(src),None)
    gl('glCompileShader',None,U)(s)
    ok=I();gl('glGetShaderiv',None,U,U,P)(s,0x8B81,C.byref(ok));assert ok.value,code
    return s

vs='''#version 300 es
layout(location=0) in vec4 p;void main(){gl_Position=p;}
'''
fs='''#version 300 es
precision highp float;uniform vec4 color;uniform float cutoff;out vec4 outcol;
void main(){if(color.a<cutoff)discard;outcol=color;}
'''
p=gl('glCreateProgram',U)()
for s in (shader(0x8B31,vs),shader(0x8B30,fs)):gl('glAttachShader',None,U,U)(p,s)
gl('glLinkProgram',None,U)(p)
ok=I();gl('glGetProgramiv',None,U,U,P)(p,0x8B82,C.byref(ok));assert ok.value
gl('glUseProgram',None,U)(p)
loc=gl('glGetUniformLocation',I,U,C.c_char_p);col=loc(p,b'color');cut=loc(p,b'cutoff')
vao,vbo=U(),U();gl('glGenVertexArrays',None,I,P)(1,C.byref(vao));gl('glBindVertexArray',None,U)(vao)
gl('glGenBuffers',None,I,P)(1,C.byref(vbo));gl('glBindBuffer',None,U,U)(0x8892,vbo)
gl('glEnableVertexAttribArray',None,U)(0)
gl('glVertexAttribPointer',None,U,I,U,C.c_ubyte,I,P)(0,4,0x1406,0,0,None)
enable=gl('glEnable',None,U);disable=gl('glDisable',None,U)
mask=gl('glDepthMask',None,C.c_ubyte);func=gl('glDepthFunc',None,U)
gl('glBlendFunc',None,U,U)(0x0302,0x0303)
disable(0x0BD0)
bits=I();gl('glGetIntegerv',None,U,P)(0x0D56,C.byref(bits));assert bits.value>=24

def clear():
    disable(0x0C11);mask(1);gl('glClearColor',None,F,F,F,F)(0,0,0,1)
    gl('glClearDepthf',None,F)(1);gl('glClear',None,U)(0x4100)

def draw(verts,rgba,test,write,blend,threshold=0):
    (enable if test or write else disable)(0x0B71);func(0x0203 if test else 0x0207);mask(write)
    (enable if blend else disable)(0x0BE2)
    gl('glUniform4f',None,I,F,F,F,F)(col,*rgba);gl('glUniform1f',None,I,F)(cut,threshold)
    a=np.asarray(verts,dtype=np.float32);gl('glBufferData',None,U,C.c_ssize_t,P,U)(0x8892,a.nbytes,a.ctypes.data,0x88E0)
    gl('glDrawArrays',None,U,I,I)(4,0,len(a))

def read(w,h):
    a=np.empty((h,w,4),np.uint8);gl('glReadPixels',None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,a.ctypes.data)
    assert gl('glGetError',U)()==0;return a

def quad(z):
    return [(x,y,z,1) for x,y in [(-1,-1),(1,-1),(-1,1),(-1,1),(1,-1),(1,1)]]

def sample(a,x,y):
    h,w=a.shape[:2];return a[int((y+1)*h/2),int((x+1)*w/2),:3].astype(int)

def near(actual,expected):assert np.max(np.abs(actual-expected))<=1,(actual,expected)

# The donor clips at canonical guard-band x=1. The two new vertices
# are baked into the record and translated with the original triangle.
# In pose 1 they truncate a visible strip. GLES clipping the original
# triangle per pose preserves that strip without changing canonical pixels.
full=np.array([[-.25,-.625,0,1],[1.375,-.625,0,1],[-.25,.625,0,1]],np.float32)
a,b,c=full;t=(1-a[0])/(b[0]-a[0]);ab=a+(b-a)*t
u=(b[0]-1)/(b[0]-c[0]);bc=b+(c-b)*u
clipped=np.array([a,ab,bc,a,bc,c],np.float32)
checks=0;missing=0
for w,h in [(320,240),(640,480)]:
    gl('glViewport',None,I,I,I,I)(0,0,w,h)
    for shift in [-.75,-.375,0]:
        old=clipped.copy();old[:,0]+=shift;new=full.copy();new[:,0]+=shift
        clear();draw(old,(1,0,0,.5),True,False,True);legacy=read(w,h)
        clear();draw(new,(1,0,0,.5),True,False,True);fixed=read(w,h)
        if shift==0:assert np.array_equal(legacy,fixed),'canonical changed'
        else:
            loss=(fixed[:,:,0]>0)&(legacy[:,:,0]==0);assert loss.any();missing+=int(loss.sum())
            assert not ((legacy[:,:,0]>0)&(fixed[:,:,0]==0)).any()
        checks+=w*h
    # All three poses: opaque depth at 0, rear translucent fails,
    # two nearer read-only layers blend in order, then another closer
    # but depth-writing discarded draw cannot occlude the final layer.
    for pose in range(3):
        clear();draw(quad(0),(0,1,0,1),True,True,False)
        draw(quad(.4),(1,1,1,.5),True,False,True)
        draw(quad(-.5),(1,0,0,.5),True,False,True)
        draw(quad(-.25),(0,0,1,.5),True,False,True)
        draw(quad(-.9),(1,1,1,0),True,True,False,.1)
        draw(quad(-.125),(1,0,0,.5),True,False,True)
        near(sample(read(w,h),0,0),np.array([159,32,64]))
        # Compare disabled + write enabled uses GL_ALWAYS, not disabled
        # depth testing. It replaces stored depth with .5 NDC.
        draw(quad(.5),(0,0,0,1),False,True,False)
        draw(quad(.25),(1,1,0,1),True,False,False)
        near(sample(read(w,h),0,0),np.array([255,255,0]))
        # An opaque reset after translucent draws must not retain blend.
        draw(quad(.1),(0,1,1,.25),True,True,False)
        near(sample(read(w,h),0,0),np.array([0,255,255]))
    print(f'PASS {w}x{h}: canonical clipping equivalence, two alternate poses, depth/write/discard and ordered blend')
print(f'PASS: {checks} clipping pixel comparisons; {missing} pixels recovered across intermediate poses; D{bits.value}; no ROM/SDK')
