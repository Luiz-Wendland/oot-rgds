#!/usr/bin/env python3
"""Standalone ROM-free GLES3 probe for the public SETUPDL_20 alpha subset.
Not the donor interpreter, not retail assets, not a Panfrost benchmark.
Requires Python 3, NumPy, EGL 1.5 and a GLES3 driver (e.g. Mesa llvmpipe).
"""
import ctypes as C
import os
import numpy as np

os.environ.setdefault('EGL_PLATFORM', 'surfaceless')
os.environ.setdefault('LIBGL_ALWAYS_SOFTWARE', '1')
e = C.CDLL('libEGL.so.1')
P, I, U, F = C.c_void_p, C.c_int, C.c_uint, C.c_float

def egl(n, r, *a):
    f = getattr(e, n); f.restype = r; f.argtypes = a; return f

d = egl('eglGetDisplay', P, P)(None)
major, minor = I(), I()
assert egl('eglInitialize', I, P, C.POINTER(I), C.POINTER(I))(d, C.byref(major), C.byref(minor))
assert egl('eglBindAPI', I, U)(0x30A0)
cfg, count = P(), I()
attrs = (I * 13)(0x3033, 1, 0x3040, 0x40, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3038)
assert egl('eglChooseConfig', I, P, C.POINTER(I), C.POINTER(P), I, C.POINTER(I))(d, attrs, C.byref(cfg), 1, C.byref(count)) and count.value
surf = egl('eglCreatePbufferSurface', P, P, P, C.POINTER(I))(d, cfg, (I * 5)(0x3057, 640, 0x3056, 480, 0x3038))
ctx = egl('eglCreateContext', P, P, P, P, C.POINTER(I))(d, cfg, None, (I * 3)(0x3098, 3, 0x3038))
assert surf and ctx and egl('eglMakeCurrent', I, P, P, P, P)(d, surf, surf, ctx)
get = egl('eglGetProcAddress', P, C.c_char_p)

def gl(n, r, *a):
    p = get(n.encode()); assert p, n
    return C.CFUNCTYPE(r, *a)(p)

create = gl('glCreateShader', U, U)
source = gl('glShaderSource', None, U, I, C.POINTER(C.c_char_p), C.POINTER(I))
compile_ = gl('glCompileShader', None, U)
query = gl('glGetShaderiv', None, U, U, C.POINTER(I))

def shader(kind, code):
    s = create(kind); b = C.c_char_p(code.encode()); source(s, 1, C.byref(b), None); compile_(s)
    ok = I(); query(s, 0x8B81, C.byref(ok))
    if not ok.value:
        log = C.create_string_buffer(4096)
        gl('glGetShaderInfoLog', None, U, I, C.POINTER(I), P)(s, len(log), None, log)
        raise AssertionError(log.value.decode())
    return s

vs = '''#version 300 es
void main(){vec2 p=vec2((gl_VertexID==1)?3.0:-1.0,(gl_VertexID==2)?3.0:-1.0);gl_Position=vec4(p,0,1);}
'''
fs = '''#version 300 es
precision highp float;precision highp int;precision highp sampler2D;
uniform int width, threshold, mask_only, billboard;
uniform vec2 center;uniform vec2 rot;uniform int alpha_byte;
uniform sampler2D i4,mote;
out vec4 outcol;
const uint magic[16]=uint[16](0u,6u,1u,7u,4u,2u,5u,3u,3u,5u,2u,4u,7u,1u,6u,0u);
float abd(float v){return v-512.0*floor((v+128.0)/512.0);}
float mulc(float v){return v-512.0*floor((v+256.0)/512.0);}
float modulate(float a,float c){return clamp(abd(floor(abd(a)*mulc(c)/256.0+0.5)),0.0,255.0);}
float sample3(vec2 p){
 vec2 b=floor(p),f=floor(fract(p)*32.0);bool upper=f.x+f.y>=32.0;
 vec2 a=b+(upper?vec2(1):vec2(0)),w=upper?vec2(32.0-f.y,32.0-f.x):f;
 float c=floor(texture(mote,(a+0.5)/16.0).a*255.0+0.5);
 float x=floor(texture(mote,(b+vec2(1.5,0.5))/16.0).a*255.0+0.5);
 float y=floor(texture(mote,(b+vec2(0.5,1.5))/16.0).a*255.0+0.5);
 return clamp(c+floor((w.x*(x-c)+w.y*(y-c)+16.0)/32.0),0.0,255.0);
}
void main(){
 vec2 xy=gl_FragCoord.xy*(320.0/float(width));
 ivec2 p=ivec2(xy);p.y=239-p.y;
 int cell=(p.y/4)*80+p.x/4;int nib=cell%16;int pa=cell/16;
 float t;
 if(billboard!=0){
   vec2 delta=vec2(xy.x,240.0-xy.y)-center;
   vec2 q=vec2(dot(delta,rot),dot(delta,vec2(-rot.y,rot.x)));
   if(any(greaterThanEqual(abs(q),vec2(12.0))))discard;
   t=sample3(q*0.625+7.5);pa=alpha_byte;
 }else {if(pa>255)discard;t=floor(texelFetch(i4,ivec2(nib,0),0).a*255.0+0.5);}
 float a=min(modulate(t,float(pa))+float(7u-magic[(p.x&3)|((p.y&3)<<2)]),255.0);
 if(a<float(threshold)-0.5)discard;
 if(mask_only!=0){outcol=vec4(1.0);return;}
 vec3 rgb=vec3(modulate(t,255.0),modulate(t,255.0),modulate(t,155.0))/255.0;
 float weight=a==255.0?1.0:floor(a/8.0)/32.0;
 outcol=vec4(rgb,weight);
}
'''
program = gl('glCreateProgram', U)()
for sh in (shader(0x8B31, vs), shader(0x8B30, fs)):
    gl('glAttachShader', None, U, U)(program, sh)
gl('glLinkProgram', None, U)(program)
ok = I(); gl('glGetProgramiv', None, U, U, C.POINTER(I))(program, 0x8B82, C.byref(ok)); assert ok.value
use = gl('glUseProgram', None, U); use(program)
loc = gl('glGetUniformLocation', I, U, C.c_char_p)
u1 = gl('glUniform1i', None, I, I); u2 = gl('glUniform2f', None, I, F, F)

def set1(n, value): u1(loc(program, n.encode()), int(value))
def set2(n, a, b): u2(loc(program, n.encode()), float(a), float(b))

tex = U(); gl('glGenTextures', None, I, C.POINTER(U))(1, C.byref(tex)); gl('glBindTexture', None, U, U)(0x0DE1, tex)
for param in (0x2801, 0x2800): gl('glTexParameteri', None, U, U, I)(0x0DE1, param, 0x2600)
i4 = np.repeat((np.arange(16, dtype=np.uint8)*17)[:, None], 4, axis=1)
gl('glTexImage2D', None, U, I, I, I, I, I, U, U, P)(0x0DE1, 0, 0x8058, 16, 1, 0, 0x1908, 0x1401, i4.ctypes.data)
# Synthetic asymmetric I4 texture expanded into RGBA8888. No retail assets.
sy,sx=np.indices((16,16)); mote_data=np.clip(15-np.maximum(abs(sx-7),abs(sy-8))*2,0,15)*17
mote_rgba=np.repeat(mote_data.astype(np.uint8)[...,None],4,axis=2)
mt=U();gl('glGenTextures',None,I,C.POINTER(U))(1,C.byref(mt));gl('glActiveTexture',None,U)(0x84C1);gl('glBindTexture',None,U,U)(0x0DE1,mt)
for param in (0x2801,0x2800): gl('glTexParameteri',None,U,U,I)(0x0DE1,param,0x2600)
for param in (0x2802,0x2803): gl('glTexParameteri',None,U,U,I)(0x0DE1,param,0x812F)
gl('glTexImage2D',None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,16,16,0,0x1908,0x1401,mote_rgba.ctypes.data)
set1('mote',1);gl('glActiveTexture',None,U)(0x84C0)
vao = U(); gl('glGenVertexArrays', None, I, C.POINTER(U))(1, C.byref(vao)); gl('glBindVertexArray', None, U)(vao)
viewport = gl('glViewport', None, I, I, I, I)
clearcolor = gl('glClearColor', None, F, F, F, F); clear = gl('glClear', None, U)
enable = gl('glEnable', None, U); disable = gl('glDisable', None, U)
gl('glBlendFunc', None, U, U)(0x0302, 0x0303)
disable(0x0BD0)  # GL_DITHER; RDP ordered alpha is explicit above.
draw = gl('glDrawArrays', None, U, I, I)
read = gl('glReadPixels', None, I, I, I, I, U, U, P)
magic = np.array([0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0], dtype=np.int32)
bg = np.array([13,47,83], dtype=np.int32)

# Independent byte-domain oracle. Products are nonnegative for I4*primitive.
def expect(t, pa, dither, ref, valid):
    alpha = np.minimum((t*pa+128)//256+dither, 255)
    accepted = valid & (alpha >= ref)
    weight = np.where(alpha == 255, 32, alpha//8)
    rgb = np.stack([(t*255+128)//256, (t*255+128)//256, (t*155+128)//256], axis=-1)
    out = (rgb*weight[...,None]+bg*(32-weight[...,None])+16)//32
    return accepted, np.where(accepted[...,None], out, bg)

def capture(w,h,mask):
    set1('mask_only', mask)
    if mask: disable(0x0BE2); clearcolor(0,0,0,1)
    else: enable(0x0BE2); clearcolor(*(bg/255),1)
    clear(0x4000); draw(4,0,3)
    out=np.empty((h,w,4),dtype=np.uint8);read(0,0,w,h,0x1908,0x1401,out.ctypes.data)
    assert gl('glGetError',U)()==0
    return out[::-1,:,:3].astype(np.int32)

checks=0; maxerr=0
for w,h in [(320,240),(640,480)]:
    viewport(0,0,w,h);set1('width',w);set1('i4',0)
    yy,xx=np.indices((h,w)); px=(xx*320)//w;py=(yy*240)//h
    dt=7-magic[(px&3)|((py&3)<<2)]
    cell=(py//4)*80+px//4;pa=cell//16; t=(cell%16)*17
    set1('billboard',0)
    for ref in [0,1,7,8,31,32,128,255]:
        set1('threshold',ref)
        mask,rgb=expect(t,np.minimum(pa,255),dt,ref,pa<=255)
        m=capture(w,h,1);assert np.array_equal(m[:,:,0]==255,mask),(w,ref,'mask')
        got=capture(w,h,0);err=int(np.abs(got-rgb).max());assert err<=1,(w,ref,err)
        checks+=w*h;maxerr=max(maxerr,err)
    # Fixed alpha per logical tick; three distinct poses with subpixel
    # movement/rotation. Sample points away from analytic texture bands
    # to avoid CPU/GPU floating-point tie ambiguity, not alpha boundaries.
    set1('billboard',1);set1('threshold',8)
    for pa0 in [0,8,20,40,80,140,220,255]:
        set1('alpha_byte',pa0)
        for k in (1,2,3):
            cx=147.25+k*0.61;cy=106.75+k*0.37;angle=k*0.113
            co=np.float32(np.cos(angle));si=np.float32(np.sin(angle));set2('center',cx,cy);set2('rot',co,si)
            dx=(xx+.5)*320/w-np.float32(cx);dy=(yy+.5)*240/h-np.float32(cy)
            qx=dx*co+dy*si;qy=-dx*si+dy*co
            radius=np.maximum(np.abs(qx),np.abs(qy)); sx=qx*.625+7.5;sy=qy*.625+7.5
            ix=np.floor(sx).astype(np.int32);iy=np.floor(sy).astype(np.int32)
            fx=np.floor((sx-ix)*32).astype(np.int32);fy=np.floor((sy-iy)*32).astype(np.int32)
            safe=(np.abs(sx*32-np.round(sx*32))>0.0001)&(np.abs(sy*32-np.round(sy*32))>0.0001)&(np.abs(radius-12)>0.0001)
            hi=fx+fy>=32
            def at(x,y):return mote_data[np.clip(y,0,15),np.clip(x,0,15)]
            c=at(ix+hi,iy+hi);vx=at(ix+1,iy);vy=at(ix,iy+1)
            wx=np.where(hi,32-fy,fx);wy=np.where(hi,32-fx,fy)
            texel=np.clip(c+(wx*(vx-c)+wy*(vy-c)+16)//32,0,255)
            mask,rgb=expect(texel,pa0,dt,8,radius<12)
            m=capture(w,h,1);assert np.array_equal((m[:,:,0]==255)[safe],mask[safe]),(w,pa0,k,'billboard mask')
            got=capture(w,h,0);err=int(np.abs(got-rgb)[safe].max());assert err<=1,(w,pa0,k,err)
            checks+=int(safe.sum());maxerr=max(maxerr,err)
    print(f'PASS {w}x{h}: eight thresholds, 4096 I4/alpha pairs, all 16 dither sites, 24 3-point-filtered billboard poses')
print(f'PASS: {checks} pixel cases, exact discard masks, max RGB error {maxerr}; GLES {gl("glGetString",C.c_char_p,U)(0x1F02).decode()} / {gl("glGetString",C.c_char_p,U)(0x1F01).decode()}')
