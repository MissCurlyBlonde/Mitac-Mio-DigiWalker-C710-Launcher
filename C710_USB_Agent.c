/* Windows CE 4.2 / ARM: one-shot, read-only hardware report. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
int WINAPI WinMain(HINSTANCE a,HINSTANCE b,LPWSTR cmd,int show) {
 WCHAR path[MAX_PATH], done[MAX_PATH]; DWORD n; FILE *f; SYSTEM_INFO si; MEMORYSTATUS ms; OSVERSIONINFO os; HDC dc; HANDLE h;
 (void)a;(void)b;(void)show;
 if(!cmd || wcslen(cmd)!=32) return 2;
 for(n=0;n<32;n++) if(!((cmd[n]>=L'0'&&cmd[n]<=L'9')||(cmd[n]>=L'a'&&cmd[n]<=L'f'))) return 2;
 wsprintf(path,L"\\Storage Card\\C710_Agent_%s.txt",cmd);
 wsprintf(done,L"\\Storage Card\\C710_Agent_%s.done",cmd);
 f=_wfopen(path,L"wb"); if(!f) return 3;
 ZeroMemory(&si,sizeof(si)); GetSystemInfo(&si);
 ZeroMemory(&ms,sizeof(ms)); ms.dwLength=sizeof(ms); GlobalMemoryStatus(&ms);
 ZeroMemory(&os,sizeof(os)); os.dwOSVersionInfoSize=sizeof(os);
 fprintf(f,"C710 USB Agent 1\r\nnonce="); for(n=0;n<32;n++) fputc((int)cmd[n],f); fprintf(f,"\r\n");
 if(GetVersionEx(&os)) fprintf(f,"OS=%lu.%lu build=%lu\r\n",(unsigned long)os.dwMajorVersion,(unsigned long)os.dwMinorVersion,(unsigned long)os.dwBuildNumber);
 fprintf(f,"CPU architecture=%u type=%lu page=%lu\r\nRAM total=%lu free=%lu\r\nScreen=%d x %d\r\nUptime_ms=%lu\r\n",(unsigned)si.wProcessorArchitecture,(unsigned long)si.dwProcessorType,(unsigned long)si.dwPageSize,(unsigned long)ms.dwTotalPhys,(unsigned long)ms.dwAvailPhys,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),(unsigned long)GetTickCount());
 dc=GetDC(NULL); if(dc){fprintf(f,"Display bpp=%d planes=%d\r\n",GetDeviceCaps(dc,BITSPIXEL),GetDeviceCaps(dc,PLANES));ReleaseDC(NULL,dc);}
 if(ferror(f)){fclose(f);return 4;} if(fclose(f)!=0)return 4;
 h=CreateFile(done,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL); if(h==INVALID_HANDLE_VALUE)return 5;
 if(!WriteFile(h,"OK\r\n",4,&n,NULL)||n!=4){CloseHandle(h);return 6;} CloseHandle(h);return 0;
}
