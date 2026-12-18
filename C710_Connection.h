#ifndef C710_CONNECTION_H
#define C710_CONNECTION_H
/* C710: power input, the USB RAS transport and a completed desktop sync
 * are separate facts. Do not consume ST's auto-reset events or open COM3.
 * All calls below are on the foreground UI thread; tray paints share a
 * bounded one-second cache. No background timer or automatic retry. */
enum { ASTRA_USB_UNKNOWN,ASTRA_USB_IDLE,ASTRA_USB_LISTED,ASTRA_USB_UP,ASTRA_USB_BUSY };

static const TCHAR *C710PowerKind(int ac,int flags){
    if(flags!=255){
        if(flags&128)return _T("No battery");
        if(flags&8)return _T("Charging");
        if(flags&4)return _T("Critical");
        if(flags&2)return _T("Low");
    }
    return ac==1?_T("External"):ac==0?_T("Battery"):_T("Power ?");
}
static void C710PowerText(TCHAR *buf,int chars){
    int pct=-1,ac=255,flags=255;
    if(chars<1)return;
#ifdef _WIN32_WCE
    static SYSTEM_POWER_STATUS_EX p;
    static DWORD stamp;
    static int valid=0;
    DWORD now=GetTickCount();
    if(!valid||(DWORD)(now-stamp)>=1000u){
        valid=GetSystemPowerStatusEx(&p,FALSE)!=0;
        stamp=now;
    }
    if(valid){
        pct=p.BatteryLifePercent;ac=p.ACLineStatus;flags=p.BatteryFlag;
    }
#endif
    if(pct>=0&&pct<=100&&!(flags!=255&&(flags&128)))
        _sntprintf(buf,chars-1,_T("%d%%  %s"),pct,C710PowerKind(ac,flags));
    else _tcsncpy(buf,C710PowerKind(ac,flags),chars-1);
    buf[chars-1]=0;
}
#ifdef _WIN32_WCE
#include <tlhelp32.h>
/* CE .NET 4.2 RASCONN consists only of size, handle and entry name.
 * CeGCC's <ras.h> uses the larger desktop structure in Unicode builds. */
typedef struct { DWORD size; HANDLE connection; WCHAR name[21]; } C710Ras;
typedef struct { DWORD size,state,error; WCHAR type[17],name[129]; } C710RasStatus;
typedef DWORD (WINAPI *C710EnumFn)(C710Ras *,DWORD *,DWORD *);
typedef DWORD (WINAPI *C710StatusFn)(HANDLE,C710RasStatus *);
static int C710UsbProbe(void){
    static C710EnumFn enumerate;
    static C710StatusFn status;
    static int resolved;
    C710Ras list[4];
    DWORD size=sizeof(list),count=0,i;
    int seen=ASTRA_USB_IDLE;
    if(!resolved){
        HMODULE core=GetModuleHandleW(L"coredll.dll");
        if(!core)return ASTRA_USB_UNKNOWN;
        enumerate=(C710EnumFn)GetProcAddress(core,L"RasEnumConnections");
        status=(C710StatusFn)GetProcAddress(core,L"RasGetConnectStatus");
        resolved=1;
    }
    if(!enumerate)return ASTRA_USB_UNKNOWN;
    ZeroMemory(list,sizeof(list));list[0].size=sizeof(list[0]);
    if(enumerate(list,&size,&count)||count>4||size>sizeof(list))return ASTRA_USB_UNKNOWN;
    for(i=0;i<count;i++){
        C710RasStatus s;
        const WCHAR *entry=list[i].name;
        list[i].name[20]=0;
        if(*entry==L'`')entry++;
        if(_tcsicmp(entry,L"USB Socket Default"))continue;
        seen=ASTRA_USB_LISTED;
        ZeroMemory(&s,sizeof(s));s.size=sizeof(s);
        if(!status||status(list[i].connection,&s))continue;
        if(s.error||s.state==0x2001u)continue;
        if(s.state==0x2000u)return ASTRA_USB_UP; /* RASCS_Connected */
        seen=ASTRA_USB_BUSY;
    }
    return seen;
}
/* Read-only process list only when the user explicitly requests a retry. */
static int C710ReplRunning(void){
    typedef HANDLE (WINAPI *Snap)(DWORD,DWORD);
    typedef BOOL (WINAPI *Iter)(HANDLE,LPPROCESSENTRY32);
    typedef BOOL (WINAPI *Release)(HANDLE);
    HMODULE lib=LoadLibraryW(L"\\Windows\\toolhelp.dll");
    HANDLE h;
    Snap snap;Iter first,next;Release release;
    int running=-1;
    if(!lib)return -1;
    snap=(Snap)(void (*)(void))GetProcAddress(lib,L"CreateToolhelp32Snapshot");
    first=(Iter)GetProcAddress(lib,L"Process32First");
    next=(Iter)GetProcAddress(lib,L"Process32Next");
    release=(Release)GetProcAddress(lib,L"CloseToolhelp32Snapshot");
    if(snap&&first&&next&&release){
        h=snap(TH32CS_SNAPPROCESS,0);
        if(h&&h!=INVALID_HANDLE_VALUE){
            PROCESSENTRY32 e;
            ZeroMemory(&e,sizeof(e));e.dwSize=sizeof(e);
            if(first(h,&e)){
                do{
                    const WCHAR *base;
                    e.szExeFile[MAX_PATH-1]=0;
                    base=_tcsrchr(e.szExeFile,L'\\');
                    if(!_tcsicmp(base?base+1:e.szExeFile,L"repllog.exe")){
                        running=1;break;
                    }
                }while(next(h,&e));
                if(running<0&&GetLastError()==ERROR_NO_MORE_FILES)running=0;
            }
            release(h);
        }
    }
    FreeLibrary(lib);
    return running;
}
static int C710UsbSelected(void){
    HKEY k;
    WCHAR name[64];
    DWORD type=0,n=sizeof(name);
    LONG r;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"ControlPanel\\Comm",0,0,&k))return 0;
    r=RegQueryValueExW(k,L"Cnct",NULL,&type,(LPBYTE)name,&n);
    RegCloseKey(k);
    if(r||type!=REG_SZ||n<2||n>sizeof(name)||(n&1))return 0;
    name[n/2-1]=0;
    return !_tcsicmp(name,L"`USB Socket Default")||!_tcsicmp(name,L"USB Socket Default");
}
#endif
static void C710UsbText(TCHAR *buf,int chars){
    static const TCHAR *const labels[]={
        _T("USB link: unknown"),_T("USB link: idle"),_T("USB session listed"),
        _T("USB link: active"),_T("USB link: starting")};
    static int state=ASTRA_USB_UNKNOWN;
#ifdef _WIN32_WCE
    static int sampled;
    static DWORD stamp;
    DWORD now=GetTickCount();
    if(!sampled||(DWORD)(now-stamp)>=1000u){state=C710UsbProbe();stamp=now;sampled=1;}
#endif
    if(chars<1)return;
    _tcsncpy(buf,labels[state],chars-1);buf[chars-1]=0;
}
static void C710RequestSync(HWND hwnd){
    const TCHAR *msg;
#ifdef _WIN32_WCE
    static DWORD started;
    static int requested;
    int link=C710UsbProbe(),running;
    if(link>=ASTRA_USB_LISTED)msg=L"USB session already present. Check ActiveSync on the PC.";
    else if(requested&&(DWORD)(GetTickCount()-started)<10000u)msg=L"Please wait 10 seconds between requests.";
    else if(!C710UsbSelected())msg=L"USB Socket Default is not selected. No settings changed.";
    else if((running=C710ReplRunning())!=0)
        msg=running>0?L"ActiveSync is already running. Check the PC.":L"Cannot check for an existing ActiveSync process. No retry started.";
    else{
        PROCESS_INFORMATION pi;
        ZeroMemory(&pi,sizeof(pi));
        if(CreateProcessW(L"\\Windows\\repllog.exe",NULL,NULL,NULL,FALSE,0,NULL,NULL,NULL,&pi)){
            started=GetTickCount();requested=1;
            if(pi.hThread)CloseHandle(pi.hThread);
            if(pi.hProcess)CloseHandle(pi.hProcess);
            /* Let the system connection UI take focus. Never track it as a task. */
            return;
        }
        msg=L"Windows CE could not start repllog.exe. Check the USB cable and PC.";
    }
#else
    msg=_T("ActiveSync retry is available on the Mio only.");
#endif
    MessageBox(hwnd,msg,_T("USB sync"),MB_OK);
}
#endif
