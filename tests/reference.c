/* Private Win98 test proxy. Capture bounded, complete frame command lists.
 * Keep game data on the test machine. No game or driver files belong here. */
#include <windows.h>
#include <string.h>
#include "ids.h"
#include "packet.h"

static FARPROC targets[ID_COUNT];
static CRITICAL_SECTION cs;
static int ready,seen,mirror,captured,done,armed,over,drawn,menu;
static PacketState state;
static PacketFrame f;
static WORD rgb[640*480];
static DWORD firstMirror,swaps;
static const char *raws[]={"GRID.RAW","MIRROR.RAW","ACTIVE.RAW","PLAY.RAW","MENU.RAW"};
static const char *streams[]={"GRID.PKT","MIRROR.PKT","ACTIVE.PKT","PLAY.PKT","MENU.PKT"};

static void logLine(const char *s)
{
    DWORD n;
    HANDLE h=CreateFileA("C:\\NFS2SE\\CIFLOG.TXT",GENERIC_WRITE,FILE_SHARE_READ,
                          NULL,OPEN_ALWAYS,0,NULL);
    if(h==INVALID_HANDLE_VALUE)return;
    SetFilePointer(h,0,NULL,FILE_END);
    WriteFile(h,s,lstrlenA(s),&n,NULL);WriteFile(h,"\r\n",2,&n,NULL);CloseHandle(h);
}
static int put(const char *name,const void *src,DWORD size)
{
    DWORD count;
    HANDLE h=CreateFileA(name,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    int ok;
    if(h==INVALID_HANDLE_VALUE)return 0;
    ok=WriteFile(h,src,size,&count,NULL) && count==size;
    CloseHandle(h);return ok;
}
static void snap(int shot)
{
    typedef DWORD (WINAPI *Read)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,void*);
    char s[256],path[MAX_PATH];
    int ok;
    ((void (WINAPI *)(void))targets[ID_grSstIdle])();
    ok=((Read)targets[ID_grLfbReadRegion])(1,0,0,640,480,1280,rgb)!=0;
    wsprintfA(s,"Glide 2.4 rgb565=1 read=%d commands=%u palettes=%u overflow=%d shot=%s",
              ok,f.count,f.palCount,over,raws[shot]);
    logLine(s);
    wsprintfA(path,"C:\\NFS2SE\\%s",raws[shot]);
    if(ok && put(path,rgb,sizeof(rgb)))
        logLine("Readback complete");
    wsprintfA(path,"C:\\NFS2SE\\%s",streams[shot]);
    if(!over && put(path,
                    &f,(DWORD)((BYTE*)(f.cmd+f.count)-(BYTE*)&f)))logLine("Saved stream");
    if(shot==4)return;
    captured++;
    if(shot==1){
        HANDLE h=OpenEventA(EVENT_MODIFY_STATE,FALSE,"NFS_CIF_ACTIVE");
        firstMirror=GetTickCount();
        if(h){SetEvent(h);CloseHandle(h);}
    }
    if(shot==3){
        HANDLE h=OpenEventA(EVENT_MODIFY_STATE,FALSE,"NFS_CIF_STOP");
        done=1;
        if(h){SetEvent(h);CloseHandle(h);}
    }
}
#ifdef RECORD_NAV
/* A guest-local event pairs each navigation checkpoint with the next
 * completed Glide frame. The host never has to activate the VM. */
static void menuStep(void)
{
    static HANDLE ask,ack;
    static int n;
    char file[64];
    typedef DWORD (WINAPI *Read)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,void*);
    if(!ask)ask=OpenEventA(SYNCHRONIZE,FALSE,"NFS_CIF_REQUEST");
    if(!ack)ack=OpenEventA(EVENT_MODIFY_STATE,FALSE,"NFS_CIF_READY");
    if(!ask || !ack || WaitForSingleObject(ask,0)!=WAIT_OBJECT_0)return;
    if(!n){snap(4);menu=1;}
    else {
        ((void (WINAPI *)(void))targets[ID_grSstIdle])();
        wsprintfA(file,"C:\\NFS2SE\\NAV%02d.RAW",n);
        if(((Read)targets[ID_grLfbReadRegion])(1,0,0,640,480,1280,rgb) && put(file,rgb,sizeof(rgb)))logLine(file);
    }
    n++;SetEvent(ack);
}
#endif
static void observe(DWORD id,DWORD *a,DWORD n)
{
    PacketCall c;
    if(done)return;
    if(id==ID_grTexDownloadMipMap){
        const DWORD *t=(DWORD*)a[3];
        DWORD sz;
        if(t[0]!=t[1] || t[0]>8 || t[2]!=3){over=1;return;}
        sz=(65536UL>>(2*t[0]))*(t[3]==5?1:2);
        if(a[1]>sizeof(f.tmu)-sz){over=1;return;}
        memcpy(f.tmu+a[1],(void*)t[4],sz);
        if(drawn)over=1;
        return;
    }
    if(id==ID_grClipWindow){
        seen=1;
        if(a[0]==486 && a[1]==40 && a[2]==636)mirror=1;
    }
    if(id==ID_grFogMode && a[0]==2)armed=1;
    if(id==ID_grBufferSwap){
        ++swaps;
#ifdef RECORD_NAV
        if(!armed)menuStep();
#else
        if(!menu && swaps>=210 && !armed && !over && f.count>900){snap(4);menu=1;}
#endif
        if(seen && (!captured || (mirror &&
           (captured==1 || (captured==2 && GetTickCount()-firstMirror>=5250) ||
            (captured==3 && GetTickCount()-firstMirror>=10500)))))snap(captured);
        f.count=f.palCount=0;
        seen=mirror=over=drawn=0;
        memcpy(&f.initial,&state,sizeof(state));return;
    }
    if(id>=ID_grGlideGetVersion && id<=ID_grLfbWriteRegion)return;
    if(id>=ID_grSstIdle && id<=ID_grTexCalcMemRequired)return;
    if(id==ID_grTexMaxAddress || id==ID_grTexMinAddress || id==ID_guFogGenerateExp)return;
    ZeroMemory(&c,sizeof(c));c.id=id;
    memcpy(c.a,a,n*4);
    switch(id){
    case ID_grDrawPoint:case ID_grDrawLine:case ID_grDrawTriangle:{
        DWORD j;
        if(!armed && menu)return;
        drawn=1;
        for(j=0;j<n;j++){memcpy(c.data+12*j,(void*)a[j],48);c.a[j]=0;}
        break;
    }
    case ID_grTexDownloadTable:
        if(f.palCount>=PACKET_PALS){over=1;return;}
        memcpy(state.pal,(void*)a[2],1024);state.hasPal=1;
        memcpy(f.pals[f.palCount],state.pal,1024);c.a[2]=f.palCount++;
        break;
    case ID_grBufferClear:break;
    default:
        if(id==ID_grFogTable){memcpy(c.data,(void*)a[0],64);c.a[0]=0;}
        if(id==ID_grTexSource){memcpy(c.data,(void*)a[3],16);c.a[3]=0;}
        state.calls[id]=c;state.present[id]=1;
        break;
    }
    if(!armed && menu)return;
    if(f.count>=PACKET_MAX){over=1;return;}
    f.cmd[f.count++]=c;
}
static FARPROC before(DWORD id,DWORD *a,DWORD n)
{
    EnterCriticalSection(&cs);
    if(!ready){
        DWORD i;
        HMODULE real=LoadLibraryA("C:\\NFS2SE\\GLDREAL.DLL");
        if(!real){LeaveCriticalSection(&cs);return NULL;}
        for(i=0;i<ID_COUNT;i++)if(!(targets[i]=GetProcAddress(real,names[i]))){
            LeaveCriticalSection(&cs);return NULL;
        }
        ready=1;f.magic=PACKET_MAGIC;
    }
    observe(id,a,n);
    LeaveCriticalSection(&cs);
    return targets[id];
}
static void after(DWORD id,DWORD *a,DWORD value){(void)id;(void)a;(void)value;}
#include "adapters.inc"
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID reserved)
{
    if(reason==DLL_PROCESS_ATTACH)InitializeCriticalSection(&cs);
    if(reason==DLL_PROCESS_DETACH)DeleteCriticalSection(&cs);
    return TRUE;
}
