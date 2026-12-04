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
#define PI_F               3.14159265

#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

/* Obsidian, Champagne & Emerald Instrument Palette */
#define COL_BG_TOP         RGB565(9, 13, 21)
#define COL_BG_BOT         RGB565(17, 24, 38)
#define COL_CARD           RGB565(22, 31, 47)
#define COL_CARD_BORDER    RGB565(40, 54, 78)
#define COL_CARD_SHEEN     RGB565(66, 88, 122)

#define TXT_IVORY          RGB(246, 248, 252)
#define TXT_SLATE          RGB(142, 160, 186)
#define TXT_GOLD           RGB(235, 196, 118)
#define TXT_EMERALD        RGB(52, 211, 153)
#define TXT_ICE            RGB(56, 189, 248)

typedef struct {
    const wchar_t *name;
    double lat;
    double lon;
    int    elevM;
    int    kmFromBv;
} CorridorStop;

static const CorridorStop g_stops[] = {
    { L"Brasov",             45.6580, 25.6012,  600,   0 },
    { L"Sacele, Brasov",     45.6175, 25.6881,  655,   7 },
    { L"Darste, Brasov",     45.6135, 25.6385,  635,   6 },
    { L"Timisu de Jos",      45.5880, 25.6225,  720,  11 },
    { L"Timisu de Sus",      45.5458, 25.5892,  840,  18 },
    { L"Predeal",            45.5047, 25.5739, 1033,  25 },
    { L"Azuga",              45.4453, 25.5553,  930,  33 },
    { L"Busteni",            45.4117, 25.5369,  885,  37 },
    { L"Poiana Tapului",     45.3853, 25.5447,  855,  41 },
    { L"Sinaia",             45.3500, 25.5500,  800,  45 },
    { L"Posada",             45.2842, 25.6136,  640,  55 },
    { L"Comarnic",           45.2442, 25.6353,  560,  61 },
    { L"Breaza",             45.1872, 25.6622,  495,  69 },
    { L"Campina",            45.1281, 25.7383,  435,  78 },
    { L"Banesti, Prahova",   45.1014, 25.7611,  390,  82 },
    { L"Floresti, Prahova",  45.0253, 25.7989,  310,  92 },
    { L"Baicoi",             45.0453, 25.8658,  305,  94 },
    { L"Buda, Prahova",      44.9839, 25.9264,  215, 103 },
    { L"Ploiesti",           44.9462, 26.0254,  155, 111 },
    { L"Brazi, Prahova",     44.8475, 26.0144,  135, 122 },
    { L"Crivina, Prahova",   44.7836, 26.0256,  120, 130 },
    { L"Peris, Ilfov",       44.6833, 26.0167,  115, 141 },
    { L"Scrovistea",         44.6461, 26.0114,  112, 145 },
    { L"Buftea",             44.5633, 25.9489,  105, 152 },
    { L"Mogosoaia",          44.5289, 26.0006,   98, 157 },
    { L"Chitila",            44.5061, 25.9833,   95, 160 },
    { L"Otopeni",            44.5500, 26.0700,   96, 154 },
    { L"Baneasa, Bucuresti", 44.4925, 26.0811,   90, 161 },
    { L"Bucuresti",          44.4465, 26.0745,   85, 166 }
};
#define NUM_STOPS (sizeof(g_stops) / sizeof(g_stops[0]))
#define TOTAL_ROUTE_KM 166

typedef struct {
    int id;
    int x, y, w, h;
    const wchar_t *label;
    WORD topCol, botCol;
} PillBtn;

enum { BTN_PAGE = 1, BTN_SYNC, BTN_SCAN, BTN_SAVE, BTN_EXIT };

static PillBtn g_btns[] = {
    { BTN_PAGE,  90, 8, 76, 20, L"1/3 ROUTE >", RGB565(92, 68, 28),  RGB565(64, 46, 18) },
    { BTN_SYNC, 170, 8, 46, 20, L"SYNC",        RGB565(16, 94, 74),  RGB565(10, 64, 50) },
    { BTN_SCAN, 220, 8, 44, 20, L"SCAN",        RGB565(26, 62, 108), RGB565(18, 42, 76) },
    { BTN_SAVE, 268, 8, 22, 20, L"SV",          RGB565(48, 62, 86),  RGB565(32, 42, 60) },
    { BTN_EXIT, 294, 8, 20, 20, L"X",           RGB565(118, 30, 36), RGB565(82, 18, 24) }
};
#define NUM_BTNS (sizeof(g_btns) / sizeof(g_btns[0]))

static HDC     g_memDC      = NULL;
static HBITMAP g_hBitmap    = NULL;
static HBITMAP g_hOldBmp    = NULL;
static HFONT   g_fntMicro   = NULL;
static HFONT   g_fntBody    = NULL;
static HFONT   g_fntMetric  = NULL;
static HFONT   g_fntHero    = NULL;
static HFONT   g_hOldFont   = NULL;
static WORD   *g_pPixels    = NULL;

static int     g_activePage  = 0; /* 0 = Cockpit, 1 = Route Map, 2 = Gauges */
static int     g_touchStartX = -1;

static HANDLE  g_hGpsPort   = INVALID_HANDLE_VALUE;
static int     g_gpsPortNum = 0;
static DWORD   g_gpsBaud    = 0;
static DWORD   g_bytesRead  = 0;

static BOOL    g_hasFix     = FALSE;
static BOOL    g_hasValidTime = FALSE;
static SYSTEMTIME g_roSysTime;
static int     g_satInUse   = 0;
static int     g_satInView  = 0;
static int     g_satSnr[12] = { 0 };
static double  g_curLat     = 0.0;
static double  g_curLon     = 0.0;
static int     g_speedKmh   = 0;
static int     g_headingDeg = 0;
static int     g_altMeters  = 0;
static int     g_routeKm    = 0;

static wchar_t g_placeText[48]  = L"Acquiring Position...";
static wchar_t g_coordText[48]  = L"Waiting for satellite lock";
static wchar_t g_timeText[44]   = L"--:--:-- EET";
static wchar_t g_footText[64]   = L"Brasov <-> Bucuresti Cockpit";

static char    g_nmeaLine[128];
static int     g_nmeaPos = 0;


static int DaysInMonth(int y, int m) {
    static const int md[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return md[m - 1];
}

static void AddDays(int *y, int *m, int *d, int days) {
    while (days > 0) {
        (*d)++;
        if (*d > DaysInMonth(*y, *m)) {
            *d = 1;
            (*m)++;
            if (*m > 12) { *m = 1; (*y)++; }
        }
        days--;
    }
}

static int DayOfWeek(int y, int m, int d) {
    static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y/4 - y/100 + y/400 + t[m-1] + d) % 7;
}

static int LastSundayOfMonth(int y, int m) {
    int lastDay = DaysInMonth(y, m);
    return lastDay - DayOfWeek(y, m, lastDay);
}

static BOOL FormatRomanianTime(int *y, int *m, int *d, int *hh, int *mm, int *ss) {
    BOOL isSummer = FALSE;
    if (*m > 3 && *m < 10) {
        isSummer = TRUE;
    } else if (*m == 3) {
        int ls = LastSundayOfMonth(*y, 3);
        if (*d > ls || (*d == ls && *hh >= 1)) isSummer = TRUE;
    } else if (*m == 10) {
        int ls = LastSundayOfMonth(*y, 10);
        if (*d < ls || (*d == ls && *hh < 1)) isSummer = TRUE;
    }

    *hh += isSummer ? 3 : 2;
    if (*hh >= 24) {
        *hh -= 24;
        AddDays(y, m, d, 1);
    }
    return isSummer;
}

static void ActionSyncSystemClock(void) {
    if (!g_hasValidTime) {
        wcscpy(g_footText, L"Wait for GPS clock signal before syncing");
        return;
    }

    if (SetLocalTime(&g_roSysTime)) {
        /* Also update launcher_time.txt so C710auto remembers the synced date */
        HANDLE hFile = CreateFileW(L"\\Storage Card\\launcher_time.txt",
                                   GENERIC_WRITE, FILE_SHARE_READ, NULL,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile != INVALID_HANDLE_VALUE) {
            char buf[64];
            _snprintf(buf, sizeof(buf) - 1, "%04d-%02d-%02d %02d:%02d:%02d\r\n",
                      g_roSysTime.wYear, g_roSysTime.wMonth, g_roSysTime.wDay,
                      g_roSysTime.wHour, g_roSysTime.wMinute, g_roSysTime.wSecond);
            buf[sizeof(buf) - 1] = '\0';
            DWORD written = 0;
            WriteFile(hFile, buf, (DWORD)strlen(buf), &written, NULL);
            CloseHandle(hFile);
        }
        wsprintfW(g_footText, L"System clock synced: %02d:%02d:%02d!",
                  g_roSysTime.wHour, g_roSysTime.wMinute, g_roSysTime.wSecond);
    } else {
        wsprintfW(g_footText, L"Clock sync failed (Err %lu)", GetLastError());
    }
}

static void UpdateCorridorProgress(double lat, double lon) {
    double bestDist = 999999.0;
    int bestIdx = 0;

    for (int i = 0; i < (int)NUM_STOPS; i++) {
        double dLat = (g_stops[i].lat - lat) * 111.132;
        double dLon = (g_stops[i].lon - lon) * 111.320 * cos(lat * PI_F / 180.0);
        double d = sqrt(dLat * dLat + dLon * dLon);
        if (d < bestDist) {
            bestDist = d;
            bestIdx = i;
        }
    }

    g_routeKm = g_stops[bestIdx].kmFromBv;
    int km = (int)(bestDist + 0.5);
    if (km <= 3) {
        wsprintfW(g_placeText, L"%s", g_stops[bestIdx].name);
    } else {
        wsprintfW(g_placeText, L"%s (%d km)", g_stops[bestIdx].name, km);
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
    wsprintfW(g_coordText, L"%d.%05d %c   %d.%05d %c",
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

    if (strstr(f[0], "GGA") && n >= 10) {
        int fixQ = atoi(f[6]);
        g_satInUse = atoi(f[7]);
        if (f[9][0]) g_altMeters = (int)(atof(f[9]) + 0.5);

        if (fixQ > 0 && f[2][0] && f[4][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[2], f[3][0]);
            g_curLon = ParseNmeaDeg(f[4], f[5][0]);
            UpdateCoordString(g_curLat, f[3][0], g_curLon, f[5][0]);
            UpdateCorridorProgress(g_curLat, g_curLon);
            wsprintfW(g_footText, L"COM%d:  •  %lu baud  •  Swipe or tap page", g_gpsPortNum, g_gpsBaud);
        } else {
            g_hasFix = FALSE;
            wcscpy(g_placeText, L"Searching Sky...");
            wsprintfW(g_footText, L"Receiver active on COM%d:  •  Acquiring lock", g_gpsPortNum);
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
        if (f[7][0]) {
            double knots = atof(f[7]);
            g_speedKmh = (int)(knots * 1.852 + 0.5);
        }
        if (f[8][0]) {
            g_headingDeg = ((int)(atof(f[8]) + 0.5)) % 360;
        }
        if (f[2][0] == 'A' && f[3][0] && f[5][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[3], f[4][0]);
            g_curLon = ParseNmeaDeg(f[5], f[6][0]);
            UpdateCoordString(g_curLat, f[4][0], g_curLon, f[6][0]);
            UpdateCorridorProgress(g_curLat, g_curLon);
        }
        if (strlen(f[1]) >= 6 && strlen(f[9]) >= 6) {
            int hh = (f[1][0]-'0')*10 + (f[1][1]-'0');
            int mm = (f[1][2]-'0')*10 + (f[1][3]-'0');
            int ss = (f[1][4]-'0')*10 + (f[1][5]-'0');
            int dd = (f[9][0]-'0')*10 + (f[9][1]-'0');
            int mo = (f[9][2]-'0')*10 + (f[9][3]-'0');
            int yy = 2000 + (f[9][4]-'0')*10 + (f[9][5]-'0');
            while (yy < 2025) AddDays(&yy, &mo, &dd, 7168);
            BOOL summer = FormatRomanianTime(&yy, &mo, &dd, &hh, &mm, &ss);

            memset(&g_roSysTime, 0, sizeof(g_roSysTime));
            g_roSysTime.wYear   = (WORD)yy;
            g_roSysTime.wMonth  = (WORD)mo;
            g_roSysTime.wDay    = (WORD)dd;
            g_roSysTime.wHour   = (WORD)hh;
            g_roSysTime.wMinute = (WORD)mm;
            g_roSysTime.wSecond = (WORD)ss;
            g_hasValidTime = TRUE;

            wsprintfW(g_timeText, L"%04d-%02d-%02d   %02d:%02d:%02d %s",
                      yy, mo, dd, hh, mm, ss, summer ? L"EEST" : L"EET");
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
                    wcscpy(g_placeText, L"Searching Sky...");
                    wsprintfW(g_footText, L"GPS active on COM%d:  •  Waiting for lock", g_gpsPortNum);
                    return;
                }
            }
        }
        CloseHandle(h);
    }

    wcscpy(g_placeText, L"GPS Offline");
    wcscpy(g_footText, L"Close navigation apps & tap SCAN");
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

static void SaveReport(void) {
    HANDLE hFile = CreateFileW(L"\\Storage Card\\gps_corridor_log.txt",
                               GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        hFile = CreateFileW(L"\\gps_corridor_log.txt",
                            GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (hFile != INVALID_HANDLE_VALUE) {
        SetFilePointer(hFile, 0, NULL, FILE_END);
        wchar_t wOut[256];
        wsprintfW(wOut, L"[%s] %s | %s | %d km/h | %d m | Hdg:%d\r\n",
                  g_timeText, g_placeText, g_coordText,
                  g_speedKmh, g_altMeters, g_headingDeg);
        char aOut[256];
        int len = WideCharToMultiByte(CP_ACP, 0, wOut, -1, aOut, sizeof(aOut), NULL, NULL);
        if (len > 1) {
            DWORD written = 0;
            WriteFile(hFile, aOut, (DWORD)(len - 1), &written, NULL);
        }
        CloseHandle(hFile);
        wcscpy(g_footText, L"Logged -> Storage Card\\gps_corridor_log.txt");
    }
}

static WORD Lerp565(WORD c1, WORD c2, int num, int den) {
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
        WORD col = (h > 1) ? Lerp565(topCol, botCol, row, h - 1) : topCol;
        WORD *dst = g_pPixels + (py * SCREEN_W);
        for (int cx = x; cx < x + w; cx++) {
            if (cx >= 0 && cx < SCREEN_W) dst[cx] = col;
        }
    }
}

static void FB_SleekCard(int x, int y, int w, int h) {
    FB_GradRect(x + 2, y, w - 4, 1, COL_CARD_SHEEN, COL_CARD_SHEEN);
    FB_GradRect(x + 1, y + 1, w - 2, 1, COL_CARD, COL_CARD);
    FB_GradRect(x, y + 2, 1, h - 4, COL_CARD_BORDER, COL_CARD_BORDER);
    FB_GradRect(x + w - 1, y + 2, 1, h - 4, COL_CARD_BORDER, COL_CARD_BORDER);
    FB_GradRect(x + 1, y + 2, w - 2, h - 4, COL_CARD, COL_CARD);
    FB_GradRect(x + 1, y + h - 2, w - 2, 1, COL_CARD_BORDER, COL_CARD_BORDER);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, COL_CARD_BORDER, COL_CARD_BORDER);
}

static void FB_Pill(int x, int y, int w, int h, WORD cTop, WORD cBot) {
    FB_GradRect(x + 2, y, w - 4, 1, cTop, cTop);
    FB_GradRect(x + 1, y + 1, w - 2, h - 2, cTop, cBot);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, cBot, cBot);
}

static void FB_Circle(int cx, int cy, int r, WORD col) {
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= SCREEN_H) continue;
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) {
                int px = cx + dx;
                if (px >= 0 && px < SCREEN_W) g_pPixels[py * SCREEN_W + px] = col;
            }
        }
    }
}

static void FB_Ring(int cx, int cy, int rOuter, int rInner, WORD col) {
    int rO2 = rOuter * rOuter, rI2 = rInner * rInner;
    for (int dy = -rOuter; dy <= rOuter; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= SCREEN_H) continue;
        for (int dx = -rOuter; dx <= rOuter; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= rO2 && d2 >= rI2) {
                int px = cx + dx;
                if (px >= 0 && px < SCREEN_W) g_pPixels[py * SCREEN_W + px] = col;
            }
        }
    }
}

static void FB_ThickLine(int x0, int y0, int x1, int y1, int radius, WORD col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (radius <= 0) {
            if (x0 >= 0 && x0 < SCREEN_W && y0 >= 0 && y0 < SCREEN_H)
                g_pPixels[y0 * SCREEN_W + x0] = col;
        } else {
            FB_Circle(x0, y0, radius, col);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}


static void RenderHeader(void) {
    WORD bTop = g_hasFix ? RGB565(16, 130, 96)  : RGB565(160, 108, 24);
    WORD bBot = g_hasFix ? RGB565(10, 92, 68)   : RGB565(115, 74, 14);
    FB_Pill(8, 8, 78, 20, bTop, bBot);

    SelectObject(g_memDC, g_fntMicro);
    RECT rcStatus = { 8, 8, 86, 28 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, g_hasFix ? L"• LOCKED" : L"• SEARCH", -1, &rcStatus, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (g_activePage == 0) g_btns[0].label = L"1/3 ROUTE >";
    else if (g_activePage == 1) g_btns[0].label = L"2/3 DIALS >";
    else g_btns[0].label = L"3/3 MAIN >";

    for (int i = 0; i < (int)NUM_BTNS; i++) {
        PillBtn *b = &g_btns[i];
        FB_Pill(b->x, b->y, b->w, b->h, b->topCol, b->botCol);
        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void RenderPageCockpit(void) {
    FB_SleekCard(10, 34, 300, 82);

    SelectObject(g_memDC, g_fntMicro);
    RECT rcRouteLbl = { 22, 40, 298, 52 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"DN1 / M300 CORRIDOR  •  CURRENT STOP", -1, &rcRouteLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_fntHero);
    RECT rcCity = { 22, 53, 298, 80 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, g_placeText, -1, &rcCity, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_fntBody);
    RECT rcCoord = { 22, 81, 298, 96 };
    SetTextColor(g_memDC, TXT_SLATE);
    DrawTextW(g_memDC, g_coordText, -1, &rcCoord, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT rcTime = { 22, 96, 298, 111 };
    SetTextColor(g_memDC, TXT_EMERALD);
    DrawTextW(g_memDC, g_timeText, -1, &rcTime, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    wchar_t valBuf[24];
    FB_SleekCard(10, 122, 96, 44);
    SelectObject(g_memDC, g_fntMicro);
    RECT rcL1 = { 10, 126, 106, 138 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"SPEED", -1, &rcL1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d km/h", g_speedKmh);
    RECT rcV1 = { 10, 139, 106, 161 };
    SetTextColor(g_memDC, TXT_ICE);
    DrawTextW(g_memDC, valBuf, -1, &rcV1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    FB_SleekCard(112, 122, 96, 44);
    SelectObject(g_memDC, g_fntMicro);
    RECT rcL2 = { 112, 126, 208, 138 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"ALTITUDE", -1, &rcL2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d m", g_altMeters);
    RECT rcV2 = { 112, 139, 208, 161 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, valBuf, -1, &rcV2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    FB_SleekCard(214, 122, 96, 44);
    SelectObject(g_memDC, g_fntMicro);
    RECT rcL3 = { 214, 126, 310, 138 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"SATELLITES", -1, &rcL3, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d / %d", g_satInUse, g_satInView);
    RECT rcV3 = { 214, 139, 310, 161 };
    SetTextColor(g_memDC, TXT_EMERALD);
    DrawTextW(g_memDC, valBuf, -1, &rcV3, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    FB_SleekCard(10, 172, 300, 46);
    for (int s = 0; s < 12; s++) {
        int bx = 22 + (s * 23);
        int maxH = 30, byBase = 210;
        FB_GradRect(bx, byBase - maxH, 16, maxH, RGB565(16, 22, 34), RGB565(16, 22, 34));
        int snr = g_satSnr[s];
        if (snr > 50) snr = 50;
        if (snr > 0) {
            int barH = (snr * maxH) / 50;
            if (barH < 3) barH = 3;
            WORD c1 = (snr >= 30) ? RGB565(52, 211, 153) : RGB565(56, 189, 248);
            WORD c2 = (snr >= 30) ? RGB565(14, 140, 100) : RGB565(20, 110, 170);
            FB_GradRect(bx, byBase - barH, 16, barH, c1, c2);
        }
    }
}
static void RenderPageRoute(void) {
    FB_SleekCard(10, 34, 300, 48);
    SelectObject(g_memDC, g_fntMicro);
    RECT rcSub = { 22, 39, 298, 51 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"CARPATHIAN CORRIDOR ELEVATION & PROGRESS", -1, &rcSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_fntMetric);
    RECT rcNow = { 22, 52, 298, 76 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, g_placeText, -1, &rcNow, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    FB_SleekCard(10, 88, 300, 130);
    int trackX = 24, trackW = 272, baseLineY = 176;

    for (int px = 0; px < trackW; px++) {
        int km = (px * TOTAL_ROUTE_KM) / trackW;
        int elev = 85;
        if (km <= 25) elev = 600 + ((1033 - 600) * km) / 25;
        else if (km <= 61) elev = 1033 - ((1033 - 560) * (km - 25)) / 36;
        else if (km <= 111) elev = 560 - ((560 - 155) * (km - 61)) / 50;
        else elev = 155 - ((155 - 85) * (km - 111)) / 55;

        int barH = (elev * 58) / 1100;
        if (barH < 4) barH = 4;
        WORD mTop = (km <= g_routeKm) ? RGB565(28, 110, 96) : RGB565(36, 52, 78);
        WORD mBot = RGB565(22, 31, 47);
        FB_GradRect(trackX + px, baseLineY - barH, 1, barH, mTop, mBot);

        if (elev > 820) {
            int snowH = ((elev - 820) * 14) / 220;
            if (snowH > 0) FB_GradRect(trackX + px, baseLineY - barH, 1, snowH, RGB565(220, 236, 250), mTop);
        }
    }

    FB_GradRect(trackX, baseLineY, trackW, 4, RGB565(42, 56, 80), RGB565(42, 56, 80));
    int progW = (g_routeKm * trackW) / TOTAL_ROUTE_KM;
    if (progW > trackW) progW = trackW;
    if (progW > 0) FB_GradRect(trackX, baseLineY, progW, 4, RGB565(52, 211, 153), RGB565(56, 189, 248));

    static const int keyKm[] = { 0, 25, 45, 111, 166 };
    static const wchar_t *keyNames[] = { L"BV", L"PRE", L"SIN", L"PL", L"B" };
    SelectObject(g_memDC, g_fntMicro);

    for (int k = 0; k < 5; k++) {
        int kx = trackX + (keyKm[k] * trackW) / TOTAL_ROUTE_KM;
        WORD dotCol = (keyKm[k] <= g_routeKm) ? RGB565(52, 211, 153) : RGB565(120, 140, 170);
        FB_Circle(kx, baseLineY + 2, 4, dotCol);
        RECT rcK = { kx - 16, baseLineY + 8, kx + 16, baseLineY + 21 };
        SetTextColor(g_memDC, (keyKm[k] <= g_routeKm) ? TXT_EMERALD : TXT_SLATE);
        DrawTextW(g_memDC, keyNames[k], -1, &rcK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    int curX = trackX + progW;
    FB_Circle(curX, baseLineY + 2, 7, RGB565(235, 196, 118));
    FB_Circle(curX, baseLineY + 2, 3, RGB565(255, 255, 255));

    wchar_t distStr[64];
    int toBuc = TOTAL_ROUTE_KM - g_routeKm;
    if (toBuc < 0) toBuc = 0;
    wsprintfW(distStr, L"Brasov: %d km   •   Bucuresti: %d km", g_routeKm, toBuc);
    RECT rcDist = { 18, 198, 302, 214 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, distStr, -1, &rcDist, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void RenderPageGauges(void) {
    FB_SleekCard(10, 34, 146, 184);
    SelectObject(g_memDC, g_fntMicro);
    RECT rcSpTitle = { 10, 40, 156, 54 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"SPEEDOMETER", -1, &rcSpTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int scx = 83, scy = 124;
    FB_Ring(scx, scy, 54, 50, RGB565(45, 62, 90));
    for (int a = -210; a <= 30; a += 30) {
        double rad = a * PI_F / 180.0;
        int x1 = scx + (int)(42 * cos(rad)), y1 = scy + (int)(42 * sin(rad));
        int x2 = scx + (int)(50 * cos(rad)), y2 = scy + (int)(50 * sin(rad));
        FB_ThickLine(x1, y1, x2, y2, 0, (a >= -30) ? RGB565(239, 68, 68) : RGB565(142, 160, 186));
    }
    int spdClamped = g_speedKmh > 160 ? 160 : g_speedKmh;
    double spdAngle = (-210.0 + (spdClamped * 240.0) / 160.0) * PI_F / 180.0;
    FB_ThickLine(scx, scy, scx + (int)(44 * cos(spdAngle)), scy + (int)(44 * sin(spdAngle)), 1, RGB565(56, 189, 248));
    FB_Circle(scx, scy, 6, RGB565(235, 196, 118));

    wchar_t buf[24];
    SelectObject(g_memDC, g_fntHero);
    wsprintfW(buf, L"%d", g_speedKmh);
    RECT rcSpVal = { 10, 164, 156, 188 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, buf, -1, &rcSpVal, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_fntMicro);
    RECT rcSpUnit = { 10, 188, 156, 202 };
    SetTextColor(g_memDC, TXT_ICE);
    DrawTextW(g_memDC, L"KM / H", -1, &rcSpUnit, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    FB_SleekCard(164, 34, 146, 184);
    RECT rcCpTitle = { 164, 40, 310, 54 };
    SetTextColor(g_memDC, TXT_GOLD);
    DrawTextW(g_memDC, L"COMPASS HEADING", -1, &rcCpTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int ccx = 237, ccy = 124;
    FB_Ring(ccx, ccy, 54, 50, RGB565(45, 62, 90));
    for (int d = 0; d < 360; d += 30) {
        double rad = (d - 90) * PI_F / 180.0;
        int rIn = (d % 90 == 0) ? 40 : 45;
        FB_ThickLine(ccx + (int)(rIn * cos(rad)), ccy + (int)(rIn * sin(rad)),
                     ccx + (int)(50 * cos(rad)), ccy + (int)(50 * sin(rad)),
                     0, (d == 0) ? RGB565(239, 68, 68) : RGB565(142, 160, 186));
    }
    RECT rcN = { ccx - 10, ccy - 40, ccx + 10, ccy - 28 };
    SetTextColor(g_memDC, RGB(248, 113, 113));
    DrawTextW(g_memDC, L"N", -1, &rcN, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    double hdgRad = (g_headingDeg - 90) * PI_F / 180.0;
    FB_ThickLine(ccx, ccy, ccx - (int)(32 * cos(hdgRad)), ccy - (int)(32 * sin(hdgRad)), 1, RGB565(100, 116, 139));
    FB_ThickLine(ccx, ccy, ccx + (int)(38 * cos(hdgRad)), ccy + (int)(38 * sin(hdgRad)), 1, RGB565(52, 211, 153));
    FB_Circle(ccx, ccy, 6, RGB565(235, 196, 118));

    SelectObject(g_memDC, g_fntHero);
    wsprintfW(buf, L"%d deg", g_headingDeg);
    RECT rcHdVal = { 164, 164, 310, 188 };
    SetTextColor(g_memDC, TXT_IVORY);
    DrawTextW(g_memDC, buf, -1, &rcHdVal, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(g_memDC, g_fntMicro);
    RECT rcHdSub = { 164, 188, 310, 202 };
    SetTextColor(g_memDC, TXT_EMERALD);
    DrawTextW(g_memDC, L"TRUE COURSE", -1, &rcHdSub, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;

    FB_GradRect(0, 0, SCREEN_W, SCREEN_H, COL_BG_TOP, COL_BG_BOT);
    RenderHeader();

    if (g_activePage == 0) RenderPageCockpit();
    else if (g_activePage == 1) RenderPageRoute();
    else RenderPageGauges();

    SelectObject(g_memDC, g_fntMicro);
    RECT rcFoot = { 10, 221, 310, 236 };
    SetTextColor(g_memDC, TXT_SLATE);
    DrawTextW(g_memDC, g_footText, -1, &rcFoot, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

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

    g_fntMicro  = MakeFont(10, FW_BOLD);
    g_fntBody   = MakeFont(12, FW_NORMAL);
    g_fntMetric = MakeFont(15, FW_BOLD);
    g_fntHero   = MakeFont(20, FW_BOLD);
    g_hOldFont  = (HFONT)SelectObject(g_memDC, g_fntBody);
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
            g_touchStartX = tx;
            SetCapture(hwnd);

            for (int i = 0; i < (int)NUM_BTNS; i++) {
                PillBtn *b = &g_btns[i];
                if (tx >= b->x && tx <= (b->x + b->w) && ty >= b->y && ty <= (b->y + b->h)) {
                    g_touchStartX = -1;
                    ReleaseCapture();
                    if (b->id == BTN_PAGE) {
                        g_activePage = (g_activePage + 1) % 3;
                    } else if (b->id == BTN_SYNC) {
                        ActionSyncSystemClock();
                    } else if (b->id == BTN_SCAN) {
                        wcscpy(g_placeText, L"Scanning...");
                        InvalidateRect(hwnd, NULL, FALSE);
                        UpdateWindow(hwnd);
                        AutoFindGps();
                    } else if (b->id == BTN_SAVE) {
                        SaveReport();
                    } else if (b->id == BTN_EXIT) {
                        PostQuitMessage(0);
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int tx = LOWORD(lParam);
            ReleaseCapture();
            if (g_touchStartX >= 0) {
                int dx = tx - g_touchStartX;
                if (dx < -35) {
                    g_activePage = (g_activePage + 1) % 3;
                    InvalidateRect(hwnd, NULL, FALSE);
                } else if (dx > 35) {
                    g_activePage = (g_activePage + 2) % 3;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                g_touchStartX = -1;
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
                DeleteObject(g_fntMicro);
                DeleteObject(g_fntBody);
                DeleteObject(g_fntMetric);
                DeleteObject(g_fntHero);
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
    wc.lpszClassName = L"C710LuxuryCockpit";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710LuxuryCockpit", L"C710 Cockpit",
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
