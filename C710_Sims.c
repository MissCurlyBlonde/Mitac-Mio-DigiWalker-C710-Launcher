// === START BLOCK 1 OF 34 ===
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "winmm.lib")

#define WND_W 320
#define WND_H 240
#define VIEW_W 216
#define VIEW_H 192
#define TICK_MS 55
#define TIMER_MAIN 1

enum TaskId {
    TASK_NONE = 0, TASK_COOK, TASK_NAP, TASK_GAME, TASK_WASH,
    TASK_WC, TASK_TALK, TASK_TRAIN, TASK_CLEAN, TASK_SHOP, TASK_JOB
};

enum OutfitId {
    FIT_DAY = 0, FIT_SLEEP, FIT_WORK, FIT_APRON, FIT_COZY
};
// === END BLOCK 1 OF 34 ===






// === START BLOCK 2 OF 34 ===
struct Person {
    int px, py, gx, gy, walkPhase;
    int task, ticks, fit;
    int hairCol, skinCol, buildLv, dayCol, undCol, workCol, shoeCol;
};

struct WorldState {
    int food, rest, joy, chat, clean, wc, fridgeStock;
    int cash, day, hr, min;
    int bedLv, tvLv, boxLv, jobLv, shifts, bedMessy, dishesDirty, tubDirty;
    int animTick, popX, popY, popTimer, soundOn;
    COLORREF popCol;
    WCHAR popText[28];
    WCHAR note[64];
    struct Person sim[2]; // 0 = Player, 1 = Model/Athlete Roommate
};

static struct WorldState g;
static int gScreenMode = 0; // 0 = Play, 1 = Shop/Career, 2 = Full CAS Studio
static int gCasWho = 0;     // 0 = You, 1 = Roommate
static DWORD *gPix = NULL;
// === END BLOCK 2 OF 34 ===




// === START BLOCK 3 OF 34 ===
static BYTE gSndBuf[3600];
static WAVEHDR gSndHdr;
static HWAVEOUT gWaveOut = NULL;

static void PlayTone(int f1, int f2, int ms) {
    if (!g.soundOn) return;
    int len = (8000 * ms) / 1000;
    if (len > 3500) len = 3500;
    for (int i = 0; i < len; i++) {
        int freq = (i < len / 2) ? f1 : f2;
        int period = 8000 / (freq > 40 ? freq : 220);
        int env = (i < 120) ? i : ((len - i < 200) ? (len - i) : 120);
        int wave = (((i / (period > 1 ? period : 2)) & 1) ? 1 : -1) * (env / 3);
        gSndBuf[i] = (BYTE)(128 + wave);
    }
    if (!gWaveOut) {
        WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 1, 8000, 8000, 1, 8, 0 };
        waveOutOpen(&gWaveOut, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL);
    }
    if (gWaveOut) {
        waveOutReset(gWaveOut);
        memset(&gSndHdr, 0, sizeof(gSndHdr));
        gSndHdr.lpData = (LPSTR)gSndBuf; gSndHdr.dwBufferLength = len;
        waveOutPrepareHeader(gWaveOut, &gSndHdr, sizeof(gSndHdr));
        waveOutWrite(gWaveOut, &gSndHdr, sizeof(gSndHdr));
    }
}
// === END BLOCK 3 OF 34 ===




// === START BLOCK 4 OF 34 ===
static void SpeakSimlish(int who) {
    int base = (who == 0) ? 240 : 185;
    int r1 = base + ((g.animTick * 37) % 130);
    int r2 = base + ((g.animTick * 73) % 160);
    PlayTone(r1, r2, 190);
}

static const wchar_t* GetSaveFile(void) {
    DWORD a = GetFileAttributes(L"\\Storage Card");
    if (a != 0xFFFFFFFF && (a & FILE_ATTRIBUTE_DIRECTORY)) return L"\\Storage Card\\c710_sims4_lux.sav";
    return L"\\c710_sims4_lux.sav";
}

static int Bound(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static void FloatMsg(int wx, int wy, int wz, COLORREF col, const wchar_t* txt) {
    g.popX = 108 + ((wx - wy) * 14) / 10;
    g.popY = 54 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    g.popCol = col; g.popTimer = 18;
    wcsncpy(g.popText, txt, 27); g.popText[27] = 0;
}
// === END BLOCK 4 OF 34 ===





// === START BLOCK 5 OF 34 ===
static void SaveWorld(void) {
    FILE *fp = _wfopen(GetSaveFile(), L"w");
    if (!fp) return;
    fprintf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
        g.food, g.rest, g.joy, g.chat, g.clean, g.wc, g.fridgeStock,
        g.cash, g.day, g.hr, g.min, g.bedLv, g.tvLv, g.boxLv, g.jobLv, g.shifts, g.soundOn);
    for (int i = 0; i < 2; i++) {
        fprintf(fp, "%d %d %d %d %d %d %d\n",
            g.sim[i].hairCol, g.sim[i].skinCol, g.sim[i].buildLv,
            g.sim[i].dayCol, g.sim[i].undCol, g.sim[i].workCol, g.sim[i].shoeCol);
    }
    fclose(fp);
}
// === END BLOCK 5 OF 34 ===




// === START BLOCK 6 OF 34 ===
static void InitWorld(void) {
    memset(&g, 0, sizeof(g));
    g.food = 85; g.rest = 90; g.joy = 80; g.chat = 80; g.clean = 90; g.wc = 90; g.fridgeStock = 100;
    g.cash = 200; g.day = 1; g.hr = 9; g.bedLv = 1; g.tvLv = 1; g.boxLv = 1; g.jobLv = 1; g.soundOn = 1;
    // Sim 0: You (Athletic)
    g.sim[0].px = 34; g.sim[0].py = 40; g.sim[0].gx = 34; g.sim[0].gy = 40;
    g.sim[0].hairCol = 1; g.sim[0].skinCol = 0; g.sim[0].buildLv = 1;
    g.sim[0].dayCol = 0; g.sim[0].undCol = 0; g.sim[0].workCol = 0; g.sim[0].shoeCol = 0;
    // Sim 1: Handsome Model / Pro Athlete AI Roommate (Peak Physique)
    g.sim[1].px = 48; g.sim[1].py = 42; g.sim[1].gx = 48; g.sim[1].gy = 42;
    g.sim[1].hairCol = 2; g.sim[1].skinCol = 1; g.sim[1].buildLv = 2;
    g.sim[1].dayCol = 1; g.sim[1].undCol = 1; g.sim[1].workCol = 1; g.sim[1].shoeCol = 1;
    wcscpy(g.note, L"Welcome! You & Leo (Model Roommate) are home.");
}

static void LoadWorld(void) {
    InitWorld();
    FILE *fp = _wfopen(GetSaveFile(), L"r");
    if (!fp) return;
    if (fscanf(fp, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
        &g.food, &g.rest, &g.joy, &g.chat, &g.clean, &g.wc, &g.fridgeStock,
        &g.cash, &g.day, &g.hr, &g.min, &g.bedLv, &g.tvLv, &g.boxLv, &g.jobLv, &g.shifts, &g.soundOn) == 17) {
        for (int i = 0; i < 2; i++) {
            fscanf(fp, "%d %d %d %d %d %d %d", &g.sim[i].hairCol, &g.sim[i].skinCol, &g.sim[i].buildLv,
                &g.sim[i].dayCol, &g.sim[i].undCol, &g.sim[i].workCol, &g.sim[i].shoeCol);
        }
        wcscpy(g.note, L"Penthouse save restored!");
    }
    fclose(fp);
}
// === END BLOCK 6 OF 34 ===




// === START BLOCK 7 OF 34 ===
static int MoodScore(void) {
    return (g.food + g.rest + g.joy + g.chat + g.clean + g.wc) / 6;
}

static const wchar_t* CareerTitle(void) {
    if (g.jobLv == 1) return L"Intern";
    if (g.jobLv == 2) return L"Stylist";
    if (g.jobLv == 3) return L"Director";
    return L"CEO";
}

static void UpdateContextOutfit(int who) {
    struct Person *p = &g.sim[who];
    if (p->task == TASK_NAP) p->fit = FIT_SLEEP;
    else if (p->task == TASK_JOB || p->task == TASK_TRAIN) p->fit = FIT_WORK;
    else if (p->task == TASK_COOK) p->fit = FIT_APRON;
    else if (p->task == TASK_GAME || (p->px >= 24 && p->px <= 56 && p->py >= 24 && p->py <= 56 && p->task == TASK_NONE)) p->fit = FIT_COZY;
    else p->fit = FIT_DAY;
}
// === END BLOCK 7 OF 34 ===




// === START BLOCK 8 OF 34 ===
static void SetSimTask(int who, int task, int tx, int ty, const wchar_t* msg) {
    struct Person *p = &g.sim[who];
    p->task = task;
    p->gx = tx;
    p->gy = ty;
    p->ticks = 0;
    UpdateContextOutfit(who);
    if (msg && who == 0) {
        wcsncpy(g.note, msg, 63);
        g.note[63] = 0;
        SpeakSimlish(0);
    }
}
// === END BLOCK 8 OF 34 ===




// === START BLOCK 9A OF 34 ===
static void RunAutonomy(int who) {
    struct Person *p = &g.sim[who];
    if (p->task != TASK_NONE) return;

    // Auto-care so Sims never suffer or starve
    if (g.fridgeStock < 20) {
        SetSimTask(who, TASK_SHOP, 64, 62, (who == 0) ? L"Stepping out for groceries..." : L"Leo went grocery shopping!");
        return;
    }
    if (g.food < 48) { SetSimTask(who, TASK_COOK, 18, 22, (who == 0) ? L"Cooking a meal..." : L"Leo is cooking dinner!"); return; }
    if (g.rest < 42) { SetSimTask(who, TASK_NAP, 54, 24, (who == 0) ? L"Changing for bed..." : L"Leo went to sleep."); return; }
    if (g.wc < 42)   { SetSimTask(who, TASK_WC, 32, 54, NULL); return; }
    if (g.clean < 45){ SetSimTask(who, TASK_WASH, 22, 56, NULL); return; }




// === START BLOCK 9B OF 34 ===
    // Household chores & fun buddy activities
    if (g.bedMessy)    { SetSimTask(who, TASK_CLEAN, 54, 26, (who == 0) ? L"Making the bed..." : L"Leo is making the bed!"); return; }
    if (g.dishesDirty) { SetSimTask(who, TASK_CLEAN, 22, 22, (who == 0) ? L"Washing dishes..." : L"Leo is washing dishes!"); return; }
    if (g.tubDirty)    { SetSimTask(who, TASK_CLEAN, 22, 54, (who == 0) ? L"Scrubbing the tub..." : L"Leo is cleaning the tub!"); return; }

    int pick = (g.animTick + who * 17) % 100;
    if (pick < 25) {
        SetSimTask(who, TASK_GAME, (who == 0) ? 36 : 46, 24, (who == 0) ? L"Playing co-op console!" : L"Leo joined on the console!");
    } else if (pick < 50) {
        SetSimTask(who, TASK_TRAIN, (who == 0) ? 34 : 46, 44, (who == 0) ? L"Working out together!" : L"Leo is training on the mat!");
    } else if (pick < 75) {
        SetSimTask(who, TASK_TALK, (who == 0) ? 38 : 44, 40, (who == 0) ? L"Chatting with Leo!" : L"Leo wants to chat!");
    }
}
// === END BLOCK 9B OF 34 ===




// === START BLOCK 10 OF 34 ===
static void StepSimulation(void) {
    g.animTick++;
    if (g.popTimer > 0) { g.popTimer--; g.popY--; }

    for (int i = 0; i < 2; i++) {
        struct Person *p = &g.sim[i];
        int dx = p->gx - p->px, dy = p->gy - p->py;
        if (dx != 0 || dy != 0) {
            p->walkPhase = (p->walkPhase + 1) % 8;
            if (abs(dx) > 1) p->px += (dx > 0) ? 1 : -1; else p->px = p->gx;
            if (abs(dy) > 1) p->py += (dy > 0) ? 1 : -1; else p->py = p->gy;
        } else {
            p->walkPhase = 0;
        }
        UpdateContextOutfit(i);
    }

    if ((g.animTick % 5) != 0) return;
    g.min += 5;
    if (g.min >= 60) {
        g.min = 0; g.hr++;
        if (g.hr >= 24) { g.hr = 0; g.day++; SaveWorld(); }
        g.food = Bound(g.food - 1, 20, 100); g.rest = Bound(g.rest - 1, 20, 100);
        g.joy  = Bound(g.joy - 1, 25, 100);  g.chat = Bound(g.chat - 1, 25, 100);
        g.clean= Bound(g.clean - 1, 25, 100); g.wc   = Bound(g.wc - 2, 20, 100);
    }




// === START BLOCK 11A OF 34 ===
    for (int i = 0; i < 2; i++) {
        struct Person *p = &g.sim[i];
        if (p->task == TASK_NONE) { if ((g.animTick % 20) == (i * 10)) RunAutonomy(i); continue; }
        if (p->px != p->gx || p->py != p->gy) continue;
        p->ticks++;

        if (p->task == TASK_COOK) {
            g.food = Bound(g.food + 8 + g.boxLv * 4, 0, 100);
            if ((p->ticks % 3) == 1) FloatMsg(p->px, p->py, 26, RGB(110, 240, 120), L"+Gourmet Meal");
            if (g.food >= 98 || p->ticks > 8) { p->task = TASK_NONE; g.fridgeStock = Bound(g.fridgeStock - 15, 0, 100); g.dishesDirty = 1; }
        } else if (p->task == TASK_NAP) {
            g.rest = Bound(g.rest + 7 + g.bedLv * 4, 0, 100);
            if ((p->ticks % 3) == 1) FloatMsg(p->px, p->py, 26, RGB(140, 195, 255), L"Zzz...");
            if (g.rest >= 100) { p->task = TASK_NONE; g.bedMessy = 1; }
        } else if (p->task == TASK_GAME) {
            g.joy = Bound(g.joy + 7 + g.tvLv * 4, 0, 100); g.chat = Bound(g.chat + 4, 0, 100);
            if ((p->ticks % 4) == 1) { FloatMsg(p->px, p->py, 26, RGB(255, 225, 95), L"+Co-op Fun"); SpeakSimlish(i); }
            if (g.joy >= 100 || p->ticks > 9) p->task = TASK_NONE;
        } else if (p->task == TASK_WASH) {
            g.clean = Bound(g.clean + 15, 0, 100);
            if (g.clean >= 100) { p->task = TASK_NONE; g.tubDirty = 1; }
        } else if (p->task == TASK_WC) {
            g.wc = Bound(g.wc + 22, 0, 100);
            if (g.wc >= 100) p->task = TASK_NONE;




// === START BLOCK 11B ===
        } else if (p->task == TASK_TALK || p->task == TASK_TRAIN) {
            g.chat = Bound(g.chat + 9, 0, 100); g.joy = Bound(g.joy + 6, 0, 100);
            if ((p->ticks % 4) == 1) {
                SpeakSimlish(i);
                FloatMsg(p->px, p->py, 26, RGB(255, 175, 220), (p->task == TASK_TALK) ? L"Sul Sul!" : L"+Fitness!");
            }
            if (p->ticks > 8) p->task = TASK_NONE;
        } else if (p->task == TASK_CLEAN) {
            if (p->ticks >= 5) {
                g.bedMessy = 0; g.dishesDirty = 0; g.tubDirty = 0; p->task = TASK_NONE;
                FloatMsg(p->px, p->py, 26, RGB(140, 245, 210), L"Sparkling Clean!");
            }
        } else if (p->task == TASK_SHOP) {
            if (p->ticks >= 8) {
                g.fridgeStock = 100; p->task = TASK_NONE; p->px = 40; p->py = 44; p->gx = 40; p->gy = 44;
                FloatMsg(40, 44, 28, RGB(120, 240, 140), L"+Groceries & Style!");
            }
        } else if (p->task == TASK_JOB) {
            g.food = Bound(g.food + 6, 0, 100); g.rest = Bound(g.rest + 5, 0, 100);
            g.joy = Bound(g.joy + 5, 0, 100); g.clean = Bound(g.clean + 6, 0, 100); g.wc = Bound(g.wc + 8, 0, 100);
            if (p->ticks >= 12) {
                int pay = (50 * g.jobLv) + (MoodScore() / 2);
                g.cash += pay; g.shifts++; p->task = TASK_NONE;
                p->px = 38; p->py = 42; p->gx = 38; p->gy = 42;
                if (g.jobLv < 4 && (g.shifts % 2) == 0) { g.jobLv++; PlayTone(440, 660, 260); }
                wsprintf(g.note, L"Work done (%s)! +$%d & Needs Full!", CareerTitle(), pay);
                FloatMsg(38, 42, 28, RGB(95, 250, 120), L"+Paycheck!");
                SaveWorld();
            }
        }
    }
}
// === END BLOCK 11B ===




// === START BLOCK 12 OF 34 ===
static void BlendPix(int x, int y, COLORREF c, int alpha) {
    if ((unsigned)x >= VIEW_W || (unsigned)y >= VIEW_H || !gPix) return;
    DWORD bg = gPix[y * VIEW_W + x];
    int r = (((bg >> 16) & 255) * (255 - alpha) + GetRValue(c) * alpha) >> 8;
    int gr = (((bg >> 8) & 255) * (255 - alpha) + GetGValue(c) * alpha) >> 8;
    int b = ((bg & 255) * (255 - alpha) + GetBValue(c) * alpha) >> 8;
    gPix[y * VIEW_W + x] = (r << 16) | (gr << 8) | b;
}

static POINT IsoPt(int wx, int wy, int wz) {
    POINT pt;
    pt.x = 108 + ((wx - wy) * 14) / 10;
    pt.y = 54 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return pt;
}
// === END BLOCK 12 OF 34 ===




// === START BLOCK 13 OF 34 ===
static COLORREF LightShade(COLORREF c, int pct) {
    int amb = (g.hr >= 20 || g.hr < 6) ? 70 : ((g.hr >= 17) ? 90 : 100);
    int k = (pct * amb) / 100;
    return RGB(Bound((GetRValue(c) * k) / 100, 0, 255),
               Bound((GetGValue(c) * k) / 100, 0, 255),
               Bound((GetBValue(c) * k) / 100, 0, 255));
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
// === END BLOCK 13 OF 34 ===




// === START BLOCK 14 OF 34 ===
static void SolidBox(HDC hdc, int x, int y, int z, int dx, int dy, int dz, COLORREF col) {
    POINT t0 = IsoPt(x, y, z + dz), t1 = IsoPt(x + dx, y, z + dz);
    POINT t2 = IsoPt(x + dx, y + dy, z + dz), t3 = IsoPt(x, y + dy, z + dz);
    POINT b1 = IsoPt(x + dx, y, z), b2 = IsoPt(x + dx, y + dy, z), b3 = IsoPt(x, y + dy, z);
    COLORREF edge = LightShade(col, 48);
    FillQuad(hdc, t3, t2, b2, b3, LightShade(col, 80), edge);
    FillQuad(hdc, t2, t1, b1, b2, LightShade(col, 64), edge);
    FillQuad(hdc, t0, t1, t2, t3, LightShade(col, 112), LightShade(col, 125));
}

static void PaintPenthouseShell(HDC hdc) {
    RECT bg = { 0, 0, VIEW_W, VIEW_H };
    HBRUSH bb = CreateSolidBrush(RGB(18, 22, 32));
    FillRect(hdc, &bg, bb); DeleteObject(bb);

    // Walls evolve from basic plaster (Lv1) -> warm cream (Lv2) -> luxury marble & gold trim (Lv4 CEO)
    COLORREF w1 = (g.jobLv >= 4) ? RGB(238, 232, 220) : ((g.jobLv >= 2) ? RGB(195, 205, 215) : RGB(135, 145, 155));
    COLORREF w2 = (g.jobLv >= 4) ? RGB(222, 215, 202) : ((g.jobLv >= 2) ? RGB(178, 188, 200) : RGB(120, 130, 140));
    SolidBox(hdc, -3, 0, 0, 3, 80, 36, w1);
    SolidBox(hdc, -3, -3, 0, 83, 3, 36, w2);
    if (g.jobLv >= 3) {
        SolidBox(hdc, -3, 0, 34, 3, 80, 2, RGB(225, 185, 75));
        SolidBox(hdc, -3, -3, 34, 83, 3, 2, RGB(215, 175, 65));
    }




// === START BLOCK 15 OF 34 ===
    int winSpan = 18 + g.jobLv * 8;
    COLORREF sky = (g.hr >= 20 || g.hr < 6) ? RGB(18, 28, 60) : ((g.hr >= 17) ? RGB(245, 140, 80) : RGB(115, 200, 250));
    SolidBox(hdc, 0, 20, 10, 1, winSpan, 20, (g.jobLv >= 3) ? RGB(230, 195, 95) : RGB(225, 230, 238));
    FillQuad(hdc, IsoPt(1, 21, 29), IsoPt(1, 19 + winSpan, 29), IsoPt(1, 19 + winSpan, 11), IsoPt(1, 21, 11), sky, RGB(85, 100, 120));
    if (g.jobLv >= 3) {
        FillQuad(hdc, IsoPt(1, 25, 21), IsoPt(1, 32, 21), IsoPt(1, 32, 11), IsoPt(1, 25, 11), RGB(55, 70, 95), RGB(80, 95, 120));
        FillQuad(hdc, IsoPt(1, 35, 24), IsoPt(1, 43, 24), IsoPt(1, 43, 11), IsoPt(1, 35, 11), RGB(65, 80, 105), RGB(90, 105, 130));
    }

    // Floor evolves from Studio Concrete -> Warm Oak -> Polished CEO Marble
    for (int gx = 0; gx < 8; gx++) {
        for (int gy = 0; gy < 8; gy++) {
            int x = gx * 10, y = gy * 10;
            COLORREF fl = (g.jobLv >= 4) ? (((gx + gy) & 1) ? RGB(235, 238, 244) : RGB(212, 218, 228)) :
                          ((g.jobLv >= 2) ? (((gx + gy) & 1) ? RGB(188, 148, 104) : RGB(206, 166, 120)) :
                                            (((gx + gy) & 1) ? RGB(145, 150, 158) : RGB(160, 165, 172)));
            FillQuad(hdc, IsoPt(x, y, 0), IsoPt(x + 10, y, 0), IsoPt(x + 10, y + 10, 0), IsoPt(x, y + 10, 0), LightShade(fl, 100), LightShade(fl, 82));
        }
    }

    // Designer Rug & Workout Yoga Mat
    FillQuad(hdc, IsoPt(24, 24, 0), IsoPt(54, 24, 0), IsoPt(54, 42, 0), IsoPt(24, 42, 0), LightShade((g.jobLv >= 3) ? RGB(140, 45, 65) : RGB(95, 115, 135), 100), RGB(225, 195, 120));
    FillQuad(hdc, IsoPt(28, 44, 0), IsoPt(52, 44, 0), IsoPt(52, 52, 0), IsoPt(28, 52, 0), LightShade(RGB(55, 145, 185), 100), RGB(35, 95, 130));
}
// === END BLOCK 15 OF 34 ===




// === START BLOCK 16 OF 34 ===
static void PaintBackItems(HDC hdc) {
    // Fridge: Lv1 Small Beige -> Lv2 Tall White -> Lv3 Double-Door Smart Steel
    COLORREF fCol = (g.boxLv == 1) ? RGB(205, 195, 170) : ((g.boxLv == 2) ? RGB(238, 242, 248) : RGB(175, 190, 208));
    SolidBox(hdc, 4, 4, 0, 12 + g.boxLv * 2, 14, 24 + g.boxLv * 3, fCol);
    SolidBox(hdc, 16 + g.boxLv * 2, 14, 10, 1, 2, 10, RGB(70, 80, 95));
    // Kitchen Counter + Dirty Dishes Indicator
    SolidBox(hdc, 19, 4, 0, 10, 12, 11, RGB(215, 220, 228));
    if (g.dishesDirty) SolidBox(hdc, 21, 7, 11, 5, 5, 2, RGB(245, 245, 220));

    // TV Stand + Gaming Console + Widescreen TV
    int tvW = 12 + g.tvLv * 4;
    SolidBox(hdc, 31, 4, 0, 22, 10, 9, (g.tvLv >= 3) ? RGB(45, 48, 56) : RGB(115, 80, 50));
    SolidBox(hdc, 34, 11, 9, 6, 3, 2, RGB(240, 245, 255)); // Next-gen Console
    SolidBox(hdc, 32, 6, 11, tvW, 3, 11 + g.tvLv * 2, RGB(25, 30, 38));
    if (g.sim[0].task == TASK_GAME || g.sim[1].task == TASK_GAME) {
        COLORREF scr = ((g.animTick % 4) < 2) ? RGB(75, 205, 255) : RGB(255, 175, 65);
        FillQuad(hdc, IsoPt(33, 9, 21 + g.tvLv * 2), IsoPt(31 + tvW, 9, 21 + g.tvLv * 2),
            IsoPt(31 + tvW, 9, 12), IsoPt(33, 9, 12), scr, RGB(20, 25, 30));
    }




// === START BLOCK 17 OF 34 ===
    // Bed: Lv1 Twin -> Lv2 Queen -> Lv3 Luxury Gold Canopy King Bed
    COLORREF bCol = (g.bedLv == 1) ? RGB(75, 115, 175) : ((g.bedLv == 2) ? RGB(155, 65, 105) : RGB(195, 155, 65));
    int bw = 18 + g.bedLv * 2;
    SolidBox(hdc, 55, 3, 0, bw, 3, 14 + g.bedLv * 2, (g.bedLv >= 3) ? RGB(215, 175, 70) : RGB(110, 75, 45));
    SolidBox(hdc, 55, 6, 0, bw, 24, 8, RGB(235, 238, 244));
    SolidBox(hdc, 55, g.bedMessy ? 17 : 13, 8, bw, g.bedMessy ? 13 : 17, 1, bCol);
    SolidBox(hdc, 57, 7, 8, 7, 5, 2, RGB(250, 252, 255));
    if (g.bedLv >= 2) SolidBox(hdc, 66, 7, 8, 7, 5, 2, RGB(250, 252, 255));
}

static void PaintFrontItems(HDC hdc) {
    SolidBox(hdc, 4, 56, 0, 16, 16, 3, g.tubDirty ? RGB(175, 170, 145) : RGB(220, 232, 242));
    SolidBox(hdc, 5, 57, 3, 2, 2, 24, RGB(180, 190, 200));
    SolidBox(hdc, 7, 57, 25, 5, 2, 2, RGB(200, 210, 220));
    if (g.sim[0].task == TASK_WASH || g.sim[1].task == TASK_WASH) {
        int dz = 22 - ((g.animTick % 4) * 5);
        SolidBox(hdc, 10, 62, dz, 2, 2, 3, RGB(110, 215, 255));
    }
    SolidBox(hdc, 28, 63, 0, 9, 10, 7, RGB(238, 240, 246));
    SolidBox(hdc, 28, 69, 7, 9, 4, 7, RGB(225, 228, 236));
    SolidBox(hdc, 62, 60, 0, 14, 16, 1, (g.jobLv >= 3) ? RGB(185, 55, 65) : RGB(155, 95, 55));
    SolidBox(hdc, 64, 76, 0, 12, 2, 27, (g.jobLv >= 3) ? RGB(60, 42, 32) : RGB(130, 85, 50));
}
// === END BLOCK 17 OF 34 ===




// === START BLOCK 18 OF 34 ===
static COLORREF GetHairCol(int id) {
    COLORREF c[4] = { RGB(45, 32, 24), RGB(95, 62, 36), RGB(215, 175, 85), RGB(145, 48, 35) };
    return c[id & 3];
}

static COLORREF GetSkinCol(int id) {
    COLORREF c[4] = { RGB(246, 206, 172), RGB(226, 178, 138), RGB(185, 134, 96), RGB(125, 84, 58) };
    return c[id & 3];
}

static void GetOutfitColors(struct Person *p, COLORREF *topC, COLORREF *botC, COLORREF *shoeC) {
    COLORREF dayT[4]  = { RGB(45, 125, 215), RGB(215, 65, 75), RGB(55, 165, 115), RGB(235, 235, 242) };
    COLORREF dayB[4]  = { RGB(42, 62, 105),  RGB(35, 40, 50),  RGB(185, 160, 120), RGB(48, 75, 125) };
    COLORREF undC[4]  = { RGB(235, 240, 248), RGB(40, 45, 55), RGB(175, 45, 65), RGB(55, 115, 185) };
    COLORREF wrkT[4]  = { RGB(35, 42, 54),   RGB(220, 225, 235), RGB(85, 55, 115), RGB(145, 115, 75) };
    COLORREF shsC[4]  = { RGB(240, 242, 248), RGB(35, 38, 45), RGB(145, 75, 40), RGB(205, 55, 55) };
    *shoeC = shsC[p->shoeCol & 3];
    if (p->fit == FIT_SLEEP) { *topC = GetSkinCol(p->skinCol); *botC = undC[p->undCol & 3]; }
    else if (p->fit == FIT_WORK) { *topC = wrkT[p->workCol & 3]; *botC = RGB(30, 35, 45); }
    else if (p->fit == FIT_APRON) { *topC = RGB(248, 250, 255); *botC = dayB[p->dayCol & 3]; }
    else if (p->fit == FIT_COZY) { *topC = RGB(135, 145, 165); *botC = RGB(75, 85, 100); }
    else { *topC = dayT[p->dayCol & 3]; *botC = dayB[p->dayCol & 3]; }
}
// === END BLOCK 18 OF 34 ===




// === START BLOCK 19 OF 34 ===
static void PaintPerson3D(HDC hdc, int who) {
    struct Person *p = &g.sim[who];
    if (p->task == TASK_JOB || p->task == TASK_SHOP) return;
    SoftShadow(p->px, p->py, 7);

    COLORREF topC, botC, shoeC, skin = GetSkinCol(p->skinCol);
    GetOutfitColors(p, &topC, &botC, &shoeC);
    int step = (p->walkPhase == 0) ? 0 : (((p->walkPhase % 4) < 2) ? 2 : -2);
    int w = 6 + p->buildLv; // Athletic V-taper build

    // Shoes & Legs (underwear shorts when sleeping)
    SolidBox(hdc, p->px - 2 + step, p->py - 2, 0, 2, 3, 2, shoeC);
    SolidBox(hdc, p->px + 1 - step, p->py + 1, 0, 2, 3, 2, shoeC);
    int legH = (p->fit == FIT_SLEEP) ? 4 : 7;
    if (p->fit == FIT_SLEEP) {
        SolidBox(hdc, p->px - 2 + step, p->py - 2, 2, 2, 3, 3, skin);
        SolidBox(hdc, p->px + 1 - step, p->py + 1, 2, 2, 3, 3, skin);
    }
    SolidBox(hdc, p->px - 2 + step, p->py - 2, 9 - legH, 2, 3, legH, botC);
    SolidBox(hdc, p->px + 1 - step, p->py + 1, 9 - legH, 2, 3, legH, botC);

    // Sculpted Torso, Arms, Head & Hair
    SolidBox(hdc, p->px - (w / 2), p->py - (w / 2), 9, w, w, 10, topC);
    SolidBox(hdc, p->px - 2, p->py - 2, 19, 5, 5, 5, skin);
    SolidBox(hdc, p->px - 2, p->py - 2, 24, 5, 5, 2, GetHairCol(p->hairCol));




// === START BLOCK 20 OF 34 ===
    int bob = ((g.animTick % 6) < 3) ? 1 : 0;
    POINT pt = IsoPt(p->px, p->py, 32 + bob);
    int m = MoodScore();
    COLORREF pc = (who == 1) ? RGB(75, 195, 255) : ((m >= 60) ? RGB(50, 230, 70) : RGB(240, 210, 40));
    POINT d[4] = { { pt.x, pt.y - 6 }, { pt.x + 4, pt.y }, { pt.x, pt.y + 6 }, { pt.x - 4, pt.y } };
    HBRUSH br = CreateSolidBrush(pc);
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    Polygon(hdc, d, 4);
    SelectObject(hdc, ob); DeleteObject(br);
}

static void RenderPenthouseView(HDC hdc) {
    PaintPenthouseShell(hdc);
    PaintBackItems(hdc);
    int first = ((g.sim[0].px + g.sim[0].py) <= (g.sim[1].px + g.sim[1].py)) ? 0 : 1;
    int second = 1 - first;
    if ((g.sim[first].px + g.sim[first].py) < 92) PaintPerson3D(hdc, first);
    if ((g.sim[second].px + g.sim[second].py) < 92) PaintPerson3D(hdc, second);
    PaintFrontItems(hdc);
    if ((g.sim[first].px + g.sim[first].py) >= 92) PaintPerson3D(hdc, first);
    if ((g.sim[second].px + g.sim[second].py) >= 92) PaintPerson3D(hdc, second);
}
// === END BLOCK 20 OF 34 ===




// === START BLOCK 21 OF 34 ===
static void RenderViewport(HDC hdc) {
    BITMAPINFO bmi = { 0 };
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = VIEW_W; bmi.bmiHeader.biHeight = -VIEW_H;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;

    HDC vdc = CreateCompatibleDC(hdc);
    HBITMAP vbmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&gPix, NULL, 0);
    HBITMAP old = (HBITMAP)SelectObject(vdc, vbmp);
    RenderPenthouseView(vdc);

    if (g.popTimer > 0) {
        SetBkMode(vdc, TRANSPARENT); SetTextColor(vdc, g.popCol);
        RECT pr = { g.popX - 40, g.popY - 10, g.popX + 40, g.popY + 10 };
        DrawText(vdc, g.popText, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    BitBlt(hdc, 0, 24, VIEW_W, VIEW_H, vdc, 0, 0, SRCCOPY);
    SelectObject(vdc, old); DeleteObject(vbmp); DeleteDC(vdc);
    gPix = NULL;
}

static void DrawCasPreview(HDC hdc) {
    RECT bg = { 0, 24, 150, 212 };
    HBRUSH bb = CreateSolidBrush(RGB(28, 42, 68));
    FillRect(hdc, &bg, bb); DeleteObject(bb);
    HBRUSH ped = CreateSolidBrush(RGB(65, 85, 115));
    RECT pr = { 35, 188, 115, 198 };
    FillRect(hdc, &pr, ped); DeleteObject(ped);




// === START BLOCK 22 OF 34 ===
    struct Person *p = &g.sim[gCasWho];
    COLORREF topC, botC, shoeC, skin = GetSkinCol(p->skinCol), hair = GetHairCol(p->hairCol);
    GetOutfitColors(p, &topC, &botC, &shoeC);
    int bw = 34 + p->buildLv * 8; // Sculpted athletic chest & shoulders

    // Hair & Head with Facial Features (Eyes, Brows, Smile)
    HBRUSH hb = CreateSolidBrush(hair); RECT hr = { 59, 34, 91, 44 }; FillRect(hdc, &hr, hb); DeleteObject(hb);
    HBRUSH sb = CreateSolidBrush(skin); RECT fr = { 61, 42, 89, 68 }; FillRect(hdc, &fr, sb);
    // Neck, Arms & Legs
    RECT nk = { 69, 68, 81, 74 }; FillRect(hdc, &nk, sb);
    RECT la = { 75 - bw / 2 - 9, 76, 75 - bw / 2, 124 }; FillRect(hdc, &la, sb);
    RECT ra = { 75 + bw / 2, 76, 75 + bw / 2 + 9, 124 }; FillRect(hdc, &ra, sb);
    RECT ll = { 61, 124, 73, 180 }; FillRect(hdc, &ll, sb);
    RECT rl = { 77, 124, 89, 180 }; FillRect(hdc, &rl, sb);
    DeleteObject(sb);

    // Eyes & Smile
    SetPixel(hdc, 68, 52, RGB(20, 25, 35)); SetPixel(hdc, 69, 52, RGB(20, 25, 35));
    SetPixel(hdc, 81, 52, RGB(20, 25, 35)); SetPixel(hdc, 82, 52, RGB(20, 25, 35));
    SetPixel(hdc, 72, 61, RGB(180, 75, 75)); SetPixel(hdc, 75, 62, RGB(180, 75, 75)); SetPixel(hdc, 78, 61, RGB(180, 75, 75));

    // Torso Outfit, Pants/Underwear & Shoes
    HBRUSH tb = CreateSolidBrush(topC); RECT tr = { 75 - bw / 2, 74, 75 + bw / 2, 124 }; FillRect(hdc, &tr, tb); DeleteObject(tb);
    int pantBottom = (p->fit == FIT_SLEEP) ? 142 : 178;
    HBRUSH botBr = CreateSolidBrush(botC);
    RECT pl = { 61, 124, 73, pantBottom }; RECT pr2 = { 77, 124, 89, pantBottom };
    FillRect(hdc, &pl, bb); FillRect(hdc, &pr2, bb); DeleteObject(bb);
    HBRUSH shb = CreateSolidBrush(shoeC);
    RECT sl = { 59, 180, 73, 188 }; RECT sr = { 77, 180, 91, 188 };
    FillRect(hdc, &sl, shb); FillRect(hdc, &sr, shb); DeleteObject(botBR);
}
// === END BLOCK 22 OF 34 ===


// === START BLOCK 23 OF 34 ===
static void UiBar(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* lbl) {
    RECT bg = { x, y, x + w, y + h };
    HBRUSH dk = CreateSolidBrush(RGB(32, 38, 48));
    FillRect(hdc, &bg, dk); DeleteObject(dk);
    COLORREF c = (val < 30) ? RGB(225, 65, 65) : ((val < 60) ? RGB(235, 190, 50) : RGB(60, 205, 90));
    int fw = (w - 2) * val / 100;
    if (fw > 0) {
        RECT fg = { x + 1, y + 1, x + 1 + fw, y + h - 1 };
        HBRUSH br = CreateSolidBrush(c); FillRect(hdc, &fg, br); DeleteObject(br);
    }
    SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, RGB(240, 245, 255));
    RECT tr = { x + 3, y - 1, x + w, y + h };
    DrawText(hdc, lbl, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void UiBtn(HDC hdc, int x, int y, int w, int h, COLORREF col, const wchar_t* txt) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(col); FillRect(hdc, &r, br); DeleteObject(br);
    HPEN pn = CreatePen(PS_SOLID, 1, RGB(185, 205, 230));
    HPEN op = (HPEN)SelectObject(hdc, pn);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, op); DeleteObject(pn);
    SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// === END BLOCK 23 OF 34 ===



// === START BLOCK 24 OF 34 ===
static void DrawCasScreen(HDC hdc) {
    DrawCasPreview(hdc);
    RECT panel = { 150, 24, WND_W, 212 };
    HBRUSH pb = CreateSolidBrush(RGB(36, 44, 58));
    FillRect(hdc, &panel, pb); DeleteObject(pb);

    UiBtn(hdc, 156, 28, 76, 20, (gCasWho == 0) ? RGB(55, 145, 95) : RGB(65, 80, 105), L"EDIT: YOU");
    UiBtn(hdc, 236, 28, 78, 20, (gCasWho == 1) ? RGB(55, 145, 95) : RGB(65, 80, 105), L"EDIT: LEO");

    UiBtn(hdc, 156, 52, 76, 20, RGB(70, 100, 150), L"Hair Style");
    UiBtn(hdc, 236, 52, 78, 20, RGB(70, 100, 150), L"Skin Tone");
    UiBtn(hdc, 156, 76, 76, 20, RGB(70, 100, 150), L"Physique");
    UiBtn(hdc, 236, 76, 78, 20, RGB(70, 100, 150), L"Day Outfit");
    UiBtn(hdc, 156, 100, 76, 20, RGB(70, 100, 150), L"Underwear");
    UiBtn(hdc, 236, 100, 78, 20, RGB(70, 100, 150), L"Work Suit");
    UiBtn(hdc, 156, 124, 76, 20, RGB(70, 100, 150), L"Shoes");
    UiBtn(hdc, 236, 124, 78, 20, RGB(120, 90, 150), L"Preview Fit");

    UiBtn(hdc, 156, 184, 158, 22, RGB(45, 145, 85), L"DONE -> BACK TO HOME");
}
// === END BLOCK 24 OF 34 ===




// === START BLOCK 25 OF 34 ===
static void DrawScreen(HDC hdc) {
    RECT top = { 0, 0, WND_W, 24 };
    HBRUSH tb = CreateSolidBrush(RGB(20, 44, 82));
    FillRect(hdc, &top, tb); DeleteObject(tb);

    WCHAR hdr[80];
    wsprintf(hdr, L"D%d %02d:%02d $%d %s", g.day, g.hr, g.min, g.cash, CareerTitle());
    SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, RGB(255, 255, 255));
    RECT hr = { 6, 2, 224, 22 };
    DrawText(hdc, hdr, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    UiBtn(hdc, 226, 2, 42, 20, g.soundOn ? RGB(45, 130, 90) : RGB(95, 100, 110), g.soundOn ? L"SFX" : L"MUTE");
    UiBtn(hdc, 272, 2, 44, 20, RGB(170, 45, 45), L"EXIT");

    if (gScreenMode == 2) {
        DrawCasScreen(hdc);
    } else {
        RenderViewport(hdc);
        RECT side = { 216, 24, WND_W, 192 };
        HBRUSH sb = CreateSolidBrush(RGB(44, 52, 64));
        FillRect(hdc, &side, sb); DeleteObject(sb);




// === START BLOCK 26 OF 34 ===
        if (gScreenMode == 0) {
            UiBar(hdc, 221, 28, 94, 16, g.food, L"Hunger");
            UiBar(hdc, 221, 47, 94, 16, g.rest, L"Energy");
            UiBar(hdc, 221, 66, 94, 16, g.joy, L"Fun");
            UiBar(hdc, 221, 85, 94, 16, g.chat, L"Social");
            UiBar(hdc, 221, 104, 94, 16, g.clean, L"Hygiene");
            UiBar(hdc, 221, 123, 94, 16, g.wc, L"Bladder");
            UiBtn(hdc, 221, 144, 94, 20, RGB(115, 75, 160), L"CAS STUDIO");
            UiBtn(hdc, 221, 167, 94, 21, RGB(45, 135, 85), L"LUXURY SHOP");
        } else {
            WCHAR b1[28], b2[28], b3[28];
            wsprintf(b1, L"KingBed Lv%d", g.bedLv + 1);
            wsprintf(b2, L"Console Lv%d", g.tvLv + 1);
            wsprintf(b3, L"Fridge Lv%d", g.boxLv + 1);
            UiBtn(hdc, 221, 30, 94, 24, RGB(70, 105, 155), (g.bedLv < 3) ? b1 : L"KingBed MAX");
            UiBtn(hdc, 221, 58, 94, 24, RGB(70, 105, 155), (g.tvLv < 3) ? b2 : L"Console MAX");
            UiBtn(hdc, 221, 86, 94, 24, RGB(70, 105, 155), (g.boxLv < 3) ? b3 : L"Fridge MAX");
            UiBtn(hdc, 221, 114, 94, 24, RGB(65, 140, 105), L"Buy Groceries");
            UiBtn(hdc, 221, 164, 94, 22, RGB(150, 95, 45), L"BACK TO NEEDS");
        }
    }




// === START BLOCK 27 OF 34 ===
    RECT bot = { 0, 192, WND_W, WND_H };
    HBRUSH bb = CreateSolidBrush(RGB(26, 32, 42));
    FillRect(hdc, &bot, bb); DeleteObject(bb);

    SetTextColor(hdc, RGB(255, 230, 140));
    RECT mr = { 6, 194, 314, 212 };
    DrawText(hdc, g.note, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    UiBtn(hdc, 6, 214, 72, 22, RGB(60, 110, 165), L"Talk Leo");
    UiBtn(hdc, 84, 214, 72, 22, RGB(60, 140, 100), L"Go Work");
    UiBtn(hdc, 162, 214, 72, 22, RGB(115, 95, 155), L"Train Duo");
    UiBtn(hdc, 240, 214, 74, 22, RGB(130, 75, 75), L"Clean All");
}
// === END BLOCK 27 OF 34 ===




// === START BLOCK 28 OF 34 ===
static void HandleTap(int x, int y) {
    if (y <= 24) {
        if (x >= 272) { SaveWorld(); PostQuitMessage(0); }
        else if (x >= 226) { g.soundOn = !g.soundOn; if (g.soundOn) PlayTone(440, 580, 120); }
        return;
    }

    if (gScreenMode == 2) {
        struct Person *p = &g.sim[gCasWho];
        if (y >= 184) { gScreenMode = 0; UpdateContextOutfit(0); UpdateContextOutfit(1); SaveWorld(); return; }
        if (y >= 28 && y <= 48) { gCasWho = (x < 235) ? 0 : 1; SpeakSimlish(gCasWho); }
        else if (y >= 52 && y <= 72) { if (x < 235) p->hairCol = (p->hairCol + 1) & 3; else p->skinCol = (p->skinCol + 1) & 3; }
        else if (y >= 76 && y <= 96) { if (x < 235) p->buildLv = (p->buildLv + 1) % 3; else { p->dayCol = (p->dayCol + 1) & 3; p->fit = FIT_DAY; } }
        else if (y >= 100 && y <= 120) { if (x < 235) { p->undCol = (p->undCol + 1) & 3; p->fit = FIT_SLEEP; } else { p->workCol = (p->workCol + 1) & 3; p->fit = FIT_WORK; } }
        else if (y >= 124 && y <= 144) { if (x < 235) p->shoeCol = (p->shoeCol + 1) & 3; else p->fit = (p->fit + 1) % 5; }
        PlayTone(330, 440, 90);
        return;
    }




// === START BLOCK 29 OF 34 ===
    if (x >= 216 && y >= 24 && y <= 192) {
        if (gScreenMode == 0) {
            if (y >= 144 && y <= 164) { gScreenMode = 2; PlayTone(360, 520, 120); return; }
            if (y >= 167) { gScreenMode = 1; return; }
        } else {
            if (y >= 164) { gScreenMode = 0; return; }
            if (y >= 30 && y <= 54 && g.bedLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.bedLv++; wcscpy(g.note, L"Upgraded to Luxury Bed!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 58 && y <= 82 && g.tvLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.tvLv++; wcscpy(g.note, L"Upgraded Console & TV!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 86 && y <= 110 && g.boxLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.boxLv++; wcscpy(g.note, L"Upgraded Smart Fridge!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 114 && y <= 138 && g.cash >= 30) {
                g.cash -= 30; SetSimTask(0, TASK_SHOP, 64, 62, L"Heading to store for groceries!");
            }
            return;
        }
    }




// === START BLOCK 30 OF 34 ===
    if (x >= 72 && x <= 116 && y >= 56 && y <= 98) {
        SetSimTask(0, TASK_COOK, 18, 22, L"Putting on apron to cook...");
    } else if (x >= 118 && x <= 162 && y >= 72 && y <= 112) {
        SetSimTask(0, TASK_GAME, 36, 24, L"Starting co-op console game...");
        SetSimTask(1, TASK_GAME, 46, 24, NULL);
    } else if (x >= 158 && x <= 212 && y >= 94 && y <= 138) {
        SetSimTask(0, TASK_NAP, 54, 24, L"Changing into sleepwear...");
    } else if (x >= 8 && x <= 56 && y >= 102 && y <= 148) {
        SetSimTask(0, TASK_WASH, 22, 56, L"Taking a hot shower...");
    } else if (x >= 44 && x <= 84 && y >= 132 && y <= 172) {
        SetSimTask(0, TASK_WC, 32, 54, L"Using bathroom...");
    } else if (x >= 96 && x <= 146 && y >= 142 && y <= 184) {
        SetSimTask(0, TASK_JOB, 58, 56, L"Changing into work suit...");
    }





// === START BLOCK 31 OF 34 ===
    if (y >= 214) {
        if (x >= 6 && x <= 78) {
            SetSimTask(0, TASK_TALK, 38, 40, L"Chatting with Leo!");
            SetSimTask(1, TASK_TALK, 44, 40, NULL);
        } else if (x >= 84 && x <= 156) {
            SetSimTask(0, TASK_JOB, 58, 56, L"Heading to Work!");
        } else if (x >= 162 && x <= 234) {
            SetSimTask(0, TASK_TRAIN, 34, 44, L"Working out with Leo!");
            SetSimTask(1, TASK_TRAIN, 46, 44, NULL);
        } else if (x >= 240 && x <= 314) {
            SetSimTask(0, TASK_CLEAN, 36, 36, L"Tidying up the penthouse!");
        }
    }
}
// === END BLOCK 31 OF 34 ===




// === START BLOCK 32 OF 34 ===
static LRESULT CALLBACK AppWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        LoadWorld();
        SetTimer(hwnd, TIMER_MAIN, TICK_MS, NULL);
        return 0;
    } else if (msg == WM_TIMER) {
        StepSimulation();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    } else if (msg == WM_LBUTTONDOWN) {
        HandleTap(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
// === END BLOCK 32 OF 34 ===




// === START BLOCK 33 OF 34 ===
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
        if (gWaveOut) { waveOutReset(gWaveOut); waveOutClose(gWaveOut); gWaveOut = NULL; }
        SaveWorld();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}
// === END BLOCK 33 OF 34 ===




// === START BLOCK 34 OF 34 ===
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = AppWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710Sims4Luxury";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(
        WS_EX_TOPMOST, L"C710Sims4Luxury", L"C710 Sims 4 Luxury",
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
// === END BLOCK 34 OF 34 ===
