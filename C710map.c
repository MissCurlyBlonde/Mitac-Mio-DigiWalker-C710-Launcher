/* Mio C710 offline vector atlas. Windows CE 4.2, ARM, 320x240, plain GDI. */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SW 320
#define SH 240
#define MAP_DIR L"\\Storage Card\\Maps"
#define MAX_MAP_BYTES (3u * 1024u * 1024u)
#define TIMER_GPS 1
#define TIMER_TOOLBAR 2
#define TOOLBAR_H 42
#define FOOTER_Y 218
#define PICK_ROWS 5
#define PICK_MAX 64

static HWND g_wnd;
static BYTE *g_map;
static DWORD g_map_size, g_features;
static int g_minlat, g_minlon, g_maxlat, g_maxlon;
static int g_cx = 32768, g_cy = 32768, g_zoom = 1;
static int g_has_fix, g_gpslat, g_gpslon;
static HANDLE g_port = INVALID_HANDLE_VALUE;
static char g_line[128];
static int g_line_n;
static WCHAR g_status[64] = L"Looking for maps...";
static WCHAR g_map_path[MAX_PATH] = L"";
static WCHAR g_map_name[48] = L"No map loaded";
static int g_toolbar = 1, g_picker = 0, g_pick_count = 0, g_pick_offset = 0;
static WCHAR g_pick_names[PICK_MAX][64];
static int g_drag, g_moved, g_sx, g_sy, g_startx, g_starty;

static unsigned short le16(const BYTE *p) { return (unsigned short)(p[0] | ((unsigned)p[1] << 8)); }
static unsigned long le32(const BYTE *p) { return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24); }
static int sle32(const BYTE *p) { return (int)le32(p); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int iabs(int v) { return v < 0 ? -v : v; }

static COLORREF mix(COLORREF a, COLORREF b, int n, int d)
{
    return RGB(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * n / d,
               GetGValue(a) + (GetGValue(b) - GetGValue(a)) * n / d,
               GetBValue(a) + (GetBValue(b) - GetBValue(a)) * n / d);
}
static void fill(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc; HBRUSH br = CreateSolidBrush(c);
    rc.left=l; rc.top=t; rc.right=r; rc.bottom=b;
    FillRect(dc, &rc, br); DeleteObject(br);
}
static void line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int width)
{
    HPEN p = CreatePen(PS_SOLID, width, c), old = (HPEN)SelectObject(dc, p);
    MoveToEx(dc, x1, y1, NULL); LineTo(dc, x2, y2);
    SelectObject(dc, old); DeleteObject(p);
}
static void text(HDC dc, const WCHAR *s, int l, int t, int r, int b, UINT flags, COLORREF c)
{
    RECT rc; rc.left=l; rc.top=t; rc.right=r; rc.bottom=b;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &rc, flags);
}
static void glass_panel(HDC dc, int l, int t, int r, int b)
{
    int y, h = b - t;
    /* A lightweight Aero-like tinted glass treatment, compatible with CE's GDI. */
    for (y=0; y<h; y++) fill(dc, l, t+y, r, t+y+1,
        mix(RGB(105,174,225), RGB(20,66,119), y, h > 1 ? h-1 : 1));
    fill(dc, l+2, t+1, r-2, t+3, RGB(188,226,250));
    line(dc,l,t,r-1,t,RGB(218,239,255),1); line(dc,l,b-1,r-1,b-1,RGB(13,49,93),1);
    line(dc,l,t,l,b-1,RGB(177,216,245),1); line(dc,r-1,t,r-1,b-1,RGB(13,49,93),1);
}
static void glass_button(HDC dc, int l, int t, int r, int b, const WCHAR *label, int hot)
{
    glass_panel(dc,l,t,r,b);
    if (hot) fill(dc,l+2,t+3,r-2,t+(b-t)/2,RGB(174,222,255));
    text(dc,label,l+1,t+2,r-1,b-1,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(255,255,255));
}

static int map_x(int u) { int span=65536/g_zoom; return 160 + ((u-g_cx)*292)/span; }
static int map_y(int v) { int span=65536/g_zoom; return 120 + ((v-g_cy)*180)/span; }
static COLORREF feature_color(int type)
{
    switch(type) {
    case 1:return RGB(238,216,168); case 2:return RGB(160,170,182);
    case 3:return RGB(246,190,90); case 4:return RGB(76,166,218);
    case 5:return RGB(70,145,105); case 6:return RGB(108,121,142);
    default:return RGB(255,232,150);
    }
}
static void free_map(void)
{
    if (g_map) { free(g_map); g_map=NULL; }
    g_map_size=0; g_features=0;
}
static BOOL load_map(const WCHAR *path)
{
    HANDLE h; DWORD got=0, size; BYTE header[25], *data;
    h=CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE) { lstrcpy(g_status,L"Cannot open map file"); return FALSE; }
    size=GetFileSize(h,NULL);
    if(size<sizeof(header)||size>MAX_MAP_BYTES||!ReadFile(h,header,sizeof(header),&got,NULL)||got!=sizeof(header)||memcmp(header,"C7MP",4)||header[4]!=1) {
        CloseHandle(h); lstrcpy(g_status,L"Invalid map pack"); return FALSE;
    }
    data=(BYTE*)malloc(size);
    if(!data) { CloseHandle(h); lstrcpy(g_status,L"Not enough memory"); return FALSE; }
    SetFilePointer(h,0,NULL,FILE_BEGIN);
    if(!ReadFile(h,data,size,&got,NULL)||got!=size) { CloseHandle(h); free(data); lstrcpy(g_status,L"Map read failed"); return FALSE; }
    CloseHandle(h);
    if(sle32(data+5)>=sle32(data+13)||sle32(data+9)>=sle32(data+17)||le32(data+21)>20000) {
        free(data); lstrcpy(g_status,L"Map header is invalid"); return FALSE;
    }
    free_map(); g_map=data; g_map_size=size;
    g_minlat=sle32(data+5); g_minlon=sle32(data+9); g_maxlat=sle32(data+13); g_maxlon=sle32(data+17); g_features=le32(data+21);
    lstrcpyn(g_map_path,path,MAX_PATH); lstrcpyn(g_map_name,path,48);
    { int i=lstrlen(g_map_name)-1; while(i>=0&&g_map_name[i]!=L'\\') i--; if(i>=0) lstrcpy(g_map_name,g_map_name+i+1); }
    g_cx=32768; g_cy=32768; g_zoom=1;
    lstrcpyn(g_status,g_map_name,64);
    return TRUE;
}

static void scan_maps(void)
{
    WIN32_FIND_DATA fd; HANDLE h; WCHAR pat[MAX_PATH];
    g_pick_count=0; wsprintf(pat,L"%s\\*.c7m",MAP_DIR);
    h=FindFirstFile(pat,&fd);
    if(h==INVALID_HANDLE_VALUE) return;
    do {
        if(!(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&g_pick_count<PICK_MAX)
            lstrcpyn(g_pick_names[g_pick_count++],fd.cFileName,64);
    } while(FindNextFile(h,&fd));
    FindClose(h);
}
static BOOL open_first_map(void)
{
    WCHAR path[MAX_PATH];
    scan_maps();
    if(g_pick_count<1) { lstrcpy(g_status,L"No .c7m maps in Storage Card\\Maps"); return FALSE; }
    wsprintf(path,L"%s\\%s",MAP_DIR,g_pick_names[0]);
    return load_map(path);
}

static void draw_map(HDC dc)
{
    BYTE *p; DWORD i;
    fill(dc,0,0,SW,FOOTER_Y,RGB(19,38,53));
    /* Quiet blue-green map canvas with subtle grid lines. */
    { int x,y; for(x=20;x<SW;x+=40) line(dc,x,0,x,FOOTER_Y,RGB(24,46,61),1); for(y=20;y<FOOTER_Y;y+=40) line(dc,0,y,SW,y,RGB(24,46,61),1); }
    if(!g_map) {
        text(dc,L"Offline Atlas",14,70,306,96,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(235,246,255));
        text(dc,L"Tap MAP above to choose a .c7m map file",10,102,310,132,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(184,216,239));
        text(dc,L"Place map files in \\Storage Card\\Maps",10,136,310,158,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(155,190,215));
        return;
    }
    p=g_map+25;
    for(i=0;i<g_features;i++) {
        int type,n,name_n,j,x0,y0; HPEN pen,oldpen; char label[48];
        if((DWORD)(p-g_map)+4>g_map_size) break;
        type=*p++; n=le16(p); p+=2; name_n=*p++;
        if(n<1||n>512||name_n>47||(DWORD)(p-g_map)+name_n+(DWORD)n*4>g_map_size) break;
        memcpy(label,p,name_n); label[name_n]=0; p+=name_n;
        pen=CreatePen(PS_SOLID,type==1?3:(type==3||type==4?2:1),feature_color(type)); oldpen=(HPEN)SelectObject(dc,pen);
        x0=map_x(le16(p)); y0=map_y(le16(p+2)); p+=4;
        if(type==7) { HBRUSH b=CreateSolidBrush(feature_color(type)),ob=(HBRUSH)SelectObject(dc,b); Ellipse(dc,x0-3,y0-3,x0+4,y0+4); SelectObject(dc,ob); DeleteObject(b); }
        else { MoveToEx(dc,x0,y0,NULL); for(j=1;j<n;j++){int x=map_x(le16(p)),y=map_y(le16(p+2));p+=4;LineTo(dc,x,y);} }
        SelectObject(dc,oldpen); DeleteObject(pen);
        if(name_n&&g_zoom>=2&&x0>2&&x0<285&&y0>8&&y0<FOOTER_Y-12) {
            WCHAR wlabel[48]; for(j=0;j<name_n;j++)wlabel[j]=(BYTE)label[j]; wlabel[name_n]=0;
            text(dc,wlabel,x0+3,y0-10,x0+108,y0+8,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS,RGB(240,246,250));
        }
    }
    if(g_has_fix) {
        int u=(int)(((long long)(g_gpslon-g_minlon)*65535)/(g_maxlon-g_minlon));
        int v=(int)(((long long)(g_maxlat-g_gpslat)*65535)/(g_maxlat-g_minlat));
        int x=map_x(u),y=map_y(v); HPEN pn=CreatePen(PS_SOLID,2,RGB(255,82,72)),op=(HPEN)SelectObject(dc,pn);
        HBRUSH br=CreateSolidBrush(RGB(255,82,72)),ob=(HBRUSH)SelectObject(dc,br);
        Ellipse(dc,x-6,y-6,x+7,y+7); SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(br); DeleteObject(pn);
        line(dc,x-10,y,x+10,y,RGB(255,255,255),1); line(dc,x,y-10,x,y+10,RGB(255,255,255),1);
    }
}

static double nmea_coord(const char *s,char hemi)
{
    double v=atof(s); int deg=(int)(v/100.0); double out=deg+(v-deg*100.0)/60.0;
    if(hemi=='S'||hemi=='W')out=-out; return out;
}
static void parse_rmc(char *s)
{
    char *f[12],*p=s; int n=0; double lat,lon;
    while(n<12){f[n++]=p;p=strchr(p,',');if(!p)break;*p++=0;}
    if(n<7||!strstr(f[0],"RMC")||f[2][0]!='A'||!f[3][0]||!f[5][0])return;
    lat=nmea_coord(f[3],f[4][0]);lon=nmea_coord(f[5],f[6][0]);
    g_gpslat=(int)(lat*10000000.0);g_gpslon=(int)(lon*10000000.0);g_has_fix=1;
    if(g_map&&g_gpslat>=g_minlat&&g_gpslat<=g_maxlat&&g_gpslon>=g_minlon&&g_gpslon<=g_maxlon) lstrcpy(g_status,L"GPS fix  |  inside map coverage");
    else lstrcpy(g_status,L"GPS fix  |  outside map coverage");
}
static void gps_poll(void)
{
    char b[256]; DWORD got=0,i;
    if(g_port==INVALID_HANDLE_VALUE)return;
    if(!ReadFile(g_port,b,sizeof(b),&got,NULL))return;
    for(i=0;i<got;i++) { char c=b[i];
        if(c=='$'){g_line_n=0;g_line[g_line_n++]=c;}
        else if(c=='\r'||c=='\n'){if(g_line_n>6){g_line[g_line_n]=0;parse_rmc(g_line);}g_line_n=0;}
        else if(g_line_n>0&&g_line_n<(int)sizeof(g_line)-1)g_line[g_line_n++]=c;
    }
}
static void gps_open(void)
{
    static const int ports[]={2,1,3,4,5,6,7}; static const DWORD baud[]={4800,9600,57600}; int a,b;
    for(a=0;a<7&&g_port==INVALID_HANDLE_VALUE;a++) {
        WCHAR name[16]; wsprintf(name,L"COM%d:",ports[a]);
        HANDLE h=CreateFile(name,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL); if(h==INVALID_HANDLE_VALUE)continue;
        { COMMTIMEOUTS to; DCB d; memset(&to,0,sizeof(to));to.ReadIntervalTimeout=MAXDWORD;SetCommTimeouts(h,&to);
          memset(&d,0,sizeof(d));d.DCBlength=sizeof(d);GetCommState(h,&d);d.ByteSize=8;d.Parity=NOPARITY;d.StopBits=ONESTOPBIT;
          for(b=0;b<3;b++){char t[128];DWORD n=0;d.BaudRate=baud[b];SetCommState(h,&d);PurgeComm(h,PURGE_RXCLEAR);Sleep(180);
              if(ReadFile(h,t,sizeof(t),&n,NULL)&&n&&memchr(t,'$',n)){g_port=h;break;}}
        }
        if(g_port==INVALID_HANDLE_VALUE)CloseHandle(h);
    }
    if(g_port==INVALID_HANDLE_VALUE&&!g_map)lstrcpy(g_status,L"No GPS receiver detected");
    else if(g_port==INVALID_HANDLE_VALUE&&g_map)lstrcpy(g_status,L"Map loaded  |  GPS not detected");
    else lstrcpy(g_status,L"GPS connected  |  waiting for fix");
}
static void center_gps(void)
{
    if(!g_has_fix||!g_map){lstrcpy(g_status,L"GPS position is not available");return;}
    g_cx=(int)(((long long)(g_gpslon-g_minlon)*65535)/(g_maxlon-g_minlon));
    g_cy=(int)(((long long)(g_maxlat-g_gpslat)*65535)/(g_maxlat-g_minlat));
    g_cx=clampi(g_cx,0,65535);g_cy=clampi(g_cy,0,65535);
}

static void draw_toolbar(HDC dc)
{
    /* Six roomy touch targets in a blue Aero-style glass strip. */
    glass_panel(dc,0,0,SW,TOOLBAR_H);
    glass_button(dc,4,5,56,37,L"MAP",0);
    glass_button(dc,59,5,99,37,L"−",0);
    glass_button(dc,102,5,142,37,L"+",0);
    glass_button(dc,145,5,196,37,L"GPS",0);
    glass_button(dc,199,5,255,37,L"MIN",0);
    glass_button(dc,258,5,316,37,L"EXIT",0);
}
static void draw_picker(HDC dc)
{
    int i,shown; WCHAR title[48],pg[24];
    fill(dc,0,0,SW,SH,RGB(14,32,49));
    glass_panel(dc,0,0,SW,36);
    text(dc,L"Choose offline map",8,3,SW-8,33,DT_LEFT|DT_VCENTER|DT_SINGLELINE,RGB(255,255,255));
    shown=g_pick_count-g_pick_offset;if(shown>PICK_ROWS)shown=PICK_ROWS;
    if(g_pick_count==0) text(dc,L"No .c7m files found in Storage Card\\Maps",12,64,308,105,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(220,232,244));
    for(i=0;i<shown;i++) {
        int y=43+i*32;
        glass_button(dc,8,y,312,y+28,g_pick_names[g_pick_offset+i],0);
    }
    glass_panel(dc,0,207,SW,SH);
    glass_button(dc,8,211,85,237,L"BACK",0);
    glass_button(dc,96,211,145,237,L"UP",0);
    wsprintf(pg,L"%d / %d",g_pick_count?g_pick_offset+1:0,g_pick_count?((g_pick_count+PICK_ROWS-1)/PICK_ROWS):0);
    text(dc,pg,148,211,207,237,DT_CENTER|DT_VCENTER|DT_SINGLELINE,RGB(255,255,255));
    glass_button(dc,214,211,312,237,L"DOWN",0);
}
static void render(HDC dc)
{
    draw_map(dc);
    fill(dc,0,FOOTER_Y,SW,SH,RGB(9,24,39));
    text(dc,g_status,5,FOOTER_Y+1,SW-5,SH-1,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS,RGB(205,230,248));
    if(g_toolbar&&!g_picker)draw_toolbar(dc);
    if(g_picker)draw_picker(dc);
}
static void toolbar_show(void)
{
    g_toolbar=1; KillTimer(g_wnd,TIMER_TOOLBAR); SetTimer(g_wnd,TIMER_TOOLBAR,3500,NULL); InvalidateRect(g_wnd,NULL,FALSE);
}
static void picker_open(void)
{
    scan_maps();g_pick_offset=0;g_picker=1;g_toolbar=0;KillTimer(g_wnd,TIMER_TOOLBAR);InvalidateRect(g_wnd,NULL,FALSE);
}
static void do_close(void)
{
    KillTimer(g_wnd,TIMER_GPS);KillTimer(g_wnd,TIMER_TOOLBAR);
    if(g_port!=INVALID_HANDLE_VALUE){CloseHandle(g_port);g_port=INVALID_HANDLE_VALUE;}
    free_map();DestroyWindow(g_wnd);
}
static void on_up(int x,int y)
{
    if(g_picker) {
        if(y>=43&&y<203) {
            int row=(y-43)/32,index=g_pick_offset+row;
            if((y-43)%32<28&&index<g_pick_count) { WCHAR p[MAX_PATH];wsprintf(p,L"%s\\%s",MAP_DIR,g_pick_names[index]);if(load_map(p))g_picker=0;InvalidateRect(g_wnd,NULL,FALSE); }
        } else if(y>=207) {
            if(x<88){g_picker=0;g_toolbar=1;toolbar_show();}
            else if(x<148){g_pick_offset-=PICK_ROWS;if(g_pick_offset<0)g_pick_offset=0;InvalidateRect(g_wnd,NULL,FALSE);}
            else if(x>=210){int max=g_pick_count-PICK_ROWS;if(max<0)max=0;g_pick_offset+=PICK_ROWS;if(g_pick_offset>max)g_pick_offset=max;InvalidateRect(g_wnd,NULL,FALSE);}
        }
        return;
    }
    if(g_toolbar&&y<TOOLBAR_H) {
        if(x<57)picker_open();
        else if(x<100){if(g_zoom>1)g_zoom/=2;toolbar_show();InvalidateRect(g_wnd,NULL,FALSE);}
        else if(x<143){if(g_zoom<4)g_zoom*=2;toolbar_show();InvalidateRect(g_wnd,NULL,FALSE);}
        else if(x<198){center_gps();toolbar_show();InvalidateRect(g_wnd,NULL,FALSE);}
        else if(x<257){ShowWindow(g_wnd,SW_MINIMIZE);}
        else do_close();
        return;
    }
    if(!g_toolbar&&y<TOOLBAR_H){toolbar_show();return;}
    if(g_moved){g_moved=0;return;}
    if(y>=FOOTER_Y)return;
    if(x<SW/3){if(g_zoom<4)g_zoom*=2;}
    else if(x>=2*SW/3){if(g_zoom>1)g_zoom/=2;}
    InvalidateRect(g_wnd,NULL,FALSE);
}
static LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
    switch(msg) {
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);render(dc);EndPaint(hwnd,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_LBUTTONDOWN:
        g_sx=x;g_sy=y;g_startx=g_cx;g_starty=g_cy;g_drag=1;g_moved=0;SetCapture(hwnd);return 0;
    case WM_MOUSEMOVE:
        if(g_drag&&!g_picker&&!g_toolbar&&g_map&&iabs(x-g_sx)+iabs(y-g_sy)>5){
            int scale=65536/g_zoom;g_moved=1;g_cx=clampi(g_startx-(x-g_sx)*scale/292,0,65535);g_cy=clampi(g_starty-(y-g_sy)*scale/180,0,65535);InvalidateRect(hwnd,NULL,FALSE);
        }
        return 0;
    case WM_LBUTTONUP:ReleaseCapture();g_drag=0;on_up(x,y);return 0;
    case WM_TIMER:
        if(wp==TIMER_GPS){gps_poll();InvalidateRect(hwnd,NULL,FALSE);}
        else if(wp==TIMER_TOOLBAR){KillTimer(hwnd,TIMER_TOOLBAR);g_toolbar=0;InvalidateRect(hwnd,NULL,FALSE);}
        return 0;
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE){if(g_picker){g_picker=0;g_toolbar=1;toolbar_show();}else do_close();}
        else if(wp==VK_ADD||wp==VK_UP){if(g_zoom<4)g_zoom*=2;InvalidateRect(hwnd,NULL,FALSE);}
        else if(wp==VK_SUBTRACT||wp==VK_DOWN){if(g_zoom>1)g_zoom/=2;InvalidateRect(hwnd,NULL,FALSE);}
        return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPWSTR cmd,int show)
{
    WNDCLASS wc;MSG msg;(void)prev;(void)cmd;
    memset(&wc,0,sizeof(wc));wc.lpfnWndProc=WndProc;wc.hInstance=inst;wc.lpszClassName=L"C710OfflineAtlas";wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);
    g_wnd=CreateWindow(L"C710OfflineAtlas",L"Offline Atlas",WS_POPUP|WS_VISIBLE|WS_MINIMIZEBOX,0,0,SW,SH,NULL,NULL,inst,NULL);
    if(!g_wnd)return 1;
    open_first_map();gps_open();
    ShowWindow(g_wnd,show);UpdateWindow(g_wnd);SetForegroundWindow(g_wnd);
    SetTimer(g_wnd,TIMER_GPS,250,NULL);SetTimer(g_wnd,TIMER_TOOLBAR,4500,NULL);
    while(GetMessage(&msg,NULL,0,0)){TranslateMessage(&msg);DispatchMessage(&msg);}
    if(g_port!=INVALID_HANDLE_VALUE)CloseHandle(g_port);free_map();
    return (int)msg.wParam;
}
