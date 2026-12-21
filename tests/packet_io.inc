/* Trusted, local, versioned packets. Fix up every pointer before invoking
 * either the compiled-in test backend or the exported DLL. */
static int loadFrame(const char *file)
{
    DWORD size,n;
    int ok;
    HANDLE h=CreateFileA(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(h==INVALID_HANDLE_VALUE){note("missing packet");return 0;}
    size=GetFileSize(h,NULL);
    ok=size>=(DWORD)((BYTE*)packet.cmd-(BYTE*)&packet) && size<=sizeof(packet) && ReadFile(h,&packet,size,&n,NULL) && n==size;
    CloseHandle(h);
    if(!ok || packet.magic!=PACKET_MAGIC || packet.count>PACKET_MAX || packet.palCount>PACKET_PALS ||
       size!=(DWORD)((BYTE*)(packet.cmd+packet.count)-(BYTE*)&packet)){note("invalid packet");return 0;}
    return 1;
}
static int play(const PacketCall *c)
{
    DWORD a[8],id=c->id;
    if(id>=ID_COUNT)return 0;
    CopyMemory(a,c->a,sizeof(a));
    switch(id){
    case ID_grDrawTriangle:a[2]=(DWORD)(c->data+24);
    case ID_grDrawLine:a[1]=(DWORD)(c->data+12);
    case ID_grDrawPoint:a[0]=(DWORD)c->data;break;
    case ID_grTexSource:a[3]=(DWORD)c->data;break;
    case ID_grTexDownloadTable:
        if(a[2]>=packet.palCount)return 0;
        a[2]=(DWORD)packet.pals[a[2]];break;
    case ID_grFogTable:a[0]=(DWORD)c->data;break;
    default:
        if((id>=ID_grGlideGetVersion && id<=ID_grLfbWriteRegion) ||
           (id>=ID_grSstIdle && id<=ID_grTexCalcMemRequired) ||
           id==ID_guFogGenerateExp || id==ID_grTexDownloadMipMap ||
           id==ID_grBufferSwap)return 0;
    }
    PLAY_CALL(id,a);
    return 1;
}
