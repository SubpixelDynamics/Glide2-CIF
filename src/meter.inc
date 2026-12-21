/* Optional swap timing for the user's own hardware. One in-memory row per
 * presented frame, bounded allocation, no file I/O while driving. */
#define METER_LIMIT 32768UL
typedef struct {
    DWORD frame,phase,ms,period,submit,verts,batches;
    DWORD visible,used,ci8,uploads,evictions,reduced,drops,errors,restores,other,ok,vq,vqBytes,fallbacks;
} MeterRow;
static struct {
    MeterRow *rows;
    DWORD count,phase,start,prior,truncated;
    LARGE_INTEGER frequency,last;
    char path[MAX_PATH],driver[64];
    DWORD ram,asic;
} meter;

static void startMeter(const char *path)
{
    const CIF_Stats *s=CIF_GetStats(g.dev);
    if(!s || meter.rows)return;
    meter.rows=HeapAlloc(GetProcessHeap(),0,METER_LIMIT*sizeof(MeterRow));
    if(!meter.rows){logmsg("Insufficient RAM for optional timing");return;}
    lstrcpynA(meter.path,path,sizeof(meter.path));
    lstrcpynA(meter.driver,s->version,sizeof(meter.driver));
    meter.ram=s->ram;meter.asic=s->asic;
    if(!QueryPerformanceFrequency(&meter.frequency))meter.frequency.QuadPart=0;
    meter.start=GetTickCount();
}

static DWORD microseconds(LARGE_INTEGER finish,LARGE_INTEGER start,DWORD ms)
{
    if(!meter.frequency.QuadPart || finish.QuadPart<=start.QuadPart)return ms*1000;
    return (DWORD)((finish.QuadPart-start.QuadPart)*1000000/meter.frequency.QuadPart);
}

static int measuredSwap(void)
{
    DWORD begin=GetTickCount(),now;
    LARGE_INTEGER before={0},after={0};
    const CIF_Stats *s;
    const CIF_IndexedStats *ci;
    MeterRow *r;
    int ok;
    QueryPerformanceCounter(&before);
    ok=submitPass(CIF_FLIP,NULL,NULL);
    QueryPerformanceCounter(&after);
    now=GetTickCount();
    if(meter.count==METER_LIMIT){meter.truncated=1;return ok;}
    s=CIF_GetStats(g.dev);ci=CIF_GetIndexedStats(g.dev);
    r=meter.rows+meter.count;
    r->frame=g.frame;r->phase=meter.phase;r->ms=now-meter.start;
    r->period=meter.count?microseconds(after,meter.last,now-meter.prior):0;
    r->submit=microseconds(after,before,now-begin);
    r->verts=g.n;r->batches=g.b;
    r->visible=s->visibleBytes;r->used=s->usedBytes;r->ci8=ci->resident;
    r->uploads=s->mapUploads;r->evictions=s->evictions;r->reduced=s->reduced;
    r->drops=g.dropped;r->errors=s->errors;r->restores=s->restores;
    r->other=g.unsupported;r->ok=ok;
    r->vq=s->vqUsed;r->vqBytes=s->vqBytes;r->fallbacks=s->vqFallbacks;
    meter.last=after;meter.prior=now;meter.count++;meter.phase=0;
    return ok;
}

static int writeMeter(void)
{
    char buffer[8192];
    char *name=strrchr(meter.path,'\\');
    DWORD i,len,n;
    int ok=1;
    HANDLE file=INVALID_HANDLE_VALUE;
    if(!name || !meter.count)return !meter.count;
    for(i=0;i<1000;i++){
        wsprintfA(name+1,"NCF%03u.CSV",i);
        file=CreateFileA(meter.path,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
        if(file!=INVALID_HANDLE_VALUE)break;
        if(GetLastError()!=ERROR_FILE_EXISTS)return 0;
    }
    if(file==INVALID_HANDLE_VALUE)return 0;
    len=wsprintfA(buffer,"# ATI3DCIF=%s ASIC=%04X RAM=%lu GlideSkyFog=%u frames=%lu capped=%lu\r\n",
                  meter.driver,meter.asic,meter.ram,g.glideSkyFog,meter.count,meter.truncated);
    len+=wsprintfA(buffer+len,"frame,phase,elapsed_ms,period_us,submit_us,vertices,batches,visible,used,ci8,uploads,evictions,reduced,drops,errors,restores,other,ok,vq_used,vq_bytes,vq_fallbacks\r\n");
    for(i=0;i<meter.count;i++){
        const MeterRow *r=meter.rows+i;
        len+=wsprintfA(buffer+len,"%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\r\n",
                      r->frame,r->phase,r->ms,r->period,r->submit,r->verts,r->batches,
                      r->visible,r->used,r->ci8,r->uploads,r->evictions,r->reduced,r->drops,
                      r->errors,r->restores,r->other,r->ok,r->vq,r->vqBytes,r->fallbacks);
        if(len>sizeof(buffer)-256 || i+1==meter.count){
            if(!WriteFile(file,buffer,len,&n,NULL) || n!=len){ok=0;break;}
            len=0;
        }
    }
    CloseHandle(file);
    return ok;
}

static void stopMeter(void)
{
    if(!meter.rows)return;
    if(!writeMeter())logmsg("Could not save complete NCF timing data");
    HeapFree(GetProcessHeap(),0,meter.rows);
    ZeroMemory(&meter,sizeof(meter));
}
