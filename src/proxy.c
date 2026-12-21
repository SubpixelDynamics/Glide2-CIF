/* NFS II SE, Win32 x86. All Glide 2.4 arguments occupy one stack slot. */
#include <windows.h>
#include <string.h>
#include "ids.h"

typedef struct {
    DWORD tick, thread, id, count, argc, phase;
    DWORD args[8], sample[12];
} Record;
static Record buffer[256];
static DWORD used;
static DWORD bytesWritten;
#ifndef TRACE_LIMIT
#define TRACE_LIMIT (32UL*1024*1024)
#endif
static CRITICAL_SECTION lock;
static HMODULE self, runtime;
static FARPROC targets[ID_COUNT];
static HANDLE trace = INVALID_HANDLE_VALUE;
static int attempted, ready;

static void flush(void)
{
    DWORD n = used * sizeof(Record), done;
    if (n && trace != INVALID_HANDLE_VALUE) {
        int full = bytesWritten + n + sizeof(Record) > TRACE_LIMIT;
        if (full) {
            ZeroMemory(buffer,sizeof(Record));
            buffer[0].phase=3;
            n=sizeof(Record);
        }
        if (!WriteFile(trace,buffer,n,&done,NULL) || done != n || full) {
            CloseHandle(trace);
            trace = INVALID_HANDLE_VALUE;
            OutputDebugStringA(full ? "Glide2-CIF trace limit" : "Glide2-CIF trace write failed");
        } else bytesWritten+=n;
    }
    used = 0;
}

static void loadRuntime(void)
{
    char path[MAX_PATH], *leaf;
    DWORD len, i, written;
    attempted = 1;
    len = GetModuleFileNameA(self,path,sizeof(path));
    if (!len || len >= sizeof(path)) return;
    leaf = strrchr(path,'\\');
    if (!leaf || ++leaf - path > MAX_PATH - 13) return;
    for (i=0; i<1000; ++i) {
        lstrcpyA(leaf,"NFS000.TRC");
        leaf[3] += (char)(i/100);
        leaf[4] += (char)((i/10)%10);
        leaf[5] += (char)(i%10);
        trace = CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,
                            CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if (trace != INVALID_HANDLE_VALUE ||
            (GetLastError()!=ERROR_FILE_EXISTS && GetLastError()!=ERROR_ALREADY_EXISTS)) break;
    }
    if (trace != INVALID_HANDLE_VALUE &&
        (!WriteFile(trace,"NFS2TR01",8,&written,NULL) || written!=8)) {
        CloseHandle(trace);
        trace = INVALID_HANDLE_VALUE;
    }
    bytesWritten=8;
    if (trace == INVALID_HANDLE_VALUE) OutputDebugStringA("Glide2-CIF cannot open trace");
    lstrcpyA(leaf,"GLDREAL.DLL");
    runtime = LoadLibraryA(path);
    if (runtime && runtime != self) {
        for (i=0; i<ID_COUNT; ++i) {
            targets[i] = GetProcAddress(runtime,names[i]);
            if (!targets[i]) break;
        }
        if (i==ID_COUNT) { ready=1; return; }
    } else i=ID_COUNT;
    buffer[0].phase=2;
    buffer[0].id=i;
    buffer[0].args[0]=GetLastError();
    used=1;
    flush();
    OutputDebugStringA("Glide2-CIF requires a complete adjacent GLDREAL.DLL");
}

static Record *record(DWORD id, DWORD phase)
{
    Record *r;
    if (used==256) flush();
    r=&buffer[used++];
    ZeroMemory(r,sizeof(*r));
    r->tick=GetTickCount();
    r->thread=GetCurrentThreadId();
    r->id=id;
    r->count=1;
    r->phase=phase;
    return r;
}

/* Capture a prefix only. Never retain a caller's pointers for later access. */
static void sample(Record *r, DWORD address, DWORD bytes)
{
    if (address) {
        __try { CopyMemory(r->sample,(const void *)address,bytes); }
        __except(EXCEPTION_EXECUTE_HANDLER) { ZeroMemory(r->sample,sizeof(r->sample)); }
    }
}

static FARPROC before(DWORD id, DWORD *args, DWORD argc)
{
    Record *r;
    int draw = id==ID_grDrawTriangle || id==ID_grDrawPoint || id==ID_grDrawLine;
    EnterCriticalSection(&lock);
    if (!attempted) loadRuntime();
    if (!ready) {
        LeaveCriticalSection(&lock);
        SetLastError(ERROR_DLL_INIT_FAILED);
        return NULL;
    }
    if (ready && trace!=INVALID_HANDLE_VALUE) {
        r=used ? &buffer[used-1] : NULL;
        if (draw && r && !r->phase && r->id==id && r->thread==GetCurrentThreadId()) {
            ++r->count;
        } else {
            r=record(id,0);
            r->argc=argc;
            CopyMemory(r->args,args,argc*4);
            if (draw) sample(r,args[0],48);
            if (id==ID_grTexDownloadMipMap || id==ID_grTexSource) sample(r,args[3],20);
            if (id==ID_grFogTable) sample(r,args[0],48);
        }
        if (id==ID_grBufferSwap || id==ID_grGlideInit || id==ID_grGlideShutdown ||
            id==ID_grSstWinOpen || id==ID_grSstWinClose) flush();
    }
    LeaveCriticalSection(&lock);
    return targets[id];
}

static void after(DWORD id, DWORD *args, DWORD value)
{
    Record *r;
    EnterCriticalSection(&lock);
    if (trace!=INVALID_HANDLE_VALUE) {
        r=record(id,1);
        r->args[0]=value;
        r->argc=1;
        if (id==ID_grGlideGetVersion) sample(r,args[0],48);
        if (value && id==ID_grSstQueryHardware) sample(r,args[0],48);
        if (value && id==ID_grLfbLock) sample(r,args[5],20);
        if (id==ID_grSstWinOpen || id==ID_grSstQueryHardware || id==ID_grGlideGetVersion) flush();
    }
    LeaveCriticalSection(&lock);
}

#include "adapters.inc"

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason==DLL_PROCESS_ATTACH) {
        self=instance;
        InitializeCriticalSection(&lock);
    } else if (reason==DLL_PROCESS_DETACH) {
        flush();
        if (trace!=INVALID_HANDLE_VALUE) CloseHandle(trace);
        DeleteCriticalSection(&lock);
        /* The driver remains loaded for the process lifetime. No loader calls here. */
    }
    return TRUE;
}
