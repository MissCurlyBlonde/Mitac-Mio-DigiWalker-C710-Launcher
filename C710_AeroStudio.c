#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * DISPLAY & PALETTE CONSTANTS (MiTAC Mio C710 / Windows CE GDI)
 * ========================================================================= */
#define PORT_W              240
#define PORT_H              320
#define LAND_W              320
#define LAND_H              240
#define MAX_PIXELS          (320 * 240)

#define RGB565(r, g, b)     ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

typedef struct {
    BITMAPINFOHEADER bmiHeader;
    DWORD            bmiMasks[3];
} BITMAPINFO_RGB565;

enum {
    TAB_SYSTEM = 0,
    TAB_RADIOS = 1,
    TAB_IOLAB  = 2,
    TAB_ARCADE = 3
};

enum {
    BTN_ID_EXIT = 100,
    BTN_ID_ROTATE,
    BTN_ID_TAB_SYS,
    BTN_ID_TAB_RAD,
    BTN_ID_TAB_IO,
    BTN_ID_TAB_ARC,
    BTN_ID_WAKE_RADIOS,
    BTN_ID_GPS_HOTSTART,
    BTN_ID_LAUNCH_TCPMP
};

typedef struct {
    int id;
    RECT rc;
    WCHAR label[32];
    bool isToggle;
    bool toggledOn;
} AeroButton;

/* =========================================================================
 * DIAGNOSTIC LOGGING (\Storage Card\c710_aero_log.txt or \Temp\...)
 * ========================================================================= */
static FILE *g_logFile = NULL;

static void LogOpen(void) {
    g_logFile = _wfopen(L"\\Storage Card\\c710_aero_log.txt", L"w");
    if (!g_logFile) {
        g_logFile = _wfopen(L"\\Temp\\c710_aero_log.txt", L"w");
    }
    if (g_logFile) {
        fprintf(g_logFile, "=== C710 Aero Studio Log ===\n");
        fflush(g_logFile);
    }
}

static void LogStep(const char *msg) {
    if (g_logFile) {
        fprintf(g_logFile, "%s\n", msg);
        fflush(g_logFile);
    }
}

static void LogClose(void) {
    if (g_logFile) {
        fprintf(g_logFile, "=== Clean Exit ===\n");
        fclose(g_logFile);
        g_logFile = NULL;
    }
}

/* =========================================================================
 * APPLICATION STATE & DIBSECTION SURFACE
 * ========================================================================= */
static HWND g_hWnd = NULL;
static HDC g_hdcMem = NULL;
static HBITMAP g_hDib = NULL;
static HBITMAP g_hOldBmp = NULL;
static uint16_t *g_dibBits = NULL;

static int g_uiW = LAND_W;
static int g_uiH = LAND_H;
static bool g_isLandscape = true;

static int g_activeTab = TAB_SYSTEM;
static int g_pressedBtnId = -1;
static bool g_running = true;
static DWORD g_fps = 0;

static AeroButton g_buttons[12];
static int g_buttonCount = 0;

static HANDLE g_hGps = INVALID_HANDLE_VALUE;
static HANDLE g_hTmc = INVALID_HANDLE_VALUE;
static char g_gpsNmea[80]   = "Waiting for SiRFstarIII...";
static char g_gpsFix[80]    = "No Fix Yet (Warm Acquire)";
static char g_tmcStatus[64] = "COM1 TMC: Ready";
static char g_btStatus[64]  = "TI BRF6150: Ready";

static int g_shipX = 140;
static int g_shipY = 120;
static int g_starX[18];
static int g_starY[18];
static int g_arcadeScore = 0;
static bool g_stylusDragging = false;
static int g_stylusX = 160;
static int g_stylusY = 120;

/* Simple 5x7 Bitmap Font */
static const uint8_t g_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x63,0x13,0x08,0x64,0x63}, /* '%' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}  /* 'Z' */
};

static int GlyphIdx(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == ' ') return 0;
    if (c >= '0' && c <= '9') return 1 + (c - '0');
    if (c == ':') return 11;
    if (c == '.') return 12;
    if (c == '/') return 13;
    if (c == '-') return 14;
    if (c == '+') return 15;
    if (c == '%') return 16;
    static const char alpha[] = "ABCDEFGHIKLMNOPRSTUVWXYZ";
    int i;
    for (i = 0; alpha[i]; i++) if (alpha[i] == c) return 17 + i;
    return 0;
}

static void DrawText5x7(int x, int y, const char *str, uint16_t col) {
    int i, cx, cy;
    for (i = 0; str[i]; i++) {
        int idx = GlyphIdx(str[i]);
        for (cx = 0; cx < 5; cx++) {
            uint8_t bits = g_font5x7[idx][cx];
            int px = x + i * 6 + cx;
            if ((unsigned)px >= (unsigned)g_uiW) continue;
            for (cy = 0; cy < 7; cy++) {
                if ((bits >> cy) & 1) {
                    int py = y + cy;
                    if ((unsigned)py < (unsigned)g_uiH) {
                        g_dibBits[py * g_uiW + px] = col;
                    }
                }
            }
        }
    }
}

static void FillRect565(int x, int y, int w, int h, uint16_t col) {
    int px, py;
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > g_uiW) ? g_uiW : (x + w);
    int y1 = (y + h > g_uiH) ? g_uiH : (y + h);
    for (py = y0; py < y1; py++) {
        uint16_t *row = g_dibBits + py * g_uiW;
        for (px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

static void DrawBox565(int x, int y, int w, int h, uint16_t fillTop, uint16_t fillBot, uint16_t border) {
    int py;
    for (py = 0; py < h; py++) {
        int t = (h > 1) ? (py * 255) / (h - 1) : 0;
        int r1 = (fillTop >> 11) & 0x1F, g1 = (fillTop >> 5) & 0x3F, b1 = fillTop & 0x1F;
        int r2 = (fillBot >> 11) & 0x1F, g2 = (fillBot >> 5) & 0x3F, b2 = fillBot & 0x1F;
        int r = r1 + ((r2 - r1) * t) / 255;
        int g = g1 + ((g2 - g1) * t) / 255;
        int b = b1 + ((b2 - b1) * t) / 255;
        uint16_t c = (uint16_t)((r << 11) | (g << 5) | b);
        FillRect565(x, y + py, w, 1, c);
    }
    /* Border */
    FillRect565(x, y, w, 1, border);
    FillRect565(x, y + h - 1, w, 1, border);
    FillRect565(x, y, 1, h, border);
    FillRect565(x + w - 1, y, 1, h, border);
}

static BOOL RecreateDib(HDC hdcRef, int w, int h) {
    if (g_hdcMem && g_hOldBmp) {
        SelectObject(g_hdcMem, g_hOldBmp);
        g_hOldBmp = NULL;
    }
    if (g_hDib) {
        DeleteObject(g_hDib);
        g_hDib = NULL;
    }
    if (!g_hdcMem) {
        g_hdcMem = CreateCompatibleDC(hdcRef);
        if (!g_hdcMem) return FALSE;
    }

    BITMAPINFO_RGB565 bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = w;
    bmi.bmiHeader.biHeight      = -h;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 16;
    bmi.bmiHeader.biCompression = BI_BITFIELDS;
    bmi.bmiMasks[0]             = 0x0000F800u;
    bmi.bmiMasks[1]             = 0x000007E0u;
    bmi.bmiMasks[2]             = 0x0000001Fu;

    g_dibBits = NULL;
    g_hDib = CreateDIBSection(g_hdcMem, (const BITMAPINFO *)&bmi, DIB_RGB_COLORS,
                              (void **)&g_dibBits, NULL, 0);
    if (!g_hDib || !g_dibBits) {
        g_dibBits = NULL;
        return FALSE;
    }
    g_hOldBmp = (HBITMAP)SelectObject(g_hdcMem, g_hDib);
    return TRUE;
}

static void AddBtn(int id, int x, int y, int w, int h, const WCHAR *label, bool isToggle, bool toggledOn) {
    if (g_buttonCount >= 12) return;
    AeroButton *b = &g_buttons[g_buttonCount++];
    b->id = id;
    b->rc.left = x;
    b->rc.top = y;
    b->rc.right = x + w;
    b->rc.bottom = y + h;
    wcsncpy(b->label, label, 31);
    b->label[31] = L'\0';
    b->isToggle = isToggle;
    b->toggledOn = toggledOn;
}

static void RebuildButtons(void) {
    g_buttonCount = 0;

    /* Large guaranteed EXIT button in bottom-right corner */
    if (g_isLandscape) {
        AddBtn(BTN_ID_EXIT,   260, 184, 56, 26, L"EXIT", false, false);
        AddBtn(BTN_ID_ROTATE, 244,   4, 72, 18, L"PORT", true, false);
    } else {
        AddBtn(BTN_ID_EXIT,   180, 266, 56, 26, L"EXIT", false, false);
        AddBtn(BTN_ID_ROTATE, 164,   4, 72, 18, L"LAND", true, true);
    }

    /* Bottom Tabs */
    int tabY = g_uiH - 24;
    int margin = 4;
    int gap = 3;
    int tabW = (g_uiW - (margin * 2) - (gap * 3)) / 4;

    AddBtn(BTN_ID_TAB_SYS, margin + (tabW + gap) * 0, tabY, tabW, 20, L"SYS", true, g_activeTab == TAB_SYSTEM);
    AddBtn(BTN_ID_TAB_RAD, margin + (tabW + gap) * 1, tabY, tabW, 20, L"RAD", true, g_activeTab == TAB_RADIOS);
    AddBtn(BTN_ID_TAB_IO,  margin + (tabW + gap) * 2, tabY, tabW, 20, L"IO",  true, g_activeTab == TAB_IOLAB);
    AddBtn(BTN_ID_TAB_ARC, margin + (tabW + gap) * 3, tabY, tabW, 20, L"ARC", true, g_activeTab == TAB_ARCADE);

    /* Action Buttons inside Tabs */
    if (g_activeTab == TAB_RADIOS) {
        AddBtn(BTN_ID_WAKE_RADIOS, 16, g_uiH - 56, 112, 22, L"WAKE GPS", false, false);
        AddBtn(BTN_ID_GPS_HOTSTART, 134, g_uiH - 56, 112, 22, L"HOTSTART", false, false);
    } else if (g_activeTab == TAB_IOLAB) {
        AddBtn(BTN_ID_LAUNCH_TCPMP, 16, g_uiH - 56, 136, 22, L"LAUNCH TCPMP", false, false);
    }
}

static void ApplyOrientation(bool landscape) {
    g_isLandscape = landscape;
    g_uiW = landscape ? LAND_W : PORT_W;
    g_uiH = landscape ? LAND_H : PORT_H;

    if (g_hWnd) {
        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, g_uiW, g_uiH, SWP_SHOWWINDOW);
        HDC hdc = GetDC(g_hWnd);
        if (hdc) {
            RecreateDib(hdc, g_uiW, g_uiH);
            ReleaseDC(g_hWnd, hdc);
        }
    }
    RebuildButtons();
}

static void SendSerialCmd(HANDLE hPort, const char *cmd) {
    if (hPort == INVALID_HANDLE_VALUE || !cmd) return;
    DWORD written = 0;
    WriteFile(hPort, cmd, (DWORD)strlen(cmd), &written, NULL);
    FlushFileBuffers(hPort);
}

static void WakeRadiosSafe(void) {
    if (g_hGps == INVALID_HANDLE_VALUE) {
        g_hGps = CreateFileW(L"COM2:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    }
    if (g_hGps != INVALID_HANDLE_VALUE) {
        DCB dcb;
        memset(&dcb, 0, sizeof(dcb));
        dcb.DCBlength = sizeof(dcb);
        GetCommState(g_hGps, &dcb);
        dcb.BaudRate = 4800;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        SetCommState(g_hGps, &dcb);

        COMMTIMEOUTS to;
        memset(&to, 0, sizeof(to));
        to.ReadIntervalTimeout = MAXDWORD;
        SetCommTimeouts(g_hGps, &to);

        SendSerialCmd(g_hGps, "$PSRF101,0,0,0,0,0,0,12,2*16\r\n");
        strcpy(g_gpsFix, "SIRF AWAKE - ACQUIRING");
    } else {
        strcpy(g_gpsFix, "COM2 BUSY OR UNAVAIL");
    }

    if (g_hTmc == INVALID_HANDLE_VALUE) {
        g_hTmc = CreateFileW(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    }
    if (g_hTmc != INVALID_HANDLE_VALUE) {
        DCB dcb;
        memset(&dcb, 0, sizeof(dcb));
        dcb.DCBlength = sizeof(dcb);
        GetCommState(g_hTmc, &dcb);
        dcb.BaudRate = 38400;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        SetCommState(g_hTmc, &dcb);

        COMMTIMEOUTS to;
        memset(&to, 0, sizeof(to));
        to.ReadIntervalTimeout = MAXDWORD;
        SetCommTimeouts(g_hTmc, &to);
        strcpy(g_tmcStatus, "COM1 TMC OPEN 38400");
    } else {
        strcpy(g_tmcStatus, "COM1 TMC BUSY OR UNAVAIL");
    }
}

static void PollRadiosSafe(void) {
    if (g_hGps != INVALID_HANDLE_VALUE) {
        static char acc[128];
        static int len = 0;
        char buf[64];
        DWORD n = 0;
        if (ReadFile(g_hGps, buf, sizeof(buf), &n, NULL) && n > 0) {
            for (DWORD i = 0; i < n; i++) {
                char c = buf[i];
                if (c == '\r' || c == '\n') {
                    if (len > 6) {
                        acc[len] = '\0';
                        strncpy(g_gpsNmea, acc, sizeof(g_gpsNmea) - 1);
                        g_gpsNmea[sizeof(g_gpsNmea) - 1] = '\0';
                    }
                    len = 0;
                } else if (len < (int)sizeof(acc) - 1 && c >= 32 && c <= 126) {
                    acc[len++] = c;
                }
            }
        }
    }
}

static void InitStars(void) {
    int i;
    for (i = 0; i < 18; i++) {
        g_starX[i] = (i * 43 + 17) % 280 + 12;
        g_starY[i] = (i * 29 + 33) % 140 + 36;
    }
}

static void ExecuteAction(int id) {
    switch (id) {
        case BTN_ID_EXIT:
            LogStep("EXIT tapped");
            g_running = false;
            PostQuitMessage(0);
            break;
        case BTN_ID_ROTATE:
            ApplyOrientation(!g_isLandscape);
            break;
        case BTN_ID_TAB_SYS:
            g_activeTab = TAB_SYSTEM;
            RebuildButtons();
            break;
        case BTN_ID_TAB_RAD:
            g_activeTab = TAB_RADIOS;
            RebuildButtons();
            break;
        case BTN_ID_TAB_IO:
            g_activeTab = TAB_IOLAB;
            RebuildButtons();
            break;
        case BTN_ID_TAB_ARC:
            g_activeTab = TAB_ARCADE;
            RebuildButtons();
            break;
        case BTN_ID_WAKE_RADIOS:
            WakeRadiosSafe();
            break;
        case BTN_ID_GPS_HOTSTART:
            if (g_hGps != INVALID_HANDLE_VALUE) {
                SendSerialCmd(g_hGps, "$PSRF101,0,0,0,0,0,0,12,1*15\r\n");
                strcpy(g_gpsFix, "SIRF HOTSTART SENT");
            }
            break;
        case BTN_ID_LAUNCH_TCPMP: {
            PROCESS_INFORMATION pi;
            memset(&pi, 0, sizeof(pi));
            if (CreateProcessW(L"\\Storage Card\\TCPMP\\PLAYER.EXE", NULL, NULL, NULL,
                               FALSE, 0, NULL, NULL, NULL, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
            break;
        }
        default:
            break;
    }
}

static void RenderFrame(HDC hdcTarget) {
    if (!g_hdcMem || !g_dibBits || !hdcTarget) return;

    /* Backdrop */
    DrawBox565(0, 0, g_uiW, g_uiH, RGB565(16, 38, 66), RGB565(8, 15, 26), RGB565(45, 95, 145));

    /* Top Bar */
    DrawBox565(0, 0, g_uiW, 26, RGB565(34, 58, 86), RGB565(16, 28, 44), RGB565(85, 165, 235));
    DrawText5x7(10, 10, g_isLandscape ? "C710 AERO STUDIO (320X240)" : "C710 AERO (240X320)", RGB565(235, 248, 255));

    /* Main Panel */
    int panelH = g_uiH - 58;
    DrawBox565(6, 30, g_uiW - 12, panelH, RGB565(24, 38, 54), RGB565(12, 20, 30), RGB565(75, 145, 215));

    if (g_activeTab == TAB_SYSTEM) {
        MEMORYSTATUS ms;
        memset(&ms, 0, sizeof(ms));
        ms.dwLength = sizeof(ms);
        GlobalMemoryStatus(&ms);

        char b1[64], b2[64], b3[64];
        _snprintf(b1, sizeof(b1) - 1, "FPS: %lu", (unsigned long)g_fps);
        _snprintf(b2, sizeof(b2) - 1, "FREE RAM: %lu KB", (unsigned long)(ms.dwAvailPhys / 1024));
        _snprintf(b3, sizeof(b3) - 1, "TOTAL RAM: %lu KB", (unsigned long)(ms.dwTotalPhys / 1024));
        b1[63] = b2[63] = b3[63] = '\0';

        DrawText5x7(14, 40, "SYSTEM TELEMETRY", RGB565(135, 215, 255));
        DrawText5x7(14, 56, b1, RGB565(150, 245, 195));
        DrawText5x7(14, 70, b2, RGB565(235, 245, 255));
        DrawText5x7(14, 84, b3, RGB565(190, 215, 235));
    } else if (g_activeTab == TAB_RADIOS) {
        DrawText5x7(14, 40, "RADIOS (COM1 / COM2)", RGB565(135, 215, 255));
        DrawText5x7(14, 56, g_gpsFix, RGB565(255, 225, 130));
        DrawText5x7(14, 70, g_gpsNmea, RGB565(195, 220, 240));
        DrawText5x7(14, 86, g_tmcStatus, RGB565(145, 240, 215));
        DrawText5x7(14, 102, g_btStatus, RGB565(165, 210, 255));
    } else if (g_activeTab == TAB_IOLAB) {
        DrawText5x7(14, 40, "IO & APP LAUNCHER", RGB565(135, 215, 255));
        DrawText5x7(14, 56, "SAFE GDI MODE ACTIVE", RGB565(150, 245, 195));
        DrawText5x7(14, 70, "LOG: C710 AERO LOG.TXT", RGB565(210, 225, 240));
    } else if (g_activeTab == TAB_ARCADE) {
        if (g_stylusDragging) {
            g_shipX = g_stylusX - 8;
            g_shipY = g_stylusY - 8;
        }
        int i;
        for (i = 0; i < 18; i++) {
            g_starX[i] -= (i % 3) + 2;
            if (g_starX[i] < 12) {
                g_starX[i] = g_uiW - 14;
                g_arcadeScore++;
            }
            FillRect565(g_starX[i], g_starY[i], 2, 2, RGB565(220, 242, 255));
        }
        FillRect565(g_shipX, g_shipY, 16, 10, RGB565(110, 210, 255));
        char sc[48];
        _snprintf(sc, sizeof(sc) - 1, "SCORE: %d", g_arcadeScore);
        sc[47] = '\0';
        DrawText5x7(14, 40, sc, RGB565(150, 245, 195));
    }

    /* Buttons */
    int bIdx;
    for (bIdx = 0; bIdx < g_buttonCount; bIdx++) {
        const AeroButton *btn = &g_buttons[bIdx];
        bool pressed = (btn->id == g_pressedBtnId);
        int bw = btn->rc.right - btn->rc.left;
        int bh = btn->rc.bottom - btn->rc.top;

        uint16_t topC = RGB565(165, 215, 248);
        uint16_t botC = RGB565(58, 125, 178);
        uint16_t brdC = RGB565(190, 235, 255);

        if (btn->id == BTN_ID_EXIT) {
            topC = pressed ? RGB565(140, 22, 28) : RGB565(225, 52, 62);
            botC = pressed ? RGB565(90, 12, 16) : RGB565(155, 22, 30);
            brdC = RGB565(255, 210, 210);
        } else if (pressed || btn->toggledOn) {
            topC = RGB565(95, 215, 175);
            botC = RGB565(32, 125, 92);
        }

        DrawBox565(btn->rc.left, btn->rc.top, bw, bh, topC, botC, brdC);

        char asciiLbl[32];
        int k = 0;
        while (btn->label[k] && k < 31) {
            asciiLbl[k] = (char)(btn->label[k] & 0x7F);
            k++;
        }
        asciiLbl[k] = '\0';
        int tx = btn->rc.left + ((bw - (k * 6)) / 2);
        int ty = btn->rc.top + ((bh - 7) / 2);
        DrawText5x7(tx, ty, asciiLbl, RGB565(255, 255, 255));
    }

    BitBlt(hdcTarget, 0, 0, g_uiW, g_uiH, g_hdcMem, 0, 0, SRCCOPY);
}

static int HitTest(int x, int y) {
    POINT pt = { x, y };
    int i;
    for (i = 0; i < g_buttonCount; i++) {
        if (PtInRect(&g_buttons[i].rc, pt)) return g_buttons[i].id;
    }
    return -1;
}

static LRESULT CALLBACK AeroProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            g_stylusDragging = true;
            g_stylusX = x;
            g_stylusY = y;
            g_pressedBtnId = HitTest(x, y);
            SetCapture(hWnd);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            g_stylusX = x;
            g_stylusY = y;
            if (g_pressedBtnId != -1 && HitTest(x, y) != g_pressedBtnId) {
                g_pressedBtnId = -1;
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            ReleaseCapture();
            g_stylusDragging = false;
            int hit = HitTest(x, y);
            if (g_pressedBtnId != -1 && hit == g_pressedBtnId) {
                ExecuteAction(hit);
            }
            g_pressedBtnId = -1;
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE || wParam == VK_F12) {
                LogStep("Key exit");
                g_running = false;
                PostQuitMessage(0);
            }
            return 0;
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    (void)lpCmdLine;
    (void)nCmdShow;

    LogOpen();
    LogStep("Starting C710 Aero Studio");

    InitStars();

    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    g_isLandscape = (scrW >= scrH);
    g_uiW = g_isLandscape ? LAND_W : PORT_W;
    g_uiH = g_isLandscape ? LAND_H : PORT_H;
    RebuildButtons();

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = AeroProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"C710_Aero_Class";
    RegisterClassW(&wc);

    g_hWnd = CreateWindowExW(WS_EX_TOPMOST, L"C710_Aero_Class", L"C710 Aero Studio",
                             WS_POPUP | WS_VISIBLE, 0, 0, g_uiW, g_uiH,
                             NULL, NULL, hInst, NULL);
    if (!g_hWnd) {
        LogStep("ERROR: CreateWindowExW failed");
        LogClose();
        return 1;
    }

    ShowWindow(g_hWnd, SW_SHOW);
    SetForegroundWindow(g_hWnd);

    HDC hdc = GetDC(g_hWnd);
    if (!RecreateDib(hdc, g_uiW, g_uiH)) {
        LogStep("ERROR: RecreateDib failed");
        if (hdc) ReleaseDC(g_hWnd, hdc);
        DestroyWindow(g_hWnd);
        LogClose();
        return 1;
    }

    LogStep("Entering main loop");
    MSG msg;
    DWORD frames = 0;
    DWORD tick0 = GetTickCount();

    while (g_running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        PollRadiosSafe();
        RenderFrame(hdc);

        frames++;
        DWORD now = GetTickCount();
        if (now - tick0 >= 1000) {
            g_fps = frames;
            frames = 0;
            tick0 = now;
        }
        Sleep(1);
    }

    LogStep("Cleaning up");
    if (g_hGps != INVALID_HANDLE_VALUE) CloseHandle(g_hGps);
    if (g_hTmc != INVALID_HANDLE_VALUE) CloseHandle(g_hTmc);
    if (g_hdcMem && g_hOldBmp) SelectObject(g_hdcMem, g_hOldBmp);
    if (g_hDib) DeleteObject(g_hDib);
    if (g_hdcMem) DeleteDC(g_hdcMem);
    if (hdc) ReleaseDC(g_hWnd, hdc);
    if (g_hWnd) DestroyWindow(g_hWnd);
    LogClose();
    return 0;
}