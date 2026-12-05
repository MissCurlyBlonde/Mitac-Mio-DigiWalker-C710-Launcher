/*
 * C710view.c - picture viewer for .bmp files on the Mio DigiWalker C710
 * Windows CE .NET 4.2, ARM, 320x240, plain GDI.
 *
 * Opens any uncompressed BMP (1, 4, 8, 16, 24 or 32 bit). The launcher makes it the default
 * program for .bmp files, so a double tap on a picture in the file manager opens it here.
 *
 *   tap the left / right third, or swipe   previous / next picture in the same folder
 *   tap the middle                         show / hide the top bar
 *   double tap the middle                  1:1 size (drag to move around), double tap again to fit
 *   X (top right) or the Escape key        close
 *
 * Command line: a file name (quotes allowed) or a folder. With nothing it opens \Storage Card.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <string.h>

#define SCR_W     320
#define SCR_H     240
#define MAX_FILES 500
#define MAX_PIX   (16 * 1024 * 1024)

static HWND g_wnd;
static HDC g_back;
static HBITMAP g_backbmp;
static HGDIOBJ g_backold;
static HFONT f_small, f_med;

static WCHAR g_dir[200];
static WCHAR g_names[MAX_FILES][64];
static int g_n = 0, g_cur = 0;

static HBITMAP g_img = NULL;
static HDC g_imgdc = NULL;
static HGDIOBJ g_imgold = NULL;
static int g_iw = 0, g_ih = 0;
static WCHAR g_err[64];

static BOOL g_ui = TRUE, g_full = FALSE, g_down = FALSE;
static int g_px = 0, g_py = 0, g_sx = 0, g_sy = 0, g_ox = 0, g_oy = 0;
static DWORD g_lasttap = 0;

static DWORD rd32(const BYTE *p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

static DWORD rd16(const BYTE *p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8);
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* CreateFont() is not in this toolchain's Windows CE library; CreateFontIndirect() is */
static HFONT mkfont(int px, int bold)
{
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -px;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = DEFAULT_QUALITY;
    lstrcpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirect(&lf);
}

/* SetStretchBltMode is not in the build toolchain's library either, so it is looked up on the
   device itself when it is needed (the launcher does the same for the battery call) */
typedef int (WINAPI *PFN_SSBM)(HDC, int);
static void set_stretch_mode(HDC dc)
{
    static PFN_SSBM fn = NULL;
    static BOOL tried = FALSE;
    if (!tried) {
        HMODULE lib = LoadLibrary(L"coredll.dll");
        tried = TRUE;
        if (lib)
            fn = (PFN_SSBM)GetProcAddress(lib, (void *)L"SetStretchBltMode");
    }
    if (fn)
        fn(dc, COLORONCOLOR);
}

static void redraw(void)
{
    if (g_wnd)
        InvalidateRect(g_wnd, NULL, FALSE);
}

static void free_image(void)
{
    if (g_imgdc) {
        SelectObject(g_imgdc, g_imgold);
        DeleteDC(g_imgdc);
        g_imgdc = NULL;
    }
    if (g_img) {
        DeleteObject(g_img);
        g_img = NULL;
    }
}

/* the file's own header (with its palette or colour masks) goes straight to GDI, so every format GDI knows works */
static BOOL load_bmp(const WCHAR *path)
{
    static DWORD infobuf[300];
    BYTE *b = (BYTE *)infobuf;
    BYTE fh[14];
    HANDLE h;
    DWORD got = 0, off, infosz, stride, size, comp;
    int w, ah, bpp;
    LONG hgt;
    void *bits = NULL;
    HDC sdc;

    free_image();
    g_err[0] = 0;
    memset(infobuf, 0, sizeof(infobuf));
    h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        lstrcpy(g_err, L"Cannot open the file");
        return FALSE;
    }
    if (!ReadFile(h, fh, 14, &got, NULL) || got != 14 || fh[0] != 'B' || fh[1] != 'M') {
        CloseHandle(h);
        lstrcpy(g_err, L"This is not a BMP picture");
        return FALSE;
    }
    off = rd32(fh + 10);
    infosz = off - 14;
    if (off < 54 || infosz > sizeof(infobuf) ||
        !ReadFile(h, b, infosz, &got, NULL) || got != infosz || rd32(b) != 40) {
        CloseHandle(h);
        lstrcpy(g_err, L"Unsupported BMP format");
        return FALSE;
    }
    w = (int)rd32(b + 4);
    hgt = (LONG)rd32(b + 8);
    bpp = (int)rd16(b + 14);
    comp = rd32(b + 16);
    ah = (hgt < 0) ? (int)(-hgt) : (int)hgt;
    if (rd16(b + 12) != 1 || (comp != 0 && comp != 3) ||
        (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) ||
        w < 1 || w > 4096 || ah < 1 || ah > 4096) {
        CloseHandle(h);
        lstrcpy(g_err, L"Unsupported BMP format");
        return FALSE;
    }
    stride = (((DWORD)w * (DWORD)bpp + 31) / 32) * 4;
    size = stride * (DWORD)ah;
    if (size > MAX_PIX) {
        CloseHandle(h);
        lstrcpy(g_err, L"The picture is too large");
        return FALSE;
    }
    sdc = GetDC(g_wnd);
    g_img = CreateDIBSection(sdc, (BITMAPINFO *)b, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!g_img || !bits) {
        ReleaseDC(g_wnd, sdc);
        CloseHandle(h);
        g_img = NULL;
        lstrcpy(g_err, L"Not enough memory");
        return FALSE;
    }
    if (SetFilePointer(h, (LONG)off, NULL, FILE_BEGIN) == 0xFFFFFFFF ||
        !ReadFile(h, bits, size, &got, NULL) || got != size) {
        ReleaseDC(g_wnd, sdc);
        CloseHandle(h);
        DeleteObject(g_img);
        g_img = NULL;
        lstrcpy(g_err, L"The file is cut short");
        return FALSE;
    }
    CloseHandle(h);
    g_imgdc = CreateCompatibleDC(sdc);
    g_imgold = SelectObject(g_imgdc, g_img);
    ReleaseDC(g_wnd, sdc);
    g_iw = w;
    g_ih = ah;
    return TRUE;
}


typedef struct {
    DWORD dwSize;
    void *pStream;
    DWORD (CALLBACK *pfnGetData)(LPSTR, DWORD, LPARAM);
    LPARAM lParam;
    HBITMAP hbmImage;
    HPALETTE hpalImage;
    void (CALLBACK *pfnProgress)(void *, BOOL, DWORD);
    LPARAM lParamProgress;
    DWORD dwFlags;
    int iBitDepth;
    COLORREF crTransparentOverride;
} CE_DECMP_INFO;

static DWORD CALLBACK ce_img_read(LPSTR buf, DWORD sz, LPARAM lp) {
    DWORD got = 0;
    return ReadFile((HANDLE)lp, buf, sz, &got, NULL) ? got : 0;
}

static void CALLBACK ce_img_prog(void *p, BOOL b, DWORD d) {
    (void)p; (void)b; (void)d;
}

static BOOL load_via_dll(const WCHAR *dllName, const WCHAR *path) {
    HMODULE hDec = LoadLibraryW(dllName);
    HRESULT (WINAPI *pDecompress)(CE_DECMP_INFO *) = NULL;
    HANDLE hf;
    CE_DECMP_INFO di;
    BITMAP bm;
    HDC sdc;

    if (!hDec) return FALSE;
    pDecompress = (void *)GetProcAddressW(hDec, L"DecompressImageIndirect");
    if (!pDecompress) { FreeLibrary(hDec); return FALSE; }

    hf = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) { FreeLibrary(hDec); return FALSE; }

    memset(&di, 0, sizeof(di));
    di.dwSize = sizeof(di);
    di.pfnGetData = ce_img_read;
    di.lParam = (LPARAM)hf;
    di.pfnProgress = ce_img_prog;
    di.iBitDepth = 16;
    if (FAILED(pDecompress(&di)) || !di.hbmImage) {
        CloseHandle(hf);
        FreeLibrary(hDec);
        return FALSE;
    }
    CloseHandle(hf);

    memset(&bm, 0, sizeof(bm));
    GetObject(di.hbmImage, sizeof(bm), &bm);
    if (bm.bmWidth < 1 || bm.bmHeight < 1) {
        DeleteObject(di.hbmImage);
        if (di.hpalImage) DeleteObject(di.hpalImage);
        FreeLibrary(hDec);
        return FALSE;
    }

    sdc = GetDC(g_wnd);
    g_img = di.hbmImage;
    g_imgdc = CreateCompatibleDC(sdc);
    g_imgold = SelectObject(g_imgdc, g_img);
    ReleaseDC(g_wnd, sdc);
    if (di.hpalImage) DeleteObject(di.hpalImage);
    FreeLibrary(hDec);
    g_iw = bm.bmWidth;
    g_ih = bm.bmHeight;
    g_err[0] = 0;
    return TRUE;
}

static BOOL load_any_image(const WCHAR *path) {
    if (load_bmp(path)) return TRUE;
    free_image();
    if (load_via_dll(L"\\Storage Card\\ImgDcmp2.dll", path)) return TRUE;
    if (load_via_dll(L"ImgDcmp2.dll", path)) return TRUE;
    if (load_via_dll(L"\\Storage Card\\IMGDECMP.DLL", path)) return TRUE;
    lstrcpy(g_err, L"Cannot decode image (need ImgDcmp2.dll)");
    return FALSE;
}

static void clamp_pan(void)
{
    if (g_iw <= SCR_W) g_px = (SCR_W - g_iw) / 2;
    else if (g_px > 0) g_px = 0;
    else if (g_px < SCR_W - g_iw) g_px = SCR_W - g_iw;
    if (g_ih <= SCR_H) g_py = (SCR_H - g_ih) / 2;
    else if (g_py > 0) g_py = 0;
    else if (g_py < SCR_H - g_ih) g_py = SCR_H - g_ih;
}

static void open_current(void)
{
    WCHAR path[280];
    wsprintf(path, L"%s\\%s", g_dir, g_names[g_cur]);
    g_full = FALSE;
    load_any_image(path);
    g_px = (SCR_W - g_iw) / 2;
    g_py = (SCR_H - g_ih) / 2;
    redraw();
}

static void step(int d)
{
    if (g_n < 2)
        return;
    g_cur = (g_cur + d + g_n) % g_n;
    open_current();
}

static void scan_dir(const WCHAR *select)
{
    WIN32_FIND_DATA fd;
    HANDLE h;
    WCHAR pat[220];

    g_n = 0;
    g_cur = 0;
    static const WCHAR *exts[] = { L"*.bmp", L"*.jpg", L"*.jpeg", L"*.png", L"*.gif", NULL };
    int ei;
    for (ei = 0; exts[ei]; ei++) {
        wsprintf(pat, L"%s\\%s", g_dir, exts[ei]);
        h = FindFirstFile(pat, &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && g_n < MAX_FILES &&
                lstrlen(fd.cFileName) < 64) {
                lstrcpy(g_names[g_n], fd.cFileName);
                if (select && lstrcmpi(select, fd.cFileName) == 0)
                    g_cur = g_n;
                g_n++;
            }
        } while (FindNextFile(h, &fd));
        FindClose(h);
    }
}

static void box(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc;
    HBRUSH br = CreateSolidBrush(c);
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

static void text(HDC dc, HFONT f, COLORREF c, const WCHAR *s, int l, int t, int r, int b, UINT fmt)
{
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawText(dc, s, -1, &rc, fmt);
}

static void render(HDC dc)
{
    box(dc, 0, 0, SCR_W, SCR_H, RGB(0, 0, 0));
    if (g_img && g_imgdc) {
        if (g_full) {
            clamp_pan();
            BitBlt(dc, g_px, g_py, g_iw, g_ih, g_imgdc, 0, 0, SRCCOPY);
        } else if (g_iw == SCR_W && g_ih == SCR_H) {
            BitBlt(dc, 0, 0, SCR_W, SCR_H, g_imgdc, 0, 0, SRCCOPY);
        } else {
            int dw, dh;
            if (g_iw * SCR_H > g_ih * SCR_W) {
                dw = SCR_W;
                dh = g_ih * SCR_W / g_iw;
            } else {
                dh = SCR_H;
                dw = g_iw * SCR_H / g_ih;
            }
            if (dh < 1) dh = 1;
            if (dw < 1) dw = 1;
            set_stretch_mode(dc);
            StretchBlt(dc, (SCR_W - dw) / 2, (SCR_H - dh) / 2, dw, dh, g_imgdc, 0, 0, g_iw, g_ih, SRCCOPY);
        }
    } else {
        text(dc, f_med, RGB(240, 240, 240), g_err[0] ? g_err : L"No pictures here", 10, 90, SCR_W - 10, 130,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (g_ui) {
        WCHAR n[40];
        box(dc, 0, 0, SCR_W, 26, RGB(24, 16, 22));
        text(dc, f_small, RGB(240, 232, 236), g_n ? g_names[g_cur] : L"", 6, 0, 200, 26,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (g_n) {
            wsprintf(n, L"%d / %d", g_cur + 1, g_n);
            text(dc, f_small, RGB(200, 170, 180), n, 200, 0, 290, 26, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        box(dc, 292, 0, SCR_W, 26, RGB(150, 40, 90));
        text(dc, f_med, RGB(255, 255, 255), L"X", 292, 0, SCR_W, 26, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void on_up(int x, int y)
{
    int dx = x - g_sx, dy = y - g_sy;
    DWORD now = GetTickCount();

    g_down = FALSE;
    if (g_full && (iabs(dx) > 6 || iabs(dy) > 6))
        return;                                         /* that was a drag, not a tap */
    if (g_ui && x >= 292 && y < 26) {
        DestroyWindow(g_wnd);
        return;
    }
    if (!g_full && iabs(dx) >= 50 && iabs(dx) > 2 * iabs(dy)) {
        step(dx < 0 ? 1 : -1);
        return;
    }
    if (!g_full && x < SCR_W / 3) {
        step(-1);
    } else if (!g_full && x >= 2 * SCR_W / 3) {
        step(1);
    } else if (g_lasttap && now - g_lasttap < 450) {    /* double tap: 1:1 <-> fit */
        g_full = !g_full;
        g_px = (SCR_W - g_iw) / 2;
        g_py = (SCR_H - g_ih) / 2;
        g_lasttap = 0;
        redraw();
        return;
    } else {
        g_ui = !g_ui;
        redraw();
    }
    g_lasttap = now;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (g_back) {
            render(g_back);
            BitBlt(dc, 0, 0, SCR_W, SCR_H, g_back, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        g_down = TRUE;
        g_sx = x; g_sy = y; g_ox = g_px; g_oy = g_py;
        return 0;
    case WM_MOUSEMOVE:
        if (g_down && g_full) {
            g_px = g_ox + (x - g_sx);
            g_py = g_oy + (y - g_sy);
            clamp_pan();
            redraw();
        }
        return 0;
    case WM_LBUTTONUP:
        on_up(x, y);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        else if (wp == VK_LEFT) step(-1);
        else if (wp == VK_RIGHT) step(1);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

/* the file name from the command line: with or without quotes; "%1" (not filled in) counts as nothing */
static void parse_cmd(LPWSTR cmd, WCHAR *out, int n)
{
    int i = 0;
    out[0] = 0;
    if (!cmd)
        return;
    while (*cmd == L' ')
        cmd++;
    if (*cmd == L'"') {
        cmd++;
        while (*cmd && *cmd != L'"' && i < n - 1)
            out[i++] = *cmd++;
    } else {
        while (*cmd && i < n - 1)
            out[i++] = *cmd++;
    }
    out[i] = 0;
    if (out[0] == L'%')
        out[0] = 0;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow)
{
    WNDCLASS wc;
    MSG msg;
    HDC sdc;
    WCHAR arg[260], sel[64];
    DWORD attr;
    int i;

    parse_cmd(lpCmd, arg, 260);
    sel[0] = 0;
    lstrcpy(g_dir, L"\\Storage Card");
    if (arg[0]) {
        attr = GetFileAttributes(arg);
        if (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            lstrcpy(g_dir, arg);
        } else {
            for (i = lstrlen(arg) - 1; i >= 0 && arg[i] != L'\\'; i--)
                ;
            if (i > 0) {
                arg[i] = 0;
                lstrcpy(g_dir, arg);
                lstrcpyn(sel, arg + i + 1, 64);
                arg[i] = L'\\';
            } else if (i == 0) {
                lstrcpy(g_dir, L"");
                lstrcpyn(sel, arg + 1, 64);
            } else {
                lstrcpyn(sel, arg, 64);
            }
        }
    }
    {
        int n = lstrlen(g_dir);
        if (n > 0 && g_dir[n - 1] == L'\\')
            g_dir[n - 1] = 0;
    }

    f_small = mkfont(13, 0);
    f_med = mkfont(17, 1);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710Viewer";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);
    g_wnd = CreateWindow(L"C710Viewer", L"Pictures", WS_POPUP | WS_VISIBLE, 0, 0, SCR_W, SCR_H,
                         NULL, NULL, hInst, NULL);
    if (!g_wnd)
        return 1;
    sdc = GetDC(g_wnd);
    g_back = CreateCompatibleDC(sdc);
    g_backbmp = CreateCompatibleBitmap(sdc, SCR_W, SCR_H);
    g_backold = SelectObject(g_back, g_backbmp);
    ReleaseDC(g_wnd, sdc);

    scan_dir(sel[0] ? sel : NULL);
    if (g_n > 0)
        open_current();
    else
        lstrcpy(g_err, L"No .bmp pictures in this folder");

    ShowWindow(g_wnd, SW_SHOW);
    UpdateWindow(g_wnd);
    SetForegroundWindow(g_wnd);
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    free_image();
    SelectObject(g_back, g_backold);
    DeleteObject(g_backbmp);
    DeleteDC(g_back);
    return (int)msg.wParam;
}
