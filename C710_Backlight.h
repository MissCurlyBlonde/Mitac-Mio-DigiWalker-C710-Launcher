#ifndef C710_BACKLIGHT_H
#define C710_BACKLIGHT_H
/* C710 OEM backend, UI thread only. MioUtility 2006-11-17:
 * 0x11c70 reads, 0x11d34 writes, 0x1220c stores the separate DWORD.
 * This OEM operation uses the input length as a command, and reports
 * brightness via the returned-count pointer. Never use on a generic CE ROM. */
#ifdef _WIN32_WCE
typedef BOOL (WINAPI *C710LightFn)(DWORD,LPVOID,DWORD,LPVOID,DWORD,LPDWORD);
#define C710_LIGHT_CONTROL 0x01013e9cUL
static const WCHAR c710LightPath[]=L"ControlPanel\\Backlight";
static const WCHAR c710LightValue[]=L"BACKLIGHTVALUE";
static DWORD c710LightOld,c710LightNew;
static int c710LightUndo,c710LightExisted;

static int C710LightMatches(LPCWSTR path,LPCWSTR field,LPCWSTR expected) {
    HKEY key;
    WCHAR value[64];
    DWORD size=sizeof(value)-sizeof(WCHAR),type=0;
    LONG rc;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,path,0,0,&key)!=ERROR_SUCCESS)return 0;
    rc=RegQueryValueExW(key,field,NULL,&type,(LPBYTE)value,&size);
    RegCloseKey(key);
    if(rc!=ERROR_SUCCESS || type!=REG_SZ || size>=sizeof(value) || size%sizeof(WCHAR))return 0;
    value[size/sizeof(WCHAR)]=0;
    return !_wcsicmp(value,expected);
}
static C710LightFn C710LightApi(void) {
    static C710LightFn verified;
    HMODULE h;
    FARPROC byName,byOrdinal;
    if(verified)return verified;
    if(!C710LightMatches(L"Platform",L"Name",L"MiTAC PNA500") ||
       !C710LightMatches(L"Drivers\\Display\\S3C2410\\CONFIG",L"DisplayDll",L"s3c2410disp.dll"))return NULL;
    h=GetModuleHandleW(L"coredll.dll");
    if(!h)return NULL;
    byName=GetProcAddress(h,L"KernelIoControl");
    byOrdinal=GetProcAddress(h,(LPCWSTR)557);
    if(!byName || byName!=byOrdinal)return NULL;
    verified=(C710LightFn)byName;
    return verified;
}
static int C710LightRead(void) {
    C710LightFn fn=C710LightApi();
    DWORD level=0;
    if(fn && fn(C710_LIGHT_CONTROL,NULL,9,NULL,0,&level) && level>=1 && level<=8)return (int)level;
    return 0;
}
static int C710LightPreview(int level) {
    int was;
    C710LightFn fn;
    if(level<1||level>8)return 0;
    was=C710LightRead();
    if(!was)return 0;
    if(was==level)return 1;
    fn=C710LightApi();
    if(fn(C710_LIGHT_CONTROL,NULL,(DWORD)level,NULL,0,NULL) && C710LightRead()==level)return 1;
    /* A failed readback may follow a successful set. */
    fn(C710_LIGHT_CONTROL,NULL,(DWORD)was,NULL,0,NULL);
    return 0;
}
static int C710LightRegRead(HKEY key,DWORD *v){
    DWORD size=sizeof(*v),type=0;
    LONG rc=RegQueryValueExW(key,c710LightValue,NULL,&type,(LPBYTE)v,&size);
    if(rc==ERROR_FILE_NOT_FOUND)return 0;
    return rc==ERROR_SUCCESS && type==REG_DWORD && size==sizeof(*v) ? 1 : -1;
}
static int C710LightRegUndoKey(HKEY key) {
    DWORD check=0;
    if(c710LightExisted){
        if(RegSetValueExW(key,c710LightValue,0,REG_DWORD,(LPBYTE)&c710LightOld,sizeof(DWORD))!=ERROR_SUCCESS)return 0;
        return C710LightRegRead(key,&check)==1 && check==c710LightOld;
    }
    return RegDeleteValueW(key,c710LightValue)==ERROR_SUCCESS && C710LightRegRead(key,&check)==0;
}
static int C710LightRestoreReg(void) {
    HKEY key;
    DWORD current=0;
    int ok;
    if(!c710LightUndo)return 1;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,c710LightPath,0,0,&key)!=ERROR_SUCCESS)return 0;
    /* Do not overwrite another application's subsequent adjustment. */
    ok=C710LightRegRead(key,&current)==1 && current==c710LightNew && C710LightRegUndoKey(key);
    RegCloseKey(key);
    if(ok)c710LightUndo=0;
    return ok;
}
static int C710LightCommit(int level) {
    HKEY key;
    DWORD check=0;
    int existed,ok=0;
    c710LightUndo=0;
    if(level<1||level>8||C710LightRead()!=level)return 0;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,c710LightPath,0,0,&key)!=ERROR_SUCCESS)return 0;
    existed=C710LightRegRead(key,&c710LightOld);
    if(existed>=0){
        c710LightExisted=existed;
        c710LightNew=(DWORD)level;
        if(existed && c710LightOld==c710LightNew)ok=1;
        else if(RegSetValueExW(key,c710LightValue,0,REG_DWORD,(LPBYTE)&c710LightNew,sizeof(DWORD))==ERROR_SUCCESS){
            ok=C710LightRegRead(key,&check)==1 && check==c710LightNew;
            c710LightUndo=ok || !C710LightRegUndoKey(key);
        }
    }
    RegCloseKey(key);
    return ok;
}
#else
/* Desktop rendering never affects the PC monitor or host registry. */
static int c710DemoLight=4;
static int C710LightRead(void){return c710DemoLight;}
static int C710LightPreview(int level){
    if(level<1||level>8)return 0;
    c710DemoLight=level;return 1;
}
static int C710LightCommit(int level){return level==c710DemoLight;}
static int C710LightRestoreReg(void){return 1;}
#endif
#endif
