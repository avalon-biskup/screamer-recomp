// Direct3D 11 renderer for Windows: the same as gpu.m, in the same order. The game thread records its drawing in a context of its own
// and hands it over when a picture is finished; `gx` guards the device's one immediate context, shared with the display thread.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" {
#include "gpu.h"
uint64_t real_ns(void); uint64_t qpc_ns(int64_t t);
}
#define NP 8
template<class T> static void drop(T*&p){ if(p){ p->Release(); p=nullptr; } }
struct tex { ID3D11Texture2D*t; ID3D11ShaderResourceView*s; ID3D11RenderTargetView*r; int w,h; };
static void drop(tex&x){ drop(x.r); drop(x.s); drop(x.t); x.w=x.h=0; }
static ID3D11Device*dev; static ID3D11DeviceContext*imm,*def; static CRITICAL_SECTION gx; static HWND wnd; static IDXGISwapChain2*chain; static HANDLE ready; static int cw,ch;
static tex pic[NP]; static int cur; static float picasp[NP]; static int picsmooth[NP];   // finished pictures; cur = newest
static ID3D11VertexShader*v_blit,*v_3,*v_q; static ID3D11PixelShader*f_blit,*f_3,*f_q; static ID3D11InputLayout*lay; static ID3D11SamplerState*smp[8],*lin; static ID3D11RasterizerState*rs; static ID3D11BlendState*bs_none,*bs_quad,*blends[512]; static ID3D11Buffer*cb_g,*cb_q,*cb_s,*vb;
static void bad(const char*what,HRESULT h){ fprintf(stderr,"d3d: %s: %08lx\n",what,(unsigned long)h); }
static const char src[]=R"(
struct V{float4 p:SV_Position;float2 t:TEXCOORD0;};
cbuffer S:register(b2){int smooth_;int3 pad_;};
Texture2D<float4> x:register(t0); SamplerState s:register(s0);
V vs(uint i:SV_VertexID){float2 t=float2((i<<1)&2,i&2);V v;v.p=float4(t*float2(2,-2)+float2(-1,1),0,1);v.t=t;return v;}
// sharp-bilinear: whole pixels stay crisp, only the edges between them are blended
float2 sharp(float2 t){float2 sz;x.GetDimensions(sz.x,sz.y);float2 p=t*sz,w=clamp(fwidth(p),1e-5,1.),f=floor(p-.5)+.5,k=clamp((p-f-.5)/w+.5,0.,1.);return (f+k)/sz;}
float4 fs(V v):SV_Target{float2 u=sharp(v.t);return float4(x.Sample(s,smooth_?v.t:u).rgb,1);}

cbuffer G:register(b1){uint4 cc,ac,tc,flags;float4 con,fog,chroma,range,view;float4 fogt[16];};
struct I{float3 p:POSITION;float4 c:COLOR;float3 t:TEXCOORD;};
struct W{float4 p:SV_Position;noperspective float4 c:TEXCOORD0;noperspective float3 t:TEXCOORD1;noperspective float w:TEXCOORD2;};
W v3(I a){W o;o.p=float4((a.p.x+view.w)*view.x-1,1-a.p.y*view.y,0.5,1);o.c=a.c/255;o.t=a.t;o.w=a.p.z;return o;}
float fac(uint f,float l,float la,float oa,float ta,float t){float r=1;switch(f){case 0:r=0;break;case 1:r=l;break;case 2:r=oa;break;case 3:r=la;break;case 4:r=ta;break;case 5:r=t;break;case 9:r=1-l;break;case 10:r=1-oa;break;case 11:r=1-la;break;case 12:r=1-ta;break;case 13:r=1-t;break;}return r;}
float fn(uint n,float f,float l,float o,float la){float r=l;switch(n){case 0:r=0;break;case 2:r=la;break;case 3:r=f*o;break;case 4:r=f*o+l;break;case 5:r=f*o+la;break;case 6:r=f*(o-l);break;case 7:r=f*(o-l)+l;break;case 8:r=f*(o-l)+la;break;case 9:r=l-f*l;break;case 16:r=la-f*l;break;}return r;}
float3 c3(uint n,uint k,float3 l,float3 o,float la,float oa,float ta,float3 t,bool inv){float3 r=float3(fn(n,fac(k,l.r,la,oa,ta,t.r),l.r,o.r,la),fn(n,fac(k,l.g,la,oa,ta,t.g),l.g,o.g,la),fn(n,fac(k,l.b,la,oa,ta,t.b),l.b,o.b,la));r=saturate(r);return inv?1-r:r;}
float c1(uint n,uint k,float l,float o,float ta,bool inv){float r=saturate(fn(n,fac(k,l,l,o,ta,ta),l,o,l));return inv?1-r:r;}
float ft(float i){uint n=uint(i);return fogt[n>>2][n&3];}
float fogw(float w){w=clamp(w,1.0,52428.0);float e=floor(log2(w)),m=w/exp2(e),k=m>=1.6?3:m>=1.3333?2:m>=1.142857?1:0,i=min(e*4+k,62.0),a=exp2(3+floor(i/4))/(8-fmod(i,4)),b=exp2(3+floor((i+1)/4))/(8-fmod(i+1,4));return lerp(ft(i),ft(i+1),saturate((w-a)/(b-a)));}
bool atest(uint f,float a,float r){float v=round(a*255);bool y=true;switch(f){case 0:y=false;break;case 1:y=v<r;break;case 2:y=v==r;break;case 3:y=v<=r;break;case 4:y=v>r;break;case 5:y=v!=r;break;case 6:y=v>=r;break;}return y;}
float4 f3(W i):SV_Target{
 float4 it=saturate(i.c),tx=0,t=x.Sample(s,i.t.xy/i.t.z/range.xy);
 if(flags.y){
  if(flags.y&2){if(t.a<0.5)discard; t=float4(t.rgb/max(t.a,1e-3),1);} // colour-keyed: key texels were made transparent
  tx.rgb=c3(tc.x,tc.y,t.rgb,0,t.a,0,t.a,t.rgb,(flags.x&4)!=0);tx.a=c1(tc.z,tc.w,t.a,0,t.a,(flags.x&8)!=0);}
 float3 cl=cc.z==1?con.rgb:it.rgb,co=cc.w==1?tx.rgb:cc.w==2?con.rgb:it.rgb;float al=ac.z==1?con.a:ac.z==2?0:it.a,ao=ac.w==1?tx.a:ac.w==2?con.a:it.a;
 float4 o;o.rgb=c3(cc.x,cc.y,cl,co,al,ao,tx.a,tx.rgb,(flags.x&1)!=0);o.a=c1(ac.x,ac.y,al,ao,tx.a,(flags.x&2)!=0);
 if(!atest(flags.z,o.a,float(flags.w)))discard;
 if(fog.a>1.5)o.rgb=lerp(o.rgb,fog.rgb,fogw(1/max(i.w,1e-6)));else if(fog.a>0.5)o.rgb=lerp(o.rgb,fog.rgb,it.a);
 return o;}

// Twice the size (--upscale): xBR, the same as in gpu.m, which explains it; here a rectangle is drawn into the larger texture. smooth_ says how the edges are used.
float4 px(int2 p){int2 s;x.GetDimensions(s.x,s.y);p.x=smooth_&1?clamp(p.x,0,s.x-1):(p.x%s.x+s.x)%s.x;p.y=smooth_&2?clamp(p.y,0,s.y-1):(p.y%s.y+s.y)%s.y;return x.Load(int3(p,0));}
float ds(float4 a,float4 b){float4 d=a-b;float y=dot(d.rgb,float3(.299,.587,.114));return abs(y)*48+abs((d.b-y)*.56)*7+abs((d.r-y)*.71)*6+abs(d.a)*48;}
bool ne(float4 a,float4 b){return ds(a,b)>.6;}
struct C{float4 c;float own,side1,side2;};
C corner(int2 p,int2 u,int2 v){
#define P(i,j) px(p+u*(i)+v*(j))
 float4 E=P(0,0),F=P(1,0),H=P(0,1),I=P(1,1),B=P(0,-1),D=P(-1,0),Cc=P(1,-1),G=P(-1,1),F4=P(2,0),I4=P(2,1),H5=P(0,2),I5=P(1,2);C r;r.c=E;r.own=r.side1=r.side2=0;
 float a=ds(E,Cc)+ds(E,G)+ds(I,F4)+ds(I,H5)+4*ds(H,F),b=ds(H,D)+ds(H,I5)+ds(F,I4)+ds(F,B)+4*ds(E,I);
 if(ne(E,H)&&ne(E,F)&&a<=b){r.c=ds(E,F)<=ds(E,H)?F:H;r.own=.5;
  if(a<b&&((ne(F,B)&&ne(H,D))||(!ne(E,I)&&ne(F,I4)&&ne(H,I5))||!ne(E,G)||!ne(E,Cc))){
   float ke=ds(F,G),ki=ds(H,Cc);bool l=2*ke<=ki&&ne(E,G)&&ne(D,G),t=ke>=2*ki&&ne(E,Cc)&&ne(B,Cc);if(l&&t){r.own=.85;r.side1=r.side2=.25;}else if(l){r.own=.75;r.side1=.25;}else if(t){r.own=.75;r.side2=.25;}}}
 return r;}
float4 fx(V i):SV_Target{int2 g=int2(i.p.xy),p=g/2,s=(g&1)*2-1,u=int2(s.x,0),v=int2(0,s.y);float4 c=px(p);C a=corner(p,u,v),b=corner(p,-u,v),d=corner(p,u,-v);
 c=lerp(c,b.c,b.side1);c=lerp(c,d.c,d.side2);return lerp(c,a.c,a.own);}

cbuffer Q:register(b0){float4 qr,quv;};
V vq(uint i:SV_VertexID){float2 k=float2(i&1,i>>1);V o;o.p=float4(lerp(qr.xy,qr.zw,k),0.5,1);o.t=lerp(quv.xy,quv.zw,k);return o;}
float4 fq(V i):SV_Target{return x.Sample(s,sharp(i.t));}
)";
static ID3DBlob*comp(const char*fn,const char*as){ static pD3DCompile f; if(!f){ HMODULE m=LoadLibraryW(L"d3dcompiler_47.dll"); if(m)f=(pD3DCompile)(void*)GetProcAddress(m,"D3DCompile"); if(!f){ fprintf(stderr,"d3d: no d3dcompiler_47.dll\n"); return nullptr; } }
    ID3DBlob*b=nullptr,*e=nullptr; HRESULT h=f(src,sizeof src-1,"screamer",nullptr,nullptr,fn,as,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&e); if(FAILED(h)){ bad(fn,h); if(e)fprintf(stderr,"%s\n",(char*)e->GetBufferPointer()); drop(b); } drop(e); return b; }
static int vsh(const char*fn,ID3D11VertexShader**o,ID3D11InputLayout**il){ ID3DBlob*b=comp(fn,"vs_4_0"); if(!b)return 0; HRESULT h=dev->CreateVertexShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,o);
    if(SUCCEEDED(h)&&il){ const D3D11_INPUT_ELEMENT_DESC d[]={{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},{"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},{"TEXCOORD",0,DXGI_FORMAT_R32G32B32_FLOAT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0}}; h=dev->CreateInputLayout(d,3,b->GetBufferPointer(),b->GetBufferSize(),il); }
    drop(b); if(FAILED(h))bad(fn,h); return SUCCEEDED(h); }
static int psh(const char*fn,ID3D11PixelShader**o){ ID3DBlob*b=comp(fn,"ps_4_0"); if(!b)return 0; HRESULT h=dev->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,o); drop(b); if(FAILED(h))bad(fn,h); return SUCCEEDED(h); }
static ID3D11Buffer*dynbuf(UINT n,UINT bind){ D3D11_BUFFER_DESC d={n,D3D11_USAGE_DYNAMIC,bind,D3D11_CPU_ACCESS_WRITE,0,0}; ID3D11Buffer*b=nullptr; HRESULT h=dev->CreateBuffer(&d,nullptr,&b); if(FAILED(h))bad("buffer",h); return b; }
static ID3D11BlendState*blend_state(D3D11_BLEND s,D3D11_BLEND t,int mask){ D3D11_BLEND_DESC d={}; auto&r=d.RenderTarget[0]; r.BlendEnable=!(s==D3D11_BLEND_ONE&&t==D3D11_BLEND_ZERO); r.SrcBlend=s; r.DestBlend=t; r.BlendOp=r.BlendOpAlpha=D3D11_BLEND_OP_ADD; r.SrcBlendAlpha=D3D11_BLEND_ZERO; r.DestBlendAlpha=D3D11_BLEND_ONE; r.RenderTargetWriteMask=mask?7:0; ID3D11BlendState*b=nullptr; HRESULT h=dev->CreateBlendState(&d,&b); if(FAILED(h))bad("blend",h); return b; }
static tex target(int w,int h,int rt,const void*px=nullptr){ tex x={}; D3D11_TEXTURE2D_DESC d={(UINT)w,(UINT)h,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|(rt?(UINT)D3D11_BIND_RENDER_TARGET:0u),0,0}; D3D11_SUBRESOURCE_DATA i={px,(UINT)w*4,0};
    HRESULT r=dev->CreateTexture2D(&d,px?&i:nullptr,&x.t); if(SUCCEEDED(r))r=dev->CreateShaderResourceView(x.t,nullptr,&x.s); if(SUCCEEDED(r)&&rt)r=dev->CreateRenderTargetView(x.t,nullptr,&x.r); if(FAILED(r)){ bad("texture",r); exit(1); } x.w=w; x.h=h; return x; }
static void fill(ID3D11DeviceContext*c,ID3D11Buffer*b,const void*p,size_t n){ D3D11_MAPPED_SUBRESOURCE m; if(SUCCEEDED(c->Map(b,0,D3D11_MAP_WRITE_DISCARD,0,&m))){ memcpy(m.pData,p,n); c->Unmap(b,0); } }
static void common(ID3D11DeviceContext*c){ c->RSSetState(rs); c->VSSetConstantBuffers(0,1,&cb_q); c->VSSetConstantBuffers(1,1,&cb_g); c->PSSetConstantBuffers(1,1,&cb_g); c->PSSetConstantBuffers(2,1,&cb_s); }
static void viewport(ID3D11DeviceContext*c,double x,double y,double w,double h){ D3D11_VIEWPORT v={(float)x,(float)y,(float)w,(float)h,0,1}; c->RSSetViewports(1,&v); D3D11_RECT r={(LONG)x,(LONG)y,(LONG)(x+w),(LONG)(y+h)}; c->RSSetScissorRects(1,&r); }
static void lost(HRESULT h){ if(h==DXGI_ERROR_DEVICE_REMOVED||h==DXGI_ERROR_DEVICE_RESET){ bad("the graphics driver was reset",dev->GetDeviceRemovedReason()); exit(1); } }
int gpu_start(void*w){ InitializeCriticalSection(&gx); wnd=(HWND)w;
    const D3D_FEATURE_LEVEL fl[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1,D3D_FEATURE_LEVEL_10_0}; HRESULT h=E_FAIL; for(D3D_DRIVER_TYPE t:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP}){ h=D3D11CreateDevice(nullptr,t,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,fl,3,D3D11_SDK_VERSION,&dev,nullptr,&imm); if(SUCCEEDED(h))break; bad("device",h); } if(!dev)return 0;
    if(FAILED(h=dev->CreateDeferredContext(0,&def))){ bad("context",h); return 0; }
    if(!vsh("vs",&v_blit,nullptr)||!vsh("v3",&v_3,&lay)||!vsh("vq",&v_q,nullptr)||!psh("fs",&f_blit)||!psh("f3",&f_3)||!psh("fq",&f_q))return 0;
    for(int i=0;i<9;i++){ D3D11_SAMPLER_DESC d={}; d.Filter=i==8?D3D11_FILTER_MIN_MAG_MIP_LINEAR:i&1?D3D11_FILTER_ANISOTROPIC:D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR; d.MaxAnisotropy=i&1?8:1; d.AddressU=i&2||i==8?D3D11_TEXTURE_ADDRESS_CLAMP:D3D11_TEXTURE_ADDRESS_WRAP; d.AddressV=i&4||i==8?D3D11_TEXTURE_ADDRESS_CLAMP:D3D11_TEXTURE_ADDRESS_WRAP; d.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP; d.ComparisonFunc=D3D11_COMPARISON_NEVER; d.MaxLOD=D3D11_FLOAT32_MAX; h=dev->CreateSamplerState(&d,i==8?&lin:&smp[i]); if(FAILED(h)){ bad("sampler",h); return 0; } }
    D3D11_RASTERIZER_DESC r={}; r.FillMode=D3D11_FILL_SOLID; r.CullMode=D3D11_CULL_NONE; r.DepthClipEnable=TRUE; r.ScissorEnable=TRUE; if(FAILED(h=dev->CreateRasterizerState(&r,&rs))){ bad("rasterizer",h); return 0; }
    bs_none=blend_state(D3D11_BLEND_ONE,D3D11_BLEND_ZERO,1); bs_quad=blend_state(D3D11_BLEND_ONE,D3D11_BLEND_INV_SRC_ALPHA,1);
    cb_g=dynbuf(sizeof(gstate),D3D11_BIND_CONSTANT_BUFFER); cb_q=dynbuf(32,D3D11_BIND_CONSTANT_BUFFER); cb_s=dynbuf(16,D3D11_BIND_CONSTANT_BUFFER);
    if(!wnd)return 1;
    IDXGIDevice1*xd=nullptr; IDXGIAdapter*ad=nullptr; IDXGIFactory2*fa=nullptr; IDXGISwapChain1*c1=nullptr; RECT rc; GetClientRect(wnd,&rc); cw=rc.right>16?rc.right:16; ch=rc.bottom>16?rc.bottom:16;
    h=dev->QueryInterface(IID_PPV_ARGS(&xd)); if(SUCCEEDED(h))h=xd->GetAdapter(&ad); if(SUCCEEDED(h))h=ad->GetParent(IID_PPV_ARGS(&fa));
    DXGI_SWAP_CHAIN_DESC1 d={}; d.Width=(UINT)cw; d.Height=(UINT)ch; d.Format=DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count=1; d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount=3; d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Scaling=DXGI_SCALING_STRETCH; d.AlphaMode=DXGI_ALPHA_MODE_IGNORE; d.Flags=DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if(SUCCEEDED(h)){ h=fa->CreateSwapChainForHwnd(dev,wnd,&d,nullptr,nullptr,&c1); fa->MakeWindowAssociation(wnd,DXGI_MWA_NO_WINDOW_CHANGES|DXGI_MWA_NO_ALT_ENTER); } if(SUCCEEDED(h))h=c1->QueryInterface(IID_PPV_ARGS(&chain)); if(SUCCEEDED(h)){ chain->SetMaximumFrameLatency(1); ready=chain->GetFrameLatencyWaitableObject(); }
    drop(c1); drop(fa); drop(ad); drop(xd); if(FAILED(h)){ bad("swap chain",h); return 0; } return 1; }
static ID3D11PixelShader*f_x;
static int can_twice(int w,int h){ if(!opt_upscale||w<8||h<8||w>1024||h>1024)return 0; static int tried; if(!tried){ tried=1; if(!psh("fx",&f_x)){ f_x=nullptr; fprintf(stderr,"d3d: no upscaling\n"); } } return f_x!=nullptr; }
// Texture a, w x h, into o. Done at once in the immediate context: what is recorded is drawn later. (gx held)
static void twice(ID3D11ShaderResourceView*a,ID3D11RenderTargetView*o,int w,int h,int edge){ int e[4]={edge,0,0,0}; imm->ClearState(); common(imm); fill(imm,cb_s,e,sizeof e); imm->OMSetRenderTargets(1,&o,nullptr); viewport(imm,0,0,2*w,2*h); imm->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); imm->VSSetShader(v_blit,nullptr,0); imm->PSSetShader(f_x,nullptr,0); imm->PSSetShaderResources(0,1,&a); imm->Draw(3,0); imm->ClearState(); }
void gpu_image(const uint32_t*px,int w,int h,float aspect,int smooth){
    cur=(cur+1)%NP; tex&p=pic[cur];
    if(can_twice(w,h)){ static tex in; if(in.w!=w||in.h!=h){ drop(in); in=target(w,h,0,px); } if(p.w!=2*w||p.h!=2*h||!p.r){ drop(p); p=target(2*w,2*h,1); } EnterCriticalSection(&gx); imm->UpdateSubresource(in.t,0,nullptr,px,(UINT)w*4,0); twice(in.s,p.r,w,h,3); LeaveCriticalSection(&gx); picasp[cur]=aspect; picsmooth[cur]=smooth; return; }
    if(p.w!=w||p.h!=h||p.r){ drop(p); p=target(w,h,0,px); } else { EnterCriticalSection(&gx); imm->UpdateSubresource(p.t,0,nullptr,px,(UINT)w*4,0); LeaveCriticalSection(&gx); } picasp[cur]=aspect; picsmooth[cur]=smooth; }
// Waiting for the display must never stall the game (its sound interrupts run on the same thread).
// Pictures wait in a line for their time; one without a time is shown at once and replaces whatever waits.
struct due { ID3D11ShaderResourceView*t; float asp; int sm; uint64_t at; };
static CRITICAL_SECTION mx; static CONDITION_VARIABLE cv=CONDITION_VARIABLE_INIT; static due line[NP]; static int lh,ln,bw,bh; static double vs_at,vs_per;
static DWORD WINAPI shower(void*){ SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST); HANDLE tm=CreateWaitableTimerExW(nullptr,nullptr,2/*high resolution*/,TIMER_ALL_ACCESS); ID3D11RenderTargetView*back=nullptr;
    for(;;){ EnterCriticalSection(&mx);
        for(;;){ while(!ln)SleepConditionVariableCS(&cv,&mx,INFINITE); uint64_t n=real_ns(),at=line[lh].at; if(at<=n+200000)break; uint64_t d=at-n>1000000?1000000:at-n; LeaveCriticalSection(&mx); LARGE_INTEGER q; q.QuadPart=-(LONGLONG)(d/100); if(tm&&SetWaitableTimer(tm,&q,0,nullptr,nullptr,0))WaitForSingleObject(tm,INFINITE); else Sleep(1); EnterCriticalSection(&mx); }
        while(ln>1&&line[(lh+1)%NP].at<=real_ns()){ drop(line[lh].t); lh=(lh+1)%NP; ln--; }   // late: the older one is dropped
        due f=line[lh]; line[lh].t=nullptr; lh=(lh+1)%NP; ln--; int nw=bw,nh=bh; LeaveCriticalSection(&mx);
        WaitForSingleObject(ready,100); EnterCriticalSection(&gx); HRESULT h=S_OK;
        if(nw!=cw||nh!=ch){ imm->ClearState(); drop(back); imm->Flush(); h=chain->ResizeBuffers(0,(UINT)nw,(UINT)nh,DXGI_FORMAT_UNKNOWN,DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT); if(SUCCEEDED(h)){ cw=nw; ch=nh; } else bad("resize",h); }
        if(!back){ ID3D11Texture2D*b=nullptr; h=chain->GetBuffer(0,IID_PPV_ARGS(&b)); if(SUCCEEDED(h))h=dev->CreateRenderTargetView(b,nullptr,&back); drop(b); if(FAILED(h)){ bad("back buffer",h); lost(h); drop(f.t); LeaveCriticalSection(&gx); continue; } }
        double W=cw,H=ch,a=f.asp; if(W/H>a)W=round(H*a);else H=round(W/a); const float black[4]={0,0,0,1}; int sm[4]={f.sm,0,0,0};
        imm->ClearState(); common(imm); fill(imm,cb_s,sm,sizeof sm); imm->ClearRenderTargetView(back,black); imm->OMSetRenderTargets(1,&back,nullptr); viewport(imm,floor((cw-W)/2),floor((ch-H)/2),W,H); imm->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); imm->VSSetShader(v_blit,nullptr,0); imm->PSSetShader(f_blit,nullptr,0); imm->PSSetShaderResources(0,1,&f.t); imm->PSSetSamplers(0,1,&lin); imm->Draw(3,0);
        h=chain->Present(1,0); if(FAILED(h)){ bad("present",h); lost(h); } DXGI_FRAME_STATISTICS st={}; int k=SUCCEEDED(chain->GetFrameStatistics(&st))&&st.SyncQPCTime.QuadPart; imm->ClearState(); drop(f.t); LeaveCriticalSection(&gx);
        if(k){ EnterCriticalSection(&mx); vs_at=(double)qpc_ns(st.SyncQPCTime.QuadPart)/1e9; LeaveCriticalSection(&mx); } } }
static void mx_init(void){ static int up; if(!up){ up=1; InitializeCriticalSection(&mx); } }
void gpu_refresh(double per){ mx_init(); EnterCriticalSection(&mx); vs_per=per; LeaveCriticalSection(&mx); }
int gpu_vsync(double*at,double*per){ mx_init(); EnterCriticalSection(&mx); *at=vs_at; *per=vs_per; LeaveCriticalSection(&mx); return *at>0&&*per>0; }
void gpu_show(int64_t delay){ if(!wnd||!pic[cur].t)return; RECT r; if(!GetClientRect(wnd,&r)||r.right<16||r.bottom<16)return; mx_init();
    EnterCriticalSection(&mx); static int up; if(!up){ up=1; CloseHandle(CreateThread(nullptr,0,shower,nullptr,0,nullptr)); }
    while(ln&&(delay<=0||ln>=NP-3)){ drop(line[lh].t); lh=(lh+1)%NP; ln--; } int i=(lh+ln++)%NP; pic[cur].s->AddRef(); line[i]={pic[cur].s,picasp[cur],picsmooth[cur],delay>0?real_ns()+(uint64_t)delay:0}; bw=r.right; bh=r.bottom; LeaveCriticalSection(&mx); WakeConditionVariable(&cv); }
static int fetch(ID3D11Texture2D*t,int x,int y,int w,int h,uint32_t*out){ // (gx held)
    D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); d.Width=(UINT)w; d.Height=(UINT)h; d.Usage=D3D11_USAGE_STAGING; d.BindFlags=0; d.CPUAccessFlags=D3D11_CPU_ACCESS_READ; d.MiscFlags=0; ID3D11Texture2D*s=nullptr; HRESULT r=dev->CreateTexture2D(&d,nullptr,&s); if(FAILED(r)){ bad("read",r); return 0; }
    D3D11_BOX b={(UINT)x,(UINT)y,0,(UINT)(x+w),(UINT)(y+h),1}; imm->CopySubresourceRegion(s,0,0,0,0,t,0,&b); D3D11_MAPPED_SUBRESOURCE m; r=imm->Map(s,0,D3D11_MAP_READ,0,&m); if(SUCCEEDED(r)){ for(int i=0;i<h;i++)memcpy(out+(size_t)i*w,(char*)m.pData+(size_t)i*m.RowPitch,(size_t)w*4); imm->Unmap(s,0); } else { bad("read",r); lost(r); } drop(s); return SUCCEEDED(r); }
int gpu_shot(const char*f){ tex&t=pic[cur]; if(!t.t)return 0; size_t n=(size_t)t.w*t.h; uint32_t*px=(uint32_t*)malloc(n*4); EnterCriticalSection(&gx); int k=fetch(t.t,0,0,t.w,t.h,px); LeaveCriticalSection(&gx); FILE*o=k?fopen(f,"wb"):nullptr; if(!o){ free(px); return 0; }
    uint8_t hd[54]={'B','M'}; uint32_t v=54+(uint32_t)(n*4); memcpy(hd+2,&v,4); v=54; memcpy(hd+10,&v,4); v=40; memcpy(hd+14,&v,4); int32_t d=t.w; memcpy(hd+18,&d,4); d=-t.h; memcpy(hd+22,&d,4); hd[26]=1; hd[28]=32; fwrite(hd,1,54,o); fwrite(px,4,n,o); fclose(o); free(px); return 1; }

// ---- 3D scene
#define VB (12u<<20)
static tex buf[2]; static int bb,gw=640,gh=480,pw,ph; static float gext; static int open_; static UINT vo; static ID3D11BlendState*curbs; static int curprog; static D3D11_RECT cursc; static gstate curg; static int gset;
static ID3D11ShaderResourceView**texs; static int ntex,atex; static uint32_t freeids[65536]; static int nfree;
static D3D11_BLEND bf(uint32_t f,int s){ switch(f){ case 0:return D3D11_BLEND_ZERO; case 1:return D3D11_BLEND_SRC_ALPHA; case 2:return s?D3D11_BLEND_DEST_COLOR:D3D11_BLEND_SRC_COLOR; case 3:return D3D11_BLEND_DEST_ALPHA; case 4:return D3D11_BLEND_ONE; case 5:return D3D11_BLEND_INV_SRC_ALPHA; case 6:return s?D3D11_BLEND_INV_DEST_COLOR:D3D11_BLEND_INV_SRC_COLOR; case 7:return D3D11_BLEND_INV_DEST_ALPHA; case 15:return D3D11_BLEND_SRC_ALPHA_SAT; } return D3D11_BLEND_ONE; }
static void open3(void){ if(open_)return; open_=1; vo=0; curbs=nullptr; curprog=0; gset=0; cursc={0,0,pw,ph}; common(def); viewport(def,0,0,pw,ph); def->OMSetRenderTargets(1,&buf[bb].r,nullptr); }
static void close3(void){ if(!open_)return; open_=0; ID3D11CommandList*l=nullptr; HRESULT h=def->FinishCommandList(FALSE,&l); if(FAILED(h)){ bad("list",h); lost(h); return; } EnterCriticalSection(&gx); imm->ExecuteCommandList(l,FALSE); LeaveCriticalSection(&gx); l->Release(); }
static void clear3(uint32_t c){ open3(); const float k[4]={(float)(c>>16&255)/255.f,(float)(c>>8&255)/255.f,(float)(c&255)/255.f,1}; def->ClearRenderTargetView(buf[bb].r,k); }
void gpu_scene(int w,int h,float ext,int lines){ if(!vb)vb=dynbuf(VB,D3D11_BIND_VERTEX_BUFFER); int nw=(int)lrint((w+2*ext)*lines/h)&~1; gw=w;gh=h;gext=ext; if(buf[0].t&&nw==pw&&lines==ph)return; close3(); pw=nw;ph=lines; for(int i=0;i<2;i++){ drop(buf[i]); buf[i]=target(pw,ph,1); bb=i; clear3(0); close3(); } }
static void need(void){ if(!buf[0].t)gpu_scene(gw,gh,gext,960); }
static int entry(int no,ID3D11ShaderResourceView*t){ if(!no){ if(nfree)no=(int)freeids[--nfree]; else { if(!ntex)ntex=1; if(ntex>=atex){ atex=atex?atex*2:1024; texs=(ID3D11ShaderResourceView**)realloc(texs,(size_t)atex*sizeof*texs); texs[0]=nullptr; } texs[ntex]=t; return ntex++; } } drop(texs[no]); texs[no]=t; return no; }
// smoke, dust and shadows: one colour that fades out (see gpu.m)
static int soft(const uint32_t*p,int n){ uint32_t c=0; int any=0; for(int i=0;i<n;i++)if(p[i]>>24){ if(!any){any=1;c=p[i]&0xffffff;} else if((p[i]&0xffffff)!=c)return 0; } return 1; }
/// The texture at twice its size, the original below it for the distance; null: it could not be made.
static ID3D11ShaderResourceView*larger(const uint32_t*const*lv,int n,int w,int h){
    D3D11_TEXTURE2D_DESC d={(UINT)w,(UINT)h,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE,0,0}; D3D11_SUBRESOURCE_DATA i={lv[0],(UINT)w*4,0}; ID3D11Texture2D*a=nullptr,*t=nullptr; ID3D11ShaderResourceView*as=nullptr,*s=nullptr; ID3D11RenderTargetView*o=nullptr;
    HRESULT r=dev->CreateTexture2D(&d,&i,&a); if(SUCCEEDED(r))r=dev->CreateShaderResourceView(a,nullptr,&as); d.Width*=2; d.Height*=2; d.MipLevels=(UINT)n+1; d.Usage=D3D11_USAGE_DEFAULT; d.BindFlags|=D3D11_BIND_RENDER_TARGET; if(SUCCEEDED(r))r=dev->CreateTexture2D(&d,nullptr,&t);
    D3D11_RENDER_TARGET_VIEW_DESC v={}; v.Format=d.Format; v.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D; if(SUCCEEDED(r))r=dev->CreateRenderTargetView(t,&v,&o); if(SUCCEEDED(r))r=dev->CreateShaderResourceView(t,nullptr,&s);
    if(SUCCEEDED(r)){ EnterCriticalSection(&gx); for(int k=0;k<n;k++)imm->UpdateSubresource(t,(UINT)k+1,nullptr,lv[k],(UINT)(w>>k?w>>k:1)*4,0); twice(as,o,w,h,gpu_edge); LeaveCriticalSection(&gx); } else { bad("larger texture",r); drop(s); } drop(o); drop(as); drop(t); drop(a); return s; }
int gpu_tex(int no,const uint32_t*const*lv,int n,int w,int h){ int m=1; for(int k=w>h?w:h;k>1;k>>=1)m++; if(n>m)n=m; if(can_twice(w,h)&&!soft(lv[0],w*h))if(ID3D11ShaderResourceView*s=larger(lv,n,w,h))return entry(no,s); D3D11_SUBRESOURCE_DATA i[16]={}; for(int k=0;k<n;k++)i[k]={lv[k],(UINT)(w>>k?w>>k:1)*4,0};
    D3D11_TEXTURE2D_DESC d={(UINT)w,(UINT)h,(UINT)n,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE,0,0}; ID3D11Texture2D*t=nullptr; ID3D11ShaderResourceView*s=nullptr; HRESULT r=dev->CreateTexture2D(&d,i,&t); if(SUCCEEDED(r))r=dev->CreateShaderResourceView(t,nullptr,&s); if(FAILED(r)){ bad("texture",r); lost(r); } drop(t); return entry(no,s); }
void gpu_tex_free(int no){ if(no>0&&nfree<65536){ drop(texs[no]); freeids[nfree++]=(uint32_t)no; } }
static void scissor(int x0,int y0,int x1,int y1){ if(x0<0)x0=0; if(y0<0)y0=0; if(x1>pw)x1=pw; if(y1>ph)y1=ph; if(x1<=x0||y1<=y0){x0=y0=0;x1=y1=1;} D3D11_RECT r={x0,y0,x1,y1}; if(memcmp(&r,&cursc,sizeof r)){ cursc=r; def->RSSetScissorRects(1,&r); } }
static void prog(int n,ID3D11BlendState*b){ if(n!=curprog){ curprog=n; def->VSSetShader(n==1?v_3:v_q,nullptr,0); def->PSSetShader(n==1?f_3:f_q,nullptr,0); def->IASetPrimitiveTopology(n==1?D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST:D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); if(n==1){ UINT st=sizeof(gvert),o=0; def->IASetInputLayout(lay); def->IASetVertexBuffers(0,1,&vb,&st,&o); } else def->IASetInputLayout(nullptr); } if(b!=curbs){ curbs=b; def->OMSetBlendState(b,nullptr,~0u); } }
void gpu_draw(const struct gstate*s,int no,int filter,int cl,uint32_t blend,const int clip[4],const gvert*v,int n){
    need(); open3(); UINT len=(UINT)n*sizeof*v; if(vo+len>VB){ static int w; if(!w++)fprintf(stderr,"gpu: vertex buffer full\n"); return; }
    ID3D11BlendState*&b=blends[blend&511]; if(!b)b=blend_state(bf(blend&15,1),bf(blend>>4&15,0),!(blend>>8&1)); prog(1,b);
    float kx=(float)pw/(gw+2*gext),ky=(float)ph/gh; int full=clip[0]<=0&&clip[2]>=gw; scissor(full?0:(int)lrintf((clip[0]+gext)*kx),(int)lrintf(clip[1]*ky),full?pw:(int)lrintf((clip[2]+gext)*kx),(int)lrintf(clip[3]*ky));
    D3D11_MAPPED_SUBRESOURCE m; if(FAILED(def->Map(vb,0,vo?D3D11_MAP_WRITE_NO_OVERWRITE:D3D11_MAP_WRITE_DISCARD,0,&m)))return; memcpy((char*)m.pData+vo,v,len); def->Unmap(vb,0); UINT first=vo/(UINT)sizeof*v; vo+=len;
    gstate g=*s; g.view[0]=2/(gw+2*gext); g.view[1]=2.f/gh; g.view[2]=0; g.view[3]=gext; if(!gset||memcmp(&g,&curg,sizeof g)){ gset=1; curg=g; fill(def,cb_g,&g,sizeof g); }
    ID3D11ShaderResourceView*t=no?texs[no]:nullptr; def->PSSetShaderResources(0,1,&t); def->PSSetSamplers(0,1,&smp[no?(filter&1)|(cl&3)<<1:0]); def->Draw((UINT)n,first); }
int gpu_picture(int w,int h,const uint32_t*px){ need(); tex t=target(w,h,0,px); drop(t.t); return entry(0,t.s); }
static void quad(ID3D11ShaderResourceView*t,ID3D11BlendState*b,const float q[8]){ prog(2,b); fill(def,cb_q,q,32); def->PSSetShaderResources(0,1,&t); def->PSSetSamplers(0,1,&lin); def->Draw(4,0); }
void gpu_quad(int no,int x,int y,int w,int h,float shift){ need(); open3(); scissor(0,0,pw,ph); float a=2/(gw+2*gext),b=2.f/gh; const float q[8]={(x+shift+gext)*a-1,1-y*b,(x+w+shift+gext)*a-1,1-(y+h)*b,0,0,1,1}; quad(texs[no],bs_quad,q); }
void gpu_clear(uint32_t c){ need(); clear3(c); }
void gpu_swap(void){ need(); open3(); cur=(cur+1)%NP; tex&p=pic[cur]; if(p.w!=pw||p.h!=ph||!p.r){ drop(p); p=target(pw,ph,1); } def->OMSetRenderTargets(0,nullptr,nullptr); def->CopyResource(p.t,buf[bb].t); close3(); picasp[cur]=(float)pw/ph; picsmooth[cur]=1; bb^=1; }
void gpu_read(int x,int y,int w,int h,uint32_t*out){ memset(out,0,(size_t)w*h*4); if(!buf[bb].t||x<0||y<0||x+w>gw||y+h>gh)return; close3(); static tex t; if(t.w!=gw||t.h!=gh){ drop(t); t=target(gw,gh,1); }
    open3(); def->OMSetRenderTargets(1,&t.r,nullptr); viewport(def,0,0,gw,gh); float u=gext/(gw+2*gext); const float q[8]={-1,1,1,-1,u,0,1-u,1}; quad(buf[bb].s,bs_none,q); def->OMSetRenderTargets(0,nullptr,nullptr); close3(); EnterCriticalSection(&gx); fetch(t.t,x,y,w,h,out); LeaveCriticalSection(&gx); }
