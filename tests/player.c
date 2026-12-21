/* Verify the unmodified shipping DLL through the same exported x86 ABI as
 * NFS2SEA. This program has no CIFCore or DirectDraw code linked into it.
 * Use trusted local captures in a separate test directory on Windows 98. */
#include <windows.h>
#include <string.h>
#include "ids.h"
#include "packet.h"
#ifndef REPEAT_FRAMES
#define REPEAT_FRAMES 12
#endif
static FARPROC targets[ID_COUNT];
static PacketFrame packet;
static WORD before[640*480],displayed[640*480];
static void note(const char *s)
{
    DWORD n;
    HANDLE h=CreateFileA("CIFLOG.TXT",GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,0,NULL);
    if(h==INVALID_HANDLE_VALUE)return;
    SetFilePointer(h,0,NULL,FILE_END);
    WriteFile(h,s,lstrlenA(s),&n,NULL);WriteFile(h,"\r\n",2,&n,NULL);CloseHandle(h);
}
static DWORD invoke(DWORD id,DWORD *a)
{
    switch(id){
#include "invoke.inc"
    default:return 0;
    }
}
#define PLAY_CALL invoke
#include "packet_io.inc"
static int show(const char *name)
{
    unsigned i,j;
    DWORD info[5]={0,0,3,11,0},download[4]={0,0,3,(DWORD)info};
    DWORD palette[3]={0,2,(DWORD)packet.initial.pal};
    DWORD readback[7]={1,0,0,640,480,1280,(DWORD)before},swap=1;
    DWORD start=0,bytes=0;
    HANDLE h;
    char file[128],s[192];
    wsprintfA(file,"%s.PKT",name);
    if(!loadFrame(file))return 0;
    /* Cover the whole 2 MiB TMU image via legal 256x256 transfers. Glide
       allows later grTexSource calls to select their original formats. */
    for(i=0;i<sizeof(packet.tmu);i+=131072){
        info[4]=(DWORD)(packet.tmu+i);download[1]=i;
        invoke(ID_grTexDownloadMipMap,download);
    }
    for(j=0;j<=REPEAT_FRAMES;j++){
        if(j==1)start=GetTickCount();
        if(packet.initial.hasPal)invoke(ID_grTexDownloadTable,palette);
        for(i=0;i<ID_COUNT;i++)
            if(packet.initial.present[i] && !play(packet.initial.calls+i))return 0;
        for(i=0;i<packet.count;i++)if(!play(packet.cmd+i))return 0;
        if(!j && !invoke(ID_grLfbReadRegion,readback))return 0;
        invoke(ID_grBufferSwap,&swap);
        if(!j){
            readback[0]=0;readback[6]=(DWORD)displayed;
            if(!invoke(ID_grLfbReadRegion,readback) ||
               memcmp(before,displayed,sizeof(before))){note("front and back differ");return 0;}
            for(i=0;i<640*480;i++)if(displayed[i])break;
            if(i==640*480){note("blank image");return 0;}
            wsprintfA(file,"%s.RAW",name);
            h=CreateFileA(file,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
            if(h==INVALID_HANDLE_VALUE)return 0;
            WriteFile(h,displayed,sizeof(displayed),&bytes,NULL);CloseHandle(h);
            if(bytes!=sizeof(displayed))return 0;
        }
    }
    wsprintfA(s,"%s front=back rgb565=1 calls=%lu warm=%u ms=%lu",name,packet.count,
              REPEAT_FRAMES,GetTickCount()-start);
    note(s);return 1;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE prev,LPSTR args,int showMode)
{
    OSVERSIONINFOA os={sizeof(os)};
    HWND window;
    HMODULE lib;
    DWORD n,i,open[7]={0,7,0,0,0,2,1};
    HANDLE result;
    int pass=0;
    if(!GetVersionExA(&os) || os.dwPlatformId!=VER_PLATFORM_WIN32_WINDOWS ||
       os.dwMajorVersion!=4 || os.dwMinorVersion!=10)return 1;
#ifdef CIF_AUTOTEST
    if(!SetCurrentDirectoryA("C:\\NFS2SE"))return 1;
    Sleep(1200);
#endif
    if(GetFileAttributesA("GRID.PKT")==0xffffffff ||
       GetFileAttributesA("GLIDE2X.DLL")==0xffffffff)return 1;
    result=CreateFileA("CIFRUN.TXT",GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    if(result==INVALID_HANDLE_VALUE)return 1;
    window=CreateWindowA("STATIC","Glide2-CIF DLL check",WS_VISIBLE|WS_POPUP,
                         0,0,640,480,NULL,NULL,instance,NULL);
    lib=LoadLibraryA(".\\GLIDE2X.DLL");
    if(!lib || !window)goto done;
    for(i=0;i<ID_COUNT;i++)if(!(targets[i]=GetProcAddress(lib,names[i])))goto done;
    SetForegroundWindow(window);
    invoke(ID_grGlideInit,NULL);
    if(invoke(ID_grSstWinOpen,open) && GetModuleHandleA("ATI3DCIF.DLL") &&
#ifdef REPLAY_MENU
       show("MENU") &&
#endif
       show("GRID") && show("MIRROR") && show("ACTIVE") && show("PLAY"))pass=1;
    invoke(ID_grGlideShutdown,NULL);
done:
    if(lib)FreeLibrary(lib);
    if(window)DestroyWindow(window);
    if(pass)pass=WriteFile(result,"PASS\r\n",6,&n,NULL) && n==6;
    else WriteFile(result,"FAIL\r\n",6,&n,NULL);
    CloseHandle(result);
#ifdef CIF_AUTOTEST
    Sleep(1000);ExitWindowsEx(EWX_SHUTDOWN|EWX_POWEROFF,0);
#endif
    return !pass;
}
