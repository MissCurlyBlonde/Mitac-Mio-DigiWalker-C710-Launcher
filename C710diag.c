#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SCREEN_W           320
#define SCREEN_H           240

#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))
#define COL_BG_TOP         RGB565(13, 19, 31)
#define COL_BG_BOT         RGB565(22, 32, 48)
#define COL_CARD           RGB565(28, 40, 60)
#define COL_CARD_HI        RGB565(42, 58, 84)
#define COL_TEXT_MAIN      RGB(242, 246, 252)
#define COL_TEXT_DIM       RGB(145, 165, 190)
#define COL_CYAN           RGB(56, 189, 248)
#define COL_MINT           RGB(52, 211, 153)
#define COL_GOLD           RGB(251, 191, 36)

typedef struct {
    const wchar_t *name;
    double lat;
    double lon;
} CityEntry;

/* Offline city/town lookup table (centered around Romania & major European hubs) */
static const CityEntry g_cities[] = {
    { L"Sacele, Brasov",       45.6175, 25.6881 },
    { L"Brasov, Romania",      45.6580, 25.6012 },
    { L"Ghimbav, Brasov",      45.6633, 25.5061 },
    { L"Codlea, Brasov",       45.6975, 25.4439 },
    { L"Rasnov, Brasov",       45.5931, 25.4603 },
    { L"Predeal, Brasov",      45.5047, 25.5739 },
    { L"Zarnesti, Brasov",     45.5608, 25.3186 },
    { L"Fagaras, Brasov",      45.8447, 24.9742 },
    { L"Sfantu Gheorghe",      45.8636, 25.7875 },
    { L"Sinaia, Prahova",      45.3500, 25.5500 },
    { L"Ploiesti, Prahova",    44.9462, 26.0254 },
    { L"Bucharest, Romania",   44.4268, 26.1025 },
    { L"Sibiu, Romania",       45.7983, 24.1256 },
    { L"Sighisoara, Mures",    46.2197, 24.7964 },
    { L"Targu Mures, Romania", 46.5386, 24.5514 },
    { L"Cluj-Napoca, Romania", 46.7712, 23.6236 },
    { L"Timisoara, Romania",   45.7489, 21.2087 },
    { L"Iasi, Romania",        47.1585, 27.6014 },
    { L"Constanta, Romania",   44.1598, 28.6348 },
    { L"Craiova, Romania",     44.3302, 23.7949 },
    { L"Oradea, Romania",      47.0465, 21.9189 },
    { L"Budapest, Hungary",    47.4979, 19.0402 },
    { L"Vienna, Austria",      48.2082, 16.3738 },
    { L"Sofia, Bulgaria",      42.6977, 23.3219 }
};
#define NUM_CITIES (sizeof(g_cities) / sizeof(g_cities[0]))

typedef struct {
    int id;
    int x, y, w, h;
    const wchar_t *label;
    WORD topCol, botCol;
} PillButton;

enum { BTN_RETRY = 1, BTN_SAVE, BTN_EXIT };

static PillButton g_buttons[] = {
    { BTN_RETRY, 194, 10, 42, 22, L"SCAN", RGB565(14, 165, 233), RGB565(2, 132, 199) },
    { BTN_SAVE,  240, 10, 42, 22, L"SAVE", RGB565(16, 185, 129), RGB565(5, 150, 105) },
    { BTN_EXIT,  286, 10, 24, 22, L"X",    RGB565(239, 68, 68),  RGB565(185, 28, 28) }
};
#define NUM_BUTTONS (sizeof(g_buttons) / sizeof(g_buttons[0]))

static HDC     g_memDC      = NULL;
static HBITMAP g_hBitmap    = NULL;
static HBITMAP g_hOldBmp    = NULL;
static HFONT   g_hFontTitle = NULL;
static HFONT   g_hFontCity  = NULL;
static HFONT   g_hFontBody  = NULL;
static HFONT   g_hFontTiny  = NULL;
static HFONT   g_hOldFont   = NULL;
static WORD   *g_pPixels    = NULL;

static HANDLE  g_hGpsPort   = INVALID_HANDLE_VALUE;
static int     g_gpsPortNum = 0;
static DWORD   g_gpsBaud    = 0;
static DWORD   g_bytesRead  = 0;

static BOOL    g_hasFix     = FALSE;
static int     g_satInUse   = 0;
static int     g_satInView  = 0;
static int     g_satSnr[12] = { 0 };
static double  g_curLat     = 0.0;
static double  g_curLon     = 0.0;

static wchar_t g_cityText[48]   = L"Locating city...";
static wchar_t g_coordText[48]  = L"Waiting for satellite fix...";
static wchar_t g_timeText[40]   = L"--:--:-- UTC";
static wchar_t g_footerText[64] = L"Place device outdoors with clear sky view";

static char    g_nmeaLine[128];
static int     g_nmeaPos = 0;


static void UpdateNearestCity(double lat, double lon) {
    double bestDist = 999999.0;
    int bestIdx = 0;

    for (int i = 0; i < (int)NUM_CITIES; i++) {
        double dLat = (g_cities[i].lat - lat) * 111.132;
        double dLon = (g_cities[i].lon - lon) * 111.320 * cos(lat * 3.14159265 / 180.0);
        double distKm = sqrt(dLat * dLat + dLon * dLon);
        if (distKm < bestDist) {
            bestDist = distKm;
            bestIdx = i;
        }
    }

    int kmInt = (int)(bestDist + 0.5);
    if (kmInt <= 3) {
        wsprintfW(g_cityText, L"%s", g_cities[bestIdx].name);
    } else {
        wsprintfW(g_cityText, L"%s (~%d km)", g_cities[bestIdx].name, kmInt);
    }
}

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

static double ParseNmeaDeg(const char *raw, char hemi) {
    double val = atof(raw);
    int deg = (int)(val / 100.0);
    double mins = val - (deg * 100.0);
    double dec = deg + (mins / 60.0);
    if (hemi == 'S' || hemi == 'W') dec = -dec;
    return dec;
}

static void UpdateCoordString(double lat, char ns, double lon, char ew) {
    int latW = (int)fabs(lat), latF = (int)((fabs(lat) - latW) * 100000.0);
    int lonW = (int)fabs(lon), lonF = (int)((fabs(lon) - lonW) * 100000.0);
    wsprintfW(g_coordText, L"%d.%05d %c,  %d.%05d %c",
              latW, latF, ns ? ns : L'N', lonW, lonF, ew ? ew : L'E');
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
    char *f[22];
    int n = SplitCSV(line, f, 22);
    if (n < 4) return;

    if (strstr(f[0], "GGA") && n >= 8) {
        int fixQ = atoi(f[6]);
        g_satInUse = atoi(f[7]);
        if (fixQ > 0 && f[2][0] && f[4][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[2], f[3][0]);
            g_curLon = ParseNmeaDeg(f[4], f[5][0]);
            UpdateCoordString(g_curLat, f[3][0], g_curLon, f[5][0]);
            UpdateNearestCity(g_curLat, g_curLon);
            wsprintfW(g_footerText, L"COM%d: @ %lu baud  |  %lu KB received", g_gpsPortNum, g_gpsBaud, g_bytesRead / 1024);
        } else {
            g_hasFix = FALSE;
            wcscpy(g_cityText, L"Searching Sky...");
            wsprintfW(g_footerText, L"Receiver active on COM%d: - acquiring lock", g_gpsPortNum);
        }
    } else if (strstr(f[0], "GSV") && n >= 4) {
        int msgNum = atoi(f[2]);
        g_satInView = atoi(f[3]);
        if (msgNum == 1) memset(g_satSnr, 0, sizeof(g_satSnr));
        int baseIdx = (msgNum - 1) * 4;
        for (int s = 0; s < 4 && (baseIdx + s) < 12; s++) {
            int snrIdx = 7 + (s * 4);
            if (snrIdx < n && f[snrIdx][0]) {
                g_satSnr[baseIdx + s] = atoi(f[snrIdx]);
            }
        }
    } else if (strstr(f[0], "RMC") && n >= 10) {
        if (f[2][0] == 'A' && f[3][0] && f[5][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[3], f[4][0]);
            g_curLon = ParseNmeaDeg(f[5], f[6][0]);
            UpdateCoordString(g_curLat, f[4][0], g_curLon, f[6][0]);
            UpdateNearestCity(g_curLat, g_curLon);
        }
        if (strlen(f[1]) >= 6 && strlen(f[9]) >= 6) {
            int hh = (f[1][0]-'0')*10 + (f[1][1]-'0');
            int mm = (f[1][2]-'0')*10 + (f[1][3]-'0');
            int ss = (f[1][4]-'0')*10 + (f[1][5]-'0');
            int dd = (f[9][0]-'0')*10 + (f[9][1]-'0');
            int mo = (f[9][2]-'0')*10 + (f[9][3]-'0');
            int yy = 2000 + (f[9][4]-'0')*10 + (f[9][5]-'0');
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
    memset(g_satSnr, 0, sizeof(g_satSnr));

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
                    wcscpy(g_cityText, L"Searching Sky...");
                    wsprintfW(g_footerText, L"GPS found on COM%d: - waiting for satellites", g_gpsPortNum);
                    return;
                }
            }
        }
        CloseHandle(h);
    }

    wcscpy(g_cityText, L"No GPS Signal");
    wcscpy(g_footerText, L"Close other GPS apps and tap SCAN");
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
                  L"Mio C710 GPS Report\r\n"
                  L"Location: %s\r\n"
                  L"Coordinates: %s\r\n"
                  L"Date/Time: %s\r\n"
                  L"Satellites: %d locked / %d in view\r\n",
                  g_cityText, g_coordText, g_timeText, g_satInUse, g_satInView);
        char aOut[512];
        int len = WideCharToMultiByte(CP_ACP, 0, wOut, -1, aOut, sizeof(aOut), NULL, NULL);
        if (len > 1) {
            DWORD written = 0;
            WriteFile(hFile, aOut, (DWORD)(len - 1), &written, NULL);
        }
        CloseHandle(hFile);
        wcscpy(g_footerText, L"Saved -> Storage Card\\gps_test_result.txt");
    }
}

static WORD LerpRGB565(WORD c1, WORD c2, int num, int den) {
    int r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
    int r2 = (c2 >> 11) & 0x1F, g2 = (c2 >> 5) & 0x3F, b2 = c2 & 0x1F;
    int r = r1 + ((r2 - r1) * num) / den;
    int g = g1 + ((g2 - g1) * num) / den;
    int b = b1 + ((b2 - b1) * num) / den;
    return (WORD)((r << 11) | (g << 5) | b);
}

static void FB_GradRect(int x, int y, int w, int h, WORD topCol, WORD botCol) {
    if (!g_pPixels || w <= 0 || h <= 0) return;
    for (int row = 0; row < h; row++) {
        int py = y + row;
        if (py < 0 || py >= SCREEN_H) continue;
        WORD col = (h > 1) ? LerpRGB565(topCol, botCol, row, h - 1) : topCol;
        WORD *dst = g_pPixels + (py * SCREEN_W);
        for (int colIdx = x; colIdx < x + w; colIdx++) {
            if (colIdx >= 0 && colIdx < SCREEN_W) dst[colIdx] = col;
        }
    }
}

static void FB_RoundCard(int x, int y, int w, int h, WORD fill, WORD topHighlight) {
    FB_GradRect(x + 2, y, w - 4, 1, topHighlight, topHighlight);
    FB_GradRect(x + 1, y + 1, w - 2, 1, fill, fill);
    FB_GradRect(x, y + 2, w, h - 4, fill, fill);
    FB_GradRect(x + 1, y + h - 2, w - 2, 1, fill, fill);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, fill, fill);
}

static void FB_RoundGradPill(int x, int y, int w, int h, WORD cTop, WORD cBot) {
    FB_GradRect(x + 2, y, w - 4, 1, cTop, cTop);
    FB_GradRect(x + 1, y + 1, w - 2, h - 2, cTop, cBot);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, cBot, cBot);
}
static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;

    FB_GradRect(0, 0, SCREEN_W, SCREEN_H, COL_BG_TOP, COL_BG_BOT);

    WORD badgeTop = g_hasFix ? RGB565(16, 185, 129) : RGB565(245, 158, 11);
    WORD badgeBot = g_hasFix ? RGB565(5, 150, 105)  : RGB565(217, 119, 6);
    FB_RoundGradPill(10, 10, 96, 22, badgeTop, badgeBot);

    SelectObject(g_memDC, g_hFontTiny);
    RECT rcBadge = { 10, 10, 106, 32 };
    SetTextColor(g_memDC, RGB(255, 255, 255));
    DrawTextW(g_memDC, g_hasFix ? L"GPS LOCKED" : L"SEARCHING", -1, &rcBadge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    for (int i = 0; i < (int)NUM_BUTTONS; i++) {
        PillButton *b = &g_buttons[i];
        FB_RoundGradPill(b->x, b->y, b->w, b->h, b->topCol, b->botCol);
        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    FB_RoundCard(10, 40, 300, 94, COL_CARD, COL_CARD_HI);

    SelectObject(g_memDC, g_hFontTiny);
    RECT rcLbl = { 22, 46, 298, 60 };
    SetTextColor(g_memDC, COL_CYAN);
    DrawTextW(g_memDC, L"CURRENT LOCATION", -1, &rcLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_hFontCity);
    RECT rcCity = { 22, 60, 298, 88 };
    SetTextColor(g_memDC, COL_TEXT_MAIN);
    DrawTextW(g_memDC, g_cityText, -1, &rcCity, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_hFontBody);
    RECT rcCoord = { 22, 90, 298, 108 };
    SetTextColor(g_memDC, COL_TEXT_DIM);
    DrawTextW(g_memDC, g_coordText, -1, &rcCoord, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT rcTime = { 22, 110, 298, 128 };
    SetTextColor(g_memDC, COL_MINT);
    DrawTextW(g_memDC, g_timeText, -1, &rcTime, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    FB_RoundCard(10, 142, 300, 68, COL_CARD, COL_CARD_HI);

    SelectObject(g_memDC, g_hFontTiny);
    wchar_t satTitle[48];
    wsprintfW(satTitle, L"SATELLITE SIGNAL  (%d LOCKED / %d IN VIEW)", g_satInUse, g_satInView);
    RECT rcSatTitle = { 22, 148, 298, 162 };
    SetTextColor(g_memDC, COL_TEXT_DIM);
    DrawTextW(g_memDC, satTitle, -1, &rcSatTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    for (int s = 0; s < 12; s++) {
        int bx = 22 + (s * 23);
        int maxH = 36;
        int byBase = 202;
        FB_GradRect(bx, byBase - maxH, 16, maxH, RGB565(20, 29, 44), RGB565(20, 29, 44));

        int snr = g_satSnr[s];
        if (snr > 50) snr = 50;
        if (snr > 0) {
            int barH = (snr * maxH) / 50;
            if (barH < 3) barH = 3;
            WORD c1 = (snr >= 30) ? RGB565(52, 211, 153) : RGB565(56, 189, 248);
            WORD c2 = (snr >= 30) ? RGB565(16, 185, 129) : RGB565(2, 132, 199);
            FB_GradRect(bx, byBase - barH, 16, barH, c1, c2);
        }
    }

    SelectObject(g_memDC, g_hFontTiny);
    RECT rcFoot = { 12, 216, 308, 234 };
    SetTextColor(g_memDC, COL_GOLD);
    DrawTextW(g_memDC, g_footerText, -1, &rcFoot, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    BitBlt(hdcTarget, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
}

static HFONT MakeFont(int size, int weight) {
    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = size;
    lf.lfWeight = weight;
    wcscpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirectW(&lf);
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

    g_hFontTiny  = MakeFont(11, FW_BOLD);
    g_hFontBody  = MakeFont(13, FW_NORMAL);
    g_hFontTitle = MakeFont(15, FW_BOLD);
    g_hFontCity  = MakeFont(20, FW_BOLD);
    g_hOldFont   = (HFONT)SelectObject(g_memDC, g_hFontBody);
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
                PillButton *b = &g_buttons[i];
                if (tx >= b->x && tx <= (b->x + b->w) && ty >= b->y && ty <= (b->y + b->h)) {
                    if (b->id == BTN_RETRY) {
                        wcscpy(g_cityText, L"Scanning...");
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
                DeleteObject(g_hFontTiny);
                DeleteObject(g_hFontBody);
                DeleteObject(g_hFontTitle);
                DeleteObject(g_hFontCity);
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
    wc.lpszClassName = L"C710ModernGPS";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710ModernGPS", L"C710 GPS",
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
