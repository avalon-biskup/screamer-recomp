#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gpu.h"
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static CAMetalLayer*layer; static id<MTLRenderPipelineState> blit; static id<MTLSamplerState> samp[2];
#define NP 8
static id<MTLTexture> pic[NP]; static int cur; static float picasp[NP]; static int picsmooth[NP];   // finished pictures; cur = newest
static NSString*src=@"#include <metal_stdlib>\nusing namespace metal; struct V{float4 p[[position]];float2 t;};"
 "vertex V vs(uint i[[vertex_id]]){float2 t=float2((i<<1)&2,i&2);V v;v.p=float4(t*float2(2,-2)+float2(-1,1),0,1);v.t=t;return v;}"
 // sharp-bilinear: whole pixels stay crisp, only the edges between them are blended
 "fragment float4 fs(V v[[stage_in]],texture2d<float> x[[texture(0)]],constant int&smooth[[buffer(0)]]){constexpr sampler s(filter::linear,address::clamp_to_edge);"
 "if(smooth)return float4(x.sample(s,v.t).rgb,1); float2 sz=float2(x.get_width(),x.get_height()),p=v.t*sz,w=clamp(fwidth(p),1e-5,1.),f=floor(p-.5)+.5; float2 k=clamp((p-f-.5)/w+.5,0.,1.);return float4(x.sample(s,(f+k)/sz).rgb,1);}";
static id<MTLTexture> target(int w,int h,MTLStorageMode m){ MTLTextureDescriptor*t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO]; t.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget; t.storageMode=m; return [dev newTextureWithDescriptor:t]; }
int gpu_start(void*l){ @autoreleasepool {
    layer=(__bridge CAMetalLayer*)l; dev=MTLCreateSystemDefaultDevice(); if(!dev)return 0; q=[dev newCommandQueue]; NSError*e=nil;
    if(layer){ layer.device=dev; layer.pixelFormat=MTLPixelFormatBGRA8Unorm; layer.displaySyncEnabled=YES; layer.framebufferOnly=YES; }
    id<MTLLibrary> lib=[dev newLibraryWithSource:src options:nil error:&e]; if(!lib){fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String);return 0;}
    MTLRenderPipelineDescriptor*p=[MTLRenderPipelineDescriptor new]; p.vertexFunction=[lib newFunctionWithName:@"vs"]; p.fragmentFunction=[lib newFunctionWithName:@"fs"]; p.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    blit=[dev newRenderPipelineStateWithDescriptor:p error:&e]; if(!blit){fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String);return 0;}
    return 1; } }
// ---- twice the size (--upscale): xBR (Hyllian's method), which rounds slanting edges off instead of blurring them. Run once for each
// texture as it is loaded; Screamer draws its own pictures, so there it is the whole picture. Only here, not in the other two renderers.
static NSString*srcx=@"#include <metal_stdlib>\nusing namespace metal; typedef texture2d<float,access::read> R; typedef texture2d<float,access::write> W;\n" R"(
// a pixel; past the edge as the texture is used: held (bit 0: across, 1: down) or repeated
static float4 px(R t,int2 p,uint cl){int2 s=int2(t.get_width(),t.get_height());p.x=cl&1?clamp(p.x,0,s.x-1):(p.x%s.x+s.x)%s.x;p.y=cl&2?clamp(p.y,0,s.y-1):(p.y%s.y+s.y)%s.y;return t.read(uint2(p));}
static float ds(float4 a,float4 b){float4 d=a-b;float y=dot(d.rgb,float3(.299,.587,.114));return abs(y)*48+abs((d.b-y)*.56)*7+abs((d.r-y)*.71)*6+abs(d.a)*48;}
static bool ne(float4 a,float4 b){return ds(a,b)>.6;}
struct C{float4 c;float own,side1,side2;}; // blend colour; weights of the corner and of its two neighbours
static C corner(R x,int2 p,int2 u,int2 v,uint cl){
#define P(i,j) px(x,p+u*(i)+v*(j),cl)
 float4 E=P(0,0),F=P(1,0),H=P(0,1),I=P(1,1),B=P(0,-1),D=P(-1,0),Cc=P(1,-1),G=P(-1,1),F4=P(2,0),I4=P(2,1),H5=P(0,2),I5=P(1,2);C r;r.c=E;r.own=r.side1=r.side2=0;
 if(!ne(E,H)||!ne(E,F))return r;float a=ds(E,Cc)+ds(E,G)+ds(I,F4)+ds(I,H5)+4*ds(H,F),b=ds(H,D)+ds(H,I5)+ds(F,I4)+ds(F,B)+4*ds(E,I);if(a>b)return r;
 r.c=ds(E,F)<=ds(E,H)?F:H;r.own=.5;if(a>=b)return r;if(!((ne(F,B)&&ne(H,D))||(!ne(E,I)&&ne(F,I4)&&ne(H,I5))||!ne(E,G)||!ne(E,Cc)))return r;
 float ke=ds(F,G),ki=ds(H,Cc);bool l=2*ke<=ki&&ne(E,G)&&ne(D,G),t=ke>=2*ki&&ne(E,Cc)&&ne(B,Cc);if(l&&t){r.own=.85;r.side1=r.side2=.25;}else if(l){r.own=.75;r.side1=.25;}else if(t){r.own=.75;r.side2=.25;}return r;}
kernel void xbr(R x[[texture(0)]],W o[[texture(1)]],constant uint&cl[[buffer(0)]],uint2 g[[thread_position_in_grid]]){
 int2 p=int2(g/2);int2 s=int2(g&1)*2-1;int2 u=int2(s.x,0),v=int2(0,s.y);float4 c=px(x,p,cl);C a=corner(x,p,u,v,cl),b=corner(x,p,-u,v,cl),d=corner(x,p,u,-v,cl);
 c=mix(c,b.c,b.side1);c=mix(c,d.c,d.side2);c=mix(c,a.c,a.own);o.write(c,g);}
)";
static id<MTLComputePipelineState> xbr;
static void twice(id<MTLTexture> a,id<MTLTexture> o,uint32_t edge){ NSUInteger w=a.width*2,h=a.height*2; id<MTLCommandBuffer> cb=[q commandBuffer]; id<MTLComputeCommandEncoder> e=[cb computeCommandEncoder]; [e setComputePipelineState:xbr]; [e setTexture:a atIndex:0]; [e setTexture:o atIndex:1]; [e setBytes:&edge length:4 atIndex:0];
    [e dispatchThreads:MTLSizeMake(w,h,1) threadsPerThreadgroup:MTLSizeMake(16,16,1)]; [e endEncoding]; [cb commit]; }       // ahead of whatever is drawn with it: that is committed later
static int can_twice(int w,int h){ if(!opt_upscale||w<8||h<8||w>1024||h>1024)return 0; static int tried; if(!tried){ tried=1; NSError*e=nil; id<MTLLibrary> l=[dev newLibraryWithSource:srcx options:nil error:&e]; if(l)xbr=[dev newComputePipelineStateWithFunction:[l newFunctionWithName:@"xbr"] error:&e]; if(!xbr)fprintf(stderr,"metal: no upscaling: %s\n",e.localizedDescription.UTF8String); } return xbr!=nil; }
void gpu_image(const uint32_t*px,int w,int h,float aspect,int smooth){ @autoreleasepool {
    cur=(cur+1)%NP; picasp[cur]=aspect; picsmooth[cur]=smooth;
    if(can_twice(w,h)){ static id<MTLTexture> in[NP]; id<MTLTexture> a=in[cur],o=pic[cur]; if(!a||(int)a.width!=w||(int)a.height!=h)in[cur]=a=target(w,h,MTLStorageModeShared);
        if(!o||(int)o.width!=2*w||(int)o.height!=2*h||!(o.usage&MTLTextureUsageShaderWrite)){ MTLTextureDescriptor*t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:2*w height:2*h mipmapped:NO]; t.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite; t.storageMode=MTLStorageModePrivate; pic[cur]=o=[dev newTextureWithDescriptor:t]; }
        [a replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:px bytesPerRow:(NSUInteger)w*4]; twice(a,o,3); return; }
    if(!pic[cur]||(int)pic[cur].width!=w||(int)pic[cur].height!=h||pic[cur].storageMode!=MTLStorageModeShared)pic[cur]=target(w,h,MTLStorageModeShared);
    [pic[cur] replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:px bytesPerRow:(NSUInteger)w*4]; } }
// Waiting for the display must never stall the game (its sound interrupts run on the same thread).
// Pictures wait in a line for their time; one without a time is shown at once and replaces whatever waits.
struct due { __unsafe_unretained id<MTLTexture> t; float asp; int sm; uint64_t at; };
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static struct due line[NP]; static id<MTLTexture> hold[NP]; static int lh,ln; static CGSize bds; static double vs_at,vs_per;
static uint64_t real_ns(void){ return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
static void*shower(void*u){ (void)u; pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0);
    for(;;){ @autoreleasepool{ pthread_mutex_lock(&mx);
        for(;;){ while(!ln)pthread_cond_wait(&cv,&mx); uint64_t n=real_ns(),at=line[lh].at; if(at<=n+200000)break; struct timespec d={0,(long)((at-n)>20000000?20000000:at-n)}; pthread_cond_timedwait_relative_np(&cv,&mx,&d); }
        while(ln>1&&line[(lh+1)%NP].at<=real_ns()){ lh=(lh+1)%NP; ln--; }   // late: the older one is dropped
        struct due f=line[lh]; id<MTLTexture> t=hold[lh]; lh=(lh+1)%NP; ln--; CGSize ds=bds; pthread_mutex_unlock(&mx);
        id<CAMetalDrawable> dr=[layer nextDrawable]; if(!dr)continue; double W=ds.width,H=ds.height,a=f.asp; int sm=f.sm; if(W/H>a)W=round(H*a);else H=round(W/a);
        id<MTLCommandBuffer> cb=[q commandBuffer]; MTLRenderPassDescriptor*r=[MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture=dr.texture; r.colorAttachments[0].loadAction=MTLLoadActionClear; r.colorAttachments[0].storeAction=MTLStoreActionStore; r.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,1);
        id<MTLRenderCommandEncoder> en=[cb renderCommandEncoderWithDescriptor:r]; [en setRenderPipelineState:blit]; [en setViewport:(MTLViewport){floor((ds.width-W)/2),floor((ds.height-H)/2),W,H,0,1}]; [en setFragmentTexture:t atIndex:0]; [en setFragmentBytes:&sm length:4 atIndex:0]; [en drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [en endEncoding];
        [dr addPresentedHandler:^(id<MTLDrawable> d){ double p=d.presentedTime; if(p>0){ pthread_mutex_lock(&mx); vs_at=p; pthread_mutex_unlock(&mx); } }];
        [cb presentDrawable:dr]; [cb commit]; } } return 0; }
void gpu_refresh(double per){ pthread_mutex_lock(&mx); vs_per=per; pthread_mutex_unlock(&mx); }
int gpu_vsync(double*at,double*per){ pthread_mutex_lock(&mx); *at=vs_at; *per=vs_per; pthread_mutex_unlock(&mx); return *at>0&&*per>0; }
void gpu_show(int64_t delay){ @autoreleasepool {
    if(!layer||!pic[cur])return; CGSize b=layer.bounds.size; CGFloat k=layer.contentsScale; CGSize ds=CGSizeMake(round(b.width*k),round(b.height*k)); if(ds.width<16||ds.height<16)return; if(!CGSizeEqualToSize(layer.drawableSize,ds))layer.drawableSize=ds;
    static int up; if(!up){ up=1; pthread_t t; pthread_create(&t,0,shower,0); pthread_detach(t); }
    pthread_mutex_lock(&mx); if(delay<=0)ln=0; if(ln>=NP-3){ lh=(lh+1)%NP; ln--; } int i=(lh+ln++)%NP; hold[i]=pic[cur]; line[i]=(struct due){0,picasp[cur],picsmooth[cur],delay>0?real_ns()+(uint64_t)delay:0}; bds=ds; pthread_cond_signal(&cv); pthread_mutex_unlock(&mx); } }
int gpu_shot(const char*f){ @autoreleasepool { id<MTLTexture> t=pic[cur]; if(!t)return 0; NSUInteger w=t.width,h=t.height; id<MTLBuffer> b=[dev newBufferWithLength:w*h*4 options:MTLResourceStorageModeShared]; id<MTLCommandBuffer> cb=[q commandBuffer]; id<MTLBlitCommandEncoder> e=[cb blitCommandEncoder];
    [e copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(w,h,1) toBuffer:b destinationOffset:0 destinationBytesPerRow:w*4 destinationBytesPerImage:w*h*4]; [e endEncoding]; [cb commit]; [cb waitUntilCompleted];
    FILE*o=fopen(f,"wb"); if(!o)return 0; uint8_t hd[54]={'B','M'}; uint32_t v=54+(uint32_t)(w*h*4); memcpy(hd+2,&v,4); v=54; memcpy(hd+10,&v,4); v=40; memcpy(hd+14,&v,4); int32_t d=(int32_t)w; memcpy(hd+18,&d,4); d=-(int32_t)h; memcpy(hd+22,&d,4); hd[26]=1; hd[28]=32; fwrite(hd,1,54,o); fwrite(b.contents,4,w*h,o); fclose(o); return 1; } }

// ---- 3D scene
static NSString*src3=@"#include <metal_stdlib>\n" R"(
using namespace metal;
struct G{uint4 cc,ac,tc,flags;float4 con,fog,chroma,range,view;float fogt[64];};
struct I{packed_float3 p;packed_float4 c;packed_float3 t;};
struct V{float4 p[[position]];float4 c[[center_no_perspective]];float3 t[[center_no_perspective]];float w[[center_no_perspective]];};
vertex V v3(uint i[[vertex_id]],constant I*v[[buffer(0)]],constant G&g[[buffer(1)]]){I a=v[i];V o;o.p=float4((a.p[0]+g.view.w)*g.view.x-1,1-a.p[1]*g.view.y,0.5,1);o.c=float4(a.c)/255;o.t=float3(a.t);o.w=a.p[2];return o;}
static float fac(uint f,float l,float la,float oa,float ta,float tc){switch(f){case 0:return 0;case 1:return l;case 2:return oa;case 3:return la;case 4:return ta;case 5:return tc;case 9:return 1-l;case 10:return 1-oa;case 11:return 1-la;case 12:return 1-ta;case 13:return 1-tc;default:return 1;}}
static float fn(uint n,float f,float l,float o,float la){switch(n){case 0:return 0;case 1:return l;case 2:return la;case 3:return f*o;case 4:return f*o+l;case 5:return f*o+la;case 6:return f*(o-l);case 7:return f*(o-l)+l;case 8:return f*(o-l)+la;case 9:return l-f*l;case 16:return la-f*l;default:return l;}}
static float3 c3(uint n,uint k,float3 l,float3 o,float la,float oa,float ta,float3 tc,bool inv){float3 r;for(int i=0;i<3;i++)r[i]=fn(n,fac(k,l[i],la,oa,ta,tc[i]),l[i],o[i],la);r=saturate(r);return inv?1-r:r;}
static float c1(uint n,uint k,float l,float o,float ta,bool inv){float r=saturate(fn(n,fac(k,l,l,o,ta,ta),l,o,l));return inv?1-r:r;}
static float fogw(constant float*t,float w){w=clamp(w,1.0,52428.0);float e=floor(log2(w)),m=w/exp2(e),k=m>=1.6?3:m>=1.3333?2:m>=1.142857?1:0,i=min(e*4+k,62.0),a=exp2(3+floor(i/4))/(8-fmod(i,4)),b=exp2(3+floor((i+1)/4))/(8-fmod(i+1,4));return mix(t[int(i)],t[int(i)+1],saturate((w-a)/(b-a)));}
static bool atest(uint f,float a,float r){float v=round(a*255);switch(f){case 0:return false;case 1:return v<r;case 2:return v==r;case 3:return v<=r;case 4:return v>r;case 5:return v!=r;case 6:return v>=r;default:return true;}}
fragment float4 f3(V i[[stage_in]],constant G&g[[buffer(1)]],texture2d<float> x[[texture(0)]],sampler s[[sampler(0)]]){
 float4 it=saturate(i.c),tx=0; float cov=1;
 if(g.flags.y){float2 uv=i.t.xy/i.t.z/g.range.xy; float4 t=x.sample(s,uv);
  if(g.flags.y&2){cov=t.a; if(cov<0.5)discard_fragment(); t=float4(t.rgb/max(t.a,1e-3),1);} // colour-keyed: key texels were made transparent
  tx.rgb=c3(g.tc.x,g.tc.y,t.rgb,0,t.a,0,t.a,t.rgb,g.flags.x&4);tx.a=c1(g.tc.z,g.tc.w,t.a,0,t.a,g.flags.x&8);}
 float3 cl=g.cc.z==1?g.con.rgb:it.rgb,co=g.cc.w==1?tx.rgb:g.cc.w==2?g.con.rgb:it.rgb;float al=g.ac.z==1?g.con.a:g.ac.z==2?0:it.a,ao=g.ac.w==1?tx.a:g.ac.w==2?g.con.a:it.a;
 float4 o;o.rgb=c3(g.cc.x,g.cc.y,cl,co,al,ao,tx.a,tx.rgb,g.flags.x&1);o.a=c1(g.ac.x,g.ac.y,al,ao,tx.a,g.flags.x&2);
 if(!atest(g.flags.z,o.a,float(g.flags.w)))discard_fragment();
 if(g.fog.a>1.5)o.rgb=mix(o.rgb,g.fog.rgb,fogw(g.fogt,1/max(i.w,1e-6)));else if(g.fog.a>0.5)o.rgb=mix(o.rgb,g.fog.rgb,it.a);
 return o;}
struct Q{float4 r,uv;};
struct P{float4 p[[position]];float2 t;};
vertex P vq(uint i[[vertex_id]],constant Q&q[[buffer(0)]]){float2 k=float2(i&1,i>>1);P o;o.p=float4(mix(q.r.xy,q.r.zw,k),0.5,1);o.t=mix(q.uv.xy,q.uv.zw,k);return o;}
fragment float4 fq(P i[[stage_in]],texture2d<float> x[[texture(0)]]){constexpr sampler s(filter::linear,address::clamp_to_edge);float2 sz=float2(x.get_width(),x.get_height()),p=i.t*sz,w=clamp(fwidth(p),1e-5,1.),f=floor(p-.5)+.5,k=clamp((p-f-.5)/w+.5,0.,1.);return x.sample(s,(f+k)/sz);}
)";
#define FR 3
#define VB (12u<<20)
static id<MTLLibrary> lib3; static id<MTLFunction> f_v3,f_f3; static NSMutableDictionary<NSNumber*,id<MTLRenderPipelineState>>*pipes; static id<MTLRenderPipelineState> quad; static id<MTLSamplerState> smp[8];
static id<MTLTexture> buf[2]; static int bb; static int gw=640,gh=480,pw,ph; static float gext; static id<MTLCommandBuffer> cb3; static id<MTLRenderCommandEncoder> en3; static id<MTLBuffer> vb[FR]; static NSUInteger vo; static int fr; static dispatch_semaphore_t fsem;
static NSMutableArray*texs; static uint32_t freeids[65536]; static int nfree; static id<MTLRenderPipelineState> curpipe; static MTLScissorRect cursc;
static MTLBlendFactor bf(uint32_t f,int src){ switch(f){ case 0:return MTLBlendFactorZero; case 1:return MTLBlendFactorSourceAlpha; case 2:return src?MTLBlendFactorDestinationColor:MTLBlendFactorSourceColor; case 3:return MTLBlendFactorDestinationAlpha; case 4:return MTLBlendFactorOne; case 5:return MTLBlendFactorOneMinusSourceAlpha; case 6:return src?MTLBlendFactorOneMinusDestinationColor:MTLBlendFactorOneMinusSourceColor; case 7:return MTLBlendFactorOneMinusDestinationAlpha; case 15:return MTLBlendFactorSourceAlphaSaturated; } return MTLBlendFactorOne; }
static id<MTLRenderPipelineState> mkpipe(id<MTLFunction> v,id<MTLFunction> f,MTLBlendFactor s,MTLBlendFactor d,int mask){ MTLRenderPipelineDescriptor*p=[MTLRenderPipelineDescriptor new]; p.vertexFunction=v; p.fragmentFunction=f; MTLRenderPipelineColorAttachmentDescriptor*a=p.colorAttachments[0]; a.pixelFormat=MTLPixelFormatBGRA8Unorm; a.blendingEnabled=!(s==MTLBlendFactorOne&&d==MTLBlendFactorZero); a.sourceRGBBlendFactor=s; a.destinationRGBBlendFactor=d; a.sourceAlphaBlendFactor=MTLBlendFactorZero; a.destinationAlphaBlendFactor=MTLBlendFactorOne; a.writeMask=mask?MTLColorWriteMaskRed|MTLColorWriteMaskGreen|MTLColorWriteMaskBlue:0; NSError*e=nil; id<MTLRenderPipelineState> r=[dev newRenderPipelineStateWithDescriptor:p error:&e]; if(!r)fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String); return r; }
static void start3(void){ NSError*e=nil; lib3=[dev newLibraryWithSource:src3 options:nil error:&e]; if(!lib3){fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String);exit(1);}
    f_v3=[lib3 newFunctionWithName:@"v3"]; f_f3=[lib3 newFunctionWithName:@"f3"]; pipes=[NSMutableDictionary new]; quad=mkpipe([lib3 newFunctionWithName:@"vq"],[lib3 newFunctionWithName:@"fq"],MTLBlendFactorOne,MTLBlendFactorOneMinusSourceAlpha,1); texs=[NSMutableArray arrayWithObject:[NSNull null]]; fsem=dispatch_semaphore_create(FR);
    for(int i=0;i<8;i++){ MTLSamplerDescriptor*d=[MTLSamplerDescriptor new]; d.minFilter=d.magFilter=i&1?MTLSamplerMinMagFilterLinear:MTLSamplerMinMagFilterNearest; d.mipFilter=MTLSamplerMipFilterLinear; d.maxAnisotropy=i&1?8:1; d.sAddressMode=i&2?MTLSamplerAddressModeClampToEdge:MTLSamplerAddressModeRepeat; d.tAddressMode=i&4?MTLSamplerAddressModeClampToEdge:MTLSamplerAddressModeRepeat; smp[i]=[dev newSamplerStateWithDescriptor:d]; }
    for(int i=0;i<FR;i++)vb[i]=[dev newBufferWithLength:VB options:MTLResourceStorageModeShared]; }
static void open3(int clear,MTLClearColor cc){
    if(!cb3){ dispatch_semaphore_wait(fsem,DISPATCH_TIME_FOREVER); cb3=[q commandBuffer]; dispatch_semaphore_t s=fsem; [cb3 addCompletedHandler:^(id<MTLCommandBuffer> b){ if(b.error){ static int n; if(n++<5)fprintf(stderr,"metal: %s\n",b.error.localizedDescription.UTF8String); } dispatch_semaphore_signal(s); }]; fr=(fr+1)%FR; vo=0; }
    if(clear&&en3){ [en3 endEncoding]; en3=nil; }
    if(!en3){ MTLRenderPassDescriptor*r=[MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture=buf[bb]; r.colorAttachments[0].loadAction=clear?MTLLoadActionClear:MTLLoadActionLoad; r.colorAttachments[0].clearColor=cc; r.colorAttachments[0].storeAction=MTLStoreActionStore; en3=[cb3 renderCommandEncoderWithDescriptor:r]; curpipe=nil; cursc=(MTLScissorRect){0,0,pw,ph}; } }
static void close3(int wait){ if(en3){[en3 endEncoding];en3=nil;} if(cb3){ id<MTLCommandBuffer> b=cb3; cb3=nil; [b commit]; if(wait)[b waitUntilCompleted]; } }
void gpu_scene(int w,int h,float ext,int lines){ @autoreleasepool { if(!lib3)start3(); int nw=(int)lrint((w+2*ext)*lines/h)&~1; gw=w;gh=h;gext=ext; if(buf[0]&&nw==pw&&lines==ph)return; close3(1); pw=nw;ph=lines; for(int i=0;i<2;i++){ buf[i]=target(pw,ph,MTLStorageModePrivate); bb=i; open3(1,MTLClearColorMake(0,0,0,1)); } close3(0); } }
static int entry(int no,id<MTLTexture> t){ if(!no){ if(nfree)no=(int)freeids[--nfree]; else { [texs addObject:t]; return (int)texs.count-1; } } texs[no]=t; return no; }
// smoke, dust and shadows: one colour that fades out. The upscaler would take the steps of the fade for edges and draw rings.
static int soft(const uint32_t*p,int n){ uint32_t c=0; int any=0; for(int i=0;i<n;i++)if(p[i]>>24){ if(!any){any=1;c=p[i]&0xffffff;} else if((p[i]&0xffffff)!=c)return 0; } return 1; }
int gpu_tex(int no,const uint32_t*const*lv,int n,int w,int h){ @autoreleasepool { int u=can_twice(w,h)&&!soft(lv[0],w*h); MTLTextureDescriptor*d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:w<<u height:h<<u mipmapped:NO]; int m=1; for(int k=w>h?w:h;k>1;k>>=1)m++; if(n>m)n=m; d.mipmapLevelCount=n+u; d.storageMode=MTLStorageModeShared; if(u)d.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite; id<MTLTexture> t=[dev newTextureWithDescriptor:d];
    for(int i=0;i<n;i++){ int a=w>>i?w>>i:1,b=h>>i?h>>i:1; [t replaceRegion:MTLRegionMake2D(0,0,a,b) mipmapLevel:i+u withBytes:lv[i] bytesPerRow:(NSUInteger)a*4]; }   // (the original stays below the larger one, for the distance)
    if(u){ d.width=w; d.height=h; d.mipmapLevelCount=1; d.usage=MTLTextureUsageShaderRead; id<MTLTexture> a=[dev newTextureWithDescriptor:d]; [a replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:lv[0] bytesPerRow:(NSUInteger)w*4]; twice(a,t,(uint32_t)gpu_edge); }
    return entry(no,t); } }
void gpu_tex_free(int no){ if(no>0&&nfree<65536){ texs[no]=[NSNull null]; freeids[nfree++]=(uint32_t)no; } }
static void scissor(int x0,int y0,int x1,int y1){ if(x0<0)x0=0; if(y0<0)y0=0; if(x1>pw)x1=pw; if(y1>ph)y1=ph; if(x1<=x0||y1<=y0){x0=y0=0;x1=y1=1;} MTLScissorRect r={x0,y0,x1-x0,y1-y0}; if(memcmp(&r,&cursc,sizeof r)){ cursc=r; [en3 setScissorRect:r]; } }
void gpu_draw(const struct gstate*s,int tex,int filter,int cl,uint32_t blend,const int clip[4],const gvert*v,int n){ @autoreleasepool {
    if(!lib3)gpu_scene(gw,gh,gext,960); open3(0,MTLClearColorMake(0,0,0,1)); NSUInteger len=(NSUInteger)n*sizeof*v; if(vo+len>VB){ static int w; if(!w++)fprintf(stderr,"gpu: vertex buffer full\n"); return; }
    NSNumber*k=@(blend); id<MTLRenderPipelineState> p=pipes[k]; if(!p){ p=mkpipe(f_v3,f_f3,bf(blend&15,1),bf(blend>>4&15,0),!(blend>>8&1)); pipes[k]=p; } if(p!=curpipe){ curpipe=p; [en3 setRenderPipelineState:p]; }
    float kx=(float)pw/(gw+2*gext),ky=(float)ph/gh; int full=clip[0]<=0&&clip[2]>=gw; scissor(full?0:(int)lrintf((clip[0]+gext)*kx),(int)lrintf(clip[1]*ky),full?pw:(int)lrintf((clip[2]+gext)*kx),(int)lrintf(clip[3]*ky));
    memcpy((char*)vb[fr].contents+vo,v,len); [en3 setVertexBuffer:vb[fr] offset:vo atIndex:0]; vo+=len; struct gstate g=*s; g.view[0]=2/(gw+2*gext); g.view[1]=2.f/gh; g.view[3]=gext;
    [en3 setVertexBytes:&g length:sizeof g atIndex:1]; [en3 setFragmentBytes:&g length:sizeof g atIndex:1]; if(tex){ [en3 setFragmentTexture:texs[tex] atIndex:0]; [en3 setFragmentSamplerState:smp[(filter&1)|(cl&3)<<1] atIndex:0]; } else { [en3 setFragmentSamplerState:smp[0] atIndex:0]; }
    [en3 drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:n]; } }
int gpu_picture(int w,int h,const uint32_t*px){ @autoreleasepool { if(!lib3)gpu_scene(gw,gh,gext,960); id<MTLTexture> t=target(w,h,MTLStorageModeShared); [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:px bytesPerRow:(NSUInteger)w*4]; return entry(0,t); } }
void gpu_quad(int no,int x,int y,int w,int h,float shift){ @autoreleasepool { open3(0,MTLClearColorMake(0,0,0,1)); scissor(0,0,pw,ph); curpipe=quad; [en3 setRenderPipelineState:quad]; float a=2/(gw+2*gext),b=2.f/gh; float q[8]={(x+shift+gext)*a-1,1-y*b,(x+w+shift+gext)*a-1,1-(y+h)*b,0,0,1,1};
    [en3 setVertexBytes:q length:sizeof q atIndex:0]; [en3 setFragmentTexture:texs[no] atIndex:0]; [en3 drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4]; } }
void gpu_clear(uint32_t c){ @autoreleasepool { if(!lib3)gpu_scene(gw,gh,gext,960); open3(1,MTLClearColorMake((c>>16&255)/255.,(c>>8&255)/255.,(c&255)/255.,1)); } }
void gpu_swap(void){ @autoreleasepool { if(!lib3)gpu_scene(gw,gh,gext,960); open3(0,MTLClearColorMake(0,0,0,1)); [en3 endEncoding]; en3=nil; cur=(cur+1)%NP; if(!pic[cur]||(int)pic[cur].width!=pw||(int)pic[cur].height!=ph||pic[cur].storageMode!=MTLStorageModePrivate)pic[cur]=target(pw,ph,MTLStorageModePrivate);
    id<MTLBlitCommandEncoder> b=[cb3 blitCommandEncoder]; [b copyFromTexture:buf[bb] toTexture:pic[cur]]; [b endEncoding]; close3(0); picasp[cur]=(float)pw/ph; picsmooth[cur]=1; bb^=1; } }
void gpu_read(int x,int y,int w,int h,uint32_t*out){ @autoreleasepool { close3(0); if(!buf[bb]){memset(out,0,(size_t)w*h*4);return;} id<MTLTexture> t=target(gw,gh,MTLStorageModeShared); id<MTLCommandBuffer> cb=[q commandBuffer]; MTLRenderPassDescriptor*r=[MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture=t; r.colorAttachments[0].loadAction=MTLLoadActionDontCare; r.colorAttachments[0].storeAction=MTLStoreActionStore; id<MTLRenderCommandEncoder> e=[cb renderCommandEncoderWithDescriptor:r]; [e setRenderPipelineState:quad]; float u=gext/(gw+2*gext); float qd[8]={-1,1,1,-1,u,0,1-u,1}; [e setVertexBytes:qd length:sizeof qd atIndex:0]; [e setFragmentTexture:buf[bb] atIndex:0]; [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4]; [e endEncoding]; [cb commit]; [cb waitUntilCompleted];
    [t getBytes:out bytesPerRow:(NSUInteger)w*4 fromRegion:MTLRegionMake2D(x,y,w,h) mipmapLevel:0]; } }
