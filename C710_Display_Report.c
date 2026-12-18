/* Optional standalone C710 helper. No registry writes, driver opens, IOCTLs
   or power calls. Save only selected display metadata as UTF-16LE text. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <wchar.h>

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
static HANDLE report = INVALID_HANDLE_VALUE;
static int failed;
static const WCHAR title[] = L"C710 display report";
static const WCHAR built[] = L"Drivers\\BuiltIn\\";
static const WCHAR power[] = L"System\\CurrentControlSet\\Control\\Power\\Interfaces";

static void put(const WCHAR *text) {
    DWORD n = (DWORD)(wcslen(text) * sizeof(WCHAR)), sent;
    if (n && !failed && (!WriteFile(report,text,n,&sent,NULL) || sent!=n)) failed=1;
}
static void number(DWORD v) {
    WCHAR digits[11]; int i=10;
    digits[i]=0;
    do { digits[--i]=(WCHAR)(L'0'+v%10); v/=10; } while(v);
    put(digits+i);
}
static WCHAR lower(WCHAR c) { return c>=L'A' && c<=L'Z' ? (WCHAR)(c+32) : c; }
static int starts(const WCHAR *s,const WCHAR *p) {
    while(*p) if(lower(*s++)!=lower(*p++)) return 0;
    return 1;
}
static int related(const WCHAR *s) {
    for(;*s;s++) if(starts(s,L"backlight") || starts(s,L"back light") ||
        starts(s,L"bkl") || starts(s,L"lcd") || starts(s,L"display") ||
        starts(s,L"brightness")) return 1;
    return 0;
}
static int safeName(const WCHAR *s) {
    if (!*s) return 0;
    for (;*s;s++) {
        WCHAR c=lower(*s);
        if (!((c>=L'a'&&c<=L'z') || (c>=L'0'&&c<=L'9') ||
              c==L'_' || c==L'-' || c==L' ' || c==L'.')) return 0;
    }
    return 1;
}
static int stream(const WCHAR *s) {
    return wcslen(s)==5 && (starts(s,L"BKL")||starts(s,L"LCD")||
        starts(s,L"BLT")) && s[3]>=L'0' && s[3]<=L'9' && s[4]==L':';
}
static int textValue(HKEY k,const WCHAR *name,WCHAR *dst,DWORD cap) {
    DWORD type=0,size=(cap-1)*sizeof(WCHAR);
    dst[0]=0;
    if(RegQueryValueExW(k,name,NULL,&type,(LPBYTE)dst,&size)!=ERROR_SUCCESS ||
       type!=REG_SZ || size%sizeof(WCHAR) || size/sizeof(WCHAR)>=cap) {
        dst[0]=0; return 0;
    }
    dst[size/sizeof(WCHAR)]=0;
    return 1;
}
static void settings(HKEY hive,const WCHAR *path,int driver) {
    static const WCHAR *const fields[]={
        L"Brightness",L"ACBrightness",L"BatteryBrightness",L"BattBrightness",
        L"BrightnessAC",L"BrightnessBattery",L"BrightnessLevel",L"BrightnessMax",
        L"MaxBrightness",L"MinBrightness",L"Backlight",L"BacklightLevel",
        L"ACLevel",L"BatteryLevel",L"Level",L"DefaultLevel",L"Levels",L"MaxLevel",
        L"MinLevel",L"Intensity",L"ACIntensity",L"BatteryIntensity",
        L"MaxIntensity",L"MinIntensity",L"ACTimeout",L"BatteryTimeout",
        L"UseACTimeout",L"UseBatteryTimeout",L"OnTap",L"OnTapAC",L"Index",L"Order"
    };
    HKEY k; unsigned i; DWORD value,type,n; LONG status;
    put(L"\r\n["); put(hive==HKEY_CURRENT_USER?L"HKCU\\":L"HKLM\\"); put(path); put(L"]\r\n");
    status=RegOpenKeyExW(hive,path,0,0,&k);
    if(status!=ERROR_SUCCESS) { put(L"Unavailable, status "); number(status); put(L"\r\n"); return; }
    put(L"Present\r\n");
    if(driver) {
        WCHAR s[MAX_PATH]; const WCHAR *leaf,*p;
        if(textValue(k,L"Prefix",s,COUNT(s)) && wcslen(s)==3 && safeName(s)) {
            put(L"Prefix = "); put(s); put(L"\r\n");
        }
        if(textValue(k,L"Dll",s,COUNT(s))) {
            leaf=s;
            for(p=s;*p;p++) if(*p==L'\\'||*p==L'/') leaf=p+1;
            n=(DWORD)wcslen(leaf);
            if(n>4 && n<=64 && starts(leaf+n-4,L".dll") && safeName(leaf)) {
                put(L"Dll = "); put(leaf); put(L"\r\n");
            }
        }
    }
    for(i=0;i<COUNT(fields)-(driver?0:2);i++) {
        n=sizeof(value);
        if(RegQueryValueExW(k,fields[i],NULL,&type,(LPBYTE)&value,&n)==ERROR_SUCCESS &&
            type==REG_DWORD && n==sizeof(value)) {
            put(fields[i]); put(L" = "); number(value); put(L"\r\n");
        }
    }
    RegCloseKey(k);
}
static void activeDrivers(void) {
    HKEY root,k; DWORD i,n; LONG rc;
    WCHAR entry[64],name[32],path[MAX_PATH];
    put(L"\r\n[HKLM\\Drivers\\Active, display matches only]\r\n");
    rc=RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"Drivers\\Active",0,0,&root);
    if(rc!=ERROR_SUCCESS){ put(L"Unavailable, status "); number(rc); put(L"\r\n"); return; }
    for(i=0;i<1024;i++) {
        const WCHAR *p; int matched;
        n=COUNT(entry)-1;
        rc=RegEnumKeyExW(root,i,entry,&n,NULL,NULL,NULL,NULL);
        if(rc==ERROR_NO_MORE_ITEMS) break;
        if(rc!=ERROR_SUCCESS) continue;
        entry[n]=0;
        if(RegOpenKeyExW(root,entry,0,0,&k)!=ERROR_SUCCESS) continue;
        textValue(k,L"Name",name,COUNT(name)); textValue(k,L"Key",path,COUNT(path));
        RegCloseKey(k);
        p=path;
        while(*p==L'\\') p++;
        if(starts(p,L"HKEY_LOCAL_MACHINE\\")) p+=COUNT(L"HKEY_LOCAL_MACHINE\\")-1;
        else if(starts(p,L"HKLM\\")) p+=COUNT(L"HKLM\\")-1;
        matched=stream(name);
        if(matched) { put(L"\r\nActive stream = "); put(name); put(L"\r\n"); }
        if(starts(p,built) && (matched||related(p)) && safeName(p+COUNT(built)-1))
            settings(HKEY_LOCAL_MACHINE,p,1);
    }
    RegCloseKey(root);
}
/* Record only the presence of display-related class descriptions, never GUIDs. */
static void powerClasses(void) {
    HKEY k; DWORD i,n,size,type; WCHAR key[96],description[128]; LONG rc;
    put(L"\r\n[HKLM\\System\\CurrentControlSet\\Control\\Power\\Interfaces]\r\n");
    rc=RegOpenKeyExW(HKEY_LOCAL_MACHINE,power,0,0,&k);
    if(rc!=ERROR_SUCCESS) { put(L"Unavailable, status "); number(rc); put(L"\r\n"); return; }
    for(i=0;i<256;i++) {
        n=COUNT(key)-1; size=sizeof(description)-sizeof(WCHAR);
        rc=RegEnumValueW(k,i,key,&n,NULL,&type,(LPBYTE)description,&size);
        if(rc==ERROR_NO_MORE_ITEMS) break;
        if(rc!=ERROR_SUCCESS || type!=REG_SZ) continue;
        description[size/sizeof(WCHAR)]=0;
        if(related(description)) { put(L"Display-related power class present\r\n"); break; }
    }
    RegCloseKey(k);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR args,int show) {
    WCHAR path[MAX_PATH],*leaf; DWORD n,error; int i;
    (void)instance; (void)previous; (void)args; (void)show;
    n=GetModuleFileNameW(NULL,path,COUNT(path));
    if(!n || n>=COUNT(path)) goto nofile;
    leaf=path+n;
    while(leaf>path && leaf[-1]!=L'\\') leaf--;
    if(leaf==path || (size_t)(leaf-path)+COUNT(L"C710_Display_000.txt")>COUNT(path)) goto nofile;
    for(i=1;i<=999;i++) {
        wsprintfW(leaf,L"C710_Display_%03d.txt",i);
        report=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if(report!=INVALID_HANDLE_VALUE) break;
        error=GetLastError();
        if(error!=ERROR_FILE_EXISTS && error!=ERROR_ALREADY_EXISTS) goto nofile;
    }
    if(report==INVALID_HANDLE_VALUE) goto nofile;
    put(L"\xFEFF" L"C710 display report 1.0\r\nSelected driver and brightness fields only. Missing keys are normal.\r\n");
    settings(HKEY_CURRENT_USER,L"ControlPanel\\BackLight",0);
    settings(HKEY_LOCAL_MACHINE,L"Drivers\\BuiltIn\\BackLight",1);
    settings(HKEY_LOCAL_MACHINE,L"Drivers\\BuiltIn\\BKL",1);
    activeDrivers();
    powerClasses();
    put(L"\r\nEnd of report\r\n");
    if(!CloseHandle(report) || failed) {
        MessageBoxW(NULL,L"Report incomplete. Check free space and retry.",title,MB_OK);
        return 2;
    }
    MessageBoxW(NULL,path,L"Report saved. No settings changed.",MB_OK);
    return 0;
nofile:
    MessageBoxW(NULL,L"Cannot create report. Run from a writable SD card folder.",title,MB_OK);
    return 1;
}
