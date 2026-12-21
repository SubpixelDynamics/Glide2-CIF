#include <stdio.h>
#include <assert.h>
#define CIF_EXACT_VQ
#include "../src/native.c"
static unsigned swaps,vertices,draws,maps,checks;
static DWORD pal[256],lfb[5],hw[128],pixels[65536];
static char version[80];
static BYTE fog[64];
static float v[3][15];
/* Independent fixed point reference. The pixel pipeline takes 32 fractional
 * bits and shifts to the leading bit before inverting the next 12 bits. */
static DWORD fixedW(DWORD fraction)
{
    unsigned e=0,code;
    if(fraction<65536)return 0xf001;
    while(!(fraction&0x80000000UL)){fraction<<=1;e++;}
    code=e*4096+4096-((fraction>>19)&4095);
    return code>0xffff?0xffff:code;
}
static void checkDepth(void)
{
    unsigned e,m;
    for(e=0;e<16;e++)for(m=0;m<16384;m++){
        DWORD q=(0x80000000UL+(m<<17))>>e;
        float f=(float)(q*(1.0/4294967296.0));
        assert(wCode(f)==fixedW(q));
    }
    puts("PASS: 262144 W values across all 16 exponent bands agree with fixed-point depth");
}
CIF_Device *CIF_Open(void *w,unsigned x,unsigned y,CIF_Log l)
{assert(w && x==640 && y==480);return (CIF_Device*)1;}
void CIF_Close(CIF_Device *d){assert(d==(CIF_Device*)1);}
const CIF_Stats *CIF_GetStats(const CIF_Device *d){return NULL;}
const CIF_IndexedStats *CIF_GetIndexedStats(const CIF_Device *d){return NULL;}
void CIF_SetDither(CIF_Device *d,int enable){assert(d && enable<=0);}
int CIF_SetFogColor(CIF_Device *d,unsigned rgb){return d!=NULL;}
int CIF_SetGammaCurve(CIF_Device *d,const unsigned char *curve)
{assert(d && (!curve || (curve[0]==0 && curve[128]>128 && curve[255]==255)));return 1;}
int CIF_Transfer565(CIF_Device *d,int back,int write,unsigned x,unsigned y,unsigned w,unsigned h,void *p,int pitch)
{assert(d && w==640 && h==480 && pitch==2048 && p);return 1;}
int CIF_SubmitBatches(CIF_Device *d,unsigned rgb,const CIF_Page *pages,
 const CIF_Batch *b,unsigned n,unsigned short *p,int *f,unsigned actions)
{
    unsigned i,j;
    assert(!g.dropped && d==(CIF_Device*)1);
    for(i=0;i<n;i++){
        assert(b[i].count && !(b[i].count%3));
        if(b[i].texture){maps++;assert(b[i].texture->id && b[i].texture->texels);}
        for(j=0;j<b[i].count;j++){
            const CIF_Vertex *t=b[i].vertices+j;
            assert(t->x>=0 && t->x<=640 && t->y>=0 && t->y<=480);
            vertices++;
        }
    }
    if(actions&CIF_FLIP)swaps++;
    return 1;
}
static void replay(const char *file,int full)
{
    DWORD r[26],*a=r+6,id,last=0,i,records=0,peak=0,shutdown=0,other=0;
    Info desc;
    char magic[8];
    FILE *h=fopen(file,"rb");
    if(h)setvbuf(h,NULL,_IOFBF,65536);
    assert(h && fread(magic,1,8,h)==8 && !memcmp(magic,"NFS2TR01",8));
    for(;;){
        size_t received=fread(r,1,sizeof(r),h);
        if(!received)break;
        assert(received==sizeof(r));
        ++records;
        id=r[2];assert(id<ID_COUNT);
        if(r[5]){
            assert(r[5]==1);
            if(id!=ID_grGlideGetVersion){assert(last==a[0]);checks++;}
            continue;
        }
        switch(id){
        case ID_grGlideShutdown:other+=g.unsupported;shutdown++;break;
        case ID_grSstWinOpen:g.dev=(CIF_Device*)1;g.frame=1;g.clip[2]=640;g.clip[3]=480;last=1;continue;
        case ID_grGlideGetVersion:a[0]=(DWORD)version;break;
        case ID_guFogGenerateExp:case ID_grFogTable:a[0]=(DWORD)fog;break;
        case ID_grSstQueryHardware:a[0]=(DWORD)hw;break;
        case ID_grLfbLock:lfb[0]=20;a[5]=(DWORD)lfb;break;
        case ID_grTexDownloadMipMap:case ID_grTexSource:
            if(full && id==ID_grTexDownloadMipMap)pixels[0]=records;
            memcpy(&desc,r+14,16);desc.data=pixels;a[3]=(DWORD)&desc;break;
        case ID_grTexDownloadTable:
            if(full)pal[0]=a[2];
            a[2]=(DWORD)pal;break;
        case ID_grDrawTriangle:case ID_grDrawLine:case ID_grDrawPoint:
            for(i=0;i<3;i++){
                v[i][0]=786432.0f+g.clip[0]+(i==1?4:1);
                v[i][1]=786432.0f+g.clip[1]+(i==2?4:1);
                v[i][8]=1;v[i][7]=255;a[i]=(DWORD)v[i];
            }
            draws+=r[3];break;
        }
        for(i=0;i<r[3];i++)last=dispatch(id,a);
        if(g.mapBytes>peak)peak=g.mapBytes;
        if(!full && swaps==924)break;
    }
    assert(!ferror(h));
    fclose(h);
    other+=g.unsupported;
    printf("trace: %u swaps, %u draws, %u vertices, %u textured batches, %u result checks, %lu unimplemented state calls\n",
        swaps,draws,vertices,maps,checks,other);
    printf("%lu records, %lu peak synthetic map bytes, %lu shutdown calls\n",records,peak,shutdown);
    assert(maps && checks>1000 && lfb[2]==2048 && !other);
    if(full)assert(swaps==8841 && records==24759265 && shutdown==1 && !g.dev);
    else assert(swaps==924 && draws==601988);
    closeDevice();
}
int main(int argc,char **argv)
{
    WORD data[4]={0xf800,0x07e0,0x001f,0};
    Info m={7,7,3,10,data};
    CIF_Texture *one,*two;
    CIF_Vertex tri[3];
    float p[12]={786448,786452,0,255,0,0,0,255,0.5f,64,32,0};
#ifdef CIF_HOST_TEST
    /* The host executable exports the adapters with its stub backend. */
    HMODULE lib=GetModuleHandleA(NULL);
#else
    HMODULE lib=LoadLibraryA(".\\GLIDE2X.DLL");
#endif
    DWORD i;
    assert(lib);
    for(i=0;i<ID_COUNT;i++)assert(GetProcAddress(lib,names[i]));
#ifndef CIF_HOST_TEST
    FreeLibrary(lib);
#endif
    assert(bytes(7,7,3,5)==8 && bytes(0,0,3,11)==131072);
    assert(convert(11,0xffff,0xffffffff)==0xffff);
    assert(convert(12,0xff00,0xffffffff)==0xfc00);
    assert((convert(10,0x07e0,0xff00) & 0x8000)==0);
    g.palette[1]=0x0000ff;assert(convert(5,1,0xffffffff)==0x801f);
    g.frame=1;g.mode=2;g.clip[2]=640;g.clip[3]=480;
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    one=resolve(0,&m);assert(one && one->texels[0]==0xf800);
    data[0]=31;grTexDownloadMipMap(0,0,3,(DWORD)&m);
    two=resolve(0,&m);assert(two && one!=two && two->texels[0]==31 && one->texels[0]==0xf800);
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    assert(g.unchanged==1 && resolve(0,&m)==two);
    m.fmt=12;data[0]=0x5f0f;
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    assert(resolve(0,&m)->texels[0]==0x5f0f);
    m.fmt=5;data[0]=1;
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    pal[1]=0xff0000;setPalette(pal);one=resolve(0,&m);
    pal[1]=0x00ff00;setPalette(pal);two=resolve(0,&m);
    pal[1]=0xff0000;setPalette(pal);
    assert(resolve(0,&m)==one && one->texels[0]==0xfc00 && two->texels[0]==0x83e0);
    m.smallLod=m.large=3;m.data=pixels;
    pixels[0]=1;
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    assert(((CIF_IndexedTexture*)resolve(0,&m))->colors[1]==0xff0000);
    grChromakeyMode(1);grChromakeyValue(0xff0000);
    assert(((CIF_IndexedTexture*)resolve(0,&m))->indices[0]==0);
    /* Two palette entries key to the same RGB. Preserve the old zero. */
    pal[2]=pal[1];pal[0]=0x123456;
    setPalette(pal);
    pixels[0]=0x00020100;
    grTexDownloadMipMap(0,0,3,(DWORD)&m);
    {
        CIF_IndexedTexture *ci=(CIF_IndexedTexture*)resolve(0,&m);
        assert(ci && ci->indices[0]==1 && ci->indices[1]==0 && ci->indices[2]==0);
        assert(ci->colors[1]==0x123456 && ci->colors[0]==0xff0000);
        assert(!memcmp(g.mem,pixels,1024) && !memcmp(g.palette,pal,1024));
    }
    grChromakeyMode(0);
    grTexClampMode(0,1,0);assert(resolve(0,&m)!=one);
    g.textured=1;unpack(tri,p);g.textured=0;
    assert(wCode(1)==0 && wCode(.75f)==2048 && wCode(.25f)==8192);
    assert(wCode(.5f)==4096 && wCode(1.0f/512)==36864 && wCode(0)==0xf001);
    assert(wCode(1.0f/65536)==65535 && wCode(1.0f/131072)==0xf001);
    checkDepth();
    {
        DWORD out[5]={20};
        g.dev=(CIF_Device*)1;
        assert(grLfbLock(1,1,0,0,0,(DWORD)out));
        assert(out[1]==(DWORD)g.lfb[1] && out[2]==2048);
        assert(!grLfbLock(1,1,0,0,0,(DWORD)out));
        assert(!grLfbUnlock(1,0) && !grLfbUnlock(0,1));
        assert(grLfbUnlock(1,1) && !grLfbUnlock(1,1));
        assert(!grLfbLock(1,2,0,0,0,(DWORD)out));
        g.dev=NULL;
        puts("PASS: framebuffer stride, nested locks and mismatched unlocks");
    }
    {
        CIF_VQ *vq;
        WORD *tile=(WORD*)pixels;
        unsigned j;
        for(j=0;j<4096;j++)tile[j]=(WORD)(0x8000|((j%64)/2+(j/128)*32)%256);
        vq=exactVQ(tile,64);
        assert(vq && vq->indices[0][255]==255 && vq->indices[0][256]==0);
        assert(vq->codebook[0]==0 && vq->codebook[4]==1);
        HeapFree(GetProcessHeap(),0,vq);
        tile[4095]=0x9000;assert(!exactVQ(tile,64));
        tile[4095]=0;assert(!exactVQ(tile,64));
        memset(pixels,0,sizeof(pixels));
    }
    g.fog[0]=0;g.fog[1]=64;g.fog[63]=255;
    assert(fogAmount(512)==32 && fogAmount(65535)==255);
    assert(tri[0].x==16 && tri[0].y==20 && tri[0].s==.25f && tri[0].t==.125f && tri[0].z==32767.5f);
    {
        CIF_Vertex road,stripe;
        p[8]=.21660143f;unpack(&road,p);
        p[8]=.22192694f;unpack(&stripe,p);
        assert(stripe.z<road.z);
        p[8]=.5f;
    }
    tri[1]=tri[2]=tri[0];tri[1].x=-16;tri[2].y=48;polygon(tri,3);
    assert(g.n==6);
    for(i=0;i<g.n;i++)assert(g.vertices[i].x>=0);
    {
        unsigned n=g.n,b=g.b;
        for(i=0;i<3;i++){tri[i].w=1.f/2.f;tri[i].a=255;}
        g.fogColor=0xff8040;g.fog[4]=128;
        skyPass(tri,3,one,CIF_MAP_1555);
        skyPass(tri,3,one,CIF_MAP_1555);
        assert(g.b==b+2 && g.batches[b].count==6 && g.batches[b+1].count==6);
        assert(g.n==n+6 && g.skyCount==6 && g.vertices[n].a>126 && g.vertices[n].a<128);
        assert(g.sky[0].r>127 && g.sky[0].r<129 && g.sky[0].g>63 && g.sky[0].g<65);
    }
    closeDevice();
    puts("PASS: native exports, texture formats, address reuse, perspective, depth, clipping");
    memset(pal,0,sizeof(pal));
    if(argc>1)replay(argv[1],argc>2 && !strcmp(argv[2],"--full"));
    return 0;
}
