/* === START SECTION 1 OF 4 === */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <string.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define RGB565(r,g,b) ((WORD)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

static HDC     g_memDC  = NULL;
static HBITMAP g_hBmp   = NULL;
static HBITMAP g_oldBm  = NULL;
static WORD   *g_fb     = NULL;
static HFONT   g_fntSm  = NULL;
static HFONT   g_fntMd  = NULL;

static int     g_sceneMode = 0; /* 0=BALCONY, 1=LOUNGE, 2=WATCH DECOY, 3=TUXEDO */
static int     g_tick      = 0;

static void PutPx(int x, int y, WORD c) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) g_fb[y * SCREEN_W + x] = c;
}

static void FillRect565(int x, int y, int w, int h, WORD c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (int j = 0; j < h; j++) {
        WORD *row = g_fb + (y + j) * SCREEN_W + x;
        for (int i = 0; i < w; i++) row[i] = c;
    }
}

static void GradV(int x, int y, int w, int h, WORD top, WORD bot) {
    int r1 = (top >> 8) & 0xF8, g1 = (top >> 3) & 0xFC, b1 = (top << 3) & 0xF8;
    int r2 = (bot >> 8) & 0xF8, g2 = (bot >> 3) & 0xFC, b2 = (bot << 3) & 0xF8;
    for (int j = 0; j < h; j++) {
        int r = r1 + ((r2 - r1) * j) / (h > 1 ? h - 1 : 1);
        int g = g1 + ((g2 - g1) * j) / (h > 1 ? h - 1 : 1);
        int b = b1 + ((b2 - b1) * j) / (h > 1 ? h - 1 : 1);
        FillRect565(x, y + j, w, 1, RGB565(r, g, b));
    }
}

static void FillEllipseShaded(int cx, int cy, int rx, int ry, WORD hi, WORD mid, WORD shd) {
    for (int dy = -ry; dy <= ry; dy++) {
        for (int dx = -rx; dx <= rx; dx++) {
            float nx = (float)dx / (float)rx;
            float ny = (float)dy / (float)ry;
            float d2 = nx * nx + ny * ny;
            if (d2 <= 1.0f) {
                float light = (-nx * 0.45f - ny * 0.35f + 0.5f);
                WORD c = (light > 0.62f) ? hi : ((light > 0.25f) ? mid : shd);
                PutPx(cx + dx, cy + dy, c);
            }
        }
    }
}

static void FillCapsule(int x1, int y1, int x2, int y2, int r, WORD hi, WORD mid, WORD shd) {
    int steps = abs(x2 - x1) > abs(y2 - y1) ? abs(x2 - x1) : abs(y2 - y1);
    if (steps < 1) steps = 1;
    for (int s = 0; s <= steps; s++) {
        int cx = x1 + ((x2 - x1) * s) / steps;
        int cy = y1 + ((y2 - y1) * s) / steps;
        FillEllipseShaded(cx, cy, r, r, hi, mid, shd);
    }
}
/* === END SECTION 1 OF 4 === */




/* === START SECTION 2 OF 4 === */
static void DrawApartmentBackground(int mode, int tick) {
    if (mode == 0) {
        /* Morning Balcony overlooking city & mountains */
        GradV(0, 0, SCREEN_W, 145, RGB565(34, 68, 118), RGB565(228, 152, 98));
        FillRect565(12, 96, 26, 49, RGB565(36, 48, 72));
        FillRect565(44, 82, 32, 63, RGB565(28, 38, 60));
        FillRect565(235, 88, 34, 57, RGB565(32, 44, 68));
        FillRect565(274, 76, 36, 69, RGB565(24, 34, 56));
        FillRect565(50, 92, 4, 5, RGB565(255, 224, 130));
        FillRect565(62, 104, 4, 5, RGB565(255, 224, 130));
        FillRect565(284, 88, 4, 5, RGB565(255, 224, 130));
        GradV(0, 145, SCREEN_W, 95, RGB565(62, 54, 48), RGB565(34, 30, 28));
        FillRect565(0, 128, SCREEN_W, 4, RGB565(180, 210, 235));
        for (int x = 10; x < SCREEN_W; x += 28) {
            FillRect565(x, 132, 3, 42, RGB565(110, 135, 160));
        }
    } else if (mode == 3) {
        /* Evening Dark Blue Formal Backdrop */
        GradV(0, 0, SCREEN_W, 165, RGB565(14, 24, 44), RGB565(28, 46, 78));
        GradV(0, 165, SCREEN_W, 75, RGB565(38, 28, 22), RGB565(20, 14, 12));
        FillEllipseShaded(54, 62, 22, 28, RGB565(255, 228, 150), RGB565(140, 115, 70), RGB565(34, 52, 84));
        FillEllipseShaded(266, 62, 22, 28, RGB565(255, 228, 150), RGB565(140, 115, 70), RGB565(34, 52, 84));
    } else {
        /* Cozy Apartment Interior (Lounge + Window + Dumbbells) */
        GradV(0, 0, SCREEN_W, 162, RGB565(42, 54, 72), RGB565(26, 34, 48));
        GradV(20, 24, 78, 86, RGB565(96, 158, 218), RGB565(182, 216, 244));
        FillRect565(58, 24, 3, 86, RGB565(215, 225, 235));
        FillRect565(20, 66, 78, 3, RGB565(215, 225, 235));
        GradV(0, 162, SCREEN_W, 78, RGB565(118, 82, 52), RGB565(74, 48, 30));
        FillRect565(12, 128, 86, 44, RGB565(52, 68, 92));
        FillRect565(10, 144, 90, 28, RGB565(68, 88, 116));
        FillRect565(248, 174, 34, 4, RGB565(170, 180, 192));
        FillEllipseShaded(248, 176, 5, 9, RGB565(70, 76, 86), RGB565(40, 44, 52), RGB565(20, 22, 28));
        FillEllipseShaded(282, 176, 5, 9, RGB565(70, 76, 86), RGB565(40, 44, 52), RGB565(20, 22, 28));
    }
    (void)tick;
}

static void DrawCharacterBody(int mode, int cx, int shY) {
    WORD skHi  = RGB565(252, 218, 192), skMid = RGB565(232, 188, 158), skShd = RGB565(188, 142, 114);
    WORD whtHi = RGB565(255, 255, 255), whtMid = RGB565(228, 234, 242), whtShd = RGB565(178, 188, 202);
    WORD jnsHi = RGB565(74, 112, 158),  jnsMid = RGB565(46, 76, 116),   jnsShd = RGB565(26, 46, 76);
    WORD tuxHi = RGB565(34, 58, 104),   tuxMid = RGB565(20, 36, 70),    tuxShd = RGB565(10, 20, 44);

    if (mode == 1) {
        /* Relaxed home attire: bare athletic legs, European white briefs, white socks */
        FillCapsule(cx - 14, 142, cx - 17, 198, 9, skHi, skMid, skShd);
        FillCapsule(cx + 14, 142, cx + 17, 198, 9, skHi, skMid, skShd);
        FillCapsule(cx - 17, 184, cx - 18, 205, 7, whtHi, whtMid, whtShd);
        FillCapsule(cx + 17, 184, cx + 18, 205, 7, whtHi, whtMid, whtShd);
        FillEllipseShaded(cx, 138, 21, 12, whtHi, whtMid, whtShd);
        FillRect565(cx - 20, 128, 40, 4, RGB565(196, 206, 220));
    } else if (mode == 3) {
        /* Luxury dark blue tuxedo trousers & dress shoes */
        FillCapsule(cx - 13, 138, cx - 15, 204, 9, tuxHi, tuxMid, tuxShd);
        FillCapsule(cx + 13, 138, cx + 15, 204, 9, tuxHi, tuxMid, tuxShd);
        FillEllipseShaded(cx - 17, 206, 9, 4, RGB565(70, 76, 86), RGB565(28, 32, 38), RGB565(12, 14, 18));
        FillEllipseShaded(cx + 17, 206, 9, 4, RGB565(70, 76, 86), RGB565(28, 32, 38), RGB565(12, 14, 18));
    } else {
        /* Fitted skinny jeans & white sneakers */
        FillCapsule(cx - 13, 138, cx - 15, 201, 9, jnsHi, jnsMid, jnsShd);
        FillCapsule(cx + 13, 138, cx + 15, 201, 9, jnsHi, jnsMid, jnsShd);
        FillEllipseShaded(cx - 17, 205, 10, 5, whtHi, whtMid, whtShd);
        FillEllipseShaded(cx + 17, 205, 10, 5, whtHi, whtMid, whtShd);
    }

    /* Broad V-taper shoulders */
    FillEllipseShaded(cx - 27, shY + 4, 11, 10, skHi, skMid, skShd);
    FillEllipseShaded(cx + 27, shY + 4, 11, 10, skHi, skMid, skShd);

    if (mode == 3) {
        for (int row = 0; row < 56; row++) {
            int halfW = 28 - (row * 9) / 56;
            GradV(cx - halfW, shY + row, halfW * 2, 1, tuxHi, tuxShd);
        }
        for (int row = 0; row < 34; row++) {
            int vw = 10 - (row * 9) / 34;
            if (vw > 0) FillRect565(cx - vw, shY + row, vw * 2, 1, whtHi);
        }
        FillRect565(cx - 6, shY + 2, 12, 4, RGB565(20, 24, 32));
    } else {
        for (int row = 0; row < 54; row++) {
            int halfW = 25 - (row * 7) / 54;
            GradV(cx - halfW, shY + row, halfW * 2, 1, whtHi, whtMid);
        }
        FillRect565(cx - 14, shY + 18, 12, 2, whtShd);
        FillRect565(cx + 2,  shY + 18, 12, 2, whtShd);
        FillRect565(cx,      shY + 10, 1, 38, whtShd);
        FillEllipseShaded(cx, shY + 2, 11, 10, skHi, skMid, skShd);
    }
}
/* === END SECTION 2 OF 4 === */




/* === START SECTION 3 OF 4 === */
static void DrawCharacterHeadAndArms(int mode, int tick, int cx, int shY, int headY) {
    WORD skHi  = RGB565(252, 218, 192), skMid = RGB565(232, 188, 158), skShd = RGB565(188, 142, 114);
    WORD hrHi  = RGB565(246, 224, 152), hrMid = RGB565(212, 182, 108), hrShd = RGB565(156, 128, 72);
    WORD tuxHi = RGB565(34, 58, 104),   tuxMid = RGB565(20, 36, 70),   tuxShd = RGB565(10, 20, 44);

    WORD armHi = (mode == 3) ? tuxHi : skHi;
    WORD armMd = (mode == 3) ? tuxMid : skMid;
    WORD armSh = (mode == 3) ? tuxShd : skShd;

    /* Right arm */
    FillCapsule(cx - 29, shY + 6, cx - 35, shY + 34, 7, armHi, armMd, armSh);
    FillCapsule(cx - 35, shY + 34, cx - 31, shY + 60, 6, armHi, armMd, armSh);
    FillEllipseShaded(cx - 31, shY + 63, 5, 5, skHi, skMid, skShd);

    /* Left arm + Smartwatch decoy pose in Mode 2 */
    if (mode == 2) {
        FillCapsule(cx + 29, shY + 6, cx + 38, shY + 30, 7, armHi, armMd, armSh);
        FillCapsule(cx + 38, shY + 30, cx + 14, shY + 22, 6, armHi, armMd, armSh);
        FillEllipseShaded(cx + 10, shY + 21, 5, 5, skHi, skMid, skShd);
        FillRect565(cx + 15, shY + 16, 9, 10, RGB565(24, 30, 38));
        WORD pulse = ((tick / 4) % 2 == 0) ? RGB565(64, 210, 255) : RGB565(120, 245, 190);
        FillRect565(cx + 17, shY + 18, 5, 6, pulse);
    } else {
        FillCapsule(cx + 29, shY + 6, cx + 35, shY + 34, 7, armHi, armMd, armSh);
        FillCapsule(cx + 35, shY + 34, cx + 31, shY + 60, 6, armHi, armMd, armSh);
        FillEllipseShaded(cx + 31, shY + 63, 5, 5, skHi, skMid, skShd);
        FillRect565(cx + 27, shY + 53, 8, 6, RGB565(24, 30, 38));
        FillRect565(cx + 29, shY + 54, 4, 4, RGB565(64, 195, 255));
        if (mode == 0) {
            FillRect565(cx + 25, shY + 58, 11, 12, RGB565(235, 240, 245));
            int wisp = (tick / 3) % 6;
            PutPx(cx + 30, shY + 54 - wisp, RGB565(245, 245, 250));
        }
    }

    /* Neck, masculine jawline & blonde fade hair */
    FillRect565(cx - 7, headY + 13, 14, 14, skMid);
    FillEllipseShaded(cx, headY, 15, 18, skHi, skMid, skShd);
    FillRect565(cx - 10, headY + 8, 20, 8, skMid);
    FillEllipseShaded(cx, headY - 14, 15, 8, hrHi, hrMid, hrShd);
    FillRect565(cx - 15, headY - 12, 3, 10, hrShd);
    FillRect565(cx + 12, headY - 12, 3, 10, hrShd);

    /* Blonde brows & blinking blue eyes */
    FillRect565(cx - 9, headY - 5, 6, 2, hrShd);
    FillRect565(cx + 3, headY - 5, 6, 2, hrShd);
    if ((tick % 55) == 0) {
        FillRect565(cx - 8, headY - 1, 5, 1, skShd);
        FillRect565(cx + 3, headY - 1, 5, 1, skShd);
    } else {
        FillRect565(cx - 8, headY - 2, 5, 3, RGB565(250, 252, 255));
        FillRect565(cx + 3, headY - 2, 5, 3, RGB565(250, 252, 255));
        FillRect565(cx - 6, headY - 2, 3, 3, RGB565(46, 134, 222));
        FillRect565(cx + 4, headY - 2, 3, 3, RGB565(46, 134, 222));
    }

    /* Mouth */
    if (mode == 2 && ((tick / 3) % 2 == 0)) {
        FillEllipseShaded(cx, headY + 9, 4, 2, RGB565(165, 92, 88), RGB565(135, 68, 66), RGB565(105, 48, 48));
    } else {
        FillRect565(cx - 5, headY + 9, 10, 2, RGB565(178, 108, 102));
    }
}
/* === END SECTION 3 OF 4 === */




/* === START SECTION 4 OF 4 === */
static void DrawHudOverlay(int mode) {
    GradV(294, 4, 22, 20, RGB565(215, 64, 64), RGB565(145, 28, 28));
    SelectObject(g_memDC, g_fntSm);
    SetBkMode(g_memDC, TRANSPARENT);
    SetTextColor(g_memDC, RGB(255, 255, 255));
    RECT rX = { 294, 4, 316, 24 };
    DrawTextW(g_memDC, L"X", -1, &rX, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    GradV(8, 6, 214, 20, RGB565(22, 46, 82), RGB565(12, 26, 48));
    const wchar_t *titles[4] = {
        L"BALCONY: Morning Coffee & View",
        L"LOUNGE: Relaxed Home Attire",
        L"WATCH DECOY: Checking Ping...",
        L"EVENING: Dark Blue Tuxedo"
    };
    RECT rT = { 14, 6, 218, 26 };
    SetTextColor(g_memDC, RGB(210, 238, 255));
    DrawTextW(g_memDC, titles[mode % 4], -1, &rT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const wchar_t *labels[4] = { L"BALCONY", L"LOUNGE", L"WATCH", L"TUXEDO" };
    for (int i = 0; i < 4; i++) {
        int bx = 6 + i * 78;
        BOOL act = (mode == i);
        GradV(bx, 214, 74, 22,
              act ? RGB565(46, 148, 228) : RGB565(26, 48, 82),
              act ? RGB565(22, 88, 156)  : RGB565(14, 28, 50));
        RECT rb = { bx, 214, bx + 74, 236 };
        SetTextColor(g_memDC, RGB(255, 255, 255));
        DrawTextW(g_memDC, labels[i], -1, &rb, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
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
            lf.lfHeight = 13; lf.lfWeight = FW_BOLD;
            wcscpy(lf.lfFaceName, L"Tahoma");
            g_fntSm = CreateFontIndirectW(&lf);
            ReleaseDC(hwnd, hdc);
            SetTimer(hwnd, 1, 70, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1) {
                g_tick++;
                int breath = (int)(sin((double)g_tick * 0.14) * 1.6);
                DrawApartmentBackground(g_sceneMode, g_tick);
                DrawCharacterBody(g_sceneMode, 160, 84 + breath);
                DrawCharacterHeadAndArms(g_sceneMode, g_tick, 160, 84 + breath, 56 + breath);
                DrawHudOverlay(g_sceneMode);
                HDC hdc = GetDC(hwnd);
                BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
                ReleaseDC(hwnd, hdc);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            if (tx >= 286 && ty <= 30) {
                PostQuitMessage(0);
                return 0;
            }
            if (ty >= 210) {
                int idx = (tx - 6) / 78;
                if (idx >= 0 && idx < 4) g_sceneMode = idx;
            }
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            if (g_memDC) {
                SelectObject(g_memDC, g_oldBm);
                DeleteObject(g_hBmp);
                DeleteObject(g_fntSm);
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
    wc.lpszClassName = L"C710_AptTest_Class";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710_AptTest_Class", L"C710 AptTest",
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
/* === END SECTION 4 OF 4 === */
