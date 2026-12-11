/*
 * C710_Gemini_Sims.c
 * Mitac Mio C710 DigiWalker (320x240 RGB565, ARM920T / ARMv4T, Windows CE .NET 4.2)
 * Dual-Set (_1 / _2) 4-Roommate Isometric Life Simulator
 *
 * Implements:
 * - Zero-flicker 5x7 embedded bitmap font engine with safe clipping & non-overlapping HUD
 * - Isometric corner walls, wainscoting, baseboards, time-of-day sky window & tiled diamond floors
 * - Alpha-blended 2:1 isometric ellipse shadows via Blend565
 * - Unified Painter's Algorithm Y-depth sorting + furniture footprint collision & walkable waypoints
 * - True 4-room multi-roommate autonomy & camera-follow roommate switching
 * - Home-icon-safe CAS Studio & Build/Shop Mode, packed checksummed SaveState persistence
 *   with \Storage Card flush & fallbacks, dynamic waveOut audio, and strict -Wall -Wextra compliance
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
#define SIM_COUNT     4
#define MAX_QUEUE     4
#define ROOM_PROPS    6
#define FIX16_SHIFT   16
#define FIX16_ONE     (1 << FIX16_SHIFT)
#define SAVE_MAGIC    0x314D4953u  /* "SIM1" */
#define SAVE_VERSION  3u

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
    int32_t baseSlot;      /* 0 or 5 within sheet set */
    int32_t outfitSlot;    /* 0 Casual, 1 Formal, 2 Sleepwear, 3 Athletic, 4 Swimwear */
    int32_t setVariant;    /* 0 (_1) or 1 (_2) */
    int32_t portraitBase;  /* Base index in SPR_UI_DATA[9..16] */
    int32_t portraitSpan;  /* Number of portrait variants (3, 3, 1, 1) */
    int32_t hunger;        /* 0..100 */
    int32_t energy;        /* 0..100 */
    int32_t hygiene;       /* 0..100 */
    int32_t fun;           /* 0..100 */
    int32_t social;        /* 0..100 */
    int32_t mood;          /* 0..4 -> SPR_UI_DATA[0..4] */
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
    int32_t floorVariant[ROOM_COUNT];
    RoomProp roomProps[ROOM_COUNT][ROOM_PROPS];
    SimEntity sims[SIM_COUNT];
} SaveState;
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

static const char *ROOM_NAMES[ROOM_COUNT] = {
    "LIVING", "KITCHEN", "BEDROOM", "BATH"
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

static const PropFootprint ROOM_PROP_FOOTPRINTS[ROOM_COUNT][ROOM_PROPS] = {
    { { 16, 7 }, { 14, 7 }, { 15, 7 }, { 12, 6 }, { 14, 7 }, { 10, 6 } },
    { { 15, 7 }, { 15, 7 }, { 15, 7 }, { 15, 7 }, { 12, 6 }, { 10, 6 } },
    { { 18, 8 }, { 15, 7 }, { 11, 6 }, { 11, 6 }, { 13, 6 }, { 12, 6 } },
    { { 16, 7 }, { 13, 7 }, { 12, 6 }, { 13, 7 }, { 12, 6 }, { 10, 6 } }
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

static HMODULE g_hWaveLib = NULL;
static void *g_hWaveOut = NULL;
static PFN_waveOutOpen pWaveOutOpen = NULL;
static PFN_waveOutPrepareHeader pWaveOutPrepareHeader = NULL;
static PFN_waveOutWrite pWaveOutWrite = NULL;
static PFN_waveOutUnprepareHeader pWaveOutUnprepareHeader = NULL;
static PFN_waveOutReset pWaveOutReset = NULL;
static PFN_waveOutClose pWaveOutClose = NULL;
static PCM_WAVEHDR g_waveHdr;
static uint8_t g_pcmBuf[PCM_SAMPLES];
static int g_wavePrepared = 0;

static void InitAudioEngine(void) {
    g_hWaveLib = LoadLibraryW(L"coredll.dll");
    if (!g_hWaveLib) {
        g_hWaveLib = LoadLibraryW(L"winmm.dll");
    }
    if (!g_hWaveLib) return;

#ifdef _WIN32_WCE
    pWaveOutOpen = (PFN_waveOutOpen)GetProcAddressW(g_hWaveLib, L"waveOutOpen");
    pWaveOutPrepareHeader = (PFN_waveOutPrepareHeader)GetProcAddressW(g_hWaveLib, L"waveOutPrepareHeader");
    pWaveOutWrite = (PFN_waveOutWrite)GetProcAddressW(g_hWaveLib, L"waveOutWrite");
    pWaveOutUnprepareHeader = (PFN_waveOutUnprepareHeader)GetProcAddressW(g_hWaveLib, L"waveOutUnprepareHeader");
    pWaveOutReset = (PFN_waveOutReset)GetProcAddressW(g_hWaveLib, L"waveOutReset");
    pWaveOutClose = (PFN_waveOutClose)GetProcAddressW(g_hWaveLib, L"waveOutClose");
#else
    pWaveOutOpen = (PFN_waveOutOpen)GetProcAddress(g_hWaveLib, "waveOutOpen");
    pWaveOutPrepareHeader = (PFN_waveOutPrepareHeader)GetProcAddress(g_hWaveLib, "waveOutPrepareHeader");
    pWaveOutWrite = (PFN_waveOutWrite)GetProcAddress(g_hWaveLib, "waveOutWrite");
    pWaveOutUnprepareHeader = (PFN_waveOutUnprepareHeader)GetProcAddress(g_hWaveLib, "waveOutUnprepareHeader");
    pWaveOutReset = (PFN_waveOutReset)GetProcAddress(g_hWaveLib, "waveOutReset");
    pWaveOutClose = (PFN_waveOutClose)GetProcAddress(g_hWaveLib, "waveOutClose");
#endif

    if (!pWaveOutOpen || !pWaveOutPrepareHeader || !pWaveOutWrite) return;

    PCM_WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = 1; /* WAVE_FORMAT_PCM */
    wf.nChannels = 1;
    wf.nSamplesPerSec = PCM_RATE;
    wf.wBitsPerSample = 8;
    wf.nBlockAlign = 1;
    wf.nAvgBytesPerSec = PCM_RATE;

    if (pWaveOutOpen(&g_hWaveOut, 0xFFFFFFFFu, &wf, 0, 0, 0) != 0) {
        g_hWaveOut = NULL;
    }
}

static void PlaySimlishChirp(int pitchCode) {
    if (!g_hWaveOut || !pWaveOutWrite || !pWaveOutPrepareHeader) return;

    if (g_wavePrepared) {
        if (pWaveOutReset) pWaveOutReset(g_hWaveOut);
        if (pWaveOutUnprepareHeader) pWaveOutUnprepareHeader(g_hWaveOut, &g_waveHdr, sizeof(g_waveHdr));
        g_wavePrepared = 0;
    }

    int basePeriod = 18 + (pitchCode & 7) * 3;
    for (int i = 0; i < PCM_SAMPLES; i++) {
        int syllable = (i < 480) ? 0 : 1;
        int period = basePeriod + (syllable ? -4 : 3) + ((i >> 6) & 3);
        if (period < 8) period = 8;
        int phase = (i % period) < (period >> 1) ? 28 : -28;
        int env = 128;
        if (i > 440 && i < 520) {
            phase = 0;
        } else if (i > 900) {
            phase = (phase * (PCM_SAMPLES - i)) / 200;
        }
        g_pcmBuf[i] = (uint8_t)(env + phase);
    }

    memset(&g_waveHdr, 0, sizeof(g_waveHdr));
    g_waveHdr.lpData = (char *)g_pcmBuf;
    g_waveHdr.dwBufferLength = PCM_SAMPLES;

    if (pWaveOutPrepareHeader(g_hWaveOut, &g_waveHdr, sizeof(g_waveHdr)) == 0) {
        g_wavePrepared = 1;
        if (pWaveOutWrite(g_hWaveOut, &g_waveHdr, sizeof(g_waveHdr)) != 0) {
            if (pWaveOutUnprepareHeader) {
                pWaveOutUnprepareHeader(g_hWaveOut, &g_waveHdr, sizeof(g_waveHdr));
            }
            g_wavePrepared = 0;
        }
    }
}

static void ShutdownAudioEngine(void) {
    if (g_hWaveOut) {
        if (pWaveOutReset) pWaveOutReset(g_hWaveOut);
        if (g_wavePrepared && pWaveOutUnprepareHeader) {
            pWaveOutUnprepareHeader(g_hWaveOut, &g_waveHdr, sizeof(g_waveHdr));
            g_wavePrepared = 0;
        }
        if (pWaveOutClose) pWaveOutClose(g_hWaveOut);
        g_hWaveOut = NULL;
    }
    if (g_hWaveLib) {
        FreeLibrary(g_hWaveLib);
        g_hWaveLib = NULL;
    }
    pWaveOutOpen = NULL;
    pWaveOutPrepareHeader = NULL;
    pWaveOutWrite = NULL;
    pWaveOutUnprepareHeader = NULL;
    pWaveOutReset = NULL;
    pWaveOutClose = NULL;
}

/* =========================================================================
 * Global Framebuffer & Simulation State
 * ========================================================================= */
static uint16_t g_framebuf[SCREEN_W * SCREEN_H];
static BITMAPINFO g_bmi;
static HBITMAP g_dib = NULL;
static HDC g_memdc = NULL;
static void *g_dibBits = NULL;

static RoomId g_room = ROOM_LIVING;
static ScreenMode g_screen = SCREEN_PLAY;
static int g_activeSim = 0;
static int g_tick = 0;
static int g_gameMinutes = 540; /* Starts at 09:00 AM */
static int g_selectedProp = 0;
static int g_floorVariant[ROOM_COUNT] = { 0, 0, 0, 0 };
static char g_statusToast[28] = "";
static int g_toastTicks = 0;

/* Uses both _1 (0..8) and _2 (9..17) sets across all 4 rooms */
static RoomProp g_roomProps[ROOM_COUNT][ROOM_PROPS] = {
    /* ROOM_LIVING */
    {
        {  0,  78, 114, 0 },
        {  2, 178, 112, 0 },
        {  5, 248, 118, 0 },
        {  6, 126, 140, 0 },
        {  9, 218, 148, 1 },
        {  8,  58, 144, 0 }
    },
    /* ROOM_KITCHEN */
    {
        {  0,  74, 114, 0 },
        {  1, 152, 112, 0 },
        {  2, 226, 114, 0 },
        {  3, 128, 140, 0 },
        {  6, 206, 148, 0 },
        {  4, 254, 132, 0 }
    },
    /* ROOM_BEDROOM */
    {
        {  0, 134, 116, 0 },
        {  1,  72, 114, 0 },
        {  2, 216, 114, 0 },
        {  3,  74, 144, 0 },
        {  4, 236, 146, 0 },
        {  5, 184, 140, 0 }
    },
    /* ROOM_BATHROOM */
    {
        {  0,  82, 114, 0 },
        {  1, 166, 112, 0 },
        {  2, 238, 114, 0 },
        {  3, 126, 140, 0 },
        {  5, 212, 148, 0 },
        {  7,  60, 144, 0 }
    }
};

/* 4 roommates living across the 4 rooms */
static SimEntity g_sims[SIM_COUNT] = {
    {
        "ALEX",
        116 << FIX16_SHIFT, 136 << FIX16_SHIFT,
        116 << FIX16_SHIFT, 136 << FIX16_SHIFT,
        ROOM_LIVING,
        0, 3, 0,
        9, 3,
        78, 84, 90, 82, 76,
        MOOD_ENERGIZED,
        TASK_WORKOUT, 55,
        { { TASK_EAT, 5, 35 }, { TASK_SHOWER, 6, 30 } }, 2,
        "SUL SUL!", 50
    },
    {
        "LEO",
        164 << FIX16_SHIFT, 134 << FIX16_SHIFT,
        164 << FIX16_SHIFT, 134 << FIX16_SHIFT,
        ROOM_KITCHEN,
        5, 0, 0,
        12, 3,
        64, 76, 85, 88, 84,
        MOOD_INSPIRED,
        TASK_EAT, 45,
        { { TASK_SOCIALIZE, 8, 35 } }, 1,
        "YIBS!", 45
    },
    {
        "LIAM",
        192 << FIX16_SHIFT, 152 << FIX16_SHIFT,
        192 << FIX16_SHIFT, 152 << FIX16_SHIFT,
        ROOM_LIVING,
        0, 0, 1,
        15, 1,
        82, 80, 88, 79, 86,
        MOOD_HAPPY,
        TASK_SOCIALIZE, 48,
        { { TASK_RELAX, 7, 35 } }, 1,
        "DAG DAG!", 55
    },
    {
        "RYAN",
        142 << FIX16_SHIFT, 138 << FIX16_SHIFT,
        142 << FIX16_SHIFT, 138 << FIX16_SHIFT,
        ROOM_BEDROOM,
        5, 2, 1,
        16, 1,
        68, 42, 74, 77, 73,
        MOOD_UNCOMFORTABLE,
        TASK_SLEEP, 60,
        { { TASK_SHOWER, 6, 30 } }, 1,
        "ZZZ...", 40
    }
};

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

static uint16_t Lerp565(uint16_t c0, uint16_t c1, int num, int den) {
    if (den <= 0 || num <= 0) return c0;
    if (num >= den) return c1;

    uint32_t r0 = (c0 >> 11) & 0x1Fu;
    uint32_t g0 = (c0 >> 5) & 0x3Fu;
    uint32_t b0 = c0 & 0x1Fu;

    uint32_t r1 = (c1 >> 11) & 0x1Fu;
    uint32_t g1 = (c1 >> 5) & 0x3Fu;
    uint32_t b1 = c1 & 0x1Fu;

    uint32_t rr = r0 + (((int)r1 - (int)r0) * num) / den;
    uint32_t rg = g0 + (((int)g1 - (int)g0) * num) / den;
    uint32_t rb = b0 + (((int)b1 - (int)b0) * num) / den;

    return (uint16_t)((rr << 11) | (rg << 5) | rb);
}

static void ClearScreen565(uint16_t col) {
    uint32_t pair = ((uint32_t)col << 16) | (uint32_t)col;
    uint32_t *dst32 = (uint32_t *)g_framebuf;
    int pairs = (SCREEN_W * SCREEN_H) / 2;
    for (int i = 0; i < pairs; i++) {
        dst32[i] = pair;
    }
}

static void SetPixel565(int x, int y, uint16_t col) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) {
        g_framebuf[y * SCREEN_W + x] = col;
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

static void DrawLine565(int x0, int y0, int x1, int y1, uint16_t col) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        SetPixel565(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err << 1;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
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

static void DrawIsoEllipseShadow565(int cx, int cy, int rx, int ry) {
    if (rx <= 0 || ry <= 0) return;
    uint16_t shadowCol = RGB565(10, 14, 22);
    int rx2 = rx * rx;
    int ry2 = ry * ry;

    for (int dy = -ry; dy <= ry; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= SCREEN_H) continue;
        uint16_t *row = &g_framebuf[py * SCREEN_W];
        int termY = (dy * dy * rx2) / ry2;
        if (termY > rx2) continue;

        for (int dx = -rx; dx <= rx; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= SCREEN_W) continue;
            int dist2 = dx * dx + termY;
            if (dist2 <= rx2) {
                /* Soft radial falloff from center (alpha ~ 96) toward rim (~ 20) */
                int falloff = 96 - ((dist2 * 76) / rx2);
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
        uint16_t *row = &g_framebuf[y * SCREEN_W];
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
        if (py < 0 || py >= SCREEN_H) continue;
        int sy = scale2x ? (oy >> 1) : oy;
        if (sy < 0 || sy >= sh) continue;
        const uint16_t *srow = &spr[sy * sw];
        uint16_t *drow = &g_framebuf[py * SCREEN_W];

        for (int ox = 0; ox < outW; ox++) {
            int px = dx + ox;
            if (px < 0 || px >= SCREEN_W) continue;
            int rawX = scale2x ? (ox >> 1) : ox;
            int sx = flipX ? (sw - 1 - rawX) : rawX;
            if (sx < 0 || sx >= sw) continue;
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

/* =========================================================================
 * Packed SaveState Checksum & Persistence (\Storage Card with fallback)
 * ========================================================================= */
static uint32_t ComputeSaveChecksum(const SaveState *st) {
    const uint8_t *bytes = (const uint8_t *)st;
    size_t offsetOfChecksum = offsetof(SaveState, checksum);
    uint32_t hash = 2166136261u; /* FNV-1a 32-bit */

    for (size_t i = 0; i < sizeof(SaveState); i++) {
        if (i >= offsetOfChecksum && i < offsetOfChecksum + sizeof(st->checksum)) {
            continue;
        }
        hash ^= (uint32_t)bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

static void ShowToast(const char *msg) {
    strncpy(g_statusToast, msg, sizeof(g_statusToast) - 1);
    g_statusToast[sizeof(g_statusToast) - 1] = '\0';
    g_toastTicks = 45;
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
    HANDLE hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return 0;

    DWORD bytesRead = 0;
    BOOL ok = ReadFile(hFile, st, (DWORD)sizeof(SaveState), &bytesRead, NULL);
    CloseHandle(hFile);
    if (!ok || bytesRead != sizeof(SaveState)) return 0;
    if (st->magic != SAVE_MAGIC || st->version != SAVE_VERSION) return 0;
    if (st->checksum != ComputeSaveChecksum(st)) return 0;
    return 1;
}

static void SanitizeLoadedState(const SaveState *st) {
    g_activeSim = ClampInt(st->activeSim, 0, SIM_COUNT - 1);
    g_room = (RoomId)ClampInt(st->activeRoom, 0, ROOM_COUNT - 1);
    g_gameMinutes = ((st->gameMinutes % (24 * 60)) + (24 * 60)) % (24 * 60);

    for (int r = 0; r < ROOM_COUNT; r++) {
        g_floorVariant[r] = st->floorVariant[r] ? 1 : 0;
        for (int p = 0; p < ROOM_PROPS; p++) {
            g_roomProps[r][p].spriteIdx = ClampInt(st->roomProps[r][p].spriteIdx, 0, 17);
            g_roomProps[r][p].x = ClampInt(st->roomProps[r][p].x, 44, 276);
            g_roomProps[r][p].y = ClampInt(st->roomProps[r][p].y, 108, 162);
            g_roomProps[r][p].flipX = st->roomProps[r][p].flipX ? 1 : 0;
        }
    }

    for (int i = 0; i < SIM_COUNT; i++) {
        SimEntity *dst = &g_sims[i];
        const SimEntity *src = &st->sims[i];
        memcpy(dst->name, src->name, sizeof(dst->name));
        dst->name[sizeof(dst->name) - 1] = '\0';
        dst->x16 = ClampInt(src->x16, 48 << FIX16_SHIFT, 272 << FIX16_SHIFT);
        dst->y16 = ClampInt(src->y16, 114 << FIX16_SHIFT, 168 << FIX16_SHIFT);
        dst->targetX16 = ClampInt(src->targetX16, 48 << FIX16_SHIFT, 272 << FIX16_SHIFT);
        dst->targetY16 = ClampInt(src->targetY16, 114 << FIX16_SHIFT, 168 << FIX16_SHIFT);
        dst->roomId = ClampInt(src->roomId, 0, ROOM_COUNT - 1);
        dst->baseSlot = ClampInt(src->baseSlot, 0, 5);
        dst->outfitSlot = ClampInt(src->outfitSlot, 0, 4);
        dst->setVariant = src->setVariant ? 1 : 0;
        dst->portraitBase = ClampInt(src->portraitBase, 9, 16);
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
            dst->queue[q].task = ClampInt(src->queue[q].task, TASK_NONE, TASK_RELAX);
            dst->queue[q].iconIdx = ClampInt(src->queue[q].iconIdx, 0, SPR_UI_COUNT - 1);
            dst->queue[q].ticksRemaining = ClampInt(src->queue[q].ticksRemaining, 0, 500);
        }
        memcpy(dst->speech, src->speech, sizeof(dst->speech));
        dst->speech[sizeof(dst->speech) - 1] = '\0';
        dst->speechTicks = ClampInt(src->speechTicks, 0, 200);
    }
}

static void SaveGame(int silent) {
    SaveState st;
    memset(&st, 0, sizeof(st));
    st.magic = SAVE_MAGIC;
    st.version = SAVE_VERSION;
    st.activeSim = (int32_t)g_activeSim;
    st.activeRoom = (int32_t)g_room;
    st.gameMinutes = (int32_t)g_gameMinutes;
    for (int r = 0; r < ROOM_COUNT; r++) {
        st.floorVariant[r] = (int32_t)g_floorVariant[r];
        for (int p = 0; p < ROOM_PROPS; p++) {
            st.roomProps[r][p] = g_roomProps[r][p];
        }
    }
    for (int i = 0; i < SIM_COUNT; i++) {
        st.sims[i] = g_sims[i];
    }
    st.checksum = ComputeSaveChecksum(&st);

    if (SaveGameToPath(L"\\Storage Card\\C710_Gemini_Sims.sav", &st)) {
        if (!silent) ShowToast("SAVED TO SD!");
    } else if (SaveGameToPath(L"\\My Documents\\C710_Gemini_Sims.sav", &st) ||
               SaveGameToPath(L"C710_Gemini_Sims.sav", &st)) {
        if (!silent) ShowToast("SAVED LOCAL!");
    } else {
        if (!silent) ShowToast("SAVE FAILED");
    }
}

static void LoadGame(void) {
    SaveState st;
    if (LoadGameFromPath(L"\\Storage Card\\C710_Gemini_Sims.sav", &st) ||
        LoadGameFromPath(L"\\My Documents\\C710_Gemini_Sims.sav", &st) ||
        LoadGameFromPath(L"C710_Gemini_Sims.sav", &st)) {
        SanitizeLoadedState(&st);
        ShowToast("LOADED SAVE!");
    }
}

/* =========================================================================
 * Sim Helpers, Waypoints, Furniture Collision & Autonomy
 * ========================================================================= */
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

static void PushClearOfProps(int roomId, int *px, int *py) {
    int r = ClampInt(roomId, 0, ROOM_COUNT - 1);
    const int simHalfW = 7;
    const int simHalfD = 4;

    for (int p = 0; p < ROOM_PROPS; p++) {
        const RoomProp *prop = &g_roomProps[r][p];
        const PropFootprint *fp = &ROOM_PROP_FOOTPRINTS[r][p];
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

    *px = ClampInt(*px, 52, 268);
    *py = ClampInt(*py, 116, 166);
}

static void SetWalkableWaypoint(SimEntity *s, int roomId, int wx, int wy) {
    int r = ClampInt(roomId, 0, ROOM_COUNT - 1);
    int tx = ClampInt(wx, 52, 268);
    int ty = ClampInt(wy, 116, 166);
    PushClearOfProps(r, &tx, &ty);
    s->roomId = r;
    s->targetX16 = tx << FIX16_SHIFT;
    s->targetY16 = ty << FIX16_SHIFT;
}

static void RouteSimForTask(SimEntity *s, TaskType t) {
    switch (t) {
        case TASK_EAT:
            SetWalkableWaypoint(s, ROOM_KITCHEN, 128, 152);
            SetSimSpeech(s, "YUM! YIBS!", 45);
            break;
        case TASK_SHOWER:
            SetWalkableWaypoint(s, ROOM_BATHROOM, 154, 150);
            SetSimSpeech(s, "SPLASH!", 45);
            break;
        case TASK_SLEEP:
            SetWalkableWaypoint(s, ROOM_BEDROOM, 152, 148);
            SetSimSpeech(s, "ZZZ...", 50);
            break;
        case TASK_WORKOUT:
            SetWalkableWaypoint(s, ROOM_LIVING, 156, 152);
            SetSimSpeech(s, "PUMP IT!", 45);
            break;
        case TASK_SOCIALIZE:
            SetWalkableWaypoint(s, ROOM_LIVING, 184, 154);
            SetSimSpeech(s, "SUL SUL!", 50);
            break;
        case TASK_RELAX:
            SetWalkableWaypoint(s, ROOM_LIVING, 108, 150);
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
        ApplyOutfitForTask(s, t);
        RouteSimForTask(s, t);
    } else if (s->queueCount < MAX_QUEUE) {
        s->queue[s->queueCount].task = t;
        s->queue[s->queueCount].iconIdx = TaskIconIndex(t);
        s->queue[s->queueCount].ticksRemaining = ticks;
        s->queueCount++;
    }
}

static void RunAutonomyForSim(SimEntity *s, int simIdx) {
    if (s->task != TASK_NONE || s->queueCount > 0) return;

    if (s->hunger < 45) {
        QueueOrStartTask(s, TASK_EAT, 42);
    } else if (s->hygiene < 45) {
        QueueOrStartTask(s, TASK_SHOWER, 38);
    } else if (s->energy < 38) {
        QueueOrStartTask(s, TASK_SLEEP, 55);
    } else if (s->social < 50) {
        QueueOrStartTask(s, TASK_SOCIALIZE, 42);
    } else if (s->fun < 52) {
        QueueOrStartTask(s, (simIdx & 1) ? TASK_RELAX : TASK_WORKOUT, 42);
    }
}

static void StepSimulation(void) {
    g_tick++;
    if ((g_tick % 10) == 0) {
        g_gameMinutes = (g_gameMinutes + 1) % (24 * 60);
    }
    if (g_toastTicks > 0) {
        g_toastTicks--;
    }

    for (int i = 0; i < SIM_COUNT; i++) {
        SimEntity *s = &g_sims[i];

        if (s->speechTicks > 0) {
            s->speechTicks--;
        }

        if (s->task == TASK_NONE && s->queueCount > 0) {
            s->task = s->queue[0].task;
            s->taskTicks = s->queue[0].ticksRemaining;
            for (int q = 1; q < s->queueCount; q++) {
                s->queue[q - 1] = s->queue[q];
            }
            s->queueCount--;
            ApplyOutfitForTask(s, (TaskType)s->task);
            RouteSimForTask(s, (TaskType)s->task);
        }

        if (s->task == TASK_NONE && ((g_tick + i * 7) % 28) == 0) {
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
                    s->social = ClampInt(s->social + 32, 0, 100);
                    s->fun = ClampInt(s->fun + 14, 0, 100);
                    SetSimSpeech(s, SIMLISH_PHRASES[(g_tick + i) & 7], 45);
                } else if (s->task == TASK_RELAX) {
                    s->fun = ClampInt(s->fun + 28, 0, 100);
                    s->energy = ClampInt(s->energy + 10, 0, 100);
                }
                s->task = TASK_NONE;
                ApplyOutfitForTask(s, TASK_NONE);
            }
        }

        /* 16.16 fixed-point smooth steering toward walkable target */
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

        int curX = Fix16ToInt(s->x16);
        int curY = Fix16ToInt(s->y16);
        PushClearOfProps(s->roomId, &curX, &curY);
        s->x16 = curX << FIX16_SHIFT;
        s->y16 = curY << FIX16_SHIFT;

        if ((g_tick % 24) == 0) {
            if (s->task == TASK_NONE) {
                int phase = ((g_tick / 24) + i) & 3;
                int ox = (phase == 1) ? 10 : ((phase == 3) ? -10 : 0);
                int oy = (phase == 2) ? 6 : ((phase == 0) ? -4 : 0);
                int baseX = 96 + i * 42;
                int baseY = 148 + (i & 1) * 10;
                SetWalkableWaypoint(s, s->roomId, baseX + ox, baseY + oy);
            }

            s->hunger = ClampInt(s->hunger - 1, 0, 100);
            s->energy = ClampInt(s->energy - 1, 0, 100);
            s->hygiene = ClampInt(s->hygiene - 1, 0, 100);
            s->fun = ClampInt(s->fun - 1, 0, 100);
            s->social = ClampInt(s->social - 1, 0, 100);
        }

        EvaluateMood(s);
    }
}

/* =========================================================================
 * Isometric Architecture, Y-Sorted Scene & HUD Rendering
 * ========================================================================= */
static uint16_t GetTimeOfDaySkyColor(int minutes, int rowNorm_0_16) {
    int mins = ((minutes % (24 * 60)) + (24 * 60)) % (24 * 60);
    int hour = mins / 60;
    uint16_t topCol, botCol;

    if (hour >= 6 && hour < 9) {
        /* Dawn */
        topCol = RGB565(96, 148, 214);
        botCol = RGB565(242, 174, 124);
    } else if (hour >= 9 && hour < 17) {
        /* Crisp daylight */
        topCol = RGB565(88, 168, 238);
        botCol = RGB565(178, 224, 248);
    } else if (hour >= 17 && hour < 20) {
        /* Golden dusk */
        topCol = RGB565(64, 78, 148);
        botCol = RGB565(232, 126, 86);
    } else {
        /* Night */
        topCol = RGB565(14, 22, 48);
        botCol = RGB565(34, 52, 88);
    }

    return Lerp565(topCol, botCol, ClampInt(rowNorm_0_16, 0, 16), 16);
}

static void RenderRoomArchitecture(void) {
    uint16_t wallLeftTop, wallLeftBot, wallRightTop, wallRightBot, wainscotCol, trimCol;
    if (g_room == ROOM_LIVING) {
        wallLeftTop  = RGB565(68, 82, 108);
        wallLeftBot  = RGB565(50, 62, 84);
        wallRightTop = RGB565(56, 68, 92);
        wallRightBot = RGB565(40, 50, 70);
        wainscotCol  = RGB565(104, 78, 56);
        trimCol      = RGB565(154, 122, 92);
    } else if (g_room == ROOM_KITCHEN) {
        wallLeftTop  = RGB565(84, 96, 88);
        wallLeftBot  = RGB565(64, 74, 68);
        wallRightTop = RGB565(72, 82, 76);
        wallRightBot = RGB565(54, 62, 58);
        wainscotCol  = RGB565(178, 174, 164);
        trimCol      = RGB565(126, 130, 136);
    } else if (g_room == ROOM_BEDROOM) {
        wallLeftTop  = RGB565(72, 68, 98);
        wallLeftBot  = RGB565(52, 48, 74);
        wallRightTop = RGB565(58, 56, 82);
        wallRightBot = RGB565(42, 40, 62);
        wainscotCol  = RGB565(88, 70, 60);
        trimCol      = RGB565(142, 118, 98);
    } else {
        wallLeftTop  = RGB565(68, 98, 116);
        wallLeftBot  = RGB565(50, 76, 92);
        wallRightTop = RGB565(56, 82, 98);
        wallRightBot = RGB565(40, 62, 76);
        wainscotCol  = RGB565(176, 198, 212);
        trimCol      = RGB565(128, 158, 178);
    }

    /* Sloped isometric corner back walls meeting at x=160 */
    for (int x = 16; x < 160; x++) {
        int topY = 46 - ((x - 16) * 16) / 144;
        int botY = 112 - ((x - 16) * 18) / 144;
        int wainY = botY - 14;
        int span = (wainY > topY) ? (wainY - topY) : 1;
        for (int y = topY; y < wainY; y++) {
            SetPixel565(x, y, Lerp565(wallLeftTop, wallLeftBot, y - topY, span));
        }
        FillRect565(x, wainY, x + 1, botY, wainscotCol);
        SetPixel565(x, topY, trimCol);
        SetPixel565(x, wainY, trimCol);
        SetPixel565(x, botY, RGB565(24, 20, 18));
    }
    for (int x = 160; x <= 304; x++) {
        int topY = 30 + ((x - 160) * 16) / 144;
        int botY = 94 + ((x - 160) * 18) / 144;
        int wainY = botY - 14;
        int span = (wainY > topY) ? (wainY - topY) : 1;
        for (int y = topY; y < wainY; y++) {
            SetPixel565(x, y, Lerp565(wallRightTop, wallRightBot, y - topY, span));
        }
        FillRect565(x, wainY, x + 1, botY, wainscotCol);
        SetPixel565(x, topY, trimCol);
        SetPixel565(x, wainY, trimCol);
        SetPixel565(x, botY, RGB565(24, 20, 18));
    }
    DrawLine565(160, 30, 160, 94, trimCol);

    /* Time-of-day sky window with frame, mullions, glass sheen, and sill on left wall */
    uint16_t frameCol = RGB565(224, 228, 236);
    uint16_t sillCol  = RGB565(242, 245, 250);
    for (int wx = 78; wx <= 126; wx++) {
        int wyTop = 50 - ((wx - 78) * 6) / 48;
        int wyBot = wyTop + 26;
        int winH = (wyBot > wyTop + 1) ? (wyBot - wyTop - 1) : 1;
        for (int wy = wyTop + 1; wy < wyBot; wy++) {
            uint16_t sky = GetTimeOfDaySkyColor(g_gameMinutes, ((wy - wyTop) * 16) / winH);
            /* Subtle diagonal glass reflection highlight */
            if (((wx + wy) & 15) == 0) {
                sky = Blend565(sky, RGB565(255, 255, 255), 48);
            }
            SetPixel565(wx, wy, sky);
        }
        SetPixel565(wx, wyTop, frameCol);
        SetPixel565(wx, wyBot, frameCol);
        SetPixel565(wx, wyBot + 1, sillCol);
        SetPixel565(wx, (wyTop + wyBot) >> 1, frameCol);
    }
    DrawLine565(78, 50, 78, 77, frameCol);
    DrawLine565(102, 47, 102, 74, frameCol);
    DrawLine565(126, 44, 126, 71, frameCol);

    /* Framed artwork on right back wall */
    uint16_t artFrame = RGB565(228, 194, 112);
    for (int px = 194; px <= 234; px++) {
        int pyTop = 44 + ((px - 194) * 5) / 40;
        int pyBot = pyTop + 22;
        for (int py = pyTop + 1; py < pyBot; py++) {
            uint16_t artCol = (py < ((pyTop + pyBot) >> 1))
                ? RGB565(122, 168, 212)
                : RGB565(112, 152, 92);
            SetPixel565(px, py, artCol);
        }
        SetPixel565(px, pyTop, artFrame);
        SetPixel565(px, pyBot, artFrame);
    }
    DrawLine565(194, 44, 194, 66, artFrame);
    DrawLine565(234, 49, 234, 71, artFrame);

    /* Isometric diamond floor tessellation (2:1 half-tile step dx=24, dy=16) */
    int baseFloor = ClampInt((int)g_room, 0, SPR_FLOOR_PER_SET - 1);
    int altFloor = ClampInt(baseFloor + SPR_FLOOR_PER_SET, 0, SPR_FLOOR_COUNT - 1);
    int fIdx = g_floorVariant[g_room] ? altFloor : baseFloor;

    int stepX = SPR_FLOOR_W / 2;
    int stepY = SPR_FLOOR_H / 2;
    for (int row = 0; row < 6; row++) {
        int offset = (row & 1) ? stepX : 0;
        for (int col = 0; col < 7; col++) {
            int fx = 4 + col * SPR_FLOOR_W + offset;
            int fy = 94 + row * stepY;
            BlitSprite565(SPR_FLOOR_DATA[fIdx], SPR_FLOOR_W, SPR_FLOOR_H, fx, fy, 0, 0);
        }
    }
}

static void DrawRoomPropAt(int idx) {
    int r = ClampInt((int)g_room, 0, ROOM_COUNT - 1);
    const RoomProp *p = &g_roomProps[r][idx];
    const PropFootprint *fp = &ROOM_PROP_FOOTPRINTS[r][idx];
    int sIdx = ClampInt(p->spriteIdx, 0, 17);
    int px = p->x;
    int py = p->y;
    int fx = p->flipX;

    DrawIsoEllipseShadow565(px, py, fp->halfW, fp->halfD);

    if (g_room == ROOM_LIVING) {
        BlitSprite565(SPR_LIVING_DATA[sIdx], SPR_LIVING_W, SPR_LIVING_H,
            px - (SPR_LIVING_W / 2), py - SPR_LIVING_H, fx, 0);
    } else if (g_room == ROOM_KITCHEN) {
        BlitSprite565(SPR_KITCHEN_DATA[sIdx], SPR_KITCHEN_W, SPR_KITCHEN_H,
            px - (SPR_KITCHEN_W / 2), py - SPR_KITCHEN_H, fx, 0);
    } else if (g_room == ROOM_BEDROOM) {
        BlitSprite565(SPR_BED_DATA[sIdx], SPR_BED_W, SPR_BED_H,
            px - (SPR_BED_W / 2), py - SPR_BED_H, fx, 0);
    } else {
        BlitSprite565(SPR_BATH_DATA[sIdx], SPR_BATH_W, SPR_BATH_H,
            px - (SPR_BATH_W / 2), py - SPR_BATH_H, fx, 0);
    }
}

static void DrawSimAt(int idx, int isActive) {
    const SimEntity *s = &g_sims[idx];
    int sprIdx = SimSpriteIndex(s);
    int sx = Fix16ToInt(s->x16);
    int sy = Fix16ToInt(s->y16);
    int drawX = sx - (SPR_SIM_W / 2);
    int drawY = sy - SPR_SIM_H;

    /* Alpha-blended 2:1 isometric ground shadow */
    DrawIsoEllipseShadow565(sx, sy, 10, 5);
    BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, drawX, drawY, (idx & 1), 0);

    if (isActive) {
        int bob = ((g_tick >> 3) & 3) - 1;
        int pIdx = SimPlumbobIndex(s);
        BlitSprite565(SPR_UI_DATA[pIdx], SPR_UI_W, SPR_UI_H,
            sx - (SPR_UI_W / 2), drawY - SPR_UI_H - 1 + bob, 0, 0);
    }

    /* Floating Simlish speech bubble */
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
    RenderItem list[ROOM_PROPS + SIM_COUNT];
    int count = 0;

    for (int i = 0; i < ROOM_PROPS; i++) {
        list[count].isSim = 0;
        list[count].index = i;
        list[count].sortY = g_roomProps[g_room][i].y;
        count++;
    }

    for (int i = 0; i < SIM_COUNT; i++) {
        if (g_sims[i].roomId == (int)g_room) {
            list[count].isSim = 1;
            list[count].index = i;
            list[count].sortY = Fix16ToInt(g_sims[i].y16);
            count++;
        }
    }

    /* Insertion sort back-to-front by ground Y baseline */
    for (int i = 1; i < count; i++) {
        RenderItem key = list[i];
        int j = i - 1;
        while (j >= 0 && list[j].sortY > key.sortY) {
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }

    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);
    for (int i = 0; i < count; i++) {
        if (list[i].isSim) {
            DrawSimAt(list[i].index, list[i].index == activeIdx);
        } else {
            DrawRoomPropAt(list[i].index);
        }
    }
}

static void RenderSims4HUD(void) {
    /* Top bar: 4 Roommate Chips + Room Title + Clock + CAS / BUILD / SAVE / EXIT */
    DrawFrostedPanel(2, 2, 318, 22, RGB565(16, 22, 34), 225, RGB565(84, 114, 152));

    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);
    SimEntity *active = &g_sims[activeIdx];

    for (int i = 0; i < SIM_COUNT; i++) {
        int cx = 4 + i * 31;
        int isSel = (i == activeIdx);
        uint16_t chipBg = isSel ? RGB565(56, 138, 216) : RGB565(30, 40, 58);
        uint16_t chipBd = (g_sims[i].roomId == (int)g_room) ? RGB565(96, 224, 148) : RGB565(104, 134, 174);
        FillRect565(cx, 5, cx + 29, 19, chipBg);
        DrawRectOutline565(cx, 5, cx + 29, 19, chipBd);
        DrawTextCentered565(cx, cx + 29, 9, g_sims[i].name, RGB565(246, 250, 255), RGB565(12, 18, 28), 1);
    }

    /* Current Room Pill (x=129..177) */
    FillRect565(129, 5, 177, 19, RGB565(36, 48, 68));
    DrawRectOutline565(129, 5, 177, 19, RGB565(128, 162, 204));
    DrawTextCentered565(129, 177, 9, ROOM_NAMES[g_room], RGB565(248, 224, 118), RGB565(14, 18, 28), 1);

    /* Clock HH:MM (x=179..208) */
    char clockBuf[8];
    int hh = (g_gameMinutes / 60) % 24;
    int mm = g_gameMinutes % 60;
    snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d", hh, mm);
    DrawTextCentered565(179, 208, 9, clockBuf, RGB565(198, 220, 246), RGB565(12, 18, 28), 1);

    /* CAS button (x=210..231) */
    uint16_t casBg = (g_screen == SCREEN_CAS) ? RGB565(196, 128, 42) : RGB565(44, 62, 88);
    FillRect565(210, 5, 231, 19, casBg);
    DrawRectOutline565(210, 5, 231, 19, RGB565(132, 168, 212));
    DrawTextCentered565(210, 231, 9, "CAS", RGB565(255, 255, 255), RGB565(12, 18, 28), 1);

    /* BUILD button (x=233..263) */
    uint16_t bldBg = (g_screen == SCREEN_BUILD) ? RGB565(46, 156, 108) : RGB565(44, 62, 88);
    FillRect565(233, 5, 263, 19, bldBg);
    DrawRectOutline565(233, 5, 263, 19, RGB565(132, 168, 212));
    DrawTextCentered565(233, 263, 9, "BLD", RGB565(255, 255, 255), RGB565(12, 18, 28), 1);

    /* SAVE button (x=265..291) */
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

    FillRect565(6, 179, 32, 205, RGB565(28, 36, 52));
    DrawRectOutline565(6, 179, 32, 205, RGB565(132, 164, 206));
    BlitSprite565(SPR_UI_DATA[portraitIdx], SPR_UI_W, SPR_UI_H, 7, 180, 0, 0);

    /* Name & Mood stacked cleanly on dedicated lines below portrait */
    DrawTextClipped565(6, 208, 52, active->name, RGB565(250, 252, 255), RGB565(10, 14, 22));
    DrawTextClipped565(6, 218, 52, MOOD_NAMES[ClampInt(active->mood, 0, MOOD_COUNT - 1)],
        RGB565(116, 228, 162), RGB565(10, 14, 22));

    /* Mood Plumbob crystal in top-right of portrait card */
    BlitSprite565(SPR_UI_DATA[plumbobIdx], SPR_UI_W, SPR_UI_H, 102, 178, 0, 0);

    /* 5 Need Bars spaced cleanly without touching mood text */
    DrawText565(35, 180, "HNG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 180, 44, 6, active->hunger, RGB565(72, 214, 104));

    DrawText565(35, 188, "NRG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 188, 44, 6, active->energy, RGB565(76, 168, 245));

    DrawText565(35, 196, "HYG", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 196, 44, 6, active->hygiene, RGB565(64, 212, 210));

    DrawText565(35, 204, "FUN", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 204, 68, 6, active->fun, RGB565(244, 196, 66));

    DrawText565(35, 212, "SOC", RGB565(186, 202, 224), ASSET_TRANSPARENT_565, 1);
    DrawNeedBar(55, 212, 68, 6, active->social, RGB565(228, 112, 184));

    /* Bottom-center Action Queue Panel with unambiguous room label */
    DrawFrostedPanel(131, 184, 211, 237, RGB565(20, 28, 42), 215, RGB565(92, 118, 152));
    DrawTextCentered565(131, 211, 187, "QUEUE", RGB565(178, 198, 226), ASSET_TRANSPARENT_565, 1);
    if (active->task != TASK_NONE) {
        DrawRectOutline565(134, 197, 160, 223, RGB565(112, 228, 156));
        BlitSprite565(SPR_UI_DATA[TaskIconIndex((TaskType)active->task)], SPR_UI_W, SPR_UI_H, 135, 198, 0, 0);
    }
    for (int q = 0; q < active->queueCount && q < 2; q++) {
        int qx = 162 + q * 24;
        BlitSprite565(SPR_UI_DATA[active->queue[q].iconIdx], SPR_UI_W, SPR_UI_H, qx, 198, 0, 0);
    }

    char simRoomLabel[16];
    int sRoom = ClampInt(active->roomId, 0, ROOM_COUNT - 1);
    snprintf(simRoomLabel, sizeof(simRoomLabel), "AT:%s", ROOM_NAMES[sRoom]);
    DrawTextCentered565(131, 211, 226, simRoomLabel, RGB565(134, 206, 248), ASSET_TRANSPARENT_565, 1);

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

    /* Status toast banner when saving/loading */
    if (g_toastTicks > 0 && g_statusToast[0] != '\0') {
        DrawFrostedPanel(104, 26, 216, 40, RGB565(22, 34, 52), 235, RGB565(124, 224, 168));
        DrawTextCentered565(104, 216, 30, g_statusToast, RGB565(255, 255, 255), RGB565(10, 14, 22), 1);
    }
}

static void RenderOverlayScreens(void) {
    int activeIdx = ClampInt(g_activeSim, 0, SIM_COUNT - 1);
    SimEntity *s = &g_sims[activeIdx];

    /* Keep modal panels & right-column controls inside HOME_SAFE_RIGHT (x <= 268) */
    if (g_screen == SCREEN_CAS) {
        DrawFrostedPanel(12, 26, HOME_SAFE_RIGHT, 174, RGB565(16, 22, 34), 240, RGB565(124, 162, 208));
        DrawText565(18, 32, "CAS STUDIO", RGB565(248, 224, 118), RGB565(10, 14, 22), 1);

        /* DONE button clear of right-edge Home icon */
        FillRect565(224, 29, 263, 43, RGB565(46, 158, 98));
        DrawRectOutline565(224, 29, 263, 43, RGB565(162, 244, 192));
        DrawTextCentered565(224, 263, 33, "DONE", RGB565(255, 255, 255), RGB565(10, 24, 14), 1);

        /* 2x Zoomed Character Preview Box */
        FillRect565(18, 47, 88, 151, RGB565(26, 34, 50));
        DrawRectOutline565(18, 47, 88, 151, RGB565(108, 142, 184));
        int sprIdx = SimSpriteIndex(s);
        BlitSprite565(SPR_SIM_DATA[sprIdx], SPR_SIM_W, SPR_SIM_H, 21, 51, 0, 1);

        /* < PREV / NEXT > Roommate Switcher */
        FillRect565(18, 154, 36, 169, RGB565(48, 68, 96));
        DrawTextCentered565(18, 36, 158, "<", RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        DrawTextCentered565(36, 70, 158, s->name, RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        FillRect565(70, 154, 88, 169, RGB565(48, 68, 96));
        DrawTextCentered565(70, 88, 158, ">", RGB565(255, 255, 255), ASSET_TRANSPARENT_565, 1);

        /* 5 Labeled Outfit Buttons inside x=94..263 */
        DrawText565(94, 49, "OUTFIT:", RGB565(186, 206, 232), ASSET_TRANSPARENT_565, 1);
        for (int slot = 0; slot < 5; slot++) {
            int bx = 94 + (slot % 3) * 58;
            int by = 60 + (slot / 3) * 34;
            int isCur = (slot == s->outfitSlot);
            uint16_t bg = isCur ? RGB565(64, 144, 224) : RGB565(34, 46, 66);
            uint16_t bd = isCur ? RGB565(250, 214, 82) : RGB565(92, 118, 152);
            FillRect565(bx, by, bx + 54, by + 28, bg);
            DrawRectOutline565(bx, by, bx + 54, by + 28, bd);
            DrawTextCentered565(bx, bx + 54, by + 11, OUTFIT_NAMES[slot], RGB565(255, 255, 255), RGB565(12, 16, 24), 1);
        }

        /* Variant Toggle (_1 vs _2 Look) */
        FillRect565(94, 134, 263, 164, RGB565(56, 78, 110));
        DrawRectOutline565(94, 134, 263, 164, RGB565(132, 168, 212));
        DrawTextCentered565(94, 263, 146, s->setVariant ? "LOOK: SET 2" : "LOOK: SET 1",
            RGB565(250, 228, 128), RGB565(12, 16, 24), 1);
    } else if (g_screen == SCREEN_BUILD) {
        DrawFrostedPanel(12, 26, HOME_SAFE_RIGHT, 174, RGB565(16, 22, 34), 240, RGB565(124, 162, 208));
        DrawText565(18, 32, "BUILD & SHOP", RGB565(116, 234, 168), RGB565(10, 14, 22), 1);

        /* DONE button clear of right-edge Home icon */
        FillRect565(224, 29, 263, 43, RGB565(46, 158, 98));
        DrawRectOutline565(224, 29, 263, 43, RGB565(162, 244, 192));
        DrawTextCentered565(224, 263, 33, "DONE", RGB565(255, 255, 255), RGB565(10, 24, 14), 1);

        /* 6 Room Prop Slot Cards (x=18..184) */
        for (int i = 0; i < 6; i++) {
            int bx = 18 + (i % 3) * 56;
            int by = 48 + (i / 3) * 58;
            int isSel = (i == g_selectedProp);
            uint16_t bd = isSel ? RGB565(82, 234, 148) : RGB565(84, 108, 138);
            FillRect565(bx, by, bx + 52, by + 52, RGB565(30, 40, 56));
            DrawRectOutline565(bx, by, bx + 52, by + 52, bd);

            int sIdx = ClampInt(g_roomProps[g_room][i].spriteIdx, 0, 17);
            int fx = g_roomProps[g_room][i].flipX;
            if (g_room == ROOM_LIVING) {
                BlitSprite565(SPR_LIVING_DATA[sIdx], SPR_LIVING_W, SPR_LIVING_H, bx + 5, by + 5, fx, 0);
            } else if (g_room == ROOM_KITCHEN) {
                BlitSprite565(SPR_KITCHEN_DATA[sIdx], SPR_KITCHEN_W, SPR_KITCHEN_H, bx + 7, by + 5, fx, 0);
            } else if (g_room == ROOM_BEDROOM) {
                BlitSprite565(SPR_BED_DATA[sIdx], SPR_BED_W, SPR_BED_H, bx + 3, by + 3, fx, 0);
            } else {
                BlitSprite565(SPR_BATH_DATA[sIdx], SPR_BATH_W, SPR_BATH_H, bx + 7, by + 5, fx, 0);
            }
        }

        /* Right-hand Customization Controls inside x=190..263 (clear of Home icon) */
        FillRect565(190, 50, 263, 76, RGB565(52, 96, 156));
        DrawRectOutline565(190, 50, 263, 76, RGB565(132, 168, 212));
        DrawTextCentered565(190, 263, 60, "NEXT ITEM", RGB565(255, 255, 255), RGB565(12, 16, 24), 1);

        FillRect565(190, 84, 263, 110, RGB565(52, 96, 156));
        DrawRectOutline565(190, 84, 263, 110, RGB565(132, 168, 212));
        DrawTextCentered565(190, 263, 94, "FLIP ITEM", RGB565(255, 255, 255), RGB565(12, 16, 24), 1);

        FillRect565(190, 118, 263, 144, RGB565(146, 104, 48));
        DrawRectOutline565(190, 118, 263, 144, RGB565(234, 198, 128));
        DrawTextCentered565(190, 263, 128, "SWAP FLR", RGB565(255, 255, 255), RGB565(20, 14, 6), 1);
    }
}

static void RenderFrame(void) {
    ClearScreen565(RGB565(14, 18, 28));
    RenderRoomArchitecture();
    RenderSceneSorted();
    RenderSims4HUD();
    RenderOverlayScreens();
}

/* =========================================================================
 * Touch & Hardware Button Input Handling
 * ========================================================================= */
static void HandleTouchDown(HWND hwnd, int x, int y) {
    /* Top HUD Strip (y=2..22) */
    if (y >= 2 && y <= 22) {
        /* Top-right EXIT button */
        if (x >= 293 && x <= 318) {
            SaveGame(1);
            PlaySimlishChirp(1);
            DestroyWindow(hwnd);
            return;
        }
        /* SAV button */
        if (x >= 265 && x <= 291) {
            SaveGame(0);
            PlaySimlishChirp(5);
            return;
        }
        /* BLD button */
        if (x >= 233 && x <= 263) {
            g_screen = (g_screen == SCREEN_BUILD) ? SCREEN_PLAY : SCREEN_BUILD;
            PlaySimlishChirp(3);
            return;
        }
        /* CAS button */
        if (x >= 210 && x <= 231) {
            g_screen = (g_screen == SCREEN_CAS) ? SCREEN_PLAY : SCREEN_CAS;
            PlaySimlishChirp(4);
            return;
        }
        /* Room pill -> cycle room */
        if (x >= 129 && x <= 177) {
            g_room = (RoomId)((g_room + 1) % ROOM_COUNT);
            PlaySimlishChirp(2);
            return;
        }
        /* 4 Roommate chips -> select roommate AND follow camera to their room */
        if (x >= 4 && x <= 127) {
            int idx = (x - 4) / 31;
            if (idx >= 0 && idx < SIM_COUNT) {
                g_activeSim = idx;
                g_room = (RoomId)ClampInt(g_sims[idx].roomId, 0, ROOM_COUNT - 1);
                SetSimSpeech(&g_sims[idx], SIMLISH_PHRASES[idx & 7], 36);
                PlaySimlishChirp(idx + 2);
                return;
            }
        }
    }

    /* Modal Overlay Touch Handling (CAS & BUILD) */
    if (g_screen == SCREEN_CAS) {
        SimEntity *s = &g_sims[ClampInt(g_activeSim, 0, SIM_COUNT - 1)];
        /* DONE button */
        if (x >= 224 && x <= 263 && y >= 29 && y <= 43) {
            g_screen = SCREEN_PLAY;
            PlaySimlishChirp(6);
            return;
        }
        /* < Prev Sim */
        if (x >= 18 && x <= 36 && y >= 154 && y <= 169) {
            g_activeSim = (g_activeSim + SIM_COUNT - 1) % SIM_COUNT;
            g_room = (RoomId)ClampInt(g_sims[g_activeSim].roomId, 0, ROOM_COUNT - 1);
            PlaySimlishChirp(2);
            return;
        }
        /* > Next Sim */
        if (x >= 70 && x <= 88 && y >= 154 && y <= 169) {
            g_activeSim = (g_activeSim + 1) % SIM_COUNT;
            g_room = (RoomId)ClampInt(g_sims[g_activeSim].roomId, 0, ROOM_COUNT - 1);
            PlaySimlishChirp(4);
            return;
        }
        /* 5 Outfit buttons */
        for (int slot = 0; slot < 5; slot++) {
            int bx = 94 + (slot % 3) * 58;
            int by = 60 + (slot / 3) * 34;
            if (x >= bx && x <= bx + 54 && y >= by && y <= by + 28) {
                s->outfitSlot = slot;
                SetSimSpeech(s, OUTFIT_NAMES[slot], 35);
                PlaySimlishChirp(slot + 1);
                return;
            }
        }
        /* Look variant toggle */
        if (x >= 94 && x <= 263 && y >= 134 && y <= 164) {
            s->setVariant = 1 - s->setVariant;
            PlaySimlishChirp(5);
            return;
        }
        return;
    }

    if (g_screen == SCREEN_BUILD) {
        /* DONE button */
        if (x >= 224 && x <= 263 && y >= 29 && y <= 43) {
            g_screen = SCREEN_PLAY;
            PlaySimlishChirp(6);
            return;
        }
        /* 6 Prop slot cards */
        for (int i = 0; i < 6; i++) {
            int bx = 18 + (i % 3) * 56;
            int by = 48 + (i / 3) * 58;
            if (x >= bx && x <= bx + 52 && y >= by && y <= by + 52) {
                g_selectedProp = i;
                PlaySimlishChirp(i + 1);
                return;
            }
        }
        /* NEXT ITEM */
        if (x >= 190 && x <= 263 && y >= 50 && y <= 76) {
            RoomProp *rp = &g_roomProps[g_room][g_selectedProp];
            rp->spriteIdx = (rp->spriteIdx + 1) % 18;
            PlaySimlishChirp(3);
            return;
        }
        /* FLIP ITEM */
        if (x >= 190 && x <= 263 && y >= 84 && y <= 110) {
            RoomProp *rp = &g_roomProps[g_room][g_selectedProp];
            rp->flipX = 1 - rp->flipX;
            PlaySimlishChirp(4);
            return;
        }
        /* SWAP FLR */
        if (x >= 190 && x <= 263 && y >= 118 && y <= 144) {
            g_floorVariant[g_room] = 1 - g_floorVariant[g_room];
            PlaySimlishChirp(5);
            return;
        }
        return;
    }

    /* Bottom-left portrait card: cycle active roommate & follow room */
    if (x >= 3 && x <= 128 && y >= 176 && y <= 237) {
        g_activeSim = (g_activeSim + 1) % SIM_COUNT;
        g_room = (RoomId)ClampInt(g_sims[g_activeSim].roomId, 0, ROOM_COUNT - 1);
        PlaySimlishChirp(g_activeSim + 2);
        return;
    }

    /* Bottom-right 2x3 quick action & room switcher grid */
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, SIM_COUNT - 1)];
    if (x >= 214 && x <= 317 && y >= 180 && y <= 237) {
        int col = (x < 265) ? 0 : 1;
        int row = (y < 200) ? 0 : ((y < 218) ? 1 : 2);
        if (row == 0 && col == 0) {
            QueueOrStartTask(active, TASK_EAT, 42);
            g_room = (RoomId)active->roomId;
            PlaySimlishChirp(1);
        } else if (row == 0 && col == 1) {
            QueueOrStartTask(active, TASK_SHOWER, 38);
            g_room = (RoomId)active->roomId;
            PlaySimlishChirp(2);
        } else if (row == 1 && col == 0) {
            QueueOrStartTask(active, TASK_SLEEP, 55);
            g_room = (RoomId)active->roomId;
            PlaySimlishChirp(3);
        } else if (row == 1 && col == 1) {
            QueueOrStartTask(active, TASK_WORKOUT, 42);
            g_room = (RoomId)active->roomId;
            PlaySimlishChirp(4);
        } else if (row == 2 && col == 0) {
            QueueOrStartTask(active, TASK_SOCIALIZE, 42);
            g_room = (RoomId)active->roomId;
            PlaySimlishChirp(5);
        } else {
            g_room = (RoomId)((g_room + 1) % ROOM_COUNT);
            PlaySimlishChirp(6);
        }
        return;
    }

    /* Tap directly on a visible Sim in current room to select */
    for (int i = SIM_COUNT - 1; i >= 0; i--) {
        if (g_sims[i].roomId != (int)g_room) continue;
        int sx = Fix16ToInt(g_sims[i].x16);
        int sy = Fix16ToInt(g_sims[i].y16);
        int left = sx - (SPR_SIM_W / 2) - 4;
        int right = sx + (SPR_SIM_W / 2) + 4;
        int top = sy - SPR_SIM_H - 4;
        int bottom = sy + 4;
        if (x >= left && x <= right && y >= top && y <= bottom) {
            g_activeSim = i;
            SetSimSpeech(&g_sims[i], SIMLISH_PHRASES[i & 7], 36);
            PlaySimlishChirp(i + 2);
            return;
        }
    }

    /* Tap walkable floor area to route active Sim cleanly around furniture */
    if (y >= 110 && y <= 174) {
        SetWalkableWaypoint(active, (int)g_room, x, y);
        PlaySimlishChirp(0);
    }
}

static void HandleKeyDown(HWND hwnd, WPARAM vk) {
    SimEntity *active = &g_sims[ClampInt(g_activeSim, 0, SIM_COUNT - 1)];
    switch (vk) {
        case VK_ESCAPE:
            SaveGame(1);
            DestroyWindow(hwnd);
            break;
        case VK_TAB:
            g_activeSim = (g_activeSim + 1) % SIM_COUNT;
            g_room = (RoomId)ClampInt(g_sims[g_activeSim].roomId, 0, ROOM_COUNT - 1);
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
        case 'S':
            SaveGame(0);
            break;
        case VK_LEFT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 4) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 5) % 6;
            } else {
                int nx = Fix16ToInt(active->targetX16) - 8;
                int ny = Fix16ToInt(active->targetY16);
                SetWalkableWaypoint(active, active->roomId, nx, ny);
            }
            break;
        case VK_RIGHT:
            if (g_screen == SCREEN_CAS) {
                active->outfitSlot = (active->outfitSlot + 1) % 5;
            } else if (g_screen == SCREEN_BUILD) {
                g_selectedProp = (g_selectedProp + 1) % 6;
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

            InitAudioEngine();
            LoadGame();
            RenderFrame();
            if (g_dibBits) {
                memcpy(g_dibBits, g_framebuf, sizeof(g_framebuf));
            }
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
            HandleTouchDown(hwnd, (int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam));
            return 0;
        case WM_KEYDOWN:
            HandleKeyDown(hwnd, wParam);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            ShutdownAudioEngine();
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
