/* Optional, immutable cache of single-level RGB565 codebooks. The file
   stays resident until CIF_Close releases all references to its indices. */
#define VQ_LIMIT 1024
typedef struct {
    DWORD first,second;
    CIF_VQ image;
} VQEntry;
static struct {
    BYTE *data;
    VQEntry *entries;
    DWORD count;
} pack;

static void freePack(void)
{
    if(pack.entries)HeapFree(GetProcessHeap(),0,pack.entries);
    if(pack.data)HeapFree(GetProcessHeap(),0,pack.data);
    ZeroMemory(&pack,sizeof(pack));
}

static int parsePack(DWORD size)
{
    DWORD i,left,len;
    BYTE *p=pack.data;
    if(size<12 || memcmp(p,"NFS2VQ01",8))return 0;
    memcpy(&pack.count,p+8,4);
    if(!pack.count || pack.count>VQ_LIMIT)return 0;
    pack.entries=HeapAlloc(GetProcessHeap(),0,pack.count*sizeof(VQEntry));
    if(!pack.entries)return 0;
    p+=12;left=size-12;
    for(i=0;i<pack.count;i++){
        VQEntry *e=&pack.entries[i];
        if(left<12)return 0;
        memcpy(&e->first,p,4);memcpy(&e->second,p+4,4);memcpy(&len,p+8,4);
        p+=12;left-=12;
        if(len>left || !CIF_ParseVQT(&e->image,p,len) ||
           e->image.width!=e->image.height || e->image.width<64 ||
           e->image.width>256 || e->image.levels!=1)return 0;
        p+=len;left-=len;
    }
    return !left;
}

static void loadPack(const char *file)
{
    HANDLE h=CreateFileA(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    DWORD size,high=0,got;
    int ok=0;
    if(h==INVALID_HANDLE_VALUE){logmsg("NFS2.VQP unavailable");return;}
    size=GetFileSize(h,&high);
    if(!high && size>=12 && size<=16UL*1024*1024){
        pack.data=HeapAlloc(GetProcessHeap(),0,size);
        ok=pack.data && ReadFile(h,pack.data,size,&got,NULL) && got==size && parsePack(size);
    }
    CloseHandle(h);
    if(!ok){freePack();logmsg("Invalid NFS2.VQP or insufficient memory");}
}

/* TMU addresses are reused. Fingerprint the Glide 1555 words only
   on cache misses, using the same unsigned arithmetic as the converter. */
static const CIF_VQ *lookupVQ(const WORD *pixels,DWORD side,int masked)
{
    DWORD i,a=2166136261UL,b=5381;
    if(!pack.count || side<64)return NULL;
    for(i=0;i<side*side;i++){
        a=(a^pixels[i])*16777619UL;
        b=b*33+pixels[i];
    }
    for(i=0;i<pack.count;i++){
        VQEntry *e=pack.entries+i;
        if(e->first==a && e->second==b && e->image.width==side && !!e->image.masked==!!masked)return &e->image;
    }
    return NULL;
}
