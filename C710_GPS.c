/* === START SECTION 1 OF 8 === */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef BOOL (WINAPI *PFN_PlaySoundW)(LPCWSTR, HMODULE, DWORD);
static PFN_PlaySoundW pfnPlaySoundW = NULL;

#define SCREEN_W           320
#define SCREEN_H           240
#define PI_F               3.14159265

#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

typedef struct {
    WORD bgTop, bgBot;
    WORD cardTop, cardBot, cardBorder, cardSheen;
    WORD accentBar1, accentBar2;
    COLORREF txtPrimary, txtSecondary, txtAccent, txtGood, txtSpeed;
} UiTheme;

static const UiTheme g_themes[3] = {
    { /* 0 = NIGHT AERO GLASS (Deep Midnight Sapphire Aurora) */
        RGB565(8, 24, 52),     RGB565(18, 54, 102),
        RGB565(34, 74, 126),   RGB565(16, 40, 78),    RGB565(86, 148, 212), RGB565(185, 224, 255),
        RGB565(120, 210, 255), RGB565(72, 232, 184),
        RGB(250, 253, 255),    RGB(184, 214, 244),    RGB(132, 218, 255),
        RGB(96, 242, 194),     RGB(255, 218, 122)
    },
    { /* 1 = TWILIGHT AERO GLASS (Warm Sunset & Indigo Frost) */
        RGB565(32, 28, 72),    RGB565(86, 54, 102),
        RGB565(78, 62, 118),   RGB565(42, 34, 74),    RGB565(156, 134, 198), RGB565(232, 214, 255),
        RGB565(255, 208, 112), RGB565(132, 214, 255),
        RGB(255, 251, 245),    RGB(226, 214, 238),    RGB(255, 212, 122),
        RGB(114, 244, 198),    RGB(142, 224, 255)
    },
    { /* 2 = DAYLIGHT AERO GLASS (Classic Windows 7 Sky Crystal) */
        RGB565(24, 92, 168),   RGB565(82, 164, 232),
        RGB565(142, 202, 248), RGB565(88, 158, 222),  RGB565(214, 240, 255), RGB565(255, 255, 255),
        RGB565(255, 255, 255), RGB565(144, 238, 204),
        RGB(255, 255, 255),    RGB(224, 242, 255),    RGB(255, 236, 148),
        RGB(172, 255, 214),    RGB(255, 248, 200)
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
/* === END SECTION 1 OF 8 === */


/* === START SECTION 2 OF 8 === */
typedef struct {
    int id;
    int x, y, w, h;
    const wchar_t *label;
    WORD topCol, botCol;
} PillBtn;

enum { BTN_STATUS = 1, BTN_PAGE, BTN_ETA, BTN_DEMO, BTN_SYNC, BTN_SCAN, BTN_EXIT };

static PillBtn g_btns[] = {
    { BTN_STATUS,  6, 6, 26, 24, L"",          RGB565(192, 124, 26), RGB565(132, 82, 14) },
    { BTN_PAGE,   36, 6, 72, 24, L"1/3 ROUTE", RGB565(112, 82, 34),  RGB565(72, 50, 18) },
    { BTN_ETA,   112, 6, 38, 24, L"ETA",       RGB565(24, 118, 168), RGB565(14, 74, 112) },
    { BTN_DEMO,  154, 6, 44, 24, L"DEMO",      RGB565(118, 52, 142), RGB565(76, 30, 96) },
    { BTN_SYNC,  202, 6, 28, 24, L"",          RGB565(20, 124, 94),  RGB565(12, 78, 58) },
    { BTN_SCAN,  234, 6, 56, 24, L"SCAN",      RGB565(32, 86, 148),  RGB565(20, 52, 96) },
    { BTN_EXIT,  294, 6, 20, 24, L"X",         RGB565(148, 38, 44),  RGB565(96, 22, 28) }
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

static int     g_activePage    = 0;
static int     g_touchStartX   = -1;
static int     g_pressedBtnId  = 0;
static DWORD   g_animTick      = 0;
static BOOL    g_dirty         = TRUE;
static BOOL    g_demoMode      = FALSE;
static int     g_demoStep      = 0;
static BOOL    g_exitAfterSync = FALSE;
static BOOL    g_etaAutoShown  = FALSE;

static HANDLE  g_hGpsPort    = INVALID_HANDLE_VALUE;
static BYTE    g_hapticWav[320];
static BOOL    g_hapticReady = FALSE;
static int     g_gpsPortNum  = 0;
static DWORD   g_gpsBaud     = 0;
static int     g_readErrCnt  = 0;

static BOOL    g_hasFix       = FALSE;
static BOOL    g_hasValidTime = FALSE;
static BOOL    g_isSummerTime = FALSE;
static DWORD   g_lastSyncTick = 0;
static SYSTEMTIME g_roSysTime;

static int     g_sunriseMin   = 455;
static int     g_sunsetMin    = 995;
static int     g_solarNoonMin = 725;
static int     g_moonIllum    = 50;
static int     g_curHour      = 21;
static int     g_curMin       = 0;
static int     g_themeMode    = 0;

/* 16-Day Offline Corridor Weather State */
static BOOL    g_wxValid      = FALSE;
static int     g_wxTempC      = 0;
static int     g_wxWmo        = 0;
static int     g_wxLastHour   = -1;
static int     g_wxLastKm     = -1;

static int     g_satInUse    = 0;
static int     g_satInView   = 0;
static int     g_fixDim      = 1;
static double  g_hdop        = 0.0;
static double  g_curLat      = 45.6580;
static double  g_curLon      = 25.6012;
static double  g_prevLat     = 0.0;
static double  g_prevLon     = 0.0;
static double  g_tripKm      = 0.0;
static int     g_speedKmh    = 0;
static double  g_smoothSpd   = 75.0;
static int     g_headingDeg  = 180;
static BOOL    g_toBucuresti = TRUE;
static int     g_altMeters   = 600;
static int     g_routeKm     = 0;

static BOOL    g_keyVisited[5] = { FALSE, FALSE, FALSE, FALSE, FALSE };
static wchar_t g_keyArrTime[5][8] = { L"--:--", L"--:--", L"--:--", L"--:--", L"--:--" };

static wchar_t g_placeText[48]  = L"Brasov";
static wchar_t g_coordText[48]  = L"45.65800 N   25.60120 E";
static wchar_t g_timeText[44]   = L"--:--:-- EET";
static wchar_t g_sunText[48]    = L"Rise --:-- | Set --:--";
static wchar_t g_moonText[48]   = L"Moon --% | --:--";
static wchar_t g_etaText[56]    = L"ETA Bucuresti: --h --m";
static wchar_t g_footText[64]   = L"";

static char    g_nmeaLine[128];
static int     g_nmeaPos = 0;

/* Offline Vector Map (.c7m) State */
static BYTE   *g_c7mData     = NULL;
static DWORD   g_c7mSize     = 0;
static DWORD   g_c7mFeatures = 0;
static int     g_c7mMinLat   = 0, g_c7mMinLon = 0, g_c7mMaxLat = 0, g_c7mMaxLon = 0;
static int     g_mapCx       = 32768;
static int     g_mapCy       = 32768;
static int     g_mapZoom     = 4;
static int     g_mapViewMode = 0;
static DWORD   g_mapHudUntil = 0;
static BOOL    g_mapDragging = FALSE;
static int     g_mapDragSx   = 0, g_mapDragSy = 0;
static int     g_mapDragCx   = 32768, g_mapDragCy = 32768;
static wchar_t g_c7mName[32] = L"No Map";
/* === END SECTION 2 OF 8 === */







/* === START SECTION 3 OF 8 === */
static DWORD g_toastUntilTick = 0;

static void ShowToast(const wchar_t *msg, DWORD durationMs) {
    wcsncpy(g_footText, msg, 63);
    g_footText[63] = L'\0';
    g_toastUntilTick = GetTickCount() + durationMs;
    g_dirty = TRUE;
}

static const char *GetCorridorCityCode(int routeKm) {
    if (routeKm <= 14)  return "BV";
    if (routeKm <= 34)  return "PRE";
    if (routeKm <= 60)  return "SIN";
    if (routeKm <= 95)  return "CMP";
    if (routeKm <= 138) return "PL";
    return "B";
}

static void RefreshOfflineWeather(int y, int m, int d, int hh, int routeKm) {
    const char *targetCode = GetCorridorCityCode(routeKm);
    int slotHour = (hh / 3) * 3;
    if (g_wxValid && g_wxLastHour == slotHour && g_wxLastKm == routeKm) return;

    FILE *fp = fopen("\\Storage Card\\corridor_weather.txt", "r");
    if (!fp) fp = fopen("\\My Flash Disk\\corridor_weather.txt", "r");
    if (!fp) return;

    char targetDate[16];
    _snprintf(targetDate, sizeof(targetDate) - 1, "%04d-%02d-%02d", y, m, d);
    targetDate[sizeof(targetDate) - 1] = '\0';

    char line[96];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\r' || line[0] == '\n') continue;
        char code[8], dt[16];
        int fHour = 0, fTemp = 0, fWmo = 0;
        if (sscanf(line, "%7[^|]|%15[^|]|%d|%d|%d", code, dt, &fHour, &fTemp, &fWmo) == 5) {
            if (strcmp(code, targetCode) == 0 && strcmp(dt, targetDate) == 0 && fHour == slotHour) {
                g_wxValid    = TRUE;
                g_wxTempC    = fTemp;
                g_wxWmo      = fWmo;
                g_wxLastHour = slotHour;
                g_wxLastKm   = routeKm;
                g_dirty      = TRUE;
                break;
            }
        }
    }
    fclose(fp);
}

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
    g_curMin  = mm % 60;
    int nowMin = g_curHour * 60 + g_curMin;

    if (abs(nowMin - g_sunriseMin) <= 45 || abs(nowMin - g_sunsetMin) <= 45) {
        g_themeMode = 1;
    } else if (nowMin > g_sunriseMin + 45 && nowMin < g_sunsetMin - 45) {
        g_themeMode = 2;
    } else {
        g_themeMode = 0;
    }
}

static void ComputeAlmanac(double lat, double lon, int y, int m, int d, BOOL summer) {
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
    int noonMin = (int)(720.0 - 4.0 * lon - eqtime + tzOffsetMin + 0.5);
    int riseMin = (int)(720.0 - 4.0 * (lon + haDeg) - eqtime + tzOffsetMin + 0.5);
    int setMin  = (int)(720.0 - 4.0 * (lon - haDeg) - eqtime + tzOffsetMin + 0.5);

    if (noonMin < 0) noonMin += 1440;
    if (riseMin < 0) riseMin += 1440;
    if (setMin < 0) setMin += 1440;
    g_solarNoonMin = noonMin % 1440;
    g_sunriseMin   = riseMin % 1440;
    g_sunsetMin    = setMin % 1440;

    wsprintfW(g_sunText, L"Rise %02d:%02d | Set %02d:%02d",
              g_sunriseMin / 60, g_sunriseMin % 60,
              g_sunsetMin / 60, g_sunsetMin % 60);

    long totalDays = (long)(y - 2000) * 365 + (y - 2000) / 4 + doy - 6;
    double age = fmod((double)totalDays, 29.53058867);
    if (age < 0.0) age += 29.53058867;
    double phaseAngle = (age / 29.53058867) * 2.0 * PI_F;
    g_moonIllum = (int)(((1.0 - cos(phaseAngle)) * 50.0) + 0.5);

    wsprintfW(g_moonText, L"Moon %d%% | %02d:%02d",
              g_moonIllum, g_solarNoonMin / 60, g_solarNoonMin % 60);
}

static void LogStationArrival(int keyIdx, const wchar_t *stationName, int hh, int mm) {
    TriggerBlueBeacon(3500);
    if (g_keyVisited[keyIdx]) return;
    g_keyVisited[keyIdx] = TRUE;
    wsprintfW(g_keyArrTime[keyIdx], L"%02d:%02d", hh, mm);

    if (g_demoMode) return;

    HANDLE hFile = CreateFileW(L"\\Storage Card\\train_log.txt", GENERIC_WRITE, FILE_SHARE_READ,
                               NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile != INVALID_HANDLE_VALUE) {
        SetFilePointer(hFile, 0, NULL, FILE_END);
        char line[96], nameA[40];
        WideCharToMultiByte(CP_ACP, 0, stationName, -1, nameA, sizeof(nameA), NULL, NULL);
        _snprintf(line, sizeof(line) - 1, "%04d-%02d-%02d %02d:%02d  -  %s\r\n",
                  g_roSysTime.wYear, g_roSysTime.wMonth, g_roSysTime.wDay, hh, mm, nameA);
        line[sizeof(line) - 1] = '\0';
        DWORD w = 0;
        WriteFile(hFile, line, (DWORD)strlen(line), &w, NULL);
        CloseHandle(hFile);
    }
}

static void UpdateEtaDisplay(void) {
    int remKm = g_toBucuresti ? (TOTAL_ROUTE_KM - g_routeKm) : g_routeKm;
    if (remKm < 0) remKm = 0;

    const wchar_t *dest = g_toBucuresti ? L"Bucuresti" : L"Brasov";
    if (remKm <= 2) {
        wsprintfW(g_etaText, L"At %s (%d km)", dest, g_routeKm);
        return;
    }

    double effSpeed = (g_speedKmh >= 10) ? g_smoothSpd : 75.0;
    int totalMins = (int)(((double)remKm / effSpeed) * 60.0 + 0.5);
    int hrs = totalMins / 60;
    int mins = totalMins % 60;

    if (hrs > 0) {
        wsprintfW(g_etaText, L"ETA %s: %dh %02dm (%d km)", dest, hrs, mins, remKm);
    } else {
        wsprintfW(g_etaText, L"ETA %s: %d min (%d km)", dest, mins, remKm);
    }
}

static void SyncSystemAndLauncherClock(BOOL isAuto) {
    if (!isAuto) TriggerBlueBeacon(2000);
    if (g_demoMode) {
        if (!isAuto) ShowToast(L"Exit DEMO mode before syncing clock", 3000);
        return;
    }
    if (!g_hasValidTime) {
        if (!isAuto) ShowToast(L"Waiting for satellite time...", 3000);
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
        g_lastSyncTick = GetTickCount();

        if (!isAuto) {
            wchar_t msg[56];
            wsprintfW(msg, L"Synced Launcher: %02d:%02d:%02d",
                      g_roSysTime.wHour, g_roSysTime.wMinute, g_roSysTime.wSecond);
            ShowToast(msg, 3000);
        }
    } else if (!isAuto) {
        wchar_t msg[56];
        wsprintfW(msg, L"Sync failed (Error %lu)", GetLastError());
        ShowToast(msg, 3000);
    }
}
/* === END SECTION 3 OF 8 === */









/* === START SECTION 4 OF 8 === */
static void UpdateCoordString(double lat, char ns, double lon, char ew) {
    int latW = (int)fabs(lat), latF = (int)((fabs(lat) - latW) * 100000.0);
    int lonW = (int)fabs(lon), lonF = (int)((fabs(lon) - lonW) * 100000.0);
    wsprintfW(g_coordText, L"%d.%05d %c   %d.%05d %c",
              latW, latF, ns ? ns : L'N', lonW, lonF, ew ? ew : L'E');
}

static void CheckStationMilestones(int hh, int mm) {
    static const int keyKm[5] = { 0, 25, 45, 111, 166 };
    static const wchar_t *keyNames[5] = { L"Brasov", L"Predeal", L"Sinaia", L"Ploiesti", L"Bucuresti" };
    for (int k = 0; k < 5; k++) {
        if (abs(g_routeKm - keyKm[k]) <= 3) {
            LogStationArrival(k, keyNames[k], hh, mm);
        }
    }
}

static void StepDemoSimulation(void) {
    g_demoStep++;
    if (g_demoStep == 1) {
        for (int k = 0; k < 5; k++) {
            g_keyVisited[k] = FALSE;
            wcscpy(g_keyArrTime[k], L"--:--");
        }
    }
    int idx = (g_demoStep / 3) % (int)NUM_STOPS;
    const CorridorStop *st = &g_stops[idx];

    g_hasFix      = TRUE;
    g_curLat      = st->lat;
    g_curLon      = st->lon;
    g_altMeters   = st->elevM;
    g_routeKm     = st->kmFromBv;
    g_tripKm      = (double)st->kmFromBv;
    g_speedKmh    = (st->elevM > 700) ? 72 : 104;
    g_smoothSpd   = (double)g_speedKmh;
    g_toBucuresti = TRUE;
    g_satInUse    = 8;
    g_satInView   = 12;
    g_fixDim      = 3;
    g_hdop        = 0.9;

    wsprintfW(g_placeText, L"%s", st->name);
    UpdateCoordString(g_curLat, 'N', g_curLon, 'E');
    UpdateEtaDisplay();

    int simTotalMin = (420 + (g_demoStep * 10)) % 1440;
    int hh = simTotalMin / 60;
    int mm = simTotalMin % 60;
    int ss = (g_demoStep * 17) % 60;

    SYSTEMTIME stNow;
    GetLocalTime(&stNow);
    RefreshOfflineWeather(stNow.wYear, stNow.wMonth, stNow.wDay, hh, g_routeKm);

    CheckStationMilestones(hh, mm);
    ComputeAlmanac(g_curLat, g_curLon, stNow.wYear, stNow.wMonth, stNow.wDay, FALSE);
    UpdateSolarTheme(hh, mm);

    wsprintfW(g_timeText, L"%04d-%02d-%02d  %02d:%02d:%02d EET",
              stNow.wYear, stNow.wMonth, stNow.wDay, hh, mm, ss);
    g_dirty = TRUE;
}

static void UpdatePositionMetrics(double lat, double lon) {
    double lonScale = 111.320 * cos(lat * PI_F / 180.0);

    if (g_prevLat != 0.0 && g_prevLon != 0.0) {
        double dLat = (lat - g_prevLat) * 111.132;
        double dLon = (lon - g_prevLon) * lonScale;
        double step = sqrt(dLat * dLat + dLon * dLon);
        if (step > 0.005 && step < 2.0) g_tripKm += step;
    }
    g_prevLat = lat;
    g_prevLon = lon;

    double bestDistSq = 999999999.0;
    int bestIdx = 0;
    for (int i = 0; i < (int)NUM_STOPS; i++) {
        double dLat = (g_stops[i].lat - lat) * 111.132;
        double dLon = (g_stops[i].lon - lon) * lonScale;
        double dSq = dLat * dLat + dLon * dLon;
        if (dSq < bestDistSq) {
            bestDistSq = dSq;
            bestIdx = i;
        }
    }

    int newKm = g_stops[bestIdx].kmFromBv;
    if (newKm > g_routeKm) g_toBucuresti = TRUE;
    else if (newKm < g_routeKm) g_toBucuresti = FALSE;
    else if (g_speedKmh >= 10) {
        g_toBucuresti = (g_headingDeg >= 95 && g_headingDeg <= 265);
    }
    g_routeKm = newKm;

    int km = (int)(sqrt(bestDistSq) + 0.5);
    if (bestIdx == 0 && km <= 10) {
        wcscpy(g_placeText, L"Brasov");
    } else if (km <= 3) {
        wsprintfW(g_placeText, L"%s", g_stops[bestIdx].name);
    } else {
        wsprintfW(g_placeText, L"%s (%d km)", g_stops[bestIdx].name, km);
    }

    UpdateEtaDisplay();

    if (g_hasValidTime) {
        RefreshOfflineWeather(g_roSysTime.wYear, g_roSysTime.wMonth, g_roSysTime.wDay,
                              g_roSysTime.wHour, g_routeKm);
        CheckStationMilestones(g_roSysTime.wHour, g_roSysTime.wMinute);
        ComputeAlmanac(lat, lon, g_roSysTime.wYear, g_roSysTime.wMonth,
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
        }
    } else if (strstr(f[0], "GSA") && n >= 3) {
        g_fixDim = atoi(f[2]);
        if (n >= 17 && f[16][0]) {
            double h = atof(f[16]);
            if (h > 0.3 && h < 50.0) g_hdop = h;
        }
    } else if (strstr(f[0], "GSV") && n >= 4) {
        int msgNum = atoi(f[2]);
        g_satInView = atoi(f[3]);
        if (msgNum == 1) g_satCount = 0;
        for (int s = 0; s < 4; s++) {
            int base = 4 + s * 4;
            if (base + 3 < n && f[base][0] && g_satCount < 16) {
                g_sats[g_satCount].prn  = atoi(f[base]);
                g_sats[g_satCount].elev = atoi(f[base + 1]);
                g_sats[g_satCount].azim = atoi(f[base + 2]);
                g_sats[g_satCount].snr  = atoi(f[base + 3]);
                g_satCount++;
            }
        }
    } else if (strstr(f[0], "RMC") && n >= 10) {
        if (f[7][0]) {
            double knots = atof(f[7]);
            g_speedKmh = (int)(knots * 1.852 + 0.5);
            if (g_speedKmh >= 10) {
                g_smoothSpd = (g_smoothSpd * 0.8) + ((double)g_speedKmh * 0.2);
            }
        }
        if (f[8][0]) {
            g_headingDeg = ((int)(atof(f[8]) + 0.5)) % 360;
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

            RefreshOfflineWeather(yy, mo, dd, hh, g_routeKm);
            ComputeAlmanac(g_curLat, g_curLon, yy, mo, dd, g_isSummerTime);
            UpdateSolarTheme(hh, mm);

            wsprintfW(g_timeText, L"%04d-%02d-%02d  %02d:%02d:%02d %s",
                      yy, mo, dd, hh, mm, ss, g_isSummerTime ? L"EEST" : L"EET");

            if (g_lastSyncTick == 0 || (GetTickCount() - g_lastSyncTick) > 900000UL) {
                SyncSystemAndLauncherClock(TRUE);
            }
        }
    }
}
/* === END SECTION 4 OF 8 === */













/* === START SECTION 5 OF 8 === */

/* Dual Physical Hardware LEDs (LED 0 = Amber/Green, LED 1 = Bright Blue) + Satellite Sky Telemetry */
typedef struct {
    UINT LedNum;
    INT  OffOnBlink; /* 0 = Off, 1 = On, 2 = Blink */
    LONG TotalCycleTime;
    LONG OnTime;
    LONG OffTime;
    INT  MetaCycleOn;
    INT  MetaCycleOff;
} CE_NLED_SETTINGS_INFO;

typedef struct {
    int prn;
    int elev;
    int azim;
    int snr;
} SatSkyInfo;

static BOOL (WINAPI *pNLedSetDevice)(UINT nDeviceId, void *pInput) = NULL;
static HMODULE g_hNledDrv = NULL;
static DWORD g_blueLedUntil = 0;
static int   g_lastLed0State = -1;
static int   g_lastLed1State = -1;

static SatSkyInfo g_sats[16];
static int        g_satCount = 0;
static double     g_hdop = 1.8;

static void InitHardwareLeds(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    g_hNledDrv = LoadLibraryW(L"\\Storage Card\\NLEDDRVR.DLL");
    if (!g_hNledDrv) g_hNledDrv = LoadLibraryW(L"NLEDDRVR.DLL");
    if (hCore) {
        pNLedSetDevice = (void *)GetProcAddressW(hCore, L"NLedSetDevice");
    }
    if (!pNLedSetDevice && g_hNledDrv) {
        pNLedSetDevice = (void *)GetProcAddressW(g_hNledDrv, L"NLedSetDevice");
    }
}

static void SetHardwareLed(UINT ledIdx, int mode, LONG cycleUs, LONG onUs) {
    CE_NLED_SETTINGS_INFO info;
    if (!pNLedSetDevice) return;
    memset(&info, 0, sizeof(info));
    info.LedNum = ledIdx;
    info.OffOnBlink = mode;
    info.TotalCycleTime = cycleUs;
    info.OnTime = onUs;
    info.OffTime = (cycleUs > onUs) ? (cycleUs - onUs) : 0;
    pNLedSetDevice(2 /* NLED_SETTINGS_INFO_ID */, &info);
}

static void TriggerBlueBeacon(DWORD ms) {
    g_blueLedUntil = GetTickCount() + ms;
}

static void UpdateHardwareLeds(void) {
    int want0 = g_hasFix ? 1 : 2;
    int want1 = (GetTickCount() < g_blueLedUntil) ? 2 : 0;
    if (want0 != g_lastLed0State) {
        SetHardwareLed(0, want0, 1200000L, 250000L);
        g_lastLed0State = want0;
    }
    if (want1 != g_lastLed1State) {
        SetHardwareLed(1, want1, 300000L, 150000L);
        g_lastLed1State = want1;
    }
}

static void ShutdownHardwareLeds(void) {
    SetHardwareLed(0, 0, 0, 0);
    SetHardwareLed(1, 0, 0, 0);
    if (g_hNledDrv) { FreeLibrary(g_hNledDrv); g_hNledDrv = NULL; }
}

static void InitHapticClick(void) {
    /* Synthesize a 12ms (132 samples @ 11025Hz 8-bit mono) damped mechanical switch pulse in RAM */
    const DWORD sr = 11025, ns = 132, dataSz = ns, riffSz = 36 + dataSz;
    BYTE *p = g_hapticWav;
    memcpy(p, "RIFF", 4); *(DWORD *)(p + 4) = riffSz; memcpy(p + 8, "WAVEfmt ", 8);
    *(DWORD *)(p + 16) = 16; *(WORD *)(p + 20) = 1; *(WORD *)(p + 22) = 1;
    *(DWORD *)(p + 24) = sr; *(DWORD *)(p + 28) = sr; *(WORD *)(p + 32) = 1; *(WORD *)(p + 34) = 8;
    memcpy(p + 36, "data", 4); *(DWORD *)(p + 40) = dataSz;
    for (DWORD i = 0; i < ns; i++) {
        double env = exp(-(double)i / 38.0);
        double sig = sin(2.0 * PI_F * 145.0 * (double)i / (double)sr) * env;
        int val = 128 + (int)(sig * 118.0);
        if (val < 10) val = 10; else if (val > 245) val = 245;
        p[44 + i] = (BYTE)val;
    }
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (hCore) pfnPlaySoundW = (PFN_PlaySoundW)GetProcAddress(hCore, L"PlaySoundW");
    g_hapticReady = (pfnPlaySoundW != NULL);
}

static void TriggerHapticClick(void) {
    if (g_hapticReady) {
        pfnPlaySoundW((LPCWSTR)g_hapticWav, NULL, 0x0004 | 0x0001 | 0x0002 | 0x0010);
    }
}

static void CloseGpsPort(void) {
    if (g_hGpsPort != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hGpsPort);
        g_hGpsPort = INVALID_HANDLE_VALUE;
    }
}

static void AutoFindGps(void) {
    ShutdownHardwareLeds();
    CloseGpsPort();
            g_hasFix = FALSE;
    g_satInUse = 0;
    g_satInView = 0;
    g_readErrCnt = 0;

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

            const char *wake = "$PSRF103,00,00,01,01*25\r\n";
            DWORD wr = 0;
            WriteFile(h, wake, (DWORD)strlen(wake), &wr, NULL);
            Sleep(1100);
            char buf[256];
            DWORD got = 0;
            if (ReadFile(h, buf, sizeof(buf) - 1, &got, NULL) && got > 0) {
                buf[got] = '\0';
                if (strchr(buf, '$') != NULL || strstr(buf, "GP") != NULL) {
                    g_hGpsPort = h;
                    g_gpsPortNum = ports[p];
                    g_gpsBaud = bauds[b];
                    wchar_t okMsg[48];
                    wsprintfW(okMsg, L"GPS locked on COM%d: (%lu)", ports[p], bauds[b]);
                    ShowToast(okMsg, 3500);
                    g_dirty = TRUE;
                    return;
                }
            }
        }
        CloseHandle(h);
    }
    g_dirty = TRUE;
}

static void PollGpsData(void) {
    if (g_hGpsPort == INVALID_HANDLE_VALUE) return;

    char buf[256];
    DWORD got = 0;
    if (!ReadFile(g_hGpsPort, buf, sizeof(buf), &got, NULL)) {
        if (++g_readErrCnt >= 5) AutoFindGps();
        return;
    }

    g_readErrCnt = 0;
    if (got > 0) {
        g_dirty = TRUE;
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
        /* Trigger automatic ETA pop-up once movement exceeds 2.5 km */
        if (!g_etaAutoShown && g_tripKm >= 2.5) {
            g_etaAutoShown = TRUE;
            ShowToast(g_etaText, 4500);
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
    if (!g_pPixels) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    for (int row = 0; row < h; row++) {
        WORD col = (h > 1) ? Lerp565(topCol, botCol, row, h - 1) : topCol;
        WORD *dst = g_pPixels + ((y + row) * SCREEN_W) + x;
        for (int cx = 0; cx < w; cx++) dst[cx] = col;
    }
}

static void FB_GradRectH(int x, int y, int w, int h, WORD leftCol, WORD rightCol) {
    if (!g_pPixels) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    for (int colIdx = 0; colIdx < w; colIdx++) {
        WORD col = (w > 1) ? Lerp565(leftCol, rightCol, colIdx, w - 1) : leftCol;
        WORD *dst = g_pPixels + (y * SCREEN_W) + x + colIdx;
        for (int row = 0; row < h; row++) {
            *dst = col;
            dst += SCREEN_W;
        }
    }
}

static void FB_RichCard(int x, int y, int w, int h, const UiTheme *th, BOOL accentStripe) {
    WORD darkRim    = Lerp565(th->bgTop, RGB565(0, 0, 0), 3, 5);
    WORD innerRim   = Lerp565(th->cardTop, RGB565(255, 255, 255), 1, 2);
    WORD glassGloss = Lerp565(th->cardTop, RGB565(255, 255, 255), 1, 3);
    WORD creaseLine = Lerp565(th->cardTop, RGB565(255, 255, 255), 1, 5);
    WORD botBounce  = Lerp565(th->cardBot, th->accentBar1, 1, 5);
    int splitH = (h * 42) / 100;
    if (splitH < 6) splitH = 6;

    FB_GradRect(x + 2, y, w - 4, 1, darkRim, darkRim);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, darkRim, darkRim);
    FB_GradRect(x, y + 2, 1, h - 4, darkRim, darkRim);
    FB_GradRect(x + w - 1, y + 2, 1, h - 4, darkRim, darkRim);

    FB_GradRect(x + 2, y + 1, w - 4, 1, innerRim, innerRim);
    FB_GradRect(x + 1, y + 2, 1, h - 4, innerRim, th->cardBorder);
    FB_GradRect(x + w - 2, y + 2, 1, h - 4, innerRim, th->cardBorder);
    FB_GradRect(x + 2, y + h - 2, w - 4, 1, botBounce, botBounce);

    FB_GradRect(x + 2, y + 2, w - 4, splitH - 2, glassGloss, th->cardTop);
    FB_GradRect(x + 2, y + splitH, w - 4, 1, creaseLine, creaseLine);
    FB_GradRect(x + 2, y + splitH + 1, w - 4, h - splitH - 3, Lerp565(th->cardTop, th->cardBot, 3, 5), th->cardBot);

    if (accentStripe) {
        FB_GradRectH(x + 3, y + 2, w - 6, 2, th->accentBar1, th->accentBar2);
    }
}

static void FB_Pill(int x, int y, int w, int h, WORD cTop, WORD cBot) {
    WORD darkOut = Lerp565(cBot, RGB565(0, 0, 0), 1, 2);
    WORD rim     = Lerp565(cTop, RGB565(255, 255, 255), 1, 2);
    WORD hi      = Lerp565(cTop, RGB565(255, 255, 255), 2, 5);
    WORD bounce  = Lerp565(cBot, RGB565(255, 255, 255), 1, 6);
    int mid      = h / 2;

    FB_GradRect(x + 2, y, w - 4, 1, darkOut, darkOut);
    FB_GradRect(x + 2, y + h - 1, w - 4, 1, darkOut, darkOut);
    FB_GradRect(x, y + 2, 1, h - 4, darkOut, darkOut);
    FB_GradRect(x + w - 1, y + 2, 1, h - 4, darkOut, darkOut);

    FB_GradRect(x + 2, y + 1, w - 4, 1, rim, rim);
    FB_GradRect(x + 1, y + 2, w - 2, mid - 2, hi, cTop);
    FB_GradRect(x + 1, y + mid, w - 2, h - mid - 2, Lerp565(cTop, cBot, 3, 5), cBot);
    FB_GradRect(x + 2, y + h - 2, w - 4, 1, bounce, bounce);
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

static void FB_Triangle(int x1, int y1, int x2, int y2, int x3, int y3, WORD col) {
    int minY = y1 < y2 ? (y1 < y3 ? y1 : y3) : (y2 < y3 ? y2 : y3);
    int maxY = y1 > y2 ? (y1 > y3 ? y1 : y3) : (y2 > y3 ? y2 : y3);
    for (int y = minY; y <= maxY; y++) {
        if (y < 0 || y >= SCREEN_H) continue;
        int minX = SCREEN_W, maxX = -1;
        int pts[3][2] = { {x1,y1}, {x2,y2}, {x3,y3} };
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            int ay = pts[i][1], by = pts[j][1];
            if ((ay <= y && by >= y) || (by <= y && ay >= y)) {
                int x = (ay == by) ? pts[i][0] : pts[i][0] + ((y - ay) * (pts[j][0] - pts[i][0])) / (by - ay);
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
            }
        }
        if (minX < 0) minX = 0;
        if (maxX >= SCREEN_W) maxX = SCREEN_W - 1;
        for (int x = minX; x <= maxX; x++) g_pPixels[y * SCREEN_W + x] = col;
    }
}

static void FB_ClipCircle(int cx, int cy, int r, WORD col, int minX, int minY, int maxX, int maxY) {
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < minY || py >= maxY || py < 0 || py >= SCREEN_H) continue;
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) {
                int px = cx + dx;
                if (px >= minX && px < maxX && px >= 0 && px < SCREEN_W) {
                    g_pPixels[py * SCREEN_W + px] = col;
                }
            }
        }
    }
}

static void FB_ClipLine(int x0, int y0, int x1, int y1, WORD col, int minX, int minY, int maxX, int maxY) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= minX && x0 < maxX && y0 >= minY && y0 < maxY &&
            x0 >= 0 && x0 < SCREEN_W && y0 >= 0 && y0 < SCREEN_H) {
            g_pPixels[y0 * SCREEN_W + x0] = col;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
/* === END SECTION 5 OF 8 === */





/* === START SECTION 6A-1 OF 8 === */
static void DrawSmoothStar(int cx, int cy, int brightness) {
    if (cx < 2 || cx >= SCREEN_W - 2 || cy < 2 || cy >= SCREEN_H - 2 || brightness <= 0) return;
    int core = 120 + (brightness * 135) / 100;
    int halo = 40 + (brightness * 160) / 100;
    WORD cCore = RGB565(core, core, 255);
    WORD cHalo = RGB565(halo / 2, halo, 220);

    g_pPixels[cy * SCREEN_W + cx] = cCore;
    if (brightness > 35) {
        g_pPixels[(cy - 1) * SCREEN_W + cx] = cHalo;
        g_pPixels[(cy + 1) * SCREEN_W + cx] = cHalo;
        g_pPixels[cy * SCREEN_W + (cx - 1)] = cHalo;
        g_pPixels[cy * SCREEN_W + (cx + 1)] = cHalo;
    }
    if (brightness > 75) {
        g_pPixels[(cy - 2) * SCREEN_W + cx] = cHalo;
        g_pPixels[(cy + 2) * SCREEN_W + cx] = cHalo;
        g_pPixels[cy * SCREEN_W + (cx - 2)] = cHalo;
        g_pPixels[cy * SCREEN_W + (cx + 2)] = cHalo;
    }
}

static void DrawLine565(int x0, int y0, int x1, int y1, WORD col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < SCREEN_W && y0 >= 0 && y0 < SCREEN_H) {
            g_pPixels[y0 * SCREEN_W + x0] = col;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Rich Architectural & Scenic Landmark Artwork per Corridor City */
static void DrawCityLandmark(int x, int y, int w, int h, int routeKm) {
    WORD skyT = (g_themeMode == 2) ? RGB565(28, 118, 208) : RGB565(10, 26, 58);
    WORD skyB = (g_themeMode == 2) ? RGB565(138, 208, 255) : RGB565(34, 78, 142);
    FB_GradRect(x, y, w, h, skyT, skyB);

    if (g_themeMode != 2) {
        DrawSmoothStar(x + 10, y + 8, 70);
        DrawSmoothStar(x + 38, y + 6, 90);
        DrawSmoothStar(x + 68, y + 10, 65);
    }

    WORD stoneHi = RGB565(238, 230, 214);
    WORD stoneLo = RGB565(168, 158, 142);
    WORD roofRed = RGB565(184, 72, 54);
    WORD copper  = RGB565(56, 152, 134);
    WORD winGold = RGB565(255, 216, 108);
    WORD darkCol = RGB565(24, 34, 52);

    if (routeKm <= 12) {
        /* BRASOV: Tampa Mountain + Cable Car Line + Gothic Black Church */
        FB_Triangle(x + 1, y + h - 4, x + 22, y + 14, x + 48, y + h - 4, RGB565(24, 96, 74));
        FB_Triangle(x + 22, y + 14, x + 36, y + h - 4, x + 52, y + h - 4, RGB565(16, 68, 52));
        DrawLine565(x + 22, y + 15, x + 52, y + 36, RGB565(180, 204, 232));
        FB_GradRect(x + 31, y + 23, 5, 4, RGB565(220, 48, 48), RGB565(150, 24, 24));

        FB_GradRect(x + 28, y + 35, 30, h - 39, RGB565(78, 72, 68), RGB565(44, 40, 38));
        FB_Triangle(x + 26, y + 35, x + 43, y + 22, x + 59, y + 35, roofRed);
        for (int wx = 31; wx <= 49; wx += 6) {
            FB_GradRect(x + wx, y + 39, 3, 12, winGold, RGB565(214, 128, 36));
            FB_GradRect(x + wx - 2, y + 36, 1, h - 40, RGB565(98, 92, 86), RGB565(54, 50, 48));
        }
        FB_GradRect(x + 56, y + 19, 12, h - 23, RGB565(88, 82, 76), RGB565(48, 44, 42));
        FB_Triangle(x + 55, y + 19, x + 62, y + 4, x + 69, y + 19, copper);
        FB_Circle(x + 62, y + 25, 3, winGold);
        FB_GradRect(x + 60, y + 33, 4, 8, winGold, RGB565(200, 120, 30));
    } else if (routeKm <= 28) {
        /* PREDEAL: Clabucet Alpine Ski Slopes, Snowcaps & Wooden Chalet */
        FB_Triangle(x + 2, y + h - 4, x + 26, y + 10, x + 54, y + h - 4, RGB565(74, 114, 162));
        FB_Triangle(x + 26, y + 10, x + 54, y + h - 4, x + 36, y + h - 4, RGB565(46, 76, 118));
        FB_Triangle(x + 30, y + h - 4, x + 56, y + 15, x + 76, y + h - 4, RGB565(58, 94, 140));
        FB_Triangle(x + 19, y + 23, x + 26, y + 10, x + 34, y + 23, RGB565(250, 253, 255));
        FB_Triangle(x + 49, y + 26, x + 56, y + 15, x + 63, y + 26, RGB565(250, 253, 255));
        FB_GradRect(x + 14, y + 44, 20, h - 48, RGB565(142, 92, 54), RGB565(96, 60, 34));
        FB_Triangle(x + 11, y + 44, x + 24, y + 36, x + 37, y + 44, RGB565(245, 250, 255));
        FB_GradRect(x + 18, y + 48, 4, 4, winGold, winGold);
        FB_GradRect(x + 26, y + 48, 4, 4, winGold, winGold);
    } else if (routeKm <= 39) {
        /* BUSTENI / AZUGA: Dramatic Bucegi Cliffs & Illuminated Caraiman Cross */
        FB_Triangle(x + 2, y + h - 4, x + 22, y + 21, x + 62, y + h - 4, RGB565(88, 102, 126));
        FB_Triangle(x + 22, y + 21, x + 44, y + h - 4, x + 62, y + h - 4, RGB565(52, 64, 84));
        FB_Circle(x + 22, y + 13, 9, RGB565(42, 74, 124));
        FB_GradRect(x + 21, y + 6, 3, 16, RGB565(255, 255, 255), RGB565(214, 232, 255));
        FB_GradRect(x + 15, y + 11, 15, 2, RGB565(255, 255, 255), RGB565(214, 232, 255));
    } else if (routeKm <= 52) {
        /* SINAIA: Peles Castle Tudor Timber Facade, Turrets & Spires */
        FB_Triangle(x + 2, y + h - 4, x + 18, y + 18, x + 38, y + h - 4, RGB565(24, 88, 68));
        FB_GradRect(x + 14, y + 33, 46, h - 37, stoneHi, stoneLo);
        DrawLine565(x + 16, y + 36, x + 38, y + 48, RGB565(92, 58, 38));
        DrawLine565(x + 38, y + 36, x + 16, y + 48, RGB565(92, 58, 38));
        FB_Triangle(x + 12, y + 33, x + 26, y + 20, x + 40, y + 33, roofRed);
        FB_GradRect(x + 42, y + 18, 11, h - 22, stoneHi, stoneLo);
        FB_Triangle(x + 40, y + 18, x + 47, y + 4, x + 54, y + 18, darkCol);
        FB_GradRect(x + 56, y + 26, 7, h - 30, stoneHi, stoneLo);
        FB_Triangle(x + 55, y + 26, x + 59, y + 15, x + 64, y + 26, darkCol);
        FB_GradRect(x + 20, y + 40, 4, 6, winGold, winGold);
        FB_GradRect(x + 30, y + 40, 4, 6, winGold, winGold);
        FB_GradRect(x + 46, y + 24, 3, 5, winGold, winGold);
    } else if (routeKm <= 98) {
        /* CAMPINA / BREAZA / COMARNIC: Hasdeu Castle & Prahova Valley */
        FB_Circle(x + 20, y + h, 24, RGB565(34, 114, 82));
        FB_Circle(x + 58, y + h, 22, RGB565(26, 94, 68));
        FB_GradRect(x + 24, y + 32, 30, h - 36, stoneHi, stoneLo);
        FB_GradRect(x + 33, y + 20, 12, h - 24, stoneHi, stoneLo);
        FB_Triangle(x + 32, y + 20, x + 39, y + 9, x + 46, y + 20, roofRed);
        FB_GradRect(x + 37, y + 26, 4, 6, winGold, winGold);
    } else if (routeKm <= 135) {
        /* PLOIESTI: Oil Refinery Fractionation Columns, Trusses & Flare */
        FB_GradRect(x + 12, y + 18, 7, h - 22, RGB565(192, 206, 222), RGB565(112, 126, 144));
        FB_GradRect(x + 25, y + 12, 8, h - 16, RGB565(208, 220, 236), RGB565(118, 132, 150));
        FB_GradRect(x + 39, y + 22, 18, h - 26, RGB565(152, 166, 184), RGB565(92, 106, 124));
        DrawLine565(x + 19, y + 24, x + 39, y + 24, RGB565(210, 224, 240));
        DrawLine565(x + 19, y + 34, x + 39, y + 34, RGB565(210, 224, 240));
        FB_GradRect(x + 63, y + 18, 3, h - 22, RGB565(140, 150, 165), RGB565(95, 105, 120));
        FB_Circle(x + 64, y + 13, 5, RGB565(255, 136, 36));
        FB_Circle(x + 64, y + 13, 2, RGB565(255, 240, 140));
    } else {
        /* BUCURESTI: Monumental Palace of the Parliament (Columns, Tiers & Portico) */
        FB_GradRect(x + 5, y + 36, 68, h - 40, stoneHi, stoneLo);
        FB_GradRect(x + 15, y + 26, 48, 10, stoneHi, stoneLo);
        FB_GradRect(x + 26, y + 17, 26, 9, RGB565(248, 242, 228), stoneHi);
        FB_Triangle(x + 25, y + 17, x + 39, y + 11, x + 53, y + 17, stoneHi);
        for (int cx = 9; cx <= 67; cx += 5) {
            FB_GradRect(x + cx, y + 38, 2, 18, RGB565(252, 248, 238), stoneLo);
            if (cx < 65) FB_GradRect(x + cx + 3, y + 41, 2, 4, winGold, winGold);
        }
        for (int cx = 19; cx <= 57; cx += 6) {
            FB_GradRect(x + cx, y + 28, 2, 7, RGB565(252, 248, 238), stoneLo);
        }
    }

    FB_GradRect(x, y + h - 4, w, 4, RGB565(16, 36, 64), RGB565(10, 22, 42));
}
/* === END SECTION 6A-1 OF 8 === */



/* === START SECTION 6A-2 OF 8 === */
static void DrawFluffyCloud(int cx, int cy, int scale, BOOL dark, int minX, int minY, int maxX, int maxY) {
    WORD cShadow = dark ? RGB565(84, 98, 120)  : RGB565(186, 208, 234);
    WORD cMid    = dark ? RGB565(112, 128, 152) : RGB565(224, 238, 252);
    WORD cTop    = dark ? RGB565(142, 158, 182) : RGB565(252, 254, 255);
    int r = (scale < 1) ? 4 : 6;

    FB_ClipCircle(cx - r, cy + 1, r - 1, cShadow, minX, minY, maxX, maxY);
    FB_ClipCircle(cx + r, cy + 1, r - 1, cShadow, minX, minY, maxX, maxY);
    FB_ClipCircle(cx, cy + 1, r, cShadow, minX, minY, maxX, maxY);

    FB_ClipCircle(cx - r + 1, cy, r - 1, cMid, minX, minY, maxX, maxY);
    FB_ClipCircle(cx + r - 1, cy, r - 1, cMid, minX, minY, maxX, maxY);
    FB_ClipCircle(cx - 2, cy - 2, r, cTop, minX, minY, maxX, maxY);
    FB_ClipCircle(cx + 3, cy - 1, r - 1, cTop, minX, minY, maxX, maxY);
}

static void DrawLargeSkyViewport(int x, int y, int w, int h, int hour, DWORD tick) {
    int maxX = x + w, maxY = y + h;
    int riseH = g_sunriseMin / 60;
    int setH  = g_sunsetMin / 60;
    BOOL isDay = (hour >= riseH && hour <= setH);

    int wmo = g_wxValid ? g_wxWmo : 0;
    BOOL isCloudy = (wmo >= 2 && wmo <= 48);
    BOOL isFog    = (wmo >= 45 && wmo <= 48);
    BOOL isRain   = ((wmo >= 51 && wmo <= 67) || (wmo >= 80 && wmo <= 82) || (wmo >= 95));
    BOOL isSnow   = ((wmo >= 71 && wmo <= 77) || (wmo >= 85 && wmo <= 86));
    BOOL isStorm  = (wmo >= 95);

    WORD skyTop, skyBot;
    if (isStorm || isRain) {
        skyTop = isDay ? RGB565(36, 48, 68)  : RGB565(12, 16, 28);
        skyBot = isDay ? RGB565(74, 92, 118) : RGB565(24, 34, 54);
    } else if (isSnow || isCloudy) {
        skyTop = isDay ? RGB565(58, 96, 146) : RGB565(16, 24, 46);
        skyBot = isDay ? RGB565(146, 178, 214) : RGB565(34, 48, 78);
    } else if (hour == riseH || hour == setH) {
        skyTop = RGB565(52, 38, 96);
        skyBot = RGB565(242, 134, 62);
    } else if (isDay) {
        skyTop = RGB565(24, 124, 218);
        skyBot = RGB565(132, 206, 252);
    } else {
        skyTop = RGB565(10, 16, 36);
        skyBot = RGB565(26, 42, 78);
    }

    FB_GradRect(x, y, w, h, skyTop, skyBot);

    if (isStorm && ((tick % 90) == 0 || (tick % 90) == 2)) {
        FB_GradRect(x, y, w, h, RGB565(180, 205, 245), RGB565(110, 135, 185));
    }

    if (isDay && !isRain && !isSnow && !isFog) {
        int span = (setH > riseH) ? (setH - riseH) : 12;
        int pos = hour - riseH;
        int sx = x + 12 + (pos * (w - 24)) / span;
        double arc = sin(((double)pos / (double)span) * PI_F);
        int sy = (y + h - 9) - (int)(arc * (h - 18));

        int pulse = (int)(2.0 * sin((double)tick * 0.08));
        FB_ClipCircle(sx, sy, 10 + pulse, RGB565(255, 180, 56), x, y, maxX, maxY);
        FB_ClipCircle(sx, sy, 7 + (pulse / 2), RGB565(255, 214, 86), x, y, maxX, maxY);
        FB_ClipCircle(sx, sy, 5, RGB565(255, 250, 200), x, y, maxX, maxY);
    } else if (!isDay && !isRain && !isSnow && !isFog) {
        int nightHour = (hour > setH) ? (hour - setH) : (hour + (24 - setH));
        int nightSpan = 24 - (setH - riseH);
        if (nightSpan < 6) nightSpan = 12;
        int mx = x + 14 + ((nightHour % nightSpan) * (w - 28)) / nightSpan;
        int my = y + 14 + ((hour % 3) * 3);

        FB_ClipCircle(mx, my, 10, RGB565(42, 62, 108), x, y, maxX, maxY);
        FB_ClipCircle(mx, my, 8, RGB565(248, 248, 214), x, y, maxX, maxY);
        WORD cutCol = Lerp565(skyTop, skyBot, my - y, h);
        FB_ClipCircle(mx + 4, my - 2, 7, cutCol, x, y, maxX, maxY);

        static const int sxOff[6] = { 10, 24, 40, 56, 66, 18 };
        static const int syOff[6] = {  8, 26,  9, 27, 14, 34 };
        for (int s = 0; s < 6; s++) {
            int starX = x + ((sxOff[s] + hour * 5) % (w - 8)) + 4;
            int starY = y + syOff[s];
            double wave = 0.5 + 0.5 * sin((double)tick * 0.11 + (double)s * 1.3);
            DrawSmoothStar(starX, starY, (int)(wave * 100.0));
        }
    }

    if (isDay || isCloudy || isRain || isSnow) {
        BOOL darkCld = (isRain || isStorm);
        int drift1 = (int)((tick / 3) % (w + 24)) - 12;
        int cy1 = (isCloudy || isRain || isSnow) ? (y + 11) : (y + h - 11);
        DrawFluffyCloud(x + drift1, cy1, 0, darkCld, x, y, maxX, maxY);

        if (isCloudy || isRain || isSnow) {
            int drift2 = (int)(((tick / 4) + 38) % (w + 24)) - 12;
            DrawFluffyCloud(x + drift2, y + 15, 0, darkCld, x, y, maxX, maxY);
        }
    }

    if (isFog) {
        int shift = (int)(3.0 * sin((double)tick * 0.06));
        FB_GradRect(x + 4 + shift, y + 18, w - 12, 3, RGB565(184, 202, 224), RGB565(142, 164, 192));
        FB_GradRect(x + 8 - shift, y + 26, w - 14, 4, RGB565(198, 214, 234), RGB565(152, 174, 202));
    }

    if (isRain) {
        WORD dropCol = RGB565(142, 204, 255);
        for (int r = 0; r < 10; r++) {
            int rx = x + 6 + ((r * 13 + (int)(tick / 2)) % (w - 10));
            int ry = y + 14 + (((int)(tick * 2) + r * 7) % (h - 18));
            FB_ClipLine(rx, ry, rx - 2, ry + 4, dropCol, x, y, maxX, maxY);
        }
    }

    if (isSnow) {
        WORD flakeCol = RGB565(250, 253, 255);
        for (int f = 0; f < 12; f++) {
            int sway = (int)(2.5 * sin((double)tick * 0.08 + (double)f));
            int fx = x + 5 + ((f * 11 + sway + w) % (w - 10));
            int fy = y + 12 + (((int)(tick / 2) + f * 5) % (h - 16));
            if (fx >= x && fx < maxX && fy >= y && fy < maxY) {
                g_pPixels[fy * SCREEN_W + fx] = flakeCol;
                if ((f & 1) == 0 && fx + 1 < maxX) g_pPixels[fy * SCREEN_W + fx + 1] = flakeCol;
            }
        }
    }

    FB_GradRect(x, y + h - 4, w, 4, RGB565(14, 22, 36), RGB565(10, 16, 26));
}
/* === END SECTION 6A-2 OF 8 === */











/* === START SECTION 6B OF 8 === */
static int GetZodiacIndex(int m, int d) {
    if ((m == 3 && d >= 21) || (m == 4 && d <= 19)) return 0;
    if ((m == 4 && d >= 20) || (m == 5 && d <= 20)) return 1;
    if ((m == 5 && d >= 21) || (m == 6 && d <= 20)) return 2;
    if ((m == 6 && d >= 21) || (m == 7 && d <= 22)) return 3;
    if ((m == 7 && d >= 23) || (m == 8 && d <= 22)) return 4;
    if ((m == 8 && d >= 23) || (m == 9 && d <= 22)) return 5;
    if ((m == 9 && d >= 23) || (m == 10 && d <= 22)) return 6;
    if ((m == 10 && d >= 23) || (m == 11 && d <= 21)) return 7;
    if ((m == 11 && d >= 22) || (m == 12 && d <= 21)) return 8;
    if ((m == 12 && d >= 22) || (m == 1 && d <= 19)) return 9;
    if ((m == 1 && d >= 20) || (m == 2 && d <= 18)) return 10;
    return 11;
}

static void DrawObservatoryMoonBox(int x, int y, int w, int h, DWORD slowTick) {
    WORD spaceTop = RGB565(8, 22, 54);
    WORD spaceBot = RGB565(26, 62, 118);
    FB_GradRect(x, y, w, h, spaceTop, spaceBot);

    static const int bgX[14] = { 8, 22, 54, 68, 82, 128, 12, 62, 74, 130, 18, 52, 92, 124 };
    static const int bgY[14] = { 10, 8, 12, 9, 14, 10, 44, 38, 52, 46, 78, 76, 80, 74 };
    for (int b = 0; b < 14; b++) {
        double tw = 0.35 + 0.65 * sin((double)slowTick * 0.22 + (double)b * 0.9);
        DrawSmoothStar(x + bgX[b], y + bgY[b], (int)(tw * 85.0));
    }

    int mcx = x + 36;
    int mcy = y + (h / 2);
    int mr  = 27;

    double phaseRad = ((double)g_moonIllum / 100.0) * PI_F;
    double lx = sin(phaseRad);
    double lz = -cos(phaseRad);

    for (int dy = -mr - 5; dy <= mr + 5; dy++) {
        int py = mcy + dy;
        if (py < y || py >= y + h) continue;
        for (int dx = -mr - 5; dx <= mr + 5; dx++) {
            int px = mcx + dx;
            if (px < x || px >= x + w) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 > mr * mr) {
                if (d2 <= (mr + 5) * (mr + 5)) {
                    int halo = 32 - (int)(sqrt((double)d2) - mr) * 5;
                    if (halo > 6) g_pPixels[py * SCREEN_W + px] = RGB565(halo + 12, halo + 32, halo * 2 + 54);
                }
                continue;
            }

            double nx = (double)dx / (double)mr;
            double ny = (double)dy / (double)mr;
            double nz = sqrt(1.0 - nx * nx - ny * ny);

            double mare = sin(nx * 3.8 + 0.6) * cos(ny * 3.4 - 0.4) + 0.5 * sin((nx + ny) * 5.2);
            double albedo = (mare > 0.25) ? 0.72 : 1.0;

            if ((dx - 3)*(dx - 3) + (dy - 14)*(dy - 14) < 12) albedo = 1.15;
            if ((dx + 9)*(dx + 9) + (dy + 6)*(dy + 6) < 20) albedo = 0.66;

            double diff = nx * lx + nz * lz;
            double light = (diff > 0.0) ? (0.18 + 0.82 * pow(diff, 0.75)) : 0.14;
            double val = light * albedo;
            if (val > 1.0) val = 1.0;

            int r = (int)(val * 248.0);
            int g = (int)(val * 244.0);
            int b = (int)(val * 222.0 + (diff <= 0.0 ? 22.0 : 0.0));
            if (b > 255) b = 255;
            g_pPixels[py * SCREEN_W + px] = RGB565(r, g, b);
        }
    }

    static const int zPts[12][6][2] = {
        { {14,42},{30,28},{48,32},{56,46},{48,46},{30,28} },
        { {12,18},{28,32},{40,38},{56,22},{40,38},{54,54} },
        { {18,14},{46,16},{22,36},{44,38},{18,62},{48,64} },
        { {34,16},{34,36},{16,54},{52,56},{34,36},{34,16} },
        { {50,20},{38,16},{34,28},{44,36},{20,52},{12,62} },
        { {14,24},{28,32},{42,26},{54,38},{36,52},{20,58} },
        { {34,16},{16,36},{52,36},{22,60},{46,60},{34,16} },
        { {52,20},{46,32},{40,42},{28,54},{16,58},{14,48} },
        { {16,38},{34,22},{52,38},{34,54},{16,38},{48,20} },
        { {14,26},{34,32},{54,24},{44,52},{24,50},{14,26} },
        { {14,24},{28,18},{42,26},{24,44},{40,42},{54,54} },
        { {16,20},{22,40},{34,56},{48,42},{54,24},{48,42} }
    };

    int zIdx = GetZodiacIndex(g_roSysTime.wMonth ? g_roSysTime.wMonth : 12,
                              g_roSysTime.wDay ? g_roSysTime.wDay : 5);
    int zx = x + 70;
    int zy = y + 6;
    WORD lineCol = RGB565(92, 168, 242);

    for (int i = 0; i < 5; i++) {
        DrawLine565(zx + zPts[zIdx][i][0], zy + zPts[zIdx][i][1],
                    zx + zPts[zIdx][i+1][0], zy + zPts[zIdx][i+1][1], lineCol);
    }
    for (int i = 0; i < 6; i++) {
        double wv = 0.60 + 0.40 * sin((double)slowTick * 0.25 + (double)i * 1.1);
        DrawSmoothStar(zx + zPts[zIdx][i][0], zy + zPts[zIdx][i][1], (int)(wv * 100.0));
    }
}

static void RenderHeader(const UiTheme *th) {
    g_btns[0].topCol = g_demoMode ? RGB565(136, 58, 164) : (g_hasFix ? RGB565(18, 154, 112) : RGB565(192, 124, 26));
    g_btns[0].botCol = g_demoMode ? RGB565(88, 34, 110)  : (g_hasFix ? RGB565(10, 102, 74)  : RGB565(132, 82, 14));

    SelectObject(g_memDC, g_fntSmall);
    SetTextColor(g_memDC, RGB(255, 255, 255));

    for (int i = 0; i < (int)NUM_BTNS; i++) {
        PillBtn *b = &g_btns[i];
        WORD tC = (g_pressedBtnId == b->id) ? RGB565(255, 255, 255) : b->topCol;
        WORD bC = (g_pressedBtnId == b->id) ? RGB565(140, 210, 255) : b->botCol;
        FB_Pill(b->x, b->y, b->w, b->h, tC, bC);

        if (b->id == BTN_STATUS) {
            int cx = b->x + 11, cy = b->y + 11;
            WORD wCol = RGB565(255, 255, 255);
            if (g_hasFix || g_demoMode) {
                DrawLine565(cx - 3, cy + 1, cx, cy + 4, wCol);
                DrawLine565(cx, cy + 4, cx + 6, cy - 3, wCol);
                DrawLine565(cx - 3, cy + 2, cx, cy + 5, wCol);
                DrawLine565(cx, cy + 5, cx + 6, cy - 2, wCol);
            } else {
                FB_Circle(cx, cy, 5, wCol);
                FB_Circle(cx, cy, 3, b->topCol);
                DrawLine565(cx + 3, cy + 3, cx + 7, cy + 7, wCol);
                DrawLine565(cx + 4, cy + 3, cx + 8, cy + 7, wCol);
            }
        } else if (b->id == BTN_SYNC) {
            int cx = b->x + 14, cy = b->y + 12;
            WORD wCol = RGB565(255, 255, 255);
            FB_Circle(cx, cy, 6, wCol);
            FB_Circle(cx, cy, 4, b->topCol);
            FB_GradRect(cx - 2, cy - 7, 4, 3, b->topCol, b->topCol);
            FB_GradRect(cx - 2, cy + 5, 4, 3, b->botCol, b->botCol);
            DrawLine565(cx + 2, cy - 6, cx + 5, cy - 3, wCol);
            DrawLine565(cx - 2, cy + 6, cx - 5, cy + 3, wCol);
        } else {
            RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
            DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
}
/* === END SECTION 6B OF 8 === */




/* === START SECTION 7A-1 OF 8 === */
static const wchar_t *GetMoonPhaseName(int illum) {
    if (illum <= 4)  return L"New Moon";
    if (illum <= 44) return L"Waxing Crescent";
    if (illum <= 56) return L"First Quarter";
    if (illum <= 95) return L"Waxing Gibbous";
    return L"Full Moon";
}

static const wchar_t *GetZodiacLabel(int idx) {
    static const wchar_t *names[12] = {
        L"Aries (Ram)", L"Taurus (Bull)", L"Gemini (Twins)", L"Cancer (Crab)",
        L"Leo (Lion)", L"Virgo (Maiden)", L"Libra (Scales)", L"Scorpio (Scorpion)",
        L"Sagittarius", L"Capricorn", L"Aquarius", L"Pisces (Fish)"
    };
    return names[idx % 12];
}

static const wchar_t *GetShortWeatherWord(int wmo) {
    if (wmo <= 1) return L"Clear";
    if (wmo <= 3) return L"Cloudy";
    if (wmo <= 48) return L"Fog";
    if ((wmo >= 51 && wmo <= 67) || (wmo >= 80 && wmo <= 82)) return L"Rain";
    if ((wmo >= 71 && wmo <= 77) || (wmo >= 85 && wmo <= 86)) return L"Snow";
    if (wmo >= 95) return L"Storm";
    return L"Clear";
}

static void RenderPageMain(const UiTheme *th) {
    FB_RichCard(8, 36, 304, 84, th, TRUE);

    FB_GradRect(225, 45, 80, 66, th->cardBorder, th->cardBorder);
    DrawCityLandmark(226, 46, 78, 64, g_routeKm);

    SelectObject(g_memDC, g_fntHero);
    RECT rcCity = { 18, 44, 220, 72 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, g_placeText, -1, &rcCity,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntBody);
    RECT rcCoord = { 18, 74, 220, 92 };
    SetTextColor(g_memDC, th->txtSecondary);
    DrawTextW(g_memDC, g_coordText, -1, &rcCoord,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT rcTime = { 18, 94, 220, 112 };
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, g_timeText, -1, &rcTime,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_RichCard(8, 126, 148, 70, th, FALSE);
    DrawLargeSkyViewport(14, 132, 76, 44, g_curHour, g_animTick);

    SelectObject(g_memDC, g_fntSmall);
    wchar_t skyTitle[24];
    wsprintfW(skyTitle, L"SKY %02d:%02d", g_curHour, g_curMin);
    RECT rcSky1 = { 94, 133, 154, 150 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, skyTitle, -1, &rcSky1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t wxLine[24];
    if (g_wxValid) {
        wsprintfW(wxLine, L"%dC %s", g_wxTempC, GetShortWeatherWord(g_wxWmo));
    } else {
        wcscpy(wxLine, (g_themeMode == 2) ? L"Day" : (g_themeMode == 1 ? L"Dusk" : L"Night"));
    }
    RECT rcSky2 = { 94, 151, 154, 168 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, wxLine, -1, &rcSky2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int barX = 14, barW = 136, barY = 183;
    FB_GradRect(barX, barY, barW, 5, th->cardBorder, th->cardBorder);
    int nowMin = g_curHour * 60 + g_curMin;
    if (nowMin >= g_sunriseMin && nowMin <= g_sunsetMin && g_sunsetMin > g_sunriseMin) {
        int sunProg = ((nowMin - g_sunriseMin) * barW) / (g_sunsetMin - g_sunriseMin);
        FB_GradRectH(barX, barY, sunProg, 5, RGB565(250, 204, 21), RGB565(249, 115, 22));
    }

    FB_RichCard(162, 126, 150, 70, th, FALSE);
    SelectObject(g_memDC, g_fntSmall);

    RECT rcSun = { 170, 132, 306, 149 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, g_sunText, -1, &rcSun, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT rcMoon = { 170, 152, 306, 169 };
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, g_moonText, -1, &rcMoon, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t satBuf[40];
    int accM = (g_hdop > 0.1) ? (int)(g_hdop * 5.0 + 0.5) : 0;
    if (accM > 0) wsprintfW(satBuf, L"Sats: %d/12 (~%dm)", g_satInUse, accM);
    else wsprintfW(satBuf, L"Sats: %d/12 ch", g_satInUse);
    RECT rcAcc = { 170, 172, 306, 189 };
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, satBuf, -1, &rcAcc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_RichCard(8, 202, 304, 30, th, FALSE);
    wchar_t stripBuf[64];
    int dayMins = (g_sunsetMin >= g_sunriseMin) ? (g_sunsetMin - g_sunriseMin) : 540;
    int tripT = (int)(g_tripKm * 10.0 + 0.5);
    wsprintfW(stripBuf, L"Alt %d m  |  Day %dh %02dm  |  Trip %d.%d km",
              g_altMeters, dayMins / 60, dayMins % 60, tripT / 10, tripT % 10);
    RECT rcStrip = { 14, 205, 306, 229 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, stripBuf, -1, &rcStrip, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}
/* === END SECTION 7A-1 OF 8 === */




/* === START SECTION 7A-2 OF 8 === */
static void DrawRouteSkyAndMountains(int x, int y, int w, int h, DWORD slowTick) {
    const UiTheme *th = &g_themes[g_themeMode];
    int maxX = x + w, maxY = y + h;

    /* Clear inner sky area of the route viewport */
    FB_GradRect(x, y, w, h, th->cardTop, th->cardBot);

    int trackX = 22, trackW = 276, baseLineY = 166;
    int prevElev = 600;

    int wmo = g_wxValid ? g_wxWmo : 0;
    BOOL isCloudy = (wmo >= 2 && wmo <= 48);
    BOOL isRain   = ((wmo >= 51 && wmo <= 67) || (wmo >= 80 && wmo <= 82) || (wmo >= 95));
    BOOL isSnow   = ((wmo >= 71 && wmo <= 77) || (wmo >= 85 && wmo <= 86));
    BOOL darkCld  = (isRain || wmo >= 95);

    /* Animated Fluffy Drifting Clouds & Precipitation over the Carpathians */
    if (isCloudy || isRain || isSnow || g_themeMode == 2) {
        int count = (isCloudy || isRain || isSnow) ? 3 : 2;
        for (int c = 0; c < count; c++) {
            int speed = (c % 2 == 0) ? 2 : 1;
            int cx = x + (((int)(slowTick * speed) + c * 96) % (w + 40)) - 20;
            int cy = y + 12 + (c % 2) * 7;
            DrawFluffyCloud(cx, cy, 1, darkCld, x, y, maxX, maxY);

            if (isRain) {
                for (int r = -10; r <= 10; r += 5) {
                    int dropOff = ((int)(slowTick * 3) + r + c * 5) % 14;
                    FB_ClipLine(cx + r, cy + 7 + dropOff, cx + r - 3, cy + 12 + dropOff,
                                RGB565(132, 198, 255), x, y, maxX, maxY);
                }
            } else if (isSnow) {
                for (int r = -10; r <= 10; r += 5) {
                    int snowOff = ((int)(slowTick * 2) + r + c * 4) % 16;
                    int sx = cx + r + (int)(2.0 * sin((double)slowTick * 0.2 + r));
                    int sy = cy + 7 + snowOff;
                    if (sx >= x && sx < maxX && sy >= y && sy < maxY) {
                        g_pPixels[sy * SCREEN_W + sx] = RGB565(250, 253, 255);
                    }
                }
            }
        }
    }

    for (int px = 0; px < trackW; px++) {
        int km = (px * TOTAL_ROUTE_KM) / trackW;
        int elev = 85;
        if (km <= 25) elev = 600 + ((1033 - 600) * km) / 25;
        else if (km <= 61) elev = 1033 - ((1033 - 560) * (km - 25)) / 36;
        else if (km <= 111) elev = 560 - ((560 - 155) * (km - 61)) / 50;
        else elev = 155 - ((155 - 85) * (km - 111)) / 55;

        double bgWave = 24.0 * sin((double)px * 0.06 + 1.2) + 12.0 * cos((double)px * 0.13);
        int bgH = ((elev + (int)bgWave) * 90) / 1150;
        if (bgH > 6) FB_GradRect(trackX + px, baseLineY - bgH, 1, bgH, RGB565(42, 78, 126), th->cardBot);

        double ridge = 28.0 * sin((double)px * 0.09) + 10.0 * cos((double)px * 0.21);
        int profElev = elev + (int)ridge;
        if (profElev < 80) profElev = 80;

        int slope = profElev - prevElev;
        prevElev = profElev;

        int barH = (profElev * 84) / 1150;
        if (barH < 6) barH = 6;
        BOOL passed = (km <= g_routeKm);

        WORD rockTop = (slope >= 0)
            ? (passed ? RGB565(64, 188, 146) : RGB565(122, 166, 214))
            : (passed ? RGB565(36, 132, 102) : RGB565(76, 112, 158));
        WORD rockBot = passed ? RGB565(18, 72, 62) : RGB565(30, 52, 86);

        FB_GradRect(trackX + px, baseLineY - barH, 1, barH, rockTop, rockBot);

        if (profElev >= 420 && profElev <= 830 && barH > 14) {
            int treeH = barH / 3;
            WORD pineCol = (slope >= 0) ? RGB565(28, 116, 78) : RGB565(20, 84, 58);
            FB_GradRect(trackX + px, baseLineY - treeH, 1, treeH, pineCol, rockBot);
        }

        if (profElev > 820) {
            int snowH = ((profElev - 820) * 24) / 240;
            if (snowH > barH) snowH = barH;
            WORD snowCol = (slope >= 0) ? RGB565(252, 254, 255) : RGB565(192, 218, 246);
            if (snowH > 0) FB_GradRect(trackX + px, baseLineY - barH, 1, snowH, snowCol, rockTop);
        }
    }

    FB_GradRect(trackX, baseLineY, trackW, 4, th->cardBorder, th->cardBorder);
    int progW = (g_routeKm * trackW) / TOTAL_ROUTE_KM;
    if (progW > trackW) progW = trackW;
    if (progW > 0) FB_GradRectH(trackX, baseLineY, progW, 4, RGB565(72, 232, 168), RGB565(120, 210, 255));

    static const int keyKm[] = { 0, 25, 45, 111, 166 };
    for (int k = 0; k < 5; k++) {
        int kx = trackX + (keyKm[k] * trackW) / TOTAL_ROUTE_KM;
        WORD dotCol = g_keyVisited[k] ? RGB565(72, 232, 168) : RGB565(150, 185, 225);
        FB_Circle(kx, baseLineY + 2, 4, dotCol);
    }

    int curX = trackX + progW;
    FB_Circle(curX, baseLineY + 2, 10, RGB565(112, 86, 36));
    FB_Circle(curX, baseLineY + 2, 7, RGB565(255, 212, 100));
    FB_Circle(curX, baseLineY + 2, 3, RGB565(255, 255, 255));
}

static void RenderPageRoute(const UiTheme *th) {
    FB_RichCard(8, 36, 304, 196, th, TRUE);

    SelectObject(g_memDC, g_fntMetric);
    RECT rcNow = { 18, 42, 205, 64 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, g_placeText, -1, &rcNow, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntSmall);
    wchar_t altTag[40];
    if (g_wxValid) wsprintfW(altTag, L"%dC %s | %dm", g_wxTempC, GetShortWeatherWord(g_wxWmo), g_altMeters);
    else wsprintfW(altTag, L"Elev: %d m", g_altMeters);
    RECT rcAlt = { 195, 44, 302, 62 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, altTag, -1, &rcAlt, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    DrawRouteSkyAndMountains(14, 66, 292, 106, g_animTick / 5);

    int trackX = 22, trackW = 276, baseLineY = 166;
    static const int keyKm[] = { 0, 25, 45, 111, 166 };
    static const int lblShift[] = { 0, -4, 4, 0, 0 };
    static const wchar_t *keyNames[] = { L"BV", L"PRE", L"SIN", L"PL", L"B" };
    SelectObject(g_memDC, g_fntSmall);

    for (int k = 0; k < 5; k++) {
        int kx = trackX + (keyKm[k] * trackW) / TOTAL_ROUTE_KM + lblShift[k];
        RECT rcK = { kx - 22, baseLineY + 7, kx + 22, baseLineY + 21 };
        SetTextColor(g_memDC, g_keyVisited[k] ? th->txtGood : th->txtSecondary);
        DrawTextW(g_memDC, keyNames[k], -1, &rcK, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT rcArr = { kx - 22, baseLineY + 21, kx + 22, baseLineY + 35 };
        SetTextColor(g_memDC, g_keyVisited[k] ? th->txtAccent : th->txtSecondary);
        DrawTextW(g_memDC, g_keyArrTime[k], -1, &rcArr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    wchar_t distStr[64];
    int toBuc = TOTAL_ROUTE_KM - g_routeKm;
    if (toBuc < 0) toBuc = 0;
    wsprintfW(distStr, L"Brasov: %d km   |   Bucuresti: %d km", g_routeKm, toBuc);
    RECT rcDist = { 14, 208, 306, 226 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, distStr, -1, &rcDist, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}
/* === END SECTION 7A-2 OF 8 === */











/* === START SECTION 7B-1 OF 8 === */
static WORD C7M_Le16(const BYTE *p) {
    return (WORD)(p[0] | ((unsigned)p[1] << 8));
}

static DWORD C7M_Le32(const BYTE *p) {
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

static void FreeOfflineMap(void) {
    if (g_c7mData) {
        free(g_c7mData);
        g_c7mData = NULL;
    }
    g_c7mSize = 0;
    g_c7mFeatures = 0;
}

static BOOL TryLoadC7mFile(const wchar_t *path, const wchar_t *shortName) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;

    DWORD sz = GetFileSize(h, NULL);
    BYTE hdr[25];
    DWORD got = 0;
    if (sz < 25 || sz > (3u * 1024u * 1024u) || !ReadFile(h, hdr, 25, &got, NULL) || got != 25 ||
        memcmp(hdr, "C7MP", 4) != 0 || hdr[4] != 1) {
        CloseHandle(h);
        return FALSE;
    }

    BYTE *buf = (BYTE *)malloc(sz);
    if (!buf) {
        CloseHandle(h);
        return FALSE;
    }
    SetFilePointer(h, 0, NULL, FILE_BEGIN);
    if (!ReadFile(h, buf, sz, &got, NULL) || got != sz) {
        free(buf);
        CloseHandle(h);
        return FALSE;
    }
    CloseHandle(h);

    FreeOfflineMap();
    g_c7mData     = buf;
    g_c7mSize     = sz;
    g_c7mMinLat   = (int)C7M_Le32(buf + 5);
    g_c7mMinLon   = (int)C7M_Le32(buf + 9);
    g_c7mMaxLat   = (int)C7M_Le32(buf + 13);
    g_c7mMaxLon   = (int)C7M_Le32(buf + 17);
    g_c7mFeatures = C7M_Le32(buf + 21);
    wcsncpy(g_c7mName, shortName, 31);
    g_c7mName[31] = L'\0';
    return TRUE;
}

static void EnsureOfflineMapLoaded(void) {
    if (g_c7mData) return;
    if (TryLoadC7mFile(L"\\Storage Card\\brasov.c7m", L"brasov.c7m")) return;
    if (TryLoadC7mFile(L"\\Storage Card\\Maps\\brasov.c7m", L"brasov.c7m")) return;
    if (TryLoadC7mFile(L"\\My Flash Disk\\brasov.c7m", L"brasov.c7m")) return;

    WIN32_FIND_DATAW fd;
    const wchar_t *dirs[2] = { L"\\Storage Card\\*.c7m", L"\\Storage Card\\Maps\\*.c7m" };
    const wchar_t *base[2] = { L"\\Storage Card", L"\\Storage Card\\Maps" };
    for (int d = 0; d < 2; d++) {
        HANDLE hf = FindFirstFileW(dirs[d], &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            wchar_t full[MAX_PATH];
            wsprintfW(full, L"%s\\%s", base[d], fd.cFileName);
            FindClose(hf);
            if (TryLoadC7mFile(full, fd.cFileName)) return;
        }
    }
}

static void CenterMapOnGps(void) {
    if (!g_c7mData || g_c7mMaxLon <= g_c7mMinLon || g_c7mMaxLat <= g_c7mMinLat) return;
    int latE7 = (int)(g_curLat * 10000000.0);
    int lonE7 = (int)(g_curLon * 10000000.0);
    int u = (int)(((LONGLONG)(lonE7 - g_c7mMinLon) * 65535) / (g_c7mMaxLon - g_c7mMinLon));
    int v = (int)(((LONGLONG)(g_c7mMaxLat - latE7) * 65535) / (g_c7mMaxLat - g_c7mMinLat));
    if (u >= 0 && u <= 65535 && v >= 0 && v <= 65535) {
        g_mapCx = u;
        g_mapCy = v;
    } else {
        g_mapCx = 32768;
        g_mapCy = 32768;
    }
}

static WORD C7M_FeatureColor(int type) {
    switch (type) {
        case 1:  return RGB565(250, 212, 118); /* Highway / Trunk */
        case 2:  return RGB565(136, 168, 204); /* Residential Street */
        case 3:  return RGB565(246, 178, 84);  /* Primary / Secondary */
        case 4:  return RGB565(64, 172, 236);  /* Water / River */
        case 5:  return RGB565(48, 138, 96);   /* Park / Forest */
        case 6:  return RGB565(118, 136, 162); /* Railway */
        default: return RGB565(255, 238, 152); /* POI */
    }
}

static void ProjectMapPt(int u, int v, int midX, int midY, int span, int *outX, int *outY) {
    *outX = midX + (((u - g_mapCx) * SCREEN_W) / span);
    *outY = midY + (((v - g_mapCy) * SCREEN_H) / span);
}

static void RenderPageMap(const UiTheme *th) {
    EnsureOfflineMapLoaded();

    int mx = 0, my = 0, mw = SCREEN_W, mh = SCREEN_H;
    int maxX = SCREEN_W, maxY = SCREEN_H;

    if (g_mapViewMode == 1) {
        FB_GradRect(0, 0, SCREEN_W, SCREEN_H, RGB565(10, 18, 34), RGB565(16, 28, 52));
    } else {
        FB_GradRect(0, 0, SCREEN_W, SCREEN_H, RGB565(12, 26, 46), RGB565(18, 38, 66));
    }

    if (!g_c7mData) {
        SelectObject(g_memDC, g_fntMetric);
        RECT r1 = { 0, 96, SCREEN_W, 120 };
        SetTextColor(g_memDC, th->txtPrimary);
        DrawTextW(g_memDC, L"Offline Vector Map (brasov.c7m)", -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(g_memDC, g_fntSmall);
        RECT r2 = { 0, 124, SCREEN_W, 146 };
        SetTextColor(g_memDC, th->txtSecondary);
        DrawTextW(g_memDC, L"Copy brasov.c7m to \\Storage Card\\Maps\\", -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        return;
    }

    int span = 65536 / g_mapZoom;
    if (span < 128) span = 128;
    int midX = mw / 2;
    int midY = mh / 2;
    int cullMargin = span;
    int visMinU = g_mapCx - cullMargin, visMaxU = g_mapCx + cullMargin;
    int visMinV = g_mapCy - cullMargin, visMaxV = g_mapCy + cullMargin;

    BYTE lblGrid[10][8];
    memset(lblGrid, 0, sizeof(lblGrid));

    const BYTE *p = g_c7mData + 25;
    const BYTE *end = g_c7mData + g_c7mSize;

    for (DWORD i = 0; i < g_c7mFeatures; i++) {
        if (p + 4 > end) break;
        int type = p[0];
        int nPts = C7M_Le16(p + 1);
        int nLen = p[3];
        p += 4;
        if (nPts < 1 || nPts > 1024 || nLen > 64 || p + nLen + (nPts * 4) > end) break;

        const char *lbl = (const char *)p;
        p += nLen;

        if (type == 2 && g_mapZoom <= 2) {
            p += nPts * 4;
            continue;
        }

        WORD col = C7M_FeatureColor(type);
        if (g_mapViewMode == 1 && (type == 2 || type == 3)) {
            col = RGB565(42, 64, 92);
        } else if (g_mapViewMode == 1 && (type == 6 || type == 7)) {
            col = RGB565(255, 224, 102);
        }

        int u0 = C7M_Le16(p), v0 = C7M_Le16(p + 2);
        if (u0 < visMinU || u0 > visMaxU || v0 < visMinV || v0 > visMaxV) {
            p += nPts * 4;
            continue;
        }
        int x0, y0;
        ProjectMapPt(u0, v0, midX, midY, span, &x0, &y0);
        p += 4;

        if (type == 7) {
            int rad = (g_mapViewMode == 1) ? 3 : 2;
            FB_ClipCircle(x0, y0, rad, col, mx, my, maxX, maxY);
        } else {
            int px = x0, py = y0;
            int minBx = x0, maxBx = x0, minBy = y0, maxBy = y0;
            int extrudeH = (g_mapZoom >= 32) ? 12 : ((g_mapZoom >= 8) ? 7 : 4);

            for (int j = 1; j < nPts; j++) {
                int nx, ny;
                ProjectMapPt(C7M_Le16(p), C7M_Le16(p + 2), midX, midY, span, &nx, &ny);
                p += 4;

                if (nx < minBx) minBx = nx;
                if (nx > maxBx) maxBx = nx;
                if (ny < minBy) minBy = ny;
                if (ny > maxBy) maxBy = ny;



                if (type == 1 || (type == 3 && g_mapZoom >= 8)) {
                    WORD casing = Lerp565(col, RGB565(0, 0, 0), 3, 4);
                    FB_ClipLine(px, py - 1, nx, ny - 1, casing, mx, my, maxX, maxY);
                    FB_ClipLine(px, py + 2, nx, ny + 2, casing, mx, my, maxX, maxY);
                }
                FB_ClipLine(px, py, nx, ny, col, mx, my, maxX, maxY);
                if (type == 1 || (type == 3 && g_mapZoom >= 4) || (type == 6 && g_mapViewMode == 1)) {
                    FB_ClipLine(px, py + 1, nx, ny + 1, Lerp565(col, RGB565(255, 255, 255), 1, 5), mx, my, maxX, maxY);
                }
                px = nx;
                py = ny;
            }


        }

        BOOL showLbl = FALSE;
        if (nLen > 0 && x0 > 12 && x0 < SCREEN_W - 80 && y0 > 38 && y0 < SCREEN_H - 16) {
            if (g_mapViewMode == 1 && (type == 6 || type == 7) && g_mapZoom >= 4) showLbl = TRUE;
            else if (type == 1 && g_mapZoom >= 4) showLbl = TRUE;
            else if ((type == 2 || type == 3) && g_mapZoom >= 16) showLbl = TRUE;
        }

        if (showLbl) {
            int gx = x0 / 40;
            int gy = y0 / 24;
            if (gx >= 0 && gx < 8 && gy >= 0 && gy < 10 && !lblGrid[gy][gx] && (gx == 7 || !lblGrid[gy][gx + 1])) {
                lblGrid[gy][gx] = 1;
                if (gx < 7) lblGrid[gy][gx + 1] = 1;

                const char *clean = lbl;
                int clen = nLen;
                if (clen > 7 && _strnicmp(clean, "Strada ", 7) == 0) {
                    clean += 7;
                    clen -= 7;
                }

                wchar_t wLbl[28];
                int k = 0;
                while (k < clen && k < 22) { wLbl[k] = (BYTE)clean[k]; k++; }
                wLbl[k] = L'\0';

                {
                    int pillW = k * 6 + 10;
                    if (pillW > 116) pillW = 116;
                    WORD pTop = (type == 6 || type == 7) ? RGB565(46, 36, 16) : RGB565(14, 26, 46);
                    WORD pBot = (type == 6 || type == 7) ? RGB565(28, 20, 8)  : RGB565(8, 16, 30);
                    FB_Pill(x0 + 2, y0 - 7, pillW, 14, pTop, pBot);
                    SelectObject(g_memDC, g_fntSmall);
                    RECT rL = { x0 + 6, y0 - 7, x0 + pillW + 2, y0 + 7 };
                    SetTextColor(g_memDC, (type == 6 || type == 7) ? RGB(255, 236, 140) : RGB(236, 248, 255));
                    DrawTextW(g_memDC, wLbl, -1, &rL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }
            }
        }
    }

    int latE7 = (int)(g_curLat * 10000000.0);
    int lonE7 = (int)(g_curLon * 10000000.0);
    if (latE7 >= g_c7mMinLat && latE7 <= g_c7mMaxLat && lonE7 >= g_c7mMinLon && lonE7 <= g_c7mMaxLon) {
        int u = (int)(((LONGLONG)(lonE7 - g_c7mMinLon) * 65535) / (g_c7mMaxLon - g_c7mMinLon));
        int v = (int)(((LONGLONG)(g_c7mMaxLat - latE7) * 65535) / (g_c7mMaxLat - g_c7mMinLat));
        int gx, gy;
        ProjectMapPt(u, v, midX, midY, span, &gx, &gy);
        {
            int errMeters = (int)(g_hdop * 3.5 + 0.5);
            if (errMeters < 3) errMeters = 3;
            int hdopPx = (errMeters * g_mapZoom) / 35;
            if (hdopPx < 10) hdopPx = 10;
            if (hdopPx > 46) hdopPx = 46;
            int pulseR = 8 + (int)((GetTickCount() / 220) % 4);

            FB_ClipCircle(gx, gy, hdopPx, RGB565(16, 54, 88), mx, my, maxX, maxY);
            FB_ClipCircle(gx, gy, pulseR, RGB565(26, 114, 168), mx, my, maxX, maxY);
            FB_ClipCircle(gx, gy, 6, RGB565(145, 36, 48), mx, my, maxX, maxY);
            FB_ClipCircle(gx, gy, 4, RGB565(255, 84, 96), mx, my, maxX, maxY);
            FB_ClipCircle(gx, gy, 2, RGB565(255, 255, 255), mx, my, maxX, maxY);

            wchar_t accTxt[24];
            wsprintfW(accTxt, L"\x00B1%dm", errMeters);
            FB_Pill(252, 36, 60, 22, RGB565(20, 68, 114), RGB565(12, 40, 72));
            SelectObject(g_memDC, g_fntSmall);
            SetTextColor(g_memDC, RGB(170, 238, 255));
            RECT rAcc = { 252, 36, 312, 58 };
            DrawTextW(g_memDC, accTxt, -1, &rAcc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    if (g_mapHudUntil == 0 || GetTickCount() < g_mapHudUntil) {
        FB_Pill(8, 36, 26, 22, RGB565(28, 76, 134), RGB565(16, 44, 84));
        FB_Pill(38, 36, 26, 22, RGB565(28, 76, 134), RGB565(16, 44, 84));
        FB_Pill(68, 36, 36, 22, RGB565(20, 124, 94), RGB565(12, 78, 58));
        FB_Pill(108, 36, 68, 22, RGB565(112, 82, 34), RGB565(72, 50, 18));

        SelectObject(g_memDC, g_fntSmall);
        SetTextColor(g_memDC, RGB(255, 255, 255));
        RECT rM = { 8, 36, 34, 58 }, rP = { 38, 36, 64, 58 }, rG = { 68, 36, 104, 58 }, rV = { 108, 36, 176, 58 };
        DrawTextW(g_memDC, L"-", -1, &rM, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(g_memDC, L"+", -1, &rP, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(g_memDC, L"GPS", -1, &rG, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(g_memDC, g_mapViewMode ? L"LANDMRK" : L"STREETS", -1, &rV, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        wchar_t zInfo[32];
        wsprintfW(zInfo, L"%dx", g_mapZoom);
        RECT rZ = { 260, 36, 312, 58 };
        SetTextColor(g_memDC, th->txtAccent);
        DrawTextW(g_memDC, zInfo, -1, &rZ, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}
/* === END SECTION 7B-1 OF 8 === */


/* === START SECTION 7B-2 OF 8 === */
static void RenderPageSkyAlmanac(const UiTheme *th) {
    FB_RichCard(8, 36, 304, 104, th, TRUE);
    DrawObservatoryMoonBox(14, 42, 138, 92, g_animTick / 5);

    int zIdx = GetZodiacIndex(g_roSysTime.wMonth ? g_roSysTime.wMonth : 12,
                              g_roSysTime.wDay ? g_roSysTime.wDay : 5);

    SelectObject(g_memDC, g_fntSmall);
    RECT rcZTop = { 158, 42, 305, 57 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"ZODIAC CONSTELLATION", -1, &rcZTop, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntMetric);
    RECT rcZName = { 158, 57, 305, 76 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, GetZodiacLabel(zIdx), -1, &rcZName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(g_memDC, g_fntSmall);
    wchar_t mPhase[36];
    wsprintfW(mPhase, L"%s (%d%%)", GetMoonPhaseName(g_moonIllum), g_moonIllum);
    RECT rcM1 = { 158, 78, 305, 95 };
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, mPhase, -1, &rcM1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t mLoc[40];
    wsprintfW(mLoc, L"Sky Over: %s", g_placeText);
    RECT rcM2 = { 158, 97, 305, 114 };
    SetTextColor(g_memDC, th->txtSecondary);
    DrawTextW(g_memDC, mLoc, -1, &rcM2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int dayMins = (g_sunsetMin >= g_sunriseMin) ? (g_sunsetMin - g_sunriseMin) : 540;
    wchar_t mDay[40];
    wsprintfW(mDay, L"Daylight: %dh %02dm", dayMins / 60, dayMins % 60);
    RECT rcM3 = { 158, 115, 305, 132 };
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, mDay, -1, &rcM3, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_RichCard(8, 146, 148, 86, th, FALSE);
    RECT rcSolHdr = { 16, 152, 150, 168 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"SOLAR EPHEMERIS", -1, &rcSolHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t b1[32], b2[32], b3[32];
    wsprintfW(b1, L"Sunrise:    %02d:%02d", g_sunriseMin / 60, g_sunriseMin % 60);
    wsprintfW(b2, L"Solar Noon: %02d:%02d", g_solarNoonMin / 60, g_solarNoonMin % 60);
    wsprintfW(b3, L"Sunset:     %02d:%02d", g_sunsetMin / 60, g_sunsetMin % 60);

    RECT r1 = { 16, 170, 150, 187 };
    RECT r2 = { 16, 188, 150, 205 };
    RECT r3 = { 16, 206, 150, 223 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, b1, -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(g_memDC, th->txtGood);
    DrawTextW(g_memDC, b2, -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, b3, -1, &r3, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FB_RichCard(162, 146, 150, 86, th, FALSE);
    RECT rcPhoHdr = { 170, 152, 306, 168 };
    SetTextColor(g_memDC, th->txtAccent);
    DrawTextW(g_memDC, L"LIGHT WINDOWS", -1, &rcPhoHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int amGoldEnd = (g_sunriseMin + 45) % 1440;
    int pmGoldBeg = (g_sunsetMin - 45 + 1440) % 1440;
    int blueEnd   = (g_sunsetMin + 35) % 1440;

    wchar_t p1[36], p2[36], p3[36];
    wsprintfW(p1, L"AM: %02d:%02d-%02d:%02d", g_sunriseMin/60, g_sunriseMin%60, amGoldEnd/60, amGoldEnd%60);
    wsprintfW(p2, L"PM: %02d:%02d-%02d:%02d", pmGoldBeg/60, pmGoldBeg%60, g_sunsetMin/60, g_sunsetMin%60);
    wsprintfW(p3, L"Blue: %02d:%02d-%02d:%02d", g_sunsetMin/60, g_sunsetMin%60, blueEnd/60, blueEnd%60);

    RECT pr1 = { 170, 170, 306, 187 };
    RECT pr2 = { 170, 188, 306, 205 };
    RECT pr3 = { 170, 206, 306, 223 };
    SetTextColor(g_memDC, th->txtPrimary);
    DrawTextW(g_memDC, p1, -1, &pr1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(g_memDC, p2, -1, &pr2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(g_memDC, th->txtSpeed);
    DrawTextW(g_memDC, p3, -1, &pr3, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    /* Live Polar Orbital Sky-Dome Radar (shown ONLY when satellites talk to Mio or DEMO is active) */
    if (g_satCount > 0 || g_demoMode) {
        int rcx = 264, rcy = 172, rRad = 36;
        FB_Circle(rcx, rcy, rRad + 2, RGB565(42, 92, 148));
        FB_Circle(rcx, rcy, rRad,     RGB565(10, 22, 42));
        FB_Circle(rcx, rcy, rRad / 2, RGB565(22, 48, 82));
        DrawLine565(rcx - rRad, rcy, rcx + rRad, rcy, RGB565(24, 52, 88));
        DrawLine565(rcx, rcy - rRad, rcx, rcy + rRad, RGB565(24, 52, 88));

        int count = g_satCount > 0 ? g_satCount : 6;
        for (int s = 0; s < count; s++) {
            int elev = g_satCount > 0 ? g_sats[s].elev : (25 + s * 10);
            int azim = g_satCount > 0 ? g_sats[s].azim : ((s * 62 + (int)(g_animTick / 4)) % 360);
            int snr  = g_satCount > 0 ? g_sats[s].snr  : (32 + (s % 3) * 8);
            double dist = ((90.0 - (double)elev) / 90.0) * (double)(rRad - 5);
            double radA = (double)azim * 3.14159265 / 180.0;
            int sx = rcx + (int)(sin(radA) * dist);
            int sy = rcy - (int)(cos(radA) * dist);
            WORD sCol = (snr >= 35) ? RGB565(80, 255, 150) : ((snr >= 20) ? RGB565(255, 220, 88) : RGB565(255, 110, 96));
            FB_Circle(sx, sy, (snr >= 35) ? 3 : 2, sCol);
        }
    }
}

static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;
    const UiTheme *th = &g_themes[g_themeMode];

    FB_GradRect(0, 0, SCREEN_W, SCREEN_H, th->bgTop, th->bgBot);

    if (g_activePage == 0) g_btns[1].label = L"1/4 ROUTE";
    else if (g_activePage == 1) g_btns[1].label = L"2/4 SKY";
    else if (g_activePage == 2) g_btns[1].label = L"3/4 MAP";
    else g_btns[1].label = L"4/4 MAIN";

    g_btns[3].label = g_demoMode ? L"LIVE" : L"DEMO";

    if (g_activePage == 3) {
        RenderPageMap(th);
        if (g_mapHudUntil == 0 || GetTickCount() < g_mapHudUntil) {
            RenderHeader(th);
        }
    } else {
        RenderHeader(th);
        if (g_activePage == 0) RenderPageMain(th);
        else if (g_activePage == 1) RenderPageRoute(th);
        else RenderPageSkyAlmanac(th);
    }

    if (g_toastUntilTick != 0 && GetTickCount() < g_toastUntilTick) {
        FB_Pill(26, 202, 268, 28, RGB565(22, 118, 168), RGB565(12, 68, 108));
        SelectObject(g_memDC, g_fntSmall);
        RECT rcToast = { 26, 202, 294, 230 };
        SetTextColor(g_memDC, RGB(255, 255, 255));
        DrawTextW(g_memDC, g_footText, -1, &rcToast, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (g_toastUntilTick != 0) {
        g_toastUntilTick = 0;
    }

    BitBlt(hdcTarget, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
    g_dirty = FALSE;
}
/* === END SECTION 7B-2 OF 8 === */









/* === START SECTION 8A OF 8 === */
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
    RefreshOfflineWeather(st.wYear, st.wMonth, st.wDay, st.wHour, g_routeKm);
    ComputeAlmanac(g_curLat, g_curLon, st.wYear, st.wMonth, st.wDay, FALSE);
    UpdateSolarTheme(st.wHour, st.wMinute);
}
/* === END SECTION 8A OF 8 === */





/* === START SECTION 8B OF 8 === */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            InitGraphics(hwnd);
            InitHapticClick();
    InitHardwareLeds();
            SetTimer(hwnd, 1, 16, NULL);
            SetTimer(hwnd, 2, 500, NULL);
            PostMessage(hwnd, WM_APP + 1, 0, 0);
            return 0;
        case WM_APP + 1:
            AutoFindGps();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_TIMER: {
            if (wParam == 1) {
                if (g_activePage == 3) return 0; /* Zero idle CPU wakeups on Map page */
                g_animTick++;
                if (g_activePage == 0 && (g_animTick % 2 == 0) && g_pPixels) {
                    DrawLargeSkyViewport(14, 132, 76, 44, g_curHour, g_animTick);
                    HDC hdc = GetDC(hwnd);
                    BitBlt(hdc, 14, 132, 76, 44, g_memDC, 14, 132, SRCCOPY);
                    ReleaseDC(hwnd, hdc);
                } else if (g_activePage == 1 && (g_animTick % 8 == 0) && g_pPixels) {
                    DrawRouteSkyAndMountains(14, 66, 292, 106, g_animTick / 8);
                    HDC hdc = GetDC(hwnd);
                    BitBlt(hdc, 14, 66, 292, 106, g_memDC, 14, 66, SRCCOPY);
                    ReleaseDC(hwnd, hdc);
                } else if (g_activePage == 2 && (g_animTick % 8 == 0) && g_pPixels) {
                    DrawObservatoryMoonBox(14, 42, 138, 92, g_animTick / 8);
                    HDC hdc = GetDC(hwnd);
                    BitBlt(hdc, 14, 42, 138, 92, g_memDC, 14, 42, SRCCOPY);
                    ReleaseDC(hwnd, hdc);
                }
            } else if (wParam == 2) {
                if (g_demoMode) {
                    StepDemoSimulation();
                } else {
                    PollGpsData();
    UpdateHardwareLeds();
                }

                if (g_hasFix || g_demoMode) {
                    SystemIdleTimerReset();
                }

                if (g_exitAfterSync && g_lastSyncTick != 0) {
                    PostQuitMessage(0);
                    return 0;
                }

                if (g_activePage == 3 && g_mapHudUntil != 0 && GetTickCount() >= g_mapHudUntil) {
                    g_mapHudUntil = 1;
                    g_dirty = TRUE;
                }
                if (g_dirty) {
                    HDC hdc = GetDC(hwnd);
                    RenderFrame(hdc);
                    ReleaseDC(hwnd, hdc);
                }
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            g_touchStartX = tx;
            g_mapDragging = FALSE;
            SetCapture(hwnd);

            if (g_activePage == 3 && g_mapHudUntil != 0 && GetTickCount() >= g_mapHudUntil) {
                if (ty <= 58) {
                    g_mapHudUntil = GetTickCount() + 4000;
                    g_touchStartX = -1;
                    ReleaseCapture();
                    g_dirty = TRUE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
            }

            for (int i = 0; i < (int)NUM_BTNS; i++) {
                PillBtn *b = &g_btns[i];
                if (tx >= b->x && tx <= (b->x + b->w) && ty >= b->y && ty <= (b->y + b->h)) {
                    TriggerHapticClick();
                    g_pressedBtnId = b->id;
                    g_touchStartX = -1;
                    g_dirty = TRUE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    UpdateWindow(hwnd);
                    if (b->id == BTN_PAGE) {
                        g_activePage = (g_activePage + 1) % 4;
                        if (g_activePage == 3) g_mapHudUntil = GetTickCount() + 3500;
                    } else if (b->id == BTN_ETA) {
                        UpdateEtaDisplay();
                        ShowToast(g_etaText, 4000);
                    } else if (b->id == BTN_DEMO) {
                        g_demoMode = !g_demoMode;
                        g_etaAutoShown = FALSE;
                        if (g_demoMode) {
                            g_demoStep = 0;
                            StepDemoSimulation();
                            ShowToast(g_etaText, 4000);
                        } else {
                            wcscpy(g_placeText, L"Brasov");
                            AutoFindGps();
                        }
                    } else if (b->id == BTN_SYNC) {
                        SyncSystemAndLauncherClock(FALSE);
                    } else if (b->id == BTN_STATUS) {
                        wchar_t diag[64];
                        int hd10 = (int)(g_hdop * 10.0 + 0.5);
                        if (g_demoMode) {
                            wcscpy(diag, L"DEMO Mode: Simulated 3D Fix (8/12 Sats)");
                        } else if (g_hasFix) {
                            wsprintfW(diag, L"%dD Fix | Sats %d/%d | HDOP %d.%d | COM%d:",
                                      g_fixDim, g_satInUse, g_satInView, hd10 / 10, hd10 % 10, g_gpsPortNum);
                        } else if (g_gpsPortNum > 0) {
                            wsprintfW(diag, L"Searching Sky on COM%d: (%d/%d Sats)",
                                      g_gpsPortNum, g_satInUse, g_satInView);
                        } else {
                            wcscpy(diag, L"No GPS Port Locked - Tap SCAN");
                        }
                        ShowToast(diag, 4000);
                    } else if (b->id == BTN_SCAN) {
                        g_demoMode = FALSE;
                        wcscpy(g_placeText, L"Scanning...");
                        g_dirty = TRUE;
                        InvalidateRect(hwnd, NULL, FALSE);
                        UpdateWindow(hwnd);
                        AutoFindGps();
                    } else if (b->id == BTN_EXIT) {
                        PostQuitMessage(0);
                    }
                    g_dirty = TRUE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
            }

            if (g_activePage == 3) {
                BOOL hudVisible = (g_mapHudUntil == 0 || GetTickCount() < g_mapHudUntil);
                if (!hudVisible && ty <= 36) {
                    g_mapHudUntil = GetTickCount() + 3500;
                    g_touchStartX = -1;
                    ReleaseCapture();
                    g_dirty = TRUE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (hudVisible) {
                    g_mapHudUntil = GetTickCount() + 3500;
                    if (ty >= 34 && ty <= 60 && tx >= 6 && tx <= 180) {
                        TriggerHapticClick();
                        if (tx <= 35) {
                            if (g_mapZoom > 1) g_mapZoom /= 2;
                        } else if (tx <= 65) {
                            if (g_mapZoom < 128) g_mapZoom *= 2;
                        } else if (tx <= 105) {
                            CenterMapOnGps();
                        } else {
                            g_mapViewMode = (g_mapViewMode + 1) % 2;
                        }
                        g_touchStartX = -1;
                        ReleaseCapture();
                        g_dirty = TRUE;
                        InvalidateRect(hwnd, NULL, FALSE);
                        return 0;
                    }
                }
                g_mapDragging = TRUE;
                g_mapDragSx = tx;
                g_mapDragSy = ty;
                g_mapDragCx = g_mapCx;
                g_mapDragCy = g_mapCy;
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (g_mapDragging && g_activePage == 3 && g_c7mData) {
                int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
                int span = 65536 / g_mapZoom;
                int ncx = g_mapDragCx - ((tx - g_mapDragSx) * span) / 292;
                int ncy = g_mapDragCy - ((ty - g_mapDragSy) * span) / 184;
                if (ncx < 0) ncx = 0; else if (ncx > 65535) ncx = 65535;
                if (ncy < 0) ncy = 0; else if (ncy > 65535) ncy = 65535;
                g_mapCx = ncx;
                g_mapCy = ncy;
                HDC hdc = GetDC(hwnd);
                RenderFrame(hdc);
                ReleaseDC(hwnd, hdc);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int tx = (short)LOWORD(lParam);
            ReleaseCapture();
            if (g_pressedBtnId != 0) {
                g_pressedBtnId = 0;
                g_dirty = TRUE;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            if (g_mapDragging) {
                g_mapDragging = FALSE;
                g_touchStartX = -1;
                return 0;
            }
            if (g_touchStartX >= 0) {
                int dx = tx - g_touchStartX;
                if (dx < -35) {
                    g_activePage = (g_activePage + 1) % 4;
                        if (g_activePage == 3) g_mapHudUntil = GetTickCount() + 3500;
                    g_dirty = TRUE;
                    InvalidateRect(hwnd, NULL, FALSE);
                } else if (dx > 35) {
                    g_activePage = (g_activePage + 3) % 4;
                    g_dirty = TRUE;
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
            KillTimer(hwnd, 2);
            CloseGpsPort();
            FreeOfflineMap();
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
    if (lpCmdLine && wcsstr(lpCmdLine, L"autosync")) {
        g_exitAfterSync = TRUE;
    }

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"C710_GPS_Class";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710_GPS_Class", L"C710 GPS",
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
/* === END SECTION 8 OF 8 === */




