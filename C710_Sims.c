/*
 * C710_Sims.c
 * Mitac Mio C710 DigiWalker (320x240 RGB565, ARM920T / ARMv4T, Windows CE .NET 4.2)
 * Scalable Multi-Set Isometric Life Simulator
 *
 * ============================================================================
 * 3-STEP FUTURE EXPANSION RECIPE (ROOMS, FURNITURE SETS & CHARACTERS)
 * ============================================================================
 * 1. Add numbered sheets (e.g. sheet_rooms_floors_3.png, sheet_sims_outfits_3.png)
 *    and regenerate game_assets.h via `python3 build_assets.py --asset-dir assets --out game_assets.h`.
 * 2. Append entries to ROOM_DEFS, PROP_CATALOG, or SIM_ARCHETYPES below (within MAX_ROOMS / MAX_SIMS).
 * 3. Rebuild via CeGCC (`arm-mingw32ce-gcc ... -Wall -Wextra -Wno-unused-parameter`).
 * ============================================================================
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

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
#define MAX_ROOMS     SPR_ROOM_PER_SET
#define MAX_SIMS      (SPR_SIM_SET_COUNT * 2)
#define SIM_COUNT     MAX_SIMS
#define MAX_QUEUE     4
#define ROOM_PROPS    6
#define FIX16_SHIFT   16
#define FIX16_ONE     (1 << FIX16_SHIFT)
#define SAVE_MAGIC    0x314D4953u  /* "SIM1" */
#define SAVE_VERSION  4u

/* Room shell blit origin centered between top HUD (y=2..22) and bottom HUD (y=176..237) */
#define ROOM_SHELL_X  ((SCREEN_W - SPR_ROOM_W) / 2)
#define ROOM_SHELL_Y  20

/* Safe area margin on the right to avoid collisions with floating launcher Home overlay */
#define HOME_SAFE_RIGHT 268

#define RGB565(r, g, b) \
    ((uint16_t)(((((uint32_t)(r)) & 0xF8u) << 8) | \
                ((((uint32_t)(g)) & 0xFCu) << 3) | \
                ((((uint32_t)(b)) & 0xF8u) >> 3)))

typedef enum {
    ROOM_LIVING = 0,
    ROOM_KITCHEN,
    ROOM_BEDROOM,
    ROOM_BATHROOM,
    ROOM_COUNT = MAX_ROOMS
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

#pragma pack(push, 1)
typedef struct {
    int32_t task;
    int32_t iconIdx;
    int32_t ticksRemaining;
} QueuedTask;

typedef struct {
    int32_t spriteIdx;
    int32_t x;
    int32_t y;
    int32_t flipX;
} RoomProp;

typedef struct {
    char name[16];
    int32_t x16;           /* 16.16 fixed-point X */
    int32_t y16;           /* 16.16 fixed-point Y */
    int32_t targetX16;     /* 16.16 fixed-point destination X */
    int32_t targetY16;     /* 16.16 fixed-point destination Y */
    int32_t roomId;        /* RoomId */
    int32_t baseSlot;      /* Base slot offset within sheet set */
    int32_t outfitSlot;    /* 0..4 */
    int32_t setVariant;    /* 0 .. SPR_SIM_SET_COUNT - 1 */
    int32_t portraitBase;  /* Base index in SPR_UI_DATA[9..] */
    int32_t portraitSpan;  /* Number of portrait variants */
    int32_t hunger;        /* 0..100 */
    int32_t energy;        /* 0..100 */
    int32_t hygiene;       /* 0..100 */
    int32_t fun;           /* 0..100 */
    int32_t social;        /* 0..100 */
    int32_t mood;          /* 0..MOOD_COUNT-1 */
    int32_t task;
    int32_t taskTicks;
    QueuedTask queue[MAX_QUEUE];
    int32_t queueCount;
    char speech[20];
    int32_t speechTicks;
} SimEntity;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t checksum;
    int32_t activeSim;
    int32_t activeRoom;
    int32_t gameMinutes;
    int32_t roomStyleSet[4];
    RoomProp roomProps[4][ROOM_PROPS];
    SimEntity sims[4];
} LegacySaveState;
typedef struct {
    LegacySaveState core;
    uint32_t generation;
    int32_t funds;
    int32_t propQuality[MAX_ROOMS][ROOM_PROPS];
    int32_t roomQuality[MAX_ROOMS];
} PreviousSaveState;
typedef struct {
    LegacySaveState core;
    uint32_t generation;
    int32_t funds;
    int32_t propQuality[MAX_ROOMS][ROOM_PROPS];
    int32_t roomQuality[MAX_ROOMS];
    uint32_t schema;
    uint32_t autosave;
    int32_t friendship[MAX_SIMS][MAX_SIMS], romance[MAX_SIMS][MAX_SIMS];
    SimEntity sims[MAX_SIMS];
    int32_t taskTotal[MAX_SIMS], lastTask[MAX_SIMS], partner[MAX_SIMS];
} ExtendedSaveState;
/* SaveState uses the original version number with a distinct size and schema. */
typedef ExtendedSaveState SaveState;
#pragma pack(pop)

typedef struct {
    int isSim;
    int index;
    int sortY;
} RenderItem;

typedef struct {
    int halfW;
    int halfD;
} PropFootprint;

typedef struct {
    const char *code;
    int shellSlot;
    int waypointX;
    int waypointY;
    TaskType propTapTask[ROOM_PROPS];
} RoomDef;

typedef struct {
    const char *name;
    const char *speech;
    int baseSlot;
    int setVariant;
    int portraitBase;
    int portraitSpan;
    int startRoom;
    int startX;
    int startY;
    TaskType initialTask;
    int initialTicks;
    const char *initialSpeech;
    int hunger;
    int energy;
    int hygiene;
    int fun;
    int social;
} SimArchetypeDef;

/* =========================================================================
 * Embedded 5x7 ASCII Bitmap Font (ASCII 32..95, uppercase + digits + symbols)
 * ========================================================================= */
static const uint8_t FONT_5X7[64][5] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00 }, /* 32 ' ' */
    { 0x00, 0x00, 0x5F, 0x00, 0x00 }, /* 33 '!' */
    { 0x00, 0x07, 0x00, 0x07, 0x00 }, /* 34 '"' */
    { 0x14, 0x7F, 0x14, 0x7F, 0x14 }, /* 35 '#' */
    { 0x24, 0x2A, 0x7F, 0x2A, 0x12 }, /* 36 '$' */
    { 0x23, 0x13, 0x08, 0x64, 0x62 }, /* 37 '%' */
    { 0x36, 0x49, 0x55, 0x22, 0x50 }, /* 38 '&' */
    { 0x00, 0x05, 0x03, 0x00, 0x00 }, /* 39 ''' */
    { 0x00, 0x1C, 0x22, 0x41, 0x00 }, /* 40 '(' */
    { 0x00, 0x41, 0x22, 0x1C, 0x00 }, /* 41 ')' */
    { 0x14, 0x08, 0x3E, 0x08, 0x14 }, /* 42 '*' */
    { 0x08, 0x08, 0x3E, 0x08, 0x08 }, /* 43 '+' */
    { 0x00, 0x50, 0x30, 0x00, 0x00 }, /* 44 ',' */
    { 0x08, 0x08, 0x08, 0x08, 0x08 }, /* 45 '-' */
    { 0x00, 0x60, 0x60, 0x00, 0x00 }, /* 46 '.' */
    { 0x20, 0x10, 0x08, 0x04, 0x02 }, /* 47 '/' */
    { 0x3E, 0x51, 0x49, 0x45, 0x3E }, /* 48 '0' */
    { 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 49 '1' */
    { 0x42, 0x61, 0x51, 0x49, 0x46 }, /* 50 '2' */
    { 0x21, 0x41, 0x45, 0x4B, 0x31 }, /* 51 '3' */
    { 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 52 '4' */
    { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 53 '5' */
    { 0x3C, 0x4A, 0x49, 0x49, 0x30 }, /* 54 '6' */
    { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 55 '7' */
    { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 56 '8' */
    { 0x06, 0x49, 0x49, 0x29, 0x1E }, /* 57 '9' */
    { 0x00, 0x36, 0x36, 0x00, 0x00 }, /* 58 ':' */
    { 0x00, 0x56, 0x36, 0x00, 0x00 }, /* 59 ';' */
    { 0x08, 0x14, 0x22, 0x41, 0x00 }, /* 60 '<' */
    { 0x14, 0x14, 0x14, 0x14, 0x14 }, /* 61 '=' */
    { 0x00, 0x41, 0x22, 0x14, 0x08 }, /* 62 '>' */
    { 0x02, 0x01, 0x51, 0x09, 0x06 }, /* 63 '?' */
    { 0x32, 0x49, 0x79, 0x41, 0x3E }, /* 64 '@' */
    { 0x7E, 0x11, 0x11, 0x11, 0x7E }, /* 65 'A' */
    { 0x7F, 0x49, 0x49, 0x49, 0x36 }, /* 66 'B' */
    { 0x3E, 0x41, 0x41, 0x41, 0x22 }, /* 67 'C' */
    { 0x7F, 0x41, 0x41, 0x22, 0x1C }, /* 68 'D' */
    { 0x7F, 0x49, 0x49, 0x49, 0x41 }, /* 69 'E' */
    { 0x7F, 0x09, 0x09, 0x09, 0x01 }, /* 70 'F' */
    { 0x3E, 0x41, 0x49, 0x49, 0x7A }, /* 71 'G' */
    { 0x7F, 0x08, 0x08, 0x08, 0x7F }, /* 72 'H' */
    { 0x00, 0x41, 0x7F, 0x41, 0x00 }, /* 73 'I' */
    { 0x20, 0x40, 0x41, 0x3F, 0x01 }, /* 74 'J' */
    { 0x7F, 0x08, 0x14, 0x22, 0x41 }, /* 75 'K' */
    { 0x7F, 0x40, 0x40, 0x40, 0x40 }, /* 76 'L' */
    { 0x7F, 0x02, 0x0C, 0x02, 0x7F }, /* 77 'M' */
    { 0x7F, 0x04, 0x08, 0x10, 0x7F }, /* 78 'N' */
    { 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* 79 'O' */
    { 0x7F, 0x09, 0x09, 0x09, 0x06 }, /* 80 'P' */
    { 0x3E, 0x41, 0x51, 0x21, 0x5E }, /* 81 'Q' */
    { 0x7F, 0x09, 0x19, 0x29, 0x46 }, /* 82 'R' */
    { 0x46, 0x49, 0x49, 0x49, 0x31 }, /* 83 'S' */
    { 0x01, 0x01, 0x7F, 0x01, 0x01 }, /* 84 'T' */
    { 0x3F, 0x40, 0x40, 0x40, 0x3F }, /* 85 'U' */
    { 0x1F, 0x20, 0x40, 0x20, 0x1F }, /* 86 'V' */
    { 0x3F, 0x40, 0x38, 0x40, 0x3F }, /* 87 'W' */
    { 0x63, 0x14, 0x08, 0x14, 0x63 }, /* 88 'X' */
    { 0x07, 0x08, 0x70, 0x08, 0x07 }, /* 89 'Y' */
    { 0x61, 0x51, 0x49, 0x45, 0x43 }, /* 90 'Z' */
    { 0x00, 0x7F, 0x41, 0x41, 0x00 }, /* 91 '[' */
    { 0x02, 0x04, 0x08, 0x10, 0x20 }, /* 92 '\' */
    { 0x00, 0x41, 0x41, 0x7F, 0x00 }, /* 93 ']' */
    { 0x04, 0x02, 0x01, 0x02, 0x04 }, /* 94 '^' */
    { 0x40, 0x40, 0x40, 0x40, 0x40 }  /* 95 '_' */
};

static const RoomDef ROOM_DEFS[MAX_ROOMS] = {
    {
        "LIVING", 0, 156, 152,
        { TASK_RELAX, TASK_RELAX, TASK_RELAX, TASK_WORKOUT, TASK_WORKOUT, TASK_RELAX }
    },
    {
        "KITCHEN", 1, 152, 150,
        { TASK_EAT, TASK_EAT, TASK_EAT, TASK_EAT, TASK_EAT, TASK_RELAX }
    },
    {
        "BEDROOM", 2, 154, 148,
        { TASK_SLEEP, TASK_SLEEP, TASK_RELAX, TASK_RELAX, TASK_RELAX, TASK_RELAX }
    },
    {
        "BATH", 3, 156, 150,
        { TASK_SHOWER, TASK_SHOWER, TASK_SHOWER, TASK_SHOWER, TASK_RELAX, TASK_RELAX }
    }
};

static const char *MOOD_NAMES[MOOD_COUNT] = {
    "HAPPY", "INSPIRED", "ENERGIZED", "UNCOMFY", "TENSE"
};

static const char *OUTFIT_NAMES[5] = {
    "CASUAL", "FORMAL", "SLEEP", "GYM", "SWIM"
};

static const char *SIMLISH_PHRASES[8] = {
    "SUL SUL!", "DAG DAG!", "YIBS!", "ZOO WOO!",
    "NOOBOO?", "OOH BE GAH!", "CHUMCHA!", "FREEN!"
};

static const PropFootprint ROOM_PROP_FOOTPRINTS[MAX_ROOMS][ROOM_PROPS] = {
    { { 16, 7 }, { 14, 7 }, { 15, 7 }, { 12, 6 }, { 14, 7 }, { 10, 6 } },
    { { 15, 7 }, { 15, 7 }, { 15, 7 }, { 15, 7 }, { 12, 6 }, { 10, 6 } },
    { { 18, 8 }, { 15, 7 }, { 11, 6 }, { 11, 6 }, { 13, 6 }, { 12, 6 } },
    { { 16, 7 }, { 13, 7 }, { 12, 6 }, { 13, 7 }, { 12, 6 }, { 10, 6 } }
};

static const SimArchetypeDef SIM_ARCHETYPES[] = {
    {
        "ALEX", "SUL SUL!", 0, 0, 9, 3,
        ROOM_LIVING, 128, 146, TASK_WORKOUT, 55, "SUL SUL!",
        78, 84, 90, 82, 76
    },
    {
        "LEO", "YIBS!", 5, 0, 12, 3,
        ROOM_KITCHEN, 156, 148, TASK_EAT, 45, "YIBS!",
        64, 76, 85, 88, 84
    },
    {
        "LIAM", "DAG DAG!", 0, 1, 15, 1,
        ROOM_LIVING, 184, 154, TASK_SOCIALIZE, 48, "DAG DAG!",
        82, 80, 88, 79, 86
    },
    {
        "RYAN", "ZZZ...", 5, 1, 16, 1,
        ROOM_BEDROOM, 152, 148, TASK_SLEEP, 60, "ZZZ...",
        68, 42, 74, 77, 73
    }
};

/* =========================================================================
 * Dynamic WinCE waveOut Synthesizer (No extra linker flags required)
 * ========================================================================= */
#define PCM_RATE 11025
#define PCM_SAMPLES 1100

typedef struct {
    uint16_t wFormatTag;
    uint16_t nChannels;
    uint32_t nSamplesPerSec;
    uint32_t nAvgBytesPerSec;
    uint16_t nBlockAlign;
    uint16_t wBitsPerSample;
    uint16_t cbSize;
} PCM_WAVEFORMATEX;

typedef struct {
    char *lpData;
    uint32_t dwBufferLength;
    uint32_t dwBytesRecorded;
    uintptr_t dwUser;
    uint32_t dwFlags;
    uint32_t dwLoops;
    void *lpNext;
    uintptr_t reserved;
} PCM_WAVEHDR;

typedef uint32_t (WINAPI *PFN_waveOutOpen)(void **, uint32_t, const PCM_WAVEFORMATEX *, uintptr_t, uintptr_t, uint32_t);
typedef uint32_t (WINAPI *PFN_waveOutPrepareHeader)(void *, PCM_WAVEHDR *, uint32_t);
typedef uint32_t (WINAPI *PFN_waveOutWrite)(void *, PCM_WAVEHDR *, uint32_t);
typedef uint32_t (WINAPI *PFN_waveOutUnprepareHeader)(void *, PCM_WAVEHDR *, uint32_t);
typedef uint32_t (WINAPI *PFN_waveOutReset)(void *);
typedef uint32_t (WINAPI *PFN_waveOutClose)(void *);

typedef struct {
    HMODULE g_hWaveLib;
    void *g_hWaveOut;
    PFN_waveOutOpen pWaveOutOpen;
    PFN_waveOutPrepareHeader pWaveOutPrepareHeader;
    PFN_waveOutWrite pWaveOutWrite;
    PFN_waveOutUnprepareHeader pWaveOutUnprepareHeader;
    PFN_waveOutReset pWaveOutReset;
    PFN_waveOutClose pWaveOutClose;
    PCM_WAVEHDR wave[2];
    uint8_t pcm[2][PCM_SAMPLES];
    int prepared[2], busy[2], audioState;
    int soundQueue[8], soundHead, soundCount;
    DWORD cooldown;
    int catalogPage, catalogOpen, drag, dragX, dragY, dragDX, dragDY, dragRoom, buyIndex;
    int shownRoom, shownScreen, transitionFrame;
    uint16_t oldFrame[SCREEN_W * SCREEN_H];
    uint16_t g_framebuf[SCREEN_W * SCREEN_H];
    BITMAPINFO g_bmi;
    HBITMAP g_dib;
    HDC g_memdc;
    void *g_dibBits;
    RoomId g_room;
    ScreenMode g_screen;
    int g_activeSim;
    int g_tick;
    int g_gameMinutes;
    int g_selectedProp;
    int g_funds;
    int g_propQuality[MAX_ROOMS][ROOM_PROPS];
    int g_roomQuality[MAX_ROOMS];
    uint32_t g_generation;
    int g_paused;
    int g_roomStyleSet[MAX_ROOMS];
    char g_statusToast[28];
    int g_toastTicks;
    RoomProp g_roomProps[MAX_ROOMS][ROOM_PROPS];
    SimEntity g_sims[MAX_SIMS];
    int friendship[MAX_SIMS][MAX_SIMS], romance[MAX_SIMS][MAX_SIMS];
    int taskTotal[MAX_SIMS], lastTask[MAX_SIMS], partner[MAX_SIMS];
    unsigned autosave;
    DWORD lastSave;
    int socialTarget;
} AppState;
static AppState app = { .g_gameMinutes=540, .g_funds=12000, .autosave=1 };
static const RoomProp DEFAULT_PROPS[MAX_ROOMS][ROOM_PROPS] = {
    /* ROOM_LIVING */
    {
        {  0, 108, 128, 0 },
        {  2, 162, 126, 0 },
        {  5, 214, 132, 0 },
        {  6, 134, 148, 0 },
        {  9, 194, 156, 1 },
        {  8,  96, 152, 0 }
    },
    /* ROOM_KITCHEN */
    {
        {  0, 106, 128, 0 },
        {  1, 158, 126, 0 },
        {  2, 210, 130, 0 },
        {  3, 132, 148, 0 },
        {  6, 188, 156, 0 },
        {  4, 224, 144, 0 }
    },
    /* ROOM_BEDROOM */
    {
        {  0, 154, 128, 0 },
        {  1, 104, 128, 0 },
        {  2, 208, 130, 0 },
        {  3, 106, 152, 0 },
        {  4, 212, 154, 0 },
        {  5, 178, 150, 0 }
    },
    /* ROOM_BATHROOM */
    {
        {  0, 110, 128, 0 },
        {  1, 160, 126, 0 },
        {  2, 212, 130, 0 },
        {  3, 134, 148, 0 },
        {  5, 192, 156, 0 },
        {  7,  98, 152, 0 }
    }
};
static const int QUALITY_COST[5] = {0, 250, 500, 1000, 2000};
static const char * const TASK_NAMES[] = {"IDLE","EAT","SHOWER","SLEEP","GYM","CHAT","RELAX"};
enum { AUDIO_IDLE, AUDIO_PLAYING, AUDIO_COOLDOWN };
enum { SOUND_CLICK=100, SOUND_CASH=101, SOUND_MOOD=102 };
static void InitAudioEngine(void) {
    app.g_hWaveLib = LoadLibraryW(L"coredll.dll");
    if (!app.g_hWaveLib) {
        app.g_hWaveLib = LoadLibraryW(L"winmm.dll");
    }
    if (!app.g_hWaveLib) return;

#ifdef _WIN32_WCE
    app.pWaveOutOpen = (PFN_waveOutOpen)GetProcAddressW(app.g_hWaveLib, L"waveOutOpen");
    app.pWaveOutPrepareHeader = (PFN_waveOutPrepareHeader)GetProcAddressW(app.g_hWaveLib, L"waveOutPrepareHeader");
    app.pWaveOutWrite = (PFN_waveOutWrite)GetProcAddressW(app.g_hWaveLib, L"waveOutWrite");
    app.pWaveOutUnprepareHeader = (PFN_waveOutUnprepareHeader)GetProcAddressW(app.g_hWaveLib, L"waveOutUnprepareHeader");
    app.pWaveOutReset = (PFN_waveOutReset)GetProcAddressW(app.g_hWaveLib, L"waveOutReset");
    app.pWaveOutClose = (PFN_waveOutClose)GetProcAddressW(app.g_hWaveLib, L"waveOutClose");
#else
    app.pWaveOutOpen = (PFN_waveOutOpen)GetProcAddress(app.g_hWaveLib, "waveOutOpen");
    app.pWaveOutPrepareHeader = (PFN_waveOutPrepareHeader)GetProcAddress(app.g_hWaveLib, "waveOutPrepareHeader");
    app.pWaveOutWrite = (PFN_waveOutWrite)GetProcAddress(app.g_hWaveLib, "waveOutWrite");
    app.pWaveOutUnprepareHeader = (PFN_waveOutUnprepareHeader)GetProcAddress(app.g_hWaveLib, "waveOutUnprepareHeader");
    app.pWaveOutReset = (PFN_waveOutReset)GetProcAddress(app.g_hWaveLib, "waveOutReset");
    app.pWaveOutClose = (PFN_waveOutClose)GetProcAddress(app.g_hWaveLib, "waveOutClose");
#endif

    if (!app.pWaveOutOpen || !app.pWaveOutPrepareHeader || !app.pWaveOutWrite || !app.pWaveOutReset || !app.pWaveOutUnprepareHeader || !app.pWaveOutClose) return;

    PCM_WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = 1; /* WAVE_FORMAT_PCM */
    wf.nChannels = 1;
    wf.nSamplesPerSec = PCM_RATE;
    wf.wBitsPerSample = 8;
    wf.nBlockAlign = 1;
    wf.nAvgBytesPerSec = PCM_RATE;

    if (app.pWaveOutOpen(&app.g_hWaveOut, 0xFFFFFFFFu, &wf, 0, 0, 0) != 0) {
        app.g_hWaveOut = NULL;
    }
}

/* Queue only: never reset or wait for the device during input or simulation. */
static void QueueSound(int code) {
    if (!app.g_hWaveOut || app.soundCount==8) return;
    app.soundQueue[(app.soundHead+app.soundCount)%8]=code;
    ++app.soundCount;
}
static void PlaySimlishChirp(int pitchCode) { QueueSound(pitchCode); }
static void PumpAudio(void) {
    int i, any=0;
    if (!app.g_hWaveOut) return;
    for(i=0;i<2;i++) {
        if(app.busy[i] && (app.wave[i].dwFlags & 1u)) app.busy[i]=0;
        if(app.busy[i]) any=1;
    }
    if(!any && app.audioState==AUDIO_PLAYING) {
        app.audioState=AUDIO_COOLDOWN; app.cooldown=GetTickCount();
    }
    if(app.audioState==AUDIO_COOLDOWN) {
        if((DWORD)(GetTickCount()-app.cooldown)<25u) return;
        app.audioState=AUDIO_IDLE;
    }
    for(i=0;i<2 && app.soundCount;i++) {
        int code, n;
        if(app.busy[i]) continue;
        if(app.prepared[i]) {
            if(app.pWaveOutUnprepareHeader(app.g_hWaveOut,&app.wave[i],sizeof(app.wave[i]))) continue;
            app.prepared[i]=0;
        }
        code=app.soundQueue[app.soundHead];
        app.soundHead=(app.soundHead+1)%8; --app.soundCount;
        for(n=0;n<PCM_SAMPLES;n++) {
            int period=18+(code%17)*2, amp=28, phase, env;
            if(code==SOUND_CLICK) {period=9; amp=n<180?32:0;}
            else if(code==SOUND_CASH) period=n<550?14:10;
            else if(code==SOUND_MOOD) period=n<366?22:n<733?17:13;
            else {period+=n<480?3:-4; if(n>440&&n<520) amp=0;}
            phase=(n%period)*4*amp/period;
            phase=phase<2*amp?phase-amp:3*amp-phase;
            env=n<80?n:n>1020?1100-n:80;
            app.pcm[i][n]=(uint8_t)(128+phase*env/80);
        }
        memset(&app.wave[i],0,sizeof(app.wave[i]));
        app.wave[i].lpData=(char *)app.pcm[i]; app.wave[i].dwBufferLength=PCM_SAMPLES;
        if(!app.pWaveOutPrepareHeader(app.g_hWaveOut,&app.wave[i],sizeof(app.wave[i]))) {
            app.prepared[i]=1;
            if(!app.pWaveOutWrite(app.g_hWaveOut,&app.wave[i],sizeof(app.wave[i]))) {
                app.busy[i]=1; app.audioState=AUDIO_PLAYING;
            }
        }
    }
}
static void ShutdownAudioEngine(void) {
    int i;
    app.soundCount=0;
    if(app.g_hWaveOut) {
        if(app.pWaveOutReset(app.g_hWaveOut)) return;
        for(i=0;i<2;i++) if(app.prepared[i]) {
            if(app.pWaveOutUnprepareHeader(app.g_hWaveOut,&app.wave[i],sizeof(app.wave[i]))) return;
            app.prepared[i]=0; app.busy[i]=0;
        }
        if(app.pWaveOutClose(app.g_hWaveOut)) return;
        app.g_hWaveOut=NULL;
    }
    if(app.g_hWaveLib) {FreeLibrary(app.g_hWaveLib); app.g_hWaveLib=NULL;}
    app.audioState=AUDIO_IDLE;
}

/* =========================================================================
 * Global Framebuffer & Simulation State
 * ========================================================================= */
static void InitDefaultSims(void) {
    memcpy(app.g_roomProps,DEFAULT_PROPS,sizeof(app.g_roomProps));
    for(int i=0;i<MAX_SIMS;i++) app.partner[i]=-1;
    for (int i = 0; i < MAX_SIMS; i++) {
        const SimArchetypeDef *a = &SIM_ARCHETYPES[i % 4];
        SimEntity *s = &app.g_sims[i];
        memset(s, 0, sizeof(*s));
        strncpy(s->name, a->name, sizeof(s->name) - 1);
        s->x16 = a->startX << FIX16_SHIFT;
        s->y16 = a->startY << FIX16_SHIFT;
        s->targetX16 = s->x16;
        s->targetY16 = s->y16;
        s->roomId = a->startRoom;
        s->baseSlot = a->baseSlot;
        s->outfitSlot = 0;
        s->setVariant = i / 2;
        if(i>=4) snprintf(s->name,sizeof(s->name),"SIM %d",i+1);
        s->portraitBase = a->portraitBase;
        s->portraitSpan = a->portraitSpan;
        s->hunger = a->hunger;
        s->energy = a->energy;
        s->hygiene = a->hygiene;
        s->fun = a->fun;
        s->social = a->social;
        s->mood = MOOD_HAPPY;
        s->task = a->initialTask;
        s->taskTicks = a->initialTicks;
        app.taskTotal[i]=a->initialTicks;
        strncpy(s->speech, a->initialSpeech, sizeof(s->speech) - 1);
        s->speechTicks = 45;
    }
}

/* =========================================================================
 * Low-Level Framebuffer & Font Drawing Primitives
 * ========================================================================= */
static int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int Fix16ToInt(int v16) {
    return v16 >> FIX16_SHIFT;
}

static void ClearScreen565(uint16_t col) {
    for (int i=0;i<SCREEN_W*SCREEN_H;i++) app.g_framebuf[i]=col;
}

static void SetPixel565(int x, int y, uint16_t col) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) {
        app.g_framebuf[y * SCREEN_W + x] = col;
    }
}

static void FillRect565(int x0, int y0, int x1, int y1, uint16_t col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; y++) {
        uint16_t *row = &app.g_framebuf[y * SCREEN_W];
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

static uint16_t Tint565(uint16_t col, int mulR_256, int mulG_256, int mulB_256) {
    uint32_t r = ((col >> 11) & 0x1Fu) * (uint32_t)mulR_256 >> 8;
    uint32_t g = ((col >> 5) & 0x3Fu) * (uint32_t)mulG_256 >> 8;
    uint32_t b = (col & 0x1Fu) * (uint32_t)mulB_256 >> 8;
    if (r > 0x1Fu) r = 0x1Fu;
    if (g > 0x3Fu) g = 0x3Fu;
    if (b > 0x1Fu) b = 0x1Fu;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void DrawIsoEllipseShadow565(int cx, int cy, int rx, int ry) {
    if (rx <= 0 || ry <= 0) return;
    uint16_t shadowCol = RGB565(12, 16, 24);
    int rx2 = rx * rx;
    int ry2 = ry * ry;

    for (int dy = -ry; dy <= ry; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= SCREEN_H) continue;
        uint16_t *row = &app.g_framebuf[py * SCREEN_W];
        int termY = (dy * dy * rx2) / ry2;
        if (termY > rx2) continue;

        for (int dx = -rx; dx <= rx; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= SCREEN_W) continue;
            int dist2 = dx * dx + termY;
            if (dist2 <= rx2) {
                int falloff = 92 - ((dist2 * 72) / rx2);
                if (falloff > 16) {
                    row[px] = Blend565(row[px], shadowCol, falloff);
                }
            }
        }
    }
}

static void DrawFrostedPanel(int x0, int y0, int x1, int y1, uint16_t tint, int alpha, uint16_t border) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; y++) {
        uint16_t *row = &app.g_framebuf[y * SCREEN_W];
        for (int x = x0; x < x1; x++) {
            row[x] = Blend565(row[x], tint, alpha);
        }
    }
    DrawRectOutline565(x0, y0, x1, y1, border);
}

static void DrawChar565(int x, int y, char ch, uint16_t col, int scale) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
    if (ch < 32 || ch > 95) ch = '?';
    const uint8_t *glyph = FONT_5X7[ch - 32];

    for (int colIdx = 0; colIdx < 5; colIdx++) {
        uint8_t bits = glyph[colIdx];
        for (int rowIdx = 0; rowIdx < 7; rowIdx++) {
            if (bits & (1u << rowIdx)) {
                if (scale <= 1) {
                    SetPixel565(x + colIdx, y + rowIdx, col);
                } else {
                    FillRect565(
                        x + colIdx * scale,
                        y + rowIdx * scale,
                        x + (colIdx + 1) * scale,
                        y + (rowIdx + 1) * scale,
                        col
                    );
                }
            }
        }
    }
}

static int MeasureText565(const char *str, int scale) {
    if (!str || !str[0]) return 0;
    int len = (int)strlen(str);
    return len * (6 * scale) - scale;
}

static void DrawText565(int x, int y, const char *str, uint16_t col, uint16_t shadowCol, int scale) {
    if (!str) return;
    int cx = x;
    for (const char *p = str; *p; p++) {
        if (shadowCol != ASSET_TRANSPARENT_565) {
            DrawChar565(cx + 1, y + 1, *p, shadowCol, scale);
        }
        DrawChar565(cx, y, *p, col, scale);
        cx += 6 * scale;
    }
}

static void DrawTextClipped565(int x, int y, int maxRight, const char *str, uint16_t col, uint16_t shadowCol) {
    if (!str) return;
    int cx = x;
    for (const char *p = str; *p; p++) {
        if (cx + 5 > maxRight) break;
        if (shadowCol != ASSET_TRANSPARENT_565 && cx + 6 <= maxRight) {
            DrawChar565(cx + 1, y + 1, *p, shadowCol, 1);
        }
        DrawChar565(cx, y, *p, col, 1);
        cx += 6;
    }
}

static void DrawTextCentered565(int x0, int x1, int y, const char *str, uint16_t col, uint16_t shadowCol, int scale) {
    int tw = MeasureText565(str, scale);
    int tx = x0 + ((x1 - x0) - tw) / 2;
    DrawText565(tx, y, str, col, shadowCol, scale);
}

static void BlitSprite565(const uint16_t *spr, int sw, int sh, int dx, int dy, int flipX, int scale2x) {
    int outW = scale2x ? (sw * 2) : sw;
    int outH = scale2x ? (sh * 2) : sh;

    for (int oy = 0; oy < outH; oy++) {
        int py = dy + oy;
        if ((unsigned)py >= SCREEN_H) continue;
        int sy = scale2x ? (oy >> 1) : oy;
        if ((unsigned)sy >= (unsigned)sh) continue;
        const uint16_t *srow = &spr[sy * sw];
        uint16_t *drow = &app.g_framebuf[py * SCREEN_W];

        for (int ox = 0; ox < outW; ox++) {
            int px = dx + ox;
            if ((unsigned)px >= SCREEN_W) continue;
            int rawX = scale2x ? (ox >> 1) : ox;
            int sx = flipX ? (sw - 1 - rawX) : rawX;
            if ((unsigned)sx >= (unsigned)sw) continue;
            uint16_t c = srow[sx];
            if (c != ASSET_TRANSPARENT_565) {
                drow[px] = c;
            }
        }
    }
}

static void BlitRoomShellTinted(const uint16_t *spr, int sw, int sh, int dx, int dy, int mulR, int mulG, int mulB) {
    int needsTint = (mulR != 256 || mulG != 256 || mulB != 256);
    for (int sy = 0; sy < sh; sy++) {
        int py = dy + sy;
        if ((unsigned)py >= SCREEN_H) continue;
        const uint16_t *srow = &spr[sy * sw];
        uint16_t *drow = &app.g_framebuf[py * SCREEN_W];

        for (int sx = 0; sx < sw; sx++) {
            int px = dx + sx;
            if ((unsigned)px >= SCREEN_W) continue;
            uint16_t c = srow[sx];
            if (c != ASSET_TRANSPARENT_565) {
                drow[px] = needsTint ? Tint565(c, mulR, mulG, mulB) : c;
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

/* =========================================================================
 * Packed SaveState Checksum & Persistence (\Storage Card with fallback)
 * ========================================================================= */
static uint32_t Checksum(const void *data, size_t size) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t h=2166136261u;
    for(size_t i=0;i<size;i++) if(i<8 || i>=12) { h^=p[i]; h*=16777619u; }
    return h;
}

static void ShowToast(const char *msg) {
    strncpy(app.g_statusToast, msg, sizeof(app.g_statusToast) - 1);
    app.g_statusToast[sizeof(app.g_statusToast) - 1] = '\0';
    app.g_toastTicks = 45;
}

static int SaveGameToPath(const wchar_t *path, const SaveState *st) {
    HANDLE hFile = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return 0;

    DWORD written = 0;
    BOOL ok = WriteFile(hFile, st, (DWORD)sizeof(SaveState), &written, NULL);
    BOOL flushed = FlushFileBuffers(hFile);
    CloseHandle(hFile);
    return (ok && flushed && written == sizeof(SaveState)) ? 1 : 0;
}

static int LoadGameFromPath(const wchar_t *path, SaveState *st) {
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    DWORD n=0; uint8_t extra; DWORD tail=0;
    if(f==INVALID_HANDLE_VALUE) return 0;
    memset(st,0,sizeof(*st));
    BOOL ok=ReadFile(f,st,sizeof(*st),&n,NULL);
    BOOL end=ReadFile(f,&extra,1,&tail,NULL);
    CloseHandle(f);
    if(!ok || !end || tail || st->core.magic!=SAVE_MAGIC) return 0;
    if(n==sizeof(*st) && st->core.version==SAVE_VERSION && st->schema==0x53494D32u && st->core.checksum==Checksum(st,sizeof(*st))) return 1;
    if(n==sizeof(PreviousSaveState) && st->core.version==5 && st->core.checksum==Checksum(st,n)) { st->autosave=1; return 1; }
    if(n==sizeof(LegacySaveState) && st->core.version==4 && st->core.checksum==Checksum(&st->core,sizeof(st->core))) {
        st->funds=12000; st->autosave=1;
        for(int r=0;r<MAX_ROOMS;r++) {
            st->roomQuality[r]=ClampInt(st->core.roomStyleSet[r],0,4);
            for(int p=0;p<ROOM_PROPS;p++) st->propQuality[r][p]=ClampInt(st->core.roomProps[r][p].spriteIdx/9,0,4);
        }
        return 1;
    }
    return 0;
}

static void SanitizeLoadedState(const LegacySaveState *st) {
    int maxSet = (SPR_ROOM_SET_COUNT > 0) ? (SPR_ROOM_SET_COUNT - 1) : 0;
    int maxSimSet = (SPR_SIM_SET_COUNT > 0) ? (SPR_SIM_SET_COUNT - 1) : 0;

    app.g_activeSim = ClampInt(st->activeSim, 0, MAX_SIMS - 1);
    app.g_room = (RoomId)ClampInt(st->activeRoom, 0, MAX_ROOMS - 1);
    app.g_gameMinutes = ((st->gameMinutes % (24 * 60)) + (24 * 60)) % (24 * 60);

    for (int r = 0; r < MAX_ROOMS; r++) {
        app.g_roomStyleSet[r] = ClampInt(st->roomStyleSet[r], 0, maxSet);
        for (int p = 0; p < ROOM_PROPS; p++) {
            app.g_roomProps[r][p].spriteIdx = ClampInt(st->roomProps[r][p].spriteIdx, -1, 32767);
            app.g_roomProps[r][p].x = ClampInt(st->roomProps[r][p].x, 92, 228);
            app.g_roomProps[r][p].y = ClampInt(st->roomProps[r][p].y, 124, 163);
            app.g_roomProps[r][p].flipX = st->roomProps[r][p].flipX ? 1 : 0;
        }
    }

    for (int i = 0; i < 4 && i < MAX_SIMS; i++) {
        SimEntity *dst = &app.g_sims[i];
        const SimEntity *src = &st->sims[i];
        memcpy(dst->name, src->name, sizeof(dst->name));
        dst->name[sizeof(dst->name) - 1] = '\0';
        dst->x16 = ClampInt(src->x16, 92 << FIX16_SHIFT, 228 << FIX16_SHIFT);
        dst->y16 = ClampInt(src->y16, 124 << FIX16_SHIFT, 164 << FIX16_SHIFT);
        dst->targetX16 = ClampInt(src->targetX16, 92 << FIX16_SHIFT, 228 << FIX16_SHIFT);
        dst->targetY16 = ClampInt(src->targetY16, 124 << FIX16_SHIFT, 164 << FIX16_SHIFT);
        dst->roomId = ClampInt(src->roomId, 0, MAX_ROOMS - 1);
        dst->baseSlot = ClampInt(src->baseSlot, 0, SPR_SIM_PER_SET - 1);
        dst->outfitSlot = ClampInt(src->outfitSlot, 0, ClampInt(SPR_SIM_PER_SET - 1 - dst->baseSlot, 0, 4));
        dst->setVariant = ClampInt(src->setVariant, 0, maxSimSet);
        dst->portraitBase = ClampInt(src->portraitBase, 9, SPR_UI_COUNT - 1);
        dst->portraitSpan = ClampInt(src->portraitSpan, 1, 3);
        dst->hunger = ClampInt(src->hunger, 0, 100);
        dst->energy = ClampInt(src->energy, 0, 100);
        dst->hygiene = ClampInt(src->hygiene, 0, 100);
        dst->fun = ClampInt(src->fun, 0, 100);
        dst->social = ClampInt(src->social, 0, 100);
        dst->mood = ClampInt(src->mood, 0, MOOD_COUNT - 1);
        dst->task = ClampInt(src->task, TASK_NONE, TASK_RELAX);
        dst->taskTicks = ClampInt(src->taskTicks, 0, 500);
        dst->queueCount = ClampInt(src->queueCount, 0, MAX_QUEUE);
        for (int q = 0; q < MAX_QUEUE; q++) {
            dst->queue[q].task = ClampInt(src->queue[q].task, TASK_EAT, TASK_RELAX);
            dst->queue[q].iconIdx = ClampInt(src->queue[q].iconIdx, 0, SPR_UI_COUNT - 1);
            dst->queue[q].ticksRemaining = ClampInt(src->queue[q].ticksRemaining, 0, 500);
        }
        memcpy(dst->speech, src->speech, sizeof(dst->speech));
        dst->speech[sizeof(dst->speech) - 1] = '\0';
        dst->speechTicks = ClampInt(src->speechTicks, 0, 200);
    }
}

static const wchar_t * const SAVE_SLOTS[3][2]={
 {L"\\Storage Card\\C710_Sims.sav",L"\\Storage Card\\C710_Sims_B.sav"},
 {L"\\My Documents\\C710_Sims.sav",L"\\My Documents\\C710_Sims_B.sav"},
 {L"C710_Sims.sav",L"C710_Sims_B.sav"}};
static int SaveGame(int silent) {
    SaveState st, a,b;
    memset(&st,0,sizeof(st));
    st.core.magic=SAVE_MAGIC; st.core.version=SAVE_VERSION;
    st.core.activeSim=app.g_activeSim; st.core.activeRoom=app.g_room; st.core.gameMinutes=app.g_gameMinutes;
    memcpy(st.core.roomStyleSet,app.g_roomStyleSet,sizeof(app.g_roomStyleSet));
    memcpy(st.core.roomProps,app.g_roomProps,sizeof(app.g_roomProps));
    memcpy(st.core.sims,app.g_sims,sizeof(st.core.sims));
    memcpy(st.sims,app.g_sims,sizeof(st.sims));
    st.schema=0x53494D32u; st.autosave=app.autosave;
    memcpy(st.friendship,app.friendship,sizeof(st.friendship)); memcpy(st.romance,app.romance,sizeof(st.romance));
    memcpy(st.taskTotal,app.taskTotal,sizeof(st.taskTotal)); memcpy(st.lastTask,app.lastTask,sizeof(st.lastTask)); memcpy(st.partner,app.partner,sizeof(st.partner));
    memcpy(st.propQuality,app.g_propQuality,sizeof(app.g_propQuality));
    memcpy(st.roomQuality,app.g_roomQuality,sizeof(app.g_roomQuality));
    st.funds=app.g_funds;
    for(int r=0;r<3;r++) for(int k=0;k<2;k++) if(LoadGameFromPath(SAVE_SLOTS[r][k],&a) && a.generation>app.g_generation) app.g_generation=a.generation;
    if(app.g_generation==UINT32_MAX) {ShowToast("SAVE LIMIT");return 0;}
    st.generation=app.g_generation+1; st.core.checksum=Checksum(&st,sizeof(st));
    for(int r=0;r<3;r++) {
        int va=LoadGameFromPath(SAVE_SLOTS[r][0],&a), vb=LoadGameFromPath(SAVE_SLOTS[r][1],&b);
        int k=!va?0:!vb?1:(a.generation<=b.generation?0:1);
        if(SaveGameToPath(SAVE_SLOTS[r][k],&st) && LoadGameFromPath(SAVE_SLOTS[r][k],&a) && a.generation==st.generation) {
            app.g_generation=st.generation; if(!silent) ShowToast("SAVED"); return 1;
        }
    }
    ShowToast("SAVE FAILED"); return 0;
}
static void LoadGame(void) {
    SaveState best, st; int found=0;
    const wchar_t *legacy[]={L"\\Storage Card\\C710_Sims.sav",L"\\My Documents\\C710_Sims.sav",L"C710_Sims.sav"};
    for(int r=0;r<3;r++) for(int k=0;k<2;k++) if(LoadGameFromPath(SAVE_SLOTS[r][k],&st) && (!found || st.generation>best.generation)) {best=st;found=1;}
    for(int r=0;r<3;r++) if(LoadGameFromPath(legacy[r],&st) && (!found || st.generation>best.generation)){best=st;found=1;}
    { const wchar_t *oldA[]={L"\\Storage Card\\C710_Sims_A.sav",L"\\My Documents\\C710_Sims_A.sav",L"C710_Sims_A.sav"}; for(int r=0;r<3;r++) if(LoadGameFromPath(oldA[r],&st)&&(!found||st.generation>best.generation)){best=st;found=1;} }
    if(!found){ShowToast("NEW GAME / NO SAVE");return;}
    SanitizeLoadedState(&best.core); app.g_generation=best.generation; app.g_funds=ClampInt(best.funds,0,999999);
    for(int r=0;r<MAX_ROOMS;r++) {app.g_roomQuality[r]=ClampInt(best.roomQuality[r],0,4);for(int p=0;p<ROOM_PROPS;p++) app.g_propQuality[r][p]=ClampInt(best.propQuality[r][p],0,4);}
    app.autosave=(best.autosave==0||best.autosave==1||best.autosave==5||best.autosave==10)?best.autosave:1;
    if(best.schema==0x53494D32u) {
        LegacySaveState chunk=best.core;
        /* Validate each saved entity using the existing bounded decoder. */
        SimEntity validated[MAX_SIMS];
        for(int i=0;i<MAX_SIMS;i++) { chunk.sims[0]=best.sims[i]; SanitizeLoadedState(&chunk); validated[i]=app.g_sims[0]; }
        memcpy(app.g_sims,validated,sizeof(validated));
        for(int i=0;i<MAX_SIMS;i++) { app.taskTotal[i]=ClampInt(best.taskTotal[i],0,500); app.lastTask[i]=ClampInt(best.lastTask[i],0,TASK_RELAX); app.partner[i]=ClampInt(best.partner[i],-1,MAX_SIMS-1); for(int j=0;j<MAX_SIMS;j++){app.friendship[i][j]=i==j?0:ClampInt(best.friendship[i][j],-100,100);app.romance[i][j]=i==j?0:ClampInt(best.romance[i][j],-100,100);} }
    }
    ShowToast("LOADED SAVE");
}

/* =========================================================================
 * Sim Helpers, Isometric Floor Clamping, Prop Collision & Autonomy
 * ========================================================================= */
static int RoomShellSpriteIndex(int roomId) {
    int r = ClampInt(roomId, 0, MAX_ROOMS - 1);
    
    int perSet = (SPR_ROOM_PER_SET > 0) ? SPR_ROOM_PER_SET : 4;
    int setIdx = SPR_ROOM_QUALITY_SET_MAP[app.g_roomQuality[r]];
    int slot = ClampInt(ROOM_DEFS[r].shellSlot, 0, perSet - 1);
    return ClampInt(setIdx * perSet + slot, 0, SPR_ROOM_COUNT - 1);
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

static void SetSimSpeech(SimEntity *s, const char *phrase, int ticks) {
    strncpy(s->speech, phrase, sizeof(s->speech) - 1);
    s->speech[sizeof(s->speech) - 1] = '\0';
    s->speechTicks = ticks;
}

static void ApplyOutfitForTask(SimEntity *s, TaskType t) {
    switch (t) {
        case TASK_SLEEP:
            s->outfitSlot = 2;
            break;
        case TASK_WORKOUT:
            s->outfitSlot = 3;
            break;
        case TASK_SHOWER:
            s->outfitSlot = 4;
            break;
        case TASK_SOCIALIZE:
            s->outfitSlot = 1;
            break;
        case TASK_EAT:
        case TASK_RELAX:
        case TASK_NONE:
        default:
            s->outfitSlot = 0;
            break;
    }
}

/* Clamp (px, py) to the walkable isometric floor plane inside the 224x168 room shell */
static void ClampToRoomFloorPlane(int *px, int *py) {
    int y = ClampInt(*py, 124, 163);
    /* Isometric diamond narrows smoothly near top (y=124) and bottom (y=163) */
    int midY = 143;
    int dy = (y > midY) ? (y - midY) : (midY - y);
    int halfSpanX = 68 - ((dy * 24) / 21);
    if (halfSpanX < 34) halfSpanX = 34;
    int x = ClampInt(*px, 160 - halfSpanX, 160 + halfSpanX);
    *px = x;
    *py = y;
}

static void PushClearOfProps(int roomId, int *px, int *py) {
    int r = ClampInt(roomId, 0, MAX_ROOMS - 1);
    const int simHalfW = 7;
    const int simHalfD = 4;

    for (int p = 0; p < ROOM_PROPS; p++) {
        const RoomProp *prop = &app.g_roomProps[r][p];
        const PropFootprint *fp = &ROOM_PROP_FOOTPRINTS[r][p];
        if(prop->spriteIdx<0) continue;
        int dx = *px - prop->x;
        int dy = *py - prop->y;
        int overlapX = (fp->halfW + simHalfW) - (dx < 0 ? -dx : dx);
        int overlapY = (fp->halfD + simHalfD) - (dy < 0 ? -dy : dy);

        if (overlapX > 0 && overlapY > 0) {
            if (overlapY <= overlapX) {
                *py += (dy >= 0) ? overlapY : -overlapY;
            } else {
                *px += (dx >= 0) ? overlapX : -overlapX;
            }
        }
    }

    ClampToRoomFloorPlane(px, py);
}

static void SetWalkableWaypoint(SimEntity *s, int roomId, int wx, int wy) {
    int r = ClampInt(roomId, 0, MAX_ROOMS - 1);
    int tx = wx;
    int ty = wy;
    PushClearOfProps(r, &tx, &ty);
    s->roomId = r;
    s->targetX16 = tx << FIX16_SHIFT;
    s->targetY16 = ty << FIX16_SHIFT;
}

static int SocialPartner(int i);
static void RouteSimForTask(SimEntity *s, TaskType t) {
    switch (t) {
        case TASK_EAT:
            SetWalkableWaypoint(s, ROOM_KITCHEN, ROOM_DEFS[ROOM_KITCHEN].waypointX, ROOM_DEFS[ROOM_KITCHEN].waypointY);
            SetSimSpeech(s, "YUM! YIBS!", 45);
            break;
        case TASK_SHOWER:
            SetWalkableWaypoint(s, ROOM_BATHROOM, ROOM_DEFS[ROOM_BATHROOM].waypointX, ROOM_DEFS[ROOM_BATHROOM].waypointY);
            SetSimSpeech(s, "SPLASH!", 45);
            break;
        case TASK_SLEEP:
            SetWalkableWaypoint(s, ROOM_BEDROOM, ROOM_DEFS[ROOM_BEDROOM].waypointX, ROOM_DEFS[ROOM_BEDROOM].waypointY);
            SetSimSpeech(s, "ZZZ...", 50);
            break;
        case TASK_WORKOUT:
            SetWalkableWaypoint(s, ROOM_LIVING, ROOM_DEFS[ROOM_LIVING].waypointX, ROOM_DEFS[ROOM_LIVING].waypointY);
            SetSimSpeech(s, "PUMP IT!", 45);
            break;
        case TASK_SOCIALIZE:
            { int i=(int)(s-app.g_sims), j=SocialPartner(i); app.partner[i]=j;
            if(j>=0) SetWalkableWaypoint(s,app.g_sims[j].roomId,Fix16ToInt(app.g_sims[j].x16)+12,Fix16ToInt(app.g_sims[j].y16));
            else SetWalkableWaypoint(s,ROOM_LIVING,178,152); }
            SetSimSpeech(s, "SUL SUL!", 50);
            break;
        case TASK_RELAX:
            SetWalkableWaypoint(s, ROOM_LIVING, 128, 148);
            SetSimSpeech(s, "CHILL!", 40);
            break;
        default:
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
        app.taskTotal[s-app.g_sims]=ticks; app.partner[s-app.g_sims]=-1;
        ApplyOutfitForTask(s, t);
        RouteSimForTask(s, t);
    } else if (s->queueCount < MAX_QUEUE) {
        s->queue[s->queueCount].task = t;
        s->queue[s->queueCount].iconIdx = TaskIconIndex(t);
        s->queue[s->queueCount].ticksRemaining = ticks;
        s->queueCount++;
    } else { ShowToast("QUEUE FULL"); }
}

typedef struct { TaskType task; int duration, need, trait, morning, day, evening, night; } TaskDef;
static const int PERSONALITY[4][6]={{8,0,0,24,8,0},{16,8,0,0,12,16},{0,8,0,8,28,12},{0,0,24,0,8,24}};
static const TaskDef TASK_DEFS[]={
 {TASK_EAT,42,0,0,35,10,35,0},{TASK_SHOWER,38,2,1,35,0,10,0},
 {TASK_SLEEP,55,1,2,0,0,5,55},{TASK_WORKOUT,42,3,3,10,30,0,-20},
 {TASK_SOCIALIZE,42,4,4,0,15,40,-15},{TASK_RELAX,42,3,5,0,30,25,0}};
static int SocialPartner(int i) {
    int best=-1, score=-10000;
    for(int j=0;j<MAX_SIMS;j++) if(j!=i && (app.g_sims[j].task==TASK_NONE || app.g_sims[j].task==TASK_SOCIALIZE)) {
        int v=app.friendship[i][j]+(app.g_sims[j].roomId==app.g_sims[i].roomId?80:0)+100-app.g_sims[j].social;
        if(v>score){score=v;best=j;}
    } return best;
}
static void RunAutonomyForSim(SimEntity *s, int simIdx) {
    if(s->task!=TASK_NONE||s->queueCount) return;
    int needs[]={s->hunger,s->energy,s->hygiene,s->fun,s->social};
    int best=65, choice=-1, hour=app.g_gameMinutes/60;
    for(unsigned k=0;k<sizeof(TASK_DEFS)/sizeof(TASK_DEFS[0]);k++) {
        const TaskDef *d=&TASK_DEFS[k]; int deficit=100-needs[d->need];
        int routine=hour>=6&&hour<10?d->morning:hour>=10&&hour<17?d->day:hour>=17&&hour<22?d->evening:d->night;
        int score=deficit*2+routine+PERSONALITY[simIdx%4][d->trait]-d->duration/8-(app.lastTask[simIdx]==(int)d->task?35:0);
        if(needs[d->need]>85) score-=100;
        if(d->task==TASK_WORKOUT && s->energy<30) score-=150;
        if(d->task==TASK_SOCIALIZE && SocialPartner(simIdx)<0) continue;
        if(score>best){best=score;choice=(int)k;}
    }
    if(choice>=0) QueueOrStartTask(s,TASK_DEFS[choice].task,TASK_DEFS[choice].duration);
}
static void StepSimulation(void) {
    if(app.g_paused || app.g_screen != SCREEN_PLAY) {if(app.g_toastTicks>0) app.g_toastTicks--;return;}
    app.g_tick++;
    if ((app.g_tick % 10) == 0) {
        app.g_gameMinutes = (app.g_gameMinutes + 1) % (24 * 60);
    }
    if (app.g_toastTicks > 0) {
        app.g_toastTicks--;
    }

    for (int i = 0; i < MAX_SIMS; i++) {
        SimEntity *s = &app.g_sims[i];

        if (s->speechTicks > 0) {
            s->speechTicks--;
        }

        if (s->task == TASK_NONE && s->queueCount > 0) {
            s->task = s->queue[0].task;
            s->taskTicks = s->queue[0].ticksRemaining;
            app.taskTotal[i]=s->taskTicks; app.partner[i]=-1;
            for (int q = 1; q < s->queueCount; q++) {
                s->queue[q - 1] = s->queue[q];
            }
            s->queueCount--;
            ApplyOutfitForTask(s, (TaskType)s->task);
            RouteSimForTask(s, (TaskType)s->task);
            if(i==app.g_activeSim) app.g_room=(RoomId)s->roomId;
        }

        if (s->task == TASK_NONE && ((app.g_tick + i * 7) % 28) == 0) {
            RunAutonomyForSim(s, i);
        }

        if (s->task != TASK_NONE) {
            ApplyOutfitForTask(s, (TaskType)s->task);
            if (s->taskTicks > 0) s->taskTicks--;
            if (s->taskTicks == 0) {
                if (s->task == TASK_EAT) {
                    s->hunger = ClampInt(s->hunger + 34, 0, 100);
                    SetSimSpeech(s, "OOH BE GAH!", 40);
                } else if (s->task == TASK_SLEEP) {
                    s->energy = ClampInt(s->energy + 42, 0, 100);
                    SetSimSpeech(s, "FRESH!", 35);
                } else if (s->task == TASK_SHOWER) {
                    s->hygiene = ClampInt(s->hygiene + 40, 0, 100);
                    SetSimSpeech(s, "CLEAN!", 35);
                } else if (s->task == TASK_WORKOUT) {
                    s->fun = ClampInt(s->fun + 24, 0, 100);
                    s->energy = ClampInt(s->energy - 10, 0, 100);
                    s->hygiene = ClampInt(s->hygiene - 8, 0, 100);
                    SetSimSpeech(s, "GAINZ!", 35);
                } else if (s->task == TASK_SOCIALIZE) {
                    int j=app.partner[i];
                    if(j>=0 && j<MAX_SIMS && j!=i && app.g_sims[j].roomId==s->roomId && (app.g_sims[j].task==TASK_NONE||app.g_sims[j].task==TASK_SOCIALIZE)) {
                        int delta=(s->mood==MOOD_TENSE||app.g_sims[j].mood==MOOD_TENSE)?-4:8;
                        app.friendship[i][j]=app.friendship[j][i]=ClampInt(app.friendship[i][j]+delta,-100,100);
                        app.romance[i][j]=app.romance[j][i]=ClampInt(app.romance[i][j]+(delta<0?-2:app.friendship[i][j]>40?2:0),-100,100);
                        app.g_sims[j].social=ClampInt(app.g_sims[j].social+16,0,100);
                        s->social=ClampInt(s->social+32,0,100);
                    } else SetSimSpeech(s,"NO COMPANY",35);
                    s->fun = ClampInt(s->fun + 14, 0, 100);
                    SetSimSpeech(s, SIMLISH_PHRASES[(app.g_tick + i) & 7], 45);
                } else if (s->task == TASK_RELAX) {
                    s->fun = ClampInt(s->fun + 28, 0, 100);
                    s->energy = ClampInt(s->energy + 10, 0, 100);
                }
                if(i==app.g_activeSim) PlaySimlishChirp(i+2);
                app.g_funds=ClampInt(app.g_funds+25,0,999999);
                app.lastTask[i]=s->task;
                s->task = TASK_NONE;
                ApplyOutfitForTask(s, TASK_NONE);
            }
        }

        /* 16.16 fixed-point smooth steering toward walkable target */
        int dx16 = s->targetX16 - s->x16;
        int dy16 = s->targetY16 - s->y16;
        if (dx16 != 0) {
            int stepX = dx16 >> 3;
            if (dx16 >= -8192 && dx16 <= 8192) stepX = dx16;
            s->x16 += stepX;
        }
        if (dy16 != 0) {
            int stepY = dy16 >> 3;
            if (dy16 >= -8192 && dy16 <= 8192) stepY = dy16;
            s->y16 += stepY;
        }

        int curX = Fix16ToInt(s->x16);
        int curY = Fix16ToInt(s->y16);
        PushClearOfProps(s->roomId, &curX, &curY);
        if(curX != Fix16ToInt(s->x16)) s->x16 = curX << FIX16_SHIFT;
        if(curY != Fix16ToInt(s->y16)) s->y16 = curY << FIX16_SHIFT;

        if ((app.g_tick % 24) == 0) {
            if (s->task == TASK_NONE) {
                int phase = ((app.g_tick / 24) + i) & 3;
                int ox = (phase == 1) ? 10 : ((phase == 3) ? -10 : 0);
                int oy = (phase == 2) ? 5 : ((phase == 0) ? -4 : 0);
                int baseX = 124 + i * 24;
                int baseY = 142 + (i & 1) * 8;
                SetWalkableWaypoint(s, s->roomId, baseX + ox, baseY + oy);
            }

            s->hunger = ClampInt(s->hunger - 1, 0, 100);
            s->energy = ClampInt(s->energy - 1, 0, 100);
            s->hygiene = ClampInt(s->hygiene - 1, 0, 100);
            s->fun = ClampInt(s->fun - 1, 0, 100);
            s->social = ClampInt(s->social - 1, 0, 100);
        }

        {int old=s->mood; EvaluateMood(s); if(old!=s->mood && i==app.g_activeSim) QueueSound(SOUND_MOOD);}
    }
}

/* =========================================================================
 * Pre-Rendered Room Shell Blit, Y-Sorted Scene & HUD Rendering
 * ========================================================================= */
static void GetTimeOfDayAmbientTint(int minutes, int *mulR, int *mulG, int *mulB) {
    int mins = ((minutes % (24 * 60)) + (24 * 60)) % (24 * 60);
    int hour = mins / 60;
    if (hour >= 6 && hour < 9) {
        /* Warm dawn */
        *mulR = 264; *mulG = 244; *mulB = 232;
    } else if (hour >= 9 && hour < 17) {
        /* Crisp daylight */
        *mulR = 256; *mulG = 256; *mulB = 256;
    } else if (hour >= 17 && hour < 20) {
        /* Golden dusk */
        *mulR = 268; *mulG = 228; *mulB = 212;
    } else {
        /* Calm evening/night */
        *mulR = 204; *mulG = 214; *mulB = 244;
    }
}

static void RenderRoomArchitecture(void) {
    int mulR = 256, mulG = 256, mulB = 256;
    GetTimeOfDayAmbientTint(app.g_gameMinutes, &mulR, &mulG, &mulB);

    int shellIdx = RoomShellSpriteIndex((int)app.g_room);
    BlitRoomShellTinted(SPR_ROOM_BG_DATA[shellIdx], SCREEN_W, SCREEN_H, 0, 0, mulR, mulG, mulB);
    BlitRoomShellTinted(
        SPR_ROOM_DATA[shellIdx],
        SPR_ROOM_W,
        SPR_ROOM_H,
        ROOM_SHELL_X,
        ROOM_SHELL_Y,
        mulR,
        mulG,
        mulB
    );
}

typedef struct { const uint16_t *pixels; const uint8_t *quality; int w,h,perSet,count; } PropCatalog;
static const PropCatalog PROP_CATALOG[]={
 {&SPR_LIVING_DATA[0][0],SPR_LIVING_QUALITY_SET_MAP,SPR_LIVING_W,SPR_LIVING_H,SPR_LIVING_PER_SET,SPR_LIVING_COUNT},
 {&SPR_KITCHEN_DATA[0][0],SPR_KITCHEN_QUALITY_SET_MAP,SPR_KITCHEN_W,SPR_KITCHEN_H,SPR_KITCHEN_PER_SET,SPR_KITCHEN_COUNT},
 {&SPR_BED_DATA[0][0],SPR_BED_QUALITY_SET_MAP,SPR_BED_W,SPR_BED_H,SPR_BED_PER_SET,SPR_BED_COUNT},
 {&SPR_BATH_DATA[0][0],SPR_BATH_QUALITY_SET_MAP,SPR_BATH_W,SPR_BATH_H,SPR_BATH_PER_SET,SPR_BATH_COUNT}};
static int PropSpriteIndex(int r,int p) {
 const PropCatalog *c=&PROP_CATALOG[r];
 return ClampInt(c->quality[app.g_propQuality[r][p]]*c->perSet+app.g_roomProps[r][p].spriteIdx%c->perSet,0,c->count-1);
}
static void Upgrade(int room, int prop) {
    int *q=prop<0?&app.g_roomQuality[room]:&app.g_propQuality[room][prop];
    if(prop>=0 && app.g_roomProps[room][prop].spriteIdx<0){ShowToast("EMPTY SLOT");return;}
    if(*q>=4){ShowToast("MAX QUALITY");return;}
    int cost=QUALITY_COST[*q+1]*(prop<0?3:1);
    if(app.g_funds<cost){ShowToast("NOT ENOUGH FUNDS");return;}
    app.g_funds-=cost; ++*q; QueueSound(SOUND_CASH); ShowToast(ASSET_QUALITY_NAMES[*q]);
}

static void BlitRoomPropSprite(int sIdx,int dx,int dy,int flipX) {
 const PropCatalog *c=&PROP_CATALOG[app.g_room];
 BlitSprite565(c->pixels+sIdx*c->w*c->h,c->w,c->h,dx,dy,flipX,0);
}
static void DrawRoomPropAt(int idx) {
    int r = ClampInt((int)app.g_room, 0, MAX_ROOMS - 1);
    const RoomProp *p = &app.g_roomProps[r][idx];
    const PropFootprint *fp = &ROOM_PROP_FOOTPRINTS[r][idx];
    int sIdx;
    if(p->spriteIdx<0) return;
    sIdx = PropSpriteIndex(r,idx);
    int px = p->x;
    int py = p->y;
    int fx = p->flipX;

    DrawIsoEllipseShadow565(px, py, fp->halfW, fp->halfD);

    const PropCatalog *c=&PROP_CATALOG[r];
    BlitRoomPropSprite(sIdx,px-c->w/2,py-c->h,fx);
}

static void DrawSimAt(int idx, int isActive) {
    const SimEntity *s = &app.g_sims[idx];
    int sprIdx = SimSpriteIndex(s);
    int sx = Fix16ToInt(s->x16);
    int sy = Fix16ToInt(s->y16);
    int drawX = sx - (SPR_SIM_W / 2);
    int drawY = sy - SPR_SIM_H;

    DrawIsoEllipseShadow565(sx, sy, 10, 5);
    BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, drawX, drawY, (idx & 1), 0);

    if (isActive) {
        int bob = ((app.g_tick >> 3) & 3) - 1;
        int pIdx = SimPlumbobIndex(s);
        BlitSprite565(SPR_UI_DATA[pIdx], SPR_UI_W, SPR_UI_H,
            sx - (SPR_UI_W / 2), drawY - SPR_UI_H - 1 + bob, 0, 0);
    }

    if (s->speechTicks > 0 && s->speech[0] != '\0') {
        int tw = MeasureText565(s->speech, 1);
        int bw = tw + 8;
        int bx0 = ClampInt(sx - bw / 2, 4, SCREEN_W - bw - 4);
        int by1 = drawY - (isActive ? (SPR_UI_H + 3) : 3);
        int by0 = ClampInt(by1 - 11, 24, SCREEN_H - 72);
        DrawFrostedPanel(bx0, by0, bx0 + bw, by0 + 11, RGB565(242, 246, 252), 235, RGB565(52, 86, 132));
        DrawText565(bx0 + 4, by0 + 2, s->speech, RGB565(20, 28, 44), ASSET_TRANSPARENT_565, 1);
    }
}

static void RenderSceneSorted(void) {
    RenderItem list[ROOM_PROPS + MAX_SIMS];
    int count = 0;

    for (int i = 0; i < ROOM_PROPS; i++) {
        if(app.g_roomProps[app.g_room][i].spriteIdx<0 || (app.drag && app.dragRoom==(int)app.g_room && app.g_selectedProp==i)) continue;
        list[count].isSim = 0;
        list[count].index = i;
        list[count].sortY = app.g_roomProps[app.g_room][i].y;
        count++;
    }

    for (int i = 0; i < MAX_SIMS; i++) {
        if (app.g_sims[i].roomId == (int)app.g_room) {
            list[count].isSim = 1;
            list[count].index = i;
            list[count].sortY = Fix16ToInt(app.g_sims[i].y16);
            count++;
        }
    }

    for (int i = 1; i < count; i++) {
        RenderItem key = list[i];
        int j = i - 1;
        while (j >= 0 && list[j].sortY > key.sortY) {
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }

    int activeIdx = ClampInt(app.g_activeSim, 0, MAX_SIMS - 1);
    for (int i = 0; i < count; i++) {
        if (list[i].isSim) {
            DrawSimAt(list[i].index, list[i].index == activeIdx);
        } else {
            DrawRoomPropAt(list[i].index);
        }
    }
}

static void RenderSims4HUD(void) {
    /* Top bar: 4 Roommate Chips + Room Title + Clock + CAS / BLD / SAV / EXIT */
    DrawFrostedPanel(2, 2, 318, 22, RGB565(16, 22, 34), 225, RGB565(84, 114, 152));

    int activeIdx = ClampInt(app.g_activeSim, 0, MAX_SIMS - 1);
    SimEntity *active = &app.g_sims[activeIdx];

    for (int i = (activeIdx/4)*4; i < MAX_SIMS && i < (activeIdx/4)*4+4; i++) {
        int cx = 4 + (i%4) * 31;
        int isSel = (i == activeIdx);
        uint16_t chipBg = isSel ? RGB565(56, 138, 216) : RGB565(30, 40, 58);
        uint16_t chipBd = (app.g_sims[i].roomId == (int)app.g_room) ? RGB565(96, 224, 148) : RGB565(104, 134, 174);
        FillRect565(cx, 5, cx + 29, 19, chipBg);
        DrawRectOutline565(cx, 5, cx + 29, 19, chipBd);
        DrawTextCentered565(cx, cx + 29, 9, app.g_sims[i].name, RGB565(246, 250, 255), RGB565(12, 18, 28), 1);
    }

    /* Current Room Pill (x=129..177) */
    FillRect565(129, 5, 177, 19, RGB565(36, 48, 68));
    DrawRectOutline565(129, 5, 177, 19, RGB565(128, 162, 204));
    DrawTextCentered565(129, 177, 9, ROOM_DEFS[app.g_room].code, RGB565(248, 224, 118), RGB565(14, 18, 28), 1);

    /* Clock HH:MM (x=179..208) */
    char clockBuf[8];
    int hh = (app.g_gameMinutes / 60) % 24;
    int mm = app.g_gameMinutes % 60;
    snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d", hh, mm);
    DrawTextCentered565(179, 208, 9, clockBuf, RGB565(198, 220, 246), RGB565(12, 18, 28), 1);

    /* CAS button (x=210..231) */
    uint16_t casBg = (app.g_screen == SCREEN_CAS) ? RGB565(196, 128, 42) : RGB565(44, 62, 88);
    FillRect565(210, 5, 231, 19, casBg);
    DrawRectOutline565(210, 5, 231, 19, RGB565(132, 168, 212));
    DrawTextCentered565(210, 231, 9, "CAS", RGB565(255, 255, 255), RGB565(12, 18, 28), 1);

    /* BLD button (x=233..263) */
    uint16_t bldBg = (app.g_screen == SCREEN_BUILD) ? RGB565(46, 156, 108) : RGB565(44, 62, 88);
    FillRect565(233, 5, 263, 19, bldBg);
    DrawRectOutline565(233, 5, 263, 19, RGB565(132, 168, 212));
    DrawTextCentered565(233, 263, 9, "BLD", RGB565(255, 255, 255), RGB565(12, 18, 28), 1);

    /* SAV button (x=265..291) */
    FillRect565(265, 5, 291, 19, RGB565(42, 112, 168));
    DrawRectOutline565(265, 5, 291, 19, RGB565(132, 168, 212));
    DrawTextCentered565(265, 291, 9, "SAV", RGB565(255, 255, 255), RGB565(12, 18, 28), 1);

    /* Top-right EXIT button (x=293..316) */
    FillRect565(293, 5, 316, 19, RGB565(184, 48, 56));
    DrawRectOutline565(293, 5, 316, 19, RGB565(244, 156, 162));
    DrawTextCentered565(293, 316, 9, "EXIT", RGB565(255, 255, 255), RGB565(24, 8, 10), 1);

    /* Bottom-left Sim Portrait & Needs Card (non-overlapping rows) */
    DrawFrostedPanel(3, 176, 128, 237, RGB565(16, 22, 34), 225, RGB565(92, 122, 160));
    int portraitIdx = SimPortraitIndex(active);
    int plumbobIdx = SimPlumbobIndex(active);

    FillRect565(6, 178, 32, 204, RGB565(28, 36, 52));
    DrawRectOutline565(6, 178, 32, 204, RGB565(132, 164, 206));
    BlitSprite565(SPR_UI_DATA[portraitIdx], SPR_UI_W, SPR_UI_H, 7, 179, 0, 0);

    /* Name & Mood placed cleanly on dedicated rows below portrait & SOC bar */
    DrawTextClipped565(6, 216, 52, active->name, RGB565(250, 252, 255), RGB565(10, 14, 22));
    DrawTextClipped565(6, 226, 52, MOOD_NAMES[ClampInt(active->mood, 0, MOOD_COUNT - 1)],
        RGB565(116, 228, 162), RGB565(10, 14, 22));

    /* Mood Plumbob crystal in top-right of portrait card */
    BlitSprite565(SPR_UI_DATA[plumbobIdx], SPR_UI_W, SPR_UI_H, 102, 177, 0, 0);

    /* 5 Need Bars spaced cleanly above y=214 */
    DrawText565(35, 179, "HNG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 179, 44, 6, active->hunger, RGB565(72, 214, 104));

    DrawText565(35, 186, "NRG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 186, 44, 6, active->energy, RGB565(76, 168, 245));

    DrawText565(35, 193, "HYG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 193, 44, 6, active->hygiene, RGB565(64, 212, 210));

    DrawText565(35, 200, "FUN", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 200, 68, 6, active->fun, RGB565(244, 196, 66));

    DrawText565(35, 207, "SOC", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 207, 68, 6, active->social, RGB565(228, 112, 184));

    DrawFrostedPanel(131,176,211,237,RGB565(20,28,42),230,RGB565(92,118,152));
    char queueLabel[24]; snprintf(queueLabel,sizeof(queueLabel),"%s %d/4",TASK_NAMES[active->task],active->queueCount);
    DrawTextClipped565(133,178,210,queueLabel,RGB565(220,230,245),ASSET_TRANSPARENT_565);
    int total=app.taskTotal[activeIdx]; if(total<active->taskTicks) total=active->taskTicks;
    DrawNeedBar(134,187,74,4,total>0?100*(total-active->taskTicks)/total:0,RGB565(100,220,150));
    for(int q=0;q<MAX_QUEUE;q++) {
        int x=133+q*19; DrawRectOutline565(x,193,x+17,212,RGB565(100,130,165));
        if(q<active->queueCount) { const uint16_t *icon=SPR_UI_DATA[active->queue[q].iconIdx];
            for(int y=0;y<16;y++) for(int k=0;k<16;k++){uint16_t c=icon[(y*SPR_UI_H/16)*SPR_UI_W+k*SPR_UI_W/16];if(c!=ASSET_TRANSPARENT_565)SetPixel565(x+1+k,194+y,c);}
            DrawNeedBar(x+1,209,15,3,0,RGB565(100,220,150));
        }
    }
    int peer=(activeIdx+1)%MAX_SIMS; snprintf(queueLabel,sizeof(queueLabel),"F%+d R%+d",app.friendship[activeIdx][peer],app.romance[activeIdx][peer]);
    DrawTextClipped565(133,215,210,queueLabel,RGB565(220,180,230),ASSET_TRANSPARENT_565);
    if(app.autosave) snprintf(queueLabel,sizeof(queueLabel),"AUTO %uM",app.autosave); else strcpy(queueLabel,"AUTO OFF");
    DrawTextClipped565(133,227,210,queueLabel,RGB565(140,210,250),ASSET_TRANSPARENT_565);
    /* Bottom-right 2x3 Labeled Action & Room Grid */
    DrawFrostedPanel(214, 180, 317, 237, RGB565(18, 25, 38), 220, RGB565(88, 114, 148));

    FillRect565(218, 184, 264, 199, RGB565(54, 156, 86));
    DrawTextCentered565(218, 264, 188, "EAT", RGB565(255, 255, 255), RGB565(12, 24, 14), 1);

    FillRect565(267, 184, 313, 199, RGB565(48, 118, 194));
    DrawTextCentered565(267, 313, 188, "SHOWER", RGB565(255, 255, 255), RGB565(10, 18, 32), 1);

    FillRect565(218, 202, 264, 217, RGB565(68, 104, 198));
    DrawTextCentered565(218, 264, 206, "SLEEP", RGB565(255, 255, 255), RGB565(12, 16, 32), 1);

    FillRect565(267, 202, 313, 217, RGB565(198, 130, 42));
    DrawTextCentered565(267, 313, 206, "GYM", RGB565(255, 255, 255), RGB565(28, 16, 6), 1);

    FillRect565(218, 220, 264, 234, RGB565(184, 78, 146));
    DrawTextCentered565(218, 264, 224, "CHAT", RGB565(255, 255, 255), RGB565(28, 10, 22), 1);

    FillRect565(267, 220, 313, 234, RGB565(152, 106, 44));
    DrawTextCentered565(267, 313, 224, "ROOM>", RGB565(255, 255, 255), RGB565(24, 16, 6), 1);

    if (app.g_toastTicks > 0 && app.g_statusToast[0] != '\0') {
        DrawFrostedPanel(104, 26, 216, 40, RGB565(22, 34, 52), 235, RGB565(124, 224, 168));
        DrawTextCentered565(104, 216, 30, app.g_statusToast, RGB565(255, 255, 255), RGB565(10, 14, 22), 1);
    }
}

/* Build mode uses the existing six persistent furniture slots per room.
 * Purchases are transactional: no funds or world changes until valid release. */
static int FurniturePrice(int index,int quality) {
    int total=100+25*(index%9), q;
    for(q=1;q<=ClampInt(quality,0,4);q++) total+=QUALITY_COST[q];
    return total;
}
static int PlacementValid(int r,int slot,int x,int y) {
    const PropFootprint *f=&ROOM_PROP_FOOTPRINTS[r][slot];
    int k, px,py;
    for(k=0;k<4;k++) {
        int cx=x+(k==0?-f->halfW:k==1?f->halfW:0);
        int cy=y+(k==2?-f->halfD:k==3?f->halfD:0);
        px=cx;py=cy;ClampToRoomFloorPlane(&px,&py);
        if(px!=cx||py!=cy) return 0;
    }
    for(k=0;k<ROOM_PROPS;k++) {
        const RoomProp *p=&app.g_roomProps[r][k];
        const PropFootprint *g=&ROOM_PROP_FOOTPRINTS[r][k];
        if(k!=slot && p->spriteIdx>=0 && x>p->x-f->halfW-g->halfW && x<p->x+f->halfW+g->halfW && y>p->y-f->halfD-g->halfD && y<p->y+f->halfD+g->halfD) return 0;
    }
    for(k=0;k<MAX_SIMS;k++) if(app.g_sims[k].roomId==r) {
        px=Fix16ToInt(app.g_sims[k].x16);py=Fix16ToInt(app.g_sims[k].y16);
        if(x>px-f->halfW-7 && x<px+f->halfW+7 && y>py-f->halfD-4 && y<py+f->halfD+4) return 0;
    }
    return 1;
}
static void BuildButton(int x,int y,int w,const char *label) {
    FillRect565(x,y,x+w,y+19,RGB565(25,40,58));
    DrawRectOutline565(x,y,x+w,y+19,RGB565(130,170,200));
    DrawTextCentered565(x,x+w,y+6,label,RGB565(255,255,255),ASSET_TRANSPARENT_565,1);
}
static void RenderBuild(void) {
    int r=app.g_room, slot=app.g_selectedProp, k;
    const PropCatalog *c=&PROP_CATALOG[r];
    char buf[40];
    FillRect565(0,176,320,240,RGB565(18,26,38));
    snprintf(buf,sizeof(buf),"$%d  SLOT %d",app.g_funds,slot+1);
    DrawText565(4,178,buf,RGB565(255,235,140),ASSET_TRANSPARENT_565,1);
    BuildButton(224,26,42,"DONE");
    BuildButton(2,190,49,"CATALOG"); BuildButton(53,190,36,"FLIP");
    BuildButton(91,190,36,"SELL"); BuildButton(129,190,49,"UP ITEM");
    BuildButton(180,190,49,"UP ROOM"); BuildButton(231,190,35,"NEXT");
    if(app.catalogPage>=(c->count+3)/4) app.catalogPage=0;
    if(app.catalogOpen && !app.drag) {
        FillRect565(2,45,268,174,RGB565(20,30,44));
        for(k=0;k<4;k++) {
            int idx=app.catalogPage*4+k, x=5+k*65;
            if(idx>=c->count) break;
            DrawRectOutline565(x,48,x+62,125,RGB565(120,160,190));
            BlitRoomPropSprite(idx,x+(62-c->w)/2,52,0);
            snprintf(buf,sizeof(buf),"%d $%d",idx+1,FurniturePrice(idx,idx/c->perSet));
            DrawTextClipped565(x+2,112,x+61,buf,RGB565(255,230,150),ASSET_TRANSPARENT_565);
        }
        BuildButton(5,142,48,"PREV"); BuildButton(55,142,48,"NEXT"); BuildButton(170,142,90,"CLOSE");
        snprintf(buf,sizeof(buf),"%d/%d",app.catalogPage+1,(c->count+3)/4);
        DrawText565(110,148,buf,RGB565(255,255,255),ASSET_TRANSPARENT_565,1);
    } else {
        RoomProp *p=&app.g_roomProps[r][slot];
        int x=app.drag?app.dragX:p->x, y=app.drag?app.dragY:p->y;
        const PropFootprint *f=&ROOM_PROP_FOOTPRINTS[r][slot];
        if(app.drag||p->spriteIdx>=0) {
            uint16_t col=PlacementValid(r,slot,x,y)?RGB565(40,255,90):RGB565(255,45,45);
            for(k=-f->halfD;k<=f->halfD;k++) {
                int d=k<0?-k:k, w=f->halfW*(f->halfD-d)/f->halfD;
                FillRect565(x-w,y+k,x-w+2,y+k+1,col);
                FillRect565(x+w,y+k,x+w+2,y+k+1,col);
            }
            if(app.drag) BlitRoomPropSprite(app.buyIndex>=0?app.buyIndex:PropSpriteIndex(r,slot),x-c->w/2,y-c->h,p->flipX);
        }
        DrawText565(4,216,app.drag?"RELEASE TO PLACE":"DRAG ITEM OR OPEN CATALOG",RGB565(220,230,245),ASSET_TRANSPARENT_565,1);
    }
    if(app.g_toastTicks) DrawTextClipped565(4,229,266,app.g_statusToast,RGB565(255,220,130),ASSET_TRANSPARENT_565);
}
static void CancelDrag(void) {app.drag=0;app.buyIndex=-1;}
static void BuildDown(HWND hwnd,int x,int y) {
    int r=app.g_room,slot=app.g_selectedProp,k;
    RoomProp *p=&app.g_roomProps[r][slot];
    const PropCatalog *c=&PROP_CATALOG[r];
    if(y>=26&&y<=45&&x>=224&&x<=266){app.g_screen=SCREEN_PLAY;app.catalogOpen=0;return;}
    if(y>=190&&y<209) {
        if(x<51) {app.catalogOpen=!app.catalogOpen;app.catalogPage=0;}
        else if(x<89&&p->spriteIdx>=0) p->flipX=!p->flipX;
        else if(x<127&&p->spriteIdx>=0) {app.g_funds=ClampInt(app.g_funds+FurniturePrice(p->spriteIdx,app.g_propQuality[r][slot])*3/4,0,999999);p->spriteIdx=-1;QueueSound(SOUND_CASH);ShowToast("SOLD 75%");}
        else if(x<178&&x>=129) Upgrade(r,slot);
        else if(x<229&&x>=180) Upgrade(r,-1);
        else if(x>=231&&x<266) app.g_selectedProp=(slot+1)%ROOM_PROPS;
        return;
    }
    if(app.catalogOpen) {
        int pages=(c->count+3)/4;
        if(y>=142&&y<161) {if(x<53)app.catalogPage=(app.catalogPage+pages-1)%pages;else if(x<103)app.catalogPage=(app.catalogPage+1)%pages;else if(x>=170)app.catalogOpen=0;return;}
        if(y>=48&&y<125&&x>=5&&x<265) {
            int idx=app.catalogPage*4+(x-5)/65;
            if(idx>=c->count)return;
            for(k=0;k<ROOM_PROPS;k++)if(app.g_roomProps[r][k].spriteIdx<0)break;
            if(k==ROOM_PROPS){ShowToast("SELL ITEM FIRST");return;}
            if(app.g_funds<FurniturePrice(idx,idx/c->perSet)){ShowToast("NOT ENOUGH FUNDS");return;}
            app.g_selectedProp=k;app.buyIndex=idx;app.dragDX=0;app.dragDY=0;
            app.catalogOpen=0;app.drag=1;app.dragRoom=r;app.dragX=x;app.dragY=y;SetCapture(hwnd);
        }
        return;
    }
    {int best=-1;for(k=0;k<ROOM_PROPS;k++) {
        RoomProp *q=&app.g_roomProps[r][k];
        if(q->spriteIdx>=0&&x>=q->x-c->w/2&&x<=q->x+c->w/2&&y>=q->y-c->h&&y<=q->y+4&&(best<0||q->y>=app.g_roomProps[r][best].y))best=k;
    }
    if(best>=0){p=&app.g_roomProps[r][best];app.g_selectedProp=best;app.drag=1;app.dragRoom=r;app.buyIndex=-1;app.dragDX=p->x-x;app.dragDY=p->y-y;app.dragX=p->x;app.dragY=p->y;SetCapture(hwnd);}}
}
static void BuildMove(int x,int y) {
    if(app.drag){app.dragX=x+app.dragDX;app.dragY=y+app.dragDY;}
}
static void BuildRelease(int x,int y) {
    int r=app.dragRoom,slot=app.g_selectedProp;
    RoomProp *p=&app.g_roomProps[r][slot];
    if(!app.drag)return;
    BuildMove(x,y);
    if(app.g_screen==SCREEN_BUILD&&(int)app.g_room==r&&PlacementValid(r,slot,app.dragX,app.dragY)) {
        if(app.buyIndex>=0) {
            int q=ClampInt(app.buyIndex/PROP_CATALOG[r].perSet,0,4),cost=FurniturePrice(app.buyIndex,q);
            if(p->spriteIdx>=0||app.g_funds<cost){CancelDrag();return;}
            app.g_funds-=cost;p->spriteIdx=app.buyIndex;p->flipX=0;app.g_propQuality[r][slot]=q;QueueSound(SOUND_CASH);
        }
        p->x=app.dragX;p->y=app.dragY;ShowToast("PLACED");
    } else ShowToast("INVALID PLACEMENT");
    CancelDrag();
}

static void RenderOverlayScreens(void) {
    int activeIdx = ClampInt(app.g_activeSim, 0, MAX_SIMS - 1);
    SimEntity *s = &app.g_sims[activeIdx];

    if (app.g_screen == SCREEN_CAS) {
        DrawFrostedPanel(12, 26, HOME_SAFE_RIGHT, 174, RGB565(16, 22, 34), 240, RGB565(124, 162, 208));
        DrawText565(18, 32, "CAS / REL", RGB565(248, 224, 118), RGB565(10, 14, 22), 1);

        FillRect565(224, 29, 263, 43, RGB565(46, 158, 98));
        DrawRectOutline565(224, 29, 263, 43, RGB565(162, 244, 192));
        DrawTextCentered565(224, 263, 33, "DONE", RGB565(255, 255, 255), RGB565(10, 24, 14), 1);

        if(app.socialTarget) { for(int k=0;k<5 && k<MAX_SIMS;k++){int j=(activeIdx+1+k)%MAX_SIMS; char line[48]; if(j==activeIdx)continue; snprintf(line,sizeof(line),"%s F%+d R%+d",app.g_sims[j].name,app.friendship[activeIdx][j],app.romance[activeIdx][j]);DrawTextClipped565(20,52+k*20,260,line,RGB565(240,220,240),ASSET_TRANSPARENT_565);} return; }
        FillRect565(18, 47, 88, 151, RGB565(26, 34, 50));
        DrawRectOutline565(18, 47, 88, 151, RGB565(108, 142, 184));
        int sprIdx = SimSpriteIndex(s);
        BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, 21, 51, 0, 1);

        FillRect565(18, 154, 36, 169, RGB565(48, 68, 96));
        DrawTextCentered565(18, 36, 158, "<", RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        DrawTextCentered565(36, 70, 158, s->name, RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        FillRect565(70, 154, 88, 169, RGB565(48, 68, 96));
        DrawTextCentered565(70, 88, 158, ">", RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        DrawText565(94, 49, "OUTFIT:", RGB565(186, 206, 232), ASSET_TRANSPARENT_565, 1);
        for (int slot = 0; slot < ClampInt(SPR_SIM_PER_SET-s->baseSlot,1,5); slot++) {
            int bx = 94 + (slot % 3) * 58;
            int by = 60 + (slot / 3) * 34;
            int isCur = (slot == s->outfitSlot);
            uint16_t bg = isCur ? RGB565(64, 144, 224) : RGB565(34, 46, 66);
            uint16_t bd = isCur ? RGB565(250, 214, 82) : RGB565(92, 118, 152);
            FillRect565(bx, by, bx + 54, by + 28, bg);
            DrawRectOutline565(bx, by, bx + 54, by + 28, bd);
            DrawTextCentered565(bx, bx + 54, by + 11, OUTFIT_NAMES[slot], RGB565(255, 255, 255), RGB565(12, 16, 24), 1);
        }

        char lookBuf[24];
        snprintf(lookBuf, sizeof(lookBuf), "LOOK: SET %d", s->setVariant + 1);
        FillRect565(94, 134, 263, 164, RGB565(56, 78, 110));
        DrawRectOutline565(94, 134, 263, 164, RGB565(132, 168, 212));
        DrawTextCentered565(94, 263, 146, lookBuf, RGB565(250, 228, 128), RGB565(12, 16, 24), 1);
    } else if (app.g_screen == SCREEN_BUILD) {
        RenderBuild();
    }
}

static void RenderFrame(void) {
    if(app.shownRoom!=(int)app.g_room && app.shownScreen==SCREEN_PLAY && app.g_screen==SCREEN_PLAY && app.g_dibBits) {
        memcpy(app.oldFrame,app.g_dibBits,sizeof(app.oldFrame)); app.transitionFrame=1;
    }
    app.shownRoom=app.g_room;app.shownScreen=app.g_screen;
    ClearScreen565(RGB565(14, 18, 28));
    RenderRoomArchitecture();
    RenderSceneSorted();
    RenderSims4HUD();
    RenderOverlayScreens();
    /* Five-frame horizontal wipe; only copy the unrevealed scene, not HUD. */
    if(app.transitionFrame && app.g_screen==SCREEN_PLAY) {
        int y, edge=SCREEN_W*app.transitionFrame/5;
        for(y=23;y<176;y++) memcpy(app.g_framebuf+y*SCREEN_W+edge,app.oldFrame+y*SCREEN_W+edge,(SCREEN_W-edge)*sizeof(uint16_t));
        if(++app.transitionFrame>5)app.transitionFrame=0;
    } else app.transitionFrame=0;
}

/* =========================================================================
 * Touch & Hardware Button Input Handling
 * ========================================================================= */
static void HandleTouchDown(HWND hwnd, int x, int y) {

    if(app.drag)return;
    if(app.transitionFrame && y>22 && y<176) return;
    QueueSound(SOUND_CLICK);
    int simSetCount = (SPR_SIM_SET_COUNT > 0) ? SPR_SIM_SET_COUNT : 1;

    /* Top HUD Strip (y=2..22) */
    if (y >= 2 && y <= 22) {
        if (x >= 293 && x <= 318) {
            if(!SaveGame(0)) return;
            PlaySimlishChirp(1);
            DestroyWindow(hwnd);
            return;
        }
        if (x >= 265 && x <= 291) {
            SaveGame(0);
            PlaySimlishChirp(5);
            return;
        }
        if (x >= 233 && x <= 263) {
            app.g_screen = (app.g_screen == SCREEN_BUILD) ? SCREEN_PLAY : SCREEN_BUILD;
            PlaySimlishChirp(3);
            return;
        }
        if (x >= 210 && x <= 231) {
            app.g_screen = (app.g_screen == SCREEN_CAS) ? SCREEN_PLAY : SCREEN_CAS;
            PlaySimlishChirp(4);
            return;
        }
        if (x >= 129 && x <= 177) {
            app.g_room = (RoomId)((app.g_room + 1) % MAX_ROOMS);
            PlaySimlishChirp(2);
            return;
        }
        if (x >= 4 && x <= 127) {
            int idx = (app.g_activeSim/4)*4+(x - 4) / 31;
            if (idx >= 0 && idx < MAX_SIMS) {
                app.g_activeSim = idx;
                app.g_room = (RoomId)ClampInt(app.g_sims[idx].roomId, 0, MAX_ROOMS - 1);
                SetSimSpeech(&app.g_sims[idx], SIMLISH_PHRASES[idx & 7], 36);
                PlaySimlishChirp(idx + 2);
                return;
            }
        }
    }

    /* Modal Overlay Touch Handling (CAS & BUILD) */
    if (app.g_screen == SCREEN_CAS) {
        SimEntity *s = &app.g_sims[ClampInt(app.g_activeSim, 0, MAX_SIMS - 1)];
        if (x >= 224 && x <= 263 && y >= 29 && y <= 43) {
            app.g_screen = SCREEN_PLAY;
            PlaySimlishChirp(6);
            return;
        }
        if(x>=12&&x<220&&y>=26&&y<=43){app.socialTarget=!app.socialTarget;return;}
        if(app.socialTarget)return;
        if (x >= 18 && x <= 36 && y >= 154 && y <= 169) {
            app.g_activeSim = (app.g_activeSim + MAX_SIMS - 1) % MAX_SIMS;
            app.g_room = (RoomId)ClampInt(app.g_sims[app.g_activeSim].roomId, 0, MAX_ROOMS - 1);
            PlaySimlishChirp(2);
            return;
        }
        if (x >= 70 && x <= 88 && y >= 154 && y <= 169) {
            app.g_activeSim = (app.g_activeSim + 1) % MAX_SIMS;
            app.g_room = (RoomId)ClampInt(app.g_sims[app.g_activeSim].roomId, 0, MAX_ROOMS - 1);
            PlaySimlishChirp(4);
            return;
        }
        for (int slot = 0; slot < ClampInt(SPR_SIM_PER_SET-s->baseSlot,1,5); slot++) {
            int bx = 94 + (slot % 3) * 58;
            int by = 60 + (slot / 3) * 34;
            if (x >= bx && x <= bx + 54 && y >= by && y <= by + 28) {
                s->outfitSlot = slot;
                SetSimSpeech(s, OUTFIT_NAMES[slot], 35);
                PlaySimlishChirp(slot + 1);
                return;
            }
        }
        if (x >= 94 && x <= 263 && y >= 134 && y <= 164) {
            s->setVariant = (s->setVariant + 1) % simSetCount;
            PlaySimlishChirp(5);
            return;
        }
        return;
    }

    if (app.g_screen == SCREEN_BUILD) { BuildDown(hwnd,x,y); return; }

    if(x>=133&&x<=208&&y>=193&&y<=212) { SimEntity *a=&app.g_sims[app.g_activeSim]; int q=(x-133)/19; if(q<a->queueCount){for(int k=q+1;k<a->queueCount;k++)a->queue[k-1]=a->queue[k]; --a->queueCount; memset(&a->queue[a->queueCount],0,sizeof(a->queue[0]));ShowToast("ACTION CANCELLED");} return; }
    if(x>=131&&x<=211&&y>=224&&y<=237){app.autosave=app.autosave==0?1:app.autosave==1?5:app.autosave==5?10:0;app.lastSave=GetTickCount();ShowToast("AUTOSAVE CHANGED");return;}
    /* Bottom-left portrait card */
    if (x >= 3 && x <= 128 && y >= 176 && y <= 237) {
        app.g_activeSim = (app.g_activeSim + 1) % MAX_SIMS;
        app.g_room = (RoomId)ClampInt(app.g_sims[app.g_activeSim].roomId, 0, MAX_ROOMS - 1);
        PlaySimlishChirp(app.g_activeSim + 2);
        return;
    }

    /* Bottom-right 2x3 quick action & room switcher grid */
    SimEntity *active = &app.g_sims[ClampInt(app.g_activeSim, 0, MAX_SIMS - 1)];
    if (x >= 214 && x <= 317 && y >= 180 && y <= 237) {
        int col = (x < 265) ? 0 : 1;
        int row = (y < 200) ? 0 : ((y < 218) ? 1 : 2);
        if (row == 0 && col == 0) {
            QueueOrStartTask(active, TASK_EAT, 42);
            app.g_room = (RoomId)active->roomId;
            PlaySimlishChirp(1);
        } else if (row == 0 && col == 1) {
            QueueOrStartTask(active, TASK_SHOWER, 38);
            app.g_room = (RoomId)active->roomId;
            PlaySimlishChirp(2);
        } else if (row == 1 && col == 0) {
            QueueOrStartTask(active, TASK_SLEEP, 55);
            app.g_room = (RoomId)active->roomId;
            PlaySimlishChirp(3);
        } else if (row == 1 && col == 1) {
            QueueOrStartTask(active, TASK_WORKOUT, 42);
            app.g_room = (RoomId)active->roomId;
            PlaySimlishChirp(4);
        } else if (row == 2 && col == 0) {
            QueueOrStartTask(active, TASK_SOCIALIZE, 42);
            app.g_room = (RoomId)active->roomId;
            PlaySimlishChirp(5);
        } else {
            app.g_room = (RoomId)((app.g_room + 1) % MAX_ROOMS);
            PlaySimlishChirp(6);
        }
        return;
    }

    /* Tap directly on a visible Sim in current room to select */
    for (int i = MAX_SIMS - 1; i >= 0; i--) {
        if (app.g_sims[i].roomId != (int)app.g_room) continue;
        int sx = Fix16ToInt(app.g_sims[i].x16);
        int sy = Fix16ToInt(app.g_sims[i].y16);
        int left = sx - (SPR_SIM_W / 2) - 4;
        int right = sx + (SPR_SIM_W / 2) + 4;
        int top = sy - SPR_SIM_H - 4;
        int bottom = sy + 4;
        if (x >= left && x <= right && y >= top && y <= bottom) {
            app.g_activeSim = i;
            SetSimSpeech(&app.g_sims[i], SIMLISH_PHRASES[i & 7], 36);
            PlaySimlishChirp(i + 2);
            return;
        }
    }

    /* Tap directly on a room prop to trigger its associated task */
    for (int p = ROOM_PROPS - 1; p >= 0; p--) {
        const RoomProp *prop = &app.g_roomProps[app.g_room][p];
        if(prop->spriteIdx<0) continue;
        if (x >= prop->x - 16 && x <= prop->x + 16 && y >= prop->y - 28 && y <= prop->y + 6) {
            TaskType pt = ROOM_DEFS[app.g_room].propTapTask[p];
            QueueOrStartTask(active, pt, 40);
            app.g_room=(RoomId)active->roomId;
            PlaySimlishChirp(p + 1);
            return;
        }
    }

    /* Tap walkable floor area inside the room shell to route active Sim */
    if (y >= 118 && y <= 174) {
        SetWalkableWaypoint(active, (int)app.g_room, x, y);
        PlaySimlishChirp(0);
    }
}

static void HandleKeyDown(HWND hwnd, WPARAM vk) {
    SimEntity *active = &app.g_sims[ClampInt(app.g_activeSim, 0, MAX_SIMS - 1)];
    switch (vk) {
        case VK_ESCAPE:
            if(!SaveGame(0)) return;
            DestroyWindow(hwnd);
            break;
        case VK_TAB:
            app.g_activeSim = (app.g_activeSim + 1) % MAX_SIMS;
            app.g_room = (RoomId)ClampInt(app.g_sims[app.g_activeSim].roomId, 0, MAX_ROOMS - 1);
            break;
        case 'R':
            app.g_room = (RoomId)((app.g_room + 1) % MAX_ROOMS);
            break;
        case 'C':
            app.g_screen = (app.g_screen == SCREEN_CAS) ? SCREEN_PLAY : SCREEN_CAS;
            break;
        case 'B':
            app.g_screen = (app.g_screen == SCREEN_BUILD) ? SCREEN_PLAY : SCREEN_BUILD;
            break;
        case 'P': app.g_paused=!app.g_paused; ShowToast(app.g_paused?"PAUSED":"RESUMED"); break;
        case 'S':
            SaveGame(0);
            break;
        case VK_LEFT:
            if (app.g_screen == SCREEN_CAS) {
                int n=ClampInt(SPR_SIM_PER_SET-active->baseSlot,1,5); active->outfitSlot=(active->outfitSlot+n-1)%n;
            } else if (app.g_screen == SCREEN_BUILD) {
                app.g_selectedProp = (app.g_selectedProp + ROOM_PROPS - 1) % ROOM_PROPS;
            } else {
                int nx = Fix16ToInt(active->targetX16) - 8;
                int ny = Fix16ToInt(active->targetY16);
                SetWalkableWaypoint(active, active->roomId, nx, ny);
            }
            break;
        case VK_RIGHT:
            if (app.g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 1) % ClampInt(SPR_SIM_PER_SET-active->baseSlot,1,5);
            } else if (app.g_screen == SCREEN_BUILD) {
                app.g_selectedProp = (app.g_selectedProp + 1) % ROOM_PROPS;
            } else {
                int nx = Fix16ToInt(active->targetX16) + 8;
                int ny = Fix16ToInt(active->targetY16);
                SetWalkableWaypoint(active, active->roomId, nx, ny);
            }
            break;
        case VK_UP: {
            int nx = Fix16ToInt(active->targetX16);
            int ny = Fix16ToInt(active->targetY16) - 8;
            SetWalkableWaypoint(active, active->roomId, nx, ny);
            break;
        }
        case VK_DOWN: {
            int nx = Fix16ToInt(active->targetX16);
            int ny = Fix16ToInt(active->targetY16) + 8;
            SetWalkableWaypoint(active, active->roomId, nx, ny);
            break;
        }
        default:
            break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            memset(&app.g_bmi, 0, sizeof(app.g_bmi));
            app.g_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            app.g_bmi.bmiHeader.biWidth = SCREEN_W;
            app.g_bmi.bmiHeader.biHeight = -SCREEN_H;
            app.g_bmi.bmiHeader.biPlanes = 1;
            app.g_bmi.bmiHeader.biBitCount = 16;
            app.g_bmi.bmiHeader.biCompression = BI_RGB;

            HDC hdc = GetDC(hwnd);
            if(!hdc) return -1;
            app.g_memdc = CreateCompatibleDC(hdc);
            app.g_dib = CreateDIBSection(hdc, &app.g_bmi, DIB_RGB_COLORS, &app.g_dibBits, NULL, 0);
            if (app.g_dib && app.g_memdc) {
                SelectObject(app.g_memdc, app.g_dib);
            }
            ReleaseDC(hwnd, hdc);
            if(!app.g_memdc || !app.g_dib || !app.g_dibBits){if(app.g_memdc) DeleteDC(app.g_memdc);if(app.g_dib) DeleteObject(app.g_dib);app.g_memdc=NULL;app.g_dib=NULL;return -1;}

            InitDefaultSims();
            for(int r=0;r<MAX_ROOMS;r++) for(int p=0;p<ROOM_PROPS;p++) app.g_propQuality[r][p]=app.g_roomProps[r][p].spriteIdx/9;
            app.buyIndex=-1;app.shownRoom=-1;app.shownScreen=-1;
            InitAudioEngine();
            LoadGame();
            app.lastSave=GetTickCount();
            RenderFrame();
            if (app.g_dibBits) {
                memcpy(app.g_dibBits, app.g_framebuf, sizeof(app.g_framebuf));
            }
            if(!SetTimer(hwnd, 1, 50, NULL)){ShutdownAudioEngine();DeleteDC(app.g_memdc);DeleteObject(app.g_dib);app.g_memdc=NULL;app.g_dib=NULL;return -1;}
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_CLOSE: if(SaveGame(0)) DestroyWindow(hwnd); return 0;
        case WM_TIMER:
            PumpAudio();
            StepSimulation();
            if(app.autosave && (DWORD)(GetTickCount()-app.lastSave)>=app.autosave*60000u){app.lastSave=GetTickCount();SaveGame(1);}
            RenderFrame();
            if (app.g_dibBits) {
                memcpy(app.g_dibBits, app.g_framebuf, sizeof(app.g_framebuf));
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (app.g_memdc) {
                BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, app.g_memdc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            HandleTouchDown(hwnd, (int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam));
            return 0;
        case WM_MOUSEMOVE:
            if(app.drag) BuildMove((int)(short)LOWORD(lParam),(int)(short)HIWORD(lParam));
            return 0;
        case WM_LBUTTONUP:
            if(app.drag){BuildRelease((int)(short)LOWORD(lParam),(int)(short)HIWORD(lParam));ReleaseCapture();}
            return 0;
        case WM_CAPTURECHANGED:
            if(app.drag) CancelDrag();
            return 0;
        case WM_CANCELMODE:
            if(app.drag){CancelDrag();ReleaseCapture();} return 0;
        case WM_KEYDOWN:
            if(app.drag){CancelDrag();ReleaseCapture();}
            HandleKeyDown(hwnd, wParam);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            ShutdownAudioEngine();
            if (app.g_memdc) DeleteDC(app.g_memdc);
            if (app.g_dib) DeleteObject(app.g_dib);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    const wchar_t *clsName = L"C710SimsClass";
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
        0, clsName, L"C710 Sims",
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
