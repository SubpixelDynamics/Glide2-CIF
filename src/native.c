/* NFS II SE, Glide 2.4 Win32 x86. Experimental CIFCore backend. */
#include <windows.h>
#include <string.h>
#include <math.h>
#include "cifcore.h"
#include "ids.h"

#define MEM (2UL<<20)
#define VMAX 65536
#define BMAX 16384
#define SKY_MAX 1536
#ifndef CIF_INDEX_MIN
#define CIF_INDEX_MIN 32
#endif
typedef struct { DWORD smallLod,large,aspect,fmt; void *data; } Info;
typedef struct {
    DWORD addr,fmt,side,stamp,pal,key,frame;
    DWORD compact,nextColor,variant, validated, sampler, capacity,hasKey,zeroKey;
    CIF_IndexedTexture map;
} Image;
typedef struct { DWORD id,colors[256]; } Palette;
static struct {
    CIF_Device *dev;
    DWORD frame, revision, key, palette[256], pal, clip[4], clear;
    DWORD pending,locked,lockBuffer,lockWrite,lockOrigin;
    DWORD source, mode, cmp, write, textured, filter, masked, blend, target;
    DWORD clamp, alphaTest, alphaRef, epoch, hits, misses, unchanged;
    DWORD paletteNext, paletteHits, mapBytes;
    Palette palettes[16];
    /* Packed 1555 tiles can share a CI8 palette until submission. */
    BYTE indexOf[32768];
    WORD colors[256];
    unsigned usedColors, firstTile;
    DWORD n,b,dropped,unsupported,empty;
    unsigned mirror,mirrorTriangles,linesSkipped,allowGroup,vqMin,blit;
    unsigned passCount,clearCount,frameVertices,frameBatches;
#ifdef CIF_HAS_PASS_PROFILE
    CIF_PassProfile pass,totals;
    int timing;
#endif
    DWORD fogColor,fogMode,cull,dither,alphaCombine,gamma,canFog;
    unsigned glideSkyFog,skyCount;
    CIF_Vertex sky[SKY_MAX];
    BYTE fog[64];
    CIF_Texture *selected;
    DWORD versions[MEM/8];
    BYTE mem[MEM];
    WORD lfb[2][480][1024];
    Image images[CIF_MAX_TEXTURES];
    CIF_Vertex vertices[VMAX];
    CIF_Batch batches[BMAX];
} g;

/* Freeze the palette before any tile in this group can reach CIFCore.
   Each map owns its snapshot. CIFCore shares identical driver palettes. */
static void finishTiles(void)
{
    unsigned pal[256],i;
    if(!g.firstTile)return;
    ZeroMemory(pal,sizeof(pal));
    for(i=1;i<=g.usedColors;i++){
        WORD v=g.colors[i];
        pal[i]=(((v>>10)&31)*255/31<<16)|(((v>>5)&31)*255/31<<8)|((v&31)*255/31);
        g.indexOf[v]=0;
    }
    while(g.firstTile){
        Image *s=&g.images[g.firstTile-1];
        memcpy((void*)s->map.colors,pal,sizeof(pal));
        g.firstTile=s->nextColor;
    }
    g.usedColors=0;
}

/* Convert the actual Glide upload, after the game has tiled or recoloured
   the image. A 32x32 allocation holds 1024 indices plus the palette.
   Reserve index 0 for a transparent texel. Never quantize HUD colours. */
static void compactTile(Image *s,WORD *pixels,unsigned count)
{
    unsigned i,previous=g.usedColors;
    BYTE *out=(BYTE*)pixels;
    for(i=0;i<count;i++){
        WORD v=pixels[i]&32767;
        if(!pixels[i] || g.indexOf[v])continue;
        if(g.usedColors==255){
            while(g.usedColors>previous)g.indexOf[g.colors[g.usedColors--]]=0;
            if(previous){
                finishTiles();
                compactTile(s,pixels,count);
            }
            return;
        }
        g.indexOf[v]=(BYTE)++g.usedColors;
        g.colors[g.usedColors]=v;
    }
    for(i=0;i<count;i++)out[i]=pixels[i] ? g.indexOf[pixels[i]&32767] : 0;
    s->map.indices=out;
    s->map.colors=(unsigned*)(out+count);
    s->nextColor=g.firstTile;
    g.firstTile=s->map.base.id;
    s->compact=1;
}

static int submitPass(unsigned flags,WORD *pixels,int *fmt)
{
    int ok;
    finishTiles();
    if(!g.dev || g.locked)return 0;
    if(!g.b && !g.pending && !flags)return 1;
    ++g.passCount;g.frameVertices+=g.n;g.frameBatches+=g.b;
    if(g.pending&CIF_CLEAR_COLOR)++g.clearCount;
#ifdef CIF_COALESCE
    if(g.allowGroup)flags|=CIF_COALESCE;
#endif
    ok=CIF_SubmitBatches(g.dev,g.clear,NULL,g.batches,g.b,pixels,fmt,
                         g.pending|flags|(g.target?0:CIF_FRONT));
#ifdef CIF_HAS_PASS_PROFILE
    if(g.timing){
#define ACCUM(field) g.totals.field+=g.pass.field
        ACCUM(prepare);ACCUM(clear);ACCUM(lock);ACCUM(setup);ACCUM(draw);
        ACCUM(end);ACCUM(present);ACCUM(switches);ACCUM(states);ACCUM(lists);ACCUM(merged);
#undef ACCUM
    }
#endif
    g.skyCount=0;
    g.pending=0;
    if(!(flags&CIF_FLIP)){g.b=0;g.n=0;g.selected=NULL;}
    return ok;
}

static BOOL CALLBACK gridWindow(HWND window, LPARAM dst)
{
    if(GetWindow(window,GW_OWNER))return TRUE;
    *(HWND*)dst=window;
    return FALSE;
}

static void logmsg(const char *s)
{
    OutputDebugStringA(s);
    OutputDebugStringA("\r\n");
}

#include "vqpack.inc"

static DWORD bytes(DWORD lod,DWORD large,DWORD aspect,DWORD fmt)
{
    DWORD n;
    if(lod!=large || lod>8 || aspect!=3 ||
       (fmt!=5 && fmt!=10 && fmt!=11 && fmt!=12)) return 0;
    n=(65536UL>>(lod*2))*(fmt==5?1:2);
    return (n+7)&~7UL;
}

static WORD convert(DWORD fmt,DWORD value,DWORD key)
{
    DWORD c,r,b,h,alpha=1;
    if(fmt==5) {
        c=g.palette[value]; r=c>>16&255; h=c>>8&255; b=c&255;
    } else if(fmt==12) {
        alpha=(value>>12)>0;
        r=((value>>8)&15)*17; h=((value>>4)&15)*17; b=(value&15)*17;
    } else {
        if(fmt==11) alpha=value>>15;
        r=((value>>(fmt==10?11:10))&31)*255/31;
        h=fmt==10?((value>>5)&63)*255/63:((value>>5)&31)*255/31;
        b=(value&31)*255/31;
    }
    if(((r<<16)|(h<<8)|b)==key) alpha=0;
    return (WORD)((alpha<<15)|((r>>3)<<10)|((h>>3)<<5)|(b>>3));
}

/* Epochs advance only when bytes change. A partial write changes the newest
   epoch in every overlapping range, including the interior of a larger map. */
static DWORD rangeStamp(DWORD address,DWORD size)
{
    DWORD stamp=0,i;
    for(i=0;i<size/8;i++){
        DWORD v=g.versions[address/8+i];
        if(!v)return 0;
        if(v>stamp)stamp=v;
    }
    return stamp;
}

/* The two alternating palettes in the race must not cause a complete
   re-expansion of the indexed maps on every change. */
static void setPalette(const DWORD *colors)
{
    unsigned i;
    Palette *p;
    if(g.pal && !memcmp(g.palette,colors,1024)){g.paletteHits++;return;}
    for(i=0;i<16;i++)
        if(g.palettes[i].id && !memcmp(g.palettes[i].colors,colors,1024))break;
    if(i==16){
        p=&g.palettes[g.paletteNext++%16];
        memcpy(p->colors,colors,1024);p->id=++g.revision;
    }else{
        p=&g.palettes[i];g.paletteHits++;
    }
    memcpy(g.palette,colors,1024);g.pal=p->id;g.selected=NULL;
}

/* CIF compares CI8 indices, Glide keys a resolved RGB value. Exchange the
   keyed entry with zero, including duplicate key colours, without modifying
   emulated TMU bytes or a palette still referenced by a queued draw. */
static void indexed(Image *slot,WORD *storage,DWORD start,DWORD count,DWORD key)
{
    unsigned *colors=(unsigned*)storage;
    BYTE *indices=(BYTE*)(colors+256);
    BYTE remap[256];
    unsigned i,zero=0;
    slot->map.indices=indices;slot->map.colors=colors;
    memcpy(colors,g.palette,1024);
    for(i=0;i<256;i++)if((colors[i]&0xffffff)==key){zero=i;break;}
    slot->hasKey=i<256;
    if(!slot->hasKey){memcpy(indices,g.mem+start,count);return;}
    for(i=0;i<256;i++)remap[i]=(BYTE)((colors[i]&0xffffff)==key?0:i?i:zero);
    colors[zero]=colors[0];colors[0]=key;
    for(i=0;i<count;i++)indices[i]=remap[g.mem[start+i]];
}

/* Pin each version through its swap, even when the game reuses a TMU address. */
enum { TEX_NORMAL, TEX_ALPHA_ONLY, TEX_SCREEN };
static CIF_Texture *resolveMap(DWORD addr,const Info *info,DWORD variant)
{
    DWORD size=bytes(info->smallLod,info->large,info->aspect,info->fmt);
    DWORD i,side,stamp=0,pal=info->fmt==5?g.pal:0;
    DWORD key=g.masked?g.key:0xffffffffUL;
    DWORD hash=((addr>>3)*2654435761UL)>>20;
    DWORD sampler=g.clamp, count,alloc;
    Image *slot=NULL,*old=NULL;
    WORD *pixels;
    if(!size || (addr&7) || addr>MEM-size) return NULL;
    side=256>>info->large;
    count=side*side;
    if(info->fmt==10 && !g.masked)sampler|=CIF_MAP_565;
    else if(info->fmt==12)sampler|=CIF_MAP_4444;
    else if(info->fmt==5 && (side>=CIF_INDEX_MIN || (pack.count && side>=16)))sampler|=CIF_MAP_CI8;
    else sampler|=CIF_MAP_1555;
    for(i=0;i<CIF_MAX_TEXTURES;i++) {
        Image *s=&g.images[(hash+i)%CIF_MAX_TEXTURES];
        if(!s->map.base.id){if(!slot)slot=s;break;}
        if(s->frame!=g.frame && (!old || s->frame<old->frame))old=s;
        if(s->variant==variant && s->addr==addr && s->side==side && s->fmt==info->fmt &&
           s->sampler==sampler && s->pal==pal && s->key==key) {
            if(s->validated!=g.epoch && !stamp)stamp=rangeStamp(addr,size);
            if(s->validated==g.epoch || s->stamp==stamp) {
                s->validated=g.epoch;s->frame=g.frame;g.hits++;return &s->map.base;
            }
            if(s->frame!=g.frame && !slot)slot=s;
        }
    }
    if(!slot)slot=old;
    if(!slot)return NULL;
    if(!stamp)stamp=rangeStamp(addr,size);
    if(!stamp)return NULL;
    g.misses++;
    pixels=(WORD*)slot->map.base.texels;
    alloc=(sampler&CIF_MAP_CI8)?1024+count:count*2;
    if(slot->capacity<alloc) {
        pixels=HeapAlloc(GetProcessHeap(),0,alloc);
        if(!pixels)return NULL;
        if(slot->map.base.texels)HeapFree(GetProcessHeap(),0,(void*)slot->map.base.texels);
        g.mapBytes+=alloc-slot->capacity;
        slot->capacity=alloc;
    }
    slot->hasKey=g.masked;slot->zeroKey=0;
    if(sampler&CIF_MAP_CI8)indexed(slot,pixels,addr,count,key);
    else if(info->fmt!=5 && !g.masked){
        memcpy(pixels,g.mem+addr,count*2);
        if(info->fmt==11){
            for(i=0;i<count && (pixels[i]&0x8000);i++){}
            slot->hasKey=i!=count;
            if(slot->hasKey){
                for(i=0;i<count;i++){
                    WORD v=pixels[i];
                    if(v && v<=0x8000)break;
                }
                slot->zeroKey=i==count;
            }
        }
    }
    else if(info->fmt==12) {
        WORD k=(WORD)(((key>>12)&0xf00)|((key>>8)&0xf0)|((key>>4)&0xf));
        for(i=0;i<count;i++) {
            WORD x=((WORD*)(g.mem+addr))[i];
            pixels[i]=(x&4095)==k?0:x;
        }
    } else for(i=0;i<count;i++) {
        DWORD x=info->fmt==5?g.mem[addr+i]:((WORD*)(g.mem+addr))[i];
        pixels[i]=convert(info->fmt,x,key);
    }
    slot->validated=g.epoch;slot->sampler=sampler;
    slot->addr=addr;slot->fmt=info->fmt;slot->side=side;
    slot->stamp=stamp;slot->pal=pal;slot->key=key;slot->frame=g.frame;
    slot->map.base.id=(unsigned)(slot-g.images)+1;slot->map.base.revision=++g.revision;
    slot->map.base.width=slot->map.base.height=side;slot->map.base.texels=pixels;
    slot->variant=variant;
    slot->map.base.vq=side>=g.vqMin && variant!=TEX_ALPHA_ONLY && info->fmt==11 && (!slot->hasKey || slot->zeroKey)
        ? lookupVQ(pixels,side,slot->hasKey) : NULL;
    slot->compact=0;
    if(variant==TEX_SCREEN && !g.masked &&
       !slot->map.base.vq && !slot->hasKey)
        compactTile(slot,pixels,count);
    return &slot->map.base;
}

static CIF_Texture *resolve(DWORD addr,const Info *info)
{
    return resolveMap(addr,info,TEX_NORMAL);
}

static DWORD addr;
static Info info;
static void source(DWORD tmu,DWORD address,DWORD levels,const Info *texture)
{
    if(g.selected && !tmu && levels==3 && addr==address &&
       info.fmt==texture->fmt && info.large==texture->large &&
       info.smallLod==texture->smallLod && info.aspect==texture->aspect)return;
    g.selected=NULL;addr=address;info=*texture;g.source=!tmu && levels==3;
}
/* SST-1 encodes reciprocal W as a leading-zero count and inverted 12-bit
   significand. The mantissa is rounded toward the farther code. */
static __forceinline DWORD wCode(float q)
{
    DWORD f;
    memcpy(&f,&q,4);
    if(f>=0x3f800000UL)return f>0x7f800000UL?0xf001:0;
    if(f<0x37800000UL)return 0xf001;
    f=(0x3f800000UL-f+2047)>>11;
    return f>0xffff ? 0xffff : f;
}

static __forceinline unsigned fogAmount(DWORD code)
{
    unsigned idx=code>>10;
    int lo=g.fog[idx];
    if(idx<63)lo+=((g.fog[idx+1]-lo)*(int)((code>>2)&255))>>8;
    return lo;
}

#include "meter.inc"
/* Optional local settings, independent of the game's working directory. */
static void options(void)
{
    HMODULE module=GetModuleHandleA("GLIDE2X.DLL");
    char file[MAX_PATH],*base;
    DWORD n;
    if(!module)return;
    n=GetModuleFileNameA(module,file,sizeof(file));
    if(!n || n>=sizeof(file))return;
    base=strrchr(file,'\\');
    if(!base || base-file+1+sizeof("NFS2CIF.INI")>sizeof(file))return;
    lstrcpyA(base+1,"NFS2CIF.INI");
#ifdef CIF_COALESCE
    g.allowGroup=GetPrivateProfileIntA("Rendering","GroupBatches",0,file)==1;
#endif
    g.blit=GetPrivateProfileIntA("Rendering","BlitPresent",1,file)==1;
    if(g.blit)CIF_SetBlitPresent(g.dev,1);
    g.vqMin=GetPrivateProfileIntA("Rendering","VQMinSize",64,file)==128 ? 128 : 64;
    g.glideSkyFog=GetPrivateProfileIntA("Rendering","GlideSkyFog",0,file)==1;
    if(GetPrivateProfileIntA("Rendering","Profile",0,file)==1)startMeter(file);
    if(GetPrivateProfileIntA("Rendering","UseVQ",0,file)==1){
        lstrcpyA(base+1,"NFS2.VQP");
        loadPack(file);
        /* Keep palette selection in submission order for VQ textures. */
        if(pack.count)g.allowGroup=0;
    }
}

/* The sky overlay uses source alpha plus one, without depth or keying.
   CIF cannot fog and blend simultaneously. Split the additive term into
   texture * alpha * visibility and fog colour * alpha * (1-visibility).
   Adjacent polygons sharing a map need only two batches in total. */
static void skyPass(CIF_Vertex *p,unsigned count,CIF_Texture *map,unsigned flags)
{
    CIF_Batch *tex=NULL,*light;
    unsigned i,j;
    if(g.b>=2 && g.skyCount){
        CIF_Batch *prior=g.batches+g.b-2;
        if(prior->texture==map && prior->flags==flags && prior->blend==CIF_ALPHA_ADD &&
           prior[1].blend==CIF_ADD && prior[1].vertices+prior[1].count==g.sky+g.skyCount)
            tex=prior;
    }
    if(!tex){
        tex=g.batches+g.b;g.b+=2;
        tex->vertices=g.vertices+g.n;tex->texture=map;tex->flags=flags;
        tex->page=-1;tex->blend=CIF_ALPHA_ADD;tex->count=0;
        light=tex+1;
        light->vertices=g.sky+g.skyCount;light->texture=NULL;light->flags=0;
        light->page=-1;light->blend=CIF_ADD;light->count=0;
    }
    for(i=2;i<count;i++)for(j=0;j<3;j++){
        CIF_Vertex v=p[j?i+j-2:0];
        float f=v.w>=1.0f?0:fogAmount(wCode(v.w))*(1.f/255.f);
        float amount=f*v.a*(1.f/255.f);
        v.a*=1.f-f;g.vertices[g.n++]=v;
        v.r=((g.fogColor>>16)&255)*amount;
        v.g=((g.fogColor>>8)&255)*amount;
        v.b=(g.fogColor&255)*amount;v.a=255;
        g.sky[g.skyCount++]=v;
    }
    tex->count+=3*(count-2);tex[1].count=tex->count;
}

static __forceinline void unpack(CIF_Vertex *v,const float *p)
{
    float q=p[8];
    v->x=p[0]-786432.0f;v->y=p[1]-786432.0f;
    memcpy(&v->r,p+3,12);v->a=p[7];
    v->w=q;
    if(g.textured){v->s=p[9]*(1.0f/256);v->t=p[10]*(1.0f/256);}
    else v->s=v->t=0;
    /* SST-1 interpolates reciprocal W before encoding a depth value.
       CIF interpolates the supplied Z directly. Use a decreasing affine
       transform of reciprocal W so that comparisons commute with
       interpolation. Interpolating the nonlinear code instead can hide
       the near road markings when the asphalt spans an exponent boundary.
       Fog still indexes the original SST-1 table via wCode(). */
    v->z=g.mode==2?(1.0f-q)*65535.0f:p[6];
    if(v->z<0)v->z=0;
    if(v->z>65535)v->z=65535;
}

static void emit(CIF_Vertex *p,unsigned count)
{
    CIF_Batch *b;
    unsigned flags=0,i,blend=g.blend;
    CIF_Texture *m=NULL;
    if(count<3)return;
    if(g.textured) {
        /* Keep perspective surfaces in their original format when VQ is
           unavailable. Indexed filtering differs on receding geometry. */
        unsigned variant=TEX_NORMAL;
        if(pack.count && info.fmt==11 && info.large<=3 && p[0].w==1.f){
            for(i=1;i<count && p[i].w==1.f;i++){}
            if(i==count)variant=TEX_SCREEN;
        }
        if(g.source && (!g.selected || g.images[g.selected->id-1].variant!=variant))
            g.selected=variant==TEX_NORMAL ? resolve(addr,&info) : resolveMap(addr,&info,variant);
        m=g.selected;
        if(!m){g.dropped++;return;}
        flags=CIF_MODULATE|CIF_PERSPECTIVE|g.images[m->id-1].sampler;
        if(g.images[m->id-1].compact)flags=(flags&~CIF_MAP_1555)|CIF_MAP_CI8;
        if(g.filter)flags|=CIF_LINEAR;
        if(flags&CIF_MAP_4444)flags|=CIF_TEX_ALPHA;
        else if(g.images[m->id-1].hasKey && (g.masked || (info.fmt==11 && g.alphaTest==4)))flags|=CIF_MASKED;
    }
    /* Common opaque world triangles need only visibility in vertex alpha.
       Keep fractional alpha, cutouts and clipped polygons on the full path. */
    if(count==3 && g.fogMode==2 && g.canFog && m && blend==CIF_ALPHA &&
       !(flags&(CIF_MASKED|CIF_TEX_ALPHA)) && !(m->vq && m->vq->masked) &&
       p[0].a==255.f && p[1].a==255.f && p[2].a==255.f){
        blend=CIF_OPAQUE;
        flags|=CIF_FOG;
        for(i=0;i<3;i++){
            float q=p[i].w;
            p[i].a=q>=1.f ? 255.f : (float)(255-(int)fogAmount(wCode(q)));
        }
        goto depthState;
    }
    /* Screen-aligned 1555 glyphs at the near plane have fractional alpha
       after filtering. A binary mask erases the antialiased edges. Keep
       the depth-tested cutout path for world geometry and keyed indices. */
    if(g.fogMode==2 && blend==CIF_ALPHA && g.filter &&
       (flags&(CIF_MAP_1555|CIF_MASKED))==(CIF_MAP_1555|CIF_MASKED)){
        for(i=0;i<count && p[i].w==1.f && p[i].a==255.f;i++){}
        if(i==count)flags=(flags&~CIF_MASKED)|CIF_TEX_ALPHA;
    }
    /* VQ has a colour key, not a filtered alpha channel. A second version
       keeps queued cutouts intact if a later draw needs the original alpha. */
    if(m && m->vq && m->vq->masked){
        if(flags&CIF_MASKED)flags|=CIF_ZERO_KEY;
        else {
            m=resolveMap(addr,&info,TEX_ALPHA_ONLY);
            if(!m){g.dropped++;return;}
        }
    }
    if(blend==CIF_ALPHA && !(flags&CIF_TEX_ALPHA)){
        for(i=0;i<count && p[i].a>=255.0f;i++){}
        if(i==count)blend=CIF_OPAQUE;
    }
    /* On the tested Rage Pro, a modulated 1555 mask also modulates the
       vertex fade. Use a zero key only when all transparent pixels are
       black and all black pixels are transparent. */
    if((flags&CIF_MASKED) && g.images[m->id-1].zeroKey &&
       (blend!=CIF_OPAQUE || (g.fogMode==2 && p[0].w<1.f)))
        flags|=CIF_ZERO_KEY;
    if(g.fogMode==2){
        if(g.glideSkyFog && blend==CIF_ALPHA_ADD && !g.write && g.cmp==7 &&
           (flags&CIF_MAP_1555) && !(flags&CIF_MASKED) &&
           g.b+2<=BMAX && g.n+3*(count-2)<=VMAX && g.skyCount+3*(count-2)<=SKY_MAX){
            skyPass(p,count,m,flags);
            return;
        }
        /* CIF's interpolated fog and blending share the alpha channel. For
           translucent passes approximate the fog on the incoming colour. */
        if(g.canFog && g.textured && blend==CIF_OPAQUE && !(flags&CIF_MASKED))flags|=CIF_FOG;
        for(i=0;i<count;i++){
            CIF_Vertex *v=p+i;
            /* A HUD vertex at W=1 should retain its full 5-bit colour.
               The near-table residue can darken it by a complete step. */
            unsigned f=v->w>=1.0f ? 0 : fogAmount(wCode(v->w));
            if(flags&CIF_FOG)v->a=(float)(255-f);
            else if(f){
                float amount=(float)f*(1.0f/255);
                v->r+=(((g.fogColor>>16)&255)-v->r)*amount;
                v->g+=(((g.fogColor>>8)&255)-v->g)*amount;
                v->b+=((g.fogColor&255)-v->b)*amount;
            }
        }
    }
depthState:
    if(g.mode && (g.cmp!=7 || g.write)) {
        flags|=CIF_DEPTH;
        if(g.write)flags|=CIF_WRITE_DEPTH;
        if(g.cmp==7)flags|=CIF_DEPTH_ALWAYS;
    }
    if(g.n+3*(count-2)>VMAX || g.b>=BMAX){g.dropped++;return;}
    b=g.b?&g.batches[g.b-1]:NULL;
    if(!b || b->flags!=flags || b->texture!=m || b->blend!=(int)blend) {
        b=&g.batches[g.b++];b->vertices=g.vertices+g.n;b->count=0;
        b->flags=flags;b->page=-1;b->texture=m;b->blend=(int)blend;
    }
    if(count==3 && p==g.vertices+g.n){
        g.n+=3;b->count+=3;return;
    }
    for(i=2;i<count;i++) {
        g.vertices[g.n++]=p[0];g.vertices[g.n++]=p[i-1];g.vertices[g.n++]=p[i];
        b->count+=3;
    }
}

static void polygon(CIF_Vertex *p,unsigned n)
{
    CIF_Vertex temp[2][12];
    unsigned k,i,j,mask=0,all=15;
    float x1=(float)g.clip[0],x2=(float)g.clip[2];
    float y1=(float)g.clip[1],y2=(float)g.clip[3];
    for(i=0;i<n;i++){
        unsigned edges=(p[i].x<x1?1:0)|(p[i].y<y1?2:0)|
                       (p[i].x>x2?4:0)|(p[i].y>y2?8:0);
        mask|=edges;all&=edges;
    }
    if(all)return;
    if(!mask){emit(p,n);return;}
    for(k=0;k<4 && n>=3;k++) {
        CIF_Vertex *out=temp[k&1],*a=p+n-1;
        float limit=(float)g.clip[k];
        unsigned len=0;
        if(!(mask&(1u<<k)))continue;
        out=temp[p==temp[0]];
        for(i=0;i<n;i++) {
            CIF_Vertex *b=p+i;
            float x=(k&1)?a->y:a->x,y=(k&1)?b->y:b->x;
            int inA=k<2?x>=limit:x<=limit,inB=k<2?y>=limit:y<=limit;
            if(inA!=inB) {
                float t=(limit-x)/(y-x);
                float v[10],u[10];
                memcpy(v,a,sizeof(v));memcpy(u,b,sizeof(u));
                for(j=0;j<10;j++)v[j]+=(u[j]-v[j])*t;
                v[k&1]=limit;memcpy(&out[len++],v,sizeof(v));
            }
            if(inB)out[len++]=*b;
            a=b;
        }
        p=out;n=len;
    }
    emit(p,n);
}

/* NFS supplies biased coordinates: in this range one float ULP is one
   sixteenth of a pixel. Compare sample columns/rows before shading. */
static __forceinline int sameBin(const float *a,const float *b,const float *c)
{
    DWORD x,y,z,base;
    memcpy(&x,a,4);memcpy(&y,b,4);memcpy(&z,c,4);
    if(x==y && y==z)return 1;
    /* Quarter-pixel setup may round either way at a tie. Retain a
       triangle whenever rounding could move an edge across a sample. */
    base=(x+1)&~15UL;
    return (x+10-base)<16 && (y+1-base)<7 && (z+1-base)<7;
}

/* In [786432, 786432+640], the game's biased floats form an ordered
   28.4 grid. Use the same inclusive edges as polygon() and send anything
   crossing a clip plane through the regular floating-point clipper. */
static __forceinline DWORD coordinate(const float *p)
{
    DWORD v;
    memcpy(&v,p,4);
    return v;
}

static __forceinline int inside3(const float *a,const float *b,const float *c)
{
    DWORD x=0x49400000UL+(g.clip[0]<<4),y=0x49400000UL+(g.clip[1]<<4);
    DWORD w=(g.clip[2]-g.clip[0])<<4,h=(g.clip[3]-g.clip[1])<<4;
    return (coordinate(a)-x)<=w && (coordinate(b)-x)<=w && (coordinate(c)-x)<=w &&
           (coordinate(a+1)-y)<=h && (coordinate(b+1)-y)<=h && (coordinate(c+1)-y)<=h;
}

static void triangle(const float *a,const float *b,const float *c)
{
    CIF_Vertex *p;
    if(g.clip[0]>=g.clip[2] || g.clip[1]>=g.clip[3])return;
    if(g.mirror){
        DWORD x=0x49400000UL+(486<<4),y=0x49400000UL+(40<<4);
        ++g.mirrorTriangles;
        if((coordinate(a)<x && coordinate(b)<x && coordinate(c)<x) ||
           (coordinate(a)>x+2400 && coordinate(b)>x+2400 && coordinate(c)>x+2400) ||
           (coordinate(a+1)<y && coordinate(b+1)<y && coordinate(c+1)<y) ||
           (coordinate(a+1)>y+1120 && coordinate(b+1)>y+1120 && coordinate(c+1)>y+1120))return;
    }
    if(sameBin(a,b,c) || sameBin(a+1,b+1,c+1)){
        g.empty++;return;
    }
    if(g.n+3>VMAX){g.dropped++;return;}
    p=g.vertices+g.n;
    unpack(p,a);unpack(p+1,b);unpack(p+2,c);
    if(g.cull){
        float area=(p[1].x-p[0].x)*(p[2].y-p[0].y)-(p[1].y-p[0].y)*(p[2].x-p[0].x);
        if(g.cull==1?area<=0:area>=0)return;
    }
    if(inside3(a,b,c))emit(p,3);
    else polygon(p,3);
}

/* A second clear occurs inside the rear-view window after the main view.
   Queue a solid rectangle in command order, writing the requested depth. */
static void clearRect(DWORD rgb,DWORD z)
{
    unsigned i;
    CIF_Batch *b;
    static const BYTE corners[6]={0,1,3,0,3,2};
    if(g.clip[0]>=g.clip[2] || g.clip[1]>=g.clip[3])return;
    if(!g.b && !g.clip[0] && !g.clip[1] && g.clip[2]==640 && g.clip[3]==480 && z==65535){
        g.clear=rgb&0xffffff;
        g.pending|=CIF_CLEAR_COLOR;
        if(g.mode && g.write)g.pending|=CIF_CLEAR_DEPTH;
        return;
    }
    if(g.b==BMAX || g.n+6>VMAX){g.dropped++;return;}
    b=&g.batches[g.b++];b->vertices=g.vertices+g.n;b->count=6;
    b->flags=g.mode && g.write ? CIF_DEPTH|CIF_WRITE_DEPTH|CIF_DEPTH_ALWAYS : 0;
    b->page=-1;b->texture=NULL;b->blend=CIF_OPAQUE;
    for(i=0;i<6;i++){
        CIF_Vertex *v=&g.vertices[g.n++];
        v->x=(float)g.clip[2*(corners[i]&1)];v->y=(float)g.clip[1+(corners[i]&2)];
        v->z=(float)(z&65535);v->w=1;v->s=v->t=0;
        v->r=(float)((rgb>>16)&255);v->g=(float)((rgb>>8)&255);
        v->b=(float)(rgb&255);v->a=255;
    }
}
static void closeDevice(void)
{
    unsigned i;
    if(g.dev)CIF_Close(g.dev);
    stopMeter();
    for(i=0;i<CIF_MAX_TEXTURES;i++)if(g.images[i].map.base.texels){
        HeapFree(GetProcessHeap(),0,(void*)g.images[i].map.base.texels);
    }
    freePack();
    ZeroMemory(&g,sizeof(g));
}

/* Glide exposes a 1024-word stride on SST-1. Stage locks independently of
   DirectDraw's actual pitch, retaining pixels that the caller didn't touch. */
static DWORD lockBuffer(DWORD *a)
{
    DWORD *out=(DWORD*)a[5];
    DWORD mode=a[0]&~16UL;
    if(mode>1 || a[1]>1 || (a[2]!=0 && a[2]!=0xff) ||
       a[3]>1 || a[4] || !out || out[0]!=20 || !submitPass(0,NULL,NULL))return 0;
    if(!CIF_Transfer565(g.dev,a[1],0,0,0,640,480,g.lfb[a[1]][a[3]?479:0],a[3]?-2048:2048))
        return 0;
    g.locked=1;g.lockBuffer=a[1];g.lockWrite=mode;g.lockOrigin=a[3];
    out[1]=(DWORD)g.lfb[a[1]];out[2]=2048;out[3]=0;out[4]=a[3];
    return 1;
}

static DWORD unlockBuffer(DWORD *a)
{
    if(!g.locked || (a[0]&~16UL)!=g.lockWrite || a[1]!=g.lockBuffer)return 0;
    g.locked=0;
    return !g.lockWrite || CIF_Transfer565(g.dev,a[1],1,0,0,640,480,
                     g.lfb[a[1]][g.lockOrigin?479:0],g.lockOrigin?-2048:2048);
}

static DWORD dispatch(DWORD id,DWORD *a)
{
    DWORD size,i;
    Info *in;
    CIF_Vertex p[4];
    HWND w;
    static const DWORD board[]={1,0,2,2,1,0,1,2,0,0,0,0};
    switch(id) {
    case ID_grGlideInit:closeDevice();break;
    case ID_grSstQueryHardware:memcpy((void*)a[0],board,sizeof(board));return 1;
    case ID_grGlideGetVersion:lstrcpyA((char*)a[0],"Glide 2.4");break;
    case ID_grSstWinOpen:
        if(a[1]!=7 || a[3] || a[4] || a[5]!=2 || a[6]!=1 || g.dev)return 0;
        w=a[0]?(HWND)a[0]:GetActiveWindow();
        if(!w)w=GetFocus();
        if(!w)EnumThreadWindows(GetCurrentThreadId(),gridWindow,(LPARAM)&w);
        if(!w)logmsg("No game window");
        if(!w || GetWindowThreadProcessId(w,NULL)!=GetCurrentThreadId())return 0;
        g.dev=CIF_Open(w,640,480,logmsg);
        if(g.dev)options();
        g.frame=1;g.clip[2]=640;g.clip[3]=480;g.target=1;
        return g.dev!=NULL;
    case ID_grGlideShutdown:case ID_grSstWinClose:closeDevice();break;
    case ID_grTexMaxAddress:return MEM-8;
    case ID_grTexCalcMemRequired:return bytes(a[0],a[1],a[2],a[3]);
    case ID_guFogGenerateExp: {
        float density;
        BYTE *table=(BYTE*)a[0];
        double scale;
        memcpy(&density,&a[1],4);
        scale=1.0-exp(-density*52428.8);
        for(i=0;i<64;i++) {
            double w=(double)(1UL<<(i/4))*8.0/(8-(i&3));
            table[i]=scale>0?(BYTE)(255.0*(1.0-exp(-density*w))/scale):0;
        }
        break;
    }
    case ID_grFogTable:memcpy(g.fog,(void*)a[0],64);break;
    case ID_grFogMode:g.fogMode=a[0];if(a[0] && a[0]!=2)g.unsupported++;break;
    case ID_grFogColorValue:
        if(g.fogColor!=a[0] && g.b && !submitPass(0,NULL,NULL))logmsg("CIF fog pass failed");
        g.fogColor=a[0];g.canFog=CIF_SetFogColor(g.dev,g.fogColor);
        break;
    case ID_grCullMode:g.cull=a[0];break;
    case ID_grDitherMode:
        g.dither=a[0];
        /* CIF texture dithering worsens the RGB555 match for the retail
           dither setting. Keep the driver's untextured-only default. */
        CIF_SetDither(g.dev,a[0]?-1:0);
        break;
    case ID_grGammaCorrectionValue:{
        float gamma;
        BYTE curve[256];
        if(g.gamma==a[0])break;
        memcpy(&gamma,a,sizeof(gamma));
        if(!(gamma>=0.5f && gamma<=3.0f)){g.unsupported++;break;}
        if(gamma!=1.0f)for(i=0;i<256;i++)
            curve[i]=(BYTE)(255.0*pow((double)i/255,1.0/gamma)+.5);
        if(!CIF_SetGammaCurve(g.dev,gamma==1.0f?NULL:curve))
            logmsg("Primary gamma unavailable, keeping display ramp");
        else if(gamma!=1.0f)logmsg("Primary gamma applied");
        g.gamma=a[0];break;
    }
    case ID_grTexCombine:
        if(a[0] || a[1]!=1 || a[2] || a[3]!=1 || a[4] || a[5] || a[6])g.unsupported++;
        break;
    case ID_grTexCombineFunction:if(a[0] || a[1]!=1)g.unsupported++;break;
    case ID_grTexMipMapMode:if(a[0] || a[1] || a[2])g.unsupported++;break;
    case ID_grTexDownloadMipMap:
        g.selected=NULL;
        in=(Info*)a[3];
        size=bytes(in->smallLod,in->large,in->aspect,in->fmt);
        if(a[0] || a[2]!=3 || !size || a[1]>MEM-size || (a[1]&7)){g.unsupported++;break;}
        i=65536UL>>(2*in->large);
        i*=in->fmt==5?1:2;
        if(!memcmp(g.mem+a[1],in->data,i) && rangeStamp(a[1],size)){++g.unchanged;break;}
        memcpy(g.mem+a[1],in->data,i);
        ++g.epoch;
        for(i=0;i<size/8;i++)g.versions[a[1]/8+i]=g.epoch;
        break;
    case ID_grTexDownloadTable:
        if(a[0] || a[1]!=2){g.unsupported++;break;}
        setPalette((DWORD*)a[2]);
        break;
    case ID_grTexSource:
        source(a[0],a[1],a[2],(const Info*)a[3]);break;
    case ID_grTexFilterMode:g.filter=a[1];break;
    case ID_grTexClampMode:
        g.selected=NULL;g.clamp=(a[1]?CIF_CLAMP_S:0)|(a[2]?CIF_CLAMP_T:0);break;
    case ID_grAlphaTestFunction:g.alphaTest=a[0];break;
    case ID_grAlphaTestReferenceValue:g.alphaRef=a[0]&255;break;
    case ID_grAlphaCombine:
        g.alphaCombine=a[0]==3 && a[3]==1;
        if(!g.alphaCombine && !(a[0]==1 && a[3]==2))g.unsupported++;
        break;
    case ID_grColorCombine:g.textured=a[0]==3 && a[3]==1;break;
    case ID_grAlphaBlendFunction:g.blend=a[1]==4?CIF_ALPHA_ADD:CIF_ALPHA;break;
    case ID_grChromakeyValue:g.selected=NULL;g.key=a[0]&0xffffff;break;
    case ID_grChromakeyMode:g.selected=NULL;g.masked=a[0];break;
    case ID_grClipWindow:
        g.mirror=a[0]==486 && a[1]==40 && a[2]==636 && a[3]==110;
        if(meter.rows){
            if(g.mirror)meter.phase=2;
            else if(!meter.phase)meter.phase=1;
        }
        for(i=0;i<4;i++)g.clip[i]=min(a[i],(i&1)?480UL:640UL);break;
    case ID_grDepthMask:g.write=a[0];break;
    case ID_grDepthBufferMode:g.mode=a[0];break;
    case ID_grDepthBufferFunction:g.cmp=a[0];break;
    case ID_grDrawTriangle:
        triangle((float*)a[0],(float*)a[1],(float*)a[2]);break;
    case ID_grDrawLine:case ID_grDrawPoint:
        if(id==ID_grDrawLine){
            const float *l=(const float*)a[0],*r=(const float*)a[1];
            /* Reject minimap segments fully beyond one edge, allowing
               half a pixel for the quad built below. */
            if((l[0]<786431.5f+g.clip[0] && r[0]<786431.5f+g.clip[0]) ||
               (l[0]>786432.5f+g.clip[2] && r[0]>786432.5f+g.clip[2]) ||
               (l[1]<786431.5f+g.clip[1] && r[1]<786431.5f+g.clip[1]) ||
               (l[1]>786432.5f+g.clip[3] && r[1]>786432.5f+g.clip[3])){
                ++g.linesSkipped;break;
            }
        }
        unpack(p,(float*)a[0]);
        if(id==ID_grDrawPoint)p[1]=p[0];else unpack(p+1,(float*)a[1]);
        if(id==ID_grDrawPoint)p[1].x++;
        p[2]=p[1];p[3]=p[0];
        if((p[1].x-p[0].x)*(p[1].x-p[0].x)>(p[1].y-p[0].y)*(p[1].y-p[0].y)){
            p[0].y-=.5f;p[1].y-=.5f;p[2].y+=.5f;p[3].y+=.5f;
        }else{
            p[0].x-=.5f;p[1].x-=.5f;p[2].x+=.5f;p[3].x+=.5f;
        }
        polygon(p,4);break;
    case ID_grRenderBuffer:
        if(a[0]>1){g.unsupported++;break;}
        if(g.target!=a[0] && !submitPass(0,NULL,NULL))logmsg("CIF render target flush failed");
        g.target=a[0];break;
    case ID_grBufferClear:clearRect(a[0],a[2]);break;
    case ID_grBufferSwap:
        if(!(meter.rows?measuredSwap():submitPass(CIF_FLIP,NULL,NULL)))
            logmsg("NFS CIF submission failed");
        if(g.dropped)logmsg("NFS CIF dropped primitives");
        g.mirrorTriangles=g.linesSkipped=g.passCount=g.clearCount=g.frameVertices=g.frameBatches=0;
        g.selected=NULL;g.dropped=g.b=g.n=0;g.frame++;break;
    case ID_grLfbLock:return lockBuffer(a);
    case ID_grLfbUnlock:return unlockBuffer(a);
    case ID_grLfbReadRegion:
        if(a[0]>1 || !submitPass(0,NULL,NULL))return 0;
        return CIF_Transfer565(g.dev,a[0],0,a[1],a[2],a[3],a[4],(void*)a[6],(int)a[5]);
    case ID_grLfbWriteRegion:
        if(a[0]>1 || a[3]!=0 || !submitPass(0,NULL,NULL))return 0;
        return CIF_Transfer565(g.dev,a[0],1,a[1],a[2],a[4],a[5],(void*)a[7],(int)a[6]);
    case ID_grSstStatus:return 0x0ffff03f;
    case ID_grSstIdle:
        if(g.dev && !submitPass(0,NULL,NULL))logmsg("CIF idle flush failed");
        break;
    case ID_grSstSelect:case ID_grTexMinAddress:
    case ID_grSstIsBusy:break;
    default:g.unsupported++;break;
    }
    return 0;
}
#include "native.inc"
