/* Win98 only. Replay *trusted local* packets through the production backend.
 * No substitute textures, host rasterization, game process or host input. */
#include "../src/native.c"
#include "packet.h"
#ifndef REPEAT_FRAMES
#define REPEAT_FRAMES 16
#endif
static PacketFrame packet;
static WORD image[640*480];
static DWORD regressed;
#ifdef REPLAY_WALL
#include "wall.inc"
static DWORD marker;
#endif
static int checkRegions(void)
{
    unsigned j;
    DWORD lfb[5]={20,0,0,0,0};
    WORD a[6]={0xf800,0x07e0,0xaaaa,0x001f,0xffff,0xbbbb};
    WORD out[6];
    for(j=0;j<2;j++){
        WORD *row;
        memset(out,0,sizeof(out));
        if(!grLfbWriteRegion(j,17,201,0,2,2,6,(DWORD)a) ||
           !grLfbReadRegion(j,17,201,2,2,6,(DWORD)out) ||
           memcmp(out,a,4) || memcmp(out+3,a+3,4) || out[2] || out[5])return 0;
        if(grLfbReadRegion(j,639,470,2,2,6,(DWORD)out))return 0;
        if(!grLfbLock(1,j,0,1,0,(DWORD)lfb) || lfb[2]!=2048 || lfb[4]!=1)return 0;
        row=(WORD*)lfb[1]+(479-201)*1024+17;
        if(row[0]!=a[0] || row[1]!=a[1] || row[-1024]!=a[3])return 0;
        row[1]=0x001f;
        if(!grLfbUnlock(1,j) || grLfbUnlock(1,j) ||
           !grLfbReadRegion(j,17,201,2,2,6,(DWORD)out) ||
           out[1]!=0x001f || out[0]!=0xf800 || out[4]!=0xffff)return 0;
    }
    return 1;
}
static void note(const char *s)
{
    DWORD n;
    HANDLE h=CreateFileA("CIFLOG.TXT",GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,0,NULL);
    if(h==INVALID_HANDLE_VALUE)return;
    SetFilePointer(h,0,NULL,FILE_END);
    WriteFile(h,s,lstrlenA(s),&n,NULL);WriteFile(h,"\r\n",2,&n,NULL);CloseHandle(h);
}

#ifdef VERIFY_FLIP
#include "flip.inc"
#endif
#define PLAY_CALL dispatch
#include "packet_io.inc"
static int run(const char *file,const char *output)
{
    DWORD i,j,n,start=0,ms=0,cpu=0,uploads=0,cmd,submit,finish;
    char s[480];
    const CIF_Stats *stats;
    int fmt=0,ok;
    HANDLE h;
    if(!loadFrame(file))return 0;
    if(!g.epoch || memcmp(g.mem,packet.tmu,sizeof(g.mem))){
        memcpy(g.mem,packet.tmu,sizeof(g.mem));g.epoch++;
        for(i=0;i<MEM/8;i++)g.versions[i]=g.epoch;
    }
    stats=CIF_GetStats(g.dev);
    for(j=0;j<=REPEAT_FRAMES;j++){
        if(j==1){
#ifdef REPLAY_WALL
            wallMarker(++marker,GetTickCount());
#endif
            start=GetTickCount();uploads=stats->mapUploads;
        }
        cmd=GetTickCount();
        if(packet.initial.hasPal)setPalette(packet.initial.pal);
        for(i=0;i<ID_COUNT;i++)if(packet.initial.present[i] && !play(packet.initial.calls+i))return 0;
        for(i=0;i<packet.count;i++)if(!play(packet.cmd+i))return 0;
        submit=GetTickCount();
#ifdef VERIFY_FLIP
        ok=submitPass(CIF_FLIP,image,&fmt);
        if(ok && !checkFlip(fmt))ok=0;
#else
        ok=submitPass(CIF_FLIP,j?NULL:image,&fmt);
#endif
        finish=GetTickCount();
        if(!ok || g.dropped || g.unsupported || stats->errors)regressed++;
        if(!j){
            wsprintfA(s,"%s ok=%d rgb565=%d vertices=%lu batches=%lu maps=%u reduced=%u errors=%u drops=%lu unsupported=%lu caps=%x/%x",
                      file,ok,fmt,g.n,g.b,stats->mapsUsed,stats->reduced,stats->errors,g.dropped,g.unsupported,
                      stats->caps1,stats->caps2);note(s);
            h=CreateFileA(output,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
            if(h==INVALID_HANDLE_VALUE)return 0;
            if(!WriteFile(h,image,sizeof(image),&n,NULL) || n!=sizeof(image)){CloseHandle(h);return 0;}
            CloseHandle(h);note("Readback complete");
        }else{
            cpu+=submit-cmd;ms=finish-start;
        }
        g.selected=NULL;g.dropped=g.b=g.n=0;g.frame++;g.unsupported=0;
        if(!ok)return 0;
    }
#ifdef REPLAY_WALL
    wallMarker(++marker,GetTickCount());
#endif
    wsprintfA(s,"warm=%u ms=%lu translate=%lu uploads=%u used=%u visible=%u arena=%u evict=%u hits=%lu misses=%lu palettes=%lu system=%lu",
              REPEAT_FRAMES,ms,cpu,stats->mapUploads-uploads,stats->usedBytes,stats->visibleBytes,stats->arenaBytes,stats->evictions,
              g.hits,g.misses,g.paletteHits,g.mapBytes);note(s);
    {
        const CIF_IndexedStats *ci=CIF_GetIndexedStats(g.dev);
        wsprintfA(s,"CI8 uploads=%u resident=%u bytes=%u fallbacks=%u palettes=%u",ci->uploads,ci->resident,ci->bytes,ci->fallbacks,ci->palettes);
        note(s);
        wsprintfA(s,"VQ uploads=%u resident=%u bytes=%u fallbacks=%u",stats->vqUploads,stats->vqResident,stats->vqBytes,stats->vqFallbacks);
        note(s);
    }
    return 1;
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE prev,LPSTR args,int show)
{
    OSVERSIONINFOA os={sizeof(os)};
    HWND hwnd;
    DWORD n;
    int passed=0;
    HANDLE h;
    if(!GetVersionExA(&os) || os.dwPlatformId!=VER_PLATFORM_WIN32_WINDOWS ||
       os.dwMajorVersion!=4 || os.dwMinorVersion!=10 ||
       !SetCurrentDirectoryA("C:\\NFS2SE") || GetFileAttributesA("CIFRUN.TXT")!=0xffffffff ||
       GetFileAttributesA("GRID.PKT")==0xffffffff)return 1;
    Sleep(1200);
    h=CreateFileA("CIFRUN.TXT",GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    if(h==INVALID_HANDLE_VALUE)return 2;
    hwnd=CreateWindowA("STATIC","CIF Replay",WS_POPUP|WS_VISIBLE,0,0,640,480,NULL,NULL,instance,NULL);
    if(hwnd){
        SetForegroundWindow(hwnd);
        g.dev=CIF_Open(hwnd,640,480,note);
#ifdef REPLAY_GLIDE_SKY
        g.glideSkyFog=1;
#endif
        g.frame=1;g.target=1;g.clip[2]=640;g.clip[3]=480;
        if(g.dev && checkRegions())note("PASS RGB565 regions, pitch, flipped origin, lock/unlock both surfaces");
        else {note("FAIL framebuffer probe");regressed++;}
        if(g.dev &&
#ifdef REPLAY_MENU
           run("MENU.PKT","MENU.RAW") &&
#endif
           run("GRID.PKT","GRID.RAW") && run("MIRROR.PKT","MIRROR.RAW") &&
#ifdef REPLAY_MOVING
           run("ACTIVE.PKT","ACTIVE.RAW") && run("PLAY.PKT","PLAY.RAW") &&
#endif
           !regressed)
            passed=WriteFile(h,"PASS\r\n",6,&n,NULL) && n==6;
        else WriteFile(h,"FAIL\r\n",6,&n,NULL);
        closeDevice();DestroyWindow(hwnd);
    }
    CloseHandle(h);
#ifdef CIF_AUTOTEST
    Sleep(1000);ExitWindowsEx(EWX_SHUTDOWN|EWX_POWEROFF,0);
#endif
    return !passed;
}
