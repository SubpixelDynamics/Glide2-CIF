/* Instrumented DLL only. Keep timing samples in RAM until the bounded run
 * ends. No host window messages or DDraw screenshots in the timing loop. */
#ifndef DRIVE_MS
#define DRIVE_MS 10500
#endif
typedef struct {
    DWORD ms,period,submit,frame,verts,batches,drops,errors,restores;
    DWORD visible,used,maps,uploads,evict,reduced,hits,misses,palette,bytes,other,capture;
} Row;
#define ROWS 4096
static Row rows[ROWS];
static WORD shots[5][640*480];
static unsigned shotMask,rowCount;
static DWORD gridTime,driveTime,lastSwap;
static int shot565;
static LARGE_INTEGER scale,prior;
#include "wall.inc"
#ifdef CIF_PROOF
#include "badge.inc"
#endif
static const char *fileNames[5]={"MENU.RAW","GRID.RAW","MIRROR.RAW","ACTIVE.RAW","PLAY.RAW"};
static void signalTest(const char *eventName)
{
    HANDLE h=OpenEventA(EVENT_MODIFY_STATE,FALSE,eventName);
    if(h){SetEvent(h);CloseHandle(h);}
}
static void saveRun(const CIF_Stats *s)
{
    unsigned i;
    char msg[480];
    DWORD n;
    HANDLE h;
    wsprintfA(msg,"ATI3DCIF %s asic=%x caps=%x/%x ram=%u arena=%u rgb565=%d rows=%lu grid=%lu mirror=%lu",
              s->version,s->asic,s->caps1,s->caps2,s->ram,s->arenaBytes,shot565,rowCount,gridTime,driveTime);
    gridLog(msg);
    {
        const CIF_IndexedStats *ci=CIF_GetIndexedStats(g.dev);
        wsprintfA(msg,"CI8 uploads=%u resident=%u bytes=%u fallbacks=%u palettes=%u",ci->uploads,ci->resident,ci->bytes,ci->fallbacks,ci->palettes);
        gridLog(msg);
    }
    h=CreateFileA("STATS.CSV",GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    if(h!=INVALID_HANDLE_VALUE){
        const char *header="guest_ms,period_us,submit_us,frame,verts,batches,drops,errors,restores,visible,used,maps,uploads,evict,reduced,hits,misses,palette_hits,system_bytes,other,capture\r\n";
        WriteFile(h,header,lstrlenA(header),&n,NULL);
        for(i=0;i<rowCount;i++){
            const Row *r=rows+i;
            wsprintfA(msg,"%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\r\n",
                r->ms,r->period,r->submit,r->frame,r->verts,r->batches,r->drops,r->errors,r->restores,
                r->visible,r->used,r->maps,r->uploads,r->evict,r->reduced,r->hits,r->misses,r->palette,
                r->bytes,r->other,r->capture);
            WriteFile(h,msg,lstrlenA(msg),&n,NULL);
        }
        CloseHandle(h);
    }
    for(i=0;i<5;i++)if(shotMask&(1UL<<i)){
        h=CreateFileA(fileNames[i],GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
        if(h!=INVALID_HANDLE_VALUE){
            if(WriteFile(h,shots[i],sizeof(shots[i]),&n,NULL) && n==sizeof(shots[i]))
                gridLog(fileNames[i]);
            CloseHandle(h);
        }
    }
    gridLog("Readback complete");
    signalTest("NFS_CIF_STOP");
}
static DWORD delta(LARGE_INTEGER a,LARGE_INTEGER b,DWORD ms)
{
    if(!scale.QuadPart || !b.QuadPart)return ms*1000;
    return (DWORD)(((a.QuadPart-b.QuadPart)*1000000)/scale.QuadPart);
}
static void profile(void)
{
    DWORD t=GetTickCount(),now,elapsed;
    LARGE_INTEGER before,after;
    int ok,shot=-1;
    const CIF_Stats *s;
    Row *r;
    if(!g.dev)return;
    if(!gridDone){
        if(gridSeen && !gridTime){gridTime=t;QueryPerformanceFrequency(&scale);shot=1;}
        else if(!gridTime && g.frame>=210 && g.b>120 && !(shotMask&1))shot=0;
        if(gridSeen==2 && !driveTime){
            driveTime=t;shot=2;signalTest("NFS_CIF_ACTIVE");
        }else if(driveTime && t-driveTime>=DRIVE_MS)shot=4;
        else if(driveTime && t-driveTime>=DRIVE_MS/2 && !(shotMask&8))shot=3;
    }
#ifdef CIF_PROOF
    if(shot>=0)badge();
#endif
    QueryPerformanceCounter(&before);
    ok=submitPass(CIF_FLIP,shot>=0?shots[shot]:NULL,&shot565);
    QueryPerformanceCounter(&after);
    if(gridDone)return;
    if(!ok){gridLog("Submission failed");gridDone=1;signalTest("NFS_CIF_STOP");return;}
    now=GetTickCount();
    if(shot>=0){
        shotMask|=1UL<<shot;
        wallMarker(shot+1,now);
    }
    if(!gridTime)return;
    elapsed=now-gridTime;
    r=rows+rowCount++;
    s=CIF_GetStats(g.dev);
    r->ms=elapsed;r->period=lastSwap?delta(after,prior,now-lastSwap):0;
    r->submit=delta(after,before,now-t);r->frame=g.frame;r->verts=g.n;r->batches=g.b;
    r->drops=g.dropped;r->errors=s->errors;r->restores=s->restores;
    r->visible=s->visibleBytes;r->used=s->usedBytes;r->maps=s->mapsUsed;r->uploads=s->mapUploads;
    r->evict=s->evictions;r->reduced=s->reduced;r->hits=g.hits;r->misses=g.misses;
    r->palette=g.paletteHits;r->bytes=g.mapBytes;r->other=g.unsupported;r->capture=shot+1;
    lastSwap=now;prior=after;
    if(shot==4 || rowCount==ROWS || elapsed>DRIVE_MS+14000){
        gridDone=1;saveRun(s);
    }
}
