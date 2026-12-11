/*
 * C710_Gemini_Sims.c
 * Mio C710 DigiWalker (320x240 RGB565) Isometric Life Simulator
 * Tuned for 26x48 character sprites (SPR_SIM) and 24x24 UI icons (SPR_UI).
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "game_assets.h"

#define SCREEN_W 320
#define SCREEN_H 240
#define MAX_QUEUE  4

#define RGB565(r, g, b) \
    ((uint16_t)(((((uint32_t)(r)) & 0xF8u) << 8) | \
                ((((uint32_t)(g)) & 0xFCu) << 3) | \
                ((((uint32_t)(b)) & 0xF8u) >> 3)))

typedef enum {
    ROOM_LIVING = 0,
    ROOM_KITCHEN,
    ROOM_BEDROOM,
    ROOM_BATHROOM,
    ROOM_COUNT
} RoomId;

typedef enum {
    TASK_NONE = 0,
    TASK_EAT,
    TASK_SHOWER,
    TASK_SLEEP,
    TASK_WORKOUT,
    TASK_SOCIALIZE,
    TASK_RELAX
} TaskType;

typedef enum {
    SCREEN_PLAY = 0,
    SCREEN_BUILD,
    SCREEN_CAS
} ScreenMode;

typedef struct {
    TaskType task;
    int iconIdx;
    int ticksRemaining;
} QueuedTask;

typedef struct {
    char name[24];
    char moodLabel[24];
    int x;
    int y;
    int outfitSlot;   /* 0..4 */
    int setVariant;   /* 0 or 1 */
    int hunger;       /* 0..100 */
    int energy;       /* 0..100 */
    int hygiene;      /* 0..100 */
    int fun;          /* 0..100 */
    int social;       /* 0..100 */
    TaskType task;
    int taskTicks;
    QueuedTask queue[MAX_QUEUE];
    int queueCount;
} SimEntity;

static uint16_t g_framebuf[SCREEN_W * SCREEN_H];
static BITMAPINFO g_bmi;
static HBITMAP g_dib = NULL;
static HDC g_memdc = NULL;
static void *g_dibBits = NULL;

static RoomId g_room = ROOM_LIVING;
static ScreenMode g_screen = SCREEN_PLAY;
static int g_activeSim = 0;
static int g_tick = 0;
static int g_selectedProp = 0;

static SimEntity g_sims[2] = {
    {
        "Alex", "Energized", 148, 122,
        3, 0,
        78, 84, 90, 82, 76,
        TASK_WORKOUT, 45,
        { { TASK_EAT, 5, 30 }, { TASK_SHOWER, 6, 25 } }, 2
    },
    {
        "Leo", "Inspired", 178, 134,
        0, 1,
        72, 76, 85, 88, 84,
        TASK_SOCIALIZE, 40,
        { { TASK_RELAX, 7, 35 } }, 1
    }
};

static int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void ClearScreen565(uint16_t col) {
    int total = SCREEN_W * SCREEN_H;
    for (int i = 0; i < total; i++) {
        g_framebuf[i] = col;
    }
}

static void FillRect565(int x0, int y0, int x1, int y1, uint16_t col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    for (int y = y0; y < y1; y++) {
        uint16_t *row = &g_framebuf[y * SCREEN_W];
        for (int x = x0; x < x1; x++) {
            row[x] = col;
        }
    }
}

static void DrawRectOutline565(int x0, int y0, int x1, int y1, uint16_t col) {
    if (x1 <= x0 || y1 <= y0) return;
    FillRect565(x0, y0, x1, y0 + 1, col);
    FillRect565(x0, y1 - 1, x1, y1, col);
    FillRect565(x0, y0, x0 + 1, y1, col);
    FillRect565(x1 - 1, y0, x1, y1, col);
}

static uint16_t Blend565(uint16_t dst, uint16_t src, int alpha_0_255) {
    if (alpha_0_255 <= 0) return dst;
    if (alpha_0_255 >= 255) return src;

    uint32_t inv = 256u - (uint32_t)alpha_0_255;
    uint32_t a = (uint32_t)alpha_0_255;

    uint32_t dr = (dst >> 11) & 0x1Fu;
    uint32_t dg = (dst >> 5) & 0x3Fu;
    uint32_t db = dst & 0x1Fu;

    uint32_t sr = (src >> 11) & 0x1Fu;
    uint32_t sg = (src >> 5) & 0x3Fu;
    uint32_t sb = src & 0x1Fu;

    uint32_t rr = (sr * a + dr * inv) >> 8;
    uint32_t rg = (sg * a + dg * inv) >> 8;
    uint32_t rb = (sb * a + db * inv) >> 8;

    return (uint16_t)((rr << 11) | (rg << 5) | rb);
}

static void DrawFrostedPanel(int x0, int y0, int x1, int y1, uint16_t tint, int alpha, uint16_t border) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    for (int y = y0; y < y1; y++) {
        uint16_t *row = &g_framebuf[y * SCREEN_W];
        for (int x = x0; x < x1; x++) {
            row[x] = Blend565(row[x], tint, alpha);
        }
    }
    DrawRectOutline565(x0, y0, x1, y1, border);
}

static void BlitSprite565(const uint16_t *spr, int sw, int sh, int dx, int dy, int flipX, int scale2x) {
    int outW = scale2x ? (sw * 2) : sw;
    int outH = scale2x ? (sh * 2) : sh;

    for (int oy = 0; oy < outH; oy++) {
        int py = dy + oy;
        if (py < 0 || py >= SCREEN_H) continue;
        int sy = scale2x ? (oy / 2) : oy;
        const uint16_t *srow = &spr[sy * sw];
        uint16_t *drow = &g_framebuf[py * SCREEN_W];

        for (int ox = 0; ox < outW; ox++) {
            int px = dx + ox;
            if (px < 0 || px >= SCREEN_W) continue;
            int rawX = scale2x ? (ox / 2) : ox;
            int sx = flipX ? (sw - 1 - rawX) : rawX;
            uint16_t c = srow[sx];
            if (c != ASSET_TRANSPARENT_565) {
                drow[px] = c;
            }
        }
    }
}

static void DrawNeedBar(int x, int y, int w, int h, int val, uint16_t fillCol) {
    val = ClampInt(val, 0, 100);
    FillRect565(x, y, x + w, y + h, RGB565(18, 22, 30));
    int fw = (w * val) / 100;
    if (fw > 0) {
        FillRect565(x, y, x + fw, y + h, fillCol);
    }
    DrawRectOutline565(x, y, x + w, y + h, RGB565(74, 92, 118));
}

static int SimSpriteIndex(const SimEntity *s) {
    int base = (s->setVariant * SPR_SIM_PER_SET) + ClampInt(s->outfitSlot, 0, 4);
    return ClampInt(base, 0, SPR_SIM_COUNT - 1);
}

static int TaskIconIndex(TaskType t) {
    switch (t) {
        case TASK_EAT:       return 5;
        case TASK_SHOWER:    return 6;
        case TASK_SLEEP:     return 6;
        case TASK_WORKOUT:   return 2;
        case TASK_SOCIALIZE: return 8;
        case TASK_RELAX:     return 7;
        default:             return 0;
    }
}

static void RenderRoomBackdrop(void) {
    /* Soft room wall & floor stage */
    FillRect565(0, 0, SCREEN_W, 180, RGB565(26, 32, 46));
    FillRect565(0, 26, SCREEN_W, 116, RGB565(36, 44, 62));

    int floorIdx = ClampInt((int)g_room, 0, SPR_FLOOR_PER_SET - 1);
    for (int ty = 0; ty < 4; ty++) {
        for (int tx = 0; tx < 7; tx++) {
            int fx = 28 + tx * (SPR_FLOOR_W - 4) - (ty % 2) * (SPR_FLOOR_W / 2);
            int fy = 104 + ty * (SPR_FLOOR_H / 2);
            BlitSprite565(SPR_FLOOR_DATA[floorIdx], SPR_FLOOR_W, SPR_FLOOR_H, fx, fy, 0, 0);
        }
    }

    if (g_room == ROOM_LIVING) {
        BlitSprite565(SPR_LIVING_DATA[0], SPR_LIVING_W, SPR_LIVING_H, 74, 94, 0, 0);
        BlitSprite565(SPR_LIVING_DATA[2], SPR_LIVING_W, SPR_LIVING_H, 198, 96, 0, 0);
    } else if (g_room == ROOM_KITCHEN) {
        BlitSprite565(SPR_KITCHEN_DATA[0], SPR_KITCHEN_W, SPR_KITCHEN_H, 76, 90, 0, 0);
        BlitSprite565(SPR_KITCHEN_DATA[3], SPR_KITCHEN_W, SPR_KITCHEN_H, 196, 92, 0, 0);
    } else if (g_room == ROOM_BEDROOM) {
        BlitSprite565(SPR_BED_DATA[0], SPR_BED_W, SPR_BED_H, 126, 94, 0, 0);
    } else {
        BlitSprite565(SPR_BATH_DATA[0], SPR_BATH_W, SPR_BATH_H, 86, 92, 0, 0);
        BlitSprite565(SPR_BATH_DATA[2], SPR_BATH_W, SPR_BATH_H, 194, 92, 0, 0);
    }
}

static void StepSimulation(void) {
    g_tick++;
    for (int i = 0; i < 2; i++) {
        SimEntity *s = &g_sims[i];
        if (s->task == TASK_NONE && s->queueCount > 0) {
            s->task = s->queue[0].task;
            s->taskTicks = s->queue[0].ticksRemaining;
            for (int q = 1; q < s->queueCount; q++) {
                s->queue[q - 1] = s->queue[q];
            }
            s->queueCount--;
        }

        if (s->task != TASK_NONE) {
            if (s->taskTicks > 0) s->taskTicks--;
            if (s->taskTicks == 0) {
                s->task = TASK_NONE;
            }
        }

        if ((g_tick % 12) == 0) {
            int bob = ((g_tick / 12) % 2 == 0) ? -1 : 1;
            s->x = ClampInt(s->x + ((i == 0) ? bob : -bob), 64, 240);
            s->hunger = ClampInt(s->hunger - 1, 0, 100);
            s->fun = ClampInt(s->fun - 1, 0, 100);
        }
    }
}

static void RenderSims4HUD(void) {
    /* Top mode & room strip */
    DrawFrostedPanel(6, 4, 314, 22, RGB565(18, 24, 36), 200, RGB565(82, 108, 144));

    /* Bottom-left Sim portrait card (26x48 sprite + 24x24 mood badge) */
    DrawFrostedPanel(4, 178, 114, 236, RGB565(16, 22, 34), 210, RGB565(92, 122, 160));
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, 1)];
    int sprIdx = SimSpriteIndex(active);
    /* Shifted +2px left/down margin so 26x48 sprite clears borders cleanly */
    BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, 6, 182, 0, 0);

    /* Mood icon (24x24) sits at top-right of portrait card */
    int moodIdx = g_tick % SPR_UI_COUNT;
    BlitSprite565(SPR_UI_DATA[moodIdx], SPR_UI_W, SPR_UI_H, 86, 181, 0, 0);

    /* Need bars start at x=35 to leave clean breathing room beside 26px portrait */
    DrawNeedBar(35, 186, 46, 5, active->hunger,  RGB565(72, 214, 104));
    DrawNeedBar(35, 195, 46, 5, active->energy,  RGB565(76, 168, 245));
    DrawNeedBar(35, 204, 46, 5, active->hygiene, RGB565(64, 212, 210));
    DrawNeedBar(35, 213, 74, 5, active->fun,     RGB565(244, 196, 66));
    DrawNeedBar(35, 222, 74, 5, active->social,  RGB565(228, 112, 184));

    /* Bottom-center action queue panel sized for 24x24 SPR_UI icons */
    DrawFrostedPanel(118, 192, 206, 236, RGB565(20, 28, 42), 190, RGB565(92, 118, 152));
    if (active->task != TASK_NONE) {
        BlitSprite565(SPR_UI_DATA[TaskIconIndex(active->task)], SPR_UI_W, SPR_UI_H, 121, 195, 0, 0);
    }
    for (int q = 0; q < active->queueCount && q < 2; q++) {
        BlitSprite565(SPR_UI_DATA[active->queue[q].iconIdx], SPR_UI_W, SPR_UI_H,
            148 + q * 27, 195, 0, 0);
    }

    /* Bottom-right quick action / room selector */
    DrawFrostedPanel(210, 184, 316, 236, RGB565(18, 25, 38), 200, RGB565(88, 114, 148));
    FillRect565(216, 192, 310, 204, RGB565(56, 124, 204));
    FillRect565(216, 208, 310, 220, RGB565(46, 148, 112));
    FillRect565(216, 224, 310, 232, RGB565(168, 116, 48));
}

static void RenderOverlayScreens(void) {
    if (g_screen == SCREEN_CAS) {
        DrawFrostedPanel(24, 32, 296, 176, RGB565(16, 20, 30), 220, RGB565(120, 154, 198));
        SimEntity *s = &g_sims[ClampInt(g_activeSim, 0, 1)];
        int sprIdx = SimSpriteIndex(s);
        /* 26x48 sprite scaled 2x -> 52x96 inside CAS studio frame */
        BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, 48, 66, 0, 1);

        for (int slot = 0; slot < 5; slot++) {
            int bx = 124 + slot * 31;
            int by = 78;
            uint16_t border = (slot == s->outfitSlot) ? RGB565(250, 214, 82) : RGB565(84, 106, 136);
            FillRect565(bx, by, bx + 26, by + 26, RGB565(34, 44, 62));
            DrawRectOutline565(bx, by, bx + 26, by + 26, border);
        }
    } else if (g_screen == SCREEN_BUILD) {
        DrawFrostedPanel(24, 32, 296, 176, RGB565(16, 20, 30), 220, RGB565(120, 154, 198));
        for (int i = 0; i < 6; i++) {
            int bx = 40 + (i % 3) * 82;
            int by = 48 + (i / 3) * 56;
            uint16_t border = (i == g_selectedProp) ? RGB565(82, 228, 148) : RGB565(78, 98, 128);
            FillRect565(bx, by, bx + 68, by + 46, RGB565(32, 40, 56));
            DrawRectOutline565(bx, by, bx + 68, by + 46, border);
            BlitSprite565(SPR_LIVING_DATA[i % SPR_LIVING_COUNT], SPR_LIVING_W, SPR_LIVING_H, bx + 14, by + 3, 0, 0);
        }
    }
}

static void RenderFrame(void) {
    ClearScreen565(RGB565(14, 18, 28));
    RenderRoomBackdrop();

    for (int i = 0; i < 2; i++) {
        const SimEntity *s = &g_sims[i];
        int sprIdx = SimSpriteIndex(s);
        int drawX = s->x - (SPR_SIM_W / 2);
        int drawY = s->y - SPR_SIM_H;
        BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, drawX, drawY, (i == 1), 0);
    }

    RenderSims4HUD();
    RenderOverlayScreens();
}

static void HandleKeyDown(WPARAM vk) {
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, 1)];
    switch (vk) {
        case VK_TAB:
            g_activeSim = (g_activeSim + 1) % 2;
            break;
        case 'R':
            g_room = (RoomId)((g_room + 1) % ROOM_COUNT);
            break;
        case 'C':
            g_screen = (g_screen == SCREEN_CAS) ? SCREEN_PLAY : SCREEN_CAS;
            break;
        case 'B':
            g_screen = (g_screen == SCREEN_BUILD) ? SCREEN_PLAY : SCREEN_BUILD;
            break;
        case VK_LEFT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 4) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 5) % 6;
            } else {
                active->x = ClampInt(active->x - 6, 48, 272);
            }
            break;
        case VK_RIGHT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 1) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 1) % 6;
            } else {
                active->x = ClampInt(active->x + 6, 48, 272);
            }
            break;
        case VK_UP:
            active->y = ClampInt(active->y - 6, 106, 174);
            break;
        case VK_DOWN:
            active->y = ClampInt(active->y + 6, 106, 174);
            break;
        default:
            break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            memset(&g_bmi, 0, sizeof(g_bmi));
            g_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            g_bmi.bmiHeader.biWidth = SCREEN_W;
            g_bmi.bmiHeader.biHeight = -SCREEN_H; /* Top-down DIB */
            g_bmi.bmiHeader.biPlanes = 1;
            g_bmi.bmiHeader.biBitCount = 16;
            g_bmi.bmiHeader.biCompression = BI_RGB;

            HDC hdc = GetDC(hwnd);
            g_memdc = CreateCompatibleDC(hdc);
            g_dib = CreateDIBSection(hdc, &g_bmi, DIB_RGB_COLORS, &g_dibBits, NULL, 0);
            if (g_dib && g_memdc) {
                SelectObject(g_memdc, g_dib);
            }
            ReleaseDC(hwnd, hdc);
            SetTimer(hwnd, 1, 50, NULL);
            return 0;
        }
        case WM_TIMER:
            StepSimulation();
            RenderFrame();
            if (g_dibBits) {
                memcpy(g_dibBits, g_framebuf, sizeof(g_framebuf));
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_memdc) {
                BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memdc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_KEYDOWN:
            HandleKeyDown(wParam);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            if (g_dib) DeleteObject(g_dib);
            if (g_memdc) DeleteDC(g_memdc);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    const char *clsName = "C710GeminiSimsClass";
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = clsName;

    if (!RegisterClassA(&wc)) {
        return 1;
    }

    HWND hwnd = CreateWindowExA(
        0, clsName, "C710 Gemini Sims",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, SCREEN_W + 16, SCREEN_H + 39,
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}