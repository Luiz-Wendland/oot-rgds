#!/usr/bin/env python3
"""Deterministic host GLES3/llvmpipe golden pixel probe for Phase III.

Renders only synthetic geometry (no ROM/assets/game) in a surfaceless EGL
context and writes raw RGBA8 buffers per fixed scenario. The caller
(golden_hashes.py) stores/compares SHA-256 hashes plus the GL renderer string.
"""
from __future__ import annotations
import ctypes as C
import ctypes.util
import os
import sys
from pathlib import Path

os.environ.setdefault("EGL_PLATFORM", "surfaceless")
os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
os.environ.setdefault("GALLIUM_DRIVER", "llvmpipe")
os.environ.setdefault("__EGL_VENDOR_LIBRARY_FILENAMES", "/usr/share/glvnd/egl_vendor.d/50_mesa.json")
P, I, U, F, B = C.c_void_p, C.c_int, C.c_uint, C.c_float, C.c_ubyte

def load_egl():
    for name in ("libEGL.so.1", ctypes.util.find_library("EGL"), "libEGL.so"):
        if not name:
            continue
        try:
            return C.CDLL(name)
        except OSError:
            continue
    raise RuntimeError("libEGL not available")

def egl_fn(E, name, result, *args):
    f = getattr(E, name)
    f.restype = result
    f.argtypes = args
    return f

def gl_fn(get, name, result, *args):
    addr = get(name.encode())
    if not addr:
        raise RuntimeError(f"missing GL function {name}")
    return C.CFUNCTYPE(result, *args)(addr)

def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: golden_gl_probe.py OUTDIR")
    outdir = Path(sys.argv[1])
    outdir.mkdir(parents=True, exist_ok=True)
    E = load_egl()
    get_display = egl_fn(E, "eglGetDisplay", P, P)
    init = egl_fn(E, "eglInitialize", U, P, C.POINTER(I), C.POINTER(I))
    bind_api = egl_fn(E, "eglBindAPI", U, U)
    choose = egl_fn(E, "eglChooseConfig", U, P, C.POINTER(I), C.POINTER(P), I, C.POINTER(I))
    pbuffer = egl_fn(E, "eglCreatePbufferSurface", P, P, P, C.POINTER(I))
    create = egl_fn(E, "eglCreateContext", P, P, P, P, C.POINTER(I))
    make_current = egl_fn(E, "eglMakeCurrent", U, P, P, P, P)
    proc = egl_fn(E, "eglGetProcAddress", P, C.c_char_p)
    terminate = egl_fn(E, "eglTerminate", U, P)
    destroy_ctx = egl_fn(E, "eglDestroyContext", U, P, P)
    destroy_surf = egl_fn(E, "eglDestroySurface", U, P, P)
    get_error = egl_fn(E, "eglGetError", I)
    term = lambda *v: (I * (len(v) + 1))(*v, 0x3038)

    d = get_display(None)
    if not d:
        return 3
    major, minor = I(), I()
    if not init(d, C.byref(major), C.byref(minor)):
        return 3
    if not bind_api(0x30A0):
        return 3
    cfg, n = P(), I()
    attrs = term(0x3033, 1, 0x3040, 0x40, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 24)
    if not choose(d, attrs, C.byref(cfg), 1, C.byref(n)) or not n.value:
        return 3
    W, H = 320, 240
    surf = pbuffer(d, cfg, term(0x3057, W, 0x3056, H))
    if not surf:
        return 3
    ctx = create(d, cfg, None, term(0x3098, 3))
    if not ctx or not make_current(d, surf, surf, ctx):
        return 3
    get = proc
    try:
        gl = lambda name, res, *args: gl_fn(get, name, res, *args)
        get_string = gl("glGetString", C.c_char_p, U)
        get_error_gl = gl("glGetError", U)
        viewport = gl("glViewport", None, I, I, I, I)
        clear_color = gl("glClearColor", None, F, F, F, F)
        clear = gl("glClear", None, U)
        enable = gl("glEnable", None, U)
        disable = gl("glDisable", None, U)
        scissor = gl("glScissor", None, I, I, I, I)
        depth_mask = gl("glDepthMask", None, B)
        depth_func = gl("glDepthFunc", None, U)
        blend_func = gl("glBlendFunc", None, U, U)
        cull_face = gl("glCullFace", None, U)
        front_face = gl("glFrontFace", None, U)
        draw_arrays = gl("glDrawArrays", None, U, I, I)
        read_pixels = gl("glReadPixels", None, I, I, I, I, U, U, P)
        gen_vao = gl("glGenVertexArrays", None, I, C.POINTER(U))
        bind_vao = gl("glBindVertexArray", None, U)
        gen_buf = gl("glGenBuffers", None, I, C.POINTER(U))
        bind_buf = gl("glBindBuffer", None, U, U)
        buffer_data = gl("glBufferData", None, U, C.c_ssize_t, P, U)
        enable_attr = gl("glEnableVertexAttribArray", None, U)
        attrib_ptr = gl("glVertexAttribPointer", None, U, I, U, B, I, P)
        use_prog = gl("glUseProgram", None, U)
        uniform1f = gl("glUniform1f", None, I, F)
        uniform1i = gl("glUniform1i", None, I, I)
        uniform4f = gl("glUniform4f", None, I, F, F, F, F)
        uniform2f = gl("glUniform2f", None, I, F, F)
        create_shader = gl("glCreateShader", U, U)
        shader_source = gl("glShaderSource", None, U, I, C.POINTER(C.c_char_p), C.POINTER(I))
        compile_shader = gl("glCompileShader", None, U)
        get_shaderiv = gl("glGetShaderiv", None, U, U, C.POINTER(I))
        get_shader_log = gl("glGetShaderInfoLog", None, U, I, C.POINTER(I), P)
        create_program = gl("glCreateProgram", U)
        attach = gl("glAttachShader", None, U, U)
        link = gl("glLinkProgram", None, U)
        get_programiv = gl("glGetProgramiv", None, U, U, C.POINTER(I))
        loc = gl("glGetUniformLocation", I, U, C.c_char_p)
        gen_tex = gl("glGenTextures", None, I, C.POINTER(U))
        active_tex = gl("glActiveTexture", None, U)
        bind_tex = gl("glBindTexture", None, U, U)
        tex_param = gl("glTexParameteri", None, U, U, I)
        tex_image = gl("glTexImage2D", None, U, I, I, I, I, I, U, U, P)
        pix_store = gl("glPixelStorei", None, U, I)
        renderer = (get_string(0x1F01) or b"").decode("utf-8", "replace")
        version = (get_string(0x1F02) or b"").decode("utf-8", "replace")
        info = f"renderer={renderer}\nversion={version}\n".encode()
        (outdir / "gl_info.bin").write_bytes(info)

        def compile_prog(vs_src, fs_src):
            shaders = []
            for kind, text in ((0x8B31, vs_src), (0x8B30, fs_src)):
                sh = create_shader(kind)
                src = C.c_char_p(text.encode())
                shader_source(sh, 1, C.byref(src), None)
                compile_shader(sh)
                ok = I()
                get_shaderiv(sh, 0x8B81, C.byref(ok))
                if not ok.value:
                    logbuf = C.create_string_buffer(4096)
                    get_shader_log(sh, 4096, None, C.cast(logbuf, P))
                    raise RuntimeError(f"shader compile failed {kind}: {logbuf.value.decode()}")
                shaders.append(sh)
            p = create_program()
            for sh in shaders:
                attach(p, sh)
            link(p)
            ok = I()
            get_programiv(p, 0x8B82, C.byref(ok))
            assert ok.value, "program link failed"
            return p

        vao = U(); vbo = U()
        gen_vao(1, C.byref(vao)); gen_buf(1, C.byref(vbo))
        bind_vao(vao)
        bind_buf(0x8892, vbo)
        pix_store(0x0CF5, 1)

        def read_to(name, append=False):
            buf = (B * (W * H * 4))()
            read_pixels(0, 0, W, H, 0x1908, 0x1401, C.cast(buf, P))
            assert get_error_gl() == 0
            mode = "ab" if append else "wb"
            with open(outdir / name, mode) as f:
                f.write(bytes(buf))

        def draw_positions(program, verts, color, threshold=-1.0, fog=None, fa=None):
            use_prog(program)
            uniform4f(loc(program, b"color"), *color)
            cutloc = loc(program, b"cutoff")
            if cutloc >= 0:
                uniform1f(cutloc, float(threshold if threshold >= 0 else 0.0))
            if fog is not None:
                uniform4f(loc(program, b"fog_color"), *fog)
                uniform1f(loc(program, b"fa"), float(fa))
            buf = (F * (len(verts) * 4))(*[float(x) for v in verts for x in v])
            bind_buf(0x8892, vbo)
            buffer_data(0x8892, C.sizeof(buf), C.cast(buf, P), 0x88E0)
            attrib_ptr(0, 4, 0x1406, 0, 16, None)
            enable_attr(0)
            draw_arrays(4, 0, len(verts))

        def draw_uv(program, verts_uv):
            use_prog(program)
            buf = (F * (len(verts_uv) * 6))(*[float(x) for v in verts_uv for x in v])
            bind_buf(0x8892, vbo)
            buffer_data(0x8892, C.sizeof(buf), C.cast(buf, P), 0x88E0)
            attrib_ptr(0, 4, 0x1406, 0, 24, None)
            enable_attr(0)
            attrib_ptr(1, 2, 0x1406, 0, 24, C.c_void_p(16))
            enable_attr(1)
            draw_arrays(4, 0, len(verts_uv))

        vs_color = "#version 300 es\nlayout(location=0) in vec4 p;void main(){gl_Position=p;}\n"
        fs_color = ("#version 300 es\nprecision highp float;uniform vec4 color;uniform float cutoff;"
                    "out vec4 outcol;void main(){if(color.a<cutoff)discard;outcol=color;}\n")
        vs_uv = ("#version 300 es\nlayout(location=0) in vec4 p;layout(location=1) in vec2 uv;"
                 "out vec2 vuv;void main(){gl_Position=p;vuv=uv;}\n")
        fs_uv = ("#version 300 es\nprecision highp float;precision highp sampler2D;uniform sampler2D tex;in vec2 vuv;"
                 "out vec4 outcol;void main(){outcol=texture(tex,vuv);}\n")
        fs_fog = ("#version 300 es\nprecision highp float;uniform vec4 color;uniform vec4 fog_color;"
                  "uniform float fa;out vec4 outcol;void main(){vec3 cr=floor(color.rgb*255.0+0.5);"
                  "vec3 fr=floor(fog_color.rgb*255.0+0.5);"
                  "outcol=vec4(floor((fr*fa+cr*(32.0-fa))/32.0)/255.0,color.a);}\n")
        p_color = compile_prog(vs_color, fs_color)
        p_fog = compile_prog(vs_color, fs_fog)

        def reset(state=0):
            disable(0x0C11); disable(0x0BE2); disable(0x0B44); disable(0x0BD0); disable(0x0B71)
            depth_mask(1); depth_func(0x0203); blend_func(0x0302, 0x0303)
            scissor(0, 0, W, H)
            viewport(0, 0, W, H)
            clear_color(13 / 255.0, 47 / 255.0, 83 / 255.0, 1.0)
            depth_mask(1)
            clear(0x4000 | 0x0100)

        # 1. Alpha 0/255/threshold extremes + LEQUAL depth + ordered blend.
        reset()
        enable(0x0B71); depth_func(0x0203); depth_mask(1)
        quad = [(-0.8, -0.8, 0.0, 1.0), (0.8, -0.8, 0.0, 1.0), (-0.8, 0.8, 0.0, 1.0), (-0.8, 0.8, 0.0, 1.0),
                (0.8, -0.8, 0.0, 1.0), (0.8, 0.8, 0.0, 1.0)]
        draw_positions(p_color, quad, (0.2, 0.6, 0.9, 1.0))
        enable(0x0BE2); depth_mask(0)
        for color, cut in [((1, 0, 0, 0.0), 0.0), ((0, 1, 0, 0.5), 0.5), ((0, 0, 1, 0.5), 0.5),
                           ((1, 1, 0, 127 / 255.0), 128 / 255.0), ((1, 0, 1, 128 / 255.0), 128 / 255.0),
                           ((1, 1, 1, 1.0), 1.0)]:
            draw_positions(p_color, quad, color, threshold=cut)
        # Depth extremes: z=-1/0/1 with LEQUAL and no write, then write.
        depth_mask(1); disable(0x0BE2)
        for z, col in [(-1.0, (0.1, 0.2, 0.3, 1.0)), (1.0, (0.9, 0.1, 0.1, 1.0)),
                       (0.0, (0.1, 0.9, 0.1, 1.0)), (-1.0, (0.3, 0.3, 0.9, 1.0))]:
            draw_positions(p_color, [(-0.5, -0.5, z, 1.0), (0.5, -0.5, z, 1.0), (-0.5, 0.5, z, 1.0)], col)
        read_to("gl_alpha_depth.bin")

        # 2. Negative coordinates, clipping edges, scissor limits.
        reset()
        enable(0x0C11)
        scissor(-20, 10, 80, 60)
        enable(0x0BE2); depth_mask(0)
        draw_positions(p_color, [(-4, -4, 0, 1), (-0.2, -4, 0, 1), (-0.2, 4, 0, 1),
                                 (-4, -4, 0, 1), (-4, 4, 0, 1), (-0.2, 4, 0, 1)], (1, 0.5, 0, 0.75))
        scissor(0, 0, 0, 0)
        draw_positions(p_color, quad, (1, 1, 1, 1))
        scissor(-100, -200, 500, 700)
        draw_positions(p_color, [(0.97, -1.2, -0.99, 1), (1.2, 1.1, 0.99, 1), (-0.3, 1.2, 1.1, 1)], (0.2, 1, 0.2, 0.5))
        read_to("gl_clip_negative.bin")

        # 3. Texture wrap/clamp/mirror + constant 1x1 + CI-filled 4x4 border.
        p_uv = compile_prog(vs_uv, fs_uv)
        tex = U(); gen_tex(1, C.byref(tex)); active_tex(0x84C0); bind_tex(0x0DE1, tex)
        tex_param(0x0DE1, 0x2801, 0x2600); tex_param(0x0DE1, 0x2800, 0x2600)
        dec = []
        for v in (0x0000, 0x7FFF, 0x8000, 0xFFFF, 0x7C00, 0x03E0, 0x001F, 0xF800,
                  0x0421, 0x7BDE, 0x0010, 0x7FEF, 0x4000, 0x2000, 0x1000, 0x0800):
            r, g, b = v >> 11, (v >> 6) & 31, (v >> 1) & 31
            dec.extend([(r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255 if v & 1 else 0])
        texbytes = (B * 64)(*dec)
        tex_image(0x0DE1, 0, 0x8058, 4, 4, 0, 0x1908, 0x1401, C.cast(texbytes, P))
        uvquad = [(-1, -1, 0, 1, -1.5, -1.5), (1, -1, 0, 1, 2.5, -1.5), (-1, 1, 0, 1, -1.5, 2.5),
                  (-1, 1, 0, 1, -1.5, 2.5), (1, -1, 0, 1, 2.5, -1.5), (1, 1, 0, 1, 2.5, 2.5)]
        reset()
        use_prog(p_uv); uniform1i(loc(p_uv, b"tex"), 0)
        reset()
        u0_path = outdir / "gl_texture_wrap.bin"
        if u0_path.exists():
            u0_path.unlink()
        for wrap_s in (0x2901, 0x812F, 0x8370):
            for wrap_t in (0x2901, 0x812F):
                reset()
                tex_param(0x0DE1, 0x2802, wrap_s); tex_param(0x0DE1, 0x2803, wrap_t)
                draw_uv(p_uv, uvquad)
                read_to("gl_texture_wrap.bin", append=True)
        # 1x1 constant texture with same wrap, separate vector in same file at end.
        one = (B * 4)(12, 34, 56, 78)
        tex_image(0x0DE1, 0, 0x8058, 1, 1, 0, 0x1908, 0x1401, C.cast(one, P))
        reset(); draw_uv(p_uv, uvquad); read_to("gl_texture_wrap.bin", append=True)

        # 4. RDP5-style fog weights at 0/1/8/16/31/32.
        reset()
        for fa in (0.0, 1.0, 8.0, 16.0, 31.0, 32.0):
            reset()
            draw_positions(p_fog, quad, (0.8, 0.4, 0.2, 0.75), fog=(0.1, 0.5, 0.9, 1.0), fa=fa)
            read_to("gl_fog.bin", append=True) if fa != 0.0 else read_to("gl_fog.bin")
        # 5. Culling / winding.
        reset()
        enable(0x0B44); cull_face(0x0405); front_face(0x0901)
        tri_ccw = [(0.0, 0.7, 0.0, 1.0), (0.7, -0.7, 0.0, 1.0), (-0.7, -0.7, 0.0, 1.0)]
        tri_cw = [tri_ccw[0], tri_ccw[2], tri_ccw[1]]
        draw_positions(p_color, tri_ccw, (1, 0, 0, 1))
        draw_positions(p_color, tri_cw, (0, 1, 0, 1))
        front_face(0x0900)
        draw_positions(p_color, tri_ccw, (0, 0, 1, 1))
        read_to("gl_culling.bin")

        # 6. documented expected_gap witness: GLES blend rounding (FID-06).
        reset()
        enable(0x0BE2); depth_mask(0); blend_func(0x0302, 0x0303)
        draw_positions(p_color, quad, (200 / 255.0, 100 / 255.0, 50 / 255.0, 0.5))
        draw_positions(p_color, quad, (30 / 255.0, 180 / 255.0, 220 / 255.0, 0.5))
        read_to("gl_gap_blend_rounding.bin")

        return 0
    finally:
        try:
            make_current(d, None, None, None)
            destroy_ctx(d, ctx)
            destroy_surf(d, surf)
            terminate(d)
        except Exception:
            pass

if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"GL probe unavailable: {exc}", file=sys.stderr)
        raise SystemExit(3)
