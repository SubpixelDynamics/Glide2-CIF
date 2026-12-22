// Offline Windows converter for the SE track archives on the game CD.
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <set>
#include <string>
#include <stdexcept>
#include <vector>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;
typedef __int64 i64;
#include "uvqencoder.inc"

static int channel(u16 x, int shift, int mask)
{
    return ((x >> shift) & mask) * 255 / mask;
}

static int encode(FILE *out, unsigned n, const u16 *pixels, bool masked)
{
    static u16 blocks[16384][4], cb[256][4];
    static u8 indices[16384];
    static FBlock distinct[16384];
    FBlockSet set;
    if (!set.Init(n*n/4)) return -1;
    u32 a=2166136261u, b=5381;
    unsigned i;
    for (i=0; i<n*n; ++i) {
        a=(a^pixels[i])*16777619u;
        b=b*33+pixels[i];
    }
    unsigned count=0;
    for (unsigned y=0; y<n; y+=2) for (unsigned x=0; x<n; x+=2) {
        u16 *block=blocks[count++];
        for (unsigned j=0; j<4; ++j) {
            u16 v=pixels[(y+j/2)*n+x+j%2];
            block[j]=!v ? 0 : (u16)(((v&0x7fe0)<<1)|((v>>4)&32)|(v&31));
        }
        set.Add(block);
    }
    u32 num=set.Collect(distinct);
    qsort(distinct,num,sizeof(FBlock),UVQ_BlockCompare);
    UVQ_TrainCodebook(distinct,num,cb,masked);
    unsigned error=0, outliers=0;
    for (i=0; i<count; ++i) {
        indices[i]=(u8)UVQ_NearestCode(blocks[i],cb,masked);
        for (unsigned j=0; j<4; ++j) {
            u16 x=blocks[i][j], y=cb[indices[i]][j];
            if (masked && (!x)!=(!y)) return 0;
            int dr=abs(channel(x,11,31)-channel(y,11,31));
            int dg=abs(channel(x,5,63)-channel(y,5,63));
            int db=abs(channel(x,0,31)-channel(y,0,31));
            error+=dr+dg+db;
            if (dr>32 || dg>32 || db>32) ++outliers;
        }
    }
    /* Reject mean channel error over 3 or more than 1% outlier pixels. */
    if (error>9*n*n || outliers*100>n*n) return 0;
    u32 header[]={a,b,2068+count,0x76717431u,n,n,masked ? 0x18001u : 0x8001u,0};
    if (fwrite(header,sizeof(header),1,out)!=1 || fwrite(cb,sizeof(cb),1,out)!=1 ||
        fwrite(indices,1,count,out)!=count) return -1;
    return 1;
}

typedef std::vector<u8> Bytes;
typedef std::set<std::vector<u16> > Maps;
typedef std::vector<std::string> Paths;

static unsigned byteAt(const Bytes &data, size_t pos)
{
    if (pos>=data.size()) throw std::runtime_error("Truncated QFS data");
    return data[pos];
}

static unsigned word(const Bytes &data, size_t pos)
{
    return byteAt(data,pos) | (unsigned(byteAt(data,pos+1)) << 8);
}

static unsigned dword(const Bytes &data, size_t pos)
{
    return word(data,pos) | (word(data,pos+2) << 16);
}

// Short-size RefPack stream. Copies can overlap the bytes being decoded.
static Bytes unpack(const Bytes &src)
{
    if (word(src,0)!=0xfb10) throw std::runtime_error("Expected an SE QFS archive");
    const unsigned size=(byteAt(src,2)<<16) | (byteAt(src,3)<<8) | byteAt(src,4);
    Bytes out;
    out.reserve(size);
    size_t i=5;
    while (i<src.size()) {
        const unsigned op=byteAt(src,i++);
        unsigned literal=op&3, count=0, distance=0;
        if (op<128) {
            count=((op&28)>>2)+3;
            distance=((op&96)<<3)+byteAt(src,i++)+1;
        } else if (op<192) {
            unsigned b=byteAt(src,i++);
            literal=b>>6;
            count=(op&63)+4;
            distance=(b&63)*256+byteAt(src,i++)+1;
        } else if (op<224) {
            unsigned b=byteAt(src,i++);
            distance=((op&16)<<12)+256*b+byteAt(src,i++)+1;
            count=((op&12)<<6)+byteAt(src,i++)+5;
        } else if (op<252) {
            literal=((op&31)+1)*4;
        }
        if (literal>src.size()-i || literal+count>size-out.size())
            throw std::runtime_error("Invalid QFS length");
        out.insert(out.end(),src.begin()+i,src.begin()+i+literal);
        i+=literal;
        if (distance>out.size()) throw std::runtime_error("Invalid QFS offset");
        for (unsigned j=0; j<count; ++j)
            out.push_back(out[out.size()-distance]);
        if (op>=252) break;
    }
    if (out.size()!=size || size<16 || memcmp(&out[0],"SHPI",4))
        throw std::runtime_error("Invalid track texture directory");
    return out;
}

static void convert(const std::string &path, FILE *out, Maps &seen, unsigned &total)
{
    FILE *file=fopen(path.c_str(),"rb");
    if (!file) throw std::runtime_error("Cannot open track archive");
    long length=fseek(file,0,SEEK_END) ? -1 : ftell(file);
    if (length<5 || length>32*1024*1024 || fseek(file,0,SEEK_SET)) {
        fclose(file);
        throw std::runtime_error("Cannot read track archive");
    }
    Bytes src(length);
    size_t got=fread(&src[0],1,src.size(),file);
    fclose(file);
    if (got!=src.size()) throw std::runtime_error("Incomplete track archive");
    const Bytes data=unpack(src);
    unsigned entries=dword(data,8);
    if (entries>(data.size()-16)/8) throw std::runtime_error("Invalid directory length");
    for (unsigned i=0; i<entries; ++i) {
        unsigned offset=dword(data,20+i*8);
        if (offset>data.size()-16) throw std::runtime_error("Invalid map offset");
        unsigned n=word(data,offset+4);
        if (data[offset]!=120 || n!=word(data,offset+6) || (n!=64 && n!=128 && n!=256))
            continue;
        offset+=16;
        if (2*n*n>data.size()-offset) throw std::runtime_error("Incomplete texture");
        std::vector<u16> pixels;
        bool masked=false,black=false;
        pixels.reserve(n*n);
        for (unsigned j=0; j<n*n; ++j) {
            unsigned v=word(data,offset+j*2);
            u16 color=u16(0x8000 | ((v&0xffc0)>>1) | (v&31));
            if (v==0x07c0) { masked=true; color=0; }
            if (color==0x8000) black=true;
            pixels.push_back(color);
        }
        // CIF uses zero for transparent VQ texels. Preserve opaque black on fallback.
        if ((masked && black) || !seen.insert(pixels).second) continue;
        int result=encode(out,n,&pixels[0],masked);
        if (result<0) throw std::runtime_error("Could not encode or write texture");
        total+=result;
        if (total>1024 || ftell(out)>16777216)
            throw std::runtime_error("Pack too large. Select fewer tracks.");
    }
}

static bool directory(const std::string &path)
{
    DWORD attrs=GetFileAttributesA(path.c_str());
    return attrs!=0xffffffffUL && (attrs&FILE_ATTRIBUTE_DIRECTORY);
}

static bool byName(const std::string &a,const std::string &b)
{
    return _stricmp(a.c_str(),b.c_str())<0;
}

// The CD also contains TRACKS\PC (software textures) and CARMODEL\PC\TREX.QFS.
static bool trackName(const char *name)
{
    const char *ext=strrchr(name,'.');
    return ext && !_stricmp(ext,".QFS") && !_strnicmp(name,"TR",2)
        && name[2]>='0' && name[2]<='9';
}

struct Search {
    Paths files;
    unsigned software, skipped;
    Search(): software(0), skipped(0) {}

    void scan(std::string path, unsigned depth=0)
    {
        if (path[path.size()-1]!='\\' && path[path.size()-1]!='/') path+="\\";
        if (depth>32 || path.size()+1>=MAX_PATH) { ++skipped; return; }
        std::replace(path.begin(),path.end(),'/','\\');
        bool pc=path.size()>=10 && !_stricmp(path.c_str()+path.size()-10,"TRACKS\\PC\\");
        WIN32_FIND_DATAA info;
        HANDLE h=FindFirstFileA((path+"*").c_str(),&info);
        if (h==INVALID_HANDLE_VALUE) {
            if (GetLastError()!=ERROR_FILE_NOT_FOUND) ++skipped;
            return;
        }
        Paths dirs;
        do {
            const char *name=info.cFileName;
            if (!strcmp(name,".") || !strcmp(name,"..")) continue;
            if (info.dwFileAttributes & 0x400) continue; // reparse point
            if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                dirs.push_back(path+name);
            else if (trackName(name)) {
                if (pc) ++software;
                else files.push_back(path+name);
            }
        } while (FindNextFileA(h,&info));
        DWORD error=GetLastError();
        FindClose(h);
        if (error!=ERROR_NO_MORE_FILES) throw std::runtime_error("Cannot finish directory search");
        for (size_t i=0; i<dirs.size(); ++i) scan(dirs[i],depth+1);
    }

    void folder(const char *path)
    {
        printf("Searching %s and its subfolders...\n",path);
        size_t start=files.size();
        scan(path);
        if (files.size()>start) std::sort(files.begin()+start,files.end(),byName);
    }

    void automatic()
    {
        char cwd[MAX_PATH];
        DWORD n=GetCurrentDirectoryA(sizeof(cwd),cwd);
        if (!n || n>=sizeof(cwd)) throw std::runtime_error("Cannot read current folder");
        if (n>3) folder(cwd);
        else puts("Skipping drive root. Pass the drive explicitly to search it.");
        if (!files.empty()) return;
        puts("Checking CD drives...");
        DWORD drives=GetLogicalDrives();
        char root[]="A:\\";
        for (int i=0; i<26; ++i) {
            root[0]=char('A'+i);
            if ((drives & (1UL<<i)) && GetDriveTypeA(root)==DRIVE_CDROM && directory(root)) {
                folder(root);
                if (!files.empty()) return;
            }
        }
    }
};

// Win98 lacks MoveFileEx. Keep the previous pack recoverable until the
// complete temporary file is in place. Never overwrite an existing backup.
static void install(const char *tmp)
{
    const char *name="NFS2.VQP", *backup="NFS2.BAK";
    bool previous=GetFileAttributesA(name)!=0xffffffffUL;
    if (previous && (directory(name) || !MoveFileA(name,backup)))
        throw std::runtime_error("Cannot back up NFS2.VQP. Check for an existing NFS2.BAK.");
    if (!MoveFileA(tmp,name)) {
        if (previous && !MoveFileA(backup,name))
            throw std::runtime_error("Save failed. Restore the previous pack from NFS2.BAK.");
        throw std::runtime_error("Could not save NFS2.VQP");
    }
    if (previous && !DeleteFileA(backup)) puts("Previous pack retained as NFS2.BAK");
}

static int run(int argc, char **argv)
{
    if (argc>1 && (!strcmp(argv[1],"--help") || !strcmp(argv[1],"/?"))) {
        puts("Usage: NFS2VQ.exe [folder or QFS files]\n"
             "Without arguments, searches the current folder, then CD drives.\n"
             "Folders include subfolders. Creates NFS2.VQP in the current folder.");
        return 0;
    }
    char tmp[MAX_PATH]={0};
    FILE *out=NULL;
    try {
        Search search;
        Paths &files=search.files;
        if (argc==1) search.automatic();
        for (int i=1; i<argc; ++i) {
            if (directory(argv[i])) {
                size_t before=files.size();
                search.folder(argv[i]);
                if (files.size()==before && argc>2)
                    throw std::runtime_error("No SE tracks in one of the requested folders");
            } else {
                const char *ext=strrchr(argv[i],'.');
                if (ext && (!_stricmp(ext,".iso") || !_stricmp(ext,".bin") || !_stricmp(ext,".cue")))
                    throw std::runtime_error("Mount or extract the disc image first, then run NFS2VQ again.");
                files.push_back(argv[i]);
            }
        }
        if (search.skipped) printf("Could not search %u folders.\n",search.skipped);
        if (search.software) printf("Skipped %u software tracks in TRACKS\\PC.\n",search.software);
        if (files.empty())
            throw std::runtime_error("No SE track archives found (e.g. TR000.QFS).\n"
                "Insert the Special Edition CD or mount the image, then run again.\n"
                "You can also drag an extracted game folder onto NFS2VQ.exe.");
        printf("Found %u archives to check.\n",unsigned(files.size()));
        if (!GetTempFileNameA(".","VQP",0,tmp))
            throw std::runtime_error("Run from a writable folder");
        out=fopen(tmp,"wb");
        if (!out) throw std::runtime_error("Cannot open temporary file");
        unsigned total=0;
        if (fwrite("NFS2VQ01",1,8,out)!=8 || fwrite(&total,4,1,out)!=1)
            throw std::runtime_error("Cannot write pack header");
        Maps seen;
        for (size_t j=0; j<files.size(); ++j) {
            printf("Reading %s\n",files[j].c_str());
            convert(files[j],out,seen,total);
        }
        if (!total) throw std::runtime_error("No eligible SE textures. Check that you have the Special Edition tracks.");
        if (fseek(out,8,SEEK_SET) || fwrite(&total,4,1,out)!=1)
            throw std::runtime_error("Could not write texture count");
        int status=fclose(out);
        out=NULL;
        if (status) throw std::runtime_error("Cannot finish pack");
        install(tmp);
        printf("Wrote %u textures to NFS2.VQP\nPlace it beside GLIDE2X.DLL and set UseVQ=1 in NFS2CIF.INI.\n",total);
        return 0;
    } catch (const std::exception &e) {
        if (out) fclose(out);
        if (tmp[0]) DeleteFileA(tmp);
        fprintf(stderr,"NFS2VQ: %s\n",e.what());
        return 1;
    }
}

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS);
    // Keep a fresh Explorer console open, without blocking redirected jobs.
    CONSOLE_SCREEN_BUFFER_INFO screen;
    STARTUPINFOA startup;
    GetStartupInfoA(&startup);
    DWORD mode;
    bool pause=(!(startup.dwFlags & STARTF_USESHOWWINDOW) || startup.wShowWindow!=SW_HIDE)
        && GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),&mode)
        && GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&screen)
        && !screen.dwCursorPosition.X && !screen.dwCursorPosition.Y;
    int result=run(argc,argv);
    if (pause) {
        puts("Press Enter to close.");
        getchar();
    }
    return result;
}
