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

typedef struct {
    WORD bgTop, bgBot;
    WORD cardFill, cardBorder, cardSheen;
    COLORREF txtPrimary, txtSecondary, txtAccent, txtGood, txtSpeed;
} UiTheme;

/* 0 = Night (Eye-Care Dark), 1 = Golden Hour (Dawn/Dusk), 2 = Daylight (High-Contrast Sun) */
static const UiTheme g_themes[3] = {
    { /* NIGHT */
        RGB565(9, 13, 21),    RGB565(16, 23, 36),
        RGB565(22, 31, 48),   RGB565(42, 58, 84),   RGB565(68, 92, 130),
        RGB(244, 247, 252),   RGB(154, 172, 198),   RGB(240, 200, 118),
        RGB(56, 220, 160),    RGB(64, 198, 255)
    },
    { /* GOLDEN HOUR */
        RGB565(26, 20, 44),   RGB565(58, 34, 56),
        RGB565(42, 32, 62),   RGB565(96, 68, 98),   RGB565(150, 102, 116),
        RGB(255, 248, 238),   RGB(224, 196, 184),   RGB(255, 198, 92),
        RGB(94, 234, 178),    RGB(110, 212, 255)
    },
    { /* DAYLIGHT (SUNLIGHT LEGIBLE) */
        RGB565(222, 234, 246), RGB565(202, 218, 236),
        RGB565(250, 252, 255), RGB565(168, 188, 212), RGB565(255, 255, 255),
        RGB(16, 26, 44),       RGB(72, 90, 116),      RGB(180, 96, 12),
        RGB(12, 134, 88),      RGB(10, 104, 184)
    }
};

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

enum { BTN_PAGE = 1, BTN_SYNC, BTN_SCAN, BTN_EXIT };

static PillBtn g_btns[] = {
    { BTN_PAGE,  90, 6, 86, 24, L"1/2 ROUTE", RGB565(96, 70, 28),  RGB565(66, 48, 18) },
    { BTN_SYNC, 180, 6, 54, 24, L"SYNC",      RGB565(16, 98, 76),  RGB565(10, 66, 52) },
    { BTN_SCAN, 238, 6, 52, 24, L"SCAN",      RGB565(26, 64, 112), RGB565(18, 44, 78) },
    { BTN_EXIT, 294, 6, 20, 24, L"X",         RGB565(124, 32, 38), RGB565(86, 20, 26) }
};
#define NUM_BTNS (sizeof(g_btns) / sizeof(g_btns[0]))

static HDC     g_memDC      = NULL;
static HBITMAP g_hBitmap    = NULL;
static HBITMAP g_hOldBmp    = NULL;
static HFONT   g_fntSmall   = NULL;
static HFONT   g_fntBody    = NULL;
static HFONT   g_fntMetric  = NULL;
static HFONT   g_fntHero    = NULL;
static HFONT   g_hOldFont   = NULL;
static WORD   *g_pPixels    = NULL;

static int     g_activePage  = 0;
static int     g_touchStartX = -1;

static HANDLE  g_hGpsPort   = INVALID_HANDLE_VALUE;
static int     g_gpsPortNum = 0;
static DWORD   g_gpsBaud    = 0;

static BOOL    g_hasFix       = FALSE;
static BOOL    g_hasValidTime = FALSE;
static BOOL    g_autoSynced   = FALSE;
static BOOL    g_isSummerTime = FALSE;
static SYSTEMTIME g_roSysTime;

static int     g_sunriseMin = 450;  /* Default 07:30 */
static int     g_sunsetMin  = 1000; /* Default 16:40 */
static int     g_curHour    = 12;
static int     g_themeMode  = 0;    /* 0=Night, 1=Golden, 2=Day */

static int     g_satInUse   = 0;
static int     g_satInView  = 0;
static int     g_fixDim     = 1;
static double  g_hdop       = 0.0;
static double  g_curLat     = 45.646;
static double  g_curLon     = 25.627;
static double  g_prevLat    = 0.0;
static double  g_prevLon    = 0.0;
static double  g_tripKm     = 0.0;
static int     g_speedKmh   = 0;
static int     g_altMeters  = 0;
static int     g_routeKm    = 0;

static wchar_t g_placeText[48]  = L"Searching Sky...";
static wchar_t g_coordText[48]  = L"Waiting for satellite lock";
static wchar_t g_timeText[44]   = L"--:--:-- EET";
static wchar_t g_sunText[48]    = L"Rise --:--  |  Set --:--";
static wchar_t g_footText[64]   = L"Brasov - Bucuresti Solar GPS";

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

static int DayOfYear(int y, int m, int d) {
    int doy = d;
    for (int i = 1; i < m; i++) doy += DaysInMonth(y, i);
    return doy;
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

static void UpdateSolarTheme(int hh, int mm) {
    g_curHour = hh % 24;
    int nowMin = g_curHour * 60 + mm;

    if (abs(nowMin - g_sunriseMin) <= 45 || abs(nowMin - g_sunsetMin) <= 45) {
        g_themeMode = 1; /* Golden Hour (Dawn / Dusk) */
    } else if (nowMin > g_sunriseMin + 45 && nowMin < g_sunsetMin - 45) {
        g_themeMode = 2; /* Bright Daylight */
    } else {
        g_themeMode = 0; /* Night Eye-Care */
    }
}

static void ComputeSunTimes(double lat, double lon, int y, int m, int d, BOOL summer) {
    int doy = DayOfYear(y, m, d);
    double gamma = (2.0 * PI_F / 365.0) * (doy - 1);
    double eqtime = 229.18 * (0.000075 + 0.001868 * cos(gamma) - 0.032077 * sin(gamma)
                            - 0.014615 * cos(2 * gamma) - 0.040849 * sin(2 * gamma));
    double decl = 0.006918 - 0.399912 * cos(gamma) + 0.070257 * sin(gamma)
                - 0.006758 * cos(2 * gamma) + 0.000907 * sin(2 * gamma)
                - 0.002697 * cos(3 * gamma) + 0.001480 * sin(3 * gamma);

    double latRad = lat * PI_F / 180.0;
    double zenRad = 90.833 * PI_F / 180.0;
    double cosHa = (cos(zenRad) / (cos(latRad) * cos(decl))) - tan(latRad) * tan(decl);
    if (cosHa > 1.0) cosHa = 1.0;
    if (cosHa < -1.0) cosHa = -1.0;
    double haDeg = acos(cosHa) * 180.0 / PI_F;

    int tzOffsetMin = (summer ? 3 : 2) * 60;
    int riseMin = (int)(720.0 - 4.0 * (lon + haDeg) - eqtime + tzOffsetMin + 0.5);
    int setMin  = (int)(720.0 - 4.0 * (lon - haDeg) - eqtime + tzOffsetMin + 0.5);

    if (riseMin < 0) riseMin += 1440;
    if (setMin < 0) setMin += 1440;
    g_sunriseMin = riseMin % 1440;
    g_sunsetMin  = setMin % 1440;

    wsprintfW(g_sunText, L"Rise %02d:%02d  |  Set %02d:%02d",
              g_sunriseMin / 60, g_sunriseMin % 60,
              g_sunsetMin / 60, g_sunsetMin % 60);
}

static void SyncSystemAndLauncherClock(BOOL isAuto) {
    if (!g_hasValidTime) {
        if (!isAuto) wcscpy(g_footText, L"Wait for GPS clock before syncing");
        return;
    }

    if (SetLocalTime(&g_roSysTime)) {
        const wchar_t *paths[] = {
            L"\\Storage Card\\launcher_time.txt",
            L"\\My Flash Disk\\launcher_time.txt"
        };
        for (int i = 0; i < 2; i++) {
            HANDLE hFile = CreateFileW(paths[i], GENERIC_WRITE, FILE_SHARE_READ, NULL,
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
        }
        SendNotifyMessageW(HWND_BROADCAST, WM_TIMECHANGE, 0, 0);
        g_autoSynced = TRUE;

        wsprintfW(g_footText, L"%s: %02d:%02d:%02d",
                  isAuto ? L"Auto-Synced Clock" : L"Synced Clock",
                  g_roSysTime.wHour, g_roSysTime.wMinute, g_roSysTime.wSecond);
    } else if (!isAuto) {
        wsprintfW(g_footText, L"Sync failed (Error %lu)", GetLastError());
    }
}




static double CalcDistKm(double lat1, double lon1, double lat2, double lon2) {
    double dLat = (lat2 - lat1) * 111.132;
    double dLon = (lon2 - lon1) * 111.320 * cos(lat1 * PI_F / 180.0);
    return sqrt(dLat * dLat + dLon * dLon);
}

static void UpdatePositionMetrics(double lat, double lon) {
    if (g_prevLat != 0.0 && g_prevLon != 0.0) {
        double step = CalcDistKm(g_prevLat, g_prevLon, lat, lon);
        if (step > 0.005 && step < 2.0) g_tripKm += step;
    }
    g_prevLat = lat;
    g_prevLon = lon;

    double bestDist = 999999.0;
    int bestIdx = 0;
    for (int i = 0; i < (int)NUM_STOPS; i++) {
        double d = CalcDistKm(lat, lon, g_stops[i].lat, g_stops[i].lon);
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

    if (g_hasValidTime) {
        ComputeSunTimes(lat, lon, g_roSysTime.wYear, g_roSysTime.wMonth,
                        g_roSysTime.wDay, g_isSummerTime);
        UpdateSolarTheme(g_roSysTime.wHour, g_roSysTime.wMinute);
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
        if (f[8][0]) g_hdop = atof(f[8]);
        if (f[9][0]) g_altMeters = (int)(atof(f[9]) + 0.5);

        if (fixQ > 0 && f[2][0] && f[4][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[2], f[3][0]);
            g_curLon = ParseNmeaDeg(f[4], f[5][0]);
            UpdateCoordString(g_curLat, f[3][0], g_curLon, f[5][0]);
            UpdatePositionMetrics(g_curLat, g_curLon);
        } else {
            g_hasFix = FALSE;
            wcscpy(g_placeText, L"Searching Sky...");
        }
    } else if (strstr(f[0], "GSA") && n >= 3) {
        g_fixDim = atoi(f[2]);
    } else if (strstr(f[0], "GSV") && n >= 4) {
        g_satInView = atoi(f[3]);
    } else if (strstr(f[0], "RMC") && n >= 10) {
        if (f[7][0]) {
            double knots = atof(f[7]);
            g_speedKmh = (int)(knots * 1.852 + 0.5);
        }
        if (f[2][0] == 'A' && f[3][0] && f[5][0]) {
            g_hasFix = TRUE;
            g_curLat = ParseNmeaDeg(f[3], f[4][0]);
            g_curLon = ParseNmeaDeg(f[5], f[6][0]);
            UpdateCoordString(g_curLat, f[4][0], g_curLon, f[6][0]);
            UpdatePositionMetrics(g_curLat, g_curLon);
        }
        if (strlen(f[1]) >= 6 && strlen(f[9]) >= 6) {
            int hh = (f[1][0]-'0')*10 + (f[1][1]-'0');
            int mm = (f[1][2]-'0')*10 + (f[1][3]-'0');
            int ss = (f[1][4]-'0')*10 + (f[1][5]-'0');
            int dd = (f[9][0]-'0')*10 + (f[9][1]-'0');
            int mo = (f[9][2]-'0')*10 + (f[9][3]-'0');
            int yy = 2000 + (f[9][4]-'0')*10 + (f[9][5]-'0');
            while (yy < 2025) AddDays(&yy, &mo, &dd, 7168);
            g_isSummerTime = FormatRomanianTime(&yy, &mo, &dd, &hh, &mm, &ss);

            memset(&g_roSysTime, 0, sizeof(g_roSysTime));
            g_roSysTime.wYear   = (WORD)yy;
            g_roSysTime.wMonth  = (WORD)mo;
            g_roSysTime.wDay    = (WORD)dd;
            g_roSysTime.wHour   = (WORD)hh;
            g_roSysTime.wMinute = (WORD)mm;
            g_roSysTime.wSecond = (WORD)ss;
            g_hasValidTime = TRUE;

            ComputeSunTimes(g_curLat, g_curLon, yy, mo, dd, g_isSummerTime);
            UpdateSolarTheme(hh, mm);

            wsprintfW(g_timeText, L"%04d-%02d-%02d  %02d:%02d:%02d %s",
                      yy, mo, dd, hh, mm, ss, g_isSummerTime ? L"EEST" : L"EET");

            if (!g_autoSynced) {
                SyncSystemAndLauncherClock(TRUE);
            }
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
    g_hasFix = FALSE;
    g_satInUse = 0;
    g_satInView = 0;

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
                    wcscpy(g_placeText, L"Searching Sky...");
                    wsprintfW(g_footText, L"GPS active on COM%d: - Acquiring lock", g_gpsPortNum);
                    return;
                }
            }
        }
        CloseHandle(h);
    }

    wcscpy(g_placeText, L"GPS Offline");
    wcscpy(g_footText, L"Close navigation apps and tap SCAN");
}

static void PollGpsData(void) {
    if (g_hGpsPort == INVALID_HANDLE_VALUE) return;

    char buf[256];
    DWORD got = 0;
    if (ReadFile(g_hGpsPort, buf, sizeof(buf), &got, NULL) && got > 0) {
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

static void FB_SleekCard(int x, int y, int w, int h, const UiTheme *th) {
    FB_GradRect(x + 2, y, w - 4, 1, th->cardSheen, th->cardSheen);
    FB_GradRect(x + 1, y + 1, w - 2, 1, th->cardFill, th->cardFill);
    FB_GradRect(x, y + 2, 1, h - 4, th->cardBorder, th->cardBorder);
    FB_GradRect(x + w - 1, y + 2, 1, h - 4, th->cardBorder, th->cardBorder);
    FB_GradRect(x + 1, y + 2, w - 2, h - 4, th->cardFill, th->cardFill);
    FB_GradRect(x + 1, y + h - 2, w - 2, 1, th->cardBorder, th->cardBorder);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, th->cardBorder, th->cardBorder);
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

/* Draws one of 24 distinct hourly sky emblems (00h..23h) */
static void DrawHourlySkyBadge(int x, int y, int w, int h, int hour) {
    int riseH = g_sunriseMin / 60;
    int setH  = g_sunsetMin / 60;
    BOOL isDay = (hour >= riseH && hour <= setH);

    WORD skyTop, skyBot;
    if (hour == riseH || hour == setH) {
        skyTop = RGB565(64, 48, 108);
        skyBot = RGB565(235, 136, 68);
    } else if (isDay) {
        skyTop = RGB565(36, 136, 224);
        skyBot = RGB565(120, 196, 250);
    } else {
        skyTop = RGB565(12, 18, 36);
        skyBot = RGB565(24, 36, 66);
    }

    FB_GradRect(x + 1, y + 1, w - 2, h - 2, skyTop, skyBot);

    if (isDay) {
        int span = (setH > riseH) ? (setH - riseH) : 12;
        int pos = hour - riseH;
        int sx = x + 6 + (pos * (w - 12)) / span;
        double arc = sin(((double)pos / (double)span) * PI_F);
        int sy = (y + h - 5) - (int)(arc * (h - 11));

        FB_Circle(sx, sy, 5, RGB565(255, 220, 72));
        FB_Circle(sx, sy, 3, RGB565(255, 248, 180));

        /* Noon solar rays (11h..14h) */
        if (hour >= 11 && hour <= 14) {
            FB_GradRect(sx - 8, sy, 17, 1, RGB565(255, 232, 110), RGB565(255, 232, 110));
            FB_GradRect(sx, sy - 8, 1, 17, RGB565(255, 232, 110), RGB565(255, 232, 110));
        }
    } else {
        /* 24-hour night progression: moon moves across sky with twinkling stars */
        int nightHour = (hour > setH) ? (hour - setH) : (hour + (24 - setH));
        int nightSpan = 24 - (setH - riseH);
        if (nightSpan < 6) nightSpan = 12;
        int mx = x + 6 + ((nightHour % nightSpan) * (w - 12)) / nightSpan;
        int my = y + 9 + ((hour % 3) * 2);

        FB_Circle(mx, my, 5, RGB565(244, 246, 220));
        FB_Circle(mx + 2, my - 1, 4, skyTop);

        /* Procedural stars shifting by hour */
        int s1x = x + 5 + ((hour * 7) % (w - 10));
        int s2x = x + 5 + ((hour * 13 + 9) % (w - 10));
        g_pPixels[(y + 5) * SCREEN_W + s1x] = RGB565(255, 255, 255);
        g_pPixels[(y + 16) * SCREEN_W + s2x] = RGB565(210, 230, 255);
    }
}




static void RenderHeader(const UiTheme *th) {
    WORD bTop = g_hasFix ? RGB565(16, 134, 98)  : RGB565(176, 114, 22);
    WORD bBot = g_hasFix ? RGB565(10, 94, 70)   : RGB565(126, 78, 14);
    FB_Pill(8, 6, 78, 24, bTop, bBot);

    SelectObject(g_memDC, g_fntSmall);
    RECT rcStatus = { 8, 6, 86, 30 };
    SetTextColor(g_memDC, RGB(255, 255, 255));
    DrawTextW(g_memDC, g_hasFix ? L"LOCKED" : L"SEARCH", -1, &rcStatus,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    g_btns[0].label = (g_activePage == 0) ? L"1/2 ROUTE" : L"2/2 MAIN";

    for (int i = 0; i < (int)NUM_BTNS; i++) {
        PillBtn *b = &g_btns[i];
        FB_Pill(b->x, b->y, b->w, b->h, b->topCol, b->botCol);
        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}

static void RenderPageMain(const UiTheme *th) {
    /* 1. Main Location, Clock & 24-Hour Sky Emblem Card */
    FB_SleekCard(8, 36, 304, 84, th);

    /* 24-Hour Sky Emblem on Top-Right of Card */
    DrawHourlySkyBadge(258, 42, 46, 26, g_curHour);
    wchar_t hrTag[12];
    wsprintfW(hrTag, L"%02dH", g_curHour);
    SelectObject(g_memDC, g_fntSmall);
    RECT rcHr = { 258, 69, 304, 83 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, hrTag, -1, &rcHr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT rcRouteLbl = { 18, 40, 252, 56 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"BRASOV - BUCURESTI CORRIDOR", -1, &rcRouteLbl,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntHero);
    RECT rcCity = { 18, 56, 254, 82 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, g_placeText, -1, &rcCity,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntBody);
    RECT rcCoord = { 18, 83, 302, 100 };
    SetTextColor(g_memDC, th->txtSecondary);
    DrawTextW(g_memDC, g_coordText, -1, &rcCoord,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT rcTime = { 18, 100, 302, 117 };
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, g_timeText, -1, &rcTime,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    /* 2. Three Telemetry Cards (Speed, Altitude, Satellites) */
    wchar_t valBuf[24];
    FB_SleekCard(8, 125, 98, 46, th);
    SelectObject(g_memDC, g_fntSmall);
    RECT rcL1 = { 8, 128, 106, 144 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"SPEED", -1, &rcL1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d km/h", g_speedKmh);
    RECT rcV1 = { 8, 144, 106, 168 };
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, valBuf, -1, &rcV1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_SleekCard(111, 125, 98, 46, th);
    SelectObject(g_memDC, g_fntSmall);
    RECT rcL2 = { 111, 128, 209, 144 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"ALTITUDE", -1, &rcL2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d m", g_altMeters);
    RECT rcV2 = { 111, 144, 209, 168 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, valBuf, -1, &rcV2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_SleekCard(214, 125, 98, 46, th);
    SelectObject(g_memDC, g_fntSmall);
    RECT rcL3 = { 214, 128, 312, 144 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"SATELLITES", -1, &rcL3, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(g_memDC, g_fntMetric);
    wsprintfW(valBuf, L"%d / %d", g_satInUse, g_satInView);
    RECT rcV3 = { 214, 144, 312, 168 };
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, valBuf, -1, &rcV3, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    /* 3. Offline Solar & GPS Precision Card */
    FB_SleekCard(8, 176, 304, 42, th);
    SelectObject(g_memDC, g_fntSmall);

    RECT rcSun = { 16, 180, 304, 197 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, g_sunText, -1, &rcSun, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t extraBuf[64];
    int accMeters = (g_hdop > 0.1) ? (int)(g_hdop * 5.0 + 0.5) : 0;
    int tripTenths = (int)(g_tripKm * 10.0 + 0.5);
    if (accMeters > 0) {
        wsprintfW(extraBuf, L"%dD Fix (~%dm)  |  Trip: %d.%d km",
                  g_fixDim, accMeters, tripTenths / 10, tripTenths % 10);
    } else {
        wsprintfW(extraBuf, L"Precision: Waiting  |  Trip: %d.%d km",
                  tripTenths / 10, tripTenths % 10);
    }
    RECT rcAcc = { 16, 197, 304, 214 };
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, extraBuf, -1, &rcAcc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static void RenderPageRoute(const UiTheme *th) {
    FB_SleekCard(8, 36, 304, 48, th);
    SelectObject(g_memDC, g_fntSmall);
    RECT rcSub = { 18, 40, 302, 56 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"CARPATHIAN ELEVATION AND ROUTE", -1, &rcSub,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntMetric);
    RECT rcNow = { 18, 56, 302, 80 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, g_placeText, -1, &rcNow,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_SleekCard(8, 89, 304, 129, th);
    int trackX = 22, trackW = 276, baseLineY = 172;

    for (int px = 0; px < trackW; px++) {
        int km = (px * TOTAL_ROUTE_KM) / trackW;
        int elev = 85;
        if (km <= 25) elev = 600 + ((1033 - 600) * km) / 25;
        else if (km <= 61) elev = 1033 - ((1033 - 560) * (km - 25)) / 36;
        else if (km <= 111) elev = 560 - ((560 - 155) * (km - 61)) / 50;
        else elev = 155 - ((155 - 85) * (km - 111)) / 55;

        int barH = (elev * 54) / 1100;
        if (barH < 4) barH = 4;
        WORD mTop = (km <= g_routeKm) ? RGB565(28, 134, 108) : RGB565(64, 92, 132);
        FB_GradRect(trackX + px, baseLineY - barH, 1, barH, mTop, th->cardFill);

        if (elev > 820) {
            int snowH = ((elev - 820) * 14) / 220;
            if (snowH > 0) FB_GradRect(trackX + px, baseLineY - barH, 1, snowH, RGB565(235, 246, 255), mTop);
        }
    }

    FB_GradRect(trackX, baseLineY, trackW, 4, th->cardBorder, th->cardBorder);
    int progW = (g_routeKm * trackW) / TOTAL_ROUTE_KM;
    if (progW > trackW) progW = trackW;
    if (progW > 0) FB_GradRect(trackX, baseLineY, progW, 4, RGB565(34, 197, 94), RGB565(14, 165, 233));

    static const int keyKm[] = { 0, 25, 45, 111, 166 };
    static const wchar_t *keyNames[] = { L"BV", L"PRE", L"SIN", L"PL", L"B" };
    SelectObject(g_memDC, g_fntSmall);

    for (int k = 0; k < 5; k++) {
        int kx = trackX + (keyKm[k] * trackW) / TOTAL_ROUTE_KM;
        WORD dotCol = (keyKm[k] <= g_routeKm) ? RGB565(34, 197, 94) : RGB565(120, 140, 170);
        FB_Circle(kx, baseLineY + 2, 4, dotCol);
        RECT rcK = { kx - 18, baseLineY + 7, kx + 18, baseLineY + 23 };
        SetTextColor(g_memDC, (keyKm[k] <= g_routeKm) ? th->txtGood : th->txtSecondary);
        DrawTextW(g_memDC, keyNames[k], -1, &rcK, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    int curX = trackX + progW;
    FB_Circle(curX, baseLineY + 2, 7, RGB565(245, 180, 50));
    FB_Circle(curX, baseLineY + 2, 3, RGB565(255, 255, 255));

    wchar_t distStr[64];
    int toBuc = TOTAL_ROUTE_KM - g_routeKm;
    if (toBuc < 0) toBuc = 0;
    wsprintfW(distStr, L"Brasov: %d km   |   Bucuresti: %d km", g_routeKm, toBuc);
    RECT rcDist = { 14, 196, 306, 214 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, distStr, -1, &rcDist, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;
    const UiTheme *th = &g_themes[g_themeMode];

    FB_GradRect(0, 0, SCREEN_W, SCREEN_H, th->bgTop, th->bgBot);
    RenderHeader(th);

    if (g_activePage == 0) RenderPageMain(th);
    else RenderPageRoute(th);

    SelectObject(g_memDC, g_fntSmall);
    RECT rcFoot = { 8, 220, 312, 238 };
    SetTextColor(g_memDC, th->txtSecondary);
    DrawTextW(g_memDC, g_footText, -1, &rcFoot, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    BitBlt(hdcTarget, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
}




static HFONT MakeFont(int size, int weight) {
    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight  = size;
    lf.lfWeight  = weight;
    lf.lfQuality = NONANTIALIASED_QUALITY;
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
    *(pMasks + 0) = 0xF800;
    *(pMasks + 1) = 0x07E0;
    *(pMasks + 2) = 0x001F;


    g_hBitmap = CreateDIBSection(g_memDC, pBmi, DIB_RGB_COLORS, (void **)&g_pPixels, NULL, 0);
    g_hOldBmp = (HBITMAP)SelectObject(g_memDC, g_hBitmap);
    SetBkMode(g_memDC, TRANSPARENT);

    g_fntSmall  = MakeFont(13, FW_BOLD);
    g_fntBody   = MakeFont(14, FW_NORMAL);
    g_fntMetric = MakeFont(16, FW_BOLD);
    g_fntHero   = MakeFont(20, FW_BOLD);
    g_hOldFont  = (HFONT)SelectObject(g_memDC, g_fntBody);
    ReleaseDC(hwnd, hdcScreen);

    SYSTEMTIME st;
    GetLocalTime(&st);
    UpdateSolarTheme(st.wHour, st.wMinute);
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
                        g_activePage = 1 - g_activePage;
                    } else if (b->id == BTN_SYNC) {
                        SyncSystemAndLauncherClock(FALSE);
                    } else if (b->id == BTN_SCAN) {
                        wcscpy(g_placeText, L"Scanning...");
                        InvalidateRect(hwnd, NULL, FALSE);
                        UpdateWindow(hwnd);
                        AutoFindGps();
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
                if (dx < -35 || dx > 35) {
                    g_activePage = 1 - g_activePage;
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
                DeleteObject(g_fntSmall);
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
    wc.lpszClassName = L"C710SolarCockpit";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710SolarCockpit", L"C710 GPS",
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

