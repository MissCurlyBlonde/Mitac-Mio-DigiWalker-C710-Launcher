#ifndef C710_PERSIST_H
#define C710_PERSIST_H
/* MioUtility.exe (2006-11-17), writer at 0x1ba4c: MFC CString("MSD"),
   two little-endian DWORDs (brightness from control argument 9, BattSuspend).
   Only update an existing matching archive. Never synthesize an OEM file.
   The 18-byte Unicode form is identified by its exact on-disk signature.
   Timeouts and all unrelated bytes are immutable. */
#ifdef _WIN32_WCE
static int C710ArchiveValid(const BYTE *data, DWORD size, DWORD suspend) {
    static const BYTE signature[10]={255,254,255,3,'M',0,'S',0,'D',0};
    DWORD savedTimeout;
    if(size!=18 || memcmp(data,signature,10)!=0 ||
       data[10]<1 || data[10]>8 || data[11] || data[12] || data[13])return 0;
    savedTimeout=(DWORD)data[14]|((DWORD)data[15]<<8)|
                 ((DWORD)data[16]<<16)|((DWORD)data[17]<<24);
    return savedTimeout==suspend;
}
static int C710ArchiveRead(HANDLE f,BYTE *data) {
    DWORD got=0,high=0;
    return GetFileSize(f,&high)==18 && high==0 &&
           SetFilePointer(f,0,NULL,FILE_BEGIN)==0 &&
           ReadFile(f,data,18,&got,NULL) && got==18;
}
static int C710ArchiveBackup(const BYTE *original) {
    static const WCHAR path[]=L"\\My Flash Disk\\Setting.Astra.original";
    HANDLE f=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    BYTE check[18];
    DWORD n=0;
    int ok;
    if(f==INVALID_HANDLE_VALUE){
        /* Preserve the first backup, including when a later session's
           BattSuspend differs. Reject files of an unrelated format. */
        f=CreateFileW(path,GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        if(f==INVALID_HANDLE_VALUE)return 0;
        ok=C710ArchiveRead(f,check)&&!memcmp(check,original,10)&&
            check[10]>=1&&check[10]<=8&&!check[11]&&!check[12]&&!check[13];
    }else{
        ok=WriteFile(f,original,18,&n,NULL)&&n==18&&FlushFileBuffers(f)&&
           C710ArchiveRead(f,check)&&!memcmp(check,original,18);
    }
    return CloseHandle(f)&&ok;
}
static int C710ArchiveSetByte(HANDLE f,const BYTE *data) {
    BYTE check[18];
    DWORD n=0;
    return SetFilePointer(f,10,NULL,FILE_BEGIN)==10 &&
           WriteFile(f,data+10,1,&n,NULL)&&n==1&&FlushFileBuffers(f)&&
           C710ArchiveRead(f,check)&&!memcmp(check,data,18);
}
#endif
/* 1 matches, 0 absent or unknown format, -1 I/O error. Call on Keep only. */
static int C710PersistLight(int level) {
#ifdef _WIN32_WCE
    static const WCHAR path[]=L"\\My Flash Disk\\Setting.dat";
    HKEY k;
    DWORD suspend,kind=0,n=sizeof(suspend),err,high=0,size;
    HANDLE f;
    BYTE data[18],old;
    int result=0;
    if(level<1||level>8)return 0;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"System\\CurrentControlSet\\Control\\Power\\Timeouts",0,0,&k)!=ERROR_SUCCESS)return 0;
    err=RegQueryValueExW(k,L"BattSuspend",NULL,&kind,(LPBYTE)&suspend,&n);
    RegCloseKey(k);
    if(err!=ERROR_SUCCESS||kind!=REG_DWORD||n!=sizeof(suspend))return 0;
    f=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE){
        err=GetLastError();
        return err==ERROR_FILE_NOT_FOUND||err==ERROR_PATH_NOT_FOUND?0:-1;
    }
    size=GetFileSize(f,&high);
    if(size==0xffffffffu)result=-1;
    else if(size==18&&!high){
        if(!C710ArchiveRead(f,data))result=-1;
        else if(C710ArchiveValid(data,18,suspend)){
            old=data[10];
            if(old==level)result=1;
            else if(!C710ArchiveBackup(data))result=-1;
            else{
                data[10]=(BYTE)level;
                if(C710ArchiveSetByte(f,data))result=1;
                else{
                    data[10]=old;
                    (void)C710ArchiveSetByte(f,data);
                    result=-1;
                }
            }
        }
    }
    return CloseHandle(f)?result:-1;
#else
    return level>=1&&level<=8;
#endif
}
#endif
