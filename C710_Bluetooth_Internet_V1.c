/* CE 4.2 ARM. Bounded USB mailbox agent; no arbitrary commands or MMIO. */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
static WCHAR base[MAX_PATH];
static void path(WCHAR *p, const WCHAR *suffix){wsprintf(p,L"%s%s",base,suffix);}
static int marker(const WCHAR *suffix){WCHAR p[MAX_PATH];HANDLE h;DWORD n=0;BOOL ok;path(p,suffix);h=CreateFile(p,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE)return 0;ok=WriteFile(h,"OK\r\n",4,&n,NULL);CloseHandle(h);return ok&&n==4;}
/* Native TCP/IP tests. No registry writes or undocumented Bluetooth calls. */

typedef DWORD (WINAPI *IPTABLE)(void *,DWORD *,BOOL);
typedef int (WINAPI *WSSTART)(WORD,LPWSADATA);
typedef int (WINAPI *WSCLEAN)(void);
typedef SOCKET (WINAPI *SOCKFN)(int,int,int);
typedef int (WINAPI *CONNFN)(SOCKET,const struct sockaddr *,int);
typedef int (WINAPI *IOFN)(SOCKET,long,u_long *);
typedef int (WINAPI *SELFN)(int,fd_set *,fd_set *,fd_set *,const struct timeval *);
typedef int (WINAPI *OPTFN)(SOCKET,int,int,char *,int *);
typedef int (WINAPI *SEND_FN)(SOCKET,const char *,int,int);
typedef int (WINAPI *RECV_FN)(SOCKET,char *,int,int);
typedef int (WINAPI *CLOSE_FN)(SOCKET);
typedef int (WINAPI *ERR_FN)(void);
typedef struct hostent *(WINAPI *DNS_FN)(const char *);
typedef int (WINAPI *NAME_FN)(SOCKET,struct sockaddr *,int *);
static void ipprint(FILE *f,DWORD ip){unsigned char *b=(unsigned char *)&ip;fprintf(f,"%u.%u.%u.%u",b[0],b[1],b[2],b[3]);}
static void iptable(FILE *f){HMODULE h=LoadLibrary(L"iphlpapi.dll");DWORD n=0,r,i,*p;IPTABLE fn;if(!h){fprintf(f,"iphlpapi unavailable\n");return;}fn=(IPTABLE)GetProcAddress(h,L"GetIpAddrTable");if(!fn){fprintf(f,"GetIpAddrTable absent\n");FreeLibrary(h);return;}r=fn(NULL,&n,FALSE);if(n<4||n>65536){fprintf(f,"IP table size=%lu error=%lu\n",(unsigned long)n,(unsigned long)r);FreeLibrary(h);return;}p=malloc(n);if(p){DWORD cap=n;r=fn(p,&n,FALSE);fprintf(f,"IP table result=%lu\n",(unsigned long)r);if(!r&&n<=cap&&n>=4&&p[0]<=(n-4)/24)for(i=0;i<p[0];i++){DWORD *row=p+1+i*6;fprintf(f,"ifIndex=%lu IP=",(unsigned long)row[1]);ipprint(f,row[0]);fprintf(f," mask=");ipprint(f,row[2]);fputc('\n',f);}free(p);}FreeLibrary(h);}
static void registry(FILE *f){const WCHAR *keys[]={L"Comm\\BTNIC1\\Parms\\TcpIp",L"Comm\\BTNIC\\Linkage",L"Comm\\BTNIC1",L"Comm\\SC2400USB1\\Parms\\TcpIp"};unsigned i;for(i=0;i<4;i++){HKEY h;LONG r=RegOpenKeyEx(HKEY_LOCAL_MACHINE,keys[i],0,KEY_READ,&h);unsigned j;for(j=0;keys[i][j];j++)fputc((char)keys[i][j],f);fprintf(f," open=%ld\n",(long)r);if(!r){DWORD k;for(k=0;k<64;k++){WCHAR name[128];BYTE data[1024];DWORD nl=128,sz=sizeof(data),type=0;r=RegEnumValue(h,k,name,&nl,NULL,&type,data,&sz);if(r==ERROR_NO_MORE_ITEMS)break;if(r){fprintf(f,"enum error=%ld\n",(long)r);continue;}for(j=0;j<nl;j++)fputc(name[j]<128?(char)name[j]:'?',f);fprintf(f," type=%lu value=",(unsigned long)type);if(type==REG_DWORD&&sz==4){DWORD v;memcpy(&v,data,4);fprintf(f,"%lu",(unsigned long)v);}else if(type==REG_SZ||type==REG_MULTI_SZ){for(j=0;j+1<sz;j+=2){unsigned v=data[j]|(data[j+1]<<8);fputc(v==0?'|':v<128?(char)v:'?',f);}}else fprintf(f,"%lu bytes",(unsigned long)sz);fputc('\n',f);}RegCloseKey(h);}}}
static void network(FILE *f){HMODULE h;WSADATA w;WSSTART start;WSCLEAN cleanup;SOCKFN sock;CONNFN conn;IOFN io;SELFN sel;OPTFN opt;SEND_FN sendfn;RECV_FN recvfn;CLOSE_FN closefn;ERR_FN err;DNS_FN dns;NAME_FN namefn;struct hostent *host;struct sockaddr_in a,local;SOCKET s;int rc,n,e=0;u_long nb=1;fd_set rd,wr,ex;struct timeval tv;char buf[1024];const char req[]="GET / HTTP/1.0\r\nHost: example.com\r\nConnection: close\r\n\r\n";iptable(f);registry(f);fflush(f);h=LoadLibrary(L"ws2.dll");if(!h)h=LoadLibrary(L"winsock.dll");if(!h){fprintf(f,"Winsock unavailable\n");return;}
#define RES(v,t,x) v=(t)GetProcAddress(h,L##x);if(!v){fprintf(f,"Missing %s\n",x);goto unload;}
RES(start,WSSTART,"WSAStartup");RES(cleanup,WSCLEAN,"WSACleanup");RES(sock,SOCKFN,"socket");RES(conn,CONNFN,"connect");RES(io,IOFN,"ioctlsocket");RES(sel,SELFN,"select");RES(opt,OPTFN,"getsockopt");RES(sendfn,SEND_FN,"send");RES(recvfn,RECV_FN,"recv");RES(closefn,CLOSE_FN,"closesocket");RES(err,ERR_FN,"WSAGetLastError");RES(dns,DNS_FN,"gethostbyname");RES(namefn,NAME_FN,"getsockname");
#undef RES
rc=start(MAKEWORD(1,1),&w);fprintf(f,"WSAStartup=%d\n",rc);if(rc)goto unload;
/* AF_BTH socket availability is not proof of IVT service discovery. */
s=sock(32,SOCK_STREAM,3);fprintf(f,"AF_BTH RFCOMM socket=%s error=%d\n",s==INVALID_SOCKET?"unavailable":"opened",s==INVALID_SOCKET?err():0);if(s!=INVALID_SOCKET)closefn(s);
fprintf(f,"DNS example.com starting\n");fflush(f);host=dns("example.com");if(!host||host->h_addrtype!=AF_INET||host->h_length!=4||!host->h_addr_list||!host->h_addr_list[0]){fprintf(f,"DNS failed error=%d\n",err());goto clean;}memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_port=0x5000;memcpy(&a.sin_addr,host->h_addr_list[0],4);fprintf(f,"DNS resolved=");ipprint(f,a.sin_addr.s_addr);fputc('\n',f);s=sock(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==INVALID_SOCKET){fprintf(f,"socket error=%d\n",err());goto clean;}if(io(s,FIONBIO,&nb)){fprintf(f,"nonblocking error=%d\n",err());goto close;}rc=conn(s,(struct sockaddr*)&a,sizeof(a));if(rc){e=err();if(e!=WSAEWOULDBLOCK&&e!=WSAEINPROGRESS){fprintf(f,"connect error=%d\n",e);goto close;}FD_ZERO(&wr);FD_ZERO(&ex);FD_SET(s,&wr);FD_SET(s,&ex);tv.tv_sec=10;tv.tv_usec=0;rc=sel(0,NULL,&wr,&ex,&tv);if(rc<=0){fprintf(f,"connect select=%d error=%d\n",rc,rc<0?err():0);goto close;}n=sizeof(e);if(opt(s,SOL_SOCKET,SO_ERROR,(char*)&e,&n)||e){fprintf(f,"connect SO_ERROR=%d\n",e);goto close;}}
n=sizeof(local);if(!namefn(s,(struct sockaddr*)&local,&n)){fprintf(f,"TCP local source=");ipprint(f,local.sin_addr.s_addr);fputc('\n',f);}rc=sendfn(s,req,sizeof(req)-1,0);if(rc!=(int)sizeof(req)-1){fprintf(f,"HTTP send incomplete=%d error=%d\n",rc,err());goto close;}FD_ZERO(&rd);FD_SET(s,&rd);tv.tv_sec=10;tv.tv_usec=0;rc=sel(0,&rd,NULL,NULL,&tv);if(rc<=0){fprintf(f,"HTTP wait=%d\n",rc);goto close;}rc=recvfn(s,buf,sizeof(buf)-1,0);if(rc>0){buf[rc]=0;fprintf(f,"HTTP received=%d bytes\n",rc);fwrite(buf,1,rc,f);fputc('\n',f);}else fprintf(f,"HTTP recv=%d error=%d\n",rc,err());
close:closefn(s);clean:cleanup();unload:FreeLibrary(h);}
int WINAPI WinMain(HINSTANCE a,HINSTANCE b,LPWSTR cmd,int show){DWORD start;unsigned seq,i;WCHAR p[MAX_PATH],suffix[32];FILE *f;char op[32];(void)a;(void)b;(void)show;if(!cmd||wcslen(cmd)!=32)return 2;for(i=0;i<32;i++)if(!((cmd[i]>=L'0'&&cmd[i]<=L'9')||(cmd[i]>=L'a'&&cmd[i]<=L'f')))return 2;wsprintf(base,L"\\Storage Card\\C710_NET1_%s",cmd);if(!marker(L".ready"))return 3;start=GetTickCount();for(seq=1;seq<=100 && GetTickCount()-start<300000;){wsprintf(suffix,L".%u.cmd",seq);path(p,suffix);f=_wfopen(p,L"rb");if(!f){Sleep(200);continue;}i=(unsigned)fread(op,1,sizeof(op)-1,f);fclose(f);op[i]=0;/* PC publishes a separate commit marker after closing command. */wsprintf(suffix,L".%u.go",seq);path(p,suffix);if(GetFileAttributes(p)==0xffffffffu){Sleep(200);continue;}wsprintf(suffix,L".%u.txt",seq);path(p,suffix);f=_wfopen(p,L"wb");if(!f)return 4;fprintf(f,"C710 NET1 seq=%u nonce=",seq);for(i=0;i<32;i++)fputc((char)cmd[i],f);fprintf(f,"\noperation=%s\n",op);if(!strcmp(op,"network"))network(f);else if(!strcmp(op,"wireless")){fprintf(f,"Waiting 25 seconds for USB disconnect\n");fflush(f);Sleep(25000);network(f);}else if(!strcmp(op,"stop"))fprintf(f,"Stopping\n");else fprintf(f,"Unsupported operation\n");if(ferror(f)){fclose(f);return 5;}if(fclose(f))return 5;wsprintf(suffix,L".%u.done",seq);if(!marker(suffix))return 6;if(!strcmp(op,"stop"))break;seq++;}marker(L".exit");return 0;}
