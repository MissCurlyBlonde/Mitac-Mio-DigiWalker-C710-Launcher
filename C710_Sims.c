// === START SECTION 1 OF 18 ===
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WND_W 320
#define WND_H 240
#define TICK_MS 60
#define TIMER_MAIN 1

enum TaskId { TASK_NONE = 0, TASK_FOOD, TASK_NAP, TASK_WATCH, TASK_WASH, TASK_WC, TASK_CALL, TASK_JOB };
// === END SECTION 1 OF 18 ===




// === START SECTION 2 OF 18 ===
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
static int gTab = 0; // 0 = Needs, 1 = Shop/Career
// === END SECTION 2 OF 18 ===




// === START SECTION 3 OF 18 ===
static const wchar_t* GetSavePath(void) {
    DWORD a = GetFileAttributes(L"\\Storage Card");
    if (a != 0xFFFFFFFF && (a & FILE_ATTRIBUTE_DIRECTORY)) return L"\\Storage Card\\c710_sims_pro.sav";
    return L"\\c710_sims_pro.sav";
}

static int Clamp(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static void ShowPopup(int wx, int wy, int wz, COLORREF col, const wchar_t* txt) {
    g.popX = 108 + ((wx - wy) * 14) / 10;
    g.popY = 78 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    g.popCol = col;
    g.popTimer = 18;
    wcsncpy(g.popText, txt, 23);
    g.popText[23] = 0;
}
// === END SECTION 3 OF 18 ===




// === START SECTION 4 OF 18 ===
static void SaveGame(void) {
    FILE *fp = _wfopen(GetSavePath(), L"w");
    if (!fp) return;
    fprintf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
        g.food, g.rest, g.joy, g.chat, g.clean, g.wc,
        g.cash, g.day, g.hr, g.min, g.bedLv, g.tvLv, g.boxLv, g.jobLv, g.shifts);
    fclose(fp);
}

static void ResetGame(void) {
    memset(&g, 0, sizeof(g));
    g.food = 80; g.rest = 85; g.joy = 75; g.chat = 70; g.clean = 90; g.wc = 85;
    g.cash = 150; g.day = 1; g.hr = 8; g.bedLv = 1; g.tvLv = 1; g.boxLv = 1; g.jobLv = 1;
    g.px = 40; g.py = 40; g.gx = 40; g.gy = 40;
    wcscpy(g.note, L"Tap any 3D object to interact!");
}

static void LoadGame(void) {
    ResetGame();
    FILE *fp = _wfopen(GetSavePath(), L"r");
    if (!fp) return;
    if (fscanf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
        &g.food, &g.rest, &g.joy, &g.chat, &g.clean, &g.wc,
        &g.cash, &g.day, &g.hr, &g.min, &g.bedLv, &g.tvLv, &g.boxLv, &g.jobLv, &g.shifts) == 15) {
        wcscpy(g.note, L"Save restored!");
    }
    fclose(fp);
}
// === END SECTION 4 OF 18 ===





// === START SECTION 5 OF 18 ===
static int GetMood(void) {
    return (g.food + g.rest + g.joy + g.chat + g.clean + g.wc) / 6;
}

static const wchar_t* JobTitle(void) {
    if (g.jobLv == 1) return L"Intern";
    if (g.jobLv == 2) return L"Clerk";
    if (g.jobLv == 3) return L"Manager";
    return L"CEO";
}

static void StartTask(int task, int tx, int ty, const wchar_t* msg) {
    g.task = task;
    g.gx = tx;
    g.gy = ty;
    g.taskTicks = 0;
    wcsncpy(g.note, msg, 63);
    g.note[63] = 0;
}
// === END SECTION 5 OF 18 ===




// === START SECTION 6 OF 18 ===
static void StepSimulation(void) {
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
            if ((g.day % 3) == 0) { g.cash += 60; wcscpy(g.note, L"Tax refund! +$60"); ShowPopup(40, 40, 28, RGB(80, 240, 100), L"+$60 Bonus!"); }
            SaveGame();
        }
        g.food = Clamp(g.food - 3, 0, 100); g.rest = Clamp(g.rest - 3, 0, 100);
        g.joy = Clamp(g.joy - 2, 0, 100); g.chat = Clamp(g.chat - 2, 0, 100);
        g.clean = Clamp(g.clean - 2, 0, 100); g.wc = Clamp(g.wc - 4, 0, 100);
    }




// === START SECTION 7 OF 18 ===
    if (g.px == g.gx && g.py == g.gy && g.task != TASK_NONE) {
        g.taskTicks++;
        if (g.task == TASK_FOOD) {
            g.food = Clamp(g.food + 7 + g.boxLv * 2, 0, 100); g.wc = Clamp(g.wc - 2, 0, 100);
            if ((g.taskTicks % 3) == 1) ShowPopup(g.px, g.py, 26, RGB(110, 235, 110), L"+Hunger");
            if (g.food >= 98 || g.taskTicks > 10) { g.task = TASK_NONE; wcscpy(g.note, L"Delicious meal!"); }
        } else if (g.task == TASK_NAP) {
            g.rest = Clamp(g.rest + 6 + g.bedLv * 2, 0, 100);
            if ((g.taskTicks % 3) == 1) ShowPopup(g.px, g.py, 26, RGB(130, 190, 255), L"Zzz...");
            if (g.rest >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Fully energized!"); }
        } else if (g.task == TASK_WATCH) {
            g.joy = Clamp(g.joy + 6 + g.tvLv * 2, 0, 100);
            if ((g.taskTicks % 3) == 1) ShowPopup(g.px, g.py, 26, RGB(255, 225, 90), L"+Fun");
            if (g.joy >= 100 || g.taskTicks > 12) { g.task = TASK_NONE; wcscpy(g.note, L"Awesome show!"); }
        } else if (g.task == TASK_WASH) {
            g.clean = Clamp(g.clean + 13, 0, 100);
            if ((g.taskTicks % 2) == 1) ShowPopup(g.px, g.py, 26, RGB(120, 235, 255), L"+Hygiene");
            if (g.clean >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Fresh & clean!"); }
        } else if (g.task == TASK_WC) {
            g.wc = Clamp(g.wc + 18, 0, 100);
            if (g.wc >= 100) { g.task = TASK_NONE; wcscpy(g.note, L"Relieved!"); ShowPopup(g.px, g.py, 26, RGB(150, 240, 180), L"+Bladder"); }
        } else if (g.task == TASK_CALL) {
            g.chat = Clamp(g.chat + 10, 0, 100);
            if ((g.taskTicks % 3) == 1) ShowPopup(g.px, g.py, 26, RGB(255, 165, 220), L"+Social");
            if (g.chat >= 100 || g.taskTicks > 10) { g.task = TASK_NONE; wcscpy(g.note, L"Great chat!"); }
        } else if (g.task == TASK_JOB) {
            g.rest = Clamp(g.rest - 3, 0, 100); g.joy = Clamp(g.joy - 3, 0, 100); g.food = Clamp(g.food - 2, 0, 100);
            if (g.taskTicks >= 16) {
                int pay = (35 * g.jobLv) + (GetMood() / 3);
                g.cash += pay; g.shifts++; g.task = TASK_NONE;
                g.px = 40; g.py = 40; g.gx = 40; g.gy = 40;
                if (g.jobLv < 4 && (g.shifts % 3) == 0 && GetMood() >= 60) {
                    g.jobLv++;
                    wsprintf(g.note, L"Promoted to %s! +$%d", JobTitle(), pay);
                } else {
                    wsprintf(g.note, L"Shift done (%s)! +$%d", JobTitle(), pay);
                }
                ShowPopup(40, 40, 28, RGB(90, 245, 110), L"+Paycheck!");
                SaveGame();
            }
        }
    }
}
// === END SECTION 7 OF 18 ===





// === START SECTION 8 OF 18 ===
static POINT IsoPt(int wx, int wy, int wz) {
    POINT pt;
    pt.x = 108 + ((wx - wy) * 14) / 10;
    pt.y = 78 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return pt;
}

static COLORREF Shade(COLORREF c, int pct) {
    int amb = (g.hr >= 20 || g.hr < 6) ? 72 : ((g.hr >= 17) ? 90 : 100);
    int k = (pct * amb) / 100;
    return RGB(Clamp((GetRValue(c) * k) / 100, 0, 255),
               Clamp((GetGValue(c) * k) / 100, 0, 255),
               Clamp((GetBValue(c) * k) / 100, 0, 255));
}

static void DrawPoly4(HDC hdc, POINT a, POINT b, POINT c, POINT d, COLORREF fill, COLORREF line) {
    POINT p[4] = { a, b, c, d };
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, line);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    HPEN op = (HPEN)SelectObject(hdc, pn);
    Polygon(hdc, p, 4);
    SelectObject(hdc, ob); SelectObject(hdc, op);
    DeleteObject(br); DeleteObject(pn);
}

static void Box3D(HDC hdc, int x, int y, int z, int dx, int dy, int dz, COLORREF col) {
    POINT t0 = IsoPt(x, y, z + dz), t1 = IsoPt(x + dx, y, z + dz);
    POINT t2 = IsoPt(x + dx, y + dy, z + dz), t3 = IsoPt(x, y + dy, z + dz);
    POINT b1 = IsoPt(x + dx, y, z), b2 = IsoPt(x + dx, y + dy, z), b3 = IsoPt(x, y + dy, z);
    COLORREF edge = Shade(col, 42);
    DrawPoly4(hdc, t3, t2, b2, b3, Shade(col, 78), edge);
    DrawPoly4(hdc, t2, t1, b1, b2, Shade(col, 62), edge);
    DrawPoly4(hdc, t0, t1, t2, t3, Shade(col, 108), edge);
}
// === END SECTION 8 OF 18 ===




// === START SECTION 9 OF 18 ===
static void DrawRoomShell(HDC hdc) {
    RECT bg = { 0, 24, 216, 192 };
    HBRUSH bb = CreateSolidBrush(RGB(26, 32, 42));
    FillRect(hdc, &bg, bb);
    DeleteObject(bb);

    Box3D(hdc, -3, 0, 0, 3, 80, 35, RGB(155, 178, 204));
    Box3D(hdc, -3, -3, 0, 83, 3, 35, RGB(138, 162, 190));

    // Window on left wall with Day/Evening/Night sky
    COLORREF sky = (g.hr >= 20 || g.hr < 6) ? RGB(20, 30, 65) : ((g.hr >= 17) ? RGB(245, 145, 85) : RGB(125, 205, 250));
    Box3D(hdc, 0, 30, 12, 1, 20, 16, RGB(230, 235, 242));
    DrawPoly4(hdc, IsoPt(1, 31, 27), IsoPt(1, 49, 27), IsoPt(1, 49, 13), IsoPt(1, 31, 13), sky, RGB(90, 105, 125));

    // Checkered 8x8 hardwood floor
    for (int gx = 0; gx < 8; gx++) {
        for (int gy = 0; gy < 8; gy++) {
            int x = gx * 10, y = gy * 10;
            COLORREF tile = ((gx + gy) & 1) ? RGB(194, 164, 122) : RGB(212, 184, 142);
            DrawPoly4(hdc, IsoPt(x, y, 0), IsoPt(x + 10, y, 0),
                IsoPt(x + 10, y + 10, 0), IsoPt(x, y + 10, 0), Shade(tile, 100), Shade(tile, 75));
        }
    }

    // Center living room rug
    DrawPoly4(hdc, IsoPt(26, 26, 0), IsoPt(54, 26, 0), IsoPt(54, 54, 0), IsoPt(26, 54, 0), Shade(RGB(145, 65, 75), 100), Shade(RGB(220, 195, 130), 100));
}
// === END SECTION 9 OF 18 ===





// === START SECTION 10 OF 18 ===
static void DrawBackFurniture(HDC hdc) {
    // Fridge (changes from beige -> white -> stainless steel with level)
    COLORREF fCol = (g.boxLv == 1) ? RGB(215, 205, 180) : ((g.boxLv == 2) ? RGB(235, 240, 245) : RGB(175, 190, 205));
    Box3D(hdc, 4, 5, 0, 14, 14, 28, fCol);
    Box3D(hdc, 18, 15, 10, 1, 2, 9, RGB(80, 90, 105));

    // TV Stand + TV (grows wider & glows when watching)
    int tvW = 12 + g.tvLv * 3;
    Box3D(hdc, 30, 4, 0, 22, 10, 9, RGB(115, 80, 50));
    Box3D(hdc, 32, 6, 9, tvW, 4, 11 + g.tvLv, RGB(35, 42, 52));
    if (g.task == TASK_WATCH) {
        COLORREF scr = ((g.animTick % 4) < 2) ? RGB(80, 195, 255) : RGB(255, 185, 75);
        DrawPoly4(hdc, IsoPt(33, 10, 19 + g.tvLv), IsoPt(31 + tvW, 10, 19 + g.tvLv),
            IsoPt(31 + tvW, 10, 10), IsoPt(33, 10, 10), scr, RGB(20, 25, 30));
    }

    // Bed (headboard, mattress, pillow & colored blanket by upgrade level)
    COLORREF bCol = (g.bedLv == 1) ? RGB(75, 115, 175) : ((g.bedLv == 2) ? RGB(155, 70, 110) : RGB(65, 150, 120));
    Box3D(hdc, 56, 3, 0, 20, 3, 15, RGB(110, 75, 45));
    Box3D(hdc, 56, 6, 0, 20, 24, 8, RGB(230, 232, 238));
    Box3D(hdc, 56, 13, 8, 20, 17, 1, bCol);
    Box3D(hdc, 58, 7, 8, 16, 5, 2, RGB(248, 250, 255));
}
// === END SECTION 10 OF 18 ===




// === START SECTION 11 OF 18 ===
static void DrawFrontFurniture(HDC hdc) {
    // Shower Tray, Chrome Pipe & Water Spray when active
    Box3D(hdc, 4, 56, 0, 16, 16, 3, RGB(215, 225, 235));
    Box3D(hdc, 5, 57, 3, 2, 2, 24, RGB(175, 185, 195));
    Box3D(hdc, 7, 57, 25, 5, 2, 2, RGB(195, 205, 215));
    if (g.task == TASK_WASH) {
        int dropZ = 22 - ((g.animTick % 4) * 5);
        Box3D(hdc, 10, 62, dropZ, 2, 2, 3, RGB(110, 215, 255));
        Box3D(hdc, 13, 65, dropZ - 2, 2, 2, 3, RGB(140, 230, 255));
    }

    // Porcelain Toilet (Base, Bowl & Cistern Tank)
    Box3D(hdc, 28, 63, 0, 9, 10, 7, RGB(238, 240, 246));
    Box3D(hdc, 28, 69, 7, 9, 4, 7, RGB(225, 228, 236));

    // Front Door & Welcome Mat (Work Exit)
    Box3D(hdc, 62, 60, 0, 14, 16, 1, RGB(165, 95, 55));
    Box3D(hdc, 64, 76, 0, 12, 2, 27, RGB(130, 85, 50));
    Box3D(hdc, 66, 75, 12, 2, 1, 2, RGB(230, 195, 75));
}
// === END SECTION 11 OF 18 ===




// === START SECTION 12 OF 18 ===
static void DrawSim3D(HDC hdc) {
    if (g.task == TASK_JOB) return;
    int step = (g.walkPhase == 0) ? 0 : (((g.walkPhase % 4) < 2) ? 2 : -2);

    // Left & Right Legs (swing alternately while walking)
    Box3D(hdc, g.px - 2 + step, g.py - 2, 0, 2, 3, 9, RGB(40, 60, 105));
    Box3D(hdc, g.px + 1 - step, g.py + 1, 0, 2, 3, 9, RGB(50, 72, 120));

    // Torso, Head & Hair
    Box3D(hdc, g.px - 3, g.py - 3, 9, 7, 7, 10, RGB(45, 130, 220));
    Box3D(hdc, g.px - 2, g.py - 2, 19, 5, 5, 5, RGB(245, 205, 170));
    Box3D(hdc, g.px - 2, g.py - 2, 24, 5, 5, 2, RGB(85, 55, 35));

    // Animated Floating Plumbob Diamond
    int bob = ((g.animTick % 6) < 3) ? 1 : 0;
    POINT p = IsoPt(g.px, g.py, 32 + bob);
    int m = GetMood();
    COLORREF pc = (m >= 60) ? RGB(50, 230, 70) : ((m >= 30) ? RGB(240, 210, 40) : RGB(235, 50, 50));
    POINT pts[4] = { { p.x, p.y - 6 }, { p.x + 4, p.y }, { p.x, p.y + 6 }, { p.x - 4, p.y } };
    HBRUSH br = CreateSolidBrush(pc);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, ob); DeleteObject(br);
}
// === END SECTION 12 OF 18 ===





// === START SECTION 13 OF 18 ===
static void RenderScene3D(HDC hdc) {
    DrawRoomShell(hdc);
    DrawBackFurniture(hdc);

    // Painter's Algorithm: draw Sim before or after front furniture by depth
    if ((g.px + g.py) < 92) {
        DrawSim3D(hdc);
        DrawFrontFurniture(hdc);
    } else {
        DrawFrontFurniture(hdc);
        DrawSim3D(hdc);
    }

    if (g.popTimer > 0) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, g.popCol);
        RECT pr = { g.popX - 35, g.popY - 10, g.popX + 35, g.popY + 10 };
        DrawText(hdc, g.popText, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
// === END SECTION 13 OF 18 ===




// === START SECTION 14A ===
static void DrawMeter(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* lbl) {
    RECT bg = { x, y, x + w, y + h };
    HBRUSH dk = CreateSolidBrush(RGB(32, 38, 48));
    FillRect(hdc, &bg, dk);
    DeleteObject(dk);
    COLORREF c = (val < 30) ? RGB(225, 65, 65) : ((val < 60) ? RGB(235, 190, 50) : RGB(60, 205, 90));
    int fw = (w - 2) * val / 100;
    if (fw > 0) {
        RECT fg = { x + 1, y + 1, x + 1 + fw, y + h - 1 };
        HBRUSH br = CreateSolidBrush(c);
        FillRect(hdc, &fg, br);
        DeleteObject(br);
    }
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(240, 245, 255));
    RECT tr = { x + 3, y - 1, x + w, y + h };
    DrawText(hdc, lbl, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}
// === END SECTION 14A ===




// === START SECTION 14B PART 1 ===
static void DrawBtn(HDC hdc, int x, int y, int w, int h, COLORREF col, const wchar_t* txt) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(col);
    FillRect(hdc, &r, br);
    DeleteObject(br);
    HPEN pn = CreatePen(PS_SOLID, 1, RGB(185, 205, 230));
    HPEN op = (HPEN)SelectObject(hdc, pn);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, op);
    DeleteObject(pn);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// === END SECTION 14B ===




// === START SECTION 15A ===
static void DrawFullUI(HDC hdc) {
    RECT top = { 0, 0, WND_W, 24 };
    HBRUSH tb = CreateSolidBrush(RGB(20, 44, 82));
    FillRect(hdc, &top, tb);
    DeleteObject(tb);

    WCHAR hdr[80];
    wsprintf(hdr, L"D%d %02d:%02d $%d %s", g.day, g.hr, g.min, g.cash, JobTitle());
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT hr = { 6, 2, 265, 22 };
    DrawText(hdc, hdr, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawBtn(hdc, 270, 2, 46, 20, RGB(170, 45, 45), L"EXIT");
    RenderScene3D(hdc);
// === END SECTION 15A ===




// === START SECTION 15B ===
    RECT side = { 216, 24, WND_W, 192 };
    HBRUSH sb = CreateSolidBrush(RGB(44, 52, 64));
    FillRect(hdc, &side, sb);
    DeleteObject(sb);

    if (!gTab) {
        DrawMeter(hdc, 221, 30, 94, 18, g.food, L"Hunger");
        DrawMeter(hdc, 221, 52, 94, 18, g.rest, L"Energy");
        DrawMeter(hdc, 221, 74, 94, 18, g.joy, L"Fun");
        DrawMeter(hdc, 221, 96, 94, 18, g.chat, L"Social");
        DrawMeter(hdc, 221, 118, 94, 18, g.clean, L"Hygiene");
        DrawMeter(hdc, 221, 140, 94, 18, g.wc, L"Bladder");
        DrawBtn(hdc, 221, 164, 94, 22, RGB(45, 135, 85), L"SHOP / CAREER");
// === END SECTION 15B ===




// === START SECTION 15C ===
    } else {
        WCHAR b1[28], b2[28], b3[28], jb[32];
        wsprintf(b1, L"Bed Lv%d ($100)", g.bedLv + 1);
        wsprintf(b2, L"TV Lv%d ($100)", g.tvLv + 1);
        wsprintf(b3, L"Fridge Lv%d ($100)", g.boxLv + 1);
        wsprintf(jb, L"Shifts: %d (Mood %d%%)", g.shifts, GetMood());
        DrawBtn(hdc, 221, 30, 94, 24, RGB(70, 105, 155), (g.bedLv < 3) ? b1 : L"Bed MAX");
        DrawBtn(hdc, 221, 58, 94, 24, RGB(70, 105, 155), (g.tvLv < 3) ? b2 : L"TV MAX");
        DrawBtn(hdc, 221, 86, 94, 24, RGB(70, 105, 155), (g.boxLv < 3) ? b3 : L"Fridge MAX");
        SetTextColor(hdc, RGB(210, 225, 245));
        RECT jr = { 221, 118, 315, 154 };
        DrawText(hdc, jb, -1, &jr, DT_CENTER | DT_WORDBREAK);
        DrawBtn(hdc, 221, 164, 94, 22, RGB(150, 95, 45), L"BACK TO NEEDS");
    }
// === END SECTION 15C ===




// === START SECTION 15D ===
    RECT bot = { 0, 192, WND_W, WND_H };
    HBRUSH bb = CreateSolidBrush(RGB(26, 32, 42));
    FillRect(hdc, &bot, bb);
    DeleteObject(bb);

    SetTextColor(hdc, RGB(255, 230, 140));
    RECT mr = { 6, 194, 314, 212 };
    DrawText(hdc, g.note, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawBtn(hdc, 6, 214, 72, 22, RGB(60, 110, 165), L"Chat Phone");
    DrawBtn(hdc, 84, 214, 72, 22, RGB(60, 140, 100), L"Go Work");
    DrawBtn(hdc, 162, 214, 72, 22, RGB(115, 95, 155), L"Save Now");
    DrawBtn(hdc, 240, 214, 74, 22, RGB(130, 75, 75), L"Cancel");
}
// === END SECTION 15D ===




// === START SECTION 16A ===
static void HandleTouch(int x, int y) {
    if (x >= 270 && y <= 24) {
        SaveGame();
        PostQuitMessage(0);
        return;
    }

    if (x >= 216 && y >= 24 && y <= 192) {
        if (y >= 164) { gTab = !gTab; return; }
        if (gTab) {
            if (y >= 30 && y <= 54 && g.bedLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.bedLv++; wcscpy(g.note, L"Upgraded Bed!"); SaveGame();
            } else if (y >= 58 && y <= 82 && g.tvLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.tvLv++; wcscpy(g.note, L"Upgraded TV!"); SaveGame();
            } else if (y >= 86 && y <= 110 && g.boxLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.boxLv++; wcscpy(g.note, L"Upgraded Fridge!"); SaveGame();
            }
            return;
        }
    }
// === END SECTION 16A ===




// === START SECTION 16B PART 1 ===
    if (x >= 72 && x <= 116 && y >= 56 && y <= 98) {
        StartTask(TASK_FOOD, 18, 22, L"Walking to Fridge...");
    } else if (x >= 118 && x <= 162 && y >= 72 && y <= 112) {
        StartTask(TASK_WATCH, 40, 22, L"Watching TV...");
    } else if (x >= 158 && x <= 212 && y >= 94 && y <= 138) {
        StartTask(TASK_NAP, 54, 24, L"Going to Sleep...");
    } else if (x >= 8 && x <= 56 && y >= 102 && y <= 148) {
        StartTask(TASK_WASH, 22, 56, L"Taking a Shower...");
    } else if (x >= 44 && x <= 84 && y >= 132 && y <= 172) {
        StartTask(TASK_WC, 32, 54, L"Using Bathroom...");
    } else if (x >= 96 && x <= 146 && y >= 142 && y <= 184) {
        StartTask(TASK_JOB, 58, 56, L"Heading to Work...");
    }
    if (y >= 214) {
        if (x >= 6 && x <= 78) StartTask(TASK_CALL, 40, 40, L"Calling a friend...");
        else if (x >= 84 && x <= 156) StartTask(TASK_JOB, 58, 56, L"Heading to Work...");
        else if (x >= 162 && x <= 234) { SaveGame(); wcscpy(g.note, L"Game Saved!"); }
        else if (x >= 240 && x <= 314) {
            g.task = TASK_NONE; g.gx = g.px; g.gy = g.py;
            wcscpy(g.note, L"Action cancelled.");
        }
    }
}
// === END SECTION 16B ===




// === START SECTION 17A ===
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        LoadGame();
        SetTimer(hwnd, TIMER_MAIN, TICK_MS, NULL);
        return 0;
    } else if (msg == WM_TIMER) {
        StepSimulation();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    } else if (msg == WM_LBUTTONDOWN) {
        HandleTouch(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
// === END SECTION 17A ===




// === START SECTION 17B PART 1 ===
    } else if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, WND_W, WND_H);
        HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
        DrawFullUI(mem);
        BitBlt(hdc, 0, 0, WND_W, WND_H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    } else if (msg == WM_DESTROY) {
        KillTimer(hwnd, TIMER_MAIN);
        SaveGame();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}
// === END SECTION 17B ===




// === START SECTION 18 PART 1 ===
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710SimsPro3D";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(
        WS_EX_TOPMOST, L"C710SimsPro3D", L"C710 Sims Pro 3D",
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
// === END SECTION 18 ===
