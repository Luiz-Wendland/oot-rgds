#ifndef RGDS_GL_DISPATCH_H
#define RGDS_GL_DISPATCH_H
/* Minimal GLES 3 ABI declarations for the standalone, header-free tests.
 * The runtime supplies addresses from SDL_GL_GetProcAddress or EGL. */
#include <stdint.h>
#include <stddef.h>
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef ptrdiff_t GLsizeiptr;
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_VERSION 0x1F02
#define GL_RENDERER 0x1F01
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_FLOAT 0x1406
#define GL_UNSIGNED_BYTE 0x1401
#define GL_SHORT 0x1402
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_DEPTH_COMPONENT 0x1902
#define GL_TRIANGLES 0x0004
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_NEAREST 0x2600
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MIRRORED_REPEAT 0x8370
#define GL_REPEAT 0x2901
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT 0x8CD6
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_COLOR 0x1800
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_DEPTH_TEST 0x0B71
#define GL_SCISSOR_TEST 0x0C11
#define GL_BLEND 0x0BE2
#define GL_CULL_FACE 0x0B44
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_LEQUAL 0x0203
#define GL_ALWAYS 0x0207
#define GL_ZERO 0
#define GL_ONE 1
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_NO_ERROR 0
#define GL_CONTEXT_LOST 0x0507
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_VIEWPORT 0x0BA2
#define GL_SCISSOR_BOX 0x0C10
#define GL_DEPTH_WRITEMASK 0x0B72
#define GL_COLOR_WRITEMASK 0x0C23
#define GL_DEPTH_CLEAR_VALUE 0x0B73
#define GL_DEPTH_FUNC 0x0B74
#define GL_COLOR_CLEAR_VALUE 0x0C22
#define GL_POLYGON_OFFSET_FACTOR 0x8038
#define GL_POLYGON_OFFSET_UNITS 0x2A00
#define GL_BLEND_SRC_RGB 0x80C9
#define GL_BLEND_DST_RGB 0x80C8
#define GL_BLEND_SRC_ALPHA 0x80CB
#define GL_BLEND_DST_ALPHA 0x80CA
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_DITHER 0x0BD0
#define GL_SAMPLER_BINDING 0x8919
#define RGDS_GL_FUNCTIONS(X) \
X(const unsigned char*,GetString,(GLenum)) \
X(GLenum,GetError,(void)) \
X(void,GetIntegerv,(GLenum,GLint*)) \
X(void,GetFloatv,(GLenum,GLfloat*)) \
X(GLboolean,IsEnabled,(GLenum)) \
X(GLboolean,IsTexture,(GLuint)) \
X(GLboolean,IsFramebuffer,(GLuint)) \
X(GLboolean,IsProgram,(GLuint)) \
X(GLuint,CreateShader,(GLenum)) \
X(void,ShaderSource,(GLuint,GLsizei,const char*const*,const GLint*)) \
X(void,CompileShader,(GLuint)) \
X(void,GetShaderiv,(GLuint,GLenum,GLint*)) \
X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei*,char*)) \
X(void,DeleteShader,(GLuint)) \
X(GLuint,CreateProgram,(void)) \
X(void,AttachShader,(GLuint,GLuint)) \
X(void,LinkProgram,(GLuint)) \
X(void,GetProgramiv,(GLuint,GLenum,GLint*)) \
X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei*,char*)) \
X(void,DeleteProgram,(GLuint)) \
X(void,UseProgram,(GLuint)) \
X(GLint,GetUniformLocation,(GLuint,const char*)) \
X(void,Uniform1i,(GLint,GLint)) \
X(void,Uniform1f,(GLint,GLfloat)) \
X(void,Uniform4f,(GLint,GLfloat,GLfloat,GLfloat,GLfloat)) \
X(void,GenBuffers,(GLsizei,GLuint*)) \
X(void,DeleteBuffers,(GLsizei,const GLuint*)) \
X(void,BindBuffer,(GLenum,GLuint)) \
X(void,BufferData,(GLenum,GLsizeiptr,const void*,GLenum)) \
X(void,GenVertexArrays,(GLsizei,GLuint*)) \
X(void,DeleteVertexArrays,(GLsizei,const GLuint*)) \
X(void,BindVertexArray,(GLuint)) \
X(void,EnableVertexAttribArray,(GLuint)) \
X(void,VertexAttribPointer,(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*)) \
X(void,DrawArrays,(GLenum,GLint,GLsizei)) \
X(void,GenTextures,(GLsizei,GLuint*)) \
X(void,DeleteTextures,(GLsizei,const GLuint*)) \
X(void,GenSamplers,(GLsizei,GLuint*)) \
X(void,DeleteSamplers,(GLsizei,const GLuint*)) \
X(void,SamplerParameteri,(GLuint,GLenum,GLint)) \
X(void,BindSampler,(GLuint,GLuint)) \
X(void,ActiveTexture,(GLenum)) \
X(void,BindTexture,(GLenum,GLuint)) \
X(void,TexParameteri,(GLenum,GLenum,GLint)) \
X(void,TexImage2D,(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
X(void,TexSubImage2D,(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*)) \
X(void,PixelStorei,(GLenum,GLint)) \
X(void,GenFramebuffers,(GLsizei,GLuint*)) \
X(void,DeleteFramebuffers,(GLsizei,const GLuint*)) \
X(void,BindFramebuffer,(GLenum,GLuint)) \
X(void,InvalidateFramebuffer,(GLenum,GLsizei,const GLenum*)) \
X(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint)) \
X(GLenum,CheckFramebufferStatus,(GLenum)) \
X(void,GenRenderbuffers,(GLsizei,GLuint*)) \
X(void,DeleteRenderbuffers,(GLsizei,const GLuint*)) \
X(void,BindRenderbuffer,(GLenum,GLuint)) \
X(void,RenderbufferStorage,(GLenum,GLenum,GLsizei,GLsizei)) \
X(void,FramebufferRenderbuffer,(GLenum,GLenum,GLenum,GLuint)) \
X(void,Enable,(GLenum)) \
X(void,Disable,(GLenum)) \
X(void,DepthFunc,(GLenum)) \
X(void,DepthMask,(GLboolean)) \
X(void,ColorMask,(GLboolean,GLboolean,GLboolean,GLboolean)) \
X(void,PolygonOffset,(GLfloat,GLfloat)) \
X(void,BlendFunc,(GLenum,GLenum)) \
X(void,BlendFuncSeparate,(GLenum,GLenum,GLenum,GLenum)) \
X(void,Viewport,(GLint,GLint,GLsizei,GLsizei)) \
X(void,Scissor,(GLint,GLint,GLsizei,GLsizei)) \
X(void,ClearColor,(GLfloat,GLfloat,GLfloat,GLfloat)) \
X(void,ClearDepthf,(GLfloat)) \
X(void,Clear,(GLbitfield)) \
X(void,ReadPixels,(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*))
struct rgds_gl_dispatch {
#define DECL(ret,name,args) ret (*name) args;
RGDS_GL_FUNCTIONS(DECL)
#undef DECL
};
#endif
