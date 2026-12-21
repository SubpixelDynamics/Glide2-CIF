/* In a dedicated run, compare the primary after every flip to the frame
 * captured before it. Poison the other surface to expose GDI reads of the
 * wrong page. Restore that surface so the next render is unaffected. */
static int checkFlip(int fmt)
{
    static WORD back[640*480],head[640*480];
    WORD *dib=NULL;
    BITMAPINFO info;
    HDC dc=GetDC(NULL),mem=CreateCompatibleDC(dc);
    HBITMAP bitmap;
    HGDIOBJ old;
    unsigned i,diff=0,gdiDiff=0,gdiBack=0,lit=0;
    char s[144];
    int result=0;
    ZeroMemory(&info,sizeof(info));
    info.bmiHeader.biSize=sizeof(info.bmiHeader);
    info.bmiHeader.biWidth=640;
    info.bmiHeader.biHeight=-480;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=16;
    bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&dib,NULL,0);
    if(!mem || !bitmap || !dib)goto done;
    old=SelectObject(mem,bitmap);
    if(!CIF_Transfer565(g.dev,1,0,0,0,640,480,back,1280))goto release;
    for(i=0;i<640*480;i++)head[i]=0xf81f;
    if(!CIF_Transfer565(g.dev,1,1,0,0,640,480,head,1280))goto release;
    if(!CIF_Transfer565(g.dev,0,0,0,0,640,480,head,1280))goto release;
    if(!BitBlt(mem,0,0,640,480,dc,0,0,SRCCOPY))goto release;
    GdiFlush();
    if(!CIF_Transfer565(g.dev,1,1,0,0,640,480,back,1280))goto release;
    for(i=0;i<640*480;i++){
        WORD v=image[i];
        WORD rgb=fmt?v:(WORD)(((v&0x7fe0)<<1)|((v>>4)&32)|(v&31));
        WORD gdi=(WORD)(((rgb>>1)&0x7fe0)|(rgb&31));
        if(rgb)lit++;
        if(rgb!=head[i])diff++;
        if(gdi!=(dib[i]&0x7fff))gdiDiff++;
        if((dib[i]&0x7fff)==0x7c1f)gdiBack++;
    }
    wsprintfA(s,"flip test: lit=%u DirectDraw front mismatch=%u GDI mismatch=%u GDI back sentinel=%u",lit,diff,gdiDiff,gdiBack);
    note(s);
    result=(lit!=0 && diff==0);
release:
    SelectObject(mem,old);
done:
    if(bitmap)DeleteObject(bitmap);
    if(mem)DeleteDC(mem);
    ReleaseDC(NULL,dc);
    return result;
}
