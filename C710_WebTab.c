#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define SCREEN_W   320
#define SCREEN_H   240
#define FRAME_PATH L"\\Temp\\c710frame.bmp"
#define NEED_PATH  L"\\Temp\\c710need.txt"
#define TOUCH_TMP  L"\\Temp\\c710touch.new"
#define TOUCH_PATH L"\\Temp\\c710touch.txt"

static int Lz4Decompress(const BYTE *src, int srcLen, BYTE *dst, int dstCap) {
    const BYTE *ip = src, *iend = src + srcLen;
    BYTE *op = dst, *oend = dst + dstCap;
    while (ip < iend) {
        int tok = *ip++;
        int litLen = tok >> 4;
        if (litLen == 15) {
            int s;
            do { if (ip >= iend) return -1; s = *ip++; litLen += s; } while (s == 255);
        }
        if (ip + litLen > iend || op + litLen > oend) return -1;
        memcpy(op, ip, litLen);
        ip += litLen; op += litLen;
        if (ip >= iend) break;
        if (ip + 2 > iend) return -1;
        int off = ip[0] | (ip[1] << 8);
        ip += 2;
        if (off == 0 || op - off < dst) return -1;
        int mLen = (tok & 0x0F) + 4;
        if ((tok & 0x0F) == 15) {
            int s;
            do { if (ip >= iend) return -1; s = *ip++; mLen += s; } while (s == 255);
        }
        if (op + mLen > oend) return -1;
        const BYTE *ref = op - off;
        while (mLen-- > 0) *op++ = *ref++;
    }
    return (int)(op - dst);
}

static WORD *g_fb = NULL;
static BYTE  g_compBuf[160 * 1024];
static BYTE  g_rawBuf[320 * 240 * 2];

static WORD Le16(const BYTE *p) { return (WORD)(p[0] | (p[1] << 8)); }
static DWORD Le32(const BYTE *p) { return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24); }

static BOOL PollVideoFrame(void) {
    HANDLE h = CreateFileW(FRAME_PATH, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;

    DWORD sz = GetFileSize(h, NULL);
    BOOL updated = FALSE;
    if (sz >= 6 && sz <= sizeof(g_compBuf)) {
        DWORD got = 0;
        if (ReadFile(h, g_compBuf, sz, &got, NULL) && got == sz && memcmp(g_compBuf, "C7M2", 4) == 0) {
            int count = Le16(g_compBuf + 4);
            const BYTE *p = g_compBuf + 6;
            const BYTE *end = g_compBuf + sz;
            for (int r = 0; r < count && p + 13 <= end; r++) {
                int x = Le16(p), y = Le16(p + 2), w = Le16(p + 4), rh = Le16(p + 6);
                int flag = p[8];
                DWORD dlen = Le32(p + 9);
                p += 13;
                if (p + dlen > end || x + w > SCREEN_W || y + rh > SCREEN_H) break;
                int rawBytes = w * rh * 2;
                const WORD *srcPx = NULL;
                if (flag == 1 && rawBytes <= (int)sizeof(g_rawBuf)) {
                    if (Lz4Decompress(p, (int)dlen, g_rawBuf, rawBytes) == rawBytes) srcPx = (const WORD *)g_rawBuf;
                } else if (flag == 0 && (int)dlen == rawBytes) {
                    srcPx = (const WORD *)p;
                }
                if (srcPx && g_fb) {
                    for (int row = 0; row < rh; row++) {
                        memcpy(g_fb + (y + row) * SCREEN_W + x, srcPx + row * w, w * 2);
                    }
                    updated = TRUE;
                }
                p += dlen;
            }
        }
    }
    CloseHandle(h);
    DeleteFileW(FRAME_PATH);
    return updated;
}
static HDC     g_memDC    = NULL;
static HBITMAP g_hBmp     = NULL;
static HBITMAP g_oldBm    = NULL;
static HFONT   g_fnt      = NULL;
static BOOL    g_touching = FALSE;
static DWORD   g_lastMove = 0;

static void SendTouchEvent(const char *kind, int x, int y) {
    if (x < 0) x = 0; else if (x >= SCREEN_W) x = SCREEN_W - 1;
    if (y < 0) y = 0; else if (y >= SCREEN_H) y = SCREEN_H - 1;

    HANDLE h = CreateFileW(TOUCH_TMP, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        char buf[32];
        _snprintf(buf, sizeof(buf) - 1, "%s %d %d\r\n", kind, x, y);
        buf[sizeof(buf) - 1] = '\0';
        DWORD w = 0;
        WriteFile(h, buf, (DWORD)strlen(buf), &w, NULL);
        CloseHandle(h);
        DeleteFileW(TOUCH_PATH);
        MoveFileW(TOUCH_TMP, TOUCH_PATH);
    }
}

static void DrawCloseBadge(void) {
    if (!g_fb) return;
    for (int y = 4; y < 26; y++) {
        WORD fill = (y < 15) ? ((26 << 10) | (7 << 5) | 7) : ((18 << 10) | (3 << 5) | 3);
        WORD rim  = (31 << 10) | (18 << 5) | 18;
        for (int x = 294; x < 316; x++) {
            BOOL border = (y == 4 || y == 25 || x == 294 || x == 315);
            g_fb[y * SCREEN_W + x] = border ? rim : fill;
        }
    }
    WORD wht = 0x7FFF;
    for (int d = 0; d < 10; d++) {
        int x1 = 300 + d, x2 = 309 - d, y = 10 + d;
        g_fb[y * SCREEN_W + x1] = wht; g_fb[y * SCREEN_W + x1 + 1] = wht;
        g_fb[y * SCREEN_W + x2] = wht; g_fb[y * SCREEN_W + x2 + 1] = wht;
    }
}

static void DrawStandby(void) {
    if (!g_fb) return;
    for (int y = 0; y < SCREEN_H; y++) {
        WORD c = (WORD)(((2 + y / 24) << 10) | ((5 + y / 12) << 5) | (10 + y / 8));
        for (int x = 0; x < SCREEN_W; x++) g_fb[y * SCREEN_W + x] = c;
    }
    SelectObject(g_memDC, g_fnt);
    SetBkMode(g_memDC, TRANSPARENT);
    SetTextColor(g_memDC, RGB(240, 248, 255));
    RECT r1 = { 0, 86, SCREEN_W, 114 };
    DrawTextW(g_memDC, L"C710 WebTab Touch Monitor (4:3)", -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(g_memDC, RGB(140, 210, 255));
    RECT r2 = { 0, 118, SCREEN_W, 144 };
    DrawTextW(g_memDC, L"Run c710_firefox.py on PC  |  Tap [X] to exit", -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawCloseBadge();
}

static void RequestFullFrame(void) {
    HANDLE h = CreateFileW(NEED_PATH, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}


/* Direct LCD Hardware Framebuffer via GX.DLL (GAPI) with BitBlt fallback */
typedef struct {
    DWORD cxWidth, cxHeight;
    long cbxPitch, cbyPitch, cBPP;
    DWORD ffFormat;
} CE_GXDisplayProps;

static HMODULE g_hGX = NULL;
static int (WINAPI *pGXOpenDisplay)(HWND, DWORD) = NULL;
static int (WINAPI *pGXCloseDisplay)(void) = NULL;
static void* (WINAPI *pGXBeginDraw)(void) = NULL;
static int (WINAPI *pGXEndDraw)(void) = NULL;
static CE_GXDisplayProps (WINAPI *pGXGetDisplayProperties)(void) = NULL;
static BOOL g_gxReady = FALSE;
static CE_GXDisplayProps g_gxProps;

static void InitGapi(HWND hwnd) {
    g_hGX = LoadLibraryW(L"\\Storage Card\\GX.DLL");
    if (!g_hGX) g_hGX = LoadLibraryW(L"GX.DLL");
    if (!g_hGX) return;
    pGXOpenDisplay = (void*)GetProcAddressW(g_hGX, L"?GXOpenDisplay@@YAHPAUHWND__@@K@Z");
    if (!pGXOpenDisplay) pGXOpenDisplay = (void*)GetProcAddressW(g_hGX, L"GXOpenDisplay");
    pGXCloseDisplay = (void*)GetProcAddressW(g_hGX, L"?GXCloseDisplay@@YAHXZ");
    if (!pGXCloseDisplay) pGXCloseDisplay = (void*)GetProcAddressW(g_hGX, L"GXCloseDisplay");
    pGXBeginDraw = (void*)GetProcAddressW(g_hGX, L"?GXBeginDraw@@YAPAXXZ");
    if (!pGXBeginDraw) pGXBeginDraw = (void*)GetProcAddressW(g_hGX, L"GXBeginDraw");
    pGXEndDraw = (void*)GetProcAddressW(g_hGX, L"?GXEndDraw@@YAHXZ");
    if (!pGXEndDraw) pGXEndDraw = (void*)GetProcAddressW(g_hGX, L"GXEndDraw");
    pGXGetDisplayProperties = (void*)GetProcAddressW(g_hGX, L"?GXGetDisplayProperties@@YA?AUGXDisplayProperties@@XZ");
    if (!pGXGetDisplayProperties) pGXGetDisplayProperties = (void*)GetProcAddressW(g_hGX, L"GXGetDisplayProperties");

    if (pGXOpenDisplay && pGXBeginDraw && pGXEndDraw && pGXGetDisplayProperties) {
        if (pGXOpenDisplay(hwnd, 0x0001)) {
            g_gxProps = pGXGetDisplayProperties();
            if (g_gxProps.cBPP == 16 && g_gxProps.cxWidth == SCREEN_W && g_gxProps.cxHeight == SCREEN_H) {
                g_gxReady = TRUE;
            } else if (pGXCloseDisplay) {
                pGXCloseDisplay();
            }
        }
    }
}

static void BlitFast(HWND hwnd) {
    if (g_gxReady && g_fb) {
        BYTE *lcd = (BYTE *)pGXBeginDraw();
        if (lcd) {
            for (int y = 0; y < SCREEN_H; y++) {
                WORD *dstRow = (WORD *)(lcd + y * g_gxProps.cbyPitch);
                const WORD *srcRow = g_fb + y * SCREEN_W;
                if (g_gxProps.cbxPitch == 2) {
                    memcpy(dstRow, srcRow, SCREEN_W * 2);
                } else {
                    for (int x = 0; x < SCREEN_W; x++) {
                        *(WORD *)((BYTE *)dstRow + x * g_gxProps.cbxPitch) = srcRow[x];
                    }
                }
            }
            pGXEndDraw();
            return;
        }
    }
    HDC hdc = GetDC(hwnd);
    BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
    ReleaseDC(hwnd, hdc);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HDC hdc = GetDC(hwnd);
            g_memDC = CreateCompatibleDC(hdc);
            BITMAPINFO bmi;
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth       = SCREEN_W;
            bmi.bmiHeader.biHeight      = -SCREEN_H;
            bmi.bmiHeader.biPlanes      = 1;
            bmi.bmiHeader.biBitCount    = 16;
            bmi.bmiHeader.biCompression = BI_RGB;
            g_hBmp = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, (void **)&g_fb, NULL, 0);
            g_oldBm = (HBITMAP)SelectObject(g_memDC, g_hBmp);
            LOGFONTW lf;
            memset(&lf, 0, sizeof(lf));
            lf.lfHeight = 16; lf.lfWeight = FW_BOLD;
            wcscpy(lf.lfFaceName, L"Tahoma");
            g_fnt = CreateFontIndirectW(&lf);
            ReleaseDC(hwnd, hdc);

            DrawStandby();
            RequestFullFrame();
            InitGapi(hwnd);
            SetTimer(hwnd, 1, 12, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1 && PollVideoFrame()) {
                SystemIdleTimerReset();
                DrawCloseBadge();
                BlitFast(hwnd);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            if (tx >= 286 && ty <= 34) {
                PostQuitMessage(0);
                return 0;
            }
            g_touching = TRUE;
            g_lastMove = GetTickCount();
            SetCapture(hwnd);
            SendTouchEvent("DOWN", tx, ty);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (g_touching) {
                DWORD now = GetTickCount();
                if ((now - g_lastMove) >= 65) {
                    g_lastMove = now;
                    int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
                    SendTouchEvent("MOVE", tx, ty);
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (g_touching) {
                g_touching = FALSE;
                ReleaseCapture();
                int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
                SendTouchEvent("UP", tx, ty);
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            if (g_gxReady && pGXCloseDisplay) pGXCloseDisplay();
            DeleteFileW(FRAME_PATH);
            DeleteFileW(TOUCH_PATH);
            if (g_memDC) {
                SelectObject(g_memDC, g_oldBm);
                DeleteObject(g_hBmp);
                DeleteObject(g_fnt);
                DeleteDC(g_memDC);
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"C710_WebTab_Class";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710_WebTab_Class", L"C710 WebTab",
                              WS_POPUP | WS_VISIBLE, 0, 0, SCREEN_W, SCREEN_H,
                              NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
