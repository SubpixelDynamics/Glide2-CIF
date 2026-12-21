/* Optional lossless VQ for static opaque 1555 maps. Every original 2x2 block
 * must fit the 256-entry codebook. No search for a nearest colour. */
static CIF_VQ *exactVQ(const WORD *pixels,unsigned side)
{
    struct Block { DWORD top,bottom; } code[256];
    unsigned short table[512];
    unsigned i,j,x,y,n=0,hash;
    BYTE index[256*256/4];
    CIF_VQ *out;
    if(side<64 || side>256 || side&(side-1))return NULL;
    ZeroMemory(table,sizeof(table));
    for(y=0;y<side;y+=2) for(x=0;x<side;x+=2){
        const WORD *v=pixels+y*side+x;
        DWORD top,bot;
        memcpy(&top,v,4);memcpy(&bot,v+side,4);
        if((top&bot&0x80008000UL)!=0x80008000UL)return NULL;
        hash=((top*2654435761UL)^(bot*2246822519UL))>>23;
        for(;;){
            i=table[hash];
            if(!i){
                if(n==256)return NULL;
                code[n].top=top;code[n].bottom=bot;
                i=++n;table[hash]=(unsigned short)i;
                break;
            }
            if(code[i-1].top==top && code[i-1].bottom==bot)break;
            hash=(hash+1)&511;
        }
        index[(y*side>>2)+(x>>1)]=(BYTE)(i-1);
    }
    out=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*out)+side*side/4);
    if(!out)return NULL;
    out->width=out->height=side;out->levels=1;
    out->indices[0]=(BYTE*)(out+1);
    memcpy(out+1,index,side*side/4);
    for(i=0;i<n;i++){
        WORD values[4];
        memcpy(values,code+i,8);
        for(j=0;j<4;j++){
            WORD c=values[j];
            out->codebook[i*4+j]=(WORD)(((c&0x7fe0)<<1)|(c&31)|((c>>4)&32));
        }
    }
    return out;
}
