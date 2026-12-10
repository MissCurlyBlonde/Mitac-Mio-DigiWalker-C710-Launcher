// === START SECTION 1 OF 11 ===
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WND_W 320
#define WND_H 240
#define TICK_TIMER 1

enum TaskId { TASK_NONE = 0, TASK_FOOD, TASK_NAP, TASK_WATCH, TASK_WASH, TASK_WC, TASK_CALL, TASK_JOB };

struct SimData {
    int food, rest, joy, chat, clean, wc;
    int cash, day, hr, min;
    int bedLv, tvLv, boxLv;
    int px, py, gx, gy;
    int task, ticks;
    WCHAR note[64];
};

static struct SimData s;
static int inShop = 0;

static const wchar_t* SaveFile(void) {
    DWORD a = GetFileAttributes(L"\\Storage Card");
    if (a != 0xFFFFFFFF && (a & FILE_ATTRIBUTE_DIRECTORY)) return L"\\Storage Card\\sims_c710.sav";
    return L"\\sims_c710.sav";
}
// === END SECTION 1 OF 11 ===




// === START SECTION 2 OF 11 ===
static int Bound(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void WriteSave(void) {
    FILE *fp = _wfopen(SaveFile(), L"w");
    if (!fp) return;
    fprintf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d\n",
        s.food, s.rest, s.joy, s.chat, s.clean, s.wc,
        s.cash, s.day, s.hr, s.min, s.bedLv, s.tvLv, s.boxLv);
    fclose(fp);
}

static void ResetSim(void) {
    s.food = 80; s.rest = 85; s.joy = 75;
    s.chat = 70; s.clean = 90; s.wc = 85;
    s.cash = 150; s.day = 1; s.hr = 8; s.min = 0;
    s.bedLv = 1; s.tvLv = 1; s.boxLv = 1;
    s.px = 40; s.py = 40; s.gx = 40; s.gy = 40;
    s.task = TASK_NONE; s.ticks = 0;
    wcscpy(s.note, L"Welcome home! Tap an object.");
}

static void ReadSave(void) {
    ResetSim();
    FILE *fp = _wfopen(SaveFile(), L"r");
    if (!fp) return;
    if (fscanf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d",
        &s.food, &s.rest, &s.joy, &s.chat, &s.clean, &s.wc,
        &s.cash, &s.day, &s.hr, &s.min, &s.bedLv, &s.tvLv, &s.boxLv) == 13) {
        wcscpy(s.note, L"Save loaded!");
    }
    fclose(fp);
}
// === END SECTION 2 OF 11 ===




// === START SECTION 3 OF 11 ===
static int MoodAvg(void) {
    return (s.food + s.rest + s.joy + s.chat + s.clean + s.wc) / 6;
}

static void BeginTask(int t, int tx, int ty, const wchar_t* text) {
    s.task = t;
    s.gx = tx;
    s.gy = ty;
    s.ticks = 0;
    wcsncpy(s.note, text, 63);
    s.note[63] = 0;
}
// === END SECTION 3 OF 11 ===





// === START SECTION 4 OF 11 ===
static void StepGame(void) {
    int dx = s.gx - s.px;
    int dy = s.gy - s.py;
    if (abs(dx) > 2) s.px += (dx > 0) ? 2 : -2;
    else s.px = s.gx;
    if (abs(dy) > 2) s.py += (dy > 0) ? 2 : -2;
    else s.py = s.gy;

    s.min += 5;
    if (s.min >= 60) {
        s.min = 0;
        s.hr++;
        if (s.hr >= 24) { s.hr = 0; s.day++; WriteSave(); }
        s.food = Bound(s.food - 3, 0, 100);
        s.rest = Bound(s.rest - 3, 0, 100);
        s.joy = Bound(s.joy - 2, 0, 100);
        s.chat = Bound(s.chat - 2, 0, 100);
        s.clean = Bound(s.clean - 2, 0, 100);
        s.wc = Bound(s.wc - 4, 0, 100);
    }




// === START SECTION 5 OF 11 ===
    if (s.px == s.gx && s.py == s.gy && s.task != TASK_NONE) {
        s.ticks++;
        if (s.task == TASK_FOOD) {
            s.food = Bound(s.food + 6 + s.boxLv * 2, 0, 100);
            s.wc = Bound(s.wc - 2, 0, 100);
            if (s.food >= 98 || s.ticks > 10) { s.task = TASK_NONE; wcscpy(s.note, L"Full & happy!"); }
        } else if (s.task == TASK_NAP) {
            s.rest = Bound(s.rest + 5 + s.bedLv * 2, 0, 100);
            if (s.rest >= 100) { s.task = TASK_NONE; wcscpy(s.note, L"Well rested!"); }
        } else if (s.task == TASK_WATCH) {
            s.joy = Bound(s.joy + 5 + s.tvLv * 2, 0, 100);
            if (s.joy >= 100 || s.ticks > 12) { s.task = TASK_NONE; wcscpy(s.note, L"Great show!"); }
        } else if (s.task == TASK_WASH) {
            s.clean = Bound(s.clean + 12, 0, 100);
            if (s.clean >= 100) { s.task = TASK_NONE; wcscpy(s.note, L"Squeaky clean!"); }
        } else if (s.task == TASK_WC) {
            s.wc = Bound(s.wc + 18, 0, 100);
            if (s.wc >= 100) { s.task = TASK_NONE; wcscpy(s.note, L"Relieved!"); }
        } else if (s.task == TASK_CALL) {
            s.chat = Bound(s.chat + 9, 0, 100);
            if (s.chat >= 100 || s.ticks > 10) { s.task = TASK_NONE; wcscpy(s.note, L"Nice chat!"); }
        } else if (s.task == TASK_JOB) {
            s.rest = Bound(s.rest - 3, 0, 100);
            s.joy = Bound(s.joy - 3, 0, 100);
            s.food = Bound(s.food - 2, 0, 100);
            if (s.ticks >= 16) {
                int pay = 45 + (MoodAvg() / 4);
                s.cash += pay;
                s.task = TASK_NONE;
                s.px = 40; s.py = 40; s.gx = 40; s.gy = 40;
                wsprintf(s.note, L"Shift done! Earned $%d", pay);
                WriteSave();
            }
        }
    }
}
// === END SECTION 5 OF 11 ===




// === START SECTION 6 OF 11 ===
static POINT ToIso(int wx, int wy, int wz) {
    POINT p;
    p.x = 108 + ((wx - wy) * 14) / 10;
    p.y = 78 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return p;
}

static COLORREF Tint(COLORREF c, int pct) {
    int r = Bound((GetRValue(c) * pct) / 100, 0, 255);
    int g = Bound((GetGValue(c) * pct) / 100, 0, 255);
    int b = Bound((GetBValue(c) * pct) / 100, 0, 255);
    return RGB(r, g, b);
}

static void IsoQuad(HDC hdc, POINT p0, POINT p1, POINT p2, POINT p3, COLORREF fill, COLORREF edge) {
    POINT pts[4] = { p0, p1, p2, p3 };
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    HPEN op = (HPEN)SelectObject(hdc, pen);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void IsoBox(HDC hdc, int x, int y, int z, int dx, int dy, int dz, COLORREF col) {
    POINT t0 = ToIso(x, y, z + dz), t1 = ToIso(x + dx, y, z + dz);
    POINT t2 = ToIso(x + dx, y + dy, z + dz), t3 = ToIso(x, y + dy, z + dz);
    POINT b1 = ToIso(x + dx, y, z), b2 = ToIso(x + dx, y + dy, z), b3 = ToIso(x, y + dy, z);
    COLORREF edge = Tint(col, 45);
    IsoQuad(hdc, t3, t2, b2, b3, Tint(col, 78), edge);
    IsoQuad(hdc, t2, t1, b1, b2, Tint(col, 62), edge);
    IsoQuad(hdc, t0, t1, t2, t3, Tint(col, 108), edge);
}
// === END SECTION 6 OF 11 ===




// === START SECTION 7 OF 11 ===
static void PaintRoom3D(HDC hdc) {
    RECT bg = { 0, 24, 216, 192 };
    HBRUSH bgBr = CreateSolidBrush(RGB(34, 42, 54));
    FillRect(hdc, &bg, bgBr);
    DeleteObject(bgBr);

    IsoBox(hdc, -3, 0, 0, 3, 80, 34, RGB(155, 178, 204));
    IsoBox(hdc, -3, -3, 0, 83, 3, 34, RGB(138, 162, 190));

    for (int gx = 0; gx < 8; gx++) {
        for (int gy = 0; gy < 8; gy++) {
            int x = gx * 10, y = gy * 10;
            COLORREF tile = ((gx + gy) & 1) ? RGB(196, 168, 128) : RGB(214, 188, 148);
            IsoQuad(hdc, ToIso(x, y, 0), ToIso(x + 10, y, 0),
                ToIso(x + 10, y + 10, 0), ToIso(x, y + 10, 0), tile, RGB(165, 138, 102));
        }
    }

    IsoBox(hdc, 4, 6, 0, 14, 14, 28, RGB(215, 225, 235));
    IsoBox(hdc, 32, 4, 0, 18, 10, 10, RGB(120, 85, 55));
    IsoBox(hdc, 34, 6, 10, 14, 4, 12, RGB(45, 55, 70));
    IsoBox(hdc, 56, 4, 0, 20, 26, 9, RGB(75, 115, 175));
    IsoBox(hdc, 58, 5, 9, 16, 7, 3, RGB(240, 242, 248));
    IsoBox(hdc, 4, 56, 0, 16, 16, 26, RGB(115, 195, 220));
    IsoBox(hdc, 28, 62, 0, 10, 12, 11, RGB(238, 240, 245));
    IsoBox(hdc, 62, 60, 0, 14, 16, 3, RGB(180, 125, 65));

    if (s.task != TASK_JOB) {
        IsoBox(hdc, s.px - 2, s.py - 2, 0, 5, 5, 9, RGB(45, 65, 110));
        IsoBox(hdc, s.px - 3, s.py - 3, 9, 7, 7, 10, RGB(45, 130, 220));
        IsoBox(hdc, s.px - 2, s.py - 2, 19, 5, 5, 6, RGB(245, 205, 170));
        POINT p = ToIso(s.px, s.py, 32);
        int m = MoodAvg();
        COLORREF pc = (m >= 60) ? RGB(50, 230, 70) : ((m >= 30) ? RGB(240, 210, 40) : RGB(235, 50, 50));
        POINT pts[4] = { { p.x, p.y - 6 }, { p.x + 4, p.y }, { p.x, p.y + 6 }, { p.x - 4, p.y } };
        HBRUSH br = CreateSolidBrush(pc);
        HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
        Polygon(hdc, pts, 4);
        SelectObject(hdc, ob);
        DeleteObject(br);
    }
}
// === END SECTION 7 OF 11 ===




// === START SECTION 8A ===
static void MeterBar(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* lbl) {
    RECT bg = { x, y, x + w, y + h };
    HBRUSH dk = CreateSolidBrush(RGB(35, 42, 52));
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
// === END SECTION 8A ===




// === START SECTION 8B ===
static void BtnBox(HDC hdc, int x, int y, int w, int h, COLORREF col, const wchar_t* txt) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(col);
    FillRect(hdc, &r, br);
    DeleteObject(br);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(190, 210, 235));
    HPEN op = (HPEN)SelectObject(hdc, pen);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, op);
    DeleteObject(pen);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// === END SECTION 8B ===




// === START SECTION 9A ===
static void DrawScreen(HDC hdc) {
    RECT top = { 0, 0, WND_W, 24 };
    HBRUSH tb = CreateSolidBrush(RGB(22, 48, 88));
    FillRect(hdc, &top, tb);
    DeleteObject(tb);

    WCHAR hdr[80];
    wsprintf(hdr, L"Day %d %02d:%02d $%d Mood:%d%%", s.day, s.hr, s.min, s.cash, MoodAvg());
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT hr = { 6, 2, 265, 22 };
    DrawText(hdc, hdr, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    BtnBox(hdc, 270, 2, 46, 20, RGB(170, 45, 45), L"EXIT");
    PaintRoom3D(hdc);
// === END SECTION 9A ===




// === START SECTION 9B ===
    RECT side = { 216, 24, WND_W, 192 };
    HBRUSH sb = CreateSolidBrush(RGB(48, 56, 68));
    FillRect(hdc, &side, sb);
    DeleteObject(sb);

    if (!inShop) {
        MeterBar(hdc, 221, 30, 94, 18, s.food, L"Hunger");
        MeterBar(hdc, 221, 52, 94, 18, s.rest, L"Energy");
        MeterBar(hdc, 221, 74, 94, 18, s.joy, L"Fun");
        MeterBar(hdc, 221, 96, 94, 18, s.chat, L"Social");
        MeterBar(hdc, 221, 118, 94, 18, s.clean, L"Hygiene");
        MeterBar(hdc, 221, 140, 94, 18, s.wc, L"Bladder");
        BtnBox(hdc, 221, 164, 94, 22, RGB(45, 135, 85), L"BUY UPGRADES");
    } else {
        WCHAR b1[32], b2[32], b3[32];
        wsprintf(b1, L"Bed Lv%d ($100)", s.bedLv + 1);
        wsprintf(b2, L"TV Lv%d ($100)", s.tvLv + 1);
        wsprintf(b3, L"Fridge Lv%d ($100)", s.boxLv + 1);
        BtnBox(hdc, 221, 34, 94, 28, RGB(70, 105, 155), (s.bedLv < 3) ? b1 : L"Bed MAX");
        BtnBox(hdc, 221, 68, 94, 28, RGB(70, 105, 155), (s.tvLv < 3) ? b2 : L"TV MAX");
        BtnBox(hdc, 221, 102, 94, 28, RGB(70, 105, 155), (s.boxLv < 3) ? b3 : L"Fridge MAX");
        BtnBox(hdc, 221, 164, 94, 22, RGB(150, 95, 45), L"BACK TO NEEDS");
    }
// === END SECTION 9B ===




// === START SECTION 9C ===
    RECT bot = { 0, 192, WND_W, WND_H };
    HBRUSH bb = CreateSolidBrush(RGB(28, 34, 44));
    FillRect(hdc, &bot, bb);
    DeleteObject(bb);

    SetTextColor(hdc, RGB(255, 230, 140));
    RECT mr = { 6, 194, 314, 212 };
    DrawText(hdc, s.note, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    BtnBox(hdc, 6, 214, 72, 22, RGB(60, 110, 165), L"Chat Phone");
    BtnBox(hdc, 84, 214, 72, 22, RGB(60, 140, 100), L"Go Work");
    BtnBox(hdc, 162, 214, 72, 22, RGB(115, 95, 155), L"Save Now");
    BtnBox(hdc, 240, 214, 74, 22, RGB(130, 75, 75), L"Cancel");
}
// === END SECTION 9C ===




// === START SECTION 10A ===
static void OnTouch(int x, int y) {
    if (x >= 270 && y <= 24) {
        WriteSave();
        PostQuitMessage(0);
        return;
    }

    if (x >= 216 && y >= 24 && y <= 192) {
        if (y >= 164) { inShop = !inShop; return; }
        if (inShop) {
            if (y >= 34 && y <= 62 && s.bedLv < 3 && s.cash >= 100) {
                s.cash -= 100; s.bedLv++; wcscpy(s.note, L"Upgraded Bed!"); WriteSave();
            } else if (y >= 68 && y <= 96 && s.tvLv < 3 && s.cash >= 100) {
                s.cash -= 100; s.tvLv++; wcscpy(s.note, L"Upgraded TV!"); WriteSave();
            } else if (y >= 102 && y <= 130 && s.boxLv < 3 && s.cash >= 100) {
                s.cash -= 100; s.boxLv++; wcscpy(s.note, L"Upgraded Fridge!"); WriteSave();
            }
            return;
        }
    }
// === END SECTION 10A ===




// === START SECTION 10B ===
    if (x >= 72 && x <= 116 && y >= 56 && y <= 98) {
        BeginTask(TASK_FOOD, 18, 22, L"Walking to Fridge...");
    } else if (x >= 118 && x <= 162 && y >= 72 && y <= 112) {
        BeginTask(TASK_WATCH, 40, 22, L"Watching TV...");
    } else if (x >= 158 && x <= 212 && y >= 94 && y <= 138) {
        BeginTask(TASK_NAP, 54, 24, L"Going to Sleep...");
    } else if (x >= 8 && x <= 56 && y >= 102 && y <= 148) {
        BeginTask(TASK_WASH, 22, 56, L"Taking a Shower...");
    } else if (x >= 44 && x <= 84 && y >= 132 && y <= 172) {
        BeginTask(TASK_WC, 32, 54, L"Using Bathroom...");
    } else if (x >= 96 && x <= 146 && y >= 142 && y <= 184) {
        BeginTask(TASK_JOB, 58, 56, L"Heading to Work...");
    }

    if (y >= 214) {
        if (x >= 6 && x <= 78) BeginTask(TASK_CALL, 40, 40, L"Calling a friend...");
        else if (x >= 84 && x <= 156) BeginTask(TASK_JOB, 58, 56, L"Heading to Work...");
        else if (x >= 162 && x <= 234) { WriteSave(); wcscpy(s.note, L"Game Saved!"); }
        else if (x >= 240 && x <= 314) {
            s.task = TASK_NONE; s.gx = s.px; s.gy = s.py;
            wcscpy(s.note, L"Action cancelled.");
        }
    }
}
// === END SECTION 10B ===




// === START SECTION 11A ===
static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        ReadSave();
        SetTimer(hwnd, TICK_TIMER, 250, NULL);
        return 0;
    } else if (msg == WM_TIMER) {
        StepGame();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    } else if (msg == WM_LBUTTONDOWN) {
        OnTouch(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    } else if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, WND_W, WND_H);
        HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
        DrawScreen(mem);
        BitBlt(hdc, 0, 0, WND_W, WND_H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    } else if (msg == WM_DESTROY) {
        KillTimer(hwnd, TICK_TIMER);
        WriteSave();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}
// === END SECTION 11A ===




// === START SECTION 11B ===
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710Sims3D";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(
        WS_EX_TOPMOST, L"C710Sims3D", L"C710 Sims 3D",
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
// === END SECTION 11B ===
