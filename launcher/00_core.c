/* ##########################################################################################
 * C710auto.c  -  THE LAUNCHER OF THE MIO DIGIWALKER C710                      v25 (structured, 7 Dec 2026)
 * ##########################################################################################
 * WHAT THIS IS: one program (Windows CE .NET 4.2, ARM, 320x240, plain GDI) that replaces the device's
 * desktop: tile menu, Home page (clock, weather, battery, SD card, memory), photo frame, clock screen with a
 * seconds bar, themes (built-in, v1 .c7i files, and v2 PNG folders), sounds, LEDs, PC link (clock, weather,
 * Display/Mirror, updates), settings tile.  It is ONE file on purpose: the build on GitHub compiles this file.
 *
 * HOW TO READ IT: the table of contents below lists 36 numbered SECTIONs. Search the file for "SECTION 12" to jump
 * there. Each label says what the section does and names its main functions. PROJECT_MAP.txt lists the same
 * with ALL function names and the files/folders the launcher reads or writes.
 *
 * RULES FOR ANYBODY WHO EDITS THIS FILE (David, Claude, any other AI):
 *   1. Run  python tools/c710_verify.py  BEFORE and AFTER every change. It must say "everything is in order".
 *   2. NEVER delete a working feature or function to "tidy up". Dead code is removed only on purpose, in one pass, listed in CHANGELOG.
 *   3. Put new code in the section it belongs to (or add a new numbered section) and give it a short comment saying what it is.
 *   4. Keep the file plain ASCII (no curly quotes, no accents in the C text; Romanian letters come from ro_fix and font tables).
 *   5. Do not rename or reorder the "PURE BEGIN / PURE END" blocks: PC test tools read them.
 *   6. After a change: update CHANGELOG.txt (what, why, version), TODO_HANDOVER.txt and PROMISES.txt, then run
 *      python tools/c710_verify.py --update-baseline once the result is checked.
 *   7. The artwork contract (ARTWORK_CONTRACT.txt, the MASTER Blueprint Sketch layout) is FINAL: positions never move.
 *   8. If you are not sure, copy the project first:  python tools/c710_verify.py --snapshot
 * ##########################################################################################
 */
/* TABLE OF CONTENTS  (section number, title, line in this file)
 *   S01  ROMANIAN TEXT, FONTS AND SMALL HELPERS                         line   421
 *   S02  PICTURE TOOLS                                                  line   576
 *   S03  FILE THEME PARSING (theme.txt, v1 theme files)                 line  1011
 *   S04  SECONDS BAR (the ring along the 4 edges of the screen)         line  1240
 *   S05  DRAWING PRIMITIVES                                             line  1589
 *   S06  TILE ICONS (vector glyphs)                                     line  1734
 *   S07  SAVED SETTINGS AND launcher.txt                                line  2007
 *   S08  FINDING PROGRAMS AND BUILDING THE TILE LIST                    line  2310
 *   S09  TILE GRID, PAGES, TOUCH HIT TEST                               line  2378
 *   S10  RUNNING PROGRAMS AND THE PC SYNC PROGRAM                       line  2494
 *   S11  HARDWARE KEYS                                                  line  2637
 *   S12  HOME BUTTON, TASKBAR, DESKTOP, STARTING PROGRAMS               line  2682
 *   S13  PC SCREEN (Display) AND PHOTO FRAME: BUFFERS AND PICTURES      line  2865
 *   S14  FILE ASSOCIATIONS, VIDEO LIST AND PLAYER                       line  3166
 *   S15  KEY TESTER SCREEN                                              line  3456
 *   S16  THEMES LIST, SETTINGS TILE, TILE ORDER FILE, TOASTS            line  3562
 *   S17  SCREEN MODES, SET TIME, SUSPEND / RESTART, TILE ACTIONS        line  4035
 *   S18  BACKGROUND PICTURES                                            line  4264
 *   S19  THEME FILE SYSTEM v2 (PNG themes) AND LEDS                     line  4411
 *   S20  FILE THEMES v1 (.c7i / .c7t made by the builder)               line  4807
 *   S21  BACKGROUND DRAWING AND THE STATUS JEWEL (link light)           line  5099
 *   S22  TOP BAR                                                        line  5292
 *   S23  APPLYING THEMES, GLASS TILES, TILE DRAWING, FOOTER             line  5390
 *   S24  HOME PAGE: BATTERY, SD CARD, MEMORY, WEATHER, WIDGETS          line  5641
 *   S25  DEAD CODE: ATELIER CAROUSEL (switched off, to be removed)      line  6084
 *   S26  TILE MENU DRAWING                                              line  6178
 *   S27  CLOCK SCREEN                                                   line  6214
 *   S28  PHOTO FRAME, PC SCREEN, SET TIME SCREEN AND THE MAIN render()  line  6569
 *   S29  UPDATING THE LAUNCHER FROM THE PC                              line  6689
 *   S30  TOUCH INPUT                                                    line  6790
 *   S31  SCREENSHOT AND MIRROR REQUEST                                  line  7058
 *   S32  INFORMATION FROM THE PC: CLOCK, WEATHER, BATTERY               line  7148
 *   S33  TIMERS                                                         line  7315
 *   S34  WINDOW PROCEDURE                                               line  7428
 *   S35  FONT SETUP AND PICTURE FILE ASSOCIATIONS                       line  7475
 *   S36  PROGRAM START (WinMain)                                        line  7603
 */

/*
 * C710auto.c  (v7, pink edition: ActiveSync keep-alive, hardware home key, draggable home button)
 * Touch launcher, photo frame and clock for the Mio DigiWalker C710.
 * Windows CE .NET 4.2, ARM, 320x240, plain GDI only (no DirectDraw, no image decoders).
 *
 * Put the built C710auto.exe in the ROOT of the SD card. Mio's ST.exe starts it at boot
 * (and hides the taskbar, so this program is the only thing on screen).
 *
 * Photo frame:  BMP files (uncompressed 16/24/32-bit) in \Storage Card\Frame
 *               (fallback: \My Flash Disk\Frame). 320x240 is ideal; other sizes are
 *               scaled to fit.
 * Extra tiles:  optional text file \Storage Card\launcher.txt, one tile per line:
 *                   Name|\path\to\program.exe|optional arguments
 *               lines starting with # are ignored. Each gets a coloured tile with
 *               the first letter of its name as the icon.
 *
 * PC screen:    tile "PC screen" shows what c710_display.py (on the PC) sends over the
 *               USB sync cable. Frames travel as \Temp\c710frame.bmp.
 *
 * Settings:     optional lines in \Storage Card\launcher.txt
 *                   @home=tr      where the floating home button sits: tl tr bl br tc bc
 *                   @video=\Windows\SomePlayer.exe    force a specific video player
 *                   @homebutton=off   hide the on-screen home button (use the hardware key)
 *                   @homekey=0x5B     hardware key for "home" (or use the Buttons tile to learn it)
 *                   @activesync=/remote   arguments for repllog.exe when the launcher restarts it
 *
 * Controls:     tap a tile to open it, swipe left/right (or tap the arrows) to change page.
 *               Clock: tap anywhere to go back.
 *               Photos: tap left/right third = previous/next, middle = show/hide clock,
 *               top-left corner = back.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "c7img_v2.h"

#ifndef M_SETTING
#define M_SETTING 8
#endif
#define SCR_W      320
#define SCR_H      240
#define BAR_H      30
#define FOOT_H     22
#define GAP        6
#define COLS       3                    /* the Home page of widgets keeps its own 3x2 geometry */
#define ROWS       2
#define MAX_TILES  40
#define MAX_FILES  400
#define FRAME_SECS 10
#define ID_TICK    1
#define ID_REPEAT  2
#define ID_POLL    3
#define ID_KEY     4
#define ID_SLIDE   5
#define ID_MIRROR  6
#define ID_BAR     7                            /* the smooth seconds bar on the Clock screen */
#define BAR_MS     33                           /* seconds bar: one frame every 33 ms (30 a second); it slows itself down if the device cannot keep up */
#define HOME_W     48                   /* the always-on-top "back to launcher" button */
#define HOME_H     30
#define MAX_VID    150
#define VROWS      5
#define PC_FRAME   L"\\Temp\\c710frame.bmp"   /* written by c710_display.py over USB */
#define NONE       ((COLORREF)0xFFFFFFFF)

/* palette: every colour comes from the chosen theme (see g_themes below) */
#define BG_TOP     (g_th->bgtop)
#define BG_BOT     (g_th->bgbot)
#define C_TEXT     (g_th->text)
#define C_DIM      (g_th->dim)
#define C_ACCENT   (g_th->accent)
#define C_DARK     (g_th->dark)
#define C_TRACK    (g_th->track)
#define C_DATE     (g_th->date)
#define C_EDGE     (g_th->edge)
#define g_ctop     (g_th->ctop)
#define g_cbot     (g_th->cbot)

enum { M_MENU, M_CLOCK, M_FRAME, M_SETTIME, M_PC, M_VIDEO, M_KEYS, M_THEME };
enum { A_FRAME, A_CLOCK, A_SETTIME, A_TASKBAR, A_DESKTOP, A_PC, A_VIDEO, A_SYNC, A_KEYS, A_THEME, A_SETTING, A_RUN, A_SUSPEND, A_RESTART };
enum { I_PHOTO, I_CLOCK, I_CAL, I_FOLDER, I_BAR, I_HOME, I_GRID, I_MUSIC, I_MON, I_VIDEO, I_SYNC, I_KEYS, I_TASK, I_PAINT, I_CARD, I_THEME, I_APP, I_POWER, I_RESTART };

typedef struct {
    WCHAR name[28];
    WCHAR path[100];
    WCHAR args[100];
    int action;
    int icon;
    int color;
} Tile;

/* ---- themes ----
   Each theme has the colours of the background, the text, and eight tile tints (top and bottom of the glass). */
#define NCOLORS 8
#define NBUILTIN 4                              /* the four themes drawn by code */
#define FT_MAX   16                             /* file themes: \Storage Card\Themes\<folder>\ (listed in Themes\themes.txt) */
#define NTHEMES  (NBUILTIN + FT_MAX)
#define TH_PER   5                              /* rows on one page of the Themes list */
typedef struct {
    const WCHAR *name;
    COLORREF bgtop, bgbot, text, dim, accent, dark, track, date, edge;
    COLORREF ctop[NCOLORS], cbot[NCOLORS];
    int layout;                                   /* 0 = tile grid, 1 = Atelier carousel (Rose gold) */
} Theme;

static Theme g_themes[NTHEMES] = {
    { L"Pink glass",
      RGB(62, 22, 52), RGB(128, 52, 104), RGB(255, 248, 252), RGB(228, 184, 208), RGB(255, 196, 214),
      RGB(40, 12, 34), RGB(84, 36, 70), RGB(255, 214, 230), RGB(190, 110, 158),
      { RGB(255, 112, 172), RGB(247, 134, 164), RGB(255, 168, 146), RGB(214, 132, 232),
        RGB(192, 148, 182), RGB(255, 154, 198), RGB(238, 96, 154), RGB(250, 200, 166) },
      { RGB(192, 42, 122), RGB(188, 62, 102), RGB(208, 98, 88), RGB(142, 68, 172),
        RGB(118, 78, 112), RGB(208, 78, 142), RGB(164, 32, 98), RGB(204, 138, 104) } },
    { L"Rose gold",
      RGB(58, 34, 46), RGB(132, 86, 98), RGB(255, 245, 238), RGB(226, 192, 186), RGB(232, 192, 124),
      RGB(34, 20, 28), RGB(92, 58, 66), RGB(248, 218, 182), RGB(205, 164, 112),
      { RGB(232, 170, 160), RGB(214, 176, 168), RGB(240, 200, 170), RGB(190, 160, 176),
        RGB(170, 170, 180), RGB(230, 150, 150), RGB(200, 140, 120), RGB(150, 190, 196) },
      { RGB(160, 100, 98), RGB(140, 102, 100), RGB(176, 126, 98), RGB(116, 88, 110),
        RGB(100, 100, 112), RGB(170, 90, 92), RGB(140, 84, 70), RGB(84, 124, 132) }, 0 },
    { L"Aero",
      RGB(14, 70, 140), RGB(96, 190, 230), RGB(255, 255, 255), RGB(200, 230, 250), RGB(190, 255, 200),
      RGB(6, 36, 80), RGB(30, 90, 150), RGB(210, 250, 255), RGB(120, 190, 230),
      { RGB(90, 190, 255), RGB(70, 220, 200), RGB(150, 230, 120), RGB(120, 160, 255),
        RGB(180, 220, 240), RGB(255, 220, 110), RGB(60, 200, 150), RGB(255, 170, 120) },
      { RGB(20, 110, 200), RGB(10, 140, 140), RGB(60, 150, 50), RGB(50, 80, 190),
        RGB(90, 140, 180), RGB(210, 150, 30), RGB(20, 130, 90), RGB(200, 100, 60) } },
    { L"Midnight",
      RGB(8, 10, 28), RGB(34, 24, 64), RGB(240, 244, 255), RGB(160, 170, 200), RGB(150, 190, 255),
      RGB(4, 6, 16), RGB(40, 46, 80), RGB(190, 210, 255), RGB(90, 100, 160),
      { RGB(110, 150, 255), RGB(90, 210, 220), RGB(170, 130, 255), RGB(230, 130, 200),
        RGB(130, 150, 190), RGB(255, 160, 120), RGB(100, 200, 150), RGB(200, 190, 255) },
      { RGB(40, 70, 190), RGB(20, 120, 140), RGB(90, 50, 190), RGB(160, 50, 120),
        RGB(60, 76, 110), RGB(190, 90, 50), RGB(30, 120, 80), RGB(110, 100, 190) } }
};
/* a file theme starts from these colours; its theme.txt then overwrites them */
static const Theme g_ftdefault =
{ L"Theme",
      RGB(96, 18, 30), RGB(24, 70, 40), RGB(255, 248, 236), RGB(222, 204, 180), RGB(240, 196, 92),
      RGB(40, 8, 14), RGB(60, 30, 30), RGB(255, 232, 184), RGB(190, 150, 80),
      { RGB(176, 30, 48), RGB(40, 110, 64), RGB(176, 30, 48), RGB(40, 110, 64),
        RGB(176, 30, 48), RGB(40, 110, 64), RGB(176, 30, 48), RGB(40, 110, 64) },
      { RGB(110, 12, 26), RGB(24, 70, 40), RGB(110, 12, 26), RGB(24, 70, 40),
        RGB(110, 12, 26), RGB(24, 70, 40), RGB(110, 12, 26), RGB(24, 70, 40) }, 0 };
static int g_nthemes = NBUILTIN;                    /* built-in + file themes found */
static WCHAR g_ftlist[FT_MAX][40];                  /* folder names under \Storage Card\Themes, in the order of themes.txt */
static WCHAR g_ftdisp[FT_MAX][40];                  /* names shown in the Themes list (from theme.txt) */
static int g_ftn = 0;
static WCHAR g_ftdir[40] = L"";                     /* the folder in use */
static BOOL g_ft = FALSE;                           /* TRUE while a file theme's pictures are loaded and in use */
static int g_ft_chrome = 0;                         /* theme.txt chrome=baked: dot, arrows and page dots are in the pictures */
static int g_ft_titles = 0;                         /* theme.txt titles=N: bit0 "Home", bit1 the Themes screen title are painted in the picture */
static COLORREF g_ft_linkc = 0;                     /* theme.txt link=RRGGBB: colour of "PC connected" (bit 31 set when given) */
static int g_ft_icons = 0;                          /* theme.txt homeicons=N: bit0 battery, bit1 SD, bit2 memory icon is in the picture */
static WCHAR g_snd[4][24];                          /* tap, page, notification, jingle: file names from theme.txt */
static WCHAR g_sndpath[4][160];
static BOOL g_sndon = TRUE;                         /* launcher.txt: @sounds=0 switches them off */
static int g_thpage = 0;                            /* page of the Themes list */
static void snd_play(int k);
static void pc_seen(void);                      /* the PC showed a sign of life (v19) */
static void pc_link_poll(void);
static void link_dot_tick(void);
static void ft_add(const WCHAR *name);
static void clock_bench(void);
static DWORD g_bar_t0 = 0;                      /* when this window of frame counting started */
static int g_bar_frames = 0;                    /* frames painted in this window */
static int g_bar_skip = 0;                      /* frames skipped in this window because another program was in front */
static DWORD g_bar_cost = 0;                    /* milliseconds spent painting in this window */
static int g_bar_int = BAR_MS;                  /* the timer interval now in use */
static const Theme *g_th = &g_themes[0];
static int g_theme = 0;

/* ---- state ---- */
static Tile g_tiles[MAX_TILES];
static int g_ntiles = 0;
static int g_page = 0;
static int g_cols = 4, g_rows = 3, g_per = 12;   /* tile grid: @tiles=4x3 (default) or 3x2 */
static int g_mode = M_MENU;
static int g_pressed = -1;
static int g_downx = 0, g_downy = 0;
static int g_lastmin = -1;
static HWND g_wnd = NULL;

static HDC g_back = NULL;
static HBITMAP g_backbmp = NULL;
static HGDIOBJ g_backold = NULL;
static HDC g_bgdc = NULL;               /* cached gradient background */
static HBITMAP g_bgbmp = NULL;
static HGDIOBJ g_bgold = NULL;
/* backgrounds, glass tiles, clock widget */
static BYTE *g_bgbits = NULL;               /* pixels of the menu background bitmap (16-bit) */
static WORD g_bgpix[SCR_W * SCR_H];         /* the same, top row first */
static WORD g_bgblur[SCR_W * SCR_H];        /* blurred copy, the "glass" is cut from it */
static WORD g_comp[SCR_W * SCR_H];          /* scratch picture */
static BOOL g_glass = TRUE;                 /* @style=solid switches the glass look off */
typedef struct { HBITMAP bm; BYTE *bits; } GTile;
static GTile g_gt[MAX_TILES];
static HDC g_gtdc = NULL;
static HGDIOBJ g_gtold = NULL;
static HBITMAP g_gtpbm = NULL;              /* scratch bitmap for the pressed tile */
static BYTE *g_gtpbits = NULL;
static HDC g_ckdc = NULL;                   /* optional clock background (clock_bg.bmp) */
static HBITMAP g_ckbmp = NULL;
static HGDIOBJ g_ckold = NULL;
static BYTE *g_ckbits = NULL;
static BOOL g_hasck = FALSE;
static int g_fclk_x = -1, g_fclk_y = -1;    /* clock position on the photo frame (-1 = default) */
static int g_clk_x = -1, g_clk_y = -1;      /* clock position on the clock screen */
static HDC g_wcdc = NULL;                   /* remembers the finished clock widget */
static HBITMAP g_wcbm = NULL;
static HGDIOBJ g_wcold = NULL;
static BYTE *g_wcbits = NULL;
static int g_wckey[12];                     /* what the remembered widget was drawn for */
static BOOL g_wcvalid = FALSE;
static int g_frame_serial = 0;              /* changes with every new photo */
static int g_wd = 0, g_wd_sx = 0, g_wd_sy = 0, g_wd_ox = 0, g_wd_oy = 0;   /* clock dragging */
static DWORD g_frame_ms = FRAME_SECS * 1000;   /* slideshow interval */
static HANDLE g_ev2nd = NULL;               /* Mio's "second hardware key" event (the Menu button) */
static int g_ev2n = 0;
static BOOL g_use2nd = TRUE;
static int g_vidpref = 0;                   /* 0 = TCPMP first, 2 = CorePlayer first */
static WCHAR g_exepath[130];
static BOOL g_updating = FALSE;

/* home page of widgets, themes */
static BOOL g_widgets = TRUE;               /* @widgets=off removes the home page */
static BOOL g_startw = TRUE;                /* @startpage=tiles starts on the tiles instead */
static int g_wpage = 1;                     /* 1 when the home page exists (it is page 0) */
static GTile g_wc[4];                       /* cached glass cards: clock, battery, SD card, memory */
static int g_batt_pct = -1, g_batt_ac = 0, g_batt_chg = 0;
static int g_sd_tot = 0, g_sd_free = 0, g_mem_tot = 0, g_mem_used = 0;
static DWORD g_stat_tick = 0, g_sd_tick = 0;
static int g_thpress = -1;
static BOOL g_hasmenubg = FALSE;

/* battery state from Windows CE (same call the taskbar's battery icon uses) */
typedef struct {
    BYTE ACLineStatus, BatteryFlag, BatteryLifePercent, Reserved1;
    DWORD BatteryLifeTime, BatteryFullLifeTime;
    BYTE Reserved2, BackupBatteryFlag, BackupBatteryLifePercent, Reserved3;
    DWORD BackupBatteryLifeTime, BackupBatteryFullLifeTime;
} PwrStatus;
extern BOOL WINAPI c710_power_status(PwrStatus *p, BOOL update) __asm__("GetSystemPowerStatusEx") __attribute__((weak));
extern SHORT WINAPI c710_async_key(int vk) __asm__("GetAsyncKeyState") __attribute__((weak));
static HFONT f_small, f_label, f_med, f_big, f_date, f_over, f_letter, f_clk;
static HFONT f_tiny, f_serif, f_serif_s;

/* photo frame */
static WCHAR g_files[MAX_FILES][72];
static int g_nfiles = 0;
static int g_cur = 0;
static WCHAR g_dir[80];
static HBITMAP g_img = NULL;
static HDC g_imgdc = NULL;
static HGDIOBJ g_imgold = NULL;
static int g_iw = 0, g_ih = 0;
static BOOL g_showclock = TRUE;

/* "home" button that floats over other apps */
static HWND g_home = NULL;
static BOOL g_home_down = FALSE;
static BOOL g_child_active = FALSE;
static DWORD g_child_tick = 0;
static int g_home_x = 0, g_home_y = 0, g_rekill = 0;
static WCHAR g_child_name[40];
static int g_homepos = 5;              /* 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right, 4 top-centre, 5 bottom-centre */
static WCHAR g_videoapp[100];          /* optional @video= override from launcher.txt */
static BOOL g_homebtn_on = TRUE;       /* @homebutton=off hides the on-screen button */
static BOOL g_home_custom = FALSE;     /* position was set by dragging the button */
static BOOL g_dragging = FALSE;
static int g_drag_sx = 0, g_drag_sy = 0, g_drag_ox = 0, g_drag_oy = 0;

/* hardware button ("home key") */
static int g_homekey = 0;              /* virtual-key code that means "go home", 0 = none */
static BOOL g_keyprev = FALSE, g_learning = FALSE;
static BYTE g_kbase[256];
static WCHAR g_khist[7][40];
static int g_nkh = 0;

/* ActiveSync keep-alive and little status message */
static WCHAR g_as_args[24];            /* arguments for repllog.exe (last ActiveSync tile used) */
static int g_tickn = 0;
static BOOL g_sync_up = FALSE;
static DWORD g_lastrestart = 0;
static WCHAR g_toast[48];
static DWORD g_toast_until = 0;

/* video list */
typedef struct {
    WCHAR name[44];
    WCHAR path[100];
    DWORD mb;
} VidFile;
static VidFile g_vid[MAX_VID];
static int g_nvid = 0, g_vtop = 0, g_vpress = -1;

/* PC companion display */
static BYTE g_patchbuf[SCR_W * SCR_H * 2 + 4096];
static BYTE g_rawbuf[SCR_W * SCR_H * 2];
static BYTE *g_cbits = NULL;            /* pixels of the persistent 320x240 canvas */
static BOOL g_cfull = FALSE;            /* canvas has received a full picture */
static BOOL g_gotframe = FALSE;
static BOOL g_nosig = FALSE;
static DWORD g_lastframe = 0;

/* set-time screen */
static int g_f[5];                 /* day, month, year, hour, minute */
static const int g_fmin[5] = { 1, 1, 2006, 0, 0 };
static const int g_fmax[5] = { 31, 12, 2099, 23, 59 };
static int g_rep_field = 0, g_rep_dir = 0;

static const WCHAR *g_days[7] = {
    L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"
};
static const WCHAR *g_days3[7] = {
    L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"
};
static const WCHAR *g_months[12] = {
    L"January", L"February", L"March", L"April", L"May", L"June",
    L"July", L"August", L"September", L"October", L"November", L"December"
};
static const WCHAR *g_months3[12] = {
    L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
    L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"
};

/* ---- Romanian names (escapes, so the source never depends on a file encoding) ---- */
#define U_A  L"\x0103"          /* a with breve */
#define U_AA L"\x00E2"          /* a with circumflex */
#define U_I  L"\x00EE"          /* i with circumflex */
#define U_S  L"\x015F"          /* s with cedilla (older fonts lack the comma-below form) */
#define U_T  L"\x0163"          /* t with cedilla */

static const WCHAR *g_rdays[7] = {
    L"Duminic" U_A, L"Luni", L"Mar" U_T L"i", L"Miercuri", L"Joi", L"Vineri",
    L"S" U_AA L"mb" U_A L"t" U_A
};
static const WCHAR *g_rdays3[7] = {
    L"Dum", L"Lun", L"Mar", L"Mie", L"Joi", L"Vin", L"S" U_AA L"m"
};
static const WCHAR *g_rmonths[12] = {
    L"Ianuarie", L"Februarie", L"Martie", L"Aprilie", L"Mai", L"Iunie",
    L"Iulie", L"August", L"Septembrie", L"Octombrie", L"Noiembrie", L"Decembrie"
};
static const WCHAR *g_rmonths3[12] = {
    L"Ian", L"Feb", L"Mar", L"Apr", L"Mai", L"Iun",
    L"Iul", L"Aug", L"Sep", L"Oct", L"Noi", L"Dec"
};

static BOOL g_ro_a = TRUE, g_ro_s = TRUE, g_ro_t = TRUE;   /* letters the system font really has */

/* ============================================================================================
 * SECTION 01 - ROMANIAN TEXT, FONTS AND SMALL HELPERS
 * What it does : Romanian letters in Tahoma (ro_fix), day/month names, fonts, byte readers,
 *               lerp, the debug log (log_line -> launcher_log.txt).
 * Main parts   : ro_fix, ro_upper, time_mark, mkfont_ex, rd16, rd32, signal_evt, pm_activity,
 *               mkfont, iabs, lerp, starts_with ... (+2 more)
 ============================================================================================= */

/* replaces a letter the font lacks by its plain form (checked once at start-up) */
static void ro_fix(WCHAR *s)
{
    for (; *s; s++) {
        if (*s == 0x0103 && !g_ro_a) *s = L'a';
        else if (*s == 0x015F && !g_ro_s) *s = L's';
        else if (*s == 0x0163 && !g_ro_t) *s = L't';
    }
}

static void ro_upper(WCHAR *s)
{
    for (; *s; s++) {
        if (*s >= L'a' && *s <= L'z') *s = (WCHAR)(*s - 32);
        else if (*s == 0x0103) *s = 0x0102;
        else if (*s == 0x00E2) *s = 0x00C2;
        else if (*s == 0x00EE) *s = 0x00CE;
        else if (*s == 0x015F) *s = 0x015E;
        else if (*s == 0x0163) *s = 0x0162;
    }
}

/* ---- where the clock came from, and the weather the PC sends ---- */
#define PC_INFO L"\\Temp\\c710info.txt"
static int g_timesrc = 0;       /* 0 not set, 1 restored from the card (approximate), 2 from the PC, 3 device clock or set by hand */
static BOOL g_wx_ok = FALSE;
static int g_wx_temp = 0, g_wx_feel = 0, g_wx_code = 0, g_wx_day = 1, g_wx_hi = 0, g_wx_lo = 0;
static DWORD g_wx_tick = 0;
static int g_car = 0;           /* the card the Rose gold carousel is showing */
static BOOL g_wx_wait = FALSE;  /* waiting for the PC to answer a "fresh weather please" */
static DWORD g_wx_wait_until = 0;

static const WCHAR *time_mark(void)
{
    return (g_timesrc <= 1) ? L"~" : L"";
}

static HFONT mkfont_ex(int px, int bold, int italic, const WCHAR *face)
{
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -px;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfItalic = (BYTE)italic;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = DEFAULT_QUALITY;
    lstrcpy(lf.lfFaceName, face);
    return CreateFontIndirect(&lf);
}

/* ---- small helpers ---- */
static DWORD rd16(const BYTE *p) { return (DWORD)p[0] | ((DWORD)p[1] << 8); }
static DWORD rd32(const BYTE *p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

static void signal_evt(const WCHAR *name)
{
    /* Mio's ST.exe watches these named events; Mio's own players use them to stop
       the device from suspending while something is playing. */
    HANDLE h = CreateEvent(NULL, FALSE, FALSE, name);
    if (h) {
        SetEvent(h);
        CloseHandle(h);
    }
}

/* tells Windows CE's power manager the device is in use, so the screen and the USB link stay on */
static void pm_activity(BOOL user)
{
    signal_evt(L"PowerManager/ActivityTimer/SystemActivity");
    if (user)
        signal_evt(L"PowerManager/ActivityTimer/UserActivity");
}

static HFONT mkfont(int px, int bold)
{
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -px;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = DEFAULT_QUALITY;
    lstrcpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirect(&lf);
}

static int iabs(int v) { return v < 0 ? -v : v; }

static COLORREF lerp(COLORREF a, COLORREF b, int n, int d)
{
    int r = GetRValue(a) + (GetRValue(b) - GetRValue(a)) * n / d;
    int g = GetGValue(a) + (GetGValue(b) - GetGValue(a)) * n / d;
    int bl = GetBValue(a) + (GetBValue(b) - GetBValue(a)) * n / d;
    return RGB(r, g, bl);
}

static BOOL starts_with(const WCHAR *s, const WCHAR *p)
{
    while (*p) {
        if (*s++ != *p++)
            return FALSE;
    }
    return TRUE;
}

static const WCHAR *base_name(const WCHAR *p)
{
    const WCHAR *b = p, *q;
    for (q = p; *q; q++) {
        if (*q == L'\\' || *q == L'/')
            b = q + 1;
    }
    return b;
}

/* tiny debug log on the SD card: \Storage Card\launcher_log.txt */
static void log_line(const WCHAR *s)
{
    char a[300];
    int n;
    DWORD put = 0;
    HANDLE h;
    n = WideCharToMultiByte(CP_ACP, 0, s, -1, a, 296, NULL, NULL);
    if (n <= 0)
        return;
    a[n - 1] = '\r';
    a[n] = '\n';
    h = CreateFile(L"\\Storage Card\\launcher_log.txt", GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                   FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    if (GetFileSize(h, NULL) > 65536) {                 /* keep the log small: start it again */
        CloseHandle(h);
        h = CreateFile(L"\\Storage Card\\launcher_log.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE)
            return;
    }
    SetFilePointer(h, 0, NULL, FILE_END);
    WriteFile(h, a, (DWORD)(n + 1), &put, NULL);
    CloseHandle(h);
}

/* ==== PURE BEGIN: no Windows calls in here, so it can be compiled and tested on a PC ==== */

/* ============================================================================================
 * SECTION 02 - PICTURE TOOLS
 * What it does : Blur, LZ4 unpacking, RGB555 packing, box average, backdrops, glass tiles, and
 *               the c7m2 patch decoder used by the PC mirror.
 * Main parts   : blur_h, blur_v, lz4_decode, unpack555, pack555, pack555d, bmp_px, box_avg,
 *               make_backdrop, compose_fit, isqrt_i, rr_cover ... (+4 more)
 ============================================================================================= */

static void blur_h(const BYTE *src, BYTE *dst, int w, int h, int r)
{
    int x, y, n = 2 * r + 1;
    for (y = 0; y < h; y++) {
        const BYTE *sr = src + y * w;
        BYTE *dr = dst + y * w;
        int sum = 0;
        for (x = -r; x <= r; x++)
            sum += sr[x < 0 ? 0 : (x >= w ? w - 1 : x)];
        for (x = 0; x < w; x++) {
            int xo = x - r, xi = x + r + 1;
            dr[x] = (BYTE)(sum / n);
            sum -= sr[xo < 0 ? 0 : xo];
            sum += sr[xi >= w ? w - 1 : xi];
        }
    }
}

static void blur_v(const BYTE *src, BYTE *dst, int w, int h, int r)
{
    int x, y, n = 2 * r + 1;
    for (x = 0; x < w; x++) {
        int sum = 0;
        for (y = -r; y <= r; y++)
            sum += src[(y < 0 ? 0 : (y >= h ? h - 1 : y)) * w + x];
        for (y = 0; y < h; y++) {
            int yo = y - r, yi = y + r + 1;
            dst[y * w + x] = (BYTE)(sum / n);
            sum -= src[(yo < 0 ? 0 : yo) * w + x];
            sum += src[(yi >= h ? h - 1 : yi) * w + x];
        }
    }
}

/* ---- LZ4 block decoder (used by the faster PC screen mirroring) ---- */
static int lz4_decode(const BYTE *src, int srclen, BYTE *dst, int dstcap)
{
    const BYTE *ip = src, *iend = src + srclen;
    BYTE *op = dst, *oend = dst + dstcap;
    while (ip < iend) {
        int token = *ip++;
        int lit = token >> 4;
        if (lit == 15) {
            int b;
            do {
                if (ip >= iend)
                    return -1;
                b = *ip++;
                lit += b;
            } while (b == 255);
        }
        if (lit > iend - ip || lit > oend - op)
            return -1;
        memcpy(op, ip, (size_t)lit);
        op += lit;
        ip += lit;
        if (ip >= iend)
            break;                              /* the last sequence only has literals */
        if (iend - ip < 2)
            return -1;
        {
            int off = ip[0] | (ip[1] << 8);
            int mlen = token & 15;
            const BYTE *mp;
            ip += 2;
            if (off == 0 || off > op - dst)
                return -1;
            if (mlen == 15) {
                int b;
                do {
                    if (ip >= iend)
                        return -1;
                    b = *ip++;
                    mlen += b;
                } while (b == 255);
            }
            mlen += 4;
            if (mlen > oend - op)
                return -1;
            mp = op - off;
            while (mlen--)
                *op++ = *mp++;
        }
    }
    return (int)(op - dst);
}

/* ---- pixel helpers (RGB555, the format of the 16-bit bitmaps) ---- */
static void unpack555(WORD p, int *r, int *g, int *b)
{
    *r = ((p >> 10) & 31) << 3;
    *g = ((p >> 5) & 31) << 3;
    *b = (p & 31) << 3;
    *r |= *r >> 5;
    *g |= *g >> 5;
    *b |= *b >> 5;
}

static WORD pack555(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (WORD)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
}

/* same, with a 4x4 ordered dither so smooth gradients do not show bands on a 15-bit screen */
static const BYTE bayer4[16] = { 0, 4, 1, 5,  6, 2, 7, 3,  1, 5, 0, 4,  7, 3, 6, 2 };
static WORD pack555d(int r, int g, int b, int x, int y)
{
    int d = bayer4[(y & 3) * 4 + (x & 3)];
    return pack555(r + d, g + d, b + d);
}

/* one pixel of a BMP (16/24/32 bit) as 8-bit r,g,b */
static void bmp_px(const BYTE *src, int sw, int sh, int bpp, int topdown, int x, int y,
                   int *r, int *g, int *b)
{
    int row = topdown ? y : (sh - 1 - y);
    int stride = ((sw * bpp + 31) / 32) * 4;
    const BYTE *p = src + (size_t)row * (size_t)stride + (size_t)x * (size_t)(bpp / 8);
    if (bpp == 16) {
        unpack555((WORD)(p[0] | (p[1] << 8)), r, g, b);
    } else {
        *b = p[0];
        *g = p[1];
        *r = p[2];
    }
}

/* average colour of the box [x0,x1) x [y0,y1), sampling at most 5x5 points */
static void box_avg(const BYTE *src, int sw, int sh, int bpp, int topdown,
                    int x0, int y0, int x1, int y1, int *r, int *g, int *b)
{
    int nx = x1 - x0, ny = y1 - y0, sx, sy, i, j, sr = 0, sg = 0, sb = 0;
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    sx = nx > 5 ? 5 : nx;
    sy = ny > 5 ? 5 : ny;
    for (j = 0; j < sy; j++) {
        for (i = 0; i < sx; i++) {
            int px = x0 + (2 * i + 1) * nx / (2 * sx);
            int py = y0 + (2 * j + 1) * ny / (2 * sy);
            int cr, cg, cb;
            if (px >= sw) px = sw - 1;
            if (py >= sh) py = sh - 1;
            bmp_px(src, sw, sh, bpp, topdown, px, py, &cr, &cg, &cb);
            sr += cr;
            sg += cg;
            sb += cb;
        }
    }
    *r = sr / (sx * sy);
    *g = sg / (sx * sy);
    *b = sb / (sx * sy);
}

/* a soft, dimmed, blurred copy of the picture that fills the whole 320x240 screen */
static void make_backdrop(const BYTE *src, int sw, int sh, int bpp, int topdown, WORD *dst)
{
    static BYTE pl[3][40 * 30], tmp[40 * 30];
    int cx, cy, c, x, y, ix[320], wx[320];

    for (cy = 0; cy < 30; cy++) {
        for (cx = 0; cx < 40; cx++) {
            int r, g, b;
            box_avg(src, sw, sh, bpp, topdown, cx * sw / 40, cy * sh / 30,
                    (cx + 1) * sw / 40, (cy + 1) * sh / 30, &r, &g, &b);
            pl[0][cy * 40 + cx] = (BYTE)r;
            pl[1][cy * 40 + cx] = (BYTE)g;
            pl[2][cy * 40 + cx] = (BYTE)b;
        }
    }
    for (c = 0; c < 3; c++) {
        blur_h(pl[c], tmp, 40, 30, 2);
        blur_v(tmp, pl[c], 40, 30, 2);
        blur_h(pl[c], tmp, 40, 30, 2);
        blur_v(tmp, pl[c], 40, 30, 2);
    }
    for (x = 0; x < 320; x++) {                     /* bilinear weights, 1/16 pixel steps */
        int fp = ((x * 2 + 1) * 40 * 16) / (320 * 2) - 8;
        int i0 = fp >> 4, w1 = fp & 15;
        if (fp < 0) { i0 = 0; w1 = 0; }
        if (i0 >= 39) { i0 = 39; w1 = 0; }
        ix[x] = i0;
        wx[x] = w1;
    }
    for (y = 0; y < 240; y++) {
        int fp = ((y * 2 + 1) * 30 * 16) / (240 * 2) - 8;
        int j0 = fp >> 4, wy = fp & 15;
        if (fp < 0) { j0 = 0; wy = 0; }
        if (j0 >= 29) { j0 = 29; wy = 0; }
        for (x = 0; x < 320; x++) {
            int v[3];
            int i0 = ix[x], i1 = (wx[x] ? i0 + 1 : i0), j1 = (wy ? j0 + 1 : j0);
            for (c = 0; c < 3; c++) {
                int a = pl[c][j0 * 40 + i0], b2 = pl[c][j0 * 40 + i1];
                int c2 = pl[c][j1 * 40 + i0], d = pl[c][j1 * 40 + i1];
                int top = a * (16 - wx[x]) + b2 * wx[x];
                int bot = c2 * (16 - wx[x]) + d * wx[x];
                v[c] = ((top * (16 - wy) + bot * wy) / 256) * 150 / 256;   /* ~58% brightness */
            }
            dst[y * 320 + x] = pack555d(v[0], v[1], v[2], x, y);
        }
    }
}

/* scales a BMP (any size) into a 320x240 RGB555 picture, top row first.
   style 0: keep the proportions, blurred copy of the picture behind it
         1: stretch to fill the whole screen
         2: keep the proportions, plain black bars */
static void compose_fit(const BYTE *src, int sw, int sh, int bpp, int topdown, WORD *dst, int style)
{
    int dw = 320, dh = 240, ox, oy, x, y;

    if (style != 1) {
        if ((long)sw * 240 > (long)sh * 320)
            dh = (int)((long)sh * 320 / sw);
        else
            dw = (int)((long)sw * 240 / sh);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
    }
    ox = (320 - dw) / 2;
    oy = (240 - dh) / 2;
    if (style == 0 && (dw != 320 || dh != 240)) {
        make_backdrop(src, sw, sh, bpp, topdown, dst);
    } else {
        for (x = 0; x < 320 * 240; x++)
            dst[x] = 0;
    }
    for (y = 0; y < dh; y++) {
        for (x = 0; x < dw; x++) {
            int r, g, b;
            if (sw == dw && sh == dh)
                bmp_px(src, sw, sh, bpp, topdown, x, y, &r, &g, &b);
            else
                box_avg(src, sw, sh, bpp, topdown, x * sw / dw, y * sh / dh,
                        (x + 1) * sw / dw, (y + 1) * sh / dh, &r, &g, &b);
            dst[(oy + y) * 320 + ox + x] = pack555d(r, g, b, ox + x, oy + y);
        }
    }
}

/* ---- frosted glass tiles ---- */
static int isqrt_i(int n)
{
    int r = 0, bit = 1 << 14;
    while (bit > n)
        bit >>= 2;
    while (bit) {
        if (n >= r + bit) {
            n -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

/* how much of pixel x,y lies inside a w x h rounded rectangle with corner radius rad (0..255) */
static int rr_cover(int x, int y, int w, int h, int rad)
{
    int cx, cy, dx, dy, d16, cov;
    if (x < 0 || y < 0 || x >= w || y >= h)
        return 0;
    cx = x < rad ? rad : (x >= w - rad ? w - 1 - rad : x);
    cy = y < rad ? rad : (y >= h - rad ? h - 1 - rad : y);
    dx = x - cx;
    dy = y - cy;
    if (dx == 0 && dy == 0)
        return 255;
    d16 = isqrt_i((dx * dx + dy * dy) * 256);
    cov = rad * 16 + 8 - d16;
    if (cov <= 0) return 0;
    if (cov >= 16) return 255;
    return cov * 255 / 16;
}

#define GW 320                       /* the screen the tiles are cut from */
#define GH 240

/* Builds one glass tile: out[] is (w+margin) x (h+margin) pixels, to be drawn at rx,ry.
   bg = the sharp background, bgblur = a blurred copy of it. top/bot = the tint colour. */
static void glass_tile(const WORD *bg, const WORD *bgblur, int rx, int ry, int w, int h, int rad,
                       int tr, int tg, int tb, int br, int bgc, int bb,
                       WORD *out, int ow, int oh)
{
    int x, y;
    for (y = 0; y < oh; y++) {
        for (x = 0; x < ow; x++) {
            int sx = rx + x, sy = ry + y;
            int fr, fg, fb, cov, shadow = 0;
            WORD *o = out + y * ow + x;

            if (sx >= GW || sy >= GH) {
                *o = 0;
                continue;
            }
            unpack555(bg[sy * GW + sx], &fr, &fg, &fb);
            cov = rr_cover(x, y, w, h, rad);
            if (cov < 255) {                            /* soft drop shadow, down and to the right */
                int dx = x - 2, dy = y - 3, ddx, ddy, d;
                ddx = dx < 0 ? -dx : (dx > w - 1 ? dx - (w - 1) : 0);
                ddy = dy < 0 ? -dy : (dy > h - 1 ? dy - (h - 1) : 0);
                d = ddx > ddy ? ddx + ddy / 2 : ddy + ddx / 2;
                if (d < 7)
                    shadow = (7 - d) * 12;
                fr = fr * (256 - shadow) >> 8;
                fg = fg * (256 - shadow) >> 8;
                fb = fb * (256 - shadow) >> 8;
            }
            if (cov > 0) {
                int lr, lg, lb, ar, ag, ab, a, gy, e, yb;
                unpack555(bgblur[sy * GW + sx], &lr, &lg, &lb);
                ar = tr + (br - tr) * y / (h - 1);      /* tint from top to bottom colour */
                ag = tg + (bgc - tg) * y / (h - 1);
                ab = tb + (bb - tb) * y / (h - 1);
                lr = (lr * 140 + ar * 116) >> 8;
                lg = (lg * 140 + ag * 116) >> 8;
                lb = (lb * 140 + ab * 116) >> 8;

                /* curved gloss across the top half */
                {
                    int cxm = x - w / 2;
                    yb = h * 52 / 100 - (cxm * cxm * (h * 16 / 100)) / ((w / 2) * (w / 2));
                    if (y < yb) {
                        a = (yb - y) * 84 / (yb > 0 ? yb : 1) + 10;
                        lr += (255 - lr) * a >> 8;
                        lg += (255 - lg) * a >> 8;
                        lb += (255 - lb) * a >> 8;
                    }
                }
                gy = y * 100 / h;
                if (gy > 78) {                          /* soft glow near the bottom edge */
                    a = (gy - 78) * 3;
                    lr += (255 - lr) * a >> 8;
                    lg += (255 - lg) * a >> 8;
                    lb += (255 - lb) * a >> 8;
                }
                e = x;                                  /* glass rim: bright thin edge */
                if (y < e) e = y;
                if (w - 1 - x < e) e = w - 1 - x;
                if (h - 1 - y < e) e = h - 1 - y;
                a = 0;
                if (e == 0) a = (y == 0) ? 170 : (x == 0 ? 110 : 80);
                else if (e == 1) a = (y == 1) ? 46 : 22;
                if (a) {
                    lr += (255 - lr) * a >> 8;
                    lg += (255 - lg) * a >> 8;
                    lb += (255 - lb) * a >> 8;
                }
                fr = (lr * cov + fr * (255 - cov)) / 255;
                fg = (lg * cov + fg * (255 - cov)) / 255;
                fb = (lb * cov + fb * (255 - cov)) / 255;
            }
            *o = pack555d(fr, fg, fb, sx, sy);
        }
    }
}

/* brightens a buffer of pixels towards white (used for the pressed look) */
static void lighten555(WORD *p, int n, int pct)
{
    int i;
    for (i = 0; i < n; i++) {
        int r, g, b;
        unpack555(p[i], &r, &g, &b);
        r += (255 - r) * pct / 100;
        g += (255 - g) * pct / 100;
        b += (255 - b) * pct / 100;
        p[i] = pack555(r, g, b);
    }
}

/* ---- PC screen v2: several rectangles per file, each raw or LZ4 compressed ----
   file: "C7M2", u16 count, then per rectangle: u16 x, y, w, h, u8 comp (0 raw, 1 lz4), u32 length, data.
   Pixels are RGB555, top row first. canvas is the bottom-up 320x240 16-bit bitmap memory. */
static int rd16le(const BYTE *p) { return p[0] | (p[1] << 8); }

static int apply_c7m2(const BYTE *buf, int len, BYTE *canvas, BYTE *raw, int rawcap, int *full)
{
    int n, i, pos = 6;
    *full = 0;
    if (len < 6 || memcmp(buf, "C7M2", 4) != 0)
        return 0;
    n = rd16le(buf + 4);
    for (i = 0; i < n; i++) {
        int x, y, w, h, comp, slen, rawlen, j;
        const BYTE *data;
        if (pos + 13 > len)
            return 0;
        x = rd16le(buf + pos);
        y = rd16le(buf + pos + 2);
        w = rd16le(buf + pos + 4);
        h = rd16le(buf + pos + 6);
        comp = buf[pos + 8];
        slen = (int)((DWORD)buf[pos + 9] | ((DWORD)buf[pos + 10] << 8) |
                     ((DWORD)buf[pos + 11] << 16) | ((DWORD)buf[pos + 12] << 24));
        pos += 13;
        if (w < 1 || h < 1 || x + w > 320 || y + h > 240)
            return 0;
        rawlen = w * h * 2;
        if (slen < 0 || slen > len - pos || rawlen > rawcap)
            return 0;
        if (comp == 0) {
            if (slen != rawlen)
                return 0;
            data = buf + pos;
        } else {
            if (lz4_decode(buf + pos, slen, raw, rawcap) != rawlen)
                return 0;
            data = raw;
        }
        for (j = 0; j < h; j++)
            memcpy(canvas + (size_t)(240 - 1 - (y + j)) * 640 + (size_t)x * 2,
                   data + (size_t)j * (size_t)w * 2, (size_t)w * 2);
        pos += slen;
        if (w == 320 && h == 240)
            *full = 1;
    }
    return 1;
}


/* ============================================================================================
 * SECTION 03 - FILE THEME PARSING (theme.txt, v1 theme files)
 * What it does : Pure functions that read theme.txt (colours, flags, sound names), the
 *               themes.txt list, and blend a tile picture over the screen.
 * Main parts   : ft_hexv, ft_hex6, ft_parse, ft_ok, ft_blend, ft_find, ft_extra, ft_list
 ============================================================================================= */

/* ---- file themes (v15): reading the pictures and colours made by tools\c710_theme_build.py ----
   .c7i  "C7I1", w(2 LE), h(2 LE), then w*h RGB555 words, top row first
   .c7t  "C7T1", w(2 LE), h(2 LE), then w*h RGB555 words, then w*h alpha bytes
   theme.txt  lines  key=VALUE  (colours are RRGGBB in hex) */
/* ==== FT PURE BEGIN ==== */
#define FT_NT    18                     /* tile pictures t00..t17 */
#define FT_TW    80                     /* tile picture: 72x54 tile + 4 px all round */
#define FT_TH    62
#define FT_MARG  4
#define FT_NBG   6                     /* backgrounds: home, tile screen 1, tile screen 2, clock wall, Themes screen, plain wall */

static int ft_hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static BOOL ft_hex6(const char *p, COLORREF *out)
{
    int v[6], i;
    for (i = 0; i < 6; i++) {
        v[i] = ft_hexv(p[i]);
        if (v[i] < 0)
            return FALSE;
    }
    *out = RGB(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5]);
    return TRUE;
}

/* reads theme.txt into t (colours only) and name; returns how many colours were found (a full file has 25) */
static int ft_parse(const char *s, Theme *t, WCHAR *name, int nname)
{
    static const char *const fk[9] = { "bgtop", "bgbot", "text", "dim", "accent", "dark", "track", "date", "edge" };
    COLORREF *fp[9];
    int n = 0, i;
    fp[0] = &t->bgtop; fp[1] = &t->bgbot; fp[2] = &t->text; fp[3] = &t->dim; fp[4] = &t->accent;
    fp[5] = &t->dark; fp[6] = &t->track; fp[7] = &t->date; fp[8] = &t->edge;
    while (*s) {
        const char *e = s, *eq = NULL, *v;
        char key[12];
        int kl;
        while (*e && *e != '\n') {
            if (*e == '=' && !eq)
                eq = e;
            e++;
        }
        if (eq && eq - s > 0 && eq - s < 11) {
            kl = (int)(eq - s);
            memcpy(key, s, (size_t)kl);
            key[kl] = 0;
            v = eq + 1;
            if (!strcmp(key, "name")) {
                for (i = 0; i < nname - 1 && v[i] && v[i] != '\r' && v[i] != '\n'; i++)
                    name[i] = (WCHAR)(BYTE)v[i];
                name[i] = 0;
            } else {
                COLORREF c;
                for (i = 0; i < 9; i++)
                    if (!strcmp(key, fk[i]) && ft_hex6(v, &c)) {
                        *fp[i] = c;
                        n++;
                    }
                if ((!strncmp(key, "ctop", 4) || !strncmp(key, "cbot", 4)) && key[4] >= '0' && key[4] <= '7' &&
                    key[5] == 0 && ft_hex6(v, &c)) {
                    if (key[1] == 't')
                        t->ctop[key[4] - '0'] = c;
                    else
                        t->cbot[key[4] - '0'] = c;
                    n++;
                }
            }
        }
        s = *e ? e + 1 : e;
    }
    return n;
}

/* checks a .c7i / .c7t file in memory: magic, size in the header, and that the file is exactly as long as it must be */
static BOOL ft_ok(const BYTE *b, DWORD size, const char *magic, int w, int h, int bytes_per_px)
{
    if (size < 8 || memcmp(b, magic, 4) != 0)
        return FALSE;
    if ((int)rd16(b + 4) != w || (int)rd16(b + 6) != h)
        return FALSE;
    return size == 8 + (DWORD)w * (DWORD)h * (DWORD)bytes_per_px;
}

/* lays a tile picture (RGB555 words + alpha bytes) over a 16-bit bitmap's memory.
   dst: pixels, dstride in words, bottom_up = rows run from the bottom (a normal DIB).
   lighten 0..256 mixes the tile towards white (the pressed look). */
static void ft_blend(WORD *dst, int dstride, BOOL bottom_up, int w, int h,
                     const WORD *src, const BYTE *al, int lighten)
{
    int x, y;
    for (y = 0; y < h; y++) {
        WORD *d = dst + (size_t)(bottom_up ? (h - 1 - y) : y) * (size_t)dstride;
        const WORD *sp = src + (size_t)y * (size_t)w;
        const BYTE *a = al + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            int A = a[x], p, sr, sg, sb, r, g, b;
            if (!A)
                continue;
            p = sp[x];
            sr = (p >> 10) & 31; sg = (p >> 5) & 31; sb = p & 31;
            if (lighten) {
                sr += ((31 - sr) * lighten) >> 8;
                sg += ((31 - sg) * lighten) >> 8;
                sb += ((31 - sb) * lighten) >> 8;
            }
            if (A < 250) {
                int q = d[x], t;
                int dr = (q >> 10) & 31, dg = (q >> 5) & 31, db = q & 31;
                t = sr * A + dr * (255 - A) + 128; r = (t + (t >> 8)) >> 8;
                t = sg * A + dg * (255 - A) + 128; g = (t + (t >> 8)) >> 8;
                t = sb * A + db * (255 - A) + 128; b = (t + (t >> 8)) >> 8;
            } else {
                r = sr; g = sg; b = sb;
            }
            d[x] = (WORD)((r << 10) | (g << 5) | b);
        }
    }
}

/* which of the 18 tile pictures belongs to a tile (by its name), or -1 */
static int ft_find(const WCHAR *name)
{
    static const WCHAR *const nm[FT_NT] = {
        L"Photos", L"Videos", L"Music", L"Paint", L"Solitaire", L"Screenshot", L"Tasks", L"Files", L"Clock",
        L"PC screen", L"Set time", L"ActiveSync", L"Taskbar", L"Desktop", L"Buttons", L"Themes", L"Suspend", L"Restart" };
    int i;
    for (i = 0; i < FT_NT; i++) {
        const WCHAR *a = nm[i], *b = name;
        while (*a && *a == *b) { a++; b++; }
        if (!*a && !*b)
            return i;
    }
    return -1;
}

/* chrome=, homeicons=, snd_* from theme.txt */
static void ft_extra(const char *s, int *chrome, int *icons, WCHAR snd[4][24], int *titles, COLORREF *linkc)
{
    static const char *const sk[4] = { "snd_tap", "snd_page", "snd_note", "snd_jingle" };
    int i;
    *chrome = 0;
    *icons = 0;
    *titles = 0;
    *linkc = 0;
    for (i = 0; i < 4; i++)
        snd[i][0] = 0;
    while (*s) {
        const char *e = s, *eq = NULL, *v;
        char key[12];
        int kl;
        while (*e && *e != '\n') {
            if (*e == '=' && !eq)
                eq = e;
            e++;
        }
        if (eq && eq - s > 0 && eq - s < 11) {
            kl = (int)(eq - s);
            memcpy(key, s, (size_t)kl);
            key[kl] = 0;
            v = eq + 1;
            if (!strcmp(key, "chrome")) {
                *chrome = !strncmp(v, "baked", 5);
            } else if (!strcmp(key, "homeicons")) {
                int n = 0;
                while (*v >= '0' && *v <= '9')
                    n = n * 10 + (*v++ - '0');
                *icons = n & 7;
            } else if (!strcmp(key, "titles")) {                    /* bit0: "Home" is in the picture, bit1: the Themes screen title */
                int n = 0;
                while (*v >= '0' && *v <= '9')
                    n = n * 10 + (*v++ - '0');
                *titles = n & 3;
            } else if (!strcmp(key, "link")) {                      /* colour of the "PC connected" text (bit 31 = given) */
                COLORREF c;
                if (ft_hex6(v, &c))
                    *linkc = c | 0x80000000UL;
            } else {
                for (i = 0; i < 4; i++)
                    if (!strcmp(key, sk[i])) {
                        int j;
                        for (j = 0; j < 23 && v[j] && v[j] != '\r' && v[j] != '\n'; j++)
                            snd[i][j] = (WCHAR)(BYTE)v[j];
                        snd[i][j] = 0;
                    }
            }
        }
        s = *e ? e + 1 : e;
    }
}

/* themes.txt:  Folder|season   one per line, # = comment. Fills names (40 chars each), returns how many */
static int ft_list(const char *s, WCHAR names[][40], int max)
{
    int n = 0;
    while (*s && n < max) {
        const char *e = s;
        int i = 0;
        while (*e && *e != '\n')
            e++;
        if (*s != '#' && *s != '\r' && *s != '\n') {
            const char *q = s;
            while (q < e && *q != '|' && *q != '\r' && i < 39)
                names[n][i++] = (WCHAR)(BYTE)*q++;
            while (i > 0 && names[n][i - 1] == ' ')
                i--;
            names[n][i] = 0;
            if (i > 0)
                n++;
        }
        s = *e ? e + 1 : e;
    }
    return n;
}
/* ==== FT PURE END ==== */


/* ============================================================================================
 * SECTION 04 - SECONDS BAR (the ring along the 4 edges of the screen)
 * What it does : Geometry and pixel painting of the clock's seconds bar: 15 s per edge,
 *               clockwise, anti-aliased tip, integer maths only.
 * Main parts   : sb_mix, sb_isqrt, sb_strength, sb_fr, sb_add, sb_cs, sb_build, sb_paint,
 *               sb_seg_box, sb_arc256, sb_wrap, sb_circ ... (+1 more)
 ============================================================================================= */

/* ==== BAR PURE BEGIN ==== */
/* The seconds bar runs round the four edges of the 320x240 screen, clockwise, in a frame with ROUND corners (v19).
   It starts at the diagonal point of the top left corner; every quarter of a minute (15 s) takes it to the diagonal point of the
   next corner: top 0-15 s, right 15-30 s, bottom 30-45 s, left 45-60 s. Each quarter = one straight piece + half of the two
   corners next to it. It is SB_T pixels thick; its outer edge follows a corner of radius SB_RO (anti-aliased), so the screen
   corners show the wallpaper. "Arc" = distance along the bar in pixels (0 .. SB_TOTAL); "arc256" is the same in 1/256 px, which
   is what makes the moving end glide. The pixel list is built once (sb_build): all ring pixels sorted by arc position, so
   "the part of the bar between arc lo and hi" is one stretch of the list. Integer maths only (no floating point on the ARM).
   Pixels are 16-bit RGB555 as in a normal DIB (bottom row first, SCR_W words per row).
   NOTE: the names here start with SB_ / sb_ on purpose: v17 reused the name BAR_H of the top bar and broke the whole layout. */
#define SB_T      4                              /* thickness of the bar in pixels */
#define SB_RO     22                             /* outer corner radius in pixels */
#define SB_Q      32                             /* length of the bar round one corner (a quarter turn), measured along its middle */
#define SB_H2     (SB_Q / 2)                     /* half a corner: the part that belongs to each of the two neighbouring quarters */
#define SB_STR0   (SCR_W - 2 * SB_RO)            /* straight part of the top and bottom edge */
#define SB_STR1   (SCR_H - 2 * SB_RO)            /* straight part of the right and left edge */
#define SB_LEN0   (SB_STR0 + SB_Q)               /* one quarter: top or bottom */
#define SB_LEN1   (SB_STR1 + SB_Q)               /* one quarter: right or left */
#define SB_TOTAL  (2 * SB_LEN0 + 2 * SB_LEN1)    /* the whole way round */
#define SB_BACK   20                             /* pixels behind the end that change as it moves (bright tip fades out) */
#define SB_AHEAD  8                              /* pixels in front of the end that carry the soft glow */
#define SB_EDGE_MS 15000L                        /* one quarter = a quarter of a minute */
#define SB_MAXPX  5000                           /* room for the pixel list (about 4300 are used) */
#define SB_NSEG   12                             /* corner halves and straight pieces: a repaint is blitted piece by piece */

static const int sb_len[4]   = { SB_LEN0, SB_LEN1, SB_LEN0, SB_LEN1 };
static const int sb_start[4] = { 0, SB_LEN0, SB_LEN0 + SB_LEN1, 2 * SB_LEN0 + SB_LEN1 };
/* start of each piece along the bar (+ the end): TL half, top, TR half | TR half, right, BR half | BR half, bottom, BL half | BL half, left, TL half */
static const int sb_segb[SB_NSEG + 1] = {
    0, SB_H2, SB_H2 + SB_STR0, SB_LEN0,
    SB_LEN0 + SB_H2, SB_LEN0 + SB_H2 + SB_STR1, SB_LEN0 + SB_LEN1,
    SB_LEN0 + SB_LEN1 + SB_H2, SB_LEN0 + SB_LEN1 + SB_H2 + SB_STR0, 2 * SB_LEN0 + SB_LEN1,
    2 * SB_LEN0 + SB_LEN1 + SB_H2, 2 * SB_LEN0 + SB_LEN1 + SB_H2 + SB_STR1, SB_TOTAL };

typedef struct { short x, y, s, pr; } SbPx;     /* screen position, arc position, strength 0..256 (shape + anti-aliasing) */
static SbPx sb_tmp[SB_MAXPX];
static SbPx sb_px[SB_MAXPX];
static short sb_first[SB_TOTAL + 2];            /* index of the first pixel with arc position >= s */
static int sb_npx = 0, sb_ntmp = 0, sb_built = 0;

#define SB_OPACITY 128                          /* 256 = solid, 128 = 50 % (David, v21; v20 was 192 = 75 %) */
static int sb_mix(int a, int b, int t) { return (a * (256 - t) + b * t) >> 8; }

static unsigned long sb_isqrt(unsigned long v)
{
    unsigned long r = 0, b = 1UL << 30;
    while (b > v)
        b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
        b >>= 2;
    }
    return r;
}

/* how strong is the bar at depth d16 (1/16 px, pixel centre, measured from the outer edge)? soft inner edge as in v17/v18:
   rows 0..3 of a straight edge (depth 8, 24, 40, 56) give 256, 256, 220, 140; nothing from depth 72 on; outer anti-aliasing for round corners */
static int sb_strength(int d16)
{
    int p, cov;
    if (d16 <= -8)
        return 0;
    if (d16 <= 24)
        p = 256;
    else if (d16 <= 40)
        p = 256 - ((d16 - 24) * 36) / 16;
    else if (d16 <= 56)
        p = 220 - ((d16 - 40) * 80) / 16;
    else if (d16 < 72)
        p = 140 - ((d16 - 56) * 140) / 16;
    else
        return 0;
    cov = (d16 >= 8) ? 256 : (d16 + 8) * 16;                    /* only the outer edge is anti-aliased */
    return (p * cov) >> 8;
}

/* atan(a/b) as a fraction of a quarter turn, 0..256 (error under 0.2 degrees; no floating point) */
static int sb_fr(int a, int b)
{
    int z, g;
    if (a <= 0)
        return 0;
    if (b <= 0)
        return 256;
    if (a <= b) {
        z = (a << 8) / b;
        g = (z * (128 + ((44 * (256 - z)) >> 8))) >> 8;
        return g;
    }
    z = (b << 8) / a;
    g = (z * (128 + ((44 * (256 - z)) >> 8))) >> 8;
    return 256 - g;
}

static void sb_add(int x, int y, int s, int pr)
{
    if (pr <= 0 || sb_ntmp >= SB_MAXPX)
        return;
    if (s < 0) s = 0;
    if (s > SB_TOTAL - 1) s = SB_TOTAL - 1;
    sb_tmp[sb_ntmp].x = (short)x;
    sb_tmp[sb_ntmp].y = (short)y;
    sb_tmp[sb_ntmp].s = (short)s;
    sb_tmp[sb_ntmp].pr = (short)pr;
    sb_ntmp++;
}

/* arc position of a pixel in a corner: f = 0..256 is how far round the corner it is; the first half of the corner belongs to the end of
   the previous quarter (base1), the second half to the start of the next one (base2) */
static int sb_cs(int f, int base1, int base2)
{
    int s;
    if (f < 128) {
        s = base1 + ((f * SB_Q + 128) >> 8);
        if (s > base1 + SB_H2 - 1) s = base1 + SB_H2 - 1;
    } else {
        s = base2 + (((f - 128) * SB_Q + 128) >> 8);
        if (s > base2 + SB_H2 - 1) s = base2 + SB_H2 - 1;
    }
    return s;
}

/* builds the pixel list (once) */
static void sb_build(void)
{
    int x, y, c, i, n;
    if (sb_built)
        return;
    sb_ntmp = 0;
    for (x = SB_RO; x < SCR_W - SB_RO; x++) {                   /* top and bottom: straight pieces */
        for (y = 0; y < SB_T; y++) {
            sb_add(x, y, SB_H2 + (x - SB_RO), sb_strength(y * 16 + 8));
            sb_add(x, SCR_H - 1 - y, SB_LEN0 + SB_LEN1 + SB_H2 + (SCR_W - SB_RO - 1 - x), sb_strength(y * 16 + 8));
        }
    }
    for (y = SB_RO; y < SCR_H - SB_RO; y++) {                   /* right and left: straight pieces */
        for (x = 0; x < SB_T; x++) {
            sb_add(SCR_W - 1 - x, y, SB_LEN0 + SB_H2 + (y - SB_RO), sb_strength(x * 16 + 8));
            sb_add(x, y, 2 * SB_LEN0 + SB_LEN1 + SB_H2 + (SCR_H - SB_RO - 1 - y), sb_strength(x * 16 + 8));
        }
    }
    for (c = 0; c < 4; c++) {                                   /* the four round corners: 0 TL, 1 TR, 2 BR, 3 BL */
        int x0 = (c == 0 || c == 3) ? 0 : SCR_W - SB_RO;
        int y0 = (c == 0 || c == 1) ? 0 : SCR_H - SB_RO;
        int cx = (c == 0 || c == 3) ? SB_RO * 16 : (SCR_W - SB_RO) * 16;
        int cy = (c == 0 || c == 1) ? SB_RO * 16 : (SCR_H - SB_RO) * 16;
        for (y = y0; y < y0 + SB_RO; y++) {
            for (x = x0; x < x0 + SB_RO; x++) {
                int px = x * 16 + 8, py = y * 16 + 8, dx, dy, r, f, s, pr;
                dx = (c == 0 || c == 3) ? cx - px : px - cx;
                dy = (c == 0 || c == 1) ? cy - py : py - cy;
                if (dx < 0 || dy < 0)
                    continue;
                r = (int)sb_isqrt((unsigned long)dx * (unsigned long)dx + (unsigned long)dy * (unsigned long)dy);
                pr = sb_strength(SB_RO * 16 - r);
                if (pr <= 0)
                    continue;
                if (c == 0 || c == 2)
                    f = sb_fr(dy, dx);
                else
                    f = sb_fr(dx, dy);
                switch (c) {
                case 0:  s = sb_cs(f, SB_TOTAL - SB_H2, 0); break;
                case 1:  s = sb_cs(f, SB_H2 + SB_STR0, SB_LEN0); break;
                case 2:  s = sb_cs(f, SB_LEN0 + SB_H2 + SB_STR1, SB_LEN0 + SB_LEN1); break;
                default: s = sb_cs(f, SB_LEN0 + SB_LEN1 + SB_H2 + SB_STR0, 2 * SB_LEN0 + SB_LEN1); break;
                }
                sb_add(x, y, s, pr);
            }
        }
    }
    /* counting sort by arc position */
    for (i = 0; i <= SB_TOTAL + 1; i++)
        sb_first[i] = 0;
    for (i = 0; i < sb_ntmp; i++)
        sb_first[sb_tmp[i].s + 1]++;
    for (i = 1; i <= SB_TOTAL + 1; i++)
        sb_first[i] = (short)(sb_first[i] + sb_first[i - 1]);
    {
        static short fill[SB_TOTAL + 2];
        for (i = 0; i <= SB_TOTAL; i++)
            fill[i] = sb_first[i];
        for (i = 0; i < sb_ntmp; i++) {
            n = sb_tmp[i].s;
            sb_px[fill[n]++] = sb_tmp[i];
        }
    }
    sb_npx = sb_ntmp;
    sb_built = 1;
}

/* Lays the bar on the pixels with arc position lo..hi-1: takes the clean picture from `clean`, writes the result to `work`
   (two DIBs of the whole screen). arc256 = where the end of the bar is. acc / trk = accent and track colour as RGB555. */
static void sb_paint(const WORD *clean, WORD *work, long lo, long hi, long arc256, int acc, int trk)
{
    int ar = (acc >> 10) & 31, ag = (acc >> 5) & 31, ab = acc & 31;
    int tr = (trk >> 10) & 31, tg = (trk >> 5) & 31, tb = trk & 31;
    int full = (int)(arc256 >> 8), fr = (int)(arc256 & 255);
    int i, i0, i1;
    if (!sb_built)
        sb_build();
    if (lo < 0) lo = 0;
    if (hi > SB_TOTAL) hi = SB_TOTAL;
    if (hi <= lo)
        return;
    i0 = sb_first[lo];
    i1 = sb_first[hi];
    for (i = i0; i < i1; i++) {
        const SbPx *q = &sb_px[i];
        size_t o = (size_t)(SCR_H - 1 - q->y) * (size_t)SCR_W + (size_t)q->x;
        int pr = q->pr, arcpix = q->s;
        int p = clean[o], r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
        int a = 0, d = full - arcpix, boost = 0;
        r = sb_mix(r, tr, (120 * pr) >> 8);                    /* the dark track under everything */
        g = sb_mix(g, tg, (120 * pr) >> 8);
        b = sb_mix(b, tb, (120 * pr) >> 8);
        if (arcpix < full)
            a = 256;
        else if (arcpix == full)
            a = fr;                                            /* the partly covered pixel at the end */
        else if (arcpix - full <= 6)
            a = (7 - (arcpix - full)) * 7;                     /* a faint glow just ahead of the end */
        if (a) {
            int cr, cg, cb;
            if (d >= 0 && d < 18)
                boost = (18 - d) * 9;                          /* the end is brighter, fading to the accent */
            else if (d < 0)
                boost = 150 + d * 20;                          /* ahead of the end: soft white-gold halo */
            if (boost < 0)
                boost = 0;
            cr = ar + (((31 - ar) * boost) >> 8);
            cg = ag + (((31 - ag) * boost) >> 8);
            cb = ab + (((31 - ab) * boost) >> 8);
            a = (((a * pr) >> 8) * SB_OPACITY) >> 8;           /* 75 % opaque: the wallpaper shows through */
            r = sb_mix(r, cr, a);
            g = sb_mix(g, cg, a);
            b = sb_mix(b, cb, a);
        }
        work[o] = (WORD)((r << 10) | (g << 5) | b);
    }
}

/* the screen rectangle that holds the pixels of piece sg with arc position lo..hi-1; returns 0 when there are none */
static int sb_seg_box(long lo, long hi, int sg, int *l, int *t, int *r, int *b)
{
    long a = lo > sb_segb[sg] ? lo : sb_segb[sg];
    long z = hi < sb_segb[sg + 1] ? hi : sb_segb[sg + 1];
    int i, i0, i1, x0 = SCR_W, y0 = SCR_H, x1 = -1, y1 = -1;
    if (z <= a)
        return 0;
    if (!sb_built)
        sb_build();
    i0 = sb_first[a];
    i1 = sb_first[z];
    if (i1 <= i0)
        return 0;
    for (i = i0; i < i1; i++) {
        if (sb_px[i].x < x0) x0 = sb_px[i].x;
        if (sb_px[i].x > x1) x1 = sb_px[i].x;
        if (sb_px[i].y < y0) y0 = sb_px[i].y;
        if (sb_px[i].y > y1) y1 = sb_px[i].y;
    }
    *l = x0; *t = y0; *r = x1 + 1; *b = y1 + 1;
    return 1;
}

/* position of the end of the bar in 1/256 px for ms milliseconds into the minute (0 .. 59999): 15 s per edge, every edge its own length.
   Largest product 15000 * 320 * 256 = 1.23e9: fits in 32 bits, no 64-bit maths needed on the ARM. */
static long sb_arc256(long ms)
{
    long e, f;
    if (ms < 0) ms = 0;
    if (ms > 59999L) ms = 59999L;
    e = ms / SB_EDGE_MS;
    f = ms % SB_EDGE_MS;
    return (long)sb_start[e] * 256L + (f * (long)sb_len[e] * 256L) / SB_EDGE_MS;
}

/* The time base. The clock only gives whole seconds, GetTickCount() fills in the rest. A plain "ms since the second changed" jumps
   backwards whenever a change is noticed late. This one keeps its own position `pos` (ms into the minute) and advances it with the tick
   counter. A new second is noticed at most one frame late, so the true position then lies between sec*1000 and sec*1000 + dt:
   only when `pos` is outside that window is it corrected, and only SLOWLY (a quarter of the elapsed time). The bar therefore never
   goes backwards, never jumps, and a stalled frame cannot throw it off. */
typedef struct { int have; int last_sec; long pos; long corr; DWORD last_tick; } BarClk;

static long sb_wrap(long v) { v %= 60000L; if (v < 0) v += 60000L; return v; }
static long sb_circ(long v) { v = sb_wrap(v); if (v > 30000L) v -= 60000L; return v; }     /* -30000 .. 30000 */

static long sb_time(BarClk *c, int sec, DWORD now)
{
    long dt, step;
    if (c->have) {
        dt = (long)(now - c->last_tick);
        if (dt < 0 || dt > 2000L)                  /* the device slept or the clock was set: start again */
            c->have = 0;
    }
    if (!c->have) {
        c->have = 1;
        c->last_sec = sec;
        c->pos = sec * 1000L + 500L;               /* middle of the second until the next change tells better */
        c->corr = 0;
        c->last_tick = now;
        return c->pos;
    }
    c->last_tick = now;
    if (sec != c->last_sec) {                      /* a new second began within the last dt ms */
        long e_lo = sb_circ(sec * 1000L - c->pos);
        long e_hi = sb_circ(sec * 1000L + dt - c->pos);
        long err = 0;
        c->last_sec = sec;
        if (e_lo > 0)
            err = e_lo;                            /* pos is behind the window */
        else if (e_hi < 0)
            err = e_hi;                            /* pos is ahead of the window */
        if (err > 1500L || err < -1500L) {
            c->pos = sb_wrap(sec * 1000L);
            c->corr = 0;
        } else {
            c->corr = err;
        }
    }
    step = c->corr;
    if (step > dt / 4 + 1) step = dt / 4 + 1;
    if (step < -(dt / 4 + 1)) step = -(dt / 4 + 1);
    c->corr -= step;
    c->pos = sb_wrap(c->pos + dt + step);
    return c->pos;
}
/* ==== BAR PURE END ==== */
/* ==== PURE END ==== */

/* state of the seconds bar (the code that uses it is further down, next to draw_clock) */
static BarClk g_barclk;
static long g_bar_prev = -1;                    /* where the end of the bar was when it was last painted (1/256 px) */
static BOOL g_bar_ok = FALSE;                   /* the clean picture under the ring has been saved */

