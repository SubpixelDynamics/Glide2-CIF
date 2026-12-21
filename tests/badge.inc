/* Optional caption for diagnostic captures. GDI rasterises characters into
 * an offscreen mask. All rectangles, including the glyphs, are drawn by
 * ATI3DCIF in the same pass as the game, before framebuffer readback. */
#define BADGE_W 376
#define BADGE_H 44
static void badgeRect(int x,int y,int w,int h,unsigned color,unsigned alpha)
{
    static const BYTE corners[6]={0,1,3,0,3,2};
    unsigned i;
    if(g.n+6>VMAX)return;
    for(i=0;i<6;i++){
        CIF_Vertex *v=g.vertices+g.n++;
        v->x=(float)(132+x+((corners[i]&1)?w:0));
        v->y=(float)(428+y+((corners[i]&2)?h:0));
        v->r=(float)((color>>16)&255);v->g=(float)((color>>8)&255);
        v->b=(float)(color&255);v->a=(float)alpha;
        v->w=1;v->z=v->s=v->t=0;
    }
}

static void badge(void)
{
    const CIF_Stats *stats=CIF_GetStats(g.dev);
    const CIF_IndexedStats *ci=CIF_GetIndexedStats(g.dev);
    BITMAPINFO bmp;
    HDC dc;
    HFONT font;
    HBITMAP dib;
    HGDIOBJ oldBmp,oldFont;
    DWORD *pixels=NULL;
    CIF_Batch *batch;
    int x,y;
    char msg[256],module[MAX_PATH],*leaf;
    HMODULE ati=GetModuleHandleA("ATI3DCIF.DLL");
    if(!stats || !ati || !GetModuleFileNameA(ati,module,sizeof(module)) || g.b==BMAX)return;
    leaf=strrchr(module,'\\');leaf=leaf?leaf+1:module;
    dc=CreateCompatibleDC(NULL);
    if(!dc)return;
    ZeroMemory(&bmp,sizeof(bmp));
    bmp.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bmp.bmiHeader.biWidth=BADGE_W;bmp.bmiHeader.biHeight=-BADGE_H;
    bmp.bmiHeader.biPlanes=1;bmp.bmiHeader.biBitCount=32;
    dib=CreateDIBSection(dc,&bmp,DIB_RGB_COLORS,(void**)&pixels,NULL,0);
    font=CreateFontA(-14,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,ANSI_CHARSET,OUT_DEFAULT_PRECIS,
                     CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,DEFAULT_PITCH,"Arial");
    if(dib && pixels && font){
        oldBmp=SelectObject(dc,dib);oldFont=SelectObject(dc,font);
        ZeroMemory(pixels,BADGE_W*BADGE_H*4);
        SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
        wsprintfA(msg,"ATI 3D CIF     %.32s    %s",leaf,stats->version);
        gridLog(msg);TextOutA(dc,12,4,msg,lstrlenA(msg));
        wsprintfA(msg,"%ux%u  /  %u MB  /  ASIC %04X  /  %u CI8  /  %u errors",
                  stats->width,stats->height,stats->ram>>20,stats->asic,ci->resident,stats->errors);
        gridLog(msg);TextOutA(dc,12,23,msg,lstrlenA(msg));
        GdiFlush();
        batch=&g.batches[g.b++];batch->texture=NULL;batch->page=-1;
        batch->vertices=g.vertices+g.n;batch->flags=0;batch->blend=CIF_ALPHA;
        badgeRect(0,0,BADGE_W,BADGE_H,0x07121d,224);
        badgeRect(0,0,4,BADGE_H,0xff4139,255);
        for(y=0;y<BADGE_H;y++){
            const DWORD *line=pixels+y*BADGE_W;
            x=0;
            while(x<BADGE_W){
                int start;
                while(x<BADGE_W && !(line[x]&255))x++;
                start=x;
                while(x<BADGE_W && (line[x]&255))x++;
                if(x>start)badgeRect(start,y,x-start,1,y<22?0xffffff:0x9fddff,255);
            }
        }
        batch->count=(unsigned)(g.vertices+g.n-batch->vertices);
        SelectObject(dc,oldFont);SelectObject(dc,oldBmp);
    }
    if(font)DeleteObject(font);
    if(dib)DeleteObject(dib);
    DeleteDC(dc);
}
