// === START BLOCK 1 OF 22 ===
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WND_W 320
#define WND_H 240
#define VIEW_W 216
#define VIEW_H 192
#define TICK_MS 55
#define TIMER_MAIN 1

enum TaskId { TASK_NONE = 0, TASK_FOOD, TASK_NAP, TASK_WATCH, TASK_WASH, TASK_WC, TASK_CALL, TASK_JOB };
// === END BLOCK 1 OF 22 ===




// === START BLOCK 2 OF 22 ===
struct SimState {
    int food, rest, joy, chat, clean, wc;
    int cash, day, hr, min;
    int bedLv, tvLv, boxLv, jobLv, shifts;
    int px, py, gx, gy, walkPhase, animTick;
    int task, taskTicks;
    int popX, popY, popTimer;
    COLORREF popCol;
    WCHAR popText[24];
    WCHAR note[64];
};

static struct SimState g;
static int gTab = 0;
static DWORD *gPix = NULL;
// === END BLOCK 2 OF 22 ===




// === START BLOCK 3 OF 22 ===
static const wchar_t* SaveLoc(void) {
    DWORD attr = GetFileAttributes(L"\\Storage Card");
    if (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_DIRECTORY)) return L"\\Storage Card\\c710_sims_hd.sav";
    return L"\\c710_sims_hd.sav";
}

static int BoundVal(int val, int low, int high) {
    return (val < low) ? low : ((val > high) ? high : val);
}

static void TriggerFloat(int wx, int wy, int wz, COLORREF tint, const wchar_t* label) {
    g.popX = 108 + ((wx - wy) * 14) / 10;
    g.popY = 78 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    g.popCol = tint;
    g.popTimer = 18;
    wcsncpy(g.popText, label, 23);
    g.popText[23] = 0;
}
// === END BLOCK 3 OF 22 ===




// === START BLOCK 4 OF 22 ===
static void WriteProgress(void) {
    FILE *out = _wfopen(SaveLoc(), L"w");
    if (!out) return;
    fprintf(out, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
        g.food, g.rest, g.joy, g.chat, g.clean, g.wc,
        g.cash, g.day, g.hr, g.min, g.bedLv, g.tvLv, g.boxLv, g.jobLv, g.shifts);
    fclose(out);
}




// === START BLOCK 5 OF 22 ===
static void ResetSim(void) {
    memset(&g, 0, sizeof(g));
    g.food = 80; g.rest = 85; g.joy = 75; g.chat = 70; g.clean = 90; g.wc = 85;
    g.cash = 150; g.day = 1; g.hr = 8; g.bedLv = 1; g.tvLv = 1; g.boxLv = 1; g.jobLv = 1;
    g.px = 40; g.py = 40; g.gx = 40; g.gy = 40;
    wcscpy(g.note, L"Tap any 3D object to interact!");
}

static void LoadProgress(void) {
    ResetSim();
    FILE *in = _wfopen(SaveLoc(), L"r");
    if (!in) return;
    if (fscanf(in, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
        &g.food, &g.rest, &g.joy, &g.chat, &g.clean, &g.wc,
        &g.cash, &g.day, &g.hr, &g.min, &g.bedLv, &g.tvLv, &g.boxLv, &g.jobLv, &g.shifts) == 15) {
        wcscpy(g.note, L"Save restored!");
    }
    fclose(in);
}
// === END BLOCK 5 OF 22 ===




// === START BLOCK 6 OF 22 ===
static int CalcMood(void) {
    return (g.food + g.rest + g.joy + g.chat + g.clean + g.wc) / 6;
}

static const wchar_t* RankName(void) {
    if (g.jobLv == 1) return L"Intern";
    if (g.jobLv == 2) return L"Clerk";
    if (g.jobLv == 3) return L"Manager";
    return L"CEO";
}

static void BeginAction(int act, int tx, int ty, const wchar_t* desc) {
    g.task = act;
    g.gx = tx;
    g.gy = ty;
    g.taskTicks = 0;
    wcsncpy(g.note, desc, 63);
    g.note[63] = 0;
}
// === END BLOCK 6 OF 22 ===




// === START BLOCK 7 OF 22 ===
static void StepWorld(void) {
    g.animTick++;
    if (g.popTimer > 0) { g.popTimer--; g.popY--; }

    int dx = g.gx - g.px, dy = g.gy - g.py;
    if (dx != 0 || dy != 0) {
        g.walkPhase = (g.walkPhase + 1) % 8;
        if (abs(dx) > 1) g.px += (dx > 0) ? 1 : -1; else g.px = g.gx;
        if (abs(dy) > 1) g.py += (dy > 0) ? 1 : -1; else g.py = g.gy;
    } else {
        g.walkPhase = 0;
    }

    if ((g.animTick % 4) != 0) return;
    g.min += 5;
    if (g.min >= 60) {
        g.min = 0; g.hr++;
        if (g.hr >= 24) {
            g.hr = 0; g.day++;
            if ((g.day % 3) == 0) { g.cash += 60; wcscpy(g.note, L"Tax refund! +$60"); TriggerFloat(40, 40, 28, RGB(80, 240, 100), L"+$60 Bonus!"); }
            WriteProgress();
        }
        g.food = BoundVal(g.food - 3, 0, 100); g.rest = BoundVal(g.rest - 3, 0, 100);
        g.joy = BoundVal(g.joy - 2, 0, 100); g.chat = BoundVal(g.chat - 2, 0, 100);
        g.clean = BoundVal(g.clean - 2, 0, 100); g.wc = BoundVal(g.wc - 4, 0, 100);
    }
// === END BLOCK 7 OF 22 ===




// === START BLOCK 8A ===
    if (g.px == g.gx && g.py == g.gy && g.task != TASK_NONE) {
        g.taskTicks++;
        if (g.task == TASK_FOOD) {
            g.food = BoundVal(g.food + 7 + g.boxLv * 2, 0, 100);
            if ((g.taskTicks % 3) == 1) TriggerFloat(g.px, g.py, 26, RGB(110, 235, 110), L"+Hunger");
            if (g.food >= 98 || g.taskTicks > 10) { g.task = TASK_NONE; wcscpy(g.note, L"Delicious meal!"); }
        } else if (g.task == TASK_NAP) {
            g.rest = BoundVal(g.rest + 6 + g.bedLv * 2, 0, 100);
            if ((g.taskTicks % 3) == 1) TriggerFloat(g.px, g.py, 26, RGB(130, 190, 255), L"Zzz...");
            if (g.rest >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Fully energized!"); }
// === END BLOCK 8A ===




        } else if (g.task == TASK_WATCH) {
            g.joy = BoundVal(g.joy + 6 + g.tvLv * 2, 0, 100);
            if (g.joy >= 100 || g.taskTicks > 12) { g.task = TASK_NONE; wcscpy(g.note, L"Great show!"); }
        } else if (g.task == TASK_WASH) {
            g.clean = BoundVal(g.clean + 13, 0, 100);
            if (g.clean >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Fresh & clean!"); }
        } else if (g.task == TASK_WC) {
            g.wc = BoundVal(g.wc + 18, 0, 100);
            if (g.wc >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Relieved!"); }
        } else if (g.task == TASK_CALL) {
            g.chat = BoundVal(g.chat + 10, 0, 100);
            if (g.chat >= 100 || g.taskTicks > 10) { g.task = TASK_NONE; wcscpy(g.note, L"Nice chat!"); }

// === START BLOCK 8C ===
        } else if (g.task == TASK_JOB) {
            g.rest = BoundVal(g.rest - 3, 0, 100);
            g.joy = BoundVal(g.joy - 3, 0, 100);
            g.food = BoundVal(g.food - 2, 0, 100);
            if (g.taskTicks >= 16) {
                int pay = (35 * g.jobLv) + (CalcMood() / 3);
                g.cash += pay; g.shifts++; g.task = TASK_NONE;
                g.px = 40; g.py = 40; g.gx = 40; g.gy = 40;
                if (g.jobLv < 4 && (g.shifts % 3) == 0 && CalcMood() >= 60) {
                    g.jobLv++;
                    wsprintf(g.note, L"Promoted to %s! +$%d", RankName(), pay);
                } else {
                    wsprintf(g.note, L"Shift done (%s)! +$%d", RankName(), pay);
                }
                TriggerFloat(40, 40, 28, RGB(90, 245, 110), L"+Paycheck!");
                WriteProgress();
            }
        }
    }
}
// === END BLOCK 8C ===




// === START BLOCK 9 ===
static void PutPix(int x, int y, COLORREF c) {
    if ((unsigned)x < VIEW_W && (unsigned)y < VIEW_H && gPix) {
        gPix[y * VIEW_W + x] = (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c);
    }
}

static void BlendPix(int x, int y, COLORREF c, int alpha) {
    if ((unsigned)x >= VIEW_W || (unsigned)y >= VIEW_H || !gPix) return;
    DWORD bg = gPix[y * VIEW_W + x];
    int r = (((bg >> 16) & 255) * (255 - alpha) + GetRValue(c) * alpha) >> 8;
    int gr = (((bg >> 8) & 255) * (255 - alpha) + GetGValue(c) * alpha) >> 8;
    int b = ((bg & 255) * (255 - alpha) + GetBValue(c) * alpha) >> 8;
    gPix[y * VIEW_W + x] = (r << 16) | (gr << 8) | b;
}
// === END BLOCK 9 ===




// === START BLOCK 10 ===
static POINT IsoPt(int wx, int wy, int wz) {
    POINT pt;
    pt.x = 108 + ((wx - wy) * 14) / 10;
    pt.y = 54 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return pt;
}

static COLORREF LightShade(COLORREF c, int pct) {
    int amb = (g.hr >= 20 || g.hr < 6) ? 68 : ((g.hr >= 17) ? 88 : 100);
    int k = (pct * amb) / 100;
    return RGB(BoundVal((GetRValue(c) * k) / 100, 0, 255),
               BoundVal((GetGValue(c) * k) / 100, 0, 255),
               BoundVal((GetBValue(c) * k) / 100, 0, 255));
}

static void SoftShadow(int wx, int wy, int rad) {
    POINT c = IsoPt(wx, wy, 0);
    for (int dy = -rad / 2; dy <= rad / 2; dy++) {
        for (int dx = -rad; dx <= rad; dx++) {
            int d = (dx * dx) + (dy * dy * 4);
            if (d <= rad * rad) BlendPix(c.x + dx, c.y + dy, RGB(15, 18, 25), 95 - (d * 85) / (rad * rad));
        }
    }
}
// === END BLOCK 10 ===




// === START BLOCK 11 ===
static void FillQuad(HDC hdc, POINT p0, POINT p1, POINT p2, POINT p3, COLORREF fill, COLORREF edge) {
    POINT pts[4] = { p0, p1, p2, p3 };
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, edge);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    HPEN op = (HPEN)SelectObject(hdc, pn);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, ob); SelectObject(hdc, op);
    DeleteObject(br); DeleteObject(pn);
}
// === END BLOCK 11 ===




// === START BLOCK 12 ===
static void SolidBox(HDC hdc, int x, int y, int z, int dx, int dy, int dz, COLORREF col) {
    POINT t0 = IsoPt(x, y, z + dz), t1 = IsoPt(x + dx, y, z + dz);
    POINT t2 = IsoPt(x + dx, y + dy, z + dz), t3 = IsoPt(x, y + dy, z + dz);
    POINT b1 = IsoPt(x + dx, y, z), b2 = IsoPt(x + dx, y + dy, z), b3 = IsoPt(x, y + dy, z);
    COLORREF edge = LightShade(col, 48);
    FillQuad(hdc, t3, t2, b2, b3, LightShade(col, 80), edge);
    FillQuad(hdc, t2, t1, b1, b2, LightShade(col, 64), edge);
    FillQuad(hdc, t0, t1, t2, t3, LightShade(col, 112), LightShade(col, 125));
}
// === END BLOCK 12 ===




// === START BLOCK 13A ===
static void PaintRoomBase(HDC hdc) {
    RECT bg = { 0, 0, VIEW_W, VIEW_H };
    HBRUSH bb = CreateSolidBrush(RGB(22, 28, 38));
    FillRect(hdc, &bg, bb); DeleteObject(bb);

    SolidBox(hdc, -3, 0, 0, 3, 80, 36, RGB(155, 178, 204));
    SolidBox(hdc, -3, -3, 0, 83, 3, 36, RGB(138, 162, 190));

    COLORREF sky = (g.hr >= 20 || g.hr < 6) ? RGB(18, 28, 60) : ((g.hr >= 17) ? RGB(245, 140, 80) : RGB(115, 200, 250));
    SolidBox(hdc, 0, 28, 12, 1, 24, 16, RGB(235, 240, 245));
    FillQuad(hdc, IsoPt(1, 29, 27), IsoPt(1, 51, 27), IsoPt(1, 51, 13), IsoPt(1, 29, 13), sky, RGB(85, 100, 120));

    for (int gx = 0; gx < 8; gx++) {
        for (int gy = 0; gy < 8; gy++) {
            int x = gx * 10, y = gy * 10;
            COLORREF wood = ((gx + gy) & 1) ? RGB(188, 148, 104) : RGB(206, 166, 120);
            FillQuad(hdc, IsoPt(x, y, 0), IsoPt(x + 10, y, 0), IsoPt(x + 10, y + 10, 0), IsoPt(x, y + 10, 0), LightShade(wood, 100), LightShade(wood, 78));
        }
    }




// === START BLOCK 13B ===
    int cx = 32 + ((g.animTick / 6) % 12);
    COLORREF cCol = (g.hr >= 20 || g.hr < 6) ? RGB(245, 240, 185) : RGB(250, 252, 255);
    FillQuad(hdc, IsoPt(1, cx, 23), IsoPt(1, cx + 6, 23), IsoPt(1, cx + 6, 20), IsoPt(1, cx, 20), cCol, cCol);

    FillQuad(hdc, IsoPt(25, 25, 0), IsoPt(55, 25, 0), IsoPt(55, 55, 0), IsoPt(25, 55, 0), LightShade(RGB(145, 62, 72), 100), LightShade(RGB(225, 198, 130), 100));
    FillQuad(hdc, IsoPt(28, 28, 0), IsoPt(52, 28, 0), IsoPt(52, 52, 0), IsoPt(28, 52, 0), LightShade(RGB(165, 78, 88), 100), LightShade(RGB(210, 180, 115), 100));

    SoftShadow(11, 12, 11);
    SoftShadow(41, 9, 13);
    SoftShadow(66, 18, 15);
    SoftShadow(12, 64, 11);
    SoftShadow(32, 68, 9);
}
// === END BLOCK 13B ===




// === START BLOCK 14A ===
static void PaintBackItems(HDC hdc) {
    COLORREF fCol = (g.boxLv == 1) ? RGB(215, 205, 180) : ((g.boxLv == 2) ? RGB(238, 242, 248) : RGB(170, 185, 202));
    SolidBox(hdc, 4, 5, 0, 14, 14, 28, fCol);
    SolidBox(hdc, 18, 15, 10, 1, 2, 10, RGB(75, 85, 100));

    int tvW = 12 + g.tvLv * 3;
    SolidBox(hdc, 30, 4, 0, 22, 10, 9, RGB(115, 80, 50));
    SolidBox(hdc, 32, 6, 9, tvW, 4, 11 + g.tvLv, RGB(32, 38, 48));
    if (g.task == TASK_WATCH) {
        COLORREF scr = ((g.animTick % 4) < 2) ? RGB(80, 195, 255) : RGB(255, 185, 75);
        FillQuad(hdc, IsoPt(33, 10, 19 + g.tvLv), IsoPt(31 + tvW, 10, 19 + g.tvLv),
            IsoPt(31 + tvW, 10, 10), IsoPt(33, 10, 10), scr, RGB(20, 25, 30));
    }




// === START BLOCK 14B ===
    COLORREF bCol = (g.bedLv == 1) ? RGB(75, 115, 175) : ((g.bedLv == 2) ? RGB(155, 70, 110) : RGB(65, 150, 120));
    SolidBox(hdc, 56, 3, 0, 20, 3, 15, RGB(110, 75, 45));
    SolidBox(hdc, 56, 6, 0, 20, 24, 8, RGB(230, 232, 238));
    SolidBox(hdc, 56, 13, 8, 20, 17, 1, bCol);
    SolidBox(hdc, 58, 7, 8, 7, 5, 2, RGB(248, 250, 255));
    SolidBox(hdc, 67, 7, 8, 7, 5, 2, RGB(248, 250, 255));
}
// === END BLOCK 14B ===




// === START BLOCK 15 ===
static void PaintFrontItems(HDC hdc) {
    SolidBox(hdc, 4, 56, 0, 16, 16, 3, RGB(215, 225, 235));
    SolidBox(hdc, 5, 57, 3, 2, 2, 24, RGB(175, 185, 195));
    SolidBox(hdc, 7, 57, 25, 5, 2, 2, RGB(195, 205, 215));
    if (g.task == TASK_WASH) {
        int dz = 22 - ((g.animTick % 4) * 5);
        SolidBox(hdc, 10, 62, dz, 2, 2, 3, RGB(110, 215, 255));
        SolidBox(hdc, 13, 65, dz - 2, 2, 2, 3, RGB(140, 230, 255));
    }

    SolidBox(hdc, 28, 63, 0, 9, 10, 7, RGB(238, 240, 246));
    SolidBox(hdc, 28, 69, 7, 9, 4, 7, RGB(225, 228, 236));

    SolidBox(hdc, 62, 60, 0, 14, 16, 1, RGB(165, 95, 55));
    SolidBox(hdc, 64, 76, 0, 12, 2, 27, RGB(130, 85, 50));
    SolidBox(hdc, 66, 75, 12, 2, 1, 2, RGB(230, 195, 75));
}
// === END BLOCK 15 ===




// === START BLOCK 16A ===
static void PaintSim(HDC hdc) {
    if (g.task == TASK_JOB) return;
    SoftShadow(g.px, g.py, 7);
    int step = (g.walkPhase == 0) ? 0 : (((g.walkPhase % 4) < 2) ? 2 : -2);

    SolidBox(hdc, g.px - 2 + step, g.py - 2, 0, 2, 3, 9, RGB(40, 60, 105));
    SolidBox(hdc, g.px + 1 - step, g.py + 1, 0, 2, 3, 9, RGB(50, 72, 120));
    SolidBox(hdc, g.px - 3, g.py - 3, 9, 7, 7, 10, RGB(45, 130, 220));
    SolidBox(hdc, g.px - 2, g.py - 2, 19, 5, 5, 5, RGB(245, 205, 170));
    SolidBox(hdc, g.px - 2, g.py - 2, 24, 5, 5, 2, RGB(85, 55, 35));




// === START BLOCK 16B ===
    int bob = ((g.animTick % 6) < 3) ? 1 : 0;
    POINT p = IsoPt(g.px, g.py, 32 + bob);
    int m = CalcMood();
    COLORREF pc = (m >= 60) ? RGB(50, 230, 70) : ((m >= 30) ? RGB(240, 210, 40) : RGB(235, 50, 50));
    POINT pts[4] = { { p.x, p.y - 6 }, { p.x + 4, p.y }, { p.x, p.y + 6 }, { p.x - 4, p.y } };
    HBRUSH br = CreateSolidBrush(pc);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, ob); DeleteObject(br);
}
// === END BLOCK 16B ===




// === START BLOCK 17A ===
static void RenderViewport(HDC hdc) {
    BITMAPINFO bmi = { 0 };
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = VIEW_W;
    bmi.bmiHeader.biHeight = -VIEW_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC vdc = CreateCompatibleDC(hdc);
    HBITMAP vbmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&gPix, NULL, 0);
    HBITMAP old = (HBITMAP)SelectObject(vdc, vbmp);




// === START BLOCK 17B ===
    PaintRoomBase(vdc);
    PaintBackItems(vdc);
    if ((g.px + g.py) < 92) { PaintSim(vdc); PaintFrontItems(vdc); }
    else { PaintFrontItems(vdc); PaintSim(vdc); }

    if (g.popTimer > 0) {
        SetBkMode(vdc, TRANSPARENT);
        SetTextColor(vdc, g.popCol);
        RECT pr = { g.popX - 35, g.popY - 10, g.popX + 35, g.popY + 10 };
        DrawText(vdc, g.popText, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    BitBlt(hdc, 0, 24, VIEW_W, VIEW_H, vdc, 0, 0, SRCCOPY);
    SelectObject(vdc, old); DeleteObject(vbmp); DeleteDC(vdc);
    gPix = NULL;
}
// === END BLOCK 17B ===




// === START BLOCK 18A PART 1 ===
static void UiBar(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* lbl) {
    RECT bg = { x, y, x + w, y + h };
    HBRUSH dk = CreateSolidBrush(RGB(32, 38, 48));
    FillRect(hdc, &bg, dk); DeleteObject(dk);
    COLORREF c = (val < 30) ? RGB(225, 65, 65) : ((val < 60) ? RGB(235, 190, 50) : RGB(60, 205, 90));
    int fw = (w - 2) * val / 100;
    if (fw > 0) {
        RECT fg = { x + 1, y + 1, x + 1 + fw, y + h - 1 };
        HBRUSH br = CreateSolidBrush(c);
        FillRect(hdc, &fg, br); DeleteObject(br);
    }




    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(240, 245, 255));
    RECT tr = { x + 3, y - 1, x + w, y + h };
    DrawText(hdc, lbl, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}
// === END BLOCK 18A ===




// === START BLOCK 18B PART 1 ===
static void UiBtn(HDC hdc, int x, int y, int w, int h, COLORREF col, const wchar_t* txt) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(col);
    FillRect(hdc, &r, br); DeleteObject(br);
    HPEN pn = CreatePen(PS_SOLID, 1, RGB(185, 205, 230));
    HPEN op = (HPEN)SelectObject(hdc, pn);




    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, op); DeleteObject(pn);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// === END BLOCK 18B ===




// === START BLOCK 19A ===
static void DrawScreen(HDC hdc) {
    RECT top = { 0, 0, WND_W, 24 };
    HBRUSH tb = CreateSolidBrush(RGB(20, 44, 82));
    FillRect(hdc, &top, tb); DeleteObject(tb);

    WCHAR hdr[80];
    wsprintf(hdr, L"D%d %02d:%02d $%d %s", g.day, g.hr, g.min, g.cash, RankName());
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT hr = { 6, 2, 265, 22 };
    DrawText(hdc, hdr, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    UiBtn(hdc, 270, 2, 46, 20, RGB(170, 45, 45), L"EXIT");
    RenderViewport(hdc);
// === END BLOCK 19A ===




// === START BLOCK 19B ===
    RECT side = { 216, 24, WND_W, 192 };
    HBRUSH sb = CreateSolidBrush(RGB(44, 52, 64));
    FillRect(hdc, &side, sb); DeleteObject(sb);

    if (!gTab) {
        UiBar(hdc, 221, 30, 94, 18, g.food, L"Hunger");
        UiBar(hdc, 221, 52, 94, 18, g.rest, L"Energy");
        UiBar(hdc, 221, 74, 94, 18, g.joy, L"Fun");
        UiBar(hdc, 221, 96, 94, 18, g.chat, L"Social");
        UiBar(hdc, 221, 118, 94, 18, g.clean, L"Hygiene");
        UiBar(hdc, 221, 140, 94, 18, g.wc, L"Bladder");
        UiBtn(hdc, 221, 164, 94, 22, RGB(45, 135, 85), L"SHOP / CAREER");
// === END BLOCK 19B ===




// === START BLOCK 19C ===
    } else {
        WCHAR b1[28], b2[28], b3[28], jb[32];
        wsprintf(b1, L"Bed Lv%d ($100)", g.bedLv + 1);
        wsprintf(b2, L"TV Lv%d ($100)", g.tvLv + 1);
        wsprintf(b3, L"Fridge Lv%d ($100)", g.boxLv + 1);
        wsprintf(jb, L"Shifts: %d (Mood %d%%)", g.shifts, CalcMood());
        UiBtn(hdc, 221, 30, 94, 24, RGB(70, 105, 155), (g.bedLv < 3) ? b1 : L"Bed MAX");
        UiBtn(hdc, 221, 58, 94, 24, RGB(70, 105, 155), (g.tvLv < 3) ? b2 : L"TV MAX");
        UiBtn(hdc, 221, 86, 94, 24, RGB(70, 105, 155), (g.boxLv < 3) ? b3 : L"Fridge MAX");
        SetTextColor(hdc, RGB(210, 225, 245));
        RECT jr = { 221, 118, 315, 154 };
        DrawText(hdc, jb, -1, &jr, DT_CENTER | DT_WORDBREAK);
        UiBtn(hdc, 221, 164, 94, 22, RGB(150, 95, 45), L"BACK TO NEEDS");
    }
// === END BLOCK 19C ===




// === START BLOCK 19D ===
    RECT bot = { 0, 192, WND_W, WND_H };
    HBRUSH bb = CreateSolidBrush(RGB(26, 32, 42));
    FillRect(hdc, &bot, bb); DeleteObject(bb);

    SetTextColor(hdc, RGB(255, 230, 140));
    RECT mr = { 6, 194, 314, 212 };
    DrawText(hdc, g.note, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    UiBtn(hdc, 6, 214, 72, 22, RGB(60, 110, 165), L"Chat Phone");
    UiBtn(hdc, 84, 214, 72, 22, RGB(60, 140, 100), L"Go Work");
    UiBtn(hdc, 162, 214, 72, 22, RGB(115, 95, 155), L"Save Now");
    UiBtn(hdc, 240, 214, 74, 22, RGB(130, 75, 75), L"Cancel");
}
// === END BLOCK 19D ===




// === START BLOCK 20A ===
static void HandleTap(int x, int y) {
    if (x >= 270 && y <= 24) {
        WriteProgress();
        PostQuitMessage(0);
        return;
    }

    if (x >= 216 && y >= 24 && y <= 192) {
        if (y >= 164) { gTab = !gTab; return; }
        if (gTab) {
            if (y >= 30 && y <= 54 && g.bedLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.bedLv++; wcscpy(g.note, L"Upgraded Bed!"); WriteProgress();
            } else if (y >= 58 && y <= 82 && g.tvLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.tvLv++; wcscpy(g.note, L"Upgraded TV!"); WriteProgress();
            } else if (y >= 86 && y <= 110 && g.boxLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.boxLv++; wcscpy(g.note, L"Upgraded Fridge!"); WriteProgress();
            }
            return;
        }
    }
// === END BLOCK 20A ===




// === START BLOCK 20B ===
    if (x >= 72 && x <= 116 && y >= 56 && y <= 98) {
        BeginAction(TASK_FOOD, 18, 22, L"Walking to Fridge...");
    } else if (x >= 118 && x <= 162 && y >= 72 && y <= 112) {
        BeginAction(TASK_WATCH, 40, 22, L"Watching TV...");
    } else if (x >= 158 && x <= 212 && y >= 94 && y <= 138) {
        BeginAction(TASK_NAP, 54, 24, L"Going to Sleep...");
    } else if (x >= 8 && x <= 56 && y >= 102 && y <= 148) {
        BeginAction(TASK_WASH, 22, 56, L"Taking a Shower...");
    } else if (x >= 44 && x <= 84 && y >= 132 && y <= 172) {
        BeginAction(TASK_WC, 32, 54, L"Using Bathroom...");
    } else if (x >= 96 && x <= 146 && y >= 142 && y <= 184) {
        BeginAction(TASK_JOB, 58, 56, L"Heading to Work...");
    }
// === END BLOCK 20B ===




// === START BLOCK 20C ===
    if (y >= 214) {
        if (x >= 6 && x <= 78) BeginAction(TASK_CALL, 40, 40, L"Calling a friend...");
        else if (x >= 84 && x <= 156) BeginAction(TASK_JOB, 58, 56, L"Heading to Work...");
        else if (x >= 162 && x <= 234) { WriteProgress(); wcscpy(g.note, L"Game Saved!"); }
        else if (x >= 240 && x <= 314) {
            g.task = TASK_NONE; g.gx = g.px; g.gy = g.py;
            wcscpy(g.note, L"Action cancelled.");
        }
    }
}
// === END BLOCK 20C ===




// === START BLOCK 21A ===
static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        LoadProgress();
        SetTimer(hwnd, TIMER_MAIN, TICK_MS, NULL);
        return 0;
    } else if (msg == WM_TIMER) {
        StepWorld();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    } else if (msg == WM_LBUTTONDOWN) {
        HandleTap(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
// === END BLOCK 21A ===




// === START BLOCK 21B ===
    } else if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, WND_W, WND_H);
        HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
        DrawScreen(mem);
        BitBlt(hdc, 0, 0, WND_W, WND_H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    } else if (msg == WM_DESTROY) {
        KillTimer(hwnd, TIMER_MAIN);
        WriteProgress();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}
// === END BLOCK 21B ===




// === START BLOCK 22 OF 22 ===
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710SimsHD3D";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(
        WS_EX_TOPMOST, L"C710SimsHD3D", L"C710 Sims HD 3D",
        WS_POPUP | WS_VISIBLE, 0, 0, WND_W, WND_H,
        NULL, NULL, hInst, NULL
    );
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
// === END BLOCK 22 OF 22 ===
