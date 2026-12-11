/*
 * C710_Gemini_Sims.c
 * Mio C710 DigiWalker (320x240 RGB565, ARM920T, Windows CE .NET 4.2)
 * Dual-Set (_1 / _2) 4-Roommate Isometric Life Simulator
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "game_assets.h"

#ifndef BI_RGB
#define BI_RGB 0L
#endif

#ifndef DIB_RGB_COLORS
#define DIB_RGB_COLORS 0
#endif

#ifndef SRCCOPY
#define SRCCOPY 0x00CC0020L
#endif

#ifndef WS_POPUP
#define WS_POPUP 0x80000000L
#endif

#ifndef WS_VISIBLE
#define WS_VISIBLE 0x10000000L
#endif

#define SCREEN_W      320
#define SCREEN_H      240
#define SIM_COUNT     4
#define MAX_QUEUE     4
#define ROOM_PROPS    6
#define FIX16_SHIFT   16
#define FIX16_ONE     (1 << FIX16_SHIFT)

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
    MOOD_HAPPY = 0,
    MOOD_INSPIRED,
    MOOD_ENERGIZED,
    MOOD_UNCOMFORTABLE,
    MOOD_TENSE,
    MOOD_COUNT
} MoodId;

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
    int spriteIdx;
    int x;
    int y;
    int flipX;
} RoomProp;

typedef struct {
    wchar_t name[24];
    int x16;           /* 16.16 fixed-point X */
    int y16;           /* 16.16 fixed-point Y */
    int targetX16;     /* 16.16 fixed-point destination X */
    int targetY16;     /* 16.16 fixed-point destination Y */
    int roomId;        /* RoomId */
    int baseSlot;      /* 0 or 5 within sheet set */
    int outfitSlot;    /* 0 Casual, 1 Formal, 2 Sleepwear, 3 Athletic, 4 Swimwear */
    int setVariant;    /* 0 (_1) or 1 (_2) */
    int portraitBase;  /* Base index in SPR_UI_DATA[9..16] */
    int portraitSpan;  /* Number of portrait variants (3, 3, 1, 1) */
    int hunger;        /* 0..100 */
    int energy;        /* 0..100 */
    int hygiene;       /* 0..100 */
    int fun;           /* 0..100 */
    int social;        /* 0..100 */
    MoodId mood;       /* 0..4 -> SPR_UI_DATA[0..4] */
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
static int g_camShake16 = 0;

/* Uses both _1 (0..8) and _2 (9..17) sets across all 4 rooms */
static RoomProp g_roomProps[ROOM_COUNT][ROOM_PROPS] = {
    /* ROOM_LIVING: _1 sofa/TV/lamp + _2 lounge/media/decor */
    {
        { 0,  68,  96, 0 },
        { 2, 186,  98, 0 },
        { 8, 254,  92, 0 },
        { 9, 124, 128, 0 },
        { 11, 224, 134, 1 },
        { 14,  48, 136, 0 }
    },
    /* ROOM_KITCHEN: _1 fridge/counter/stove + _2 island/dining/appliances */
    {
        { 0,  64,  92, 0 },
        { 3, 152,  94, 0 },
        { 1, 232,  94, 0 },
        { 9, 108, 132, 0 },
        { 12, 204, 132, 0 },
        { 15, 266, 128, 0 }
    },
    /* ROOM_BEDROOM: _1 bed/nightstand/lamp + _2 king suite/wardrobe/rug */
    {
        { 0, 118,  96, 0 },
        { 2,  66,  98, 0 },
        { 10, 214,  96, 0 },
        { 9, 174, 136, 0 },
        { 13,  56, 136, 0 },
        { 16, 256, 134, 0 }
    },
    /* ROOM_BATHROOM: _1 tub/vanity/mirror + _2 rain shower/double sink/spa */
    {
        { 0,  72,  94, 0 },
        { 3, 168,  94, 0 },
        { 1, 244,  94, 0 },
        { 9, 118, 134, 0 },
        { 12, 212, 134, 0 },
        { 14,  52, 134, 0 }
    }
};

/* 4 European white Caucasian male roommates */
static SimEntity g_sims[SIM_COUNT] = {
    {
        L"Alex",
        116 << FIX16_SHIFT, 128 << FIX16_SHIFT,
        116 << FIX16_SHIFT, 128 << FIX16_SHIFT,
        ROOM_LIVING,
        0, 3, 0,   /* Guy 1: Alex (Mediterranean) -> setVariant=0, baseSlot=0, portraits 9..11 */
        9, 3,
        78, 84, 90, 82, 76,
        MOOD_ENERGIZED,
        TASK_WORKOUT, 45,
        { { TASK_EAT, 5, 30 }, { TASK_SHOWER, 6, 25 } }, 2
    },
    {
        L"Leo",
        164 << FIX16_SHIFT, 132 << FIX16_SHIFT,
        164 << FIX16_SHIFT, 132 << FIX16_SHIFT,
        ROOM_LIVING,
        5, 0, 0,   /* Guy 2: Leo (Platinum-blonde) -> setVariant=0, baseSlot=5, portraits 12..14 */
        12, 3,
        72, 76, 85, 88, 84,
        MOOD_INSPIRED,
        TASK_SOCIALIZE, 40,
        { { TASK_RELAX, 7, 35 } }, 1
    },
    {
        L"Liam",
        212 << FIX16_SHIFT, 126 << FIX16_SHIFT,
        212 << FIX16_SHIFT, 126 << FIX16_SHIFT,
        ROOM_LIVING,
        0, 0, 1,   /* Guy 3: Liam (Scandinavian) -> setVariant=1, baseSlot=0, portrait 15 */
        15, 1,
        82, 80, 88, 79, 86,
        MOOD_HAPPY,
        TASK_RELAX, 38,
        { { TASK_WORKOUT, 2, 35 } }, 1
    },
    {
        L"Ryan",
        140 << FIX16_SHIFT, 150 << FIX16_SHIFT,
        140 << FIX16_SHIFT, 150 << FIX16_SHIFT,
        ROOM_LIVING,
        5, 2, 1,   /* Guy 4: Ryan (Celtic) -> setVariant=1, baseSlot=5, portrait 16 */
        16, 1,
        66, 62, 74, 77, 73,
        MOOD_UNCOMFORTABLE,
        TASK_SLEEP, 50,
        { { TASK_EAT, 5, 30 } }, 1
    }
};

static int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int Fix16ToInt(int v16) {
    return v16 >> FIX16_SHIFT;
}

static void ClearScreen565(uint16_t col) {
    uint32_t pair = ((uint32_t)col << 16) | (uint32_t)col;
    uint32_t *dst32 = (uint32_t *)g_framebuf;
    int pairs = (SCREEN_W * SCREEN_H) / 2;
    for (int i = 0; i < pairs; i++) {
        dst32[i] = pair;
    }
}

static void FillRect565(int x0, int y0, int x1, int y1, uint16_t col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x1 <= x0 || y1 <= y0) return;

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
        int sy = scale2x ? (oy >> 1) : oy;
        const uint16_t *srow = &spr[sy * sw];
        uint16_t *drow = &g_framebuf[py * SCREEN_W];

        for (int ox = 0; ox < outW; ox++) {
            int px = dx + ox;
            if (px < 0 || px >= SCREEN_W) continue;
            int rawX = scale2x ? (ox >> 1) : ox;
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
    int maxSlotInSet = SPR_SIM_PER_SET - 1 - s->baseSlot;
    if (maxSlotInSet < 0) maxSlotInSet = 0;
    int slot = ClampInt(s->outfitSlot, 0, maxSlotInSet);
    int idx = (s->setVariant * SPR_SIM_PER_SET) + s->baseSlot + slot;
    return ClampInt(idx, 0, SPR_SIM_COUNT - 1);
}

static int SimPortraitIndex(const SimEntity *s) {
    int moodOffset = 0;
    if (s->portraitSpan >= 3) {
        if (s->mood == MOOD_INSPIRED || s->mood == MOOD_ENERGIZED) {
            moodOffset = 1;
        } else if (s->mood == MOOD_UNCOMFORTABLE || s->mood == MOOD_TENSE) {
            moodOffset = 2;
        }
    }
    int idx = s->portraitBase + moodOffset;
    return ClampInt(idx, 9, SPR_UI_COUNT - 1);
}

static int SimPlumbobIndex(const SimEntity *s) {
    return ClampInt((int)s->mood, 0, 4);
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

static void ApplyOutfitForTask(SimEntity *s, TaskType t) {
    switch (t) {
        case TASK_SLEEP:
            s->outfitSlot = 2; /* Sleepwear */
            break;
        case TASK_WORKOUT:
            s->outfitSlot = 3; /* Athletic */
            break;
        case TASK_SHOWER:
            s->outfitSlot = 4; /* Swimwear / bath ready */
            break;
        case TASK_SOCIALIZE:
            s->outfitSlot = 1; /* Formal / sharp social */
            break;
        case TASK_EAT:
        case TASK_RELAX:
        case TASK_NONE:
        default:
            s->outfitSlot = 0; /* Casual */
            break;
    }
}

static void EvaluateMood(SimEntity *s) {
    int minNeed = s->hunger;
    if (s->energy < minNeed) minNeed = s->energy;
    if (s->hygiene < minNeed) minNeed = s->hygiene;
    if (s->fun < minNeed) minNeed = s->fun;
    if (s->social < minNeed) minNeed = s->social;

    if (minNeed < 25) {
        s->mood = MOOD_TENSE;
    } else if (minNeed < 45) {
        s->mood = MOOD_UNCOMFORTABLE;
    } else if (s->task == TASK_WORKOUT || s->energy >= 85) {
        s->mood = MOOD_ENERGIZED;
    } else if (s->task == TASK_SOCIALIZE || s->fun >= 85) {
        s->mood = MOOD_INSPIRED;
    } else {
        s->mood = MOOD_HAPPY;
    }
}

static void QueueOrStartTask(SimEntity *s, TaskType t, int ticks) {
    if (s->task == TASK_NONE) {
        s->task = t;
        s->taskTicks = ticks;
        ApplyOutfitForTask(s, t);
    } else if (s->queueCount < MAX_QUEUE) {
        s->queue[s->queueCount].task = t;
        s->queue[s->queueCount].iconIdx = TaskIconIndex(t);
        s->queue[s->queueCount].ticksRemaining = ticks;
        s->queueCount++;
    }
}

static void RenderRoomBackdrop(void) {
    /* Rich architectural wall & dual-set (_1 + _2) floor stage */
    FillRect565(0, 0, SCREEN_W, 180, RGB565(24, 30, 44));
    FillRect565(0, 26, SCREEN_W, 114, RGB565(34, 42, 60));

    int baseFloor = ClampInt((int)g_room, 0, SPR_FLOOR_PER_SET - 1);
    int altFloor = ClampInt(baseFloor + SPR_FLOOR_PER_SET, 0, SPR_FLOOR_COUNT - 1);

    for (int ty = 0; ty < 4; ty++) {
        for (int tx = 0; tx < 7; tx++) {
            int fx = 28 + tx * (SPR_FLOOR_W - 4) - (ty & 1) * (SPR_FLOOR_W / 2);
            int fy = 104 + ty * (SPR_FLOOR_H / 2);
            int useAlt = ((tx + ty) % 3 == 2) ? 1 : 0;
            int fIdx = useAlt ? altFloor : baseFloor;
            BlitSprite565(SPR_FLOOR_DATA[fIdx], SPR_FLOOR_W, SPR_FLOOR_H, fx, fy, 0, 0);
        }
    }

    const RoomProp *props = g_roomProps[g_room];
    for (int i = 0; i < ROOM_PROPS; i++) {
        int sIdx = ClampInt(props[i].spriteIdx, 0, 17);
        int px = props[i].x;
        int py = props[i].y;
        int fx = props[i].flipX;

        if (g_room == ROOM_LIVING) {
            BlitSprite565(SPR_LIVING_DATA[sIdx], SPR_LIVING_W, SPR_LIVING_H, px, py, fx, 0);
        } else if (g_room == ROOM_KITCHEN) {
            BlitSprite565(SPR_KITCHEN_DATA[sIdx], SPR_KITCHEN_W, SPR_KITCHEN_H, px, py, fx, 0);
        } else if (g_room == ROOM_BEDROOM) {
            BlitSprite565(SPR_BED_DATA[sIdx], SPR_BED_W, SPR_BED_H, px, py, fx, 0);
        } else {
            BlitSprite565(SPR_BATH_DATA[sIdx], SPR_BATH_W, SPR_BATH_H, px, py, fx, 0);
        }
    }
}

static void StepSimulation(void) {
    g_tick++;
    if (g_camShake16 > 0) {
        g_camShake16 = (g_camShake16 * 3) >> 2;
        if (g_camShake16 < (1 << 12)) g_camShake16 = 0;
    }

    for (int i = 0; i < SIM_COUNT; i++) {
        SimEntity *s = &g_sims[i];

        if (s->task == TASK_NONE && s->queueCount > 0) {
            s->task = s->queue[0].task;
            s->taskTicks = s->queue[0].ticksRemaining;
            for (int q = 1; q < s->queueCount; q++) {
                s->queue[q - 1] = s->queue[q];
            }
            s->queueCount--;
            ApplyOutfitForTask(s, s->task);
        }

        if (s->task != TASK_NONE) {
            ApplyOutfitForTask(s, s->task);
            if (s->taskTicks > 0) s->taskTicks--;
            if (s->taskTicks == 0) {
                if (s->task == TASK_EAT) s->hunger = ClampInt(s->hunger + 28, 0, 100);
                if (s->task == TASK_SLEEP) s->energy = ClampInt(s->energy + 32, 0, 100);
                if (s->task == TASK_SHOWER) s->hygiene = ClampInt(s->hygiene + 34, 0, 100);
                if (s->task == TASK_WORKOUT) {
                    s->fun = ClampInt(s->fun + 18, 0, 100);
                    s->energy = ClampInt(s->energy - 12, 0, 100);
                }
                if (s->task == TASK_SOCIALIZE) s->social = ClampInt(s->social + 26, 0, 100);
                if (s->task == TASK_RELAX) s->fun = ClampInt(s->fun + 22, 0, 100);
                s->task = TASK_NONE;
                ApplyOutfitForTask(s, TASK_NONE);
            }
        }

        /* 16.16 fixed-point smooth steering toward target position */
        int dx16 = s->targetX16 - s->x16;
        int dy16 = s->targetY16 - s->y16;
        if (dx16 != 0) {
            int stepX = dx16 >> 3;
            if (stepX == 0) stepX = (dx16 > 0) ? (1 << 13) : -(1 << 13);
            s->x16 += stepX;
        }
        if (dy16 != 0) {
            int stepY = dy16 >> 3;
            if (stepY == 0) stepY = (dy16 > 0) ? (1 << 13) : -(1 << 13);
            s->y16 += stepY;
        }

        if ((g_tick % 18) == 0) {
            int phase = ((g_tick / 18) + i) & 3;
            int ox = (phase == 1) ? (6 << FIX16_SHIFT) : ((phase == 3) ? (-6 << FIX16_SHIFT) : 0);
            int oy = (phase == 2) ? (4 << FIX16_SHIFT) : 0;
            int baseAnchorX = (88 + i * 46) << FIX16_SHIFT;
            int baseAnchorY = (124 + (i & 1) * 14) << FIX16_SHIFT;
            s->targetX16 = ClampInt(baseAnchorX + ox, 52 << FIX16_SHIFT, 268 << FIX16_SHIFT);
            s->targetY16 = ClampInt(baseAnchorY + oy, 108 << FIX16_SHIFT, 170 << FIX16_SHIFT);

            s->hunger = ClampInt(s->hunger - 1, 0, 100);
            s->energy = ClampInt(s->energy - 1, 0, 100);
            s->hygiene = ClampInt(s->hygiene - 1, 0, 100);
            s->fun = ClampInt(s->fun - 1, 0, 100);
            s->social = ClampInt(s->social - 1, 0, 100);
        }

        EvaluateMood(s);
    }
}

static void RenderSims4HUD(void) {
    /* Top mode, roommate & room strip */
    DrawFrostedPanel(6, 4, 314, 22, RGB565(18, 24, 36), 200, RGB565(82, 108, 144));

    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);
    SimEntity *active = &g_sims[activeIdx];

    /* 4 Roommate selector chips along top bar */
    for (int i = 0; i < SIM_COUNT; i++) {
        int cx = 14 + i * 44;
        uint16_t chipCol = (i == activeIdx) ? RGB565(64, 148, 224) : RGB565(34, 44, 62);
        FillRect565(cx, 8, cx + 38, 18, chipCol);
        DrawRectOutline565(cx, 8, cx + 38, 18, RGB565(120, 152, 192));
    }

    /* Bottom-left HUD card: 24x24 close-up portrait (indices 9..16) + steady 24x24 Plumbob (0..4) */
    DrawFrostedPanel(4, 178, 114, 236, RGB565(16, 22, 34), 210, RGB565(92, 122, 160));
    int portraitIdx = SimPortraitIndex(active);
    int plumbobIdx = SimPlumbobIndex(active);

    FillRect565(7, 193, 33, 219, RGB565(28, 36, 52));
    DrawRectOutline565(7, 193, 33, 219, RGB565(132, 164, 206));
    BlitSprite565(SPR_UI_DATA[portraitIdx], SPR_UI_W, SPR_UI_H, 8, 194, 0, 0);

    /* Steady mood Plumbob crystal in top-right badge of portrait card */
    BlitSprite565(SPR_UI_DATA[plumbobIdx], SPR_UI_W, SPR_UI_H, 86, 181, 0, 0);

    /* Needs bars */
    DrawNeedBar(36, 186, 46, 5, active->hunger,  RGB565(72, 214, 104));
    DrawNeedBar(36, 195, 46, 5, active->energy,  RGB565(76, 168, 245));
    DrawNeedBar(36, 204, 46, 5, active->hygiene, RGB565(64, 212, 210));
    DrawNeedBar(36, 213, 74, 5, active->fun,     RGB565(244, 196, 66));
    DrawNeedBar(36, 222, 74, 5, active->social,  RGB565(228, 112, 184));

    /* Bottom-center action queue panel */
    DrawFrostedPanel(118, 192, 206, 236, RGB565(20, 28, 42), 190, RGB565(92, 118, 152));
    if (active->task != TASK_NONE) {
        BlitSprite565(SPR_UI_DATA[TaskIconIndex(active->task)], SPR_UI_W, SPR_UI_H, 121, 195, 0, 0);
    }
    for (int q = 0; q < active->queueCount && q < 2; q++) {
        BlitSprite565(SPR_UI_DATA[active->queue[q].iconIdx], SPR_UI_W, SPR_UI_H,
            148 + q * 27, 195, 0, 0);
    }

    /* Bottom-right quick action / room selector buttons */
    DrawFrostedPanel(210, 184, 316, 236, RGB565(18, 25, 38), 200, RGB565(88, 114, 148));
    FillRect565(215, 188, 261, 201, RGB565(62, 168, 92));   /* Eat */
    FillRect565(265, 188, 311, 201, RGB565(56, 124, 204));  /* Shower */
    FillRect565(215, 204, 261, 217, RGB565(72, 116, 214));  /* Sleep */
    FillRect565(265, 204, 311, 217, RGB565(214, 142, 46));  /* Workout */
    FillRect565(215, 220, 261, 232, RGB565(196, 86, 156));  /* Socialize */
    FillRect565(265, 220, 311, 232, RGB565(168, 116, 48));  /* Switch Room */
}

static void RenderOverlayScreens(void) {
    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);
    SimEntity *s = &g_sims[activeIdx];

    if (g_screen == SCREEN_CAS) {
        DrawFrostedPanel(24, 32, 296, 176, RGB565(16, 20, 30), 220, RGB565(120, 154, 198));
        int sprIdx = SimSpriteIndex(s);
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
            int previewIdx = (i < 3) ? i : (9 + (i - 3));
            BlitSprite565(SPR_LIVING_DATA[previewIdx % SPR_LIVING_COUNT], SPR_LIVING_W, SPR_LIVING_H,
                bx + 14, by + 3, 0, 0);
        }
    }
}

static void RenderFrame(void) {
    ClearScreen565(RGB565(14, 18, 28));
    RenderRoomBackdrop();

    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);

    for (int i = 0; i < SIM_COUNT; i++) {
        const SimEntity *s = &g_sims[i];
        int sprIdx = SimSpriteIndex(s);
        int sx = Fix16ToInt(s->x16);
        int sy = Fix16ToInt(s->y16);
        int drawX = sx - (SPR_SIM_W / 2);
        int drawY = sy - SPR_SIM_H;

        /* Soft ground contact shadow */
        FillRect565(sx - 9, sy - 2, sx + 9, sy + 2, RGB565(10, 14, 22));
        BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, drawX, drawY, (i & 1), 0);

        if (i == activeIdx) {
            int bob = ((g_tick >> 3) & 3) - 1;
            int pIdx = SimPlumbobIndex(s);
            BlitSprite565(SPR_UI_DATA[pIdx], SPR_UI_W, SPR_UI_H,
                sx - (SPR_UI_W / 2), drawY - SPR_UI_H - 2 + bob, 0, 0);
        }
    }

    RenderSims4HUD();
    RenderOverlayScreens();
}

static void HandleTouchDown(int x, int y) {
    /* Bottom-left portrait card: cycle active roommate */
    if (x >= 4 && x <= 114 && y >= 178 && y <= 236) {
        g_activeSim = (g_activeSim + 1) % SIM_COUNT;
        return;
    }

    /* Top roommate chips: select specific guy */
    if (y >= 6 && y <= 20 && x >= 14 && x <= 190) {
        int idx = (x - 14) / 44;
        if (idx >= 0 && idx < SIM_COUNT) {
            g_activeSim = idx;
            return;
        }
    }

    /* Bottom-right quick action grid */
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, SIM_COUNT - 1)];
    if (x >= 210 && x <= 316 && y >= 184 && y <= 236) {
        int col = (x < 263) ? 0 : 1;
        int row = (y < 202) ? 0 : ((y < 219) ? 1 : 2);
        if (row == 0 && col == 0) {
            QueueOrStartTask(active, TASK_EAT, 30);
        } else if (row == 0 && col == 1) {
            QueueOrStartTask(active, TASK_SHOWER, 28);
        } else if (row == 1 && col == 0) {
            QueueOrStartTask(active, TASK_SLEEP, 45);
        } else if (row == 1 && col == 1) {
            QueueOrStartTask(active, TASK_WORKOUT, 35);
        } else if (row == 2 && col == 0) {
            QueueOrStartTask(active, TASK_SOCIALIZE, 32);
        } else {
            g_room = (RoomId)((g_room + 1) % ROOM_COUNT);
        }
        return;
    }

    /* Check tap directly on any Sim sprite in room */
    for (int i = SIM_COUNT - 1; i >= 0; i--) {
        int sx = Fix16ToInt(g_sims[i].x16);
        int sy = Fix16ToInt(g_sims[i].y16);
        int left = sx - (SPR_SIM_W / 2) - 4;
        int right = sx + (SPR_SIM_W / 2) + 4;
        int top = sy - SPR_SIM_H - 4;
        int bottom = sy + 4;
        if (x >= left && x <= right && y >= top && y <= bottom) {
            g_activeSim = i;
            return;
        }
    }

    /* Tap floor area to walk active Sim */
    if (y >= 92 && y <= 178) {
        active->targetX16 = ClampInt(x, 48, 272) << FIX16_SHIFT;
        active->targetY16 = ClampInt(y, 106, 174) << FIX16_SHIFT;
    }
}

static void HandleKeyDown(WPARAM vk) {
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, SIM_COUNT - 1)];
    switch (vk) {
        case VK_TAB:
            g_activeSim = (g_activeSim + 1) % SIM_COUNT;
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
        case '1':
            QueueOrStartTask(active, TASK_EAT, 30);
            break;
        case '2':
            QueueOrStartTask(active, TASK_SHOWER, 28);
            break;
        case '3':
            QueueOrStartTask(active, TASK_SLEEP, 45);
            break;
        case '4':
            QueueOrStartTask(active, TASK_WORKOUT, 35);
            break;
        case '5':
            QueueOrStartTask(active, TASK_SOCIALIZE, 32);
            break;
        case VK_LEFT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 4) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 5) % 6;
            } else {
                int nx = ClampInt(Fix16ToInt(active->targetX16) - 6, 48, 272);
                active->targetX16 = nx << FIX16_SHIFT;
            }
            break;
        case VK_RIGHT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 1) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 1) % 6;
            } else {
                int nx = ClampInt(Fix16ToInt(active->targetX16) + 6, 48, 272);
                active->targetX16 = nx << FIX16_SHIFT;
            }
            break;
        case VK_UP: {
            int ny = ClampInt(Fix16ToInt(active->targetY16) - 6, 106, 174);
            active->targetY16 = ny << FIX16_SHIFT;
            break;
        }
        case VK_DOWN: {
            int ny = ClampInt(Fix16ToInt(active->targetY16) + 6, 106, 174);
            active->targetY16 = ny << FIX16_SHIFT;
            break;
        }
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
            g_bmi.bmiHeader.biHeight = -SCREEN_H;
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
        case WM_LBUTTONDOWN:
            HandleTouchDown((int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam));
            return 0;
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
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    const wchar_t *clsName = L"C710GeminiSimsClass";
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = clsName;

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0, clsName, L"C710 Gemini Sims",
        WS_POPUP | WS_VISIBLE,
        0, 0, SCREEN_W, SCREEN_H,
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
