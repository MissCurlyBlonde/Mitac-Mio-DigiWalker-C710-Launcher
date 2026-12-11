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
#define TICK_MS 45
#define TIMER_MAIN 1

enum TaskId {
    TASK_NONE = 0, TASK_COOK, TASK_NAP, TASK_GAME, TASK_WASH,
    TASK_WC, TASK_TALK, TASK_TRAIN, TASK_CLEAN, TASK_SHOP, TASK_JOB
};

enum OutfitId {
    FIT_DAY = 0, FIT_SLEEP, FIT_WORK, FIT_APRON, FIT_COZY
};

struct Person {
    int px, py, gx, gy, walkPhase, dir;
    int task, ticks, fit;
    int hairCol, skinCol, buildLv, dayCol, undCol, workCol, shoeCol;
};

struct WorldState {
    int food, rest, joy, chat, clean, wc, fridgeStock;
    int cash, day, hr, min;
    int bedLv, tvLv, boxLv, jobLv, shifts, bedMessy, dishesDirty, tubDirty;
    int animTick, popX, popY, popTimer, soundOn;
    DWORD popCol;
    WCHAR popText[32];
    WCHAR note[64];
    struct Person sim[2]; // 0 = Tu, 1 = Leo (Roommate)
};

static struct WorldState g;
static int gScreenMode = 0; // 0 = Play, 1 = Shop, 2 = CAS Studio
static int gCasWho = 0;

// Framebuffer global 320x240 32-bit pentru randare ultra-rapida fara flicker
static DWORD *gFrame = NULL;
static HBITMAP gFrameBmp = NULL;
static HDC gFrameDC = NULL;
static BYTE gNoise[64][64];

// Audio PCM
static BYTE gSndBuf[3600];
static WAVEHDR gSndHdr;
static HWAVEOUT gWaveOut = NULL;

// ============================================================================
// UTILITARE MATEMATICE & CULORI (PBR-STYLE PIXEL SHADING)
// ============================================================================

static __inline int Clamp(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static __inline DWORD PackRGB(int r, int g, int b) {
    return (DWORD)((Clamp(r, 0, 255) << 16) | (Clamp(g, 0, 255) << 8) | Clamp(b, 0, 255));
}

static __inline DWORD ShadeRGB(DWORD col, int lumPct) {
    int r = (((col >> 16) & 255) * lumPct) >> 8;
    int gr = (((col >> 8) & 255) * lumPct) >> 8;
    int b = ((col & 255) * lumPct) >> 8;
    return (DWORD)((Clamp(r, 0, 255) << 16) | (Clamp(gr, 0, 255) << 8) | Clamp(b, 0, 255));
}

static __inline DWORD MixRGB(DWORD c1, DWORD c2, int alpha256) {
    int inv = 256 - alpha256;
    int r = ((((c1 >> 16) & 255) * inv) + (((c2 >> 16) & 255) * alpha256)) >> 8;
    int g = ((((c1 >> 8) & 255) * inv) + (((c2 >> 8) & 255) * alpha256)) >> 8;
    int b = (((c1 & 255) * inv) + ((c2 & 255) * alpha256)) >> 8;
    return (DWORD)((r << 16) | (g << 8) | b);
}

static void InitProceduralTextures(void) {
    unsigned int seed = 133791;
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            seed = seed * 1664525 + 1013904223;
            gNoise[y][x] = (BYTE)((seed >> 24) & 255);
        }
    }
}

static __inline void PutPix(int x, int y, DWORD col) {
    if ((unsigned)x < WND_W && (unsigned)y < WND_H && gFrame) {
        gFrame[y * WND_W + x] = col;
    }
}

static __inline void BlendPix(int x, int y, DWORD col, int alpha256) {
    if ((unsigned)x < WND_W && (unsigned)y < WND_H && gFrame) {
        gFrame[y * WND_W + x] = MixRGB(gFrame[y * WND_W + x], col, alpha256);
    }
}

static void FillRectFast(int x0, int y0, int x1, int y1, DWORD col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WND_W) x1 = WND_W;
    if (y1 > WND_H) y1 = WND_H;
    for (int y = y0; y < y1; y++) {
        DWORD *row = &gFrame[y * WND_W + x0];
        for (int x = x0; x < x1; x++) *row++ = col;
    }
}

static void FillGradV(int x0, int y0, int x1, int y1, DWORD topCol, DWORD botCol) {
    int h = y1 - y0;
    if (h <= 0) return;
    for (int y = y0; y < y1; y++) {
        if ((unsigned)y >= WND_H) continue;
        int t = ((y - y0) << 8) / h;
        DWORD c = MixRGB(topCol, botCol, t);
        int sx0 = (x0 < 0) ? 0 : x0;
        int sx1 = (x1 > WND_W) ? WND_W : x1;
        DWORD *row = &gFrame[y * WND_W + sx0];
        for (int x = sx0; x < sx1; x++) *row++ = c;
    }
}

static void FillEllipseShadow(int cx, int cy, int rx, int ry, DWORD col, int maxAlpha) {
    if (rx <= 0 || ry <= 0) return;
    int rx2 = rx * rx;
    int ry2 = ry * ry;
    int lim = rx2 * ry2;
    for (int dy = -ry; dy <= ry; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= WND_H) continue;
        int dy2 = dy * dy * rx2;
        for (int dx = -rx; dx <= rx; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= WND_W) continue;
            int d = dx * dx * ry2 + dy2;
            if (d <= lim) {
                int a = maxAlpha - ((d * maxAlpha) / lim);
                BlendPix(px, py, col, a);
            }
        }
    }
}

static void FillSphere3D(int cx, int cy, int rx, int ry, DWORD baseCol, int lightDirX, int lightDirY) {
    if (rx <= 0 || ry <= 0) return;
    for (int dy = -ry; dy <= ry; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= WND_H) continue;
        int ny = (dy << 7) / ry;
        for (int dx = -rx; dx <= rx; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= WND_W) continue;
            int nx = (dx << 7) / rx;
            int r2 = nx * nx + ny * ny;
            if (r2 <= 16384) {
                // Calcul normala Z aproximata pentru iluminare difuza + speculara
                int nz = 128 - (r2 >> 7);
                int dot = ((nx * lightDirX + ny * lightDirY + nz * 100) >> 7);
                int lum = Clamp(145 + dot, 75, 310);
                DWORD c = ShadeRGB(baseCol, lum);
                // Specular highlight fin (stralucire naturala a pielii/parului)
                if (dot > 95) {
                    int spec = (dot - 95) * 2;
                    c = MixRGB(c, 0xFFFFFF, Clamp(spec, 0, 75));
                }
                // Antialiasing pe margine
                if (r2 > 14200) {
                    int edgeA = ((16384 - r2) << 8) / 2184;
                    BlendPix(px, py, c, Clamp(edgeA, 0, 255));
                } else {
                    PutPix(px, py, c);
                }
            }
        }
    }
}

static void FillCapsule(int x0, int y0, int x1, int y1, int rad, DWORD col) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
    if (steps == 0) {
        FillSphere3D(x0, y0, rad, rad, col, -45, -55);
        return;
    }
    for (int i = 0; i <= steps; i++) {
        int cx = x0 + (dx * i) / steps;
        int cy = y0 + (dy * i) / steps;
        FillSphere3D(cx, cy, rad, rad, col, -45, -55);
    }
}

// ============================================================================
// PROIECTIE IZOMETRICA & INVERSA (PENTRU CONTROL TACTIL EXACT)
// ============================================================================

static __inline POINT IsoPt(int wx, int wy, int wz) {
    POINT pt;
    pt.x = 108 + ((wx - wy) * 14) / 10;
    pt.y = 54 + ((wx + wy) * 7) / 10 - (wz * 12) / 10;
    return pt;
}

static void ScreenToIso(int sx, int sy, int *wx, int *wy) {
    // Inversa proiectiei: sx - 108 = 1.4*(wx - wy), sy - 54 = 0.7*(wx + wy)
    int dx = sx - 108;
    int dy = sy - 54;
    int sum = (dy * 10) / 7;
    int diff = (dx * 10) / 14;
    *wx = Clamp((sum + diff) / 2, 6, 74);
    *wy = Clamp((sum - diff) / 2, 6, 74);
}

// ============================================================================
// SUNET & SALVARE
// ============================================================================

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
        gSndHdr.lpData = (LPSTR)gSndBuf;
        gSndHdr.dwBufferLength = len;
        waveOutPrepareHeader(gWaveOut, &gSndHdr, sizeof(gSndHdr));
        waveOutWrite(gWaveOut, &gSndHdr, sizeof(gSndHdr));
    }
}

static void SpeakSimlish(int who) {
    int base = (who == 0) ? 240 : 185;
    int r1 = base + ((g.animTick * 37) % 130);
    int r2 = base + ((g.animTick * 73) % 160);
    PlayTone(r1, r2, 180);
}

static const wchar_t* GetSaveFile(void) {
    DWORD a = GetFileAttributes(L"\\Storage Card");
    if (a != 0xFFFFFFFF && (a & FILE_ATTRIBUTE_DIRECTORY)) return L"\\Storage Card\\c710_sims4_lux.sav";
    return L"\\c710_sims4_lux.sav";
}

static void FloatMsg(int wx, int wy, int wz, DWORD col, const wchar_t* txt) {
    POINT p = IsoPt(wx, wy, wz);
    g.popX = p.x;
    g.popY = p.y;
    g.popCol = col;
    g.popTimer = 22;
    wcsncpy(g.popText, txt, 31);
    g.popText[31] = 0;
}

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

static void InitWorld(void) {
    memset(&g, 0, sizeof(g));
    g.food = 85; g.rest = 90; g.joy = 80; g.chat = 80; g.clean = 90; g.wc = 90; g.fridgeStock = 100;
    g.cash = 250; g.day = 1; g.hr = 10; g.bedLv = 1; g.tvLv = 1; g.boxLv = 1; g.jobLv = 1; g.soundOn = 1;

    g.sim[0].px = 34; g.sim[0].py = 40; g.sim[0].gx = 34; g.sim[0].gy = 40;
    g.sim[0].hairCol = 1; g.sim[0].skinCol = 0; g.sim[0].buildLv = 1;
    g.sim[0].dayCol = 0; g.sim[0].undCol = 0; g.sim[0].workCol = 0; g.sim[0].shoeCol = 0;

    g.sim[1].px = 48; g.sim[1].py = 42; g.sim[1].gx = 48; g.sim[1].gy = 42;
    g.sim[1].hairCol = 2; g.sim[1].skinCol = 1; g.sim[1].buildLv = 2;
    g.sim[1].dayCol = 1; g.sim[1].undCol = 1; g.sim[1].workCol = 1; g.sim[1].shoeCol = 1;

    wcscpy(g.note, L"Penthouse Studio HD! Atinge orice obiect sau pe Leo.");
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
        wcscpy(g.note, L"Salvarile Penthouse au fost incarcate!");
    }
    fclose(fp);
}

// ============================================================================
// LOGICA SIMULARE & AUTONOMIE
// ============================================================================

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

static void RunAutonomy(int who) {
    struct Person *p = &g.sim[who];
    if (p->task != TASK_NONE) return;

    if (g.fridgeStock < 20) {
        SetSimTask(who, TASK_SHOP, 64, 62, (who == 0) ? L"Mergem dupa cumparaturi..." : L"Leo a plecat la cumparaturi!");
        return;
    }
    if (g.food < 48) { SetSimTask(who, TASK_COOK, 18, 22, (who == 0) ? L"Gatesc ceva bun..." : L"Leo pregateste cina!"); return; }
    if (g.rest < 42) { SetSimTask(who, TASK_NAP, 54, 24, (who == 0) ? L"Ma pregatesc de somn..." : L"Leo s-a pus la somn."); return; }
    if (g.wc < 42)   { SetSimTask(who, TASK_WC, 32, 54, NULL); return; }
    if (g.clean < 45){ SetSimTask(who, TASK_WASH, 22, 56, NULL); return; }

    if (g.bedMessy)    { SetSimTask(who, TASK_CLEAN, 54, 26, (who == 0) ? L"Aranjez patul..." : L"Leo face patul!"); return; }
    if (g.dishesDirty) { SetSimTask(who, TASK_CLEAN, 22, 22, (who == 0) ? L"Spal vasele..." : L"Leo spala vasele!"); return; }
    if (g.tubDirty)    { SetSimTask(who, TASK_CLEAN, 22, 54, (who == 0) ? L"Curat dusul..." : L"Leo curata baia!"); return; }

    int pick = (g.animTick + who * 17) % 100;
    if (pick < 25) {
        SetSimTask(who, TASK_GAME, (who == 0) ? 36 : 46, 24, (who == 0) ? L"Ne jucam pe consola!" : L"Leo a intrat in meci!");
    } else if (pick < 50) {
        SetSimTask(who, TASK_TRAIN, (who == 0) ? 34 : 46, 44, (who == 0) ? L"Antrenament pe saltea!" : L"Leo face sport!");
    } else if (pick < 75) {
        SetSimTask(who, TASK_TALK, (who == 0) ? 38 : 44, 40, (who == 0) ? L"Povestim cu Leo!" : L"Leo vrea sa vorbiti!");
    }
}

static void StepSimulation(void) {
    g.animTick++;
    if (g.popTimer > 0) { g.popTimer--; g.popY--; }

    for (int i = 0; i < 2; i++) {
        struct Person *p = &g.sim[i];
        int dx = p->gx - p->px, dy = p->gy - p->py;
        if (dx != 0 || dy != 0) {
            p->walkPhase = (p->walkPhase + 1) % 8;
            p->dir = (dx - dy >= 0) ? 1 : -1;
            if (abs(dx) > 1) p->px += (dx > 0) ? 1 : -1; else p->px = p->gx;
            if (abs(dy) > 1) p->py += (dy > 0) ? 1 : -1; else p->py = p->gy;
        } else {
            p->walkPhase = 0;
        }
        UpdateContextOutfit(i);
    }

    if ((g.animTick % 6) != 0) return;
    g.min += 5;
    if (g.min >= 60) {
        g.min = 0; g.hr++;
        if (g.hr >= 24) { g.hr = 0; g.day++; SaveWorld(); }
        g.food = Clamp(g.food - 1, 20, 100); g.rest = Clamp(g.rest - 1, 20, 100);
        g.joy  = Clamp(g.joy - 1, 25, 100);  g.chat = Clamp(g.chat - 1, 25, 100);
        g.clean= Clamp(g.clean - 1, 25, 100); g.wc   = Clamp(g.wc - 2, 20, 100);
    }

    for (int i = 0; i < 2; i++) {
        struct Person *p = &g.sim[i];
        if (p->task == TASK_NONE) { if ((g.animTick % 24) == (i * 12)) RunAutonomy(i); continue; }
        if (p->px != p->gx || p->py != p->gy) continue;
        p->ticks++;

        if (p->task == TASK_COOK) {
            g.food = Clamp(g.food + 8 + g.boxLv * 4, 0, 100);
            if ((p->ticks % 3) == 1) FloatMsg(p->px, p->py, 28, 0x70F080, L"+Gourmet");
            if (g.food >= 98 || p->ticks > 8) { p->task = TASK_NONE; g.fridgeStock = Clamp(g.fridgeStock - 15, 0, 100); g.dishesDirty = 1; }
        } else if (p->task == TASK_NAP) {
            g.rest = Clamp(g.rest + 7 + g.bedLv * 4, 0, 100);
            if ((p->ticks % 3) == 1) FloatMsg(p->px, p->py, 28, 0x8CC5FF, L"Zzz...");
            if (g.rest >= 100) { p->task = TASK_NONE; g.bedMessy = 1; }
        } else if (p->task == TASK_GAME) {
            g.joy = Clamp(g.joy + 7 + g.tvLv * 4, 0, 100); g.chat = Clamp(g.chat + 4, 0, 100);
            if ((p->ticks % 4) == 1) { FloatMsg(p->px, p->py, 28, 0xFFE260, L"+Co-op"); SpeakSimlish(i); }
            if (g.joy >= 100 || p->ticks > 9) p->task = TASK_NONE;
        } else if (p->task == TASK_WASH) {
            g.clean = Clamp(g.clean + 15, 0, 100);
            if (g.clean >= 100) { p->task = TASK_NONE; g.tubDirty = 1; }
        } else if (p->task == TASK_WC) {
            g.wc = Clamp(g.wc + 22, 0, 100);
            if (g.wc >= 100) p->task = TASK_NONE;
        } else if (p->task == TASK_TALK || p->task == TASK_TRAIN) {
            g.chat = Clamp(g.chat + 9, 0, 100); g.joy = Clamp(g.joy + 6, 0, 100);
            if ((p->ticks % 4) == 1) {
                SpeakSimlish(i);
                FloatMsg(p->px, p->py, 28, 0xFFAFDC, (p->task == TASK_TALK) ? L"Sul Sul!" : L"+Fitness");
            }
            if (p->ticks > 8) p->task = TASK_NONE;
        } else if (p->task == TASK_CLEAN) {
            if (p->ticks >= 5) {
                g.bedMessy = 0; g.dishesDirty = 0; g.tubDirty = 0; p->task = TASK_NONE;
                FloatMsg(p->px, p->py, 28, 0x8CF5D2, L"Impecabil!");
            }
        } else if (p->task == TASK_SHOP) {
            if (p->ticks >= 8) {
                g.fridgeStock = 100; p->task = TASK_NONE; p->px = 40; p->py = 44; p->gx = 40; p->gy = 44;
                FloatMsg(40, 44, 28, 0x78F08C, L"+Provizii!");
            }
        } else if (p->task == TASK_JOB) {
            g.food = Clamp(g.food + 6, 0, 100); g.rest = Clamp(g.rest + 5, 0, 100);
            g.joy = Clamp(g.joy + 5, 0, 100); g.clean = Clamp(g.clean + 6, 0, 100); g.wc = Clamp(g.wc + 8, 0, 100);
            if (p->ticks >= 12) {
                int pay = (50 * g.jobLv) + (MoodScore() / 2);
                g.cash += pay; g.shifts++; p->task = TASK_NONE;
                p->px = 38; p->py = 42; p->gx = 38; p->gy = 42;
                if (g.jobLv < 4 && (g.shifts % 2) == 0) { g.jobLv++; PlayTone(440, 660, 260); }
                wsprintf(g.note, L"Job gata (%s)! +$%d & Nevoi pline!", CareerTitle(), pay);
                FloatMsg(38, 42, 28, 0x60FA78, L"+Salariu!");
                SaveWorld();
            }
        }
    }
}

// ============================================================================
// MOTOR GRAFIC SOFTWARE RASTERIZER CU TEXTURI & ILUMINARE AMBIENTALA
// ============================================================================

static void DrawQuadTextured(POINT p0, POINT p1, POINT p2, POINT p3, DWORD col, int lum, int texMode) {
    // Rasterizare scanline rapida pentru orice patrulater izometric cu textura procedurala
    POINT pts[4] = { p0, p1, p2, p3 };
    int minY = VIEW_H, maxY = 0;
    for (int i = 0; i < 4; i++) {
        if (pts[i].y < minY) minY = pts[i].y;
        if (pts[i].y > maxY) maxY = pts[i].y;
    }
    if (minY < 24) minY = 24;
    if (maxY >= 24 + VIEW_H) maxY = 24 + VIEW_H - 1;

    for (int y = minY; y <= maxY; y++) {
        int xMin = VIEW_W, xMax = -1;
        for (int i = 0; i < 4; i++) {
            POINT a = pts[i], b = pts[(i + 1) & 3];
            if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                int x = a.x + ((y - a.y) * (b.x - a.x)) / (b.y - a.y);
                if (x < xMin) xMin = x;
                if (x > xMax) xMax = x;
            }
        }
        if (xMin < 0) xMin = 0;
        if (xMax >= VIEW_W) xMax = VIEW_W - 1;
        if (xMin > xMax) continue;

        DWORD *row = &gFrame[y * WND_W + xMin];
        for (int x = xMin; x <= xMax; x++) {
            int localLum = lum;
            if (texMode == 1) {
                // Textura fibra de lemn / marmura + AO pe margini
                int grain = ((int)gNoise[(y * 2) & 63][(x + y * 3) & 63] - 128) >> 3;
                int plank = (((x + y * 2) % 14) == 0) ? -18 : 0;
                localLum += grain + plank;
            } else if (texMode == 2) {
                // Venatura marmura de lux
                int vein = (((x * 3 + y * 5 + (gNoise[y & 63][x & 63] >> 2)) % 28) < 2) ? -22 : 6;
                localLum += vein;
            } else if (texMode == 3) {
                // Tencuiala fina cu micro-granulatie
                localLum += ((int)gNoise[y & 63][x & 63] - 128) >> 4;
            }
            // Margini subtile anti-aliased
            if (x == xMin || x == xMax) localLum -= 18;
            *row++ = ShadeRGB(col, Clamp(localLum, 40, 340));
        }
    }
}

static void DrawIsoBox(int x, int y, int z, int dx, int dy, int dz, DWORD col, int texMode) {
    int amb = (g.hr >= 20 || g.hr < 6) ? 175 : ((g.hr >= 17) ? 235 : 265);
    POINT t0 = IsoPt(x, y, z + dz);
    POINT t1 = IsoPt(x + dx, y, z + dz);
    POINT t2 = IsoPt(x + dx, y + dy, z + dz);
    POINT t3 = IsoPt(x, y + dy, z + dz);
    POINT b1 = IsoPt(x + dx, y, z);
    POINT b2 = IsoPt(x + dx, y + dy, z);
    POINT b3 = IsoPt(x, y + dy, z);

    // Offset Y +24 pentru ca viewport-ul incepe sub bara de sus
    t0.y += 24; t1.y += 24; t2.y += 24; t3.y += 24;
    b1.y += 24; b2.y += 24; b3.y += 24;

    DrawQuadTextured(t3, t2, b2, b3, col, (amb * 215) >> 8, texMode); // Fata stanga-fata
    DrawQuadTextured(t2, t1, b1, b2, col, (amb * 168) >> 8, texMode); // Fata dreapta-umbra
    DrawQuadTextured(t0, t1, t2, t3, col, (amb * 285) >> 8, texMode); // Fata superioara iluminata
}

static void PaintPenthouse(void) {
    // Cer / atmosfera exterioara in spatele camerei
    DWORD skyOuter = (g.hr >= 20 || g.hr < 6) ? 0x0A1022 : ((g.hr >= 17) ? 0x2C1828 : 0x162438);
    FillGradV(0, 24, VIEW_W, 24 + VIEW_H, skyOuter, 0x0D121C);

    // Pereti arhitecturali cu plinta si bagheta aurie (la CEO)
    DWORD wallCol = (g.jobLv >= 4) ? 0xECE5D8 : ((g.jobLv >= 2) ? 0xC8D2DC : 0x8E99A4);
    DrawIsoBox(-3, 0, 0, 3, 80, 36, wallCol, 3);
    DrawIsoBox(-3, -3, 0, 83, 3, 36, wallCol, 3);

    // Plinta la baza peretilor + Ambient Occlusion
    DWORD trimCol = (g.jobLv >= 3) ? 0xDFB84B : 0x5A6470;
    DrawIsoBox(0, 0, 0, 1, 80, 2, trimCol, 0);
    DrawIsoBox(0, 0, 0, 80, 1, 2, trimCol, 0);
    if (g.jobLv >= 3) {
        DrawIsoBox(-3, 0, 34, 3, 80, 2, 0xE5BE50, 0);
        DrawIsoBox(-3, -3, 34, 83, 3, 2, 0xD8B044, 0);
    }

    // Fereastra panoramica cu priveliste reala de oras (zgarie-nori + cer)
    int winSpan = 20 + g.jobLv * 8;
    DWORD skyTop = (g.hr >= 20 || g.hr < 6) ? 0x0E183A : ((g.hr >= 17) ? 0xE86A38 : 0x4EA8E8);
    DWORD skyBot = (g.hr >= 20 || g.hr < 6) ? 0x1E3268 : ((g.hr >= 17) ? 0xF8B860 : 0xA8DCF8);
    DrawIsoBox(0, 19, 9, 1, winSpan + 2, 22, (g.jobLv >= 3) ? 0xE2BD5A : 0xDCE2EA, 0);

    POINT w0 = IsoPt(1, 20, 30), w1 = IsoPt(1, 20 + winSpan, 30);
    POINT w2 = IsoPt(1, 20 + winSpan, 10), w3 = IsoPt(1, 20, 10);
    w0.y += 24; w1.y += 24; w2.y += 24; w3.y += 24;
    DrawQuadTextured(w0, w1, w2, w3, MixRGB(skyTop, skyBot, 128), 265, 0);

    // Siluete zgarie-nori cu ferestre aprinse seara/noaptea
    for (int b = 0; b < 4; b++) {
        int by0 = 22 + b * (winSpan / 4);
        int by1 = by0 + (winSpan / 5);
        int bh = 15 + ((b * 7) % 9);
        POINT b0 = IsoPt(1, by0, bh), b1 = IsoPt(1, by1, bh), b2 = IsoPt(1, by1, 10), b3 = IsoPt(1, by0, 10);
        b0.y += 24; b1.y += 24; b2.y += 24; b3.y += 24;
        DrawQuadTextured(b0, b1, b2, b3, (g.hr >= 19 || g.hr < 6) ? 0x1A243B : 0x5B7696, 250, 0);
    }

    // Podea texturata (Beton lustruit -> Stejar cald -> Marmura alba de lux)
    int floorTex = (g.jobLv >= 4) ? 2 : ((g.jobLv >= 2) ? 1 : 3);
    DWORD floorBase = (g.jobLv >= 4) ? 0xE6EAF0 : ((g.jobLv >= 2) ? 0xBA8C5A : 0x949AA2);
    int ambFloor = (g.hr >= 20 || g.hr < 6) ? 175 : ((g.hr >= 17) ? 235 : 260);

    for (int gx = 0; gx < 8; gx++) {
        for (int gy = 0; gy < 8; gy++) {
            int x = gx * 10, y = gy * 10;
            POINT f0 = IsoPt(x, y, 0), f1 = IsoPt(x + 10, y, 0), f2 = IsoPt(x + 10, y + 10, 0), f3 = IsoPt(x, y + 10, 0);
            f0.y += 24; f1.y += 24; f2.y += 24; f3.y += 24;
            int tileLum = ambFloor + (((gx + gy) & 1) ? 8 : -8);
            // Ambient occlusion langa pereti
            if (gx == 0 || gy == 0) tileLum -= 24;
            DrawQuadTextured(f0, f1, f2, f3, floorBase, tileLum, floorTex);
        }
    }

    // Raza de lumina volumica proiectata de fereastra pe podea
    POINT r0 = IsoPt(1, 21, 0), r1 = IsoPt(1, 19 + winSpan, 0);
    POINT r2 = IsoPt(28, 24 + winSpan, 0), r3 = IsoPt(28, 26, 0);
    r0.y += 24; r1.y += 24; r2.y += 24; r3.y += 24;
    DWORD sunTint = (g.hr >= 20 || g.hr < 6) ? 0x6A96E8 : ((g.hr >= 17) ? 0xFFAE52 : 0xFFFCE6);
    // Iluminare aditiva usoara pe zona razei
    for (int y = r0.y; y <= r2.y; y++) {
        if (y < 24 || y >= 24 + VIEW_H) continue;
        for (int x = r3.x; x <= r1.x; x++) {
            if ((unsigned)x >= VIEW_W) continue;
            if (x > r0.x - 10 && x < r2.x + 10) {
                BlendPix(x, y, sunTint, 28);
            }
        }
    }

    // Covor persan / designer + saltea yoga
    POINT c0 = IsoPt(24, 24, 0), c1 = IsoPt(54, 24, 0), c2 = IsoPt(54, 42, 0), c3 = IsoPt(24, 42, 0);
    c0.y += 24; c1.y += 24; c2.y += 24; c3.y += 24;
    DrawQuadTextured(c0, c1, c2, c3, (g.jobLv >= 3) ? 0x8C2D41 : 0x556E85, ambFloor, 3);

    POINT m0 = IsoPt(28, 44, 0), m1 = IsoPt(52, 44, 0), m2 = IsoPt(52, 52, 0), m3 = IsoPt(28, 52, 0);
    m0.y += 24; m1.y += 24; m2.y += 24; m3.y += 24;
    DrawQuadTextured(m0, m1, m2, m3, 0x328CB8, ambFloor + 10, 0);
}

static void PaintBackFurniture(void) {
    // Frigider Smart Inox / Alb
    DWORD fCol = (g.boxLv == 1) ? 0xCFC4AB : ((g.boxLv == 2) ? 0xEEF2F8 : 0xB2C2D4);
    DrawIsoBox(4, 4, 0, 12 + g.boxLv * 2, 14, 24 + g.boxLv * 3, fCol, 0);
    DrawIsoBox(16 + g.boxLv * 2, 14, 10, 1, 2, 10, 0x455060, 0);

    // Blat bucatarie + chiuveta + vase murdare
    DrawIsoBox(19, 4, 0, 10, 12, 11, 0xDCE1E8, 2);
    if (g.dishesDirty) DrawIsoBox(21, 7, 11, 5, 5, 2, 0xF5F2D5, 0);

    // Comoda TV + Consola Next-Gen + Televizor 4K OLED
    int tvW = 12 + g.tvLv * 4;
    DrawIsoBox(31, 4, 0, 22, 10, 9, (g.tvLv >= 3) ? 0x2D313A : 0x735032, 1);
    DrawIsoBox(34, 11, 9, 6, 3, 2, 0xF2F6FF, 0);
    DrawIsoBox(32, 6, 11, tvW, 3, 11 + g.tvLv * 2, 0x181C24, 0);

    if (g.sim[0].task == TASK_GAME || g.sim[1].task == TASK_GAME) {
        DWORD scr = ((g.animTick % 4) < 2) ? 0x48CDFF : 0xFFAF40;
        POINT s0 = IsoPt(33, 9, 21 + g.tvLv * 2), s1 = IsoPt(31 + tvW, 9, 21 + g.tvLv * 2);
        POINT s2 = IsoPt(31 + tvW, 9, 12), s3 = IsoPt(33, 9, 12);
        s0.y += 24; s1.y += 24; s2.y += 24; s3.y += 24;
        DrawQuadTextured(s0, s1, s2, s3, scr, 300, 0);
    }

    // Pat Matrimonial / King cu perne pufoase si pilota
    DWORD bCol = (g.bedLv == 1) ? 0x4B73AF : ((g.bedLv == 2) ? 0x9B4169 : 0xC49B41);
    int bw = 18 + g.bedLv * 2;
    DrawIsoBox(55, 3, 0, bw, 3, 14 + g.bedLv * 2, (g.bedLv >= 3) ? 0xD7AF46 : 0x6E4B2D, 1);
    DrawIsoBox(55, 6, 0, bw, 24, 8, 0xECEFF5, 0);
    DrawIsoBox(55, g.bedMessy ? 17 : 13, 8, bw, g.bedMessy ? 13 : 17, 1, bCol, 3);
    DrawIsoBox(57, 7, 8, 7, 5, 2, 0xFAFCFF, 0);
    if (g.bedLv >= 2) DrawIsoBox(66, 7, 8, 7, 5, 2, 0xFAFCFF, 0);
}

static void PaintFrontFurniture(void) {
    // Cabina dus walk-in
    DrawIsoBox(4, 56, 0, 16, 16, 3, g.tubDirty ? 0xAFA890 : 0xDCE8F4, 2);
    DrawIsoBox(5, 57, 3, 2, 2, 24, 0xB4BEC8, 0);
    DrawIsoBox(7, 57, 25, 5, 2, 2, 0xC8D2DC, 0);
    if (g.sim[0].task == TASK_WASH || g.sim[1].task == TASK_WASH) {
        int dz = 22 - ((g.animTick % 4) * 5);
        DrawIsoBox(10, 62, dz, 2, 2, 3, 0x6ED7FF, 0);
    }

    // Toaleta moderna
    DrawIsoBox(28, 63, 0, 9, 10, 7, 0xEEF0F6, 0);
    DrawIsoBox(28, 69, 7, 9, 4, 7, 0xE1E4EC, 0);

    // Usa de intrare + pres designer
    DrawIsoBox(62, 60, 0, 14, 16, 1, (g.jobLv >= 3) ? 0xB93741 : 0x9B5F37, 0);
    DrawIsoBox(64, 76, 0, 12, 2, 27, (g.jobLv >= 3) ? 0x3C2A20 : 0x825532, 1);
}

// ============================================================================
// CULORI & RANDARE PERSONAJE 3D SCULPTATE (PENTHOUSE + CAS STUDIO)
// ============================================================================

static DWORD GetHairCol(int id) {
    DWORD c[4] = { 0x261B14, 0x5C3B22, 0xD8AF52, 0x8E2E20 };
    return c[id & 3];
}

static DWORD GetSkinCol(int id) {
    DWORD c[4] = { 0xF5C9A6, 0xE0AE84, 0xB6825B, 0x7A5036 };
    return c[id & 3];
}

static void GetOutfitColors(struct Person *p, DWORD *topC, DWORD *botC, DWORD *shoeC) {
    DWORD dayT[4] = { 0x2878D4, 0xD43C48, 0x34A070, 0xE8EAF0 };
    DWORD dayB[4] = { 0x283C68, 0x202630, 0xB69C74, 0x2E4A7C };
    DWORD undC[4] = { 0xEAEFF8, 0x242A34, 0xAC2A3E, 0x3470B8 };
    DWORD wrkT[4] = { 0x202834, 0xDCE0EA, 0x523470, 0x8E7048 };
    DWORD shsC[4] = { 0xEFF2F8, 0x20242B, 0x8E4826, 0xCC3434 };
    *shoeC = shsC[p->shoeCol & 3];
    if (p->fit == FIT_SLEEP) { *topC = GetSkinCol(p->skinCol); *botC = undC[p->undCol & 3]; }
    else if (p->fit == FIT_WORK) { *topC = wrkT[p->workCol & 3]; *botC = 0x1D222C; }
    else if (p->fit == FIT_APRON) { *topC = 0xF8FAFF; *botC = dayB[p->dayCol & 3]; }
    else if (p->fit == FIT_COZY) { *topC = 0x848FA4; *botC = 0x485262; }
    else { *topC = dayT[p->dayCol & 3]; *botC = dayB[p->dayCol & 3]; }
}

static void PaintPersonRealistic(int who) {
    struct Person *p = &g.sim[who];
    if (p->task == TASK_JOB || p->task == TASK_SHOP) return;

    POINT base = IsoPt(p->px, p->py, 0);
    base.y += 24;

    // Umbra realista de contact pe podea
    FillEllipseShadow(base.x, base.y + 1, 10, 5, 0x0A0E16, 125);

    DWORD topC, botC, shoeC;
    DWORD skin = GetSkinCol(p->skinCol);
    DWORD hair = GetHairCol(p->hairCol);
    GetOutfitColors(p, &topC, &botC, &shoeC);

    int swing = (p->walkPhase == 0) ? 0 : (((p->walkPhase % 4) < 2) ? 3 : -3);
    int bobY = (p->walkPhase == 0) ? 0 : ((p->walkPhase & 1) ? -1 : 0);
    int torsoW = 5 + p->buildLv;

    // Picioare & incaltaminte (anatomie articulata)
    int lx = base.x - 3, rx = base.x + 3;
    int hipY = base.y - 14 + bobY;
    int footLY = base.y - 1 + (swing > 0 ? -1 : 0);
    int footRY = base.y - 1 + (swing < 0 ? -1 : 0);

    if (p->fit == FIT_SLEEP) {
        // Coapse & gambe descoperite + boxeri
        FillCapsule(lx, hipY, lx - swing / 2, footLY - 1, 2, skin);
        FillCapsule(rx, hipY, rx + swing / 2, footRY - 1, 2, skin);
        FillCapsule(lx, hipY, lx, hipY + 4, 3, botC);
        FillCapsule(rx, hipY, rx, hipY + 4, 3, botC);
    } else {
        FillCapsule(lx, hipY, lx - swing / 2, footLY - 1, 2, botC);
        FillCapsule(rx, hipY, rx + swing / 2, footRY - 1, 2, botC);
    }
    FillSphere3D(lx - swing / 2, footLY, 3, 2, shoeC, -40, -60);
    FillSphere3D(rx + swing / 2, footRY, 3, 2, shoeC, -40, -60);

    // Trunchi V-taper sculptat
    int shY = hipY - 12;
    for (int y = shY; y <= hipY; y++) {
        int t = (y - shY) * 256 / 12;
        int w = torsoW - ((t * 2) >> 8);
        FillSphere3D(base.x, y, w, 2, topC, -50, -40);
    }

    // Brate articulate care se balanseaza natural
    DWORD armCol = (p->fit == FIT_SLEEP || p->fit == FIT_DAY) ? skin : topC;
    FillCapsule(base.x - torsoW - 1, shY + 1, base.x - torsoW - 2, hipY + 1 + swing, 2, armCol);
    FillCapsule(base.x + torsoW + 1, shY + 1, base.x + torsoW + 2, hipY + 1 - swing, 2, armCol);
    // Palme
    FillSphere3D(base.x - torsoW - 2, hipY + 2 + swing, 2, 2, skin, -40, -50);
    FillSphere3D(base.x + torsoW + 2, hipY + 2 - swing, 2, 2, skin, -40, -50);

    // Gat + Cap oval 3D + Par voluminos + Trasaturi faciale
    int headY = shY - 6;
    FillCapsule(base.x, shY - 2, base.x, shY + 1, 2, skin);
    FillSphere3D(base.x, headY, 5, 6, skin, -45, -55);
    FillSphere3D(base.x, headY - 3, 5, 4, hair, -45, -65);

    // Ochi expresivi
    PutPix(base.x - 2, headY, 0x181C24);
    PutPix(base.x + 2, headY, 0x181C24);

    // Plumbob 3D cu fatete luminate
    int pBob = ((g.animTick % 8) < 4) ? 1 : 0;
    int py = headY - 14 - pBob;
    int m = MoodScore();
    DWORD pCol = (who == 1) ? 0x38B8FF : ((m >= 60) ? 0x34E44E : 0xF0D028);
    for (int dy = -6; dy <= 6; dy++) {
        int hw = (6 - abs(dy)) * 4 / 6;
        for (int dx = -hw; dx <= hw; dx++) {
            int shade = (dx < 0) ? 295 : 205;
            if (dy > 0) shade -= 35;
            PutPix(base.x + dx, py + dy, ShadeRGB(pCol, shade));
        }
    }
}

static void RenderPenthouseViewport(void) {
    PaintPenthouse();
    PaintBackFurniture();

    // Sortare corecta pe adancime izometrica pentru cei 2 Simi si mobilierul din fata
    int first = ((g.sim[0].px + g.sim[0].py) <= (g.sim[1].px + g.sim[1].py)) ? 0 : 1;
    int second = 1 - first;

    if ((g.sim[first].px + g.sim[first].py) < 92) PaintPersonRealistic(first);
    if ((g.sim[second].px + g.sim[second].py) < 92) PaintPersonRealistic(second);

    PaintFrontFurniture();

    if ((g.sim[first].px + g.sim[first].py) >= 92) PaintPersonRealistic(first);
    if ((g.sim[second].px + g.sim[second].py) >= 92) PaintPersonRealistic(second);
}

// ============================================================================
// CREATE-A-SIM (CAS) PORTRET HIGH-DETAIL
// ============================================================================

static void DrawCasPortrait(void) {
    // Fundal studio fotografic cu vignette
    FillGradV(0, 24, 150, 212, 0x1E2E4A, 0x101828);
    FillEllipseShadow(75, 190, 48, 8, 0x080C14, 180);
    FillGradV(32, 186, 118, 196, 0x4A5E80, 0x28364C);

    struct Person *p = &g.sim[gCasWho];
    DWORD topC, botC, shoeC;
    DWORD skin = GetSkinCol(p->skinCol);
    DWORD hair = GetHairCol(p->hairCol);
    GetOutfitColors(p, &topC, &botC, &shoeC);

    int bw = 16 + p->buildLv * 4;

    // Picioare & pantofi detaliati
    int pantBot = (p->fit == FIT_SLEEP) ? 144 : 180;
    FillCapsule(67, 124, 66, 180, 6, skin);
    FillCapsule(83, 124, 84, 180, 6, skin);
    FillCapsule(67, 124, 66, pantBot, 7, botC);
    FillCapsule(83, 124, 84, pantBot, 7, botC);

    FillSphere3D(65, 183, 8, 5, shoeC, -40, -60);
    FillSphere3D(85, 183, 8, 5, shoeC, -40, -60);

    // Brate & maini sculptate
    DWORD armC = (p->fit == FIT_SLEEP || p->fit == FIT_DAY) ? skin : topC;
    FillCapsule(75 - bw - 3, 78, 75 - bw - 6, 124, 5, armC);
    FillCapsule(75 + bw + 3, 78, 75 + bw + 6, 124, 5, armC);
    FillSphere3D(75 - bw - 6, 127, 4, 5, skin, -40, -50);
    FillSphere3D(75 + bw + 6, 127, 4, 5, skin, -40, -50);

    // Torso muscular V-taper
    for (int y = 74; y <= 124; y++) {
        int t = ((y - 74) << 8) / 50;
        int w = bw - ((t * 5) >> 8);
        FillSphere3D(75, y, w, 4, topC, -50, -40);
    }
    if (p->fit == FIT_SLEEP) {
        // Definire pectorali & abdomen subtil
        FillEllipseShadow(69, 90, 5, 4, ShadeRGB(skin, 210), 70);
        FillEllipseShadow(81, 90, 5, 4, ShadeRGB(skin, 210), 70);
        FillEllipseShadow(75, 108, 4, 9, ShadeRGB(skin, 215), 55);
    }

    // Gat + Cap oval + Par + Ochi + Nas + Zambet
    FillCapsule(75, 65, 75, 75, 6, skin);
    FillSphere3D(75, 52, 13, 16, skin, -45, -55);
    FillSphere3D(75, 41, 14, 9, hair, -45, -65);
    FillSphere3D(64, 46, 4, 7, hair, -50, -50);
    FillSphere3D(86, 46, 4, 7, hair, -30, -50);

    // Sprancene, Ochi cu reflexie alba & Gura
    FillRectFast(66, 48, 72, 49, ShadeRGB(hair, 180));
    FillRectFast(78, 48, 84, 49, ShadeRGB(hair, 180));
    FillSphere3D(69, 51, 2, 2, 0x1A2230, -30, -30);
    FillSphere3D(81, 51, 2, 2, 0x1A2230, -30, -30);
    PutPix(68, 50, 0xFFFFFF);
    PutPix(80, 50, 0xFFFFFF);
    FillEllipseShadow(75, 55, 2, 3, ShadeRGB(skin, 205), 80); // Nas
    FillRectFast(71, 60, 79, 61, 0xB85656); // Buze
}

// ============================================================================
// INTERFATA WINDOWS 7 AERO GLASS (SKEUOMORPHIC)
// ============================================================================

static void DrawAeroButton(HDC hdc, int x, int y, int w, int h, DWORD baseCol, const wchar_t* txt) {
    DWORD top1 = ShadeRGB(baseCol, 315);
    DWORD top2 = ShadeRGB(baseCol, 265);
    DWORD bot1 = ShadeRGB(baseCol, 195);
    DWORD bot2 = ShadeRGB(baseCol, 240);
    int mid = y + (h / 2);

    FillGradV(x + 1, y + 1, x + w - 1, mid, top1, top2);
    FillGradV(x + 1, mid, x + w - 1, y + h - 1, bot1, bot2);

    // Contur lucios Aero Glass
    DWORD borderOuter = ShadeRGB(baseCol, 130);
    DWORD borderInner = ShadeRGB(baseCol, 340);
    for (int i = x; i < x + w; i++) {
        PutPix(i, y, borderOuter);
        PutPix(i, y + h - 1, borderOuter);
        if (i > x && i < x + w - 1) PutPix(i, y + 1, borderInner);
    }
    for (int j = y; j < y + h; j++) {
        PutPix(x, j, borderOuter);
        PutPix(x + w - 1, j, borderOuter);
    }

    SetBkMode(hdc, TRANSPARENT);
    RECT rShadow = { x + 1, y + 1, x + w + 1, y + h + 1 };
    SetTextColor(hdc, RGB(15, 20, 30));
    DrawText(hdc, txt, -1, &rShadow, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT rTxt = { x, y, x + w, y + h };
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, &rTxt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void DrawAeroBar(HDC hdc, int x, int y, int w, int h, int val, const wchar_t* lbl) {
    FillGradV(x, y, x + w, y + h, 0x1A202A, 0x2A3240);
    DWORD c = (val < 30) ? 0xDC3C3C : ((val < 60) ? 0xE6B428 : 0x34C454);
    int fw = ((w - 2) * val) / 100;
    if (fw > 0) {
        int mid = y + (h / 2);
        FillGradV(x + 1, y + 1, x + 1 + fw, mid, ShadeRGB(c, 310), ShadeRGB(c, 260));
        FillGradV(x + 1, mid, x + 1 + fw, y + h - 1, ShadeRGB(c, 195), ShadeRGB(c, 235));
    }
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(245, 248, 255));
    RECT tr = { x + 4, y - 1, x + w, y + h };
    DrawText(hdc, lbl, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void RenderAll(HDC targetDC) {
    // Bara superioara Aero Glass
    FillGradV(0, 0, WND_W, 12, 0x265496, 0x16386B);
    FillGradV(0, 12, WND_W, 24, 0x0E264D, 0x183A6E);

    WCHAR hdr[80];
    wsprintf(hdr, L"D%d %02d:%02d | $%d | %s", g.day, g.hr, g.min, g.cash, CareerTitle());
    SetBkMode(gFrameDC, TRANSPARENT);
    SetTextColor(gFrameDC, RGB(255, 255, 255));
    RECT hr = { 6, 2, 224, 22 };
    DrawText(gFrameDC, hdr, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawAeroButton(gFrameDC, 226, 2, 42, 20, g.soundOn ? 0x2A7E56 : 0x5A626E, g.soundOn ? L"SFX" : L"MUTE");
    DrawAeroButton(gFrameDC, 272, 2, 44, 20, 0xA82C2C, L"EXIT");

    if (gScreenMode == 2) {
        DrawCasPortrait();
        FillGradV(150, 24, WND_W, 212, 0x242E3E, 0x18202C);

        DrawAeroButton(gFrameDC, 156, 28, 76, 20, (gCasWho == 0) ? 0x348E5C : 0x42526C, L"EDIT: TU");
        DrawAeroButton(gFrameDC, 236, 28, 78, 20, (gCasWho == 1) ? 0x348E5C : 0x42526C, L"EDIT: LEO");

        DrawAeroButton(gFrameDC, 156, 52, 76, 20, 0x426498, L"Par");
        DrawAeroButton(gFrameDC, 236, 52, 78, 20, 0x426498, L"Ten");
        DrawAeroButton(gFrameDC, 156, 76, 76, 20, 0x426498, L"Fizic");
        DrawAeroButton(gFrameDC, 236, 76, 78, 20, 0x426498, L"Tinuta Zi");
        DrawAeroButton(gFrameDC, 156, 100, 76, 20, 0x426498, L"Lenjerie");
        DrawAeroButton(gFrameDC, 236, 100, 78, 20, 0x426498, L"Costum");
        DrawAeroButton(gFrameDC, 156, 124, 76, 20, 0x426498, L"Pantofi");
        DrawAeroButton(gFrameDC, 236, 124, 78, 20, 0x745698, L"Preview Fit");

        DrawAeroButton(gFrameDC, 156, 184, 158, 22, 0x2A8E54, L"SALVEAZA -> ACASA");
    } else {
        RenderPenthouseViewport();

        if (g.popTimer > 0) {
            SetBkMode(gFrameDC, TRANSPARENT);
            SetTextColor(gFrameDC, RGB((g.popCol >> 16) & 255, (g.popCol >> 8) & 255, g.popCol & 255));
            RECT pr = { g.popX - 45, g.popY + 14, g.popX + 45, g.popY + 34 };
            DrawText(gFrameDC, g.popText, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        FillGradV(216, 24, WND_W, 192, 0x26303E, 0x1A222C);

        if (gScreenMode == 0) {
            DrawAeroBar(gFrameDC, 221, 28, 94, 16, g.food, L"Foame");
            DrawAeroBar(gFrameDC, 221, 47, 94, 16, g.rest, L"Energie");
            DrawAeroBar(gFrameDC, 221, 66, 94, 16, g.joy, L"Distractie");
            DrawAeroBar(gFrameDC, 221, 85, 94, 16, g.chat, L"Social");
            DrawAeroBar(gFrameDC, 221, 104, 94, 16, g.clean, L"Igiena");
            DrawAeroBar(gFrameDC, 221, 123, 94, 16, g.wc, L"Toaleta");
            DrawAeroButton(gFrameDC, 221, 144, 94, 20, 0x70489E, L"CAS STUDIO");
            DrawAeroButton(gFrameDC, 221, 167, 94, 21, 0x2A8454, L"LUXURY SHOP");
        } else {
            WCHAR b1[28], b2[28], b3[28];
            wsprintf(b1, L"KingBed Lv%d", g.bedLv + 1);
            wsprintf(b2, L"Console Lv%d", g.tvLv + 1);
            wsprintf(b3, L"Fridge Lv%d", g.boxLv + 1);
            DrawAeroButton(gFrameDC, 221, 30, 94, 24, 0x426698, (g.bedLv < 3) ? b1 : L"KingBed MAX");
            DrawAeroButton(gFrameDC, 221, 58, 94, 24, 0x426698, (g.tvLv < 3) ? b2 : L"Console MAX");
            DrawAeroButton(gFrameDC, 221, 86, 94, 24, 0x426698, (g.boxLv < 3) ? b3 : L"Fridge MAX");
            DrawAeroButton(gFrameDC, 221, 114, 94, 24, 0x3E8A66, L"Provizii ($30)");
            DrawAeroButton(gFrameDC, 221, 164, 94, 22, 0x945E2C, L"INAPOI");
        }
    }

    // Bara inferioara status & actiuni rapide
    FillGradV(0, 192, WND_W, WND_H, 0x1C2430, 0x10161E);
    SetTextColor(gFrameDC, RGB(255, 232, 145));
    RECT mr = { 6, 194, 314, 212 };
    DrawText(gFrameDC, g.note, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawAeroButton(gFrameDC, 6, 214, 72, 22, 0x3A6CA4, L"Talk Leo");
    DrawAeroButton(gFrameDC, 84, 214, 72, 22, 0x3A8A62, L"Go Work");
    DrawAeroButton(gFrameDC, 162, 214, 72, 22, 0x705C9A, L"Train Duo");
    DrawAeroButton(gFrameDC, 240, 214, 74, 22, 0x824848, L"Clean All");

    BitBlt(targetDC, 0, 0, WND_W, WND_H, gFrameDC, 0, 0, SRCCOPY);
}

// ============================================================================
// CONTROL TACTIL (SCREEN-TO-ISO REAL)
// ============================================================================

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

    if (x >= 216 && y >= 24 && y <= 192) {
        if (gScreenMode == 0) {
            if (y >= 144 && y <= 164) { gScreenMode = 2; PlayTone(360, 520, 120); return; }
            if (y >= 167) { gScreenMode = 1; return; }
        } else {
            if (y >= 164) { gScreenMode = 0; return; }
            if (y >= 30 && y <= 54 && g.bedLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.bedLv++; wcscpy(g.note, L"Pat King upgrade complet!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 58 && y <= 82 && g.tvLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.tvLv++; wcscpy(g.note, L"TV 4K & Consola upgrade!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 86 && y <= 110 && g.boxLv < 3 && g.cash >= 100) {
                g.cash -= 100; g.boxLv++; wcscpy(g.note, L"Frigider Smart upgrade!"); PlayTone(440, 660, 180); SaveWorld();
            } else if (y >= 114 && y <= 138 && g.cash >= 30) {
                g.cash -= 30; SetSimTask(0, TASK_SHOP, 64, 62, L"Mergem dupa provizii!");
            }
            return;
        }
    }

    // Tap direct in Penthouse cu conversie izometrica exacta
    if (x < VIEW_W && y >= 24 && y < 192) {
        int wx, wy;
        ScreenToIso(x, y - 24, &wx, &wy);

        if (abs(wx - g.sim[1].px) <= 8 && abs(wy - g.sim[1].py) <= 8) {
            SetSimTask(0, TASK_TALK, g.sim[1].px - 4, g.sim[1].py, L"Vorbesti cu Leo!");
            SetSimTask(1, TASK_TALK, g.sim[1].px, g.sim[1].py, NULL);
        } else if (wx < 30 && wy < 24) {
            SetSimTask(0, TASK_COOK, 18, 22, L"Pun sortul si gatesc...");
        } else if (wx >= 30 && wx < 54 && wy < 24) {
            SetSimTask(0, TASK_GAME, 36, 24, L"Pornesc consola co-op...");
            SetSimTask(1, TASK_GAME, 46, 24, NULL);
        } else if (wx >= 54 && wy < 32) {
            SetSimTask(0, TASK_NAP, 54, 24, L"Ma schimb pentru somn...");
        } else if (wx < 24 && wy >= 48) {
            SetSimTask(0, TASK_WASH, 22, 56, L"Fac un dus fierbinte...");
        } else if (wx >= 24 && wx < 42 && wy >= 56) {
            SetSimTask(0, TASK_WC, 32, 54, L"Merg la toaleta...");
        } else if (wx >= 56 && wy >= 56) {
            SetSimTask(0, TASK_JOB, 58, 56, L"Plecam la job!");
        } else {
            SetSimTask(0, TASK_NONE, wx, wy, NULL);
        }
        return;
    }

    if (y >= 214) {
        if (x >= 6 && x <= 78) {
            SetSimTask(0, TASK_TALK, 38, 40, L"Povestim cu Leo!");
            SetSimTask(1, TASK_TALK, 44, 40, NULL);
        } else if (x >= 84 && x <= 156) {
            SetSimTask(0, TASK_JOB, 58, 56, L"Plecam la munca!");
        } else if (x >= 162 && x <= 234) {
            SetSimTask(0, TASK_TRAIN, 34, 44, L"Antrenament cu Leo!");
            SetSimTask(1, TASK_TRAIN, 46, 44, NULL);
        } else if (x >= 240 && x <= 314) {
            SetSimTask(0, TASK_CLEAN, 36, 36, L"Facem ordine luna!");
        }
    }
}

// ============================================================================
// WINDOW PROCEDURE & INITIALIZARE DIB PERSISTENT
// ============================================================================

static void InitFrameBuffer(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    BITMAPINFO bmi = { 0 };
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = WND_W;
    bmi.bmiHeader.biHeight = -WND_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    gFrameDC = CreateCompatibleDC(hdc);
    gFrameBmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&gFrame, NULL, 0);
    SelectObject(gFrameDC, gFrameBmp);
    ReleaseDC(hwnd, hdc);
}

static LRESULT CALLBACK AppWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        InitProceduralTextures();
        InitFrameBuffer(hwnd);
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
    } else if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RenderAll(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    } else if (msg == WM_DESTROY) {
        KillTimer(hwnd, TIMER_MAIN);
        if (gWaveOut) { waveOutReset(gWaveOut); waveOutClose(gWaveOut); gWaveOut = NULL; }
        if (gFrameDC) { DeleteDC(gFrameDC); gFrameDC = NULL; }
        if (gFrameBmp) { DeleteObject(gFrameBmp); gFrameBmp = NULL; }
        SaveWorld();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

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