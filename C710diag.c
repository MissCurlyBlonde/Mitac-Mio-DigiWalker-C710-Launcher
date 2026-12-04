#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/* Windows CE VirtualCopy prototype for direct physical register access */
BOOL VirtualCopy(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);
#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x00000400
#endif

/* Samsung S3C2440 Physical Register Base Addresses */
#define S3C2440_GPIO_BASE  0x56000000

/* Screen & Framebuffer Constants */
#define SCREEN_W           320
#define SCREEN_H           240
#define MAX_LOG_LINES      14
#define MAX_LINE_LEN       52

/* RGB565 Color Palette (Modern Dark Telemetry Theme) */
#define RGB565(r, g, b)    ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))
#define COL_BG             RGB565(18, 22, 28)
#define COL_PANEL          RGB565(28, 34, 44)
#define COL_BORDER         RGB565(55, 68, 88)
#define COL_ACCENT         RGB565(0, 180, 216)
#define COL_ACCENT_PRESS   RGB565(0, 120, 150)
#define COL_GREEN          RGB565(46, 204, 113)
#define COL_AMBER          RGB565(241, 196, 15)
#define COL_RED            RGB565(231, 76, 60)
#define COL_TEXT           RGB565(236, 240, 241)
#define COL_TEXT_DIM       RGB565(149, 165, 166)

/* Custom Touchscreen Button Definition */
typedef struct {
    int id;
    int x, y, w, h;
    const wchar_t *label;
    WORD color;
    BOOL pressed;
} TouchButton;

enum {
    BTN_SCAN = 1,
    BTN_HW,
    BTN_PORT,
    BTN_SEND,
    BTN_SAVE,
    BTN_EXIT
};

static TouchButton g_buttons[] = {
    { BTN_SCAN,   4,   4, 52, 26, L"SCAN",  COL_ACCENT, FALSE },
    { BTN_HW,    60,   4, 48, 26, L"HW",    COL_ACCENT, FALSE },
    { BTN_PORT, 112,   4, 54, 26, L"COM1:", COL_PANEL,  FALSE },
    { BTN_SEND, 170,   4, 48, 26, L"SEND",  COL_GREEN,  FALSE },
    { BTN_SAVE, 222,   4, 54, 26, L"SAVE",  COL_AMBER,  FALSE },
    { BTN_EXIT, 280,   4, 36, 26, L"X",     COL_RED,    FALSE }
};
#define NUM_BUTTONS (sizeof(g_buttons) / sizeof(g_buttons[0]))

/* Off-screen 16-bit RGB565 Framebuffer State */
static HDC     g_memDC   = NULL;
static HBITMAP g_hBitmap = NULL;
static HBITMAP g_hOldBmp = NULL;
static WORD   *g_pPixels = NULL;
static HFONT   g_hFont   = NULL;

/* Ring Buffer for On-Screen Console Log */
static wchar_t g_logLines[MAX_LOG_LINES][MAX_LINE_LEN];
static int     g_logCount = 0;

/* Available COM Ports */
static int     g_availPorts[9];
static int     g_availCount = 0;
static int     g_selectedPortIdx = 0;
static wchar_t g_portBtnLabel[12] = L"COM1:";

/* Live Mapped GPIO Pointer & Telemetry */
static volatile DWORD *g_pGPIO = NULL;
static DWORD   g_gpfDat = 0;
static DWORD   g_gpgDat = 0;
static DWORD   g_freeRamKB = 0;
static DWORD   g_battPct = 0;
static DWORD   g_battMv = 0;
static DWORD   g_frameCount = 0;

/* Write a line directly to \Storage Card\c710_diag_log.txt */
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
        /* Fallback to root flash if SD card is not present */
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

/* Push message to both the 60 FPS screen log and the SD card .txt file */
static void LogMessage(const wchar_t *fmt, ...) {
    wchar_t wBuf[128];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(wBuf, 127, fmt, args);
    va_end(args);
    wBuf[127] = L'\0';

    /* Add to on-screen ring buffer */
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

    /* Convert to ASCII and append to .txt file on SD card */
    char aBuf[128];
    WideCharToMultiByte(CP_ACP, 0, wBuf, -1, aBuf, sizeof(aBuf), NULL, NULL);
    AppendToLogFile(aBuf);
}

/* Fast Direct Pixel Rectangle Fill in RGB565 Framebuffer */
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

/* Fast 1px Border Box in RGB565 Framebuffer */
static void FB_DrawRect(int x, int y, int w, int h, WORD color) {
    FB_FillRect(x, y, w, 1, color);
    FB_FillRect(x, y + h - 1, w, 1, color);
    FB_FillRect(x, y, 1, h, color);
    FB_FillRect(x + w - 1, y, 1, h, color);
}

/* Scan COM1-COM9 */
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

/* Poll Hardware & S3C2440 Registers */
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

/* Transmit Serial Test Command */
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

/* Render Complete 320x240 Frame into Off-Screen RGB565 Buffer */
static void RenderFrame(HDC hdcTarget) {
    if (!g_pPixels) return;
    g_frameCount++;

    /* Live poll GPIO every frame (60 FPS) so button presses show instantaneously */
    if (g_pGPIO) {
        g_gpfDat = g_pGPIO[0x54 / 4] & 0xFF;
        g_gpgDat = g_pGPIO[0x64 / 4] & 0xFFFF;
    }

    /* 1. Clear Background */
    FB_FillRect(0, 0, SCREEN_W, SCREEN_H, COL_BG);

    /* 2. Draw Top Custom Buttons */
    for (int i = 0; i < (int)NUM_BUTTONS; i++) {
        TouchButton *b = &g_buttons[i];
        WORD fill = b->pressed ? COL_ACCENT_PRESS : b->color;
        FB_FillRect(b->x, b->y, b->w, b->h, fill);
        FB_DrawRect(b->x, b->y, b->w, b->h, COL_BORDER);

        RECT rc = { b->x, b->y, b->x + b->w, b->y + b->h };
        SetTextColor(g_memDC, (b->color == COL_AMBER) ? RGB(15, 15, 15) : RGB(255, 255, 255));
        DrawTextW(g_memDC, b->label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 3. Draw Live Telemetry & GPIO Bar */
    FB_FillRect(4, 34, 312, 24, COL_PANEL);
