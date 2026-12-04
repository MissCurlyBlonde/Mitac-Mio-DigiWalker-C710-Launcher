#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

BOOL VirtualCopy(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);
#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x00000400
#endif

#define S3C2440_GPIO_BASE  0x56000000
#define SCREEN_W           320
#define SCREEN_H           240
#define MAX_LOG_LINES      14
#define MAX_LINE_LEN       52

#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))
#define COL_BG             RGB565(18, 22, 28)
#define COL_PANEL          RGB565(28, 34, 44)
#define COL_BORDER         RGB565(55, 68, 88)
#define COL_ACCENT         RGB565(0, 180, 216)
#define COL_ACCENT_PRESS   RGB565(0, 120, 150)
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

enum { BTN_SCAN = 1, BTN_HW, BTN_PORT, BTN_SEND, BTN_SAVE, BTN_EXIT };

static TouchButton g_buttons[] = {
    { BTN_SCAN,   4,   4, 52, 26, L"SCAN",  COL_ACCENT, FALSE },
    { BTN_HW,    60,   4, 48, 26, L"HW",    COL_ACCENT, FALSE },
    { BTN_PORT, 112,   4, 54, 26, L"COM1:", COL_PANEL,  FALSE },
    { BTN_SEND, 170,   4, 48, 26, L"SEND",  COL_GREEN,  FALSE },
    { BTN_SAVE, 222,   4, 54, 26, L"SAVE",  COL_AMBER,  FALSE },
    { BTN_EXIT, 280,   4, 36, 26, L"X",     COL_RED,    FALSE }
};
#define NUM_BUTTONS (sizeof(g_buttons) / sizeof(g_buttons[0]))

static HDC     g_memDC   = NULL;
static HBITMAP g_hBitmap = NULL;
static HBITMAP g_hOldBmp = NULL;
static WORD   *g_pPixels = NULL;
static HFONT   g_hFont   = NULL;

static wchar_t g_logLines[MAX_LOG_LINES][MAX_LINE_LEN];
static int     g_logCount = 0;
static int     g_availPorts[9];
static int     g_availCount = 0;
static int     g_selectedPortIdx = 0;
static wchar_t g_portBtnLabel[12] = L"COM1:";

static volatile DWORD *g_pGPIO = NULL;
static DWORD   g_gpfDat = 0;
static DWORD   g_gpgDat = 0;
static DWORD   g_freeRamKB = 0;
static DWORD   g_battPct = 0;
static DWORD   g_battMv = 0;
static void AppendToLogFile(const char *asciiLine) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char fullLine[256];
    _snprintf(fullLine, sizeof(fullLine) - 1, "[%04d-%02d-%02d %02d:%02d:%02d] %s\r\n",
              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, asciiLine);
    fullLine[sizeof(fullLine) - 1] = '\0';

    HANDLE hFile = CreateFileW(L"\\Storage Card\\c710_diag_log.txt",
                               GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        hFile = CreateFileW(L"\\c710_diag_log.txt",
                            GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (hFile != INVALID_HANDLE_VALUE) {
        SetFilePointer(hFile, 0, NULL, FILE_END);
        DWORD written = 0;
        WriteFile(hFile, fullLine, (DWORD)strlen(fullLine), &written, NULL);
        CloseHandle(hFile);
    }
}

static void LogMessage(const wchar_t *fmt, ...) {
    wchar_t wBuf[128];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(wBuf, 127, fmt, args);
    va_end(args);
    wBuf[127] = L'\0';

    if (g_logCount < MAX_LOG_LINES) {
        wcsncpy(g_logLines[g_logCount], wBuf, MAX_LINE_LEN - 1);
        g_logLines[g_logCount][MAX_LINE_LEN - 1] = L'\0';
        g_logCount++;
    } else {
        for (int i = 0; i < MAX_LOG_LINES - 1; i++) {
            wcscpy(g_logLines[i], g_logLines[i + 1]);
        }
        wcsncpy(g_logLines[MAX_LOG_LINES - 1], wBuf, MAX_LINE_LEN - 1);
        g_logLines[MAX_LOG_LINES - 1][MAX_LINE_LEN - 1] = L'\0';
    }

    char aBuf[128];
    WideCharToMultiByte(CP_ACP, 0, wBuf, -1, aBuf, sizeof(aBuf), NULL, NULL);
    AppendToLogFile(aBuf);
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
        for (int col = 0; col < w; col++) {
            dst[col] = color;
        }
    }
}

static void FB_DrawRect(int x, int y, int w, int h, WORD color) {
    FB_FillRect(x, y, w, 1, color);
    FB_FillRect(x, y + h - 1, w, 1, color);
    FB_FillRect(x, y, 1, h, color);
    FB_FillRect(x + w - 1, y, 1, h, color);
}

static void ActionScanCom(void) {
    LogMessage(L"Scanning COM1: - COM9:...");
    g_availCount = 0;
    for (int i = 1; i <= 9; i++) {
        wchar_t portName[16];
        wsprintfW(portName, L"COM%d:", i);
        HANDLE hTest = CreateFileW(portName, GENERIC_READ | GENERIC_WRITE,
                                   0, NULL, OPEN_EXISTING, 0, NULL);
        if (hTest != INVALID_HANDLE_VALUE) {
            CloseHandle(hTest);
            g_availPorts[g_availCount++] = i;
            LogMessage(L"  COM%d: AVAILABLE", i);
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION) {
                LogMessage(L"  COM%d: BUSY (Driver Locked)", i);
            }
        }
    }
    if (g_availCount > 0) {
        g_selectedPortIdx = 0;
        wsprintfW(g_portBtnLabel, L"COM%d:", g_availPorts[0]);
        g_buttons[2].label = g_portBtnLabel;
    } else {
        wcscpy(g_portBtnLabel, L"NONE");
        g_buttons[2].label = g_portBtnLabel;
    }
}

static void ActionReadHardware(BOOL verboseLog) {
    MEMORYSTATUS ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    g_freeRamKB = ms.dwAvailPhys / 1024;

    SYSTEM_POWER_STATUS_EX2 sps;
    if (GetSystemPowerStatusEx2(&sps, sizeof(sps), FALSE)) {
        g_battPct = sps.BatteryLifePercent;
        g_battMv  = sps.BatteryVoltage;
    }
    if (g_pGPIO) {
        g_gpfDat = g_pGPIO[0x54 / 4] & 0xFF;
        g_gpgDat = g_pGPIO[0x64 / 4] & 0xFFFF;
    }
    if (verboseLog) {
        LogMessage(L"RAM: %luKB | Batt: %lu%% (%lumV)", g_freeRamKB, g_battPct, g_battMv);
        LogMessage(L"GPIO GPF:0x%02lX  GPG:0x%04lX", g_gpfDat, g_gpgDat);
    }
}
static void ActionSendSerial(void) {
    if (g_availCount == 0) {
        LogMessage(L"No free COM port! Tap SCAN first.");
        return;
    }
    int portNum = g_availPorts[g_selectedPortIdx];
    wchar_t portName[16];
    wsprintfW(portName, L"COM%d:", portNum);

    HANDLE hPort = CreateFileW(portName, GENERIC_READ | GENERIC_WRITE,
                               0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPort == INVALID_HANDLE_VALUE) {
        LogMessage(L"Open %s failed (Err %lu)", portName, GetLastError());
        return;
    }

    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(hPort, &dcb);
    dcb.BaudRate = CBR_9600;
    dcb.ByteSize = 8;
    dcb.Parity   = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    SetCommState(hPort, &dcb);

    COMMTIMEOUTS timeouts = { 30, 10, 60, 10, 60 };
    SetCommTimeouts(hPort, &timeouts);

    const char *cmd = "PING_C710\r\n";
    DWORD written = 0;
    WriteFile(hPort, cmd, (DWORD)strlen(cmd), &written, NULL);
    LogMessage(L"TX %s (%luB): PING_C710", portName, written);

    char rxBuf[48];
    DWORD rxLen = 0;
    if (ReadFile(hPort, rxBuf, sizeof(rxBuf) - 1, &rxLen, NULL) && rxLen > 0) {
        rxBuf[rxLen] = '\0';
        wchar_t wRx[48];
        MultiByteToWideChar(CP_ACP, 0, rxBuf, -1, wRx, 48);
        LogMessage(L"RX %s: %s", portName, wRx);
    }
    CloseHandle(hPort);
}

static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;
    if (g_pGPIO) {
        g_gpfDat = g_pGPIO[0x54 / 4] & 0xFF;
        g_gpgDat = g_pGPIO[0x64 / 4] & 0xFFFF;
    }

    FB_FillRect(0, 0, SCREEN_W, SCREEN_H, COL_BG);

    for (int i = 0; i < (int)NUM_BUTTONS; i++) {
        TouchButton *b = &g_buttons[i];
        WORD fill = b->pressed ? COL_ACCENT_PRESS : b->color;
        FB_FillRect(b->x, b->y, b->w, b->h, fill);
        FB_DrawRect(b->x, b->y, b->w, b->h, COL_BORDER);
        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        SetTextColor(g_memDC, (b->color == COL_AMBER) ? RGB(15, 15, 15) : RGB(255, 255, 255));
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    FB_FillRect(4, 34, 312, 24, COL_PANEL);
    FB_DrawRect(4, 34, 312, 24, COL_BORDER);

    wchar_t statusStr[64];
    wsprintfW(statusStr, L"RAM:%luK  BAT:%lu%%  GPF:%02lX  GPG:%04lX",
              g_freeRamKB, g_battPct, g_gpfDat, g_gpgDat);
    RECT rcStat = { 8, 34, 244, 58 };
    SetTextColor(g_memDC, RGB(0, 210, 240));
    DrawTextW(g_memDC, statusStr, -1, &rcStat, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    for (int bit = 0; bit < 8; bit++) {
        int lx = 248 + (bit * 8);
        WORD ledCol = (g_gpfDat & (1 << bit)) ? COL_GREEN : RGB565(45, 52, 62);
        FB_FillRect(lx, 41, 6, 10, ledCol);
    }

    FB_FillRect(4, 62, 312, 174, COL_PANEL);
    FB_DrawRect(4, 62, 312, 174, COL_BORDER);

    SetTextColor(g_memDC, RGB(225, 232, 238));
    for (int i = 0; i < g_logCount; i++) {
        RECT rcLine = { 8, 65 + (i * 12), 312, 77 + (i * 12) };
        DrawTextW(g_memDC, g_logLines[i], -1, &rcLine, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    }

    BitBlt(hdcTarget, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
}

static void InitGraphicsAndHardware(HWND hwnd) {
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
    lf.lfHeight = 12;
    lf.lfWeight = FW_BOLD;
    wcscpy(lf.lfFaceName, L"Tahoma");
    g_hFont = CreateFontIndirectW(&lf);
    SelectObject(g_memDC, g_hFont);
    ReleaseDC(hwnd, hdcScreen);

    g_pGPIO = (volatile DWORD *)VirtualAlloc(0, 0x1000, MEM_RESERVE, PAGE_NOACCESS);
    if (g_pGPIO) {
        if (!VirtualCopy((LPVOID)g_pGPIO, (LPVOID)(S3C2440_GPIO_BASE >> 8),
                         0x1000, PAGE_READWRITE | PAGE_NOCACHE | PAGE_PHYSICAL)) {
            VirtualFree((LPVOID)g_pGPIO, 0, MEM_RELEASE);
            g_pGPIO = NULL;
        }
    }
}

static void HandleButtonPress(HWND hwnd, int btnId) {
    switch (btnId) {
        case BTN_SCAN: ActionScanCom(); break;
        case BTN_HW:   ActionReadHardware(TRUE); break;
        case BTN_PORT:
            if (g_availCount > 0) {
                g_selectedPortIdx = (g_selectedPortIdx + 1) % g_availCount;
                wsprintfW(g_portBtnLabel, L"COM%d:", g_availPorts[g_selectedPortIdx]);
                g_buttons[2].label = g_portBtnLabel;
                LogMessage(L"Selected port: %s", g_portBtnLabel);
            }
            break;
        case BTN_SEND: ActionSendSerial(); break;
        case BTN_SAVE:
            ActionReadHardware(TRUE);
            LogMessage(L"Saved -> \\Storage Card\\c710_diag_log.txt");
            break;
        case BTN_EXIT: PostQuitMessage(0); break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            InitGraphicsAndHardware(hwnd);
            LogMessage(L"=== C710 60FPS Diagnostic Started ===");
            LogMessage(L"Auto-logging to c710_diag_log.txt");
            ActionReadHardware(TRUE);
            ActionScanCom();
            SetTimer(hwnd, 1, 16, NULL);
            return 0;
        case WM_TIMER: {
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
                    b->pressed = TRUE;
                    SetCapture(hwnd);
                    break;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int tx = LOWORD(lParam), ty = HIWORD(lParam);
            ReleaseCapture();
            for (int i = 0; i < (int)NUM_BUTTONS; i++) {
                TouchButton *b = &g_buttons[i];
                if (b->pressed) {
                    b->pressed = FALSE;
                    if (tx >= b->x && tx <= (b->x + b->w) && ty >= b->y && ty <= (b->y + b->h)) {
                        HandleButtonPress(hwnd, b->id);
                    }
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
            if (g_pGPIO) { VirtualFree((LPVOID)g_pGPIO, 0, MEM_RELEASE); g_pGPIO = NULL; }
            if (g_memDC) {
                SelectObject(g_memDC, g_hOldBmp);
                DeleteObject(g_hBitmap);
                DeleteObject(g_hFont);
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
    wc.lpszClassName = L"C710Diag60FPS";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710Diag60FPS", L"C710 Diagnostics",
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
