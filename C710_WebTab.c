#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define FRAME_PATH L"\\Temp\\c710frame.bmp"
#define NEED_PATH  L"\\Temp\\c710need.txt"
#define AUDIO_PATH L"\\Temp\\c710aud.bin"

#define NUM_AUDIO_BUFS 6
#define MAX_AUDIO_CHUNK 8192

typedef struct {
    WORD  wFormatTag;
    WORD  nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD  nBlockAlign;
    WORD  wBitsPerSample;
    WORD  cbSize;
} CE_WAVEFORMATEX;

typedef struct {
    LPSTR  lpData;
    DWORD  dwBufferLength;
    DWORD  dwBytesRecorded;
    DWORD  dwUser;
    DWORD  dwFlags;
    DWORD  dwLoops;
    void  *lpNext;
    DWORD  reserved;
} CE_WAVEHDR;

typedef UINT (WINAPI *PFN_waveOutOpen)(HANDLE*, UINT, const CE_WAVEFORMATEX*, DWORD, DWORD, DWORD);
typedef UINT (WINAPI *PFN_waveOutPrepareHeader)(HANDLE, CE_WAVEHDR*, UINT);
typedef UINT (WINAPI *PFN_waveOutUnprepareHeader)(HANDLE, CE_WAVEHDR*, UINT);
typedef UINT (WINAPI *PFN_waveOutWrite)(HANDLE, CE_WAVEHDR*, UINT);
typedef UINT (WINAPI *PFN_waveOutReset)(HANDLE);
typedef UINT (WINAPI *PFN_waveOutClose)(HANDLE);

static PFN_waveOutOpen            pWaveOutOpen = NULL;
static PFN_waveOutPrepareHeader   pWaveOutPrepareHeader = NULL;
static PFN_waveOutUnprepareHeader pWaveOutUnprepareHeader = NULL;
static PFN_waveOutWrite           pWaveOutWrite = NULL;
static PFN_waveOutReset           pWaveOutReset = NULL;
static PFN_waveOutClose           pWaveOutClose = NULL;

static HANDLE     g_hWaveOut = NULL;
static CE_WAVEHDR g_audHdr[NUM_AUDIO_BUFS];
static BYTE       g_audBuf[NUM_AUDIO_BUFS][MAX_AUDIO_CHUNK];
static int        g_audIdx = 0;

static void InitAudioRing(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (!hCore) return;
    pWaveOutOpen            = (PFN_waveOutOpen)GetProcAddress(hCore, L"waveOutOpen");
    pWaveOutPrepareHeader   = (PFN_waveOutPrepareHeader)GetProcAddress(hCore, L"waveOutPrepareHeader");
    pWaveOutUnprepareHeader = (PFN_waveOutUnprepareHeader)GetProcAddress(hCore, L"waveOutUnprepareHeader");
    pWaveOutWrite           = (PFN_waveOutWrite)GetProcAddress(hCore, L"waveOutWrite");
    pWaveOutReset           = (PFN_waveOutReset)GetProcAddress(hCore, L"waveOutReset");
    pWaveOutClose           = (PFN_waveOutClose)GetProcAddress(hCore, L"waveOutClose");
    if (!pWaveOutOpen || !pWaveOutWrite) return;

    CE_WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag      = 1;     /* WAVE_FORMAT_PCM */
    wf.nChannels       = 1;     /* Mono */
    wf.nSamplesPerSec  = 11025; /* 11.025 kHz */
    wf.wBitsPerSample  = 8;     /* 8-bit unsigned PCM */
    wf.nBlockAlign     = 1;
    wf.nAvgBytesPerSec = 11025;

    if (pWaveOutOpen(&g_hWaveOut, (UINT)-1, &wf, 0, 0, 0) != 0) {
        g_hWaveOut = NULL;
    }
    memset(g_audHdr, 0, sizeof(g_audHdr));
}
static void PollAudioChunk(void) {
    if (!g_hWaveOut) return;
    HANDLE h = CreateFileW(AUDIO_PATH, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;

    DWORD sz = GetFileSize(h, NULL);
    if (sz > 0 && sz <= MAX_AUDIO_CHUNK) {
        CE_WAVEHDR *hdr = &g_audHdr[g_audIdx];
        if (hdr->dwFlags & 0x00000002) { /* WHDR_PREPARED */
            pWaveOutUnprepareHeader(g_hWaveOut, hdr, sizeof(CE_WAVEHDR));
        }
        DWORD got = 0;
        if (ReadFile(h, g_audBuf[g_audIdx], sz, &got, NULL) && got > 0) {
            memset(hdr, 0, sizeof(CE_WAVEHDR));
            hdr->lpData = (LPSTR)g_audBuf[g_audIdx];
            hdr->dwBufferLength = got;
            if (pWaveOutPrepareHeader(g_hWaveOut, hdr, sizeof(CE_WAVEHDR)) == 0) {
                pWaveOutWrite(g_hWaveOut, hdr, sizeof(CE_WAVEHDR));
                g_audIdx = (g_audIdx + 1) % NUM_AUDIO_BUFS;
            }
        }
    }
    CloseHandle(h);
    DeleteFileW(AUDIO_PATH);
}

static void CloseAudioRing(void) {
    if (!g_hWaveOut) return;
    if (pWaveOutReset) pWaveOutReset(g_hWaveOut);
    for (int i = 0; i < NUM_AUDIO_BUFS; i++) {
        if (g_audHdr[i].dwFlags & 0x00000002) {
            pWaveOutUnprepareHeader(g_hWaveOut, &g_audHdr[i], sizeof(CE_WAVEHDR));
        }
    }
    if (pWaveOutClose) pWaveOutClose(g_hWaveOut);
    g_hWaveOut = NULL;
}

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
static BOOL  g_hasVideo = FALSE;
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
    if (updated) g_hasVideo = TRUE;
    return updated;
}
static HDC     g_memDC    = NULL;
static HBITMAP g_hBmp     = NULL;
static HBITMAP g_oldBm    = NULL;
static HFONT   g_fnt      = NULL;
static DWORD   g_lastRxTick   = 0;
static DWORD   g_lastSyncKick = 0;

static void KickActiveSync(void) {
    DWORD now = GetTickCount();
    if (g_lastSyncKick != 0 && (now - g_lastSyncKick) < 3500) return;
    g_lastSyncKick = now;

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(L"\\Windows\\repllog.exe", L"", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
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
    DrawTextW(g_memDC, L"C710 WebTab Streamer (Auto-Connecting USB...)", -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(g_memDC, RGB(140, 210, 255));
    RECT r2 = { 0, 118, SCREEN_W, 144 };
    DrawTextW(g_memDC, L"Run c710_firefox.py on PC  |  Tap [X] to exit", -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawCloseBadge();
}

static void RequestFullFrame(void) {
    HANDLE h = CreateFileW(NEED_PATH, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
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

            InitAudioRing();
            DrawStandby();
            KickActiveSync();
            RequestFullFrame();
            g_lastRxTick = GetTickCount();
            SetTimer(hwnd, 1, 16, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1) {
                DWORD now = GetTickCount();
                PollAudioChunk();
                if (PollVideoFrame()) {
                    g_lastRxTick = now;
                    SystemIdleTimerReset();
                    DrawCloseBadge();
                    HDC hdc = GetDC(hwnd);
                    BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
                    ReleaseDC(hwnd, hdc);
                } else if ((now - g_lastRxTick) > 3500) {
                    /* Auto-recover USB ActiveSync link if cable bumped or dropped */
                    KickActiveSync();
                    RequestFullFrame();
                    g_lastRxTick = now;
                }
            }
            return 0;
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            if (tx >= 286 && ty <= 34) PostQuitMessage(0);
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
            CloseAudioRing();
            DeleteFileW(FRAME_PATH);
            DeleteFileW(AUDIO_PATH);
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
