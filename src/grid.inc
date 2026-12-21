/* Private, one-shot retail capture build only. */
static int gridSeen, gridDone;

static void gridLog(const char *msg)
{
    DWORD n;
    HANDLE h=CreateFileA("C:\\NFS2SE\\CIFLOG.TXT",GENERIC_WRITE,FILE_SHARE_READ,
                          NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return;
    SetFilePointer(h,0,NULL,FILE_END);
    WriteFile(h,msg,lstrlenA(msg),&n,NULL);
    WriteFile(h,"\r\n",2,&n,NULL);
    CloseHandle(h);
}

#ifdef CIF_BENCH_CAPTURE
#include "../tests/bench.inc"
#else
static WORD readback[640*480];
static void gridPresent(void)
{
    HANDLE h;
    int rgb565=0,ok;
    DWORD size;
    const CIF_Stats *s;
    char msg[384];
    if(gridDone || !g.dev)return;
    ok=submitPass(CIF_FLIP,gridSeen?readback:NULL,&rgb565);
    s=CIF_GetStats(g.dev);
    if(g.frame<=2 || !(g.frame%100) || gridSeen || !ok){
        wsprintfA(msg,"swap=%lu grid=%d ok=%d vertices=%lu batches=%lu dropped=%lu maps=%u reduced=%u errors=%u",
                  g.frame,gridSeen,ok,g.n,g.b,g.dropped,s->mapsUsed,s->reduced,s->errors);
        gridLog(msg);
    }
    if(!gridSeen)return;
    gridDone=1;
    wsprintfA(msg,"ATI3DCIF %s asic=%x ram=%u pitch=%u rgb565=%d presented=%u",
              s->version,s->asic,s->ram,s->pitch,rgb565,s->frames);
    gridLog(msg);
    if(ok){
        h=CreateFileA("C:\\NFS2SE\\GRID.RAW",GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
        if(h!=INVALID_HANDLE_VALUE){
            if(WriteFile(h,readback,sizeof(readback),&size,NULL) && size==sizeof(readback))
                gridLog("Readback complete");
            CloseHandle(h);
        }
    }
    h=OpenEventA(EVENT_MODIFY_STATE,FALSE,"NFS_CIF_STOP");
    if(h){SetEvent(h);CloseHandle(h);}
}
#endif
