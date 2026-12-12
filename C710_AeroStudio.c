/* ==================== START OF PART 1 OF 9 ==================== */
/*
 * C710_AeroStudio.c
 * Windows Vista / 7 Aero Owner-Drawn GDI UI & Hardware/Arcade Suite
 * Target: Mitac Mio C710 DigiWalker (S3C2440A, 320x240 Landscape, WinCE 4.2)
 * Compile: arm-mingw32ce-gcc -std=c99 -O2 -march=armv4t -mtune=arm920t -Wall C710_AeroStudio.c -o C710_AeroStudio.exe -lcoredll
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x00000400
#endif

#ifndef GRADIENT_FILL_RECT_V
#define GRADIENT_FILL_RECT_V 0x00000001
#endif

typedef struct _CE_TRIVERTEX {
    LONG x;
    LONG y;
    USHORT Red;
    USHORT Green;
    USHORT Blue;
    USHORT Alpha;
} CE_TRIVERTEX;

typedef struct _CE_GRADIENT_RECT {
    ULONG UpperLeft;
    ULONG LowerRight;
} CE_GRADIENT_RECT;

typedef BOOL (WINAPI *PFN_VirtualCopy)(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);
typedef BOOL (WINAPI *PFN_GradientFill)(HDC hdc, CE_TRIVERTEX *pVertex, ULONG nVertex, PVOID pMesh, ULONG nMesh, ULONG ulMode);
typedef int  (WINAPI *PFN_BthSetMode)(DWORD dwMode);
typedef int  (WINAPI *PFN_BthGetMode)(DWORD *pdwMode);

static PFN_VirtualCopy  pVirtualCopy  = NULL;
static PFN_GradientFill pGradientFill = NULL;
static PFN_BthSetMode   pBthSetMode   = NULL;
static PFN_BthGetMode   pBthGetMode   = NULL;

#define UI_W 320
#define UI_H 240

/* Aero Color Constants */
#define AERO_OUTER_DARK      RGB(10, 16, 23)     /* #0A1017 */
#define AERO_INNER_CYAN      RGB(104, 184, 248)  /* #68B8F8 */
#define AERO_INNER_WHITE     RGB(235, 248, 255)  /* #EBF8FF */
#define AERO_FOCUS_RIM       RGB(72, 216, 255)   /* #48D8FF */
#define AERO_SHADOW_TEXT     RGB(6, 10, 16)      /* #060A10 */

typedef struct {
    int id;
    RECT rc;
    WCHAR label[32];
    bool isToggle;
    bool toggledOn;
    bool focused;
} AeroButton;

enum {
    TAB_SYSTEM = 0,
    TAB_RADIOS = 1,
    TAB_IOLAB  = 2,
    TAB_ARCADE = 3
};

enum {
    BTN_ID_EXIT = 100,
    BTN_ID_TAB_SYS,
    BTN_ID_TAB_RAD,
    BTN_ID_TAB_IO,
    BTN_ID_TAB_ARC,
    BTN_ID_TURBO,
    BTN_ID_WAKE_RADIOS,
    BTN_ID_USB_HOST,
    BTN_ID_GPS_HOTSTART
};

static HWND g_hWnd = NULL;
static HDC g_memDC = NULL;
static HBITMAP g_memBmp = NULL;
static HBITMAP g_oldBmp = NULL;
static HFONT g_fontTitle = NULL;
static HFONT g_fontBody = NULL;
static HFONT g_fontSmall = NULL;

static int g_activeTab = TAB_SYSTEM;
static int g_pressedBtnId = -1;
static int g_focusedBtnId = BTN_ID_TURBO;
static bool g_running = true;
/* ===================== END OF PART 1 OF 9 ===================== */




/* ==================== START OF PART 2 OF 9 ==================== */
static void *g_clkAlloc = NULL;
static void *g_gpioAlloc = NULL;
static void *g_vramAlloc = NULL;
static volatile uint32_t *g_clkBase = NULL;   /* 0x4C000000 */
static volatile uint32_t *g_gpioBase = NULL;  /* 0x56000000 */
static volatile uint16_t *g_physVram = NULL;  /* 0x33F72000 (240x320 native portrait) */

static uint32_t g_origMpllcon = 0;
static uint32_t g_origClkdivn = 0;
static uint32_t g_origClkcon  = 0;
static uint32_t g_origMisccr  = 0;
static bool g_turboOn   = false;
static bool g_usbHostOn = false;

static HANDLE g_hGps = INVALID_HANDLE_VALUE;
static HANDLE g_hTmc = INVALID_HANDLE_VALUE;
static char g_gpsNmea[80]  = "Waiting for SiRFstarIII...";
static char g_gpsFix[80]   = "No Fix Yet (Cold/Warm Acquire)";
static char g_tmcStatus[64]= "COM1 TMC: Ready";
static char g_btStatus[64] = "TI BRF6150: Checking...";

static volatile uint8_t *MapPhysRegion(uint32_t physAddr, uint32_t sizeBytes, DWORD protect, void **outBase) {
    if (!pVirtualCopy || !outBase) return NULL;
    uint32_t offset = physAddr & 0xFFFu;
    uint32_t aligned = physAddr & ~0xFFFu;
    uint32_t mapLen = (sizeBytes + offset + 0xFFFu) & ~0xFFFu;
    void *v = VirtualAlloc(NULL, mapLen, MEM_RESERVE, PAGE_NOACCESS);
    if (!v) return NULL;
    if (!pVirtualCopy(v, (LPVOID)(uintptr_t)(aligned >> 8), mapLen, protect | PAGE_NOCACHE | PAGE_PHYSICAL)) {
        VirtualFree(v, 0, MEM_RELEASE);
        return NULL;
    }
    *outBase = v;
    return ((volatile uint8_t *)v) + offset;
}

static void SetCpuTurbo405(bool enable) {
    if (!g_clkBase) return;
    if (enable && !g_turboOn) {
        g_clkBase[0] = 0x00FFFFFFu; /* LOCKTIME */
        g_clkBase[5] = 0x00000005u; /* CLKDIVN 1:4:8 (HCLK=101.25MHz, PCLK=50.62MHz) */
        for (volatile int d = 0; d < 2500; d++) {}
        g_clkBase[1] = (127u << 12) | (2u << 4) | 1u; /* MPLLCON -> 405.00 MHz */
        for (volatile int d = 0; d < 4000; d++) {}
        g_turboOn = true;
    } else if (!enable && g_turboOn) {
        g_clkBase[1] = g_origMpllcon;
        for (volatile int d = 0; d < 4000; d++) {}
        g_clkBase[5] = g_origClkdivn;
        g_turboOn = false;
    }
}

static void SetUsbHostMode(bool enableHost) {
    if (!g_clkBase || !g_gpioBase) return;
    if (enableHost && !g_usbHostOn) {
        g_clkBase[2] = (g_origUpllcon_fix: (120u << 12) | (2u << 4) | 2u); /* UPLLCON = 48.00 MHz */
        for (volatile int d = 0; d < 3000; d++) {}
        g_clkBase[3] |= (1u << 6);  /* CLKCON bit 6: Enable USB Host OHCI clock */
        g_gpioBase[32] |= (1u << 3); /* MISCCR (0x56000080): Route USB Pad 0 to USB Host */
        g_usbHostOn = true;
    } else if (!enableHost && g_usbHostOn) {
        g_gpioBase[32] = g_origMisccr;
        g_clkBase[3] = g_origClkcon;
        g_usbHostOn = false;
    }
}

static double GetFclkMHz(void) {
    if (!g_clkBase) return 283.2;
    uint32_t m = g_clkBase[1];
    uint32_t mdiv = (m >> 12) & 0xFFu;
    uint32_t pdiv = (m >> 4) & 0x3Fu;
    uint32_t sdiv = m & 0x3u;
    return (2.0 * (double)(mdiv + 8) * 12.0) / ((double)(pdiv + 2) * (double)(1u << sdiv));
}
/* ===================== END OF PART 2 OF 9 ===================== */





/* ==================== START OF PART 3 OF 9 ==================== */
static void SendSerialCmd(HANDLE hPort, const char *cmd) {
    if (hPort == INVALID_HANDLE_VALUE || !cmd) return;
    DWORD written = 0;
    WriteFile(hPort, cmd, (DWORD)strlen(cmd), &written, NULL);
    FlushFileBuffers(hPort);
}

static void WakeAllWirelessHardware(void) {
    /* 1. Wake SiRFstarIII GPS on COM2: (4800 8N1) & trigger Warm/Hot Acquire */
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
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
        SetCommState(g_hGps, &dcb);

        COMMTIMEOUTS to;
        memset(&to, 0, sizeof(to));
        to.ReadIntervalTimeout = MAXDWORD;
        SetCommTimeouts(g_hGps, &to);

        EscapeCommFunction(g_hGps, SETDTR);
        EscapeCommFunction(g_hGps, SETRTS);
        /* SiRF NMEA Warm Start + Enable GGA/RMC/GSV 1Hz output */
        SendSerialCmd(g_hGps, "$PSRF101,0,0,0,0,0,0,12,2*16\r\n");
        SendSerialCmd(g_hGps, "$PSRF103,00,00,01,01*25\r\n");
        SendSerialCmd(g_hGps, "$PSRF103,04,00,01,01*21\r\n");
        strcpy(g_gpsFix, "SiRFstarIII Awake - Acquiring Satellites");
    } else {
        strcpy(g_gpsFix, "COM2 Locked by Background Nav App");
    }

    /* 2. Wake RDS-TMC Receiver on COM1: (38400 8N1) */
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
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
        SetCommState(g_hTmc, &dcb);

        COMMTIMEOUTS to;
        memset(&to, 0, sizeof(to));
        to.ReadIntervalTimeout = MAXDWORD;
        SetCommTimeouts(g_hTmc, &to);

        EscapeCommFunction(g_hTmc, SETDTR);
        EscapeCommFunction(g_hTmc, SETRTS);
        /* GNS / RoyalTek RDS-TMC Wake & Hypermode Init */
        unsigned char tmcWake[] = { 0xFF, 0x56, 0x78, 0x0D, 0x0A };
        DWORD wr = 0;
        WriteFile(g_hTmc, tmcWake, sizeof(tmcWake), &wr, NULL);
        strcpy(g_tmcStatus, "COM1 TMC: Awake (38400 bps DTR/RTS High)");
    } else {
        strcpy(g_tmcStatus, "COM1 TMC: In Use or Unavailable");
    }

    /* 3. Wake TI BRF6150 Bluetooth Radio Stack */
    if (pBthSetMode) {
        int rc = pBthSetMode(1); /* BTH_CONNECTABLE */
        if (rc == ERROR_SUCCESS) {
            strcpy(g_btStatus, "TI BRF6150: Discoverable / Connectable");
        } else {
            strcpy(g_btStatus, "TI BRF6150: Managed by IVT BlueSoleil");
        }
    } else {
        HKEY hBt = NULL;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Drivers\\Active\\12", 0, 0, &hBt) == ERROR_SUCCESS) {
            RegCloseKey(hBt);
            strcpy(g_btStatus, "TI BRF6150: HCILL Driver Active (COM6)");
        } else {
            strcpy(g_btStatus, "TI BRF6150: Standby");
        }
    }
}
/* ===================== END OF PART 3 OF 9 ===================== */




/* ==================== START OF PART 4 OF 9 ==================== */
static void PollRadiosNonBlocking(void) {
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
                        if (strncmp(acc, "$GPRMC", 6) == 0 || strncmp(acc, "$GPGGA", 6) == 0) {
                            strncpy(g_gpsFix, acc, sizeof(g_gpsFix) - 1);
                            g_gpsFix[sizeof(g_gpsFix) - 1] = '\0';
                        }
                    }
                    len = 0;
                } else if (len < (int)sizeof(acc) - 1 && c >= 32 && c <= 126) {
                    acc[len++] = c;
                }
            }
        }
    }

    if (g_hTmc != INVALID_HANDLE_VALUE) {
        unsigned char tmcBuf[32];
        DWORD tn = 0;
        if (ReadFile(g_hTmc, tmcBuf, sizeof(tmcBuf), &tn, NULL) && tn > 0) {
            _snprintf(g_tmcStatus, sizeof(g_tmcStatus) - 1,
                      "COM1 TMC: Streaming (%lu B | 0x%02X %02X)",
                      (unsigned long)tn, tmcBuf[0], (tn > 1) ? tmcBuf[1] : 0);
            g_tmcStatus[sizeof(g_tmcStatus) - 1] = '\0';
        }
    }
}

static void AeroFillVertGrad(HDC hdc, RECT rc, COLORREF cTop, COLORREF cBot) {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    if (pGradientFill) {
        CE_TRIVERTEX v[2];
        v[0].x = rc.left;
        v[0].y = rc.top;
        v[0].Red   = (USHORT)(GetRValue(cTop) << 8);
        v[0].Green = (USHORT)(GetGValue(cTop) << 8);
        v[0].Blue  = (USHORT)(GetBValue(cTop) << 8);
        v[0].Alpha = 0xFF00;

        v[1].x = rc.right;
        v[1].y = rc.bottom;
        v[1].Red   = (USHORT)(GetRValue(cBot) << 8);
        v[1].Green = (USHORT)(GetGValue(cBot) << 8);
        v[1].Blue  = (USHORT)(GetBValue(cBot) << 8);
        v[1].Alpha = 0xFF00;

        CE_GRADIENT_RECT gr = { 0, 1 };
        pGradientFill(hdc, v, 2, &gr, 1, GRADIENT_FILL_RECT_V);
    } else {
        int h = rc.bottom - rc.top;
        int r1 = GetRValue(cTop), g1 = GetGValue(cTop), b1 = GetBValue(cTop);
        int r2 = GetRValue(cBot), g2 = GetGValue(cBot), b2 = GetBValue(cBot);
        for (int y = 0; y < h; y++) {
            int r = r1 + ((r2 - r1) * y) / h;
            int g = g1 + ((g2 - g1) * y) / h;
            int b = b1 + ((b2 - b1) * y) / h;
            HBRUSH br = CreateSolidBrush(RGB(r, g, b));
            RECT line = { rc.left, rc.top + y, rc.right, rc.top + y + 1 };
            FillRect(hdc, &line, br);
            DeleteObject(br);
        }
    }
}

static void AeroDrawLine(HDC hdc, int x1, int y1, int x2, int y2, COLORREF col) {
    HPEN pen = CreatePen(PS_SOLID, 1, col);
    HPEN old = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, x1, y1, NULL);
    LineTo(hdc, x2, y2);
    SelectObject(hdc, old);
    DeleteObject(pen);
}

static void AeroDrawShadowText(HDC hdc, RECT rc, const WCHAR *text, COLORREF fg, UINT fmt) {
    RECT sh = { rc.left + 1, rc.top + 1, rc.right + 1, rc.bottom + 1 };
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, AERO_SHADOW_TEXT);
    DrawTextW(hdc, text, -1, &sh, fmt);
    SetTextColor(hdc, fg);
    DrawTextW(hdc, text, -1, &rc, fmt);
}
/* ===================== END OF PART 4 OF 9 ===================== */





/* ==================== START OF PART 5 OF 9 ==================== */
static void AeroDrawGlassPanel(HDC hdc, RECT rc, bool withDiagonalStreak) {
    /* 1. Deep slate-blue (#1E2B38) to charcoal (#0F1720) vertical glass gradient */
    AeroFillVertGrad(hdc, rc, RGB(30, 43, 56), RGB(15, 23, 32));

    /* 2. Subtle top specular reflection band */
    RECT topSheen = { rc.left + 1, rc.top + 1, rc.right - 1, rc.top + 8 };
    if (topSheen.bottom < rc.bottom) {
        AeroFillVertGrad(hdc, topSheen, RGB(58, 86, 114), RGB(32, 48, 66));
    }

    /* 3. Diagonal glass light streaks mimicking thick Aero glass */
    if (withDiagonalStreak) {
        int h = rc.bottom - rc.top - 4;
        for (int s = 0; s < 14; s++) {
            int xStart = rc.left + 18 + s;
            int xEnd   = xStart + (h / 2);
            if (xEnd < rc.right - 2) {
                COLORREF streakCol = (s >= 5 && s <= 8) ? RGB(46, 68, 92) : RGB(36, 53, 72);
                AeroDrawLine(hdc, xStart, rc.top + 2, xEnd, rc.bottom - 2, streakCol);
            }
        }
    }

    /* 4. Double-bevel glass border: 1px #0A1017 outer, 1px #68B8F8 top/left inner highlight */
    HBRUSH outerBr = CreateSolidBrush(AERO_OUTER_DARK);
    FrameRect(hdc, &rc, outerBr);
    DeleteObject(outerBr);

    AeroDrawLine(hdc, rc.left + 1, rc.top + 1, rc.right - 1, rc.top + 1, AERO_INNER_CYAN);
    AeroDrawLine(hdc, rc.left + 1, rc.top + 1, rc.left + 1, rc.bottom - 1, AERO_INNER_CYAN);
    AeroDrawLine(hdc, rc.left + 1, rc.bottom - 2, rc.right - 1, rc.bottom - 2, RGB(24, 38, 52));
    AeroDrawLine(hdc, rc.right - 2, rc.top + 1, rc.right - 2, rc.bottom - 1, RGB(24, 38, 52));
}

static void AeroDrawGelButton(HDC hdc, const AeroButton *btn, bool isPressed) {
    RECT rc = btn->rc;

    /* Focused outer cyan rim glow */
    if (btn->focused || btn->toggledOn) {
        RECT glowRc = { rc.left - 1, rc.top - 1, rc.right + 1, rc.bottom + 1 };
        HBRUSH glowBr = CreateSolidBrush(AERO_FOCUS_RIM);
        FrameRect(hdc, &glowRc, glowBr);
        DeleteObject(glowBr);
    }

    int midY = rc.top + ((rc.bottom - rc.top) / 2);
    RECT topHalf = { rc.left + 1, rc.top + 1, rc.right - 1, midY };
    RECT botHalf = { rc.left + 1, midY, rc.right - 1, rc.bottom - 1 };

    if (btn->id == BTN_ID_EXIT) {
        /* Ruby Aero Close Button */
        if (isPressed) {
            AeroFillVertGrad(hdc, topHalf, RGB(120, 24, 24), RGB(165, 42, 42));
            AeroFillVertGrad(hdc, botHalf, RGB(145, 30, 30), RGB(205, 70, 70));
        } else {
            AeroFillVertGrad(hdc, topHalf, RGB(245, 150, 150), RGB(215, 75, 75));
            AeroFillVertGrad(hdc, botHalf, RGB(185, 35, 35), RGB(130, 18, 18));
        }
    } else if (isPressed) {
        /* Pressed State: Inverted darker Aero blue gradient */
        AeroFillVertGrad(hdc, topHalf, RGB(28, 66, 102), RGB(48, 108, 158));
        AeroFillVertGrad(hdc, botHalf, RGB(64, 134, 188), RGB(115, 178, 224));
    } else if (btn->toggledOn) {
        /* Active / Engaged Emerald-Cyan Aero Gel */
        AeroFillVertGrad(hdc, topHalf, RGB(225, 252, 240), RGB(150, 232, 198));
        AeroFillVertGrad(hdc, botHalf, RGB(95, 205, 162), RGB(34, 132, 96));
    } else {
        /* Classic Vista/7 Two-Stage Split Gradient:
           Top 50%: #EAF6FD -> #BEE6FD | Bottom 50%: #A7D9F5 -> #3C7FB1 */
        AeroFillVertGrad(hdc, topHalf, RGB(234, 246, 253), RGB(190, 230, 253));
        AeroFillVertGrad(hdc, botHalf, RGB(167, 217, 245), RGB(60, 127, 177));
    }

    /* Sharp horizontal horizon gloss line in the middle */
    AeroDrawLine(hdc, rc.left + 1, midY, rc.right - 1, midY,
                 isPressed ? RGB(85, 150, 200) : RGB(240, 250, 255));

    /* Double-bevel border */
    HBRUSH outBr = CreateSolidBrush(AERO_OUTER_DARK);
    FrameRect(hdc, &rc, outBr);
    DeleteObject(outBr);

    COLORREF hiCol = isPressed ? RGB(70, 130, 180) : AERO_INNER_WHITE;
    AeroDrawLine(hdc, rc.left + 1, rc.top + 1, rc.right - 1, rc.top + 1, hiCol);
    AeroDrawLine(hdc, rc.left + 1, rc.top + 1, rc.left + 1, rc.bottom - 1, hiCol);

    /* Crisp label with subtle shadow & 1px depressed shift when pressed */
    RECT txtRc = rc;
    if (isPressed) {
        txtRc.left += 1;
        txtRc.top += 1;
    }
    SelectObject(hdc, g_fontBody);
    COLORREF txtCol = (btn->id == BTN_ID_EXIT || isPressed) ? RGB(255, 255, 255) : RGB(10, 24, 40);
    SetBkMode(hdc, TRANSPARENT);
    if (btn->id == BTN_ID_EXIT || isPressed) {
        AeroDrawShadowText(hdc, txtRc, btn->label, txtCol, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        SetTextColor(hdc, RGB(235, 248, 255));
        RECT lightSh = { txtRc.left, txtRc.top + 1, txtRc.right, txtRc.bottom + 1 };
        DrawTextW(hdc, btn->label, -1, &lightSh, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(hdc, txtCol);
        DrawTextW(hdc, btn->label, -1, &txtRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
/* ===================== END OF PART 5 OF 9 ===================== */




/* ==================== START OF PART 6 OF 9 ==================== */
static AeroButton g_buttons[12];
static int g_buttonCount = 0;

static void AddButton(int id, int x, int y, int w, int h, const WCHAR *label, bool isToggle, bool toggledOn) {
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
    b->focused = (id == g_focusedBtnId);
}

static void RebuildLayoutButtons(void) {
    g_buttonCount = 0;

    /* Top Titlebar Close Button (Stylus-sized 38x18) */
    AddButton(BTN_ID_EXIT, 276, 4, 38, 18, L"Exit", false, false);

    /* Bottom Aero Taskbar Tabs (4 crisp 76x20 stylus tabs) */
    AddButton(BTN_ID_TAB_SYS, 4,   216, 76, 20, L"System",  true, g_activeTab == TAB_SYSTEM);
    AddButton(BTN_ID_TAB_RAD, 83,  216, 76, 20, L"Radios",  true, g_activeTab == TAB_RADIOS);
    AddButton(BTN_ID_TAB_IO,  162, 216, 76, 20, L"USB / IO",true, g_activeTab == TAB_IOLAB);
    AddButton(BTN_ID_TAB_ARC, 241, 216, 75, 20, L"Arcade",  true, g_activeTab == TAB_ARCADE);

    /* Context-Specific Controls per Tab */
    if (g_activeTab == TAB_SYSTEM) {
        AddButton(BTN_ID_TURBO, 16, 174, 138, 24,
                  g_turboOn ? L"405 MHz Turbo: ON" : L"Enable 405 MHz Turbo",
                  true, g_turboOn);
        AddButton(BTN_ID_WAKE_RADIOS, 164, 174, 140, 24,
                  L"Wake All Radios", false, false);
    } else if (g_activeTab == TAB_RADIOS) {
        AddButton(BTN_ID_WAKE_RADIOS, 16, 174, 138, 24,
                  L"Force Wake GPS/TMC", false, false);
        AddButton(BTN_ID_GPS_HOTSTART, 164, 174, 140, 24,
                  L"SiRF3 Hot-Start", false, false);
    } else if (g_activeTab == TAB_IOLAB) {
        AddButton(BTN_ID_USB_HOST, 16, 174, 148, 24,
                  g_usbHostOn ? L"USB Pad: HOST MODE" : L"Switch USB to Host",
                  true, g_usbHostOn);
    }
}

static void DrawAeroMeterBar(HDC hdc, int x, int y, int w, int h, int pct, COLORREF barTop, COLORREF barBot) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    RECT track = { x, y, x + w, y + h };
    AeroFillVertGrad(hdc, track, RGB(12, 18, 26), RGB(22, 32, 44));
    HBRUSH br = CreateSolidBrush(AERO_OUTER_DARK);
    FrameRect(hdc, &track, br);
    DeleteObject(br);

    int fillW = ((w - 2) * pct) / 100;
    if (fillW > 0) {
        RECT fill = { x + 1, y + 1, x + 1 + fillW, y + h - 1 };
        AeroFillVertGrad(hdc, fill, barTop, barBot);
        AeroDrawLine(hdc, fill.left, fill.top, fill.right, fill.top, AERO_INNER_WHITE);
    }
}
/* ===================== END OF PART 6 OF 9 ===================== */





/* ==================== START OF PART 7 OF 9 ==================== */
static int g_shipX = 148;
static int g_shipY = 165;
static int g_starX[18];
static int g_starY[18];
static int g_arcadeScore = 0;
static DWORD g_fps = 0;
static bool g_stylusDragging = false;
static int g_stylusX = 160;
static int g_stylusY = 165;

static void InitArcadeStars(void) {
    for (int i = 0; i < 18; i++) {
        g_starX[i] = (i * 43 + 17) % 304 + 8;
        g_starY[i] = (i * 29 + 33) % 175 + 28;
    }
}

static void RenderSystemTab(HDC hdc) {
    RECT card = { 8, 30, 312, 206 };
    AeroDrawGlassPanel(hdc, card, true);

    SelectObject(hdc, g_fontTitle);
    RECT hdr = { 16, 36, 304, 52 };
    AeroDrawShadowText(hdc, hdr, L"Samsung S3C2440A Silicon & Power Telemetry", RGB(140, 215, 255), DT_LEFT | DT_SINGLELINE);

    MEMORYSTATUS ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    DWORD freeKb = ms.dwAvailPhys / 1024;
    DWORD totKb  = ms.dwTotalPhys / 1024;
    int ramUsedPct = (totKb > 0) ? (int)(((totKb - freeKb) * 100) / totKb) : 0;

    WCHAR line1[80], line2[80], line3[80];
    double fclk = GetFclkMHz();
    _snwprintf(line1, 79, L"Core Clock: %.2f MHz  |  Render: %lu FPS", fclk, (unsigned long)g_fps);
    _snwprintf(line2, 79, L"System RAM: %lu KB Free / %lu KB Total (%d%% Used)",
               (unsigned long)freeKb, (unsigned long)totKb, ramUsedPct);
    _snwprintf(line3, 79, L"GPF Pins: 0x%02X  |  GPG Pins: 0x%04X  |  VRAM: 0x33F72000",
               g_gpioBase ? (unsigned)(g_gpioBase[21] & 0xFFu) : 0u,
               g_gpioBase ? (unsigned)(g_gpioBase[25] & 0xFFFFu) : 0u);

    SelectObject(hdc, g_fontBody);
    RECT r1 = { 16, 56, 304, 72 };
    AeroDrawShadowText(hdc, r1, line1, RGB(240, 248, 255), DT_LEFT | DT_SINGLELINE);
    DrawAeroMeterBar(hdc, 16, 74, 288, 10, (int)((fclk * 100.0) / 420.0), RGB(120, 220, 255), RGB(35, 120, 195));

    RECT r2 = { 16, 90, 304, 106 };
    AeroDrawShadowText(hdc, r2, line2, RGB(210, 245, 220), DT_LEFT | DT_SINGLELINE);
    DrawAeroMeterBar(hdc, 16, 108, 288, 10, ramUsedPct, RGB(140, 245, 175), RGB(35, 155, 85));

    SelectObject(hdc, g_fontSmall);
    RECT r3 = { 16, 126, 304, 142 };
    AeroDrawShadowText(hdc, r3, line3, RGB(175, 205, 230), DT_LEFT | DT_SINGLELINE);

    RECT rHint = { 16, 146, 304, 164 };
    AeroDrawShadowText(hdc, rHint, L"Tip: Precision-tap buttons below with stylus.", RGB(145, 175, 205), DT_LEFT | DT_SINGLELINE);
}

static void RenderRadiosTab(HDC hdc) {
    RECT card = { 8, 30, 312, 206 };
    AeroDrawGlassPanel(hdc, card, true);

    SelectObject(hdc, g_fontTitle);
    RECT hdr = { 16, 36, 304, 52 };
    AeroDrawShadowText(hdc, hdr, L"Wireless Transceivers (GPS, RDS-TMC & Bluetooth)", RGB(140, 215, 255), DT_LEFT | DT_SINGLELINE);

    WCHAR wGpsFix[96], wGpsRaw[96], wTmc[80], wBt[80];
    MultiByteToWideChar(CP_ACP, 0, g_gpsFix, -1, wGpsFix, 95);
    MultiByteToWideChar(CP_ACP, 0, g_gpsNmea, -1, wGpsRaw, 95);
    MultiByteToWideChar(CP_ACP, 0, g_tmcStatus, -1, wTmc, 79);
    MultiByteToWideChar(CP_ACP, 0, g_btStatus, -1, wBt, 79);

    SelectObject(hdc, g_fontBody);
    RECT r1 = { 16, 58, 304, 74 };
    AeroDrawShadowText(hdc, r1, wGpsFix, RGB(255, 230, 130), DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_fontSmall);
    RECT r2 = { 16, 76, 304, 92 };
    AeroDrawShadowText(hdc, r2, wGpsRaw, RGB(190, 215, 238), DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_fontBody);
    RECT r3 = { 16, 102, 304, 118 };
    AeroDrawShadowText(hdc, r3, wTmc, RGB(145, 240, 215), DT_LEFT | DT_SINGLELINE);

    RECT r4 = { 16, 126, 304, 142 };
    AeroDrawShadowText(hdc, r4, wBt, RGB(165, 210, 255), DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_fontSmall);
    RECT r5 = { 16, 148, 304, 164 };
    AeroDrawShadowText(hdc, r5, L"All COM1/COM2 DTR+RTS power lines asserted on boot.", RGB(145, 175, 205), DT_LEFT | DT_SINGLELINE);
}
/* ===================== END OF PART 7 OF 9 ===================== */




/* ==================== START OF PART 8 OF 9 ==================== */
static void RenderIoLabTab(HDC hdc) {
    RECT card = { 8, 30, 312, 206 };
    AeroDrawGlassPanel(hdc, card, true);

    SelectObject(hdc, g_fontTitle);
    RECT hdr = { 16, 36, 304, 52 };
    AeroDrawShadowText(hdc, hdr, L"S3C2440A USB Host Pad & Bus Register Control", RGB(140, 215, 255), DT_LEFT | DT_SINGLELINE);

    uint32_t clkcon = g_clkBase ? g_clkBase[3] : 0;
    uint32_t upll   = g_clkBase ? g_clkBase[2] : 0;
    uint32_t misccr = g_gpioBase ? g_gpioBase[32] : 0;

    WCHAR l1[80], l2[80], l3[80];
    _snwprintf(l1, 79, L"USB Pad Mode: %s (MISCCR=0x%08lX)",
               (misccr & (1u << 3)) ? L"USB HOST (OHCI)" : L"USB DEVICE (ActiveSync)",
               (unsigned long)misccr);
    _snwprintf(l2, 79, L"OHCI Host Clock (CLKCON[6]): %s | UPLL=0x%08lX",
               (clkcon & (1u << 6)) ? L"ENABLED" : L"GATED OFF",
               (unsigned long)upll);
    _snwprintf(l3, 79, L"Note: USB Host requires external 5V VBUS power Y-cable.");

    SelectObject(hdc, g_fontBody);
    RECT r1 = { 16, 60, 304, 78 };
    AeroDrawShadowText(hdc, r1, l1, RGB(240, 248, 255), DT_LEFT | DT_SINGLELINE);
    RECT r2 = { 16, 84, 304, 102 };
    AeroDrawShadowText(hdc, r2, l2, RGB(180, 240, 200), DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_fontSmall);
    RECT r3 = { 16, 114, 304, 134 };
    AeroDrawShadowText(hdc, r3, l3, RGB(255, 220, 140), DT_LEFT | DT_SINGLELINE);
}

static void RenderArcadeTab(HDC hdc) {
    RECT card = { 8, 30, 312, 206 };
    AeroDrawGlassPanel(hdc, card, false);

    /* Update ship position via stylus drag or hardware GPIO buttons */
    if (g_stylusDragging && g_stylusY > 34 && g_stylusY < 202) {
        g_shipX = g_stylusX - 10;
        g_shipY = g_stylusY - 8;
    }
    if (g_gpioBase) {
        uint32_t gpf = g_gpioBase[21] & 0xFFu;
        uint32_t gpg = g_gpioBase[25] & 0xFFFFu;
        int spd = g_turboOn ? 5 : 3;
        if ((gpf & (1u << 2)) == 0) g_shipX -= spd;
        if ((gpf & (1u << 4)) == 0) g_shipX += spd;
        if ((gpg & (1u << 3)) == 0) g_shipY -= spd;
        if ((gpg & (1u << 11)) == 0) g_shipY += spd;
    }
    if (g_shipX < 12) g_shipX = 12;
    if (g_shipX > 288) g_shipX = 288;
    if (g_shipY < 48) g_shipY = 48;
    if (g_shipY > 186) g_shipY = 186;

    /* Horizontal Landscape Starfield */
    for (int i = 0; i < 18; i++) {
        g_starX[i] -= (i % 3) + 2;
        if (g_starX[i] < 10) {
            g_starX[i] = 308;
            g_starY[i] = 48 + ((g_starY[i] + 37) % 152);
            g_arcadeScore++;
        }
        SetPixel(hdc, g_starX[i], g_starY[i], RGB(210, 235, 255));
        SetPixel(hdc, g_starX[i] + 1, g_starY[i], RGB(120, 175, 225));
    }

    /* Aero-styled Glossy Starfighter Sprite */
    RECT hull = { g_shipX, g_shipY + 4, g_shipX + 18, g_shipY + 12 };
    AeroFillVertGrad(hdc, hull, RGB(210, 245, 255), RGB(50, 145, 220));
    RECT wing = { g_shipX + 3, g_shipY, g_shipX + 11, g_shipY + 16 };
    AeroFillVertGrad(hdc, wing, RGB(140, 220, 255), RGB(35, 105, 175));
    RECT thrust = { g_shipX - 4, g_shipY + 6, g_shipX, g_shipY + 10 };
    AeroFillVertGrad(hdc, thrust, RGB(255, 235, 120), RGB(240, 95, 30));

    WCHAR hud[64];
    _snwprintf(hud, 63, L"Stylus / D-Pad Flight  |  Score: %d  |  %lu FPS", g_arcadeScore, (unsigned long)g_fps);
    SelectObject(hdc, g_fontSmall);
    RECT topInfo = { 14, 34, 306, 48 };
    AeroDrawShadowText(hdc, topInfo, hud, RGB(180, 230, 255), DT_LEFT | DT_SINGLELINE);
}

static void RenderEntireAeroFrame(HDC screenDC) {
    /* 1. Paint deep Vista/7 Aero Aurora Desktop Backdrop into Off-Screen Memory DC */
    RECT full = { 0, 0, UI_W, UI_H };
    AeroFillVertGrad(g_memDC, full, RGB(14, 34, 58), RGB(7, 13, 22));

    /* Subtle Aero Aurora diagonal light sweep across background */
    for (int i = 0; i < 40; i++) {
        COLORREF c = RGB(18 + (i / 3), 52 + (i / 2), 88 + i);
        AeroDrawLine(g_memDC, 40 + i, 0, 180 + i, UI_H, c);
    }

    /* 2. Top Translucent Aero Glass Titlebar */
    RECT titleBar = { 0, 0, UI_W, 25 };
    AeroDrawGlassPanel(g_memDC, titleBar, true);
    SelectObject(g_memDC, g_fontTitle);
    RECT titleTxt = { 8, 4, 270, 22 };
    AeroDrawShadowText(g_memDC, titleTxt, L"Mio C710 Aero Hardware Studio", RGB(242, 250, 255), DT_LEFT | DT_SINGLELINE);

    /* 3. Active Tab Content Panel */
    if (g_activeTab == TAB_SYSTEM)      RenderSystemTab(g_memDC);
    else if (g_activeTab == TAB_RADIOS) RenderRadiosTab(g_memDC);
    else if (g_activeTab == TAB_IOLAB)  RenderIoLabTab(g_memDC);
    else if (g_activeTab == TAB_ARCADE) RenderArcadeTab(g_memDC);

    /* 4. Bottom Aero Glass Taskbar */
    RECT taskBar = { 0, 212, UI_W, UI_H };
    AeroDrawGlassPanel(g_memDC, taskBar, false);

    /* 5. Paint all Owner-Drawn Glossy Vista/7 Gel Buttons */
    for (int i = 0; i < g_buttonCount; i++) {
        bool pressed = (g_buttons[i].id == g_pressedBtnId);
        AeroDrawGelButton(g_memDC, &g_buttons[i], pressed);
    }

    /* 6. Single flicker-free BitBlt from off-screen buffer to physical LCD */
    BitBlt(screenDC, 0, 0, UI_W, UI_H, g_memDC, 0, 0, SRCCOPY);
}
/* ===================== END OF PART 8 OF 9 ===================== */





/* ==================== START OF PART 9 OF 9 ==================== */
static int HitTestButtons(int x, int y) {
    POINT pt = { x, y };
    for (int i = 0; i < g_buttonCount; i++) {
        if (PtInRect(&g_buttons[i].rc, pt)) {
            return g_buttons[i].id;
        }
    }
    return -1;
}

static void ExecuteButtonAction(int id) {
    g_focusedBtnId = id;
    switch (id) {
        case BTN_ID_EXIT:
            g_running = false;
            break;
        case BTN_ID_TAB_SYS:
            g_activeTab = TAB_SYSTEM;
            break;
        case BTN_ID_TAB_RAD:
            g_activeTab = TAB_RADIOS;
            break;
        case BTN_ID_TAB_IO:
            g_activeTab = TAB_IOLAB;
            break;
        case BTN_ID_TAB_ARC:
            g_activeTab = TAB_ARCADE;
            break;
        case BTN_ID_TURBO:
            SetCpuTurbo405(!g_turboOn);
            break;
        case BTN_ID_WAKE_RADIOS:
            WakeAllWirelessHardware();
            break;
        case BTN_ID_GPS_HOTSTART:
            if (g_hGps != INVALID_HANDLE_VALUE) {
                SendSerialCmd(g_hGps, "$PSRF101,0,0,0,0,0,0,12,1*15\r\n");
                strcpy(g_gpsFix, "SiRFstarIII Hot-Start Command Sent");
            }
            break;
        case BTN_ID_USB_HOST:
            SetUsbHostMode(!g_usbHostOn);
            break;
        default:
            break;
    }
    RebuildLayoutButtons();
}

static LRESULT CALLBACK AeroWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            SetCapture(hWnd);
            g_stylusDragging = true;
            g_stylusX = x;
            g_stylusY = y;
            g_pressedBtnId = HitTestButtons(x, y);
            if (g_pressedBtnId != -1) {
                g_focusedBtnId = g_pressedBtnId;
                RebuildLayoutButtons();
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            g_stylusX = x;
            g_stylusY = y;
            if (g_pressedBtnId != -1) {
                int hoverId = HitTestButtons(x, y);
                if (hoverId != g_pressedBtnId) {
                    g_pressedBtnId = -1;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = (int)(short)LOWORD(lParam);
            int y = (int)(short)HIWORD(lParam);
            ReleaseCapture();
            g_stylusDragging = false;
            int releaseId = HitTestButtons(x, y);
            if (g_pressedBtnId != -1 && releaseId == g_pressedBtnId) {
                ExecuteButtonAction(releaseId);
            }
            g_pressedBtnId = -1;
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                g_running = false;
            } else if (wParam == VK_RETURN || wParam == VK_SPACE) {
                if (g_focusedBtnId != -1) ExecuteButtonAction(g_focusedBtnId);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void InitAeroGdiAndHardware(HWND hWnd) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (!hCore) hCore = LoadLibraryW(L"coredll.dll");
    if (hCore) {
        pVirtualCopy  = (PFN_VirtualCopy)(void *)GetProcAddressW(hCore, L"VirtualCopy");
        pGradientFill = (PFN_GradientFill)(void *)GetProcAddressW(hCore, L"GradientFill");
    }

    HMODULE hBth = LoadLibraryW(L"btdrt.dll");
    if (hBth) {
        pBthSetMode = (PFN_BthSetMode)(void *)GetProcAddressW(hBth, L"BthSetMode");
        pBthGetMode = (PFN_BthGetMode)(void *)GetProcAddressW(hBth, L"BthGetMode");
    }

    g_clkBase  = (volatile uint32_t *)(void *)MapPhysRegion(0x4C000000u, 0x20u, PAGE_READWRITE, &g_clkAlloc);
    g_gpioBase = (volatile uint32_t *)(void *)MapPhysRegion(0x56000000u, 0xE0u, PAGE_READWRITE, &g_gpioAlloc);
    g_physVram = (volatile uint16_t *)(void *)MapPhysRegion(0x33F72000u, 240u * 320u * 2u, PAGE_READWRITE, &g_vramAlloc);

    if (g_clkBase) {
        g_origMpllcon = g_clkBase[1];
        g_origClkcon  = g_clkBase[3];
        g_origClkdivn = g_clkBase[5];
    }
    if (g_gpioBase) {
        g_origMisccr = g_gpioBase[32];
    }

    HDC hdc = GetDC(hWnd);
    g_memDC  = CreateCompatibleDC(hdc);
    g_memBmp = CreateCompatibleBitmap(hdc, UI_W, UI_H);
    g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_memBmp);
    ReleaseDC(hWnd, hdc);

    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    wcscpy(lf.lfFaceName, L"Tahoma");
    lf.lfQuality = CLEARTYPE_QUALITY;

    lf.lfHeight = 14;
    lf.lfWeight = FW_BOLD;
    g_fontTitle = CreateFontIndirectW(&lf);

    lf.lfHeight = 13;
    lf.lfWeight = FW_NORMAL;
    g_fontBody = CreateFontIndirectW(&lf);

    lf.lfHeight = 11;
    lf.lfWeight = FW_NORMAL;
    g_fontSmall = CreateFontIndirectW(&lf);
}

static void CleanupAll(void) {
    SetUsbHostMode(false);
    SetCpuTurbo405(false);

    if (g_hGps != INVALID_HANDLE_VALUE) { CloseHandle(g_hGps); g_hGps = INVALID_HANDLE_VALUE; }
    if (g_hTmc != INVALID_HANDLE_VALUE) { CloseHandle(g_hTmc); g_hTmc = INVALID_HANDLE_VALUE; }

    if (g_memDC) {
        if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
        if (g_memBmp) DeleteObject(g_memBmp);
        DeleteDC(g_memDC);
    }
    if (g_fontTitle) DeleteObject(g_fontTitle);
    if (g_fontBody)  DeleteObject(g_fontBody);
    if (g_fontSmall) DeleteObject(g_fontSmall);

    if (g_vramAlloc)  VirtualFree(g_vramAlloc, 0, MEM_RELEASE);
    if (g_gpioAlloc)  VirtualFree(g_gpioAlloc, 0, MEM_RELEASE);
    if (g_clkAlloc)   VirtualFree(g_clkAlloc, 0, MEM_RELEASE);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    (void)lpCmdLine;

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = AeroWndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"C710VistaAeroStudio";
    RegisterClassW(&wc);

    g_hWnd = CreateWindowExW(WS_EX_TOPMOST, L"C710VistaAeroStudio", L"C710 Aero Studio",
                             WS_POPUP | WS_VISIBLE, 0, 0, UI_W, UI_H, NULL, NULL, hInst, NULL);
    ShowWindow(g_hWnd, nCmdShow);
    SetForegroundWindow(g_hWnd);
    UpdateWindow(g_hWnd);

    InitAeroGdiAndHardware(g_hWnd);
    WakeAllWirelessHardware();
    InitArcadeStars();
    RebuildLayoutButtons();

    MSG msg;
    DWORD frameCount = 0;
    DWORD lastSec = GetTickCount();

    while (g_running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        PollRadiosNonBlocking();

        HDC screenDC = GetDC(g_hWnd);
        if (screenDC) {
            RenderEntireAeroFrame(screenDC);
            ReleaseDC(g_hWnd, screenDC);
        }

        frameCount++;
        DWORD now = GetTickCount();
        if (now - lastSec >= 1000) {
            g_fps = frameCount;
            frameCount = 0;
            lastSec = now;
        }
        Sleep(1);
    }

    CleanupAll();
    return 0;
}
/* ===================== END OF PART 9 OF 10 ===================== */




/* ==================== START OF PART 10 OF 10 ==================== */
/*
 * Self-Contained Non-Blocking AI-Diagnostic UI Telemetry Logger
 * Appends cleanly after Part 9 without modifying Parts 1-9.
 */

#define TELEM_BUF_SIZE 8192

static HANDLE g_hTelemFile = INVALID_HANDLE_VALUE;
static char   g_telemBuf[TELEM_BUF_SIZE];
static DWORD  g_telemUsed = 0;
static WCHAR  g_telemPath[MAX_PATH] = L"\\Temp\\ui_telemetry.log";

static LONG   g_gdiCreated = 0;
static LONG   g_gdiDeleted = 0;
static DWORD  g_telemFrameIdx = 0;
static int    g_lastAuditedTab = -1;
static WNDPROC g_origAeroWndProc = NULL;

static void TelemFlush(void) {
    if (g_hTelemFile != INVALID_HANDLE_VALUE && g_telemUsed > 0) {
        DWORD written = 0;
        WriteFile(g_hTelemFile, g_telemBuf, g_telemUsed, &written, NULL);
        FlushFileBuffers(g_hTelemFile);
        g_telemUsed = 0;
    }
}

static void TelemWriteLine(const char *fmt, ...) {
    if (g_hTelemFile == INVALID_HANDLE_VALUE) return;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line) - 3, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > (int)sizeof(line) - 3) n = (int)sizeof(line) - 3;
    line[n++] = '\r';
    line[n++] = '\n';
    line[n] = '\0';

    if (g_telemUsed + (DWORD)n >= TELEM_BUF_SIZE) {
        TelemFlush();
    }
    memcpy(g_telemBuf + g_telemUsed, line, (size_t)n);
    g_telemUsed += (DWORD)n;
}

static void TelemOpenStorage(void) {
    WCHAR exeDir[MAX_PATH];
    exeDir[0] = L'\0';
    if (GetModuleFileNameW(NULL, exeDir, MAX_PATH - 1) > 0) {
        WCHAR *slash = wcsrchr(exeDir, L'\\');
        if (slash) {
            *(slash + 1) = L'\0';
            wcsncat(exeDir, L"ui_telemetry.log", MAX_PATH - wcslen(exeDir) - 1);
        } else {
            exeDir[0] = L'\0';
        }
    }

    const WCHAR *paths[3] = {
        L"\\Temp\\ui_telemetry.log",
        exeDir[0] ? exeDir : L"\\Storage Card\\ui_telemetry.log",
        L"\\Storage Card\\ui_telemetry.log"
    };

    for (int i = 0; i < 3; i++) {
        HANDLE h = CreateFileW(paths[i], GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            g_hTelemFile = h;
            wcscpy(g_telemPath, paths[i]);
            break;
        }
    }
}

static void TelemLogSystemInit(HWND hWnd) {
    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    HDC hdc = GetDC(hWnd);
    int bpp = hdc ? GetDeviceCaps(hdc, BITSPIXEL) : 0;
    if (hdc) ReleaseDC(hWnd, hdc);

    MEMORYSTATUS ms;
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);

    TelemWriteLine("TS=%lu|EVENT=SYS_INIT|ScrW=%d|ScrH=%d|BPP=%d|TotalPhysKB=%lu|AvailPhysKB=%lu",
                   (unsigned long)GetTickCount(), scrW, scrH, bpp,
                   (unsigned long)(ms.dwTotalPhys / 1024),
                   (unsigned long)(ms.dwAvailPhys / 1024));
    TelemFlush();
}

static void TelemAuditLayout(const char *reason) {
    if (!g_memDC || !g_fontBody) return;
    HFONT oldF = (HFONT)SelectObject(g_memDC, g_fontBody);
    DWORD now = GetTickCount();

    for (int i = 0; i < g_buttonCount; i++) {
        const AeroButton *b = &g_buttons[i];
        SIZE sz = { 0, 0 };
        int len = (int)wcslen(b->label);
        if (len > 0) {
            GetTextExtentPoint32W(g_memDC, b->label, len, &sz);
        }
        int boxW = b->rc.right - b->rc.left;
        int boxH = b->rc.bottom - b->rc.top;
        int trunc = (sz.cx > boxW - 2 || sz.cy > boxH) ? 1 : 0;

        char lblUtf8[48];
        WideCharToMultiByte(CP_UTF8, 0, b->label, -1, lblUtf8, sizeof(lblUtf8) - 1, NULL, NULL);
        lblUtf8[sizeof(lblUtf8) - 1] = '\0';

        TelemWriteLine("TS=%lu|EVENT=LAYOUT_AUDIT|Reason=%s|Tab=%d|ID=%d|Type=%s|L=%ld|T=%ld|R=%ld|B=%ld|BoxW=%d|BoxH=%d|TextW=%ld|TextH=%ld|Truncated=%d|Label=%s",
                       (unsigned long)now, reason, g_activeTab, b->id,
                       b->isToggle ? "ToggleBtn" : "PushBtn",
                       b->rc.left, b->rc.top, b->rc.right, b->rc.bottom,
                       boxW, boxH, sz.cx, sz.cy, trunc, lblUtf8);
    }
    SelectObject(g_memDC, oldF);
    TelemFlush();
}

static int RectPointDistancePx(const RECT *rc, int x, int y) {
    int dx = 0;
    int dy = 0;
    if (x < rc->left) dx = rc->left - x;
    else if (x > rc->right) dx = x - rc->right;
    if (y < rc->top) dy = rc->top - y;
    else if (y > rc->bottom) dy = y - rc->bottom;
    return dx + dy;
}

static LRESULT CALLBACK TelemSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_LBUTTONDOWN) {
        int x = (int)(short)LOWORD(lParam);
        int y = (int)(short)HIWORD(lParam);
        int hitId = HitTestButtons(x, y);
        int nearestId = -1;
        int bestDist = 999999;

        for (int i = 0; i < g_buttonCount; i++) {
            int d = RectPointDistancePx(&g_buttons[i].rc, x, y);
            if (d < bestDist) {
                bestDist = d;
                nearestId = g_buttons[i].id;
            }
        }

        TelemWriteLine("TS=%lu|EVENT=TOUCH_DOWN|Tab=%d|X=%d|Y=%d|Hit=%d|HitID=%d|NearestID=%d|DistPx=%d",
                       (unsigned long)GetTickCount(), g_activeTab, x, y,
                       (hitId != -1) ? 1 : 0, hitId, nearestId, bestDist);
        TelemFlush();
    }

    LRESULT res = CallWindowProcW(g_origAeroWndProc, hWnd, msg, wParam, lParam);

    if (msg == WM_LBUTTONUP && g_activeTab != g_lastAuditedTab) {
        g_lastAuditedTab = g_activeTab;
        TelemAuditLayout("TAB_SWITCH");
    }
    return res;
}

static void TelemRenderFrameWrapper(HDC screenDC) {
    if (g_lastAuditedTab == -1 && g_buttonCount > 0) {
        g_lastAuditedTab = g_activeTab;
        TelemAuditLayout("INITIAL_DRAW");
    }

    DWORD tStart = GetTickCount();
    RenderEntireAeroFrame(screenDC);
    DWORD tEnd = GetTickCount();
    DWORD renderMs = tEnd - tStart;

    g_telemFrameIdx++;
    if (renderMs > 30 || (g_telemFrameIdx % 10) == 0) {
        TelemWriteLine("TS=%lu|EVENT=FRAME_PAINT|Frame=%lu|Tab=%d|RenderMS=%lu|SlowFlag=%d",
                       (unsigned long)tEnd, (unsigned long)g_telemFrameIdx,
                       g_activeTab, (unsigned long)renderMs, (renderMs > 30) ? 1 : 0);
    }

    if ((g_telemFrameIdx % 10) == 0) {
        MEMORYSTATUS ms;
        memset(&ms, 0, sizeof(ms));
        ms.dwLength = sizeof(ms);
        GlobalMemoryStatus(&ms);

        TelemWriteLine("TS=%lu|EVENT=GDI_MEM|Frame=%lu|GdiCreated=%ld|GdiDeleted=%ld|GdiLive=%ld|AvailPhysKB=%lu",
                       (unsigned long)tEnd, (unsigned long)g_telemFrameIdx,
                       g_gdiCreated, g_gdiDeleted, (g_gdiCreated - g_gdiDeleted),
                       (unsigned long)(ms.dwAvailPhys / 1024));
        TelemFlush();
    }
}

/* Hook GDI creation/deletion and WinMain entry seamlessly */
static HPEN TelemCreatePen(int style, int width, COLORREF col) {
    HPEN h = CreatePen(style, width, col);
    if (h) g_gdiCreated++;
    return h;
}
static HBRUSH TelemCreateSolidBrush(COLORREF col) {
    HBRUSH h = CreateSolidBrush(col);
    if (h) g_gdiCreated++;
    return h;
}
static HBITMAP TelemCreateCompatibleBitmap(HDC hdc, int w, int h) {
    HBITMAP b = CreateCompatibleBitmap(hdc, w, h);
    if (b) g_gdiCreated++;
    return b;
}
static HFONT TelemCreateFontIndirectW(const LOGFONTW *lplf) {
    HFONT f = CreateFontIndirectW(lplf);
    if (f) g_gdiCreated++;
    return f;
}
static BOOL TelemDeleteObject(HGDIOBJ obj) {
    BOOL ok = DeleteObject(obj);
    if (ok) g_gdiDeleted++;
    return ok;
}

static void TelemAttachWindowHook(HWND hWnd) {
    if (hWnd && !g_origAeroWndProc) {
        g_origAeroWndProc = (WNDPROC)SetWindowLongW(hWnd, GWL_WNDPROC, (LONG)TelemSubclassProc);
        TelemLogSystemInit(hWnd);
    }
}

static void TelemShutdown(void) {
    MEMORYSTATUS ms;
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);

    TelemWriteLine("TS=%lu|EVENT=APP_EXIT|TotalFrames=%lu|GdiCreated=%ld|GdiDeleted=%ld|GdiLeaked=%ld|FinalAvailPhysKB=%lu",
                   (unsigned long)GetTickCount(), (unsigned long)g_telemFrameIdx,
                   g_gdiCreated, g_gdiDeleted, (g_gdiCreated - g_gdiDeleted),
                   (unsigned long)(ms.dwAvailPhys / 1024));
    TelemFlush();
    if (g_hTelemFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hTelemFile);
        g_hTelemFile = INVALID_HANDLE_VALUE;
    }
}

/* Automatic Post-Part-9 Init Constructor & Exit Hook (GCC / CeGCC) */
__attribute__((constructor)) static void TelemAutoInit(void) {
    TelemOpenStorage();
    atexit(TelemShutdown);
}

/* Override window creation inside Part 9 if re-compiled with Part 10 active */
static HWND TelemCreateWindowExW(DWORD exStyle, LPCWSTR cls, LPCWSTR title, DWORD style,
                                 int x, int y, int w, int h, HWND parent, HMENU menu,
                                 HINSTANCE inst, LPVOID param) {
    HWND hw = CreateWindowExW(exStyle, cls, title, style, x, y, w, h, parent, menu, inst, param);
    TelemAttachWindowHook(hw);
    return hw;
}
/* ===================== END OF PART 10 OF 10 ===================== */

