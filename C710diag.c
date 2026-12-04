#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W           320
#define SCREEN_H           240

#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))
#define COL_BG             RGB565(18, 22, 28)
#define COL_PANEL          RGB565(28, 34, 44)
#define COL_BORDER         RGB565(55, 68, 88)
#define COL_ACCENT         RGB565(0, 180, 216)
#define COL_GREEN          RGB565(46, 204, 113)
#define COL_AMBER          RGB565(241, 196, 15)
#define COL_RED            RGB565(231, 76, 60)

typedef struct {
    int id;
    int x, y, w, h;
    const wchar_t *label;
    WORD color;
    BOOL pressed;
} TouchButton;

enum { BTN_RETRY = 1, BTN_SAVE, BTN_EXIT };

static TouchButton g_buttons[] = {
    { BTN_RETRY,   6,   6, 110, 30, L"RE-SCAN GPS", COL_ACCENT, FALSE },
    { BTN_SAVE,  122,   6, 110, 30, L"SAVE RESULT", COL_AMBER,  FALSE },
    { BTN_EXIT,  238,   6,  76, 30, L"EXIT",        COL_RED,    FALSE }
};
#define NUM_BUTTONS (sizeof(g_buttons) / sizeof(g_buttons[0]))

static HDC     g_memDC      = NULL;
static HBITMAP g_hBitmap    = NULL;
static HBITMAP g_hOldBmp    = NULL;
static HFONT   g_hFontSmall = NULL;
static HFONT   g_hFontBig   = NULL;
static HFONT   g_hOldFont   = NULL;
static WORD   *g_pPixels    = NULL;

static HANDLE  g_hGpsPort   = INVALID_HANDLE_VALUE;
static int     g_gpsPortNum = 0;
static DWORD   g_gpsBaud    = 0;
static DWORD   g_bytesRead  = 0;

static BOOL    g_hasFix     = FALSE;
static int     g_satInUse   = 0;
static int     g_satInView  = 0;
static wchar_t g_statusText[64] = L"Looking for GPS chip...";
static wchar_t g_latText[32]    = L"Waiting...";
static wchar_t g_lonText[32]    = L"Waiting...";
static wchar_t g_timeText[48]   = L"Waiting for signal...";
static wchar_t g_noteText[64]   = L"Take device outside with clear sky view";

static char    g_nmeaLine[128];
static int     g_nmeaPos = 0;

static void AddDaysToDate(int *y, int *m, int *d, int addDays) {
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    while (addDays > 0) {
        int dim = mdays[*m - 1];
        if (*m == 2 && ((*y % 4 == 0 && *y % 100 != 0) || (*y % 400 == 0))) dim = 29;
        (*d)++;
        if (*d > dim) {
            *d = 1;
            (*m)++;
            if (*m > 12) { *m = 1; (*y)++; }
        }
        addDays--;
    }
}

static void FormatCoord(const char *raw, char hemi, wchar_t *out, size_t outLen) {
    if (!raw || !raw[0]) return;
    double val = atof(raw);
    int deg = (int)(val / 100.0);
    double mins = val - (deg * 100.0);
    double dec = deg + (mins / 60.0);
    if (hemi == 'S' || hemi == 'W') dec = -dec;

    int whole = (int)dec;
    int frac = (int)(fabs(dec - whole) * 100000.0);
    _snwprintf(out, outLen - 1, L"%d.%05d %c", abs(whole), frac, hemi ? hemi : L' ');
    out[outLen - 1] = L'\0';
}

static int SplitCSV(char *line, char **fields, int maxFields) {
    int count = 0;
    fields[count++] = line;
    for (char *p = line; *p && count < maxFields; p++) {
        if (*p == ',') {
            *p = '\0';
            fields[count++] = p + 1;
        } else if (*p == '*') {
            *p = '\0';
            break;
        }
    }
    return count;
}

static void ParseNmeaSentence(char *line) {
    char *f[20];
    int n = SplitCSV(line, f, 20);
    if (n < 4) return;

    if (strstr(f[0], "GGA") && n >= 8) {
        int fixQ = atoi(f[6]);
        g_satInUse = atoi(f[7]);
        if (fixQ > 0) {
            g_hasFix = TRUE;
            wsprintfW(g_statusText, L"GPS LOCKED! (Working)");
            FormatCoord(f[2], f[3][0], g_latText, 32);
            FormatCoord(f[4], f[5][0], g_lonText, 32);
            wsprintfW(g_noteText, L"Connected to %d satellites!", g_satInUse);
        } else {
            g_hasFix = FALSE;
            wsprintfW(g_statusText, L"Searching for satellites...");
            wsprintfW(g_noteText, L"GPS chip OK - waiting for sky lock");
        }
    } else if (strstr(f[0], "GSV") && n >= 4) {
        g_satInView = atoi(f[3]);
    } else if (strstr(f[0], "RMC") && n >= 10) {
        if (f[2][0] == 'A') {
            g_hasFix = TRUE;
            wsprintfW(g_statusText, L"GPS LOCKED! (Working)");
            FormatCoord(f[3], f[4][0], g_latText, 32);
            FormatCoord(f[5], f[6][0], g_lonText, 32);
        }
        if (strlen(f[1]) >= 6 && strlen(f[9]) >= 6) {
            int hh = (f[1][0]-'0')*10 + (f[1][1]-'0');
            int mm = (f[1][2]-'0')*10 + (f[1][3]-'0');
            int ss = (f[1][4]-'0')*10 + (f[1][5]-'0');
            int dd = (f[9][0]-'0')*10 + (f[9][1]-'0');
            int mo = (f[9][2]-'0')*10 + (f[9][3]-'0');
            int yy = 2000 + (f[9][4]-'0')*10 + (f[9][5]-'0');
            /* Fix 20-year GPS clock rollover automatically */
            while (yy < 2025) AddDaysToDate(&yy, &mo, &dd, 7168);
            wsprintfW(g_timeText, L"%04d-%02d-%02d  %02d:%02d:%02d UTC", yy, mo, dd, hh, mm, ss);
        }
    }
}

static void CloseGpsPort(void) {
    if (g_hGpsPort != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hGpsPort);
        g_hGpsPort = INVALID_HANDLE_VALUE;
    }
}

static void AutoFindGps(void) {
    CloseGpsPort();
    g_bytesRead = 0;
    g_hasFix = FALSE;
    g_satInUse = 0;
    g_satInView = 0;

    /* Mio C710 GPS is normally COM2 at 4800 baud, check common options */
    static const int ports[] = { 2, 1, 3, 4, 5, 6, 7 };
    static const DWORD bauds[] = { 4800, 57600, 9600, 38400 };

    for (int p = 0; p < 7; p++) {
        wchar_t name[16];
        wsprintfW(name, L"COM%d:", ports[p]);
        HANDLE h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;

        COMMTIMEOUTS to = { MAXDWORD, 0, 0, 0, 0 };
        SetCommTimeouts(h, &to);

        for (int b = 0; b < 4; b++) {
            DCB dcb;
            memset(&dcb, 0, sizeof(dcb));
            dcb.DCBlength = sizeof(dcb);
            GetCommState(h, &dcb);
            dcb.BaudRate = bauds[b];
            dcb.ByteSize = 8;
            dcb.Parity   = NOPARITY;
            dcb.StopBits = ONESTOPBIT;
            SetCommState(h, &dcb);
            PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);

            Sleep(450);
            char buf[128];
            DWORD got = 0;
            if (ReadFile(h, buf, sizeof(buf) - 1, &got, NULL) && got > 0) {
                buf[got] = '\0';
                if (strchr(buf, '$') != NULL) {
                    g_hGpsPort = h;
                    g_gpsPortNum = ports[p];
                    g_gpsBaud = bauds[b];
                    g_bytesRead = got;
                    wsprintfW(g_statusText, L"GPS Chip Found (COM%d:)", g_gpsPortNum);
                    wsprintfW(g_noteText, L"Take outside & wait 2-5 mins for lock");
                    return;
                }
            }
        }
        CloseHandle(h);
    }

    wsprintfW(g_statusText, L"GPS Chip Not Responding");
    wsprintfW(g_noteText, L"Close any navigation apps & tap RE-SCAN");
}

static void PollGpsData(void) {
    if (g_hGpsPort == INVALID_HANDLE_VALUE) return;

    char buf[256];
    DWORD got = 0;
    if (ReadFile(g_hGpsPort, buf, sizeof(buf), &got, NULL) && got > 0) {
        g_bytesRead += got;
        for (DWORD i = 0; i < got; i++) {
            char c = buf[i];
            if (c == '$') {
                g_nmeaPos = 0;
                g_nmeaLine[g_nmeaPos++] = c;
            } else if (c == '\r' || c == '\n') {
                if (g_nmeaPos > 6) {
                    g_nmeaLine[g_nmeaPos] = '\0';
                    ParseNmeaSentence(g_nmeaLine);
                }
                g_nmeaPos = 0;
            } else if (g_nmeaPos > 0 && g_nmeaPos < 126) {
                g_nmeaLine[g_nmeaPos++] = c;
            }
        }
    }
}

static void SaveSimpleReport(void) {
    HANDLE hFile = CreateFileW(L"\\Storage Card\\gps_test_result.txt",
                               GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        hFile = CreateFileW(L"\\gps_test_result.txt",
                            GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (hFile != INVALID_HANDLE_VALUE) {
        wchar_t wOut[512];
        wsprintfW(wOut,
                  L"Mio C710 GPS Test Result\r\n"
                  L"Status: %s\r\n"
                  L"GPS Port: COM%d: (%lu baud)\r\n"
                  L"Satellites: %d connected / %d visible\r\n"
                  L"Latitude: %s\r\n"
                  L"Longitude: %s\r\n"
                  L"Date/Time: %s\r\n",
                  g_statusText, g_gpsPortNum, g_gpsBaud,
                  g_satInUse, g_satInView, g_latText, g_lonText, g_timeText);
        char aOut[512];
        int len = WideCharToMultiByte(CP_ACP, 0, wOut, -1, aOut, sizeof(aOut), NULL, NULL);
        if (len > 1) {
            DWORD written = 0;
            WriteFile(hFile, aOut, (DWORD)(len - 1), &written, NULL);
        }
        CloseHandle(hFile);
        wsprintfW(g_noteText, L"Saved to Storage Card\\gps_test_result.txt");
    }
}

static void FB_FillRect(int x, int y, int w, int h, WORD color) {
    if (!g_pPixels) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    for (int row = y; row < y + h; row++) {
        WORD *dst = g_pPixels + (row * SCREEN_W) + x;
        for (int col = 0; col < w; col++) dst[col] = color;
    }
}

static void FB_DrawRect(int x, int y, int w, int h, WORD color) {
    FB_FillRect(x, y, w, 1, color);
    FB_FillRect(x, y + h - 1, w, 1, color);
    FB_FillRect(x, y, 1, h, color);
    FB_FillRect(x + w - 1, y, 1, h, color);
}

static void DrawRow(int y, const wchar_t *label, const wchar_t *value, COLORREF valCol) {
    RECT rcL = { 14, y, 115, y + 22 };
    RECT rcV = { 118, y, 306, y + 22 };
    SetTextColor(g_memDC, RGB(160, 175, 195));
    DrawTextW(g_memDC, label, -1, &rcL, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(g_memDC, valCol);
    DrawTextW(g_memDC, value, -1, &rcV, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;

    FB_FillRect(0, 0, SCREEN_W, SCREEN_H, COL_BG);

    /* Top Buttons */
    SelectObject(g_memDC, g_hFontSmall);
    for (int i = 0; i < (int)NUM_BUTTONS; i++) {
        TouchButton *b = &g_buttons[i];
        FB_FillRect(b->x, b->y, b->w, b->h, b->color);
        FB_DrawRect(b->x, b->y, b->w, b->h, COL_BORDER);
        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        SetTextColor(g_memDC, (b->color == COL_AMBER) ? RGB(15, 15, 15) : RGB(255, 255, 255));
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* Big Status Banner */
    WORD bannerCol = g_hasFix ? COL_GREEN : (g_hGpsPort != INVALID_HANDLE_VALUE ? COL_AMBER : COL_RED);
    FB_FillRect(6, 42, 308, 36, bannerCol);
    FB_DrawRect(6, 42, 308, 36, COL_BORDER);
    SelectObject(g_memDC, g_hFontBig);
    RECT rcBanner = { 6, 42, 314, 78 };
    SetTextColor(g_memDC, g_hasFix ? RGB(255, 255, 255) : RGB(20, 20, 20));
    DrawTextW(g_memDC, g_statusText, -1, &rcBanner, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* Main Info Card */
    FB_FillRect(6, 84, 308, 124, COL_PANEL);
    FB_DrawRect(6, 84, 308, 124, COL_BORDER);
    SelectObject(g_memDC, g_hFontSmall);

    wchar_t satStr[48];
    wsprintfW(satStr, L"%d connected  (%d visible in sky)", g_satInUse, g_satInView);
    DrawRow(90,  L"Satellites:", satStr, g_satInUse > 0 ? RGB(46, 204, 113) : RGB(241, 196, 15));
    DrawRow(114, L"Latitude:",   g_latText,  RGB(255, 255, 255));
    DrawRow(138, L"Longitude:",  g_lonText,  RGB(255, 255, 255));
    DrawRow(162, L"GPS Clock:",  g_timeText, RGB(0, 210, 240));

    wchar_t sigStr[48];
    if (g_hGpsPort != INVALID_HANDLE_VALUE) {
        wsprintfW(sigStr, L"Active (COM%d:, %lu bytes received)", g_gpsPortNum, g_bytesRead);
    } else {
        wsprintfW(sigStr, L"Not connected");
    }
    DrawRow(184, L"GPS Chip:", sigStr, RGB(180, 195, 210));

    /* Bottom Tip Bar */
    FB_FillRect(6, 212, 308, 22, COL_PANEL);
    FB_DrawRect(6, 212, 308, 22, COL_BORDER);
    RECT rcNote = { 10, 212, 310, 234 };
    SetTextColor(g_memDC, RGB(241, 196, 15));
    DrawTextW(g_memDC, g_noteText, -1, &rcNote, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    BitBlt(hdcTarget, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
}

static void InitGraphics(HWND hwnd) {
    HDC hdcScreen = GetDC(hwnd);
    g_memDC = CreateCompatibleDC(hdcScreen);

    BYTE bmiBuf[sizeof(BITMAPINFOHEADER) + 3 * sizeof(DWORD)];
    memset(bmiBuf, 0, sizeof(bmiBuf));
    BITMAPINFO *pBmi = (BITMAPINFO *)bmiBuf;
    pBmi->bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    pBmi->bmiHeader.biWidth       = SCREEN_W;
    pBmi->bmiHeader.biHeight      = -SCREEN_H;
    pBmi->bmiHeader.biPlanes      = 1;
    pBmi->bmiHeader.biBitCount    = 16;
    pBmi->bmiHeader.biCompression = BI_BITFIELDS;

    DWORD *pMasks = (DWORD *)pBmi->bmiColors;
    pMasks[0] = 0xF800;
    pMasks[1] = 0x07E0;
    pMasks[2] = 0x001F;

    g_hBitmap = CreateDIBSection(g_memDC, pBmi, DIB_RGB_COLORS, (void **)&g_pPixels, NULL, 0);
    g_hOldBmp = (HBITMAP)SelectObject(g_memDC, g_hBitmap);
    SetBkMode(g_memDC, TRANSPARENT);

    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = 13;
    lf.lfWeight = FW_BOLD;
    wcscpy(lf.lfFaceName, L"Tahoma");
    g_hFontSmall = CreateFontIndirectW(&lf);

    lf.lfHeight = 18;
    g_hFontBig = CreateFontIndirectW(&lf);
    g_hOldFont = (HFONT)SelectObject(g_memDC, g_hFontSmall);
    ReleaseDC(hwnd, hdcScreen);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            InitGraphics(hwnd);
            SetTimer(hwnd, 1, 500, NULL);
            PostMessage(hwnd, WM_APP + 1, 0, 0);
            return 0;
        case WM_APP + 1:
            AutoFindGps();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_TIMER: {
            PollGpsData();
            HDC hdc = GetDC(hwnd);
            RenderFrame(hdc);
            ReleaseDC(hwnd, hdc);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int tx = LOWORD(lParam), ty = HIWORD(lParam);
            for (int i = 0; i < (int)NUM_BUTTONS; i++) {
                TouchButton *b = &g_buttons[i];
                if (tx >= b->x && tx <= (b->x + b->w) && ty >= b->y && ty <= (b->y + b->h)) {
                    if (b->id == BTN_RETRY) {
                        wsprintfW(g_statusText, L"Scanning for GPS chip...");
                        InvalidateRect(hwnd, NULL, FALSE);
                        UpdateWindow(hwnd);
                        AutoFindGps();
                    } else if (b->id == BTN_SAVE) {
                        SaveSimpleReport();
                    } else if (b->id == BTN_EXIT) {
                        PostQuitMessage(0);
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                }
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RenderFrame(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            CloseGpsPort();
            if (g_memDC) {
                SelectObject(g_memDC, g_hOldBmp);
                SelectObject(g_memDC, g_hOldFont);
                DeleteObject(g_hBitmap);
                DeleteObject(g_hFontSmall);
                DeleteObject(g_hFontBig);
                DeleteDC(g_memDC);
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = L"C710SimpleGPS";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710SimpleGPS", L"C710 GPS Check",
                              WS_POPUP | WS_VISIBLE, 0, 0, SCREEN_W, SCREEN_H,
                              NULL, NULL, hInstance, NULL);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

