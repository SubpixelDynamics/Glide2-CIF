static void wallMarker(DWORD stage,DWORD time)
{
    DWORD data[128],n;
    HANDLE h=CreateFileA("C:\\NFS2SE\\NWALL.BIN",GENERIC_WRITE,FILE_SHARE_READ,
                         NULL,OPEN_EXISTING,FILE_FLAG_WRITE_THROUGH,NULL);
    if(h==INVALID_HANDLE_VALUE)return;
    ZeroMemory(data,sizeof(data));memcpy(data,"NCW1",4);
    data[1]=stage;data[2]=time;data[3]=g.frame;
    WriteFile(h,data,sizeof(data),&n,NULL);FlushFileBuffers(h);CloseHandle(h);
}
