/* Standalone OpenStreetMap offline viewer for Mio C710 / Windows CE 4.2.
 * Separate from C710auto and C710_GPS. Map data: \Storage Card\Maps\brasov.c7m
 * Format and generator are documented in OFFLINE_MAP_README.md.
 */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SW 320
#define SH 240
#define MAP_PATH L"\\Storage Card\\Maps\\brasov.c7m"
#define MAX_MAP_BYTES (3u * 1024u * 1024u)
#define TIMER_GPS 1
#define MAP_TOP 26
#define MAP_BOTTOM 216

static HWND g_wnd;
static BYTE *g_map;
static DWORD g_map_size;
static int g_minlat, g_minlon, g_maxlat, g_maxlon;
static DWORD g_features;
static int g_cx = 32768, g_cy = 32768;
static int g_zoom = 1;
static int g_has_fix;
static int g_gpslat, g_gpslon;
static HANDLE g_port = INVALID_HANDLE_VALUE;
static char g_line[128];
static int g_line_n;
static WCHAR g_status[48] = L"Brasov map - GPS searching";
static int g_drag, g_sx, g_sy, g_startx, g_starty;

static unsigned short le16(const BYTE *p) { return (unsigned short)(p[0] | ((unsigned)p[1] << 8)); }
static unsigned long le32(const BYTE *p) { return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24); }
static int sle32(const BYTE *p) { return (int)le32(p); }

static BOOL load_map(void)
{
    HANDLE h;
    DWORD got = 0, size;
    BYTE header[25];
    h = CreateFile(MAP_PATH, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { lstrcpy(g_status, L"Map missing: see map instructions"); return FALSE; }
    size = GetFileSize(h, NULL);
    if (size < sizeof(header) || size > MAX_MAP_BYTES || !ReadFile(h, header, sizeof(header), &got, NULL) || got != sizeof(header) || memcmp(header, "C7MP", 4) || header[4] != 1) {
        CloseHandle(h); lstrcpy(g_status, L"Invalid map pack"); return FALSE;
    }
    g_map = (BYTE *)malloc(size);
    if (!g_map) { CloseHandle(h); lstrcpy(g_status, L"Not enough memory for map"); return FALSE; }
    SetFilePointer(h, 0, NULL, FILE_BEGIN);
    if (!ReadFile(h, g_map, size, &got, NULL) || got != size) {
        CloseHandle(h); free(g_map); g_map = NULL; lstrcpy(g_status, L"Map read failed"); return FALSE;
    }
    CloseHandle(h);
    g_map_size = size;
    g_minlat = sle32(g_map + 5); g_minlon = sle32(g_map + 9);
    g_maxlat = sle32(g_map + 13); g_maxlon = sle32(g_map + 17);
    g_features = le32(g_map + 21);
    if (g_minlat >= g_maxlat || g_minlon >= g_maxlon || g_features > 20000) {
        free(g_map); g_map = NULL; lstrcpy(g_status, L"Map header is invalid"); return FALSE;
    }
    lstrcpy(g_status, L"OSM map loaded - acquiring GPS");
    return TRUE;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static int map_x(int u) { int span = 65536 / g_zoom; return 160 + ((u - g_cx) * 292) / span; }
static int map_y(int v) { int span = 65536 / g_zoom; return 120 + ((v - g_cy) * 180) / span; }

static COLORREF feature_color(int type)
{
    switch (type) {
    case 1: return RGB(225, 210, 170);
    case 2: return RGB(155, 164, 174);
    case 3: return RGB(246, 190, 90);
    case 4: return RGB(76, 166, 218);
    case 5: return RGB(70, 145, 105);
    case 6: return RGB(108, 121, 142);
    default: return RGB(255, 232, 150);
    }
}
static int feature_width(int type)
{
    if (type == 1) return 3;
    if (type == 3 || type == 4) return 2;
    return 1;
}

static void draw_wide_text(HDC dc, int x, int y, int w, int h, const WCHAR *text)
{
    RECT r; r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    SetBkMode(dc, TRANSPARENT); DrawTextW(dc, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_map(HDC dc)
{
    BYTE *p;
    DWORD i;
    RECT r;
    HBRUSH bg;
    r.left = 0; r.top = MAP_TOP; r.right = SW; r.bottom = MAP_BOTTOM;
    bg = CreateSolidBrush(RGB(28, 43, 55)); FillRect(dc, &r, bg); DeleteObject(bg);
    if (!g_map) {
        SetTextColor(dc, RGB(255, 230, 170)); draw_wide_text(dc, 20, 75, 280, 45, L"Create a map pack on your PC, then copy it to your SD card.");
        return;
    }
    p = g_map + 25;
    for (i = 0; i < g_features; i++) {
        int type, n, name_n, j, x0, y0;
        char label[48];
        HPEN pen, oldpen;
        if ((DWORD)(p - g_map) + 4 > g_map_size) break;
        type = *p++; n = le16(p); p += 2; name_n = *p++;
        if (n < 1 || n > 512 || name_n > 47 || (DWORD)(p - g_map) + name_n + (DWORD)n * 4 > g_map_size) break;
        memcpy(label, p, name_n); label[name_n] = 0; p += name_n;
        pen = CreatePen(PS_SOLID, feature_width(type), feature_color(type)); oldpen = (HPEN)SelectObject(dc, pen);
        x0 = map_x(le16(p)); y0 = map_y(le16(p + 2)); p += 4;
        if (type == 7) {
            HBRUSH b = CreateSolidBrush(feature_color(type)); HBRUSH ob = (HBRUSH)SelectObject(dc, b);
            Ellipse(dc, x0 - 2, y0 - 2, x0 + 3, y0 + 3);
            SelectObject(dc, ob); DeleteObject(b);
        } else {
            MoveToEx(dc, x0, y0, NULL);
            for (j = 1; j < n; j++) { int x = map_x(le16(p)), y = map_y(le16(p + 2)); p += 4; LineTo(dc, x, y); }
        }
        SelectObject(dc, oldpen); DeleteObject(pen);
        if (name_n && g_zoom >= 2 && x0 > 4 && x0 < 290 && y0 > MAP_TOP + 4 && y0 < MAP_BOTTOM - 12) {
            WCHAR wlabel[48]; int k;
            for (k = 0; k < name_n; k++) wlabel[k] = (BYTE)label[k]; wlabel[name_n] = 0;
            SetTextColor(dc, RGB(245, 245, 230)); draw_wide_text(dc, x0 + 3, y0 - 10, 100, 16, wlabel);
        }
    }
    if (g_has_fix) {
        int u = (int)(((long long)(g_gpslon - g_minlon) * 65535) / (g_maxlon - g_minlon));
        int v = (int)(((long long)(g_maxlat - g_gpslat) * 65535) / (g_maxlat - g_minlat));
        int x = map_x(u), y = map_y(v);
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 80, 80)); HPEN old = (HPEN)SelectObject(dc, pen);
        HBRUSH b = CreateSolidBrush(RGB(255, 80, 80)); HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        Ellipse(dc, x - 5, y - 5, x + 6, y + 6);
        SelectObject(dc, ob); DeleteObject(b); SelectObject(dc, old); DeleteObject(pen);
    }
}

static double nmea_coord(const char *s, char hemi)
{
    double v = atof(s); int deg = (int)(v / 100.0); double out = deg + (v - deg * 100.0) / 60.0;
    if (hemi == 'S' || hemi == 'W') out = -out;
    return out;
}

static void parse_rmc(char *s)
{
    char *f[12], *p = s; int n = 0; double lat, lon;
    while (n < 12) { f[n++] = p; p = strchr(p, ','); if (!p) break; *p++ = 0; }
    if (n < 7 || !strstr(f[0], "RMC") || f[2][0] != 'A' || !f[3][0] || !f[5][0]) return;
    lat = nmea_coord(f[3], f[4][0]); lon = nmea_coord(f[5], f[6][0]);
    g_gpslat = (int)(lat * 10000000.0); g_gpslon = (int)(lon * 10000000.0); g_has_fix = 1;
    if (g_gpslat >= g_minlat && g_gpslat <= g_maxlat && g_gpslon >= g_minlon && g_gpslon <= g_maxlon)
        lstrcpy(g_status, L"GPS fix - inside map coverage");
    else lstrcpy(g_status, L"GPS fix - outside this map pack");
}

static void gps_poll(void)
{
    char b[256]; DWORD got = 0; DWORD i;
    if (g_port == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(g_port, b, sizeof(b), &got, NULL)) return;
    for (i = 0; i < got; i++) {
        char c = b[i];
        if (c == '$') { g_line_n = 0; g_line[g_line_n++] = c; }
        else if (c == '\r' || c == '\n') {
            if (g_line_n > 6) { g_line[g_line_n] = 0; parse_rmc(g_line); }
            g_line_n = 0;
        } else if (g_line_n > 0 && g_line_n < (int)sizeof(g_line) - 1) g_line[g_line_n++] = c;
    }
}

static void gps_open(void)
{
    static const int ports[] = {2, 1, 3, 4, 5, 6, 7};
    static const DWORD baud[] = {4800, 9600, 57600};
    int a, b;
    for (a = 0; a < 7 && g_port == INVALID_HANDLE_VALUE; a++) {
        WCHAR name[16]; wsprintf(name, L"COM%d:", ports[a]);
        HANDLE h = CreateFile(name, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        {
            COMMTIMEOUTS to; DCB d;
            memset(&to, 0, sizeof(to)); to.ReadIntervalTimeout = MAXDWORD; SetCommTimeouts(h, &to);
            memset(&d, 0, sizeof(d)); d.DCBlength = sizeof(d); GetCommState(h, &d);
            d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = ONESTOPBIT;
            for (b = 0; b < 3; b++) {
                char t[128]; DWORD n = 0;
                d.BaudRate = baud[b]; SetCommState(h, &d); PurgeComm(h, PURGE_RXCLEAR);
                Sleep(180);
                if (ReadFile(h, t, sizeof(t), &n, NULL) && n) {
                    if (memchr(t, '$', n)) { g_port = h; break; }
                }
            }
        }
        if (g_port == INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    if (g_port == INVALID_HANDLE_VALUE) lstrcpy(g_status, L"Map loaded - GPS not detected");
    else lstrcpy(g_status, L"GPS connected - waiting for fix");
}

static void render(HDC dc)
{
    RECT r; HBRUSH b;
    r.left = 0; r.top = 0; r.right = SW; r.bottom = SH;
    b = CreateSolidBrush(RGB(20, 28, 40)); FillRect(dc, &r, b); DeleteObject(b);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(240, 244, 250));
    draw_wide_text(dc, 6, 1, 140, 24, L"OFFLINE ATLAS");
    draw_wide_text(dc, 154, 1, 30, 24, g_zoom == 1 ? L"1x" : (g_zoom == 2 ? L"2x" : L"4x"));
    draw_map(dc);
    r.left = 0; r.top = MAP_BOTTOM; r.right = SW; r.bottom = SH;
    b = CreateSolidBrush(RGB(20, 28, 40)); FillRect(dc, &r, b); DeleteObject(b);
    SetTextColor(dc, RGB(185, 225, 205)); DrawTextW(dc, g_status, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(dc, RGB(190, 200, 215)); draw_wide_text(dc, 5, 218, 310, 20, L"Tap + / - to zoom; drag to pan; GPS recenters");
    SetTextColor(dc, RGB(180, 190, 200)); draw_wide_text(dc, 49, 1, 16, 24, L"+"); draw_wide_text(dc, 67, 1, 16, 24, L"-");
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps); render(dc); EndPaint(hwnd, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: if (wp == TIMER_GPS) { gps_poll(); InvalidateRect(hwnd, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: g_drag = 1; g_sx = (short)LOWORD(lp); g_sy = (short)HIWORD(lp); g_startx = g_cx; g_starty = g_cy; SetCapture(hwnd); return 0;
    case WM_MOUSEMOVE:
        if (g_drag && g_map) { int scale = 65536 / g_zoom; int dx = (short)LOWORD(lp) - g_sx, dy = (short)HIWORD(lp) - g_sy; g_cx = clampi(g_startx - dx * scale / 292, 0, 65535); g_cy = clampi(g_starty - dy * scale / 180, 0, 65535); InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    case WM_LBUTTONUP: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp); ReleaseCapture(); g_drag = 0;
        if (y < 24 && x >= 42 && x < 62) { if (g_zoom < 4) g_zoom *= 2; }
        else if (y < 24 && x >= 62 && x < 82) { if (g_zoom > 1) g_zoom /= 2; }
        else if (y < 24 && x >= 270) { if (g_has_fix) { g_cx = (int)(((long long)(g_gpslon - g_minlon) * 65535) / (g_maxlon - g_minlon)); g_cy = (int)(((long long)(g_maxlat - g_gpslat) * 65535) / (g_maxlat - g_minlat)); } }
        InvalidateRect(hwnd, NULL, FALSE); return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) DestroyWindow(hwnd); else if (wp == VK_ADD && g_zoom < 4) g_zoom *= 2; else if (wp == VK_SUBTRACT && g_zoom > 1) g_zoom /= 2; InvalidateRect(hwnd, NULL, FALSE); return 0;
    case WM_DESTROY: KillTimer(hwnd, TIMER_GPS); if (g_port != INVALID_HANDLE_VALUE) CloseHandle(g_port); if (g_map) free(g_map); PostQuitMessage(0); return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
{
    WNDCLASS wc; MSG msg; (void)prev; (void)cmd;
    memset(&wc, 0, sizeof(wc)); wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = L"C710OfflineAtlas"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc); g_wnd = CreateWindow(L"C710OfflineAtlas", L"Offline Atlas", WS_POPUP | WS_VISIBLE, 0, 0, SW, SH, NULL, NULL, inst, NULL);
    if (!g_wnd) return 1;
    load_map(); gps_open(); SetTimer(g_wnd, TIMER_GPS, 250, NULL); ShowWindow(g_wnd, show); UpdateWindow(g_wnd);
    while (GetMessage(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return (int)msg.wParam;
}
