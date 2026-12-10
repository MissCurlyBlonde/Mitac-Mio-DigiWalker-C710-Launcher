#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define TIMER_ID 1

typedef enum {
    ACT_IDLE = 0,
    ACT_EAT,
    ACT_SLEEP,
    ACT_TV,
    ACT_SHOWER,
    ACT_TOILET,
    ACT_PHONE,
    ACT_WORK
} SimAction;

typedef struct {
    int hunger;    // 0..100
    int energy;    // 0..100
    int fun;       // 0..100
    int social;    // 0..100
    int hygiene;   // 0..100
    int bladder;   // 0..100
    int money;
    int day;
    int hour;      // 0..23
    int minute;    // 0..59
    int bedLvl;    // 1..3
    int tvLvl;     // 1..3
    int fridgeLvl; // 1..3
    int simX;
    int simY;
    int targetX;
    int targetY;
    SimAction action;
    int actionTicks;
    WCHAR statusMsg[64];
} GameState;

static GameState g;
static int gShopMode = 0;

static const wchar_t* GetSavePath(void) {
    DWORD attr = GetFileAttributes(L"\\Storage Card");
    if (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return L"\\Storage Card\\c710_sims_save.txt";
    }
    return L"\\c710_sims_save.txt";
}

static int Clamp(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void SaveGame(void) {
    FILE *f = _wfopen(GetSavePath(), L"w");
    if (!f) return;
    fprintf(f, "%d %d %d %d %d %d %d %d %d %d %d %d %d\n",
        g.hunger, g.energy, g.fun, g.social, g.hygiene, g.bladder,
        g.money, g.day, g.hour, g.minute, g.bedLvl, g.tvLvl, g.fridgeLvl);
    fclose(f);
}

static void InitDefaultGame(void) {
    g.hunger = 80;
    g.energy = 85;
    g.fun = 75;
    g.social = 70;
    g.hygiene = 90;
    g.bladder = 85;
    g.money = 150;
    g.day = 1;
    g.hour = 8;
    g.minute = 0;
    g.bedLvl = 1;
    g.tvLvl = 1;
    g.fridgeLvl = 1;
    g.simX = 110;
    g.simY = 120;
    g.targetX = 110;
    g.targetY = 120;
    g.action = ACT_IDLE;
    g.actionTicks = 0;
    wcscpy(g.statusMsg, L"Welcome home! Tap an object.");
}

static void LoadGame(void) {
    InitDefaultGame();
    FILE *f = _wfopen(GetSavePath(), L"r");
    if (!f) return;
    if (fscanf(f, "%d %d %d %d %d %d %d %d %d %d %d %d %d",
        &g.hunger, &g.energy, &g.fun, &g.social, &g.hygiene, &g.bladder,
        &g.money, &g.day, &g.hour, &g.minute, &g.bedLvl, &g.tvLvl, &g.fridgeLvl) == 13) {
        wcscpy(g.statusMsg, L"Save loaded!");
    }
    fclose(f);
}

static int GetOverallMood(void) {
    return (g.hunger + g.energy + g.fun + g.social + g.hygiene + g.bladder) / 6;
}

static void StartAction(SimAction act, int tx, int ty, const wchar_t* msg) {
    g.action = act;
    g.targetX = tx;
    g.targetY = ty;
    g.actionTicks = 0;
    wcsncpy(g.statusMsg, msg, 63);
    g.statusMsg[63] = 0;
}

static void UpdateSimulation(void) {
    // Move Sim smoothly toward target
    int dx = g.targetX - g.simX;
    int dy = g.targetY - g.simY;
    if (abs(dx) > 3) g.simX += (dx > 0) ? 4 : -4;
    else g.simX = g.targetX;
    if (abs(dy) > 3) g.simY += (dy > 0) ? 4 : -4;
    else g.simY = g.targetY;

    // Advance clock (1 tick = 250ms -> 5 game minutes)
    g.minute += 5;
    if (g.minute >= 60) {
        g.minute = 0;
        g.hour++;
        if (g.hour >= 24) {
            g.hour = 0;
            g.day++;
            SaveGame();
        }
        // Hourly passive decay
        g.hunger  = Clamp(g.hunger - 3, 0, 100);
        g.energy  = Clamp(g.energy - 3, 0, 100);
        g.fun     = Clamp(g.fun - 2, 0, 100);
        g.social  = Clamp(g.social - 2, 0, 100);
        g.hygiene = Clamp(g.hygiene - 2, 0, 100);
        g.bladder = Clamp(g.bladder - 4, 0, 100);
    }

    // Perform active task once arrived
    if (g.simX == g.targetX && g.simY == g.targetY && g.action != ACT_IDLE) {
        g.actionTicks++;
        switch (g.action) {
            case ACT_EAT:
                g.hunger = Clamp(g.hunger + 6 + g.fridgeLvl * 2, 0, 100);
                g.bladder = Clamp(g.bladder - 2, 0, 100);
                if (g.hunger >= 98 || g.actionTicks > 10) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Full & happy!");
                }
                break;
            case ACT_SLEEP:
                g.energy = Clamp(g.energy + 5 + g.bedLvl * 2, 0, 100);
                if (g.energy >= 100) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Well rested!");
                }
                break;
            case ACT_TV:
                g.fun = Clamp(g.fun + 5 + g.tvLvl * 2, 0, 100);
                if (g.fun >= 100 || g.actionTicks > 12) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Great show!");
                }
                break;
            case ACT_SHOWER:
                g.hygiene = Clamp(g.hygiene + 12, 0, 100);
                if (g.hygiene >= 100) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Squeaky clean!");
                }
                break;
            case ACT_TOILET:
                g.bladder = Clamp(g.bladder + 18, 0, 100);
                if (g.bladder >= 100) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Relieved!");
                }
                break;
            case ACT_PHONE:
                g.social = Clamp(g.social + 9, 0, 100);
                if (g.social >= 100 || g.actionTicks > 10) {
                    g.action = ACT_IDLE;
                    wcscpy(g.statusMsg, L"Nice chat!");
                }
                break;
            case ACT_WORK:
                g.energy = Clamp(g.energy - 3, 0, 100);
                g.fun = Clamp(g.fun - 3, 0, 100);
                g.hunger = Clamp(g.hunger - 2, 0, 100);
                if (g.actionTicks >= 16) {
                    int pay = 45 + (GetOverallMood() / 4);
                    g.money += pay;
                    g.action = ACT_IDLE;
                    g.simX = 110; g.simY = 120;
                    g.targetX = 110; g.targetY = 120;
                    wsprintf(g.statusMsg, L"Shift done! Earned $%d", pay);
                    SaveGame();
                }
                break;
            default:
                break;
        }
    }
}

static void DrawBar(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* label) {
    RECT bg = { x, y, x + w, y + h };
    HBRUSH dark = CreateSolidBrush(RGB(35, 42, 52));
    FillRect(hdc, &bg, dark);
    DeleteObject(dark);

    COLORREF col = RGB(60, 205, 90);
    if (val < 30) col = RGB(225, 65, 65);
    else if (val < 60) col = RGB(235, 190, 50);

    int fillW = (w - 2) * val / 100;
    if (fillW > 0) {
        RECT fg = { x + 1, y + 1, x + 1 + fillW, y + h - 1 };
        HBRUSH br = CreateSolidBrush(col);
        FillRect(hdc, &fg, br);
        DeleteObject(br);
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(240, 245, 255));
    RECT tr = { x + 3, y - 1, x + w, y + h };
    DrawText(hdc, label, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static POINT IsoToScreen(int wx, int wy, int wz) {
    POINT pt;
    pt.x = 108 + ((wx - wy) * 14) / 10;
    pt.y = 78 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return pt;
}

static COLORREF ShadeColor(COLORREF col, int pct) {
    int r = Clamp((GetRValue(col) * pct) / 100, 0, 255);
    int g = Clamp((GetGValue(col) * pct) / 100, 0, 255);
    int b = Clamp((GetBValue(col) * pct) / 100, 0, 255);
    return RGB(r, g, b);
}

static void DrawIsoQuad(HDC hdc, POINT p0, POINT p1, POINT p2, POINT p3, COLORREF fill, COLORREF edge) {
    POINT pts[4] = { p0, p1, p2, p3 };
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, br);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void DrawIsoBox(HDC hdc, int x, int y, int z, int dx, int dy, int dz, COLORREF baseCol) {
    POINT t0 = IsoToScreen(x, y, z + dz);
    POINT t1 = IsoToScreen(x + dx, y, z + dz);
    POINT t2 = IsoToScreen(x + dx, y + dy, z + dz);
    POINT t3 = IsoToScreen(x, y + dy, z + dz);
    POINT b1 = IsoToScreen(x + dx, y, z);
    POINT b2 = IsoToScreen(x + dx, y + dy, z);
    POINT b3 = IsoToScreen(x, y + dy, z);
    COLORREF edge = ShadeColor(baseCol, 45);
    DrawIsoQuad(hdc, t3, t2, b2, b3, ShadeColor(baseCol, 78), edge); // Front-left face
    DrawIsoQuad(hdc, t2, t1, b1, b2, ShadeColor(baseCol, 62), edge); // Front-right face
    DrawIsoQuad(hdc, t0, t1, t2, t3, ShadeColor(baseCol, 108), edge); // Top lit face
}

static void DrawButton(HDC hdc, int x, int y, int w, int h, COLORREF bgCol, const wchar_t* text) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(bgCol);
    FillRect(hdc, &r, br);
    DeleteObject(br);

    HPEN pen = CreatePen(PS_SOLID, 1, RGB(190, 210, 235));
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void RenderScene(HDC hdc) {
    // Top Status Bar (0..24)
    RECT topBar = { 0, 0, SCREEN_W, 24 };
    HBRUSH topBr = CreateSolidBrush(RGB(22, 48, 88));
    FillRect(hdc, &topBar, topBr);
    DeleteObject(topBr);

    WCHAR header[80];
    wsprintf(header, L"Day %d  %02d:%02d   $%d   Mood:%d%%",
        g.day, g.hour, g.minute, g.money, GetOverallMood());
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT hdrRect = { 6, 2, 265, 22 };
    DrawText(hdc, header, -1, &hdrRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Exit button top-right
    DrawButton(hdc, 270, 2, 46, 20, RGB(170, 45, 45), L"EXIT");

    // Main Room Area (Left: 0..215, Y: 24..192)
    RECT room = { 0, 24, 216, 192 };
    HBRUSH floorBr = CreateSolidBrush(RGB(198, 172, 134));
    FillRect(hdc, &room, floorBr);
    DeleteObject(floorBr);

    // Back wall
    RECT wall = { 0, 24, 216, 62 };
    HBRUSH wallBr = CreateSolidBrush(RGB(130, 158, 184));
    FillRect(hdc, &wall, wallBr);
    DeleteObject(wallBr);

    // Interactive Furniture Objects in Room
    DrawButton(hdc, 10, 42, 44, 34, RGB(215, 225, 235), L"Fridge");
    DrawButton(hdc, 156, 42, 50, 42, RGB(75, 115, 175), L"Bed");
    DrawButton(hdc, 85, 38, 44, 26, RGB(45, 50, 60), L"TV");
    DrawButton(hdc, 10, 138, 42, 42, RGB(115, 195, 220), L"Shower");
    DrawButton(hdc, 62, 146, 36, 34, RGB(235, 235, 240), L"WC");
    DrawButton(hdc, 162, 146, 44, 34, RGB(180, 125, 65), L"Work");

    // Draw Sim Character (unless at Work)
    if (g.action != ACT_WORK) {
        // Body
        RECT body = { g.simX - 7, g.simY - 12, g.simX + 7, g.simY + 8 };
        HBRUSH shirt = CreateSolidBrush(RGB(45, 130, 220));
        FillRect(hdc, &body, shirt);
        DeleteObject(shirt);

        // Head
        HBRUSH skin = CreateSolidBrush(RGB(245, 205, 170));
        HBRUSH oldBr = (HBRUSH)SelectObject(hdc, skin);
        Ellipse(hdc, g.simX - 6, g.simY - 23, g.simX + 6, g.simY - 11);
        SelectObject(hdc, oldBr);
        DeleteObject(skin);

        // Sims Plumbob Diamond above head
        int mood = GetOverallMood();
        COLORREF pCol = (mood >= 60) ? RGB(50, 230, 70) : ((mood >= 30) ? RGB(240, 210, 40) : RGB(235, 50, 50));
        POINT pts[4] = {
            { g.simX, g.simY - 37 },
            { g.simX + 5, g.simY - 31 },
            { g.simX, g.simY - 25 },
            { g.simX - 5, g.simY - 31 }
};
        HBRUSH pBr = CreateSolidBrush(pCol);
        oldBr = (HBRUSH)SelectObject(hdc, pBr);
        Polygon(hdc, pts, 4);
        SelectObject(hdc, oldBr);
        DeleteObject(pBr);
}
// Right Panel: Needs Bars OR Shop Menu (X: 216..320, Y: 24..192)
RECT side = { 216, 24, SCREEN_W, 192 };
HBRUSH sideBr = CreateSolidBrush(RGB(48, 56, 68));
FillRect(hdc, &side, sideBr);
DeleteObject(sideBr);
if (!gShopMode) {
DrawBar(hdc, 221, 30, 94, 18, g.hunger,  L"Hunger");
DrawBar(hdc, 221, 52, 94, 18, g.energy,  L"Energy");
DrawBar(hdc, 221, 74, 94, 18, g.fun,     L"Fun");
DrawBar(hdc, 221, 96, 94, 18, g.social,  L"Social");
DrawBar(hdc, 221, 118, 94, 18, g.hygiene, L"Hygiene");
DrawBar(hdc, 221, 140, 94, 18, g.bladder, L"Bladder");
DrawButton(hdc, 221, 164, 94, 22, RGB(45, 135, 85), L"BUY UPGRADES");
} else {
WCHAR b1[32], b2[32], b3[32];
wsprintf(b1, L"Bed L%d ($100)", g.bedLvl + 1);
wsprintf(b2, L"TV L%d ($100)", g.tvLvl + 1);
wsprintf(b3, L"Fridge L%d ($100)", g.fridgeLvl + 1);
DrawButton(hdc, 221, 34, 94, 28, RGB(70, 105, 155), (g.bedLvl < 3) ? b1 : L"Bed MAX");
DrawButton(hdc, 221, 68, 94, 28, RGB(70, 105, 155), (g.tvLvl < 3) ? b2 : L"TV MAX");
DrawButton(hdc, 221, 102, 94, 28, RGB(70, 105, 155), (g.fridgeLvl < 3) ? b3 : L"Fridge MAX");
DrawButton(hdc, 221, 164, 94, 22, RGB(150, 95, 45), L"BACK TO NEEDS");
}
// Bottom Action Bar (Y: 192..240)
RECT bot = { 0, 192, SCREEN_W, SCREEN_H };
HBRUSH botBr = CreateSolidBrush(RGB(28, 34, 44));
FillRect(hdc, &bot, botBr);
DeleteObject(botBr);
// Status message line
SetTextColor(hdc, RGB(255, 230, 140));
RECT msgR = { 6, 194, 314, 212 };
DrawText(hdc, g.statusMsg, -1, &msgR, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
// Quick touch action buttons
DrawButton(hdc, 6,   214, 72, 22, RGB(60, 110, 165), L"Chat Phone");
DrawButton(hdc, 84,  214, 72, 22, RGB(60, 140, 100), L"Go Work");
DrawButton(hdc, 162, 214, 72, 22, RGB(115, 95, 155), L"Save Now");
DrawButton(hdc, 240, 214, 74, 22, RGB(130, 75, 75),  L"Cancel");
}
static void HandleTap(int x, int y) {
// Top-right Exit
if (x >= 270 && y <= 24) {
SaveGame();
PostQuitMessage(0);
return;
}
// Side panel toggle & upgrades
if (x >= 216 && y >= 24 && y <= 192) {
if (y >= 164) {
gShopMode = !gShopMode;
return;
}
if (gShopMode) {
if (y >= 34 && y <= 62 && g.bedLvl < 3 && g.money >= 100) {
g.money -= 100; g.bedLvl++;
wcscpy(g.statusMsg, L"Upgraded Bed!");
SaveGame();
} else if (y >= 68 && y <= 96 && g.tvLvl < 3 && g.money >= 100) {
g.money -= 100; g.tvLvl++;
wcscpy(g.statusMsg, L"Upgraded TV!");
SaveGame();
} else if (y >= 102 && y <= 130 && g.fridgeLvl < 3 && g.money >= 100) {
g.money -= 100; g.fridgeLvl++;
wcscpy(g.statusMsg, L"Upgraded Fridge!");
SaveGame();
}
return;
}
}
// Room Object Taps
if (x >= 10 && x <= 54 && y >= 42 && y <= 76) {
StartAction(ACT_EAT, 34, 86, L"Walking to Fridge...");
} else if (x >= 156 && x <= 206 && y >= 42 && y <= 84) {
StartAction(ACT_SLEEP, 175, 94, L"Going to Sleep...");
} else if (x >= 85 && x <= 129 && y >= 38 && y <= 64) {
StartAction(ACT_TV, 107, 82, L"Watching TV...");
} else if (x >= 10 && x <= 52 && y >= 138 && y <= 180) {
StartAction(ACT_SHOWER, 36, 130, L"Taking a Shower...");
} else if (x >= 62 && x <= 98 && y >= 146 && y <= 180) {
StartAction(ACT_TOILET, 80, 136, L"Using Bathroom...");
} else if (x >= 162 && x <= 206 && y >= 146 && y <= 180) {
StartAction(ACT_WORK, 180, 140, L"Heading to Work...");
}
// Bottom Quick Bar Taps
if (y >= 214) {
if (x >= 6 && x <= 78) {
StartAction(ACT_PHONE, 110, 115, L"Calling a friend...");
} else if (x >= 84 && x <= 156) {
StartAction(ACT_WORK, 180, 140, L"Heading to Work...");
} else if (x >= 162 && x <= 234) {
SaveGame();
wcscpy(g.statusMsg, L"Game Saved!");
} else if (x >= 240 && x <= 314) {
g.action = ACT_IDLE;
g.targetX = g.simX;
g.targetY = g.simY;
wcscpy(g.statusMsg, L"Action cancelled.");
}
}
}
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
switch (msg) {
case WM_CREATE:
LoadGame();
SetTimer(hwnd, TIMER_ID, 250, NULL);
return 0;
case WM_TIMER:
UpdateSimulation();
InvalidateRect(hwnd, NULL, FALSE);
return 0;
case WM_LBUTTONDOWN:
HandleTap(LOWORD(lp), HIWORD(lp));
InvalidateRect(hwnd, NULL, FALSE);
return 0;
case WM_PAINT: {
PAINTSTRUCT ps;
HDC hdc = BeginPaint(hwnd, &ps);
HDC memDC = CreateCompatibleDC(hdc);
HBITMAP bmp = CreateCompatibleBitmap(hdc, SCREEN_W, SCREEN_H);
HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
RenderScene(memDC);
BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, memDC, 0, 0, SRCCOPY);
SelectObject(memDC, oldBmp);
DeleteObject(bmp);
DeleteDC(memDC);
EndPaint(hwnd, &ps);
return 0;
}
case WM_DESTROY:
KillTimer(hwnd, TIMER_ID);
SaveGame();
PostQuitMessage(0);
return 0;
}
return DefWindowProc(hwnd, msg, wp, lp);
}
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
WNDCLASS wc = { 0 };
wc.lpfnWndProc = WndProc;
wc.hInstance = hInst;
wc.lpszClassName = L"C710SimsClass";
wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
RegisterClass(&wc);
HWND hwnd = CreateWindowEx(
WS_EX_TOPMOST,
L"C710SimsClass",
L"C710 Sims",
WS_POPUP | WS_VISIBLE,
0, 0, SCREEN_W, SCREEN_H,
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
