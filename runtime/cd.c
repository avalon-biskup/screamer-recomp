// CD-ROM drive backed by the user's BIN/CUE: MSCDEX device requests + Red Book audio streaming
#include "rt.h"
#include <dirent.h>
#include <sys/stat.h>
static FILE*bin; static struct { int lba, audio, file; } trk[100]; static int ntrk, leadout;
static int playing, paused, pos, end, startlba; static s16 sec[588*2]; static int secpos=588;
static u32 msf(int lba){ lba+=150; return (u32)((lba/4500)<<16|(lba/75%60)<<8|lba%75); }
static int unmsf(u32 v){ return (int)((v>>16&255)*60+(v>>8&255))*75+(int)(v&255)-150; }
static int track_at(int lba){ int t=1; for(int i=1;i<=ntrk;i++) if(lba>=trk[i].lba)t=i; return t; }
static int dataoff=16;         // of the user data in a raw sector: 16 in mode 1, 24 in mode 2
// The image is found through its cue sheet: a small text file in the game's folder (GOG: SCREAM.DAT, GAME.DAT; else *.cue)
static int cue(const char*path){
    FILE*f=fopen(path,"r"); if(!f)return 0; char l[600],ty[32],img[1200]=""; int n,mm,ss,ff,pre=0; ntrk=0;
    while(fgets(l,sizeof l,f)){ char*q=l; while(*q==' '||*q=='\t')q++;
        if(!strncmp(q,"FILE",4)&&(q=strchr(q,'"'))){ char*e=strchr(q+1,'"'); if(!e)break; *e=0; const char*b=strrchr(q+1,'\\'); b=b?b+1:q+1; const char*s=strrchr(path,'/'); snprintf(img,sizeof img,"%.*s/%s",(int)(s-path),path,b); }
        else if(sscanf(q,"TRACK %d %31s",&n,ty)==2&&n>0&&n<=99){ntrk=n;trk[n].audio=!strcmp(ty,"AUDIO");if(strstr(ty,"MODE2"))dataoff=24;} else if(sscanf(q,"PREGAP %d:%d:%d",&mm,&ss,&ff)==3)pre+=(mm*60+ss)*75+ff;
        else if(sscanf(q,"INDEX %d %d:%d:%d",&n,&mm,&ss,&ff)==4&&n==1){trk[ntrk].lba=(mm*60+ss)*75+ff+pre;trk[ntrk].file=(mm*60+ss)*75+ff;} }
    fclose(f); if(!ntrk||!img[0])return 0; bin=fopen(img,"rb");
    if(!bin){ char*b=strrchr(img,'/'); *b=0; DIR*D=opendir(img); *b='/'; struct dirent*e; while(D&&(e=readdir(D)))if(!strcasecmp(e->d_name,b+1)){ strcpy(b+1,e->d_name); bin=fopen(img,"rb"); break; } if(D)closedir(D); }   // Rally's sheet says CD.BIN, the file is CD.bin: not the same on Linux
    if(!bin)return 0; fseeko(bin,0,SEEK_END); int fs=(int)(ftello(bin)/2352); leadout=fs+pre;
    u8 h[16]; fseeko(bin,16*2352,SEEK_SET); if(fread(h,1,16,bin)==16)dataoff=h[15]==2?24:16; LOG("CD: %s, %d tracks, lead-out %d, data at %d\n",img,ntrk,leadout,dataoff); return 1; }
void cd_init(void){
    DIR*D=opendir(game_dir); struct dirent*e; char p[1400]; while(D&&(e=readdir(D))){ const char*x=strrchr(e->d_name,'.'); struct stat s; snprintf(p,sizeof p,"%s/%s",game_dir,e->d_name);
        if(x&&(!strcasecmp(x,".cue")||!strcasecmp(x,".dat")||!strcasecmp(x,".inst"))&&!stat(p,&s)&&s.st_size<8192&&cue(p)){closedir(D);return;} } if(D)closedir(D); WARN("no CD image in %s: the game asks for its CD\n",game_dir); }
static int filepos(int lba){ int t=track_at(lba); return lba-trk[t].lba+trk[t].file; }
// --- ISO 9660, read from the image
int iso_read(u32 lba,u32 off,void*to,u32 n){ u8*d=to; if(!bin)return 0; while(n){ u32 s=lba+off/2048,o=off%2048,k=2048-o; if(k>n)k=n; fseeko(bin,(off_t)s*2352+dataoff+o,SEEK_SET); if(fread(d,1,k,bin)!=k)return 0; d+=k; off+=k; n-=k; } return 1; }
static int isodir(u32 lba,u32 size,const char*name,size_t len,u32*fl,u32*fs,void(*cb)(const char*,u32,int)){
    u8 b[2048]; for(u32 s=0;s<size;s+=2048){ if(!iso_read(lba,s,b,2048))return 0; for(int q=0;q<2016&&b[q];q+=b[q]){ int l=b[q+32]; char nm[256]; if(q+33+l>2048)break; if(l==1&&b[q+33]<2)continue; memcpy(nm,b+q+33,(size_t)l); nm[l]=0; char*v=strchr(nm,';'); if(v)*v=0; v=strrchr(nm,'.'); if(v&&!v[1])*v=0;
        u32 L,S; memcpy(&L,b+q+2,4); memcpy(&S,b+q+10,4); int dir=b[q+25]>>1&1; if(cb)cb(nm,S,dir); else if(name&&strlen(nm)==len&&!strncasecmp(nm,name,len)){ *fl=L; *fs=S; return 1+dir; } } } return 0; }
static int isowalk(const char*p,u32*l,u32*s){ u8 v[2048]; if(!iso_read(16,0,v,2048)||memcmp(v+1,"CD001",5))return 0; memcpy(l,v+158,4); memcpy(s,v+166,4); int k=2; while(*p=='/'&&p[1]){ p++; const char*e=strchr(p,'/'); size_t n=e?(size_t)(e-p):strlen(p); if(k!=2||!(k=isodir(*l,*s,p,n,l,s,0)))return 0; p+=n; } return k; }
int iso_find(const char*p,u32*lba,u32*size){ int k=isowalk(p,lba,size); if(k==2)*size=~0u; return k; }
int iso_list(const char*dir,void(*cb)(const char*,u32,int)){ u32 l,s; if(isowalk(dir,&l,&s)!=2)return 0; isodir(l,s,0,0,0,0,cb); return 1; }
static u16 request(u32 q){
    u32 x=((u32)r16(q+0x10)<<4)+r16(q+0xe); int cmd=r8(q+2);
    if(cmd==3){ int t; switch(r8(x)){
        case 0: w32(x+1,0); break;
        case 1: w32(x+2,r8(x+1)?msf(pos):(u32)pos); break;
        case 4: for(int i=0;i<4;i++){w8(x+1+i*2,i);w8(x+2+i*2,255);} break;
        case 6: w32(x+1,0x214); break;                   // door closed, audio capable
        case 7: w16(x+2,2048); break;
        case 8: w32(x+1,leadout); break;
        case 9: w8(x+1,1); break;                        // media not changed
        case 10: w8(x+1,1);w8(x+2,ntrk);w32(x+3,msf(leadout)); break;
        case 11: t=r8(x+1); if(t<1||t>ntrk)return 0x8108; w32(x+2,msf(trk[t].lba));w8(x+6,trk[t].audio?0x10:0x40); break;
        case 12: t=track_at(pos); { u32 r=(u32)(pos-trk[t].lba),a=msf(pos); w8(x+1,trk[t].audio?1:0x41);w8(x+2,(u8)(t/10<<4|t%10));w8(x+3,1);w8(x+4,r/4500);w8(x+5,r/75%60);w8(x+6,r%75);w8(x+7,0);w8(x+8,a>>16);w8(x+9,a>>8);w8(x+10,a); } break;
        case 15: w16(x+1,paused);w32(x+3,msf(startlba));w32(x+7,msf(end)); break;
        default: LOG("cd ioctl in %d\n",r8(x)); return 0x8103; } }
    else if(cmd==0x80){ u32 s=r32(q+0x14); int l=r8(q+0xd)?unmsf(s):(int)s; LOG("CD read %d sectors at %d\n",r16(q+0x12),l); if(!iso_read((u32)l,0,M+x,r16(q+0x12)*2048u))return 0x810b; }
    else if(cmd==0x84){ u32 s=r32(q+0xe); int a=r8(q+0xd)?unmsf(s):(int)s; startlba=pos=a; end=a+(int)r32(q+0x12); if(end>leadout)end=leadout; playing=1;paused=0;secpos=588; LOG("CD play track %d lba %d..%d\n",track_at(a),a,end); }
    else if(cmd==0x85){ if(playing){playing=0;paused=1;} else paused=0; LOG("CD stop\n"); }
    else if(cmd==0x88){ if(paused){playing=1;paused=0;} }
    else if(cmd!=12&&cmd!=13&&cmd!=14&&cmd!=0x83&&cmd!=7) LOG("cd cmd %x\n",cmd);
    return 0x100|(playing?0x200:0);
}
void mscdex(u32*a,u32*b,u32*cx,u32*d,u32 es){
    (void)d; u32 q=es+(*b&0xffff);
    switch(*a&0xffff){
    case 0x1500: *b=bin?1:0; *cx=3; break;
    case 0x150b: *b=0xadad; *a=(*cx&0xffff)==3; break;
    case 0x150c: *b=0x20a; break; case 0x150d: w8(q,3); break;
    case 0x1510: w16(q+3,request(q)); break;
    default: LOG("mscdex %x\n",*a); }
}
int cd_render(s16*o,int n){
    if(!playing)return 0;
    for(int i=0;i<n;i++){
        if(secpos>=588){ if(pos>=end||!bin){playing=0;return i>0;} fseeko(bin,(off_t)filepos(pos)*2352,SEEK_SET); if(fread(sec,1,2352,bin)!=2352){playing=0;return i>0;} if(!trk[track_at(pos)].audio)memset(sec,0,sizeof sec); pos++; secpos=0; }
        o[i*2]=sec[secpos*2];o[i*2+1]=sec[secpos*2+1];secpos++; }
    return 1;
}
