// Offline Windows converter for the SE track archives on the game CD.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <stdexcept>
#include <vector>
#include <memory>
#define NOMINMAX
#define main uvq_converter_main
#include "UVQConv.cpp"
#undef main

static int channel(u16 x, int shift, int mask)
{
    return ((x >> shift) & mask) * 255 / mask;
}

static int encode(FILE *out, unsigned n, const u16 *pixels)
{
    static u16 blocks[16384][4], cb[256][4];
    static u8 indices[16384];
    static FBlock distinct[16384];
    FBlockSet set;
    if (!set.Init(n*n/4)) return -1;
    u32 a=2166136261u, b=5381;
    for (unsigned i=0; i<n*n; ++i) {
        a=(a^pixels[i])*16777619u;
        b=b*33+pixels[i];
    }
    unsigned count=0;
    for (unsigned y=0; y<n; y+=2) for (unsigned x=0; x<n; x+=2) {
        u16 *block=blocks[count++];
        for (unsigned j=0; j<4; ++j) {
            u16 v=pixels[(y+j/2)*n+x+j%2];
            block[j]=(u16)(((v&0x7fe0)<<1)|((v>>4)&32)|(v&31));
        }
        set.Add(block);
    }
    u32 num=set.Collect(distinct);
    qsort(distinct,num,sizeof(FBlock),UVQ_BlockCompare);
    UVQ_TrainCodebook(distinct,num,cb,0);
    unsigned error=0, outliers=0;
    for (unsigned i=0; i<count; ++i) {
        indices[i]=(u8)UVQ_NearestCode(blocks[i],cb,0);
        for (unsigned j=0; j<4; ++j) {
            u16 x=blocks[i][j], y=cb[indices[i]][j];
            int dr=abs(channel(x,11,31)-channel(y,11,31));
            int dg=abs(channel(x,5,63)-channel(y,5,63));
            int db=abs(channel(x,0,31)-channel(y,0,31));
            error+=dr+dg+db;
            if (dr>32 || dg>32 || db>32) ++outliers;
        }
    }
    /* Reject mean channel error over 3 or more than 1% outlier pixels. */
    if (error>9*n*n || outliers*100>n*n) return 0;
    u32 header[]={a,b,2068+count,0x76717431u,n,n,0x8001,0};
    if (fwrite(header,sizeof(header),1,out)!=1 || fwrite(cb,sizeof(cb),1,out)!=1 ||
        fwrite(indices,1,count,out)!=count) return -1;
    return 1;
}

namespace fs = std::filesystem;
using Bytes = std::vector<u8>;
using Maps = std::set<std::vector<u16>>;

static unsigned word(const Bytes &data, size_t pos)
{
    return data.at(pos) | (unsigned(data.at(pos+1)) << 8);
}

static unsigned dword(const Bytes &data, size_t pos)
{
    return word(data,pos) | (word(data,pos+2) << 16);
}

// Short-size RefPack stream. Copies can overlap the bytes being decoded.
static Bytes unpack(const Bytes &src)
{
    if (word(src,0)!=0xfb10) throw std::runtime_error("Expected an SE QFS archive");
    const unsigned size=(src.at(2)<<16) | (src.at(3)<<8) | src.at(4);
    Bytes out;
    out.reserve(size);
    size_t i=5;
    auto next=[&]() { return unsigned(src.at(i++)); };
    while (i<src.size()) {
        const unsigned op=next();
        unsigned literal=op&3, count=0, distance=0;
        if (op<128) {
            count=((op&28)>>2)+3;
            distance=((op&96)<<3)+next()+1;
        } else if (op<192) {
            unsigned b=next();
            literal=b>>6;
            count=(op&63)+4;
            distance=(b&63)*256+next()+1;
        } else if (op<224) {
            unsigned b=next();
            distance=((op&16)<<12)+256*b+next()+1;
            count=((op&12)<<6)+next()+5;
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
    if (out.size()!=size || size<16 || memcmp(out.data(),"SHPI",4))
        throw std::runtime_error("Invalid track texture directory");
    return out;
}

static void convert(const fs::path &path, FILE *out, Maps &seen, unsigned &total)
{
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    auto length=file.tellg();
    if (length<5 || length>32*1024*1024) throw std::runtime_error("Cannot read track archive");
    Bytes src(static_cast<size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(src.data()),src.size()))
        throw std::runtime_error("Incomplete track archive");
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
        pixels.reserve(n*n);
        for (unsigned j=0; j<n*n; ++j) {
            unsigned v=word(data,offset+j*2);
            if (v==0x07c0) break; // Leave keyed textures on the original path.
            pixels.push_back(u16(0x8000 | ((v&0xffc0)>>1) | (v&31)));
        }
        if (pixels.size()!=n*n || !seen.insert(pixels).second) continue;
        int result=encode(out,n,pixels.data());
        if (result<0) throw std::runtime_error("Could not encode or write texture");
        total+=result;
        if (total>1024 || ftell(out)>16777216)
            throw std::runtime_error("Pack too large. Select fewer tracks.");
    }
}

static void addInput(std::vector<fs::path> &files, fs::path path)
{
    if (!fs::is_directory(path)) {
        files.push_back(path);
        return;
    }
    auto tracks=path / L"GAMEDATA" / L"TRACKS" / L"SE";
    if (fs::is_directory(tracks)) path=tracks;
    size_t start=files.size();
    for (const auto &entry: fs::directory_iterator(path)) {
        const auto &p=entry.path();
        if (entry.is_regular_file() && !_wcsnicmp(p.filename().c_str(),L"TR",2) &&
            !_wcsicmp(p.extension().c_str(),L".QFS")) files.push_back(p);
    }
    if (start==files.size()) throw std::runtime_error("No TR*.QFS files found");
    std::sort(files.begin()+start,files.end(),[](const fs::path &a,const fs::path &b) {
        return _wcsicmp(a.c_str(),b.c_str())<0;
    });
}

int wmain(int argc, wchar_t **argv)
{
    if (argc==1 || !wcscmp(argv[1],L"--help") || !wcscmp(argv[1],L"/?")) {
        puts("Usage: NFS2VQ.exe D:\\  (or a track folder or one or more QFS files)\n"
             "Creates or replaces NFS2.VQP in the current folder.");
        return argc==1 ? 1 : 0;
    }
    const fs::path tmp=L"NFS2.VQP."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    bool created=false;
    try {
        std::vector<fs::path> files;
        for (int i=1; i<argc; ++i) addInput(files,argv[i]);
        std::unique_ptr<FILE,decltype(&fclose)> out(_wfopen(tmp.c_str(),L"wbx"),fclose);
        if (!out) throw std::runtime_error("Run from a writable folder");
        created=true;
        unsigned total=0;
        if (fwrite("NFS2VQ01",1,8,out.get())!=8 || fwrite(&total,4,1,out.get())!=1)
            throw std::runtime_error("Cannot write pack header");
        Maps seen;
        for (const auto &p: files) {
            printf("Reading %ls\n",p.filename().c_str());
            convert(p,out.get(),seen,total);
        }
        if (!total) throw std::runtime_error("No eligible textures");
        if (fseek(out.get(),8,SEEK_SET) || fwrite(&total,4,1,out.get())!=1 ||
            fclose(out.release()) || !MoveFileExW(tmp.c_str(),L"NFS2.VQP",MOVEFILE_REPLACE_EXISTING))
            throw std::runtime_error("Could not save NFS2.VQP");
        printf("Wrote %u textures to NFS2.VQP\n",total);
        return 0;
    } catch (const std::exception &e) {
        if (created) DeleteFileW(tmp.c_str());
        fprintf(stderr,"NFS2VQ: %s\n",e.what());
        return 1;
    }
}
