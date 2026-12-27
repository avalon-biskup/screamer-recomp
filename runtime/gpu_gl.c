// OpenGL 3.3 renderer for Linux: the same as gpu.m, in the same order. Drawing is written down and handed to OpenGL when a picture is
// finished. The game thread and the display thread have a context each and share the pictures; a fence says when one is ready.
// Every texture has its top row first, so what is drawn into one is drawn upside down in OpenGL's terms.
#ifdef __linux__
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gpu.h"
#include "port.h"
#define NP 8
#define GLF(X) X(ACTIVETEXTURE,ActiveTexture) X(ATTACHSHADER,AttachShader) X(BINDBUFFER,BindBuffer) X(BINDBUFFERRANGE,BindBufferRange) X(BINDFRAMEBUFFER,BindFramebuffer) X(BINDSAMPLER,BindSampler) X(BINDVERTEXARRAY,BindVertexArray) \
 X(BLENDFUNCSEPARATE,BlendFuncSeparate) X(BLITFRAMEBUFFER,BlitFramebuffer) X(BUFFERDATA,BufferData) X(CLIENTWAITSYNC,ClientWaitSync) X(COMPILESHADER,CompileShader) X(CREATEPROGRAM,CreateProgram) X(CREATESHADER,CreateShader) X(DELETESYNC,DeleteSync) \
 X(ENABLEVERTEXATTRIBARRAY,EnableVertexAttribArray) X(FENCESYNC,FenceSync) X(FRAMEBUFFERTEXTURE2D,FramebufferTexture2D) X(GENBUFFERS,GenBuffers) X(GENFRAMEBUFFERS,GenFramebuffers) X(GENSAMPLERS,GenSamplers) X(GENVERTEXARRAYS,GenVertexArrays) \
 X(GETPROGRAMINFOLOG,GetProgramInfoLog) X(GETPROGRAMIV,GetProgramiv) X(GETSHADERINFOLOG,GetShaderInfoLog) X(GETSHADERIV,GetShaderiv) X(GETUNIFORMBLOCKINDEX,GetUniformBlockIndex) X(GETUNIFORMLOCATION,GetUniformLocation) X(LINKPROGRAM,LinkProgram) \
 X(SAMPLERPARAMETERI,SamplerParameteri) X(SAMPLERPARAMETERF,SamplerParameterf) X(SHADERSOURCE,ShaderSource) X(UNIFORM1I,Uniform1i) X(UNIFORM4FV,Uniform4fv) X(UNIFORMBLOCKBINDING,UniformBlockBinding) X(USEPROGRAM,UseProgram) X(VERTEXATTRIBPOINTER,VertexAttribPointer) X(WAITSYNC,WaitSync)
#define GL1(X) X(void,BindTexture,(GLenum,GLuint)) X(void,Clear,(GLbitfield)) X(void,ClearColor,(GLfloat,GLfloat,GLfloat,GLfloat)) X(void,ColorMask,(GLboolean,GLboolean,GLboolean,GLboolean)) X(void,DeleteTextures,(GLsizei,const GLuint*)) X(void,Disable,(GLenum)) X(void,DrawArrays,(GLenum,GLint,GLsizei)) X(void,Enable,(GLenum)) \
 X(void,Finish,(void)) X(void,Flush,(void)) X(void,GenTextures,(GLsizei,GLuint*)) X(GLenum,GetError,(void)) X(void,GetIntegerv,(GLenum,GLint*)) X(const GLubyte*,GetString,(GLenum)) X(void,ReadPixels,(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)) X(void,Scissor,(GLint,GLint,GLsizei,GLsizei)) \
 X(void,TexImage2D,(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) X(void,TexParameteri,(GLenum,GLenum,GLint)) X(void,TexSubImage2D,(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*)) X(void,Viewport,(GLint,GLint,GLsizei,GLsizei))
#define X(U,n) static PFNGL##U##PROC g##n;
GLF(X)
#undef X
#define X(r,n,a) static r (APIENTRY*g##n)a;
GL1(X)
#undef X
static SDL_Window*win,*own; static SDL_GLContext gctx,dctx; static GLuint p_blit,p_3,p_q,vao3,vao0,vbo,ubo,smp[8],lin,none; static GLint u_smooth,u_qr,u_quv,align=256;
struct pic { GLuint t,f; int w,h; float asp; int sm; GLsync ok; int shown; }; static struct pic pic[NP]; static int cur=-1;       // finished pictures; cur = newest
static const char head_[]="#version 330 core\n",common_[]=
"uniform sampler2D x;\n"
"vec2 sharp(vec2 t){vec2 sz=vec2(textureSize(x,0)),p=t*sz,w=clamp(fwidth(p),1e-5,1.),f=floor(p-.5)+.5,k=clamp((p-f-.5)/w+.5,0.,1.);return (f+k)/sz;}\n"; // sharp-bilinear: whole pixels stay crisp, only the edges between them are blended
static const char vs_blit[]="out vec2 t;void main(){t=vec2(gl_VertexID<<1&2,gl_VertexID&2);gl_Position=vec4(t*vec2(2,-2)+vec2(-1,1),0,1);}";
static const char fs_blit[]="in vec2 t;out vec4 o;uniform int smooth_;void main(){vec2 u=sharp(t);o=vec4(texture(x,smooth_!=0?t:u).rgb,1);}";
static const char vs_q[]="out vec2 t;uniform vec4 qr,quv;void main(){vec2 k=vec2(gl_VertexID&1,gl_VertexID>>1);vec2 p=mix(qr.xy,qr.zw,k);gl_Position=vec4(p.x,-p.y,0,1);t=mix(quv.xy,quv.zw,k);}";
static const char fs_q[]="in vec2 t;out vec4 o;void main(){o=texture(x,sharp(t));}";
#define BLOCK "layout(std140) uniform G{uvec4 cc,ac,tc,flags;vec4 con,fog,chroma,range,view;vec4 fogt[16];};\n"
static const char vs_3[]=BLOCK "layout(location=0) in vec3 p;layout(location=1) in vec4 c;layout(location=2) in vec3 st;noperspective out vec4 ic;noperspective out vec3 it_;noperspective out float iw;\n"
"void main(){gl_Position=vec4((p.x+view.w)*view.x-1,p.y*view.y-1,0,1);ic=c/255;it_=st;iw=p.z;}";
static const char fs_3[]=BLOCK "noperspective in vec4 ic;noperspective in vec3 it_;noperspective in float iw;out vec4 o;\n"
"float sat(float v){return clamp(v,0.,1.);}\n"
"float fac(uint f,float l,float la,float oa,float ta,float t){float r=1;switch(f){case 0u:r=0;break;case 1u:r=l;break;case 2u:r=oa;break;case 3u:r=la;break;case 4u:r=ta;break;case 5u:r=t;break;case 9u:r=1-l;break;case 10u:r=1-oa;break;case 11u:r=1-la;break;case 12u:r=1-ta;break;case 13u:r=1-t;break;}return r;}\n"
"float fn(uint n,float f,float l,float o,float la){float r=l;switch(n){case 0u:r=0;break;case 2u:r=la;break;case 3u:r=f*o;break;case 4u:r=f*o+l;break;case 5u:r=f*o+la;break;case 6u:r=f*(o-l);break;case 7u:r=f*(o-l)+l;break;case 8u:r=f*(o-l)+la;break;case 9u:r=l-f*l;break;case 16u:r=la-f*l;break;}return r;}\n"
"vec3 c3(uint n,uint k,vec3 l,vec3 o,float la,float oa,float ta,vec3 t,bool inv){vec3 r=vec3(fn(n,fac(k,l.r,la,oa,ta,t.r),l.r,o.r,la),fn(n,fac(k,l.g,la,oa,ta,t.g),l.g,o.g,la),fn(n,fac(k,l.b,la,oa,ta,t.b),l.b,o.b,la));r=clamp(r,0.,1.);return inv?1-r:r;}\n"
"float c1(uint n,uint k,float l,float o,float ta,bool inv){float r=sat(fn(n,fac(k,l,l,o,ta,ta),l,o,l));return inv?1-r:r;}\n"
"float ft(float i){int n=int(i);return fogt[n>>2][n&3];}\n"
"float fogw(float w){w=clamp(w,1.0,52428.0);float e=floor(log2(w)),m=w/exp2(e),k=m>=1.6?3:m>=1.3333?2:m>=1.142857?1:0,i=min(e*4+k,62.0),a=exp2(3+floor(i/4))/(8-mod(i,4)),b=exp2(3+floor((i+1)/4))/(8-mod(i+1,4));return mix(ft(i),ft(i+1),sat((w-a)/(b-a)));}\n"
"bool atest(uint f,float a,float r){float v=roundEven(a*255);bool y=true;switch(f){case 0u:y=false;break;case 1u:y=v<r;break;case 2u:y=v==r;break;case 3u:y=v<=r;break;case 4u:y=v>r;break;case 5u:y=v!=r;break;case 6u:y=v>=r;break;}return y;}\n"
"void main(){vec4 it=clamp(ic,0.,1.),tx=vec4(0),t=texture(x,it_.xy/it_.z/range.xy);\n"
" if(flags.y!=0u){if((flags.y&2u)!=0u){if(t.a<0.5)discard;t=vec4(t.rgb/max(t.a,1e-3),1);}\n"      // colour-keyed: key texels were made transparent
"  tx.rgb=c3(tc.x,tc.y,t.rgb,vec3(0),t.a,0,t.a,t.rgb,(flags.x&4u)!=0u);tx.a=c1(tc.z,tc.w,t.a,0,t.a,(flags.x&8u)!=0u);}\n"
" vec3 cl=cc.z==1u?con.rgb:it.rgb,co=cc.w==1u?tx.rgb:cc.w==2u?con.rgb:it.rgb;float al=ac.z==1u?con.a:ac.z==2u?0:it.a,ao=ac.w==1u?tx.a:ac.w==2u?con.a:it.a;\n"
" o.rgb=c3(cc.x,cc.y,cl,co,al,ao,tx.a,tx.rgb,(flags.x&1u)!=0u);o.a=c1(ac.x,ac.y,al,ao,tx.a,(flags.x&2u)!=0u);\n"
" if(!atest(flags.z,o.a,float(flags.w)))discard;\n"
" if(fog.a>1.5)o.rgb=mix(o.rgb,fog.rgb,fogw(1/max(iw,1e-6)));else if(fog.a>0.5)o.rgb=mix(o.rgb,fog.rgb,it.a);}";
// Twice the size (--upscale): xBR, the same as in gpu.m, which explains it; here a rectangle is drawn into the larger texture
static const char fs_xbr[]="out vec4 o;uniform int cl;\n"
"vec4 px(ivec2 p){ivec2 s=textureSize(x,0);p.x=(cl&1)!=0?clamp(p.x,0,s.x-1):(p.x%s.x+s.x)%s.x;p.y=(cl&2)!=0?clamp(p.y,0,s.y-1):(p.y%s.y+s.y)%s.y;return texelFetch(x,p,0);}\n"
"float ds(vec4 a,vec4 b){vec4 d=a-b;float y=dot(d.rgb,vec3(.299,.587,.114));return abs(y)*48+abs((d.b-y)*.56)*7+abs((d.r-y)*.71)*6+abs(d.a)*48;}\n"
"bool ne(vec4 a,vec4 b){return ds(a,b)>.6;}\n"
"struct C{vec4 c;float own,side1,side2;};\n"
"C corner(ivec2 p,ivec2 u,ivec2 v){\n"
"#define P(i,j) px(p+u*(i)+v*(j))\n"
" vec4 E=P(0,0),F=P(1,0),H=P(0,1),I=P(1,1),B=P(0,-1),D=P(-1,0),Cc=P(1,-1),G=P(-1,1),F4=P(2,0),I4=P(2,1),H5=P(0,2),I5=P(1,2);C r=C(E,0,0,0);\n"
" if(!ne(E,H)||!ne(E,F))return r;float a=ds(E,Cc)+ds(E,G)+ds(I,F4)+ds(I,H5)+4*ds(H,F),b=ds(H,D)+ds(H,I5)+ds(F,I4)+ds(F,B)+4*ds(E,I);if(a>b)return r;\n"
" r.c=ds(E,F)<=ds(E,H)?F:H;r.own=.5;if(a>=b)return r;if(!((ne(F,B)&&ne(H,D))||(!ne(E,I)&&ne(F,I4)&&ne(H,I5))||!ne(E,G)||!ne(E,Cc)))return r;\n"
" float ke=ds(F,G),ki=ds(H,Cc);bool l=2*ke<=ki&&ne(E,G)&&ne(D,G),t=ke>=2*ki&&ne(E,Cc)&&ne(B,Cc);if(l&&t){r.own=.85;r.side1=r.side2=.25;}else if(l){r.own=.75;r.side1=.25;}else if(t){r.own=.75;r.side2=.25;}return r;}\n"
"void main(){ivec2 g=ivec2(gl_FragCoord.xy),p=g/2,s=(g&1)*2-1,u=ivec2(s.x,0),v=ivec2(0,s.y);vec4 c=px(p);C a=corner(p,u,v),b=corner(p,-u,v),d=corner(p,u,-v);\n"
" c=mix(c,b.c,b.side1);c=mix(c,d.c,d.side2);o=mix(c,a.c,a.own);}";
static GLuint shader(GLenum k,const char*a,const char*b){ const char*s[3]={head_,a,b}; GLuint h=gCreateShader(k); gShaderSource(h,3,s,0); gCompileShader(h); GLint ok; gGetShaderiv(h,GL_COMPILE_STATUS,&ok); if(!ok){ char l[2000]; gGetShaderInfoLog(h,sizeof l,0,l); fprintf(stderr,"gl: shader: %s\n",l); return 0; } return h; }
static GLuint program(const char*v,const char*f){ GLuint a=shader(GL_VERTEX_SHADER,"",v),b=shader(GL_FRAGMENT_SHADER,common_,f),p=gCreateProgram(); if(!a||!b)return 0; gAttachShader(p,a); gAttachShader(p,b); gLinkProgram(p); GLint ok; gGetProgramiv(p,GL_LINK_STATUS,&ok); if(!ok){ char l[2000]; gGetProgramInfoLog(p,sizeof l,0,l); fprintf(stderr,"gl: program: %s\n",l); return 0; } gUseProgram(p); gUniform1i(gGetUniformLocation(p,"x"),0); return p; }
static GLuint texture(int w,int h,GLint inner,GLenum fmt,int levels,const uint32_t*const*px){ GLuint t; gGenTextures(1,&t); gBindTexture(GL_TEXTURE_2D,t); for(int k=0;k<levels;k++)gTexImage2D(GL_TEXTURE_2D,k,inner,w>>k?w>>k:1,h>>k?h>>k:1,0,fmt,GL_UNSIGNED_BYTE,px?px[k]:0); gTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,levels-1); return t; }
static GLuint target(GLuint t){ GLuint f; gGenFramebuffers(1,&f); gBindFramebuffer(GL_FRAMEBUFFER,f); gFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0); return f; }
void gpu_ask(void){ SDL_SetHint(SDL_HINT_VIDEO_FORCE_EGL,"1"); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0); SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,0); }
static void err(const char*w){ static int n; GLenum e=gGetError(); if(e&&n++<20)fprintf(stderr,"gl: %s: error %x\n",w,e); }
static int bad(const char*w){ fprintf(stderr,"gl: %s: %s\n",w,SDL_GetError()); return 0; }
int gpu_start(void*w){ win=w; SDL_Window*first=win;
    if(!first){ if(!SDL_WasInit(SDL_INIT_VIDEO)){ SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"offscreen"); if(!SDL_Init(SDL_INIT_VIDEO))return bad("video"); } gpu_ask(); first=own=SDL_CreateWindow("",64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN); if(!first)return bad("window"); }    // (tests)
    gctx=SDL_GL_CreateContext(first); if(!gctx)return bad("OpenGL 3.3");
#define X(U,n) if(!(g##n=(PFNGL##U##PROC)SDL_GL_GetProcAddress("gl" #n)))return bad(#n);
    GLF(X)
#undef X
#define X(r,n,a) if(!(g##n=(r(APIENTRY*)a)SDL_GL_GetProcAddress("gl" #n)))return bad(#n);
    GL1(X)
#undef X
    fprintf(stderr,"gl: %s, %s\n",(const char*)gGetString(GL_RENDERER),(const char*)gGetString(GL_VERSION));
    if(!(p_blit=program(vs_blit,fs_blit))||!(p_3=program(vs_3,fs_3))||!(p_q=program(vs_q,fs_q)))return 0;
    u_smooth=gGetUniformLocation(p_blit,"smooth_"); u_qr=gGetUniformLocation(p_q,"qr"); u_quv=gGetUniformLocation(p_q,"quv"); gUniformBlockBinding(p_3,gGetUniformBlockIndex(p_3,"G"),0); gGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT,&align);
    int an=SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic")||SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic"); gGenSamplers(8,smp); gGenSamplers(1,&lin);
    for(int i=0;i<9;i++){ GLuint s=i==8?lin:smp[i]; int l=i==8||i&1; gSamplerParameteri(s,GL_TEXTURE_MIN_FILTER,l?GL_LINEAR_MIPMAP_LINEAR:GL_NEAREST_MIPMAP_LINEAR); gSamplerParameteri(s,GL_TEXTURE_MAG_FILTER,l?GL_LINEAR:GL_NEAREST); if(i<8&&i&1&&an)gSamplerParameterf(s,0x84fe/*GL_TEXTURE_MAX_ANISOTROPY*/,8); gSamplerParameteri(s,GL_TEXTURE_WRAP_S,i&2||i==8?GL_CLAMP_TO_EDGE:GL_REPEAT); gSamplerParameteri(s,GL_TEXTURE_WRAP_T,i&4||i==8?GL_CLAMP_TO_EDGE:GL_REPEAT); }
    uint32_t zero=0; const uint32_t*z=&zero; none=texture(1,1,GL_RGBA8,GL_RGBA,1,&z);
    gGenBuffers(1,&vbo); gGenBuffers(1,&ubo); gGenVertexArrays(1,&vao0); gGenVertexArrays(1,&vao3); gBindVertexArray(vao3); gBindBuffer(GL_ARRAY_BUFFER,vbo);
    const int at[3]={0,12,28},k[3]={3,4,3}; for(GLuint i=0;i<3;i++){ gEnableVertexAttribArray(i); gVertexAttribPointer(i,k[i],GL_FLOAT,GL_FALSE,sizeof(gvert),(void*)(size_t)at[i]); }
    gDisable(GL_DITHER); gActiveTexture(GL_TEXTURE0); GLenum e=gGetError(); if(e){ fprintf(stderr,"gl: error %x\n",e); return 0; }
    if(!win)return 1;
    // the display thread draws to the window; this one needs a window of its own that is never shown (SDL has no way without one)
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1); dctx=SDL_GL_CreateContext(win); if(!dctx)return bad("second context"); SDL_GL_MakeCurrent(win,0);
    own=SDL_CreateWindow("",64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN); if(!own||!SDL_GL_MakeCurrent(own,gctx))return bad("context"); return 1; }

// Waiting for the display must never stall the game (its sound interrupts run on the same thread).
// Pictures wait in a line for their time; one without a time is shown at once and replaces whatever waits.
struct due { int p; uint64_t at; };
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static struct due line[NP]; static int lh,ln,bw,bh; static double vs_at,vs_per;
static void leave(void){ pic[line[lh].p].shown--; lh=(lh+1)%NP; ln--; }      // (mx held)
static int fresh(void){ pthread_mutex_lock(&mx); int i=cur; for(int k=0;k<NP;k++){ i=(i+1)%NP; if(!pic[i].shown)break; } pthread_mutex_unlock(&mx); if(pic[i].ok){ gDeleteSync(pic[i].ok); pic[i].ok=0; } return cur=i; }  // the oldest that nobody is looking at
static void finished(struct pic*p,float asp,int sm){ p->asp=asp; p->sm=sm; p->ok=gFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0); gFlush(); err("picture"); }
static void size(struct pic*p,int w,int h){ if(p->w==w&&p->h==h)return; if(p->t)gDeleteTextures(1,&p->t); p->t=texture(w,h,GL_RGBA8,GL_BGRA,1,0); if(!p->f)p->f=target(p->t); else { gBindFramebuffer(GL_FRAMEBUFFER,p->f); gFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,p->t,0); } p->w=w; p->h=h; }
static GLuint p_x; static GLint u_cl;
static int can_twice(int w,int h){ if(!opt_upscale||w<8||h<8||w>1024||h>1024)return 0; static int tried; if(!tried){ tried=1; p_x=program(vs_blit,fs_xbr); if(p_x)u_cl=gGetUniformLocation(p_x,"cl"); else fprintf(stderr,"gl: no upscaling\n"); } return p_x!=0; }
// Texture a, w x h, into framebuffer f. What is written down sets all it needs when it is drawn (flush), so nothing has to be put back.
static void twice(GLuint a,GLuint f,int w,int h,int edge){ gBindFramebuffer(GL_FRAMEBUFFER,f); gViewport(0,0,2*w,2*h); gDisable(GL_SCISSOR_TEST); gDisable(GL_BLEND); gColorMask(1,1,1,1); gUseProgram(p_x); gUniform1i(u_cl,edge); gBindVertexArray(vao0); gBindSampler(0,0); gBindTexture(GL_TEXTURE_2D,a); gDrawArrays(GL_TRIANGLES,0,3); }
void gpu_image(const uint32_t*px,int w,int h,float aspect,int smooth){ struct pic*p=&pic[fresh()];
    if(can_twice(w,h)){ static GLuint in; static int iw,ih; if(iw!=w||ih!=h){ if(in)gDeleteTextures(1,&in); in=texture(w,h,GL_RGBA8,GL_BGRA,1,0); iw=w; ih=h; } gBindTexture(GL_TEXTURE_2D,in); gTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_BGRA,GL_UNSIGNED_BYTE,px); size(p,2*w,2*h); twice(in,p->f,w,h,3); finished(p,aspect,smooth); return; }
    size(p,w,h); gBindTexture(GL_TEXTURE_2D,p->t); gTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_BGRA,GL_UNSIGNED_BYTE,px); finished(p,aspect,smooth); }
static void*shower(void*q){ (void)q; if(!SDL_GL_MakeCurrent(win,dctx)){ bad("display"); return 0; } if(!SDL_GL_SetSwapInterval(1))bad("vsync"); GLuint va; gGenVertexArrays(1,&va); gBindVertexArray(va); gUseProgram(p_blit); gBindSampler(0,lin); gDisable(GL_DITHER);
    for(;;){ pthread_mutex_lock(&mx);
        for(;;){ while(!ln)pthread_cond_wait(&cv,&mx); uint64_t n=real_ns(),at=line[lh].at; if(at<=n+200000)break; uint64_t d=at-n>1000000?1000000:at-n; pthread_mutex_unlock(&mx); nap_real(d); pthread_mutex_lock(&mx); }
        while(ln>1&&line[(lh+1)%NP].at<=real_ns())leave();   // late: the older one is dropped
        struct pic*p=&pic[line[lh].p]; p->shown++; leave(); int nw=bw,nh=bh; pthread_mutex_unlock(&mx);
        double W=nw,H=nh,a=p->asp; if(W/H>a)W=round(H*a);else H=round(W/a);
        gWaitSync(p->ok,0,GL_TIMEOUT_IGNORED); gDisable(GL_SCISSOR_TEST); gViewport(0,0,nw,nh); gClearColor(0,0,0,1); gClear(GL_COLOR_BUFFER_BIT); gViewport((int)floor((nw-W)/2),(int)floor((nh-H)/2),(int)W,(int)H); gBindTexture(GL_TEXTURE_2D,p->t); gUniform1i(u_smooth,p->sm); gDrawArrays(GL_TRIANGLES,0,3); gFinish();
        // A swap that has to wait ends when the display takes its next picture: that is its beat. One that needn't wait says nothing.
        uint64_t t0=real_ns(); if(!SDL_GL_SwapWindow(win)){ static int once; if(!once++)bad("swap"); } uint64_t t1=real_ns(); pthread_mutex_lock(&mx); p->shown--; if(t1-t0>1500000&&t1-t0<45000000)vs_at=(double)t1/1e9; pthread_mutex_unlock(&mx); }
    return 0; }
void gpu_refresh(double per){ pthread_mutex_lock(&mx); vs_per=per; pthread_mutex_unlock(&mx); }
int gpu_vsync(double*at,double*per){ pthread_mutex_lock(&mx); *at=vs_at; *per=vs_per; pthread_mutex_unlock(&mx); return *at>0&&*per>0; }
void gpu_show(int64_t delay){ if(!win||cur<0)return; int w,h; if(!SDL_GetWindowSizeInPixels(win,&w,&h)||w<16||h<16)return;
    pthread_mutex_lock(&mx); static int up; if(!up){ up=1; pthread_t t; pthread_create(&t,0,shower,0); pthread_detach(t); }
    while(ln&&(delay<=0||ln>=NP-3))leave(); line[(lh+ln++)%NP]=(struct due){cur,delay>0?real_ns()+(uint64_t)delay:0}; pic[cur].shown++; bw=w; bh=h; pthread_mutex_unlock(&mx); pthread_cond_signal(&cv); }
static void fetch(GLuint f,int x,int y,int w,int h,uint32_t*out){ gBindFramebuffer(GL_READ_FRAMEBUFFER,f); gReadPixels(x,y,w,h,GL_BGRA,GL_UNSIGNED_BYTE,out); }
int gpu_shot(const char*f){ if(cur<0)return 0; struct pic*p=&pic[cur]; size_t n=(size_t)p->w*(size_t)p->h; FILE*o=fopen(f,"wb"); if(!o)return 0; uint32_t*px=malloc(n*4); fetch(p->f,0,0,p->w,p->h,px); for(size_t i=0;i<n;i++)px[i]|=0xff000000;
    uint8_t hd[54]={'B','M'}; uint32_t v=54+(uint32_t)(n*4); memcpy(hd+2,&v,4); v=54; memcpy(hd+10,&v,4); v=40; memcpy(hd+14,&v,4); int32_t d=p->w; memcpy(hd+18,&d,4); d=-p->h; memcpy(hd+22,&d,4); hd[26]=1; hd[28]=32; fwrite(hd,1,54,o); fwrite(px,4,n,o); fclose(o); free(px); return 1; }

// ---- 3D scene
struct cmd { int kind; uint32_t blend; int sc[4]; GLuint tex; int smp; uint32_t ub; int first,n; float q[8]; };       // kind 0: triangles, 1: a rectangle, 2: clear to a colour (q)
static struct cmd*cmds; static int nc,ac_; static gvert*vs; static int nv,av; static uint8_t*us; static uint32_t nu,au;
static GLuint buf[2],bfb[2]; static int bb,gw=640,gh=480,pw,ph; static float gext;
static GLuint*texs; static int ntex,atex; static uint32_t freeids[65536]; static int nfree; static GLuint*gone; static int ngone,agone;
#define ROOM(p,n,a,k) do{ if((n)+(k)>(a)){ (a)=((n)+(k))*2; (p)=realloc((p),(size_t)(a)*sizeof*(p)); if(!(p)){ fprintf(stderr,"gpu: out of memory\n"); exit(1); } } }while(0)
static struct cmd*add(int kind){ ROOM(cmds,nc,ac_,1); struct cmd*k=&cmds[nc++]; memset(k,0,sizeof*k); k->kind=kind; k->sc[2]=pw; k->sc[3]=ph; return k; }
static GLenum bf(uint32_t f,int s){ switch(f){ case 0:return GL_ZERO; case 1:return GL_SRC_ALPHA; case 2:return s?GL_DST_COLOR:GL_SRC_COLOR; case 3:return GL_DST_ALPHA; case 4:return GL_ONE; case 5:return GL_ONE_MINUS_SRC_ALPHA; case 6:return s?GL_ONE_MINUS_DST_COLOR:GL_ONE_MINUS_SRC_COLOR; case 7:return GL_ONE_MINUS_DST_ALPHA; case 15:return GL_SRC_ALPHA_SATURATE; } return GL_ONE; }
#define QUAD 0x10054u       // blend: one, one minus source alpha
#define COPY 0x10004u
// Everything written down so far is drawn into framebuffer F of W x H.
static void flush(GLuint f,int w,int h){
    if(nc){ gBindFramebuffer(GL_FRAMEBUFFER,f); gViewport(0,0,w,h); gEnable(GL_SCISSOR_TEST);
        if(nv){ gBindBuffer(GL_ARRAY_BUFFER,vbo); gBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)((size_t)nv*sizeof*vs),vs,GL_STREAM_DRAW); gBindBuffer(GL_UNIFORM_BUFFER,ubo); gBufferData(GL_UNIFORM_BUFFER,nu,us,GL_STREAM_DRAW); }
        int kind=-1,sc[4]={-1,0,0,0}; uint32_t bl=~0u,ub=~0u; GLuint tx=~0u,sm=~0u;
        for(int i=0;i<nc;i++){ const struct cmd*k=&cmds[i]; if(memcmp(sc,k->sc,16)){ memcpy(sc,k->sc,16); gScissor(sc[0],sc[1],sc[2]-sc[0],sc[3]-sc[1]); }
            if(k->kind==2){ gColorMask(1,1,1,1); bl=~0u; gClearColor(k->q[0],k->q[1],k->q[2],1); gClear(GL_COLOR_BUFFER_BIT); continue; }
            if(k->kind!=kind){ kind=k->kind; gUseProgram(kind?p_q:p_3); gBindVertexArray(kind?vao0:vao3); }
            if(k->blend!=bl){ bl=k->blend; GLboolean on=!(bl>>8&1); GLenum s=bf(bl&15,1),d=bf(bl>>4&15,0); gColorMask(on,on,on,0); if(s==GL_ONE&&d==GL_ZERO)gDisable(GL_BLEND); else { gEnable(GL_BLEND); gBlendFuncSeparate(s,d,GL_ZERO,GL_ONE); } }
            GLuint t=k->tex?k->tex:none,q=kind?lin:smp[k->smp]; if(t!=tx){ tx=t; gBindTexture(GL_TEXTURE_2D,t); } if(q!=sm){ sm=q; gBindSampler(0,q); }
            if(kind){ gUniform4fv(u_qr,1,k->q); gUniform4fv(u_quv,1,k->q+4); gDrawArrays(GL_TRIANGLE_STRIP,0,4); }
            else { if(k->ub!=ub){ ub=k->ub; gBindBufferRange(GL_UNIFORM_BUFFER,0,ubo,ub,sizeof(struct gstate)); } gDrawArrays(GL_TRIANGLES,k->first,k->n); } }
        gBindSampler(0,0); gColorMask(1,1,1,1); gDisable(GL_SCISSOR_TEST); }
    nc=nv=0; nu=0; if(ngone){ gDeleteTextures(ngone,gone); ngone=0; } }
static void draw_now(void){ flush(bfb[bb],pw,ph); }
static void clear3(uint32_t c){ struct cmd*k=add(2); k->q[0]=(float)(c>>16&255)/255.f; k->q[1]=(float)(c>>8&255)/255.f; k->q[2]=(float)(c&255)/255.f; }
void gpu_scene(int w,int h,float ext,int lines){ int nw=(int)lrint((w+2*ext)*lines/h)&~1; if(nc&&(!buf[0]||nw!=pw||lines!=ph))draw_now(); gw=w;gh=h;gext=ext; if(buf[0]&&nw==pw&&lines==ph)return; pw=nw;ph=lines; for(int i=0;i<2;i++){ if(buf[i])gDeleteTextures(1,&buf[i]); buf[i]=texture(pw,ph,GL_RGBA8,GL_BGRA,1,0); if(!bfb[i])bfb[i]=target(buf[i]); else { gBindFramebuffer(GL_FRAMEBUFFER,bfb[i]); gFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,buf[i],0); } bb=i; clear3(0); draw_now(); } }
static void need(void){ if(!buf[0])gpu_scene(gw,gh,gext,960); }
static void drop(GLuint t){ if(t){ ROOM(gone,ngone,agone,1); gone[ngone++]=t; } }       // (what was written down may still need it)
static int entry(int no,GLuint t){ if(!no){ if(nfree)no=(int)freeids[--nfree]; else { if(!ntex)ntex=1; ROOM(texs,ntex,atex,1); texs[ntex]=t; return ntex++; } } drop(texs[no]); texs[no]=t; return no; }
// smoke, dust and shadows: one colour that fades out (see gpu.m)
static int soft(const uint32_t*p,int n){ uint32_t c=0; int any=0; for(int i=0;i<n;i++)if(p[i]>>24){ if(!any){any=1;c=p[i]&0xffffff;} else if((p[i]&0xffffff)!=c)return 0; } return 1; }
int gpu_tex(int no,const uint32_t*const*lv,int n,int w,int h){ int m=1; for(int k=w>h?w:h;k>1;k>>=1)m++; if(n>m)n=m;
    if(can_twice(w,h)&&!soft(lv[0],w*h)){ const uint32_t*l[17]={0}; memcpy(l+1,lv,(size_t)n*sizeof*l); static GLuint f; GLuint a=texture(w,h,GL_RGBA8,GL_RGBA,1,lv),t=texture(2*w,2*h,GL_RGBA8,GL_RGBA,n+1,l);     // (the original stays below the larger one, for the distance)
        if(!f)f=target(t); else { gBindFramebuffer(GL_FRAMEBUFFER,f); gFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0); } twice(a,f,w,h,gpu_edge); gDeleteTextures(1,&a); return entry(no,t); }
    return entry(no,texture(w,h,GL_RGBA8,GL_RGBA,n,lv)); }
void gpu_tex_free(int no){ if(no>0&&nfree<65536){ drop(texs[no]); texs[no]=0; freeids[nfree++]=(uint32_t)no; } }
void gpu_draw(const struct gstate*s,int no,int filter,int cl,uint32_t blend,const int clip[4],const gvert*v,int n){
    need(); if(n<=0)return; float kx=(float)pw/(gw+2*gext),ky=(float)ph/gh; int full=clip[0]<=0&&clip[2]>=gw,x0=full?0:(int)lrintf((clip[0]+gext)*kx),y0=(int)lrintf(clip[1]*ky),x1=full?pw:(int)lrintf((clip[2]+gext)*kx),y1=(int)lrintf(clip[3]*ky);
    if(x0<0)x0=0; if(y0<0)y0=0; if(x1>pw)x1=pw; if(y1>ph)y1=ph; if(x1<=x0||y1<=y0){x0=y0=0;x1=y1=1;}
    struct gstate g=*s; g.view[0]=2/(gw+2*gext); g.view[1]=2.f/gh; g.view[2]=0; g.view[3]=gext; static uint32_t last; uint32_t step=((uint32_t)sizeof g+(uint32_t)align-1)/(uint32_t)align*(uint32_t)align;
    if(!nu||memcmp(us+last,&g,sizeof g)){ ROOM(us,nu,au,step); last=nu; memcpy(us+nu,&g,sizeof g); nu+=step; }
    ROOM(vs,nv,av,n); memcpy(vs+nv,v,(size_t)n*sizeof*v); int first=nv; nv+=n; GLuint t=no?texs[no]:0; int q=no?(filter&1)|(cl&3)<<1:0,sc[4]={x0,y0,x1,y1};
    if(nc){ struct cmd*l=&cmds[nc-1]; if(l->kind==0&&l->blend==(blend&511)&&l->tex==t&&l->smp==q&&l->ub==last&&!memcmp(l->sc,sc,16)&&l->first+l->n==first){ l->n+=n; return; } }    // more of the same
    struct cmd*k=add(0); k->blend=blend&511; memcpy(k->sc,sc,16); k->tex=t; k->smp=q; k->ub=last; k->first=first; k->n=n; }
int gpu_picture(int w,int h,const uint32_t*px){ need(); return entry(0,texture(w,h,GL_RGBA8,GL_BGRA,1,&px)); }
void gpu_quad(int no,int x,int y,int w,int h,float shift){ need(); float a=2/(gw+2*gext),b=2.f/gh; struct cmd*k=add(1); k->blend=QUAD; k->tex=texs[no]; const float q[8]={(x+shift+gext)*a-1,1-y*b,(x+w+shift+gext)*a-1,1-(y+h)*b,0,0,1,1}; memcpy(k->q,q,32); }
void gpu_clear(uint32_t c){ need(); clear3(c); }
void gpu_swap(void){ need(); draw_now(); struct pic*p=&pic[fresh()]; size(p,pw,ph); gBindFramebuffer(GL_READ_FRAMEBUFFER,bfb[bb]); gBindFramebuffer(GL_DRAW_FRAMEBUFFER,p->f); gBlitFramebuffer(0,0,pw,ph,0,0,pw,ph,GL_COLOR_BUFFER_BIT,GL_NEAREST); finished(p,(float)pw/ph,1); bb^=1; }
void gpu_read(int x,int y,int w,int h,uint32_t*out){ memset(out,0,(size_t)w*(size_t)h*4); if(!buf[bb]||x<0||y<0||x+w>gw||y+h>gh)return; draw_now(); static GLuint t,f; static int tw,th; if(tw!=gw||th!=gh){ if(t)gDeleteTextures(1,&t); t=texture(gw,gh,GL_RGBA8,GL_BGRA,1,0); if(!f)f=target(t); else { gBindFramebuffer(GL_FRAMEBUFFER,f); gFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0); } tw=gw; th=gh; }
    float u=gext/(gw+2*gext); struct cmd*k=add(1); k->sc[2]=gw; k->sc[3]=gh; k->blend=COPY; k->tex=buf[bb]; const float q[8]={-1,1,1,-1,u,0,1-u,1}; memcpy(k->q,q,32); flush(f,gw,gh); fetch(f,x,y,w,h,out); }
#endif
