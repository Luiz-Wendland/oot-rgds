/* Host Mesa/llvmpipe GLES3 differential for the P3 exact shader profile.
 * NOT Mali and not a performance claim. Compares RGBA8 bytes of baseline
 * vs profile shaders over byte-domain uniforms, RGBA8 nearest textures,
 * wraps/filters and optionally a test-only vertex shader forcing cw=0 so
 * shade/uv become NaN (outside the finite interval-analysis domain). */
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const char *VS_OK=
"#version 300 es\nprecision highp float;\n"
"layout(location=0) in vec4 pos;layout(location=1) in vec4 uv;layout(location=2) in vec4 shade;\n"
"layout(location=3) in vec4 pose_a;layout(location=4) in vec4 pose_b;\n"
"uniform int replay_pose;out vec4 tc;out vec4 tcw;out vec4 colw;out float cw;\n"
"void main(){gl_Position=replay_pose==1?pose_a:replay_pose==2?pose_b:pos;tc=uv;cw=gl_Position.w;tcw=uv*cw;colw=shade*cw;}\n";
static const char *VS_NAN=
"#version 300 es\nprecision highp float;\n"
"layout(location=0) in vec4 pos;layout(location=1) in vec4 uv;layout(location=2) in vec4 shade;\n"
"layout(location=3) in vec4 pose_a;layout(location=4) in vec4 pose_b;\n"
"out vec4 tc;out vec4 tcw;out vec4 colw;out float cw;\n"
"void main(){gl_Position=vec4(pos.xy,0.0,1.0);tc=vec4(0.0);tcw=vec4(0.0);colw=vec4(0.0);cw=0.0;}\n";

static char *readf(const char *p){
    FILE *f=fopen(p,"rb");if(!f){perror(p);exit(2);}
    fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    char *b=malloc((size_t)n+1);if(!b)exit(2);
    if(fread(b,1,(size_t)n,f)!=(size_t)n)exit(2);
    b[n]=0;fclose(f);return b;
}
static uint32_t rs=1u;
static uint32_t rnd(void){rs^=rs<<13;rs^=rs>>17;rs^=rs<<5;return rs;}
static GLuint compile(GLenum t,const char *src){
    GLuint s=glCreateShader(t);glShaderSource(s,1,&src,0);glCompileShader(s);
    GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[4096];glGetShaderInfoLog(s,sizeof log,0,log);fprintf(stderr,"compile error: %s\n",log);exit(3);}
    return s;
}
static GLuint linkp(const char *vs,const char *frag){
    GLuint v=compile(GL_VERTEX_SHADER,vs),f=compile(GL_FRAGMENT_SHADER,frag);
    GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){char log[4096];glGetProgramInfoLog(p,sizeof log,0,log);fprintf(stderr,"link error: %s\n",log);exit(3);}
    glDeleteShader(v);glDeleteShader(f);return p;
}
static const char *unames[17]={"prim","env","fog","lod","plod","filter0","filter1","blending","alpha_ref","blend_weight","rdp_dither","rdp_width","decal_slope","replay_pose","decal_depth","tex0","tex1"};
typedef struct {GLuint prog;GLint u[17];} Prog;
static void setup_prog(Prog *P,const char *vs,const char *frag){
    P->prog=linkp(vs,frag);
    for(int i=0;i<17;i++)P->u[i]=glGetUniformLocation(P->prog,unames[i]);
}
static void upload_tex(int unit,int w,int h,const unsigned char *px,int wrap_s,int wrap_t){
    static const GLint wraps[3]={GL_REPEAT,GL_CLAMP_TO_EDGE,GL_MIRRORED_REPEAT};
    GLuint tex=0;
    static GLuint handles[2];
    if(!handles[unit])glGenTextures(1,&handles[unit]);
    tex=handles[unit];
    glActiveTexture(GL_TEXTURE0+(GLenum)unit);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wraps[wrap_s%3]);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wraps[wrap_t%3]);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
}
int main(int argc,char **argv){
    if(argc<3){fprintf(stderr,"usage: %s a.frag b.frag [trials] [seed] [nan=0/1]\n",argv[0]);return 2;}
    int trials=argc>3?atoi(argv[3]):4;
    rs=argc>4?(uint32_t)strtoul(argv[4],0,0):0x51a7c3u;
    int nan=argc>5?atoi(argv[5]):0;
    char *fa=readf(argv[1]),*fb=readf(argv[2]);
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if(!eglInitialize(d,0,0)){fprintf(stderr,"eglInitialize failed\n");return 4;}
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig c;EGLint nc=0;eglChooseConfig(d,ca,&c,1,&nc);
    const int W=320,H=240;
    EGLint pa[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    EGLSurface s=eglCreatePbufferSurface(d,c,pa);
    EGLint cx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,c,EGL_NO_CONTEXT,cx);
    eglMakeCurrent(d,s,s,ctx);
    GLuint fbo=0,target=0,depthrb=0;
    glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
    glGenRenderbuffers(1,&depthrb);glBindRenderbuffer(GL_RENDERBUFFER,depthrb);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,W,H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depthrb);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"FBO incomplete\n");return 4;}
    GLuint vao=0,vbo=0;glGenVertexArrays(1,&vao);glBindVertexArray(vao);
    glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,48*4,NULL,GL_STREAM_DRAW);
    for(int a=0;a<3;a++){glEnableVertexAttribArray((GLuint)a);
        glVertexAttribPointer((GLuint)a,4,GL_FLOAT,GL_FALSE,48,(void*)(intptr_t)(a*16));}
    Prog A,B;setup_prog(&A,nan?VS_NAN:VS_OK,fa);setup_prog(&B,nan?VS_NAN:VS_OK,fb);
    unsigned char *pa_buf=malloc((size_t)W*H*4),*pb_buf=malloc((size_t)W*H*4);
    unsigned char *imgs[2];imgs[0]=malloc(16*16*4);imgs[1]=malloc(16*16*4);
    for(int i=0;i<16*16*4;i++){imgs[0][i]=(unsigned char)(rnd()>>8);imgs[1][i]=(unsigned char)(rnd()>>8);}
    glViewport(0,0,W,H);
    long long diff_total=0,total=0;int mismatch_trials=0;
    for(int t=0;t<trials;t++){
        float prim[4],env[4],fog[4];
        for(int i=0;i<4;i++){prim[i]=(float)(rnd()%256);env[i]=(float)(rnd()%256);fog[i]=(float)(rnd()%256);}
        float lod=(float)(rnd()%256),plod=(float)(rnd()%256);
        int filter[2]={(t&1)?0:(int)(rnd()%4),(int)(rnd()%4)};
        int blending=rnd()&1;
        float alpha_ref=(float)(rnd()%256),blend_weight=(float)(rnd()%1024)/1024.0f;
        int rdither=(t%4)|((rnd()&0x3ffffff)<<2),rdpw=(t&1)?320:640;
        int wrap0=(int)(rnd()%3),wrap1=(int)(rnd()%3);
        if(t%3==0){ /* exercise constant-texture path/content invariance */
            unsigned char p[4]={(unsigned char)(rnd()%256),(unsigned char)(rnd()%256),
                (unsigned char)(rnd()%256),(unsigned char)(rnd()%256)};
            for(int i=0;i<16*16;i++)memcpy(imgs[0]+4*i,p,4);
        }else{
            for(int i=0;i<16*16*4;i++)imgs[0][i]=(unsigned char)(rnd()>>8);
        }
        if(nan){
            float v[48]={-1,-1,0,1, 0,0,0,0, 0,0,0,0,
                          1,-1,0,1, 0,0,0,0, 0,0,0,0,
                         -1, 1,0,1, 0,0,0,0, 0,0,0,0,
                          1, 1,0,1, 0,0,0,0, 0,0,0,0};
            glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferSubData(GL_ARRAY_BUFFER,0,sizeof v,v);
        }else{
            float x=(float)(rnd()%400-200)/200.0f,y=(float)(rnd()%400-200)/200.0f;
            float dx=(float)(rnd()%200+100)/200.0f,dy=(float)(rnd()%200+100)/200.0f;
            float u=(float)(rnd()%400-100)/50.0f,vv=(float)(rnd()%400-100)/50.0f;
            int extreme=(t==trials-1);
            float s0[4],s1[4],s2[4],s3[4];
            for(int k=0;k<4;k++){s0[k]=(float)(rnd()%1001)/1000.0f;
                s1[k]=(float)(rnd()%1001)/1000.0f;s2[k]=(float)(rnd()%1001)/1000.0f;
                s3[k]=(float)(rnd()%1001)/1000.0f;}
            if(extreme){for(int k=0;k<4;k++){s0[k]=-1.0f;s1[k]=2.0f;s2[k]=0.0f;s3[k]=1.0f;}}
            float verts[48]={
                x-dx,y-dy,0,1,  u,vv,0,1,  s0[0],s0[1],s0[2],s0[3],
                x+dx,y-dy,0,1,  u+1,vv,0,1,  s1[0],s1[1],s1[2],s1[3],
                x-dx,y+dy,0,1,  u,vv+1,0,1,  s2[0],s2[1],s2[2],s2[3],
                x+dx,y+dy,0,1,  u+1,vv+1,0,1,  s3[0],s3[1],s3[2],s3[3]
            };
            glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferSubData(GL_ARRAY_BUFFER,0,sizeof verts,verts);
        }
        for(int pass=0;pass<2;pass++){
            Prog *P=pass?&B:&A;
            glUseProgram(P->prog);
            GLint *u=P->u;
            if(u[0]>=0)glUniform4fv(u[0],1,prim);
            if(u[1]>=0)glUniform4fv(u[1],1,env);
            if(u[2]>=0)glUniform4fv(u[2],1,fog);
            if(u[3]>=0)glUniform1f(u[3],lod);
            if(u[4]>=0)glUniform1f(u[4],plod);
            if(u[5]>=0)glUniform1i(u[5],filter[0]);
            if(u[6]>=0)glUniform1i(u[6],filter[1]);
            if(u[7]>=0)glUniform1i(u[7],blending);
            if(u[8]>=0)glUniform1f(u[8],alpha_ref);
            if(u[9]>=0)glUniform1f(u[9],blend_weight);
            if(u[10]>=0)glUniform1i(u[10],rdither);
            if(u[11]>=0)glUniform1i(u[11],rdpw);
            if(u[12]>=0)glUniform1f(u[12],0.0f);
            if(u[13]>=0)glUniform1i(u[13],0);
            if(u[14]>=0)glUniform1i(u[14],2);
            if(u[15]>=0)glUniform1i(u[15],0);
            if(u[16]>=0)glUniform1i(u[16],1);
            upload_tex(0,16,16,imgs[0],wrap0,wrap1);
            upload_tex(1,16,16,imgs[1],wrap1,wrap0);
            glBindFramebuffer(GL_FRAMEBUFFER,fbo);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glClearColor(0.2f,0.4f,0.6f,0.8f);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pass?pb_buf:pa_buf);
        }
        long long diff=0;
        for(int i=0;i<W*H*4;i++)if(pa_buf[i]!=pb_buf[i])diff++;
        diff_total+=diff;total+=(long long)W*H*4;if(diff)mismatch_trials++;
    }
    GLenum err=glGetError();
    printf("trials=%d nan=%d mismatch_trials=%d diff_bytes=%lld/%lld glerr=0x%x renderer=%s\n",
        trials,nan,mismatch_trials,diff_total,total,err,(const char*)glGetString(GL_RENDERER));
    return mismatch_trials?1:(err!=GL_NO_ERROR);
}
