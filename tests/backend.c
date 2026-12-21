#include <assert.h>
#include <stdio.h>
#include "mock.h"
#include "../src/native.c"

int main(void)
{
    HWND w=CreateWindowA("STATIC","CIF test",WS_POPUP,0,0,640,480,NULL,NULL,NULL,NULL);
    HMODULE driver=LoadLibraryA("mockdrivers.dll");
    MockCounters *m;
    WORD pixels[256];
    Info tex={4,4,3,11,pixels};
    float pos[3][12]={{786448,786448},{786528,786448},{786448,786528}};
    int i;
    assert(w && driver && MOCK_WIDTH==640 && MOCK_HEIGHT==480);
    m=(MockCounters*)GetProcAddress(driver,"counters");
    assert(m);m->fixture=MOCK_ARCHIVE;
    grGlideInit();
    assert(grSstWinOpen((DWORD)w,7,0,0,0,2,1));
    {
        CIF_Vertex v[3]={{0}};
        CIF_Batch bad={v,3,-1,CIF_OPAQUE,NULL,CIF_MASKED|CIF_MAP_CI8};
        assert(!CIF_SubmitBatches(g.dev,0,NULL,&bad,1,NULL,NULL,0));
        assert(!m->draws && !m->flips);
    }
    memset(pixels,255,sizeof(pixels));
    grBufferClear(0,0,65535);
    grDepthBufferMode(2);grDepthBufferFunction(3);grDepthMask(1);
    grColorCombine(3,1,0,1,0);grTexFilterMode(0,1,1);
    grTexDownloadMipMap(0,0,3,(DWORD)&tex);
    grTexSource(0,0,3,(DWORD)&tex);
    for(i=0;i<3;i++){
        pos[i][3]=pos[i][4]=pos[i][5]=pos[i][7]=255;pos[i][8]=0.5f;
    }
    pos[1][9]=128;pos[2][10]=128;
    grDrawTriangle((DWORD)pos[0],(DWORD)pos[1],(DWORD)pos[2]);
    grBufferSwap(1);
    assert(m->draws==1 && m->uploads==1 && m->flips==1 && m->depthBinds==1);
    {
        DWORD pal[256]={0,0x112233,0x445566};
        BYTE idx[1024];
        Info ci={3,3,3,5,idx};
        const CIF_IndexedStats *stats=CIF_GetIndexedStats(g.dev);
        memset(idx,1,sizeof(idx));
        grTexClampMode(0,1,0);
        grTexDownloadTable(0,2,(DWORD)pal);
        grBufferClear(0,0,65535);
        for(i=1;i<=2;i++){
            grTexDownloadMipMap(0,i*1024,3,(DWORD)&ci);
            grTexSource(0,i*1024,3,(DWORD)&ci);
            grDrawTriangle((DWORD)pos[0],(DWORD)pos[1],(DWORD)pos[2]);
        }
        grBufferSwap(1);
        assert(stats->uploads==2 && stats->bytes==2048 && stats->palettes==1);
        assert(m->livePalettes==1 && m->flips==2);
        m->rejectVQ=1;pal[2]=0x121212;
        grTexDownloadTable(0,2,(DWORD)pal);
        grBufferClear(0,0,65535);
        grTexSource(0,1024,3,(DWORD)&ci);
        grDrawTriangle((DWORD)pos[0],(DWORD)pos[1],(DWORD)pos[2]);
        grBufferSwap(1);
        assert(stats->fallbacks==1 && !stats->resident && !stats->bytes && !stats->palettes);
        assert(m->flips==3 && m->rejectedVQ==1 && !m->livePalettes);
        puts("PASS: shared CI8 palette, clamp flags and driver rejection fallback to 1555");
    }
    {
        CIF_Vertex v[3]={{0}};
        CIF_Batch batch={v,3,-1,CIF_OPAQUE,NULL,CIF_DEPTH|CIF_WRITE_DEPTH};
        const CIF_Stats *s=CIF_GetStats(g.dev);
        v[0].w=v[1].w=v[2].w=1;
        v[1].x=v[2].y=32;
        assert(s->zClears==3);
        CIF_SetBlitPresent(g.dev,1);
        assert(CIF_SubmitBatches(g.dev,0,NULL,&batch,1,NULL,NULL,0));
        assert(s->zClears==3 && m->depthBinds==4 && m->flips==3 && !m->blitAttempts);
        assert(CIF_PresentBatches(g.dev,0,NULL,&batch,1,NULL,NULL));
        assert(s->zClears==4 && m->blitAttempts==1 && m->flips==3);
        m->blitFault=BLIT_UNSUPPORTED;
        assert(CIF_PresentBatches(g.dev,0,NULL,&batch,1,NULL,NULL));
        assert(s->zClears==5 && m->blitAttempts==2 && m->flips==4);
        puts("PASS: preserved inter-pass depth, padded frame clear, Blt and Flip fallback");
    }
    grGlideShutdown();
    assert(!m->objects);
    FreeLibrary(driver);DestroyWindow(w);
    puts("PASS: CIFCore 640x480, one texture registration, depth bind, primitive submission and flip via mock drivers");
    return 0;
}
