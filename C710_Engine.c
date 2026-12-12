/* ==================== START OF PART 1 OF 7 ==================== */
/*
 * C710_Engine.c
 * Direct-Framebuffer (0x33F72000 RGB565) 2D Game Engine & S3C2440 Hardware Utility
 * Target: Mitac Mio C710 DigiWalker (S3C2440A, 240x320 RGB565, WinCE 4.2)
 * Compile: arm-mingw32ce-gcc -std=c99 -O2 -march=armv4t -mtune=arm920t -Wall C710_Engine.c -o C710_Engine.exe -lcoredll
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

#define SCREEN_W 240
#define SCREEN_H 320
#define FB_PHYS_DEFAULT 0x33F72000u

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

typedef BOOL (WINAPI *PFN_VirtualCopy)(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);

static PFN_VirtualCopy pVirtualCopy = NULL;
static void *g_fbAllocBase = NULL;
static volatile uint16_t *g_vram = NULL;
static uint16_t g_backbuf[SCREEN_W * SCREEN_H];

static void *g_socAllocBase = NULL;
static volatile uint32_t *g_clkBase = NULL;  /* 0x4C000000 */
static volatile uint32_t *g_gpioBase = NULL; /* 0x56000000 */
static void *g_gpioAllocBase = NULL;

static uint32_t g_origMpllcon = 0;
static uint32_t g_origClkdivn = 0;
static bool g_clockBoosted = false;
static bool g_running = true;

static int g_touchX = -1;
static int g_touchY = -1;
static bool g_touchDown = false;
static uint32_t g_keysHeld = 0;

enum {
    BTN_UP     = (1u << 0),
    BTN_DOWN   = (1u << 1),
    BTN_LEFT   = (1u << 2),
    BTN_RIGHT  = (1u << 3),
    BTN_ACTION = (1u << 4),
    BTN_BOOST  = (1u << 5),
    BTN_EXIT   = (1u << 6)
};

static volatile uint8_t *MapPhys(uint32_t physAddr, uint32_t sizeBytes, DWORD protect, void **outBase) {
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
/* ===================== END OF PART 1 OF 7 ===================== */




/* ==================== START OF PART 2 OF 7 ==================== */
static bool InitHardware(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (!hCore) hCore = LoadLibraryW(L"coredll.dll");
    if (hCore) {
        pVirtualCopy = (PFN_VirtualCopy)(void *)GetProcAddressW(hCore, L"VirtualCopy");
    }
    if (!pVirtualCopy) return false;

    uint32_t fbPhys = FB_PHYS_DEFAULT;
    void *lcdBase = NULL;
    volatile uint8_t *lcd = MapPhys(0x4D000000u, 0x20u, PAGE_READONLY, &lcdBase);
    if (lcd) {
        uint32_t lcdsaddr1 = *(volatile const uint32_t *)(lcd + 0x14);
        uint32_t detected = (lcdsaddr1 & 0x3FFFFFFFu) << 1;
        if (detected >= 0x30000000u && detected < 0x34000000u) {
            fbPhys = detected;
        }
        VirtualFree(lcdBase, 0, MEM_RELEASE);
    }

    g_vram = (volatile uint16_t *)(void *)MapPhys(fbPhys, SCREEN_W * SCREEN_H * 2u, PAGE_READWRITE, &g_fbAllocBase);
    g_clkBase = (volatile uint32_t *)(void *)MapPhys(0x4C000000u, 0x20u, PAGE_READWRITE, &g_socAllocBase);
    g_gpioBase = (volatile uint32_t *)(void *)MapPhys(0x56000000u, 0xE0u, PAGE_READONLY, &g_gpioAllocBase);

    if (g_clkBase) {
        g_origMpllcon = g_clkBase[1]; /* 0x4C000004: MPLLCON */
        g_origClkdivn = g_clkBase[5]; /* 0x4C000014: CLKDIVN */
    }
    return (g_vram != NULL);
}

static void SetCpuClockMode(bool boost400MHz) {
    if (!g_clkBase) return;
    if (boost400MHz && !g_clockBoosted) {
        /* S3C2440A 405 MHz profile: MDIV=127 (0x7F), PDIV=2, SDIV=1 -> 405.00 MHz
           Set CLKDIVN = 0x05 (HCLK = FCLK/4 = 101.25 MHz, PCLK = HCLK/2 = 50.62 MHz) first for safety */
        g_clkBase[0] = 0x00FFFFFFu; /* LOCKTIME */
        g_clkBase[5] = 0x00000005u; /* CLKDIVN 1:4:8 */
        for (volatile int d = 0; d < 2000; d++) {}
        g_clkBase[1] = (127u << 12) | (2u << 4) | 1u; /* MPLLCON = 0x0007F021 */
        for (volatile int d = 0; d < 4000; d++) {}
        g_clockBoosted = true;
    } else if (!boost400MHz && g_clockBoosted) {
        /* Restore stock 283.20 MHz clock cleanly */
        g_clkBase[1] = g_origMpllcon;
        for (volatile int d = 0; d < 4000; d++) {}
        g_clkBase[5] = g_origClkdivn;
        g_clockBoosted = false;
    }
}

static double GetCurrentFclkMHz(void) {
    if (!g_clkBase) return 0.0;
    uint32_t m = g_clkBase[1];
    uint32_t mdiv = (m >> 12) & 0xFFu;
    uint32_t pdiv = (m >> 4) & 0x3Fu;
    uint32_t sdiv = m & 0x3u;
    return (2.0 * (double)(mdiv + 8) * 12.0) / ((double)(pdiv + 2) * (double)(1u << sdiv));
}

static void ShutdownHardware(void) {
    SetCpuClockMode(false);
    if (g_gpioAllocBase) { VirtualFree(g_gpioAllocBase, 0, MEM_RELEASE); g_gpioAllocBase = NULL; }
    if (g_socAllocBase)  { VirtualFree(g_socAllocBase, 0, MEM_RELEASE);  g_socAllocBase = NULL; }
    if (g_fbAllocBase)   { VirtualFree(g_fbAllocBase, 0, MEM_RELEASE);   g_fbAllocBase = NULL; }
}
/* ===================== END OF PART 2 OF 7 ===================== */




/* ==================== START OF PART 3 OF 7 ==================== */
static const uint8_t FONT_5X7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* 32 ' ' */
    {0x00,0x00,0x5F,0x00,0x00}, /* 33 '!' */
    {0x00,0x07,0x00,0x07,0x00}, /* 34 '"' */
    {0x14,0x7F,0x14,0x7F,0x14}, /* 35 '#' */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* 36 '$' */
    {0x23,0x13,0x08,0x64,0x62}, /* 37 '%' */
    {0x36,0x49,0x55,0x22,0x50}, /* 38 '&' */
    {0x00,0x05,0x03,0x00,0x00}, /* 39 ''' */
    {0x00,0x1C,0x22,0x41,0x00}, /* 40 '(' */
    {0x00,0x41,0x22,0x1C,0x00}, /* 41 ')' */
    {0x14,0x08,0x3E,0x08,0x14}, /* 42 '*' */
    {0x08,0x08,0x3E,0x08,0x08}, /* 43 '+' */
    {0x00,0x50,0x30,0x00,0x00}, /* 44 ',' */
    {0x08,0x08,0x08,0x08,0x08}, /* 45 '-' */
    {0x00,0x60,0x60,0x00,0x00}, /* 46 '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* 47 '/' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 48 '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* 49 '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* 50 '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* 51 '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* 52 '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* 53 '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 54 '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* 55 '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* 56 '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* 57 '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* 58 ':' */
    {0x00,0x56,0x36,0x00,0x00}, /* 59 ';' */
    {0x08,0x14,0x22,0x41,0x00}, /* 60 '<' */
    {0x14,0x14,0x14,0x14,0x14}, /* 61 '=' */
    {0x00,0x41,0x22,0x14,0x08}, /* 62 '>' */
    {0x02,0x01,0x51,0x09,0x06}, /* 63 '?' */
    {0x32,0x49,0x79,0x41,0x3E}, /* 64 '@' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 65 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 66 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 67 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 68 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 69 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 70 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 71 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 72 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 73 'I' */
    {0x20,0x40,0x41,0x3F,0x01}, /* 74 'J' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 75 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 76 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 77 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 78 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 79 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 80 'P' */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 81 'Q' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 82 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 83 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 84 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 85 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 86 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 87 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 88 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 89 'Y' */
    {0x61,0x51,0x49,0x45,0x43}  /* 90 'Z' */
};
/* ===================== END OF PART 3 OF 7 ===================== */




/* ==================== START OF PART 4 OF 7 ==================== */
static void GfxClear(uint16_t color) {
    uint32_t c32 = ((uint32_t)color << 16) | color;
    uint32_t *dst = (uint32_t *)(void *)g_backbuf;
    int count = (SCREEN_W * SCREEN_H) / 2;
    for (int i = 0; i < count; i++) {
        dst[i] = c32;
    }
}

static void GfxFillRect(int x, int y, int w, int h, uint16_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    for (int row = y; row < y + h; row++) {
        uint16_t *line = &g_backbuf[row * SCREEN_W + x];
        for (int col = 0; col < w; col++) {
            line[col] = color;
        }
    }
}

static void GfxDrawChar(int x, int y, char ch, uint16_t color) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch < 32 || ch > 90) ch = '?';
    const uint8_t *glyph = FONT_5X7[(int)ch - 32];
    for (int col = 0; col < 5; col++) {
        if (x + col < 0 || x + col >= SCREEN_W) continue;
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (y + row < 0 || y + row >= SCREEN_H) continue;
            if (bits & (1u << row)) {
                g_backbuf[(y + row) * SCREEN_W + (x + col)] = color;
            }
        }
    }
}

static void GfxPrintf(int x, int y, uint16_t color, const char *fmt, ...) {
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = '\0';

    int cx = x;
    for (int i = 0; buf[i]; i++) {
        if (buf[i] == '\n') {
            cx = x;
            y += 9;
            continue;
        }
        GfxDrawChar(cx, y, buf[i], color);
        cx += 6;
    }
}

static void GfxPresent(void) {
    if (!g_vram) return;
    const uint32_t *src = (const uint32_t *)(const void *)g_backbuf;
    volatile uint32_t *dst = (volatile uint32_t *)(volatile void *)g_vram;
    int count = (SCREEN_W * SCREEN_H) / 2;
    for (int i = 0; i < count; i++) {
        dst[i] = src[i];
    }
}
/* ===================== END OF PART 4 OF 7 ===================== */




/* ==================== START OF PART 5 OF 7 ==================== */
static HANDLE g_hGps = INVALID_HANDLE_VALUE;
static char g_gpsLine[96] = "WAITING FOR SIRF3 GPS...";
static char g_gpsFixInfo[64] = "FIX: SEARCHING (COM2 4800)";

static void InitGpsReader(void) {
    g_hGps = CreateFileW(L"COM2:", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_hGps == INVALID_HANDLE_VALUE) {
        strcpy(g_gpsFixInfo, "COM2 BUSY (CLOSE NAV APP)");
        return;
    }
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
    to.ReadTotalTimeoutMultiplier = 0;
    to.ReadTotalTimeoutConstant = 0;
    SetCommTimeouts(g_hGps, &to);
}

static void PollGpsNonBlocking(void) {
    if (g_hGps == INVALID_HANDLE_VALUE) return;
    static char rxAccum[128];
    static int rxLen = 0;

    char tmp[64];
    DWORD bytesRead = 0;
    if (ReadFile(g_hGps, tmp, sizeof(tmp), &bytesRead, NULL) && bytesRead > 0) {
        for (DWORD i = 0; i < bytesRead; i++) {
            char c = tmp[i];
            if (c == '\r' || c == '\n') {
                if (rxLen > 6) {
                    rxAccum[rxLen] = '\0';
                    strncpy(g_gpsLine, rxAccum, sizeof(g_gpsLine) - 1);
                    g_gpsLine[sizeof(g_gpsLine) - 1] = '\0';
                    if (strncmp(rxAccum, "$GPRMC", 6) == 0 || strncmp(rxAccum, "$GPGGA", 6) == 0) {
                        strncpy(g_gpsFixInfo, rxAccum, sizeof(g_gpsFixInfo) - 1);
                        g_gpsFixInfo[sizeof(g_gpsFixInfo) - 1] = '\0';
                    }
                }
                rxLen = 0;
            } else if (rxLen < (int)sizeof(rxAccum) - 1 && c >= 32 && c <= 126) {
                rxAccum[rxLen++] = c;
            }
        }
    }
}

static uint32_t ReadRawGpioButtons(void) {
    uint32_t raw = 0;
    if (!g_gpioBase) return 0;
    /* S3C2440 GPFDAT is offset 0x54/4 = 21, GPGDAT is offset 0x64/4 = 25 (active-low buttons) */
    uint32_t gpfDat = g_gpioBase[21] & 0xFFu;
    uint32_t gpgDat = g_gpioBase[25] & 0xFFFFu;
    if ((gpfDat & (1u << 1)) == 0) raw |= BTN_ACTION;
    if ((gpfDat & (1u << 2)) == 0) raw |= BTN_LEFT;
    if ((gpfDat & (1u << 4)) == 0) raw |= BTN_RIGHT;
    if ((gpgDat & (1u << 3)) == 0) raw |= BTN_UP;
    if ((gpgDat & (1u << 11)) == 0) raw |= BTN_DOWN;
    return raw;
}
/* ===================== END OF PART 5 OF 7 ===================== */




/* ==================== START OF PART 6 OF 7 ==================== */
static int g_shipX = 110;
static int g_shipY = 230;
static int g_starY[16];
static int g_starX[16];
static int g_score = 0;
static DWORD g_fps = 0;

static void InitDemoScene(void) {
    for (int i = 0; i < 16; i++) {
        g_starX[i] = (i * 37 + 19) % SCREEN_W;
        g_starY[i] = (i * 53 + 11) % 210;
    }
}

static void UpdateAndRenderFrame(void) {
    uint32_t btns = g_keysHeld | ReadRawGpioButtons();

    /* Touch screen controls: tap top buttons or drag ship on lower playfield */
    if (g_touchDown && g_touchY >= 0) {
        if (g_touchY < 26 && g_touchX >= 175) {
            g_running = false; /* Top-right EXIT button */
        } else if (g_touchY >= 82 && g_touchY <= 104 && g_touchX >= 10 && g_touchX <= 135) {
            SetCpuClockMode(!g_clockBoosted);
            g_touchDown = false;
        } else if (g_touchY > 115) {
            g_shipX = g_touchX - 10;
            g_shipY = g_touchY - 10;
        }
    }

    int speed = g_clockBoosted ? 5 : 3;
    if (btns & BTN_LEFT)  g_shipX -= speed;
    if (btns & BTN_RIGHT) g_shipX += speed;
    if (btns & BTN_UP)    g_shipY -= speed;
    if (btns & BTN_DOWN)  g_shipY += speed;

    if (g_shipX < 4) g_shipX = 4;
    if (g_shipX > SCREEN_W - 24) g_shipX = SCREEN_W - 24;
    if (g_shipY < 116) g_shipY = 116;
    if (g_shipY > SCREEN_H - 24) g_shipY = SCREEN_H - 24;

    /* 1. Clear backbuffer (Deep Navy) */
    GfxClear(RGB565(10, 14, 28));

    /* 2. Top Hardware Utility HUD Panel */
    GfxFillRect(0, 0, SCREEN_W, 110, RGB565(20, 30, 52));
    GfxFillRect(176, 4, 58, 18, RGB565(180, 40, 40));
    GfxPrintf(192, 9, RGB565(255, 255, 255), "EXIT");
    GfxPrintf(6, 8, RGB565(100, 220, 255), "MIO C710 DIRECT VRAM ENGINE");

    MEMORYSTATUS ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    GfxPrintf(6, 24, RGB565(230, 240, 250), "CPU: %.1f MHZ | FPS: %lu", GetCurrentFclkMHz(), (unsigned long)g_fps);
    GfxPrintf(6, 36, RGB565(180, 255, 180), "RAM FREE: %lu KB | GPF:0x%02X",
              (unsigned long)(ms.dwAvailPhys / 1024),
              g_gpioBase ? (unsigned)(g_gpioBase[21] & 0xFFu) : 0u);

    /* Live SiRFstarIII GPS Telemetry readout */
    GfxPrintf(6, 50, RGB565(255, 220, 100), "GPS: %.32s", g_gpsFixInfo);
    GfxPrintf(6, 62, RGB565(160, 180, 210), "RAW: %.32s", g_gpsLine);

    /* Interactive 405 MHz Overclock Toggle Button */
    uint16_t clkBtnCol = g_clockBoosted ? RGB565(30, 150, 70) : RGB565(50, 80, 130);
    GfxFillRect(6, 80, 132, 22, clkBtnCol);
    GfxPrintf(12, 87, RGB565(255, 255, 255), g_clockBoosted ? "CLOCK: 405MHZ [ON]" : "BOOST TO 405 MHZ");
    GfxPrintf(146, 87, RGB565(255, 255, 255), "SCORE:%d", g_score);

    /* 3. Direct-Framebuffer 2D Playfield (y = 112..319) */
    GfxFillRect(0, 110, SCREEN_W, 2, RGB565(80, 140, 220));
    for (int i = 0; i < 16; i++) {
        g_starY[i] += (i % 3) + 2;
        if (g_starY[i] >= SCREEN_H) {
            g_starY[i] = 114;
            g_starX[i] = (g_starX[i] + 47) % SCREEN_W;
            g_score++;
        }
        GfxFillRect(g_starX[i], g_starY[i], 2, 2, RGB565(220, 230, 255));
    }

    /* Player Sprite (RGB565 Ship) */
    GfxFillRect(g_shipX + 8, g_shipY, 4, 18, RGB565(80, 220, 255));
    GfxFillRect(g_shipX + 2, g_shipY + 8, 16, 8, RGB565(40, 140, 240));
    GfxFillRect(g_shipX + 6, g_shipY + 16, 8, 4, RGB565(255, 140, 40));

    /* Blit backbuffer straight into 0x33F72000 physical VRAM */
    GfxPresent();
}
/* ===================== END OF PART 6 OF 7 ===================== */





/* ==================== START OF PART 7 OF 7 ==================== */
static void HandleKeyEvent(WPARAM vk, bool isDown) {
    uint32_t mask = 0;
    switch (vk) {
        case VK_UP:     mask = BTN_UP; break;
        case VK_DOWN:   mask = BTN_DOWN; break;
        case VK_LEFT:   mask = BTN_LEFT; break;
        case VK_RIGHT:  mask = BTN_RIGHT; break;
        case VK_RETURN:
        case VK_SPACE:  mask = BTN_ACTION; break;
        case VK_ESCAPE: g_running = false; break;
        default: break;
    }
    if (isDown) g_keysHeld |= mask;
    else g_keysHeld &= ~mask;
}

static LRESULT CALLBACK EngineWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN:
            g_touchDown = true;
            g_touchX = (int)(short)LOWORD(lParam);
            g_touchY = (int)(short)HIWORD(lParam);
            return 0;
        case WM_MOUSEMOVE:
            if (g_touchDown) {
                g_touchX = (int)(short)LOWORD(lParam);
                g_touchY = (int)(short)HIWORD(lParam);
            }
            return 0;
        case WM_LBUTTONUP:
            g_touchDown = false;
            return 0;
        case WM_KEYDOWN:
            HandleKeyEvent(wParam, true);
            return 0;
        case WM_KEYUP:
            HandleKeyEvent(wParam, false);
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

    if (!InitHardware()) {
        MessageBoxW(NULL, L"Failed to map S3C2440 VRAM!", L"C710 Engine", MB_OK | MB_ICONERROR);
        return 1;
    }

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = EngineWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710DirectVramEngine";
    RegisterClassW(&wc);

    HWND hWnd = CreateWindowW(L"C710DirectVramEngine", L"C710 Engine", WS_POPUP | WS_VISIBLE,
                              0, 0, SCREEN_W, SCREEN_H, NULL, NULL, hInst, NULL);
    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    InitGpsReader();
    InitDemoScene();

    MSG msg;
    DWORD frameCounter = 0;
    DWORD lastTick = GetTickCount();

    while (g_running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        PollGpsNonBlocking();
        UpdateAndRenderFrame();

        frameCounter++;
        DWORD now = GetTickCount();
        if (now - lastTick >= 1000) {
            g_fps = frameCounter;
            frameCounter = 0;
            lastTick = now;
        }
        Sleep(1);
    }

    if (g_hGps != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hGps);
        g_hGps = INVALID_HANDLE_VALUE;
    }
    ShutdownHardware();
    return 0;
}
/* ===================== END OF PART 7 OF 7 ===================== */
