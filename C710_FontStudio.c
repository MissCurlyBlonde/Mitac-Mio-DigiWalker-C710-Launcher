/*
 * C710_FontStudio.c
 * Self-contained Win32 Font Studio for MiTAC Mio C710 DigiWalker
 * Target: Windows CE 4.2 (Build 1088), ARM920T (S3C2440A), 16-bit RGB565, cegcc
 * Compile: arm-mingw32ce-gcc -O2 -static-libgcc -o out/C710_FontStudio.exe C710_FontStudio.c
 */

#include <windows.h>
#include <commctrl.h>
#include <wingdi.h>
#include <string.h>
#include <wchar.h>

#ifndef ANTIALIASED_QUALITY
#define ANTIALIASED_QUALITY 4
#endif

#ifndef BI_BITFIELDS
#define BI_BITFIELDS 3L
#endif

/* Control IDs */
#define IDC_BTN_PALETTE   1001
#define IDC_BTN_MODE      1002
#define IDC_BTN_ROTATE    1003
#define IDC_BTN_TEXT      1004
#define IDC_BTN_GRID      1005
#define IDC_BTN_PREV      1006
#define IDC_BTN_NEXT      1007
#define IDC_BTN_SNAP      1008
#define IDC_BTN_EXIT      1009

/* Limits */
#define MAX_FONTS         96
#define MAX_BMP_GLYPHS    128

/* Specimen Modes */
enum {
    MODE_WATERFALL = 0,
    MODE_GAME_HUD  = 1,
    MODE_GLYPH_GRID = 2,
    MODE_TEXT_CYCLE = 3,
    MODE_COUNT
};

/* Palette Indices */
enum {
    PAL_VELLUM = 0,
    PAL_DARKROOM = 1,
    PAL_CYANOTYPE = 2,
    PAL_OBSIDIAN = 3,
    PAL_COUNT
};

/* Font Types */
enum {
    FTYPE_NONE = 0,
    FTYPE_TTF_FON = 1,
    FTYPE_CUSTOM_SHEET = 2
};

typedef struct {
    COLORREF bg;
    COLORREF panel;
    COLORREF hairline;
    COLORREF ink;
    COLORREF inkHighContrast;
    COLORREF accent;
    COLORREF accentSoft;
    COLORREF badgeBg;
    COLORREF good;
    COLORREF warn;
    const wchar_t* name;
} Palette565;

typedef struct {
    wchar_t path[MAX_PATH];
    wchar_t fileName[64];
    wchar_t faceName[64];
    int fontType;
    int addedRes;
    int cellW;
    int cellH;
    int cols;
    int firstChar;
    int glyphCount;
    HBITMAP hSheetBmp;
    int sheetW;
    int sheetH;
} FontEntry;

/* Pre-computed RGB565 -> COLORREF helpers (zero float overhead) */
static COLORREF Rgb565ToColorRef(unsigned short c565) {
    int r5 = (c565 >> 11) & 0x1F;
    int g6 = (c565 >> 5) & 0x3F;
    int b5 = c565 & 0x1F;
    int r8 = (r5 * 255 + 15) / 31;
    int g8 = (g6 * 255 + 31) / 63;
    int b8 = (b5 * 255 + 15) / 31;
    return RGB(r8, g8, b8);
}

static int MulDivSafe(int a, int b, int c) {
    long long prod = (long long)a * (long long)b;
    if (c == 0) return 0;
    if (prod >= 0) {
        return (int)((prod + (c / 2)) / c);
    }
    return (int)((prod - (c / 2)) / c);
}

/* 4 Curated Gallery Palettes derived from OKLCH & APCA into RGB565 constants */
static const Palette565* GetPalette(int idx) {
    static Palette565 pals[PAL_COUNT];
    static BOOL initialized = FALSE;

    if (!initialized) {
        /* 1. Vellum & Ink: bg 0xF77D, panel 0xEF3C, hairline 0xCE59, ink 0x18E3, accent 0xB2A6 */
        pals[PAL_VELLUM].bg              = Rgb565ToColorRef(0xF77D);
        pals[PAL_VELLUM].panel           = Rgb565ToColorRef(0xEF3C);
        pals[PAL_VELLUM].hairline        = Rgb565ToColorRef(0xCE59);
        pals[PAL_VELLUM].ink             = Rgb565ToColorRef(0x18E3);
        pals[PAL_VELLUM].inkHighContrast = RGB(18, 15, 13);
        pals[PAL_VELLUM].accent          = Rgb565ToColorRef(0xB2A6);
        pals[PAL_VELLUM].accentSoft      = RGB(178, 146, 118);
        pals[PAL_VELLUM].badgeBg         = Rgb565ToColorRef(0xE71B);
        pals[PAL_VELLUM].good            = RGB(32, 118, 78);
        pals[PAL_VELLUM].warn            = RGB(168, 76, 24);
        pals[PAL_VELLUM].name            = L"Vellum & Ink";

        /* 2. Darkroom Studio: bg 0x10A3, panel 0x18E4, hairline 0x31A7, ink 0xEF7D, accent 0xFD68 */
        pals[PAL_DARKROOM].bg              = Rgb565ToColorRef(0x10A3);
        pals[PAL_DARKROOM].panel           = Rgb565ToColorRef(0x18E4);
        pals[PAL_DARKROOM].hairline        = Rgb565ToColorRef(0x31A7);
        pals[PAL_DARKROOM].ink             = Rgb565ToColorRef(0xEF7D);
        pals[PAL_DARKROOM].inkHighContrast = RGB(246, 243, 236);
        pals[PAL_DARKROOM].accent          = Rgb565ToColorRef(0xFD68);
        pals[PAL_DARKROOM].accentSoft      = RGB(226, 178, 92);
        pals[PAL_DARKROOM].badgeBg         = Rgb565ToColorRef(0x2105);
        pals[PAL_DARKROOM].good            = RGB(86, 204, 146);
        pals[PAL_DARKROOM].warn            = RGB(242, 144, 72);
        pals[PAL_DARKROOM].name            = L"Darkroom Studio";

        /* 3. Blueprint Cyanotype: bg 0x0987, panel 0x1209, ink 0xDFBF, accent 0x34DF */
        pals[PAL_CYANOTYPE].bg              = Rgb565ToColorRef(0x0987);
        pals[PAL_CYANOTYPE].panel           = Rgb565ToColorRef(0x1209);
        pals[PAL_CYANOTYPE].hairline        = RGB(42, 86, 122);
        pals[PAL_CYANOTYPE].ink             = Rgb565ToColorRef(0xDFBF);
        pals[PAL_CYANOTYPE].inkHighContrast = RGB(232, 248, 255);
        pals[PAL_CYANOTYPE].accent          = Rgb565ToColorRef(0x34DF);
        pals[PAL_CYANOTYPE].accentSoft      = RGB(94, 186, 226);
        pals[PAL_CYANOTYPE].badgeBg         = RGB(16, 44, 72);
        pals[PAL_CYANOTYPE].good            = RGB(76, 214, 182);
        pals[PAL_CYANOTYPE].warn            = RGB(244, 168, 76);
        pals[PAL_CYANOTYPE].name            = L"Blueprint Cyanotype";

        /* 4. Obsidian & Gold: bg 0x1082, panel 0x2104, ink 0xF75A, accent 0xD546 */
        pals[PAL_OBSIDIAN].bg              = Rgb565ToColorRef(0x1082);
        pals[PAL_OBSIDIAN].panel           = Rgb565ToColorRef(0x2104);
        pals[PAL_OBSIDIAN].hairline        = RGB(88, 74, 46);
        pals[PAL_OBSIDIAN].ink             = Rgb565ToColorRef(0xF75A);
        pals[PAL_OBSIDIAN].inkHighContrast = RGB(250, 240, 214);
        pals[PAL_OBSIDIAN].accent          = Rgb565ToColorRef(0xD546);
        pals[PAL_OBSIDIAN].accentSoft      = RGB(198, 166, 94);
        pals[PAL_OBSIDIAN].badgeBg         = RGB(38, 32, 20);
        pals[PAL_OBSIDIAN].good            = RGB(114, 206, 134);
        pals[PAL_OBSIDIAN].warn            = RGB(238, 138, 68);
        pals[PAL_OBSIDIAN].name            = L"Obsidian & Gold";

        initialized = TRUE;
    }

    if (idx < 0 || idx >= PAL_COUNT) return &pals[PAL_DARKROOM];
    return &pals[idx];
}

/* Chromatic weight compensation: boost APCA contrast for <14px, allow softer accent >28px */
static COLORREF CompensatedInkColor(const Palette565* pal, int pxHeight, BOOL isAccent) {
    if (isAccent) {
        if (pxHeight > 28) {
            return pal->accentSoft;
        }
        return pal->accent;
    }
    if (pxHeight > 0 && pxHeight < 14) {
        return pal->inkHighContrast;
    }
    return pal->ink;
}

/* Dynamic GDI function pointers for cegcc / WinCE 4.2 safety */
typedef HFONT (WINAPI *PFN_CreateFontIndirectW)(const LOGFONTW*);
typedef int   (WINAPI *PFN_AddFontResourceW)(LPCWSTR);
typedef BOOL  (WINAPI *PFN_RemoveFontResourceW)(LPCWSTR);
typedef BOOL  (WINAPI *PFN_GradientFill)(HDC, PTRIVERTEX, ULONG, PVOID, ULONG, ULONG);

static PFN_CreateFontIndirectW   g_pCreateFontIndirectW = NULL;
static PFN_AddFontResourceW      g_pAddFontResourceW = NULL;
static PFN_RemoveFontResourceW   g_pRemoveFontResourceW = NULL;
static PFN_GradientFill          g_pGradientFill = NULL;

static void ResolveDynamicApis(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    HMODULE hGdi = GetModuleHandleW(L"gdi32.dll");

    if (!hCore) {
        hCore = LoadLibraryW(L"coredll.dll");
    }

    if (hCore) {
        g_pCreateFontIndirectW = (PFN_CreateFontIndirectW)GetProcAddressW(hCore, L"CreateFontIndirectW");
        g_pAddFontResourceW    = (PFN_AddFontResourceW)GetProcAddressW(hCore, L"AddFontResourceW");
        g_pRemoveFontResourceW = (PFN_RemoveFontResourceW)GetProcAddressW(hCore, L"RemoveFontResourceW");
        g_pGradientFill        = (PFN_GradientFill)GetProcAddressW(hCore, L"GradientFill");
    }

    if (!g_pCreateFontIndirectW && hGdi) {
        g_pCreateFontIndirectW = (PFN_CreateFontIndirectW)GetProcAddressW(hGdi, L"CreateFontIndirectW");
    }
    if (!g_pGradientFill && hGdi) {
        g_pGradientFill = (PFN_GradientFill)GetProcAddressW(hGdi, L"GradientFill");
    }
}

/* Global App State */
static HWND g_hwnd = NULL;
static HDC g_memDc = NULL;
static HBITMAP g_memBmp = NULL;
static void* g_memBits = NULL;
static int g_bufW = 0;
static int g_bufH = 0;

static BOOL g_landscape = FALSE;
static int g_paletteIdx = PAL_DARKROOM;
static int g_modeIdx = MODE_WATERFALL;
static int g_textCycleIdx = 0;
static BOOL g_showGrid = TRUE;

static FontEntry g_fonts[MAX_FONTS];
static int g_fontCount = 0;
static int g_activeFontIdx = -1;
static HFONT g_activeHFont = NULL;
static int g_activeFontPx = 16;

static DWORD g_lastRenderMs = 0;
static wchar_t g_toastMsg[96] = L"Ready";

static HWND g_btnPalette = NULL;
static HWND g_btnMode = NULL;
static HWND g_btnRotate = NULL;
static HWND g_btnText = NULL;
static HWND g_btnGrid = NULL;
static HWND g_btnPrev = NULL;
static HWND g_btnNext = NULL;
static HWND g_btnSnap = NULL;
static HWND g_btnExit = NULL;

static const wchar_t* g_cycleTexts[] = {
    L"The quick brown fox jumps over the lazy dog 0123456789",
    L"Alex, Leon, Enzo, Liam, Rory, Jake — C710 Studio",
    L"SIMOLEONS § 12,450 | QUEST: NEW SKYLINE | AERO UI",
    L"Sphinx of black quartz, judge my vow! !@#$%^&*()"
};
#define CYCLE_TEXT_COUNT (sizeof(g_cycleTexts) / sizeof(g_cycleTexts[0]))

static void SetToast(const wchar_t* msg) {
    wcsncpy(g_toastMsg, msg, 95);
    g_toastMsg[95] = L'\0';
}

/* Double-Buffered 16-bit RGB565 Offscreen Surface */
static void DestroyOffscreenBuffer(void) {
    if (g_memBmp) {
        DeleteObject(g_memBmp);
        g_memBmp = NULL;
    }
    if (g_memDc) {
        DeleteDC(g_memDc);
        g_memDc = NULL;
    }
    g_memBits = NULL;
    g_bufW = 0;
    g_bufH = 0;
}

static BOOL EnsureOffscreenBuffer(HDC refDc, int w, int h) {
    BITMAPINFO bmi;
    DWORD* masks;

    if (w <= 0 || h <= 0) return FALSE;
    if (g_memDc && g_memBmp && g_bufW == w && g_bufH == h) {
        return TRUE;
    }

    DestroyOffscreenBuffer();

    g_memDc = CreateCompatibleDC(refDc);
    if (!g_memDc) return FALSE;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; /* Top-down DIB */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 16;
    bmi.bmiHeader.biCompression = BI_BITFIELDS;

    masks = (DWORD*)bmi.bmiColors;
    masks[0] = 0xF800; /* R5 */
    masks[1] = 0x07E0; /* G6 */
    masks[2] = 0x001F; /* B5 */

    g_memBmp = CreateDIBSection(refDc, &bmi, DIB_RGB_COLORS, &g_memBits, NULL, 0);
    if (!g_memBmp || !g_memBits) {
        DestroyOffscreenBuffer();
        return FALSE;
    }

    SelectObject(g_memDc, g_memBmp);
    g_bufW = w;
    g_bufH = h;
    return TRUE;
}

/* Parse optional custom bitmap sheet metadata from filename: Name_12x16_16_32.bmp or .fnt */
static void ParseSheetMetrics(const wchar_t* fileName, int* outCellW, int* outCellH, int* outCols, int* outFirst) {
    int cw = 8, ch = 12, cols = 16, first = 32;
    const wchar_t* p = wcschr(fileName, L'_');
    int vals[4] = {0, 0, 0, 0};
    int idx = 0;

    *outCellW = cw;
    *outCellH = ch;
    *outCols = cols;
    *outFirst = first;

    if (!p) return;
    p++;

    while (*p && idx < 4) {
        if (*p >= L'0' && *p <= L'9') {
            int num = 0;
            while (*p >= L'0' && *p <= L'9') {
                num = num * 10 + (*p - L'0');
                p++;
            }
            vals[idx++] = num;
        } else {
            p++;
        }
    }

    if (vals[0] >= 4 && vals[0] <= 64) *outCellW = vals[0];
    if (vals[1] >= 4 && vals[1] <= 64) *outCellH = vals[1];
    if (vals[2] >= 1 && vals[2] <= 64) *outCols = vals[2];
    if (vals[3] >= 0 && vals[3] <= 255) *outFirst = vals[3];
}

static void StripExtension(const wchar_t* src, wchar_t* dst, int maxChars) {
    wchar_t* dot;
    wcsncpy(dst, src, maxChars - 1);
    dst[maxChars - 1] = L'\0';
    dot = wcsrchr(dst, L'.');
    if (dot) *dot = L'\0';
}

static void AddDiscoveredFont(const wchar_t* dir, const wchar_t* fileName, int type) {
    FontEntry* fe;
    if (g_fontCount >= MAX_FONTS) return;

    fe = &g_fonts[g_fontCount];
    memset(fe, 0, sizeof(FontEntry));

    _snwprintf(fe->path, MAX_PATH - 1, L"%s%s", dir, fileName);
    fe->path[MAX_PATH - 1] = L'\0';

    wcsncpy(fe->fileName, fileName, 63);
    fe->fileName[63] = L'\0';

    StripExtension(fileName, fe->faceName, 63);
    fe->fontType = type;

    if (type == FTYPE_CUSTOM_SHEET) {
        ParseSheetMetrics(fileName, &fe->cellW, &fe->cellH, &fe->cols, &fe->firstChar);
        fe->glyphCount = MAX_BMP_GLYPHS;
    }

    g_fontCount++;
}

static void ScanFontDirectory(const wchar_t* dir) {
    wchar_t spec[MAX_PATH];
    WIN32_FIND_DATAW ffd;
    HANDLE hFind;

    _snwprintf(spec, MAX_PATH - 1, L"%s*.*", dir);
    spec[MAX_PATH - 1] = L'\0';

    hFind = FindFirstFileW(spec, &ffd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (g_fontCount >= MAX_FONTS) break;
        if (!(ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            const wchar_t* ext = wcsrchr(ffd.cFileName, L'.');
            if (ext) {
                if (_wcsicmp(ext, L".ttf") == 0 || _wcsicmp(ext, L".fon") == 0) {
                    AddDiscoveredFont(dir, ffd.cFileName, FTYPE_TTF_FON);
                } else if (_wcsicmp(ext, L".bmp") == 0 || _wcsicmp(ext, L".fnt") == 0) {
                    AddDiscoveredFont(dir, ffd.cFileName, FTYPE_CUSTOM_SHEET);
                }
            }
        }
    } while (FindNextFileW(hFind, &ffd));

    FindClose(hFind);
}

static void UnloadActiveFont(void) {
    if (g_activeHFont) {
        DeleteObject(g_activeHFont);
        g_activeHFont = NULL;
    }
    if (g_activeFontIdx >= 0 && g_activeFontIdx < g_fontCount) {
        FontEntry* fe = &g_fonts[g_activeFontIdx];
        if (fe->fontType == FTYPE_TTF_FON && fe->addedRes > 0 && g_pRemoveFontResourceW) {
            g_pRemoveFontResourceW(fe->path);
            fe->addedRes = 0;
        }
        if (fe->hSheetBmp) {
            DeleteObject(fe->hSheetBmp);
            fe->hSheetBmp = NULL;
        }
    }
}

static HFONT BuildScaledGdiFont(HDC hdc, const wchar_t* faceName, int pxHeight, BOOL bold) {
    LOGFONTW lf;
    int dpiY = GetDeviceCaps(hdc, LOGPIXELSY);
    int height = pxHeight;

    if (dpiY > 0 && pxHeight > 0) {
        height = -MulDivSafe(pxHeight, 72, dpiY);
        if (height == 0) height = -pxHeight;
    } else if (pxHeight > 0) {
        height = -pxHeight;
    }

    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = height;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wcsncpy(lf.lfFaceName, faceName, LF_FACESIZE - 1);

    if (g_pCreateFontIndirectW) {
        return g_pCreateFontIndirectW(&lf);
    }
    return (HFONT)GetStockObject(SYSTEM_FONT);
}

static void ActivateFontIndex(HDC hdc, int idx, int pxHeight) {
    FontEntry* fe;

    UnloadActiveFont();

    if (g_fontCount <= 0) {
        g_activeFontIdx = -1;
        g_activeHFont = (HFONT)GetStockObject(SYSTEM_FONT);
        return;
    }

    if (idx < 0) idx = g_fontCount - 1;
    if (idx >= g_fontCount) idx = 0;

    g_activeFontIdx = idx;
    g_activeFontPx = pxHeight;
    fe = &g_fonts[g_activeFontIdx];

    if (fe->fontType == FTYPE_TTF_FON) {
        if (g_pAddFontResourceW) {
            fe->addedRes = g_pAddFontResourceW(fe->path);
        }
        g_activeHFont = BuildScaledGdiFont(hdc, fe->faceName, pxHeight, FALSE);
        if (!g_activeHFont) {
            g_activeHFont = BuildScaledGdiFont(hdc, L"Tahoma", pxHeight, FALSE);
        }
    } else if (fe->fontType == FTYPE_CUSTOM_SHEET) {
        HBITMAP bmp = (HBITMAP)LoadImageW(NULL, fe->path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE);
        if (bmp) {
            BITMAP bm;
            fe->hSheetBmp = bmp;
            if (GetObjectW(bmp, sizeof(BITMAP), &bm) == sizeof(BITMAP)) {
                fe->sheetW = bm.bmWidth;
                fe->sheetH = bm.bmHeight;
                if (fe->cellW > 0 && fe->sheetW >= fe->cellW) {
                    fe->cols = fe->sheetW / fe->cellW;
                }
            }
        }
        g_activeHFont = BuildScaledGdiFont(hdc, L"Tahoma", pxHeight, FALSE);
    } else {
        g_activeHFont = (HFONT)GetStockObject(SYSTEM_FONT);
    }
}

static void DiscoverAllFonts(void) {
    g_fontCount = 0;
    ScanFontDirectory(L"\\My Flash Disk\\Fonts\\");
    ScanFontDirectory(L"\\Storage Card\\Fonts\\");
    ScanFontDirectory(L"\\Windows\\Fonts\\");
}

/* Specular top-edge highlight button drawing (GradientFill + 1px hairline border) */
static void DrawHairlineButton(const DRAWITEMSTRUCT* dis, const Palette565* pal, BOOL highlight) {
    BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
    COLORREF baseTop = highlight ? pal->accent : pal->panel;
    COLORREF baseBot = pressed ? pal->bg : pal->badgeBg;
    COLORREF borderCol = highlight ? pal->inkHighContrast : pal->hairline;
    RECT rc = dis->rcItem;
    HFONT fnt;
    HFONT oldFnt;
    wchar_t label[32] = {0};

    if (g_pGradientFill) {
        TRIVERTEX verts[2];
        GRADIENT_RECT gRect;

        verts[0].x = rc.left;
        verts[0].y = rc.top;
        verts[0].Red   = (COLOR16)(GetRValue(baseTop) << 8);
        verts[0].Green = (COLOR16)(GetGValue(baseTop) << 8);
        verts[0].Blue  = (COLOR16)(GetBValue(baseTop) << 8);
        verts[0].Alpha = 0x0000;

        verts[1].x = rc.right;
        verts[1].y = rc.bottom;
        verts[1].Red   = (COLOR16)(GetRValue(baseBot) << 8);
        verts[1].Green = (COLOR16)(GetGValue(baseBot) << 8);
        verts[1].Blue  = (COLOR16)(GetBValue(baseBot) << 8);
        verts[1].Alpha = 0x0000;

        gRect.UpperLeft  = 0;
        gRect.LowerRight = 1;

        g_pGradientFill(dis->hDC, verts, 2, &gRect, 1, GRADIENT_FILL_RECT_V);
    } else {
        HBRUSH br = CreateSolidBrush(pressed ? baseBot : baseTop);
        FillRect(dis->hDC, &rc, br);
        DeleteObject(br);
    }

    /* 1px top specular line */
    {
        HPEN specPen = CreatePen(PS_SOLID, 1, pal->inkHighContrast);
        HPEN oldPen = (HPEN)SelectObject(dis->hDC, specPen);
        MoveToEx(dis->hDC, rc.left + 1, rc.top + 1, NULL);
        LineTo(dis->hDC, rc.right - 1, rc.top + 1);
        SelectObject(dis->hDC, oldPen);
        DeleteObject(specPen);
    }

    /* 1px hairline border */
    {
        HPEN bPen = CreatePen(PS_SOLID, 1, borderCol);
        HBRUSH oldBr = (HBRUSH)SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
        HPEN oldPen = (HPEN)SelectObject(dis->hDC, bPen);
        Rectangle(dis->hDC, rc.left, rc.top, rc.right, rc.bottom);
        SelectObject(dis->hDC, oldPen);
        SelectObject(dis->hDC, oldBr);
        DeleteObject(bPen);
    }

    GetWindowTextW(dis->hwndItem, label, 31);
    fnt = BuildScaledGdiFont(dis->hDC, L"Tahoma", 11, TRUE);
    oldFnt = (HFONT)SelectObject(dis->hDC, fnt);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, highlight ? pal->bg : pal->inkHighContrast);

    if (pressed) {
        OffsetRect(&rc, 1, 1);
    }
    DrawTextW(dis->hDC, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dis->hDC, oldFnt);
    if (fnt) DeleteObject(fnt);
}

/* Custom bitmap sheet blitter */
static void BlitCustomSheetText(HDC hdc, const FontEntry* fe, const wchar_t* text, int x, int y) {
    HDC srcDc;
    HBITMAP oldBmp;
    int cx = x;
    int i;

    if (!fe || !fe->hSheetBmp || fe->cellW <= 0 || fe->cellH <= 0 || fe->cols <= 0) {
        return;
    }

    srcDc = CreateCompatibleDC(hdc);
    if (!srcDc) return;
    oldBmp = (HBITMAP)SelectObject(srcDc, fe->hSheetBmp);

    for (i = 0; text[i] != L'\0'; i++) {
        int code = (int)text[i];
        int glyphIdx = code - fe->firstChar;
        if (glyphIdx < 0) glyphIdx = 0;
        if (glyphIdx >= MAX_BMP_GLYPHS) glyphIdx = glyphIdx % MAX_BMP_GLYPHS;

        {
            int sx = (glyphIdx % fe->cols) * fe->cellW;
            int sy = (glyphIdx / fe->cols) * fe->cellH;
            BitBlt(hdc, cx, y, fe->cellW, fe->cellH, srcDc, sx, sy, SRCCOPY);
            cx += fe->cellW;
        }
    }

    SelectObject(srcDc, oldBmp);
    DeleteDC(srcDc);
}

/* Specimen View 1: Waterfall Scale (10, 12, 14, 18, 24, 32px) */
static void DrawWaterfallView(HDC hdc, const RECT* area, const Palette565* pal, const FontEntry* fe, const wchar_t* sample) {
    static const int sizes[] = { 10, 12, 14, 18, 24, 32 };
    int count = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int y = area->top + 4;
    HFONT metaFont = BuildScaledGdiFont(hdc, L"Tahoma", 10, TRUE);
    int i;

    for (i = 0; i < count; i++) {
        int px = sizes[i];
        int rowH = px + 6;
        wchar_t tag[16];
        RECT rTag;
        RECT rLine;

        if (y + rowH > area->bottom) break;

        _snwprintf(tag, 15, L"%2dpx", px);
        tag[15] = L'\0';

        rTag.left = area->left + 4;
        rTag.top = y + 2;
        rTag.right = area->left + 42;
        rTag.bottom = y + rowH;

        SelectObject(hdc, metaFont);
        SetTextColor(hdc, CompensatedInkColor(pal, px, TRUE));
        DrawTextW(hdc, tag, -1, &rTag, DT_LEFT | DT_TOP | DT_SINGLELINE);

        rLine.left = area->left + 46;
        rLine.top = y;
        rLine.right = area->right - 4;
        rLine.bottom = y + rowH;

        if (fe && fe->fontType == FTYPE_CUSTOM_SHEET && fe->hSheetBmp) {
            BlitCustomSheetText(hdc, fe, sample, rLine.left, rLine.top);
        } else {
            const wchar_t* face = fe ? fe->faceName : L"Tahoma";
            HFONT fLine = BuildScaledGdiFont(hdc, face, px, px > 28 ? TRUE : FALSE);
            HFONT oldF = (HFONT)SelectObject(hdc, fLine);
            SetTextColor(hdc, CompensatedInkColor(pal, px, FALSE));
            DrawTextW(hdc, sample, -1, &rLine, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, oldF);
            if (fLine) DeleteObject(fLine);
        }

        y += rowH;
    }

    if (metaFont) DeleteObject(metaFont);
}

/* Specimen View 2: In-Game HUD & Dialogue Mockup (320x240 reference) */
static void DrawGameHudView(HDC hdc, const RECT* area, const Palette565* pal, const FontEntry* fe, const wchar_t* sample) {
    RECT hudBar;
    RECT dlgBox;
    RECT aeroBtn;
    HFONT fHud;
    HFONT fDlg;
    HFONT oldF;
    HPEN pen;
    HBRUSH brPanel;
    HBRUSH brAccent;

    pen = CreatePen(PS_SOLID, 1, pal->hairline);
    brPanel = CreateSolidBrush(pal->panel);
    brAccent = CreateSolidBrush(pal->badgeBg);

    /* Top Simoleon & Quest HUD bar */
    hudBar.left = area->left + 6;
    hudBar.top = area->top + 6;
    hudBar.right = area->right - 6;
    hudBar.bottom = area->top + 32;

    SelectObject(hdc, brAccent);
    SelectObject(hdc, pen);
    Rectangle(hdc, hudBar.left, hudBar.top, hudBar.right, hudBar.bottom);

    /* Dialogue box */
    dlgBox.left = area->left + 6;
    dlgBox.top = hudBar.bottom + 8;
    dlgBox.right = area->right - 6;
    dlgBox.bottom = area->bottom - 38;
    if (dlgBox.bottom <= dlgBox.top + 20) {
        dlgBox.bottom = dlgBox.top + 28;
    }

    SelectObject(hdc, brPanel);
    Rectangle(hdc, dlgBox.left, dlgBox.top, dlgBox.right, dlgBox.bottom);

    /* Simulated Vista/7 Aero action pill */
    aeroBtn.left = area->right - 96;
    aeroBtn.top = area->bottom - 30;
    aeroBtn.right = area->right - 8;
    aeroBtn.bottom = area->bottom - 6;

    if (g_pGradientFill) {
        TRIVERTEX tv[2];
        GRADIENT_RECT gr;
        tv[0].x = aeroBtn.left;
        tv[0].y = aeroBtn.top;
        tv[0].Red = (COLOR16)(GetRValue(pal->accent) << 8);
        tv[0].Green = (COLOR16)(GetGValue(pal->accent) << 8);
        tv[0].Blue = (COLOR16)(GetBValue(pal->accent) << 8);
        tv[0].Alpha = 0;

        tv[1].x = aeroBtn.right;
        tv[1].y = aeroBtn.bottom;
        tv[1].Red = (COLOR16)(GetRValue(pal->badgeBg) << 8);
        tv[1].Green = (COLOR16)(GetGValue(pal->badgeBg) << 8);
        tv[1].Blue = (COLOR16)(GetBValue(pal->badgeBg) << 8);
        tv[1].Alpha = 0;

        gr.UpperLeft = 0;
        gr.LowerRight = 1;
        g_pGradientFill(hdc, tv, 2, &gr, 1, GRADIENT_FILL_RECT_V);
    } else {
        HBRUSH brB = CreateSolidBrush(pal->accent);
        FillRect(hdc, &aeroBtn, brB);
        DeleteObject(brB);
    }
    Rectangle(hdc, aeroBtn.left, aeroBtn.top, aeroBtn.right, aeroBtn.bottom);

    fHud = BuildScaledGdiFont(hdc, fe ? fe->faceName : L"Tahoma", 13, TRUE);
    fDlg = BuildScaledGdiFont(hdc, fe ? fe->faceName : L"Tahoma", 15, FALSE);
    oldF = (HFONT)SelectObject(hdc, fHud);

    SetTextColor(hdc, CompensatedInkColor(pal, 13, TRUE));
    {
        RECT rHudText = { hudBar.left + 8, hudBar.top + 5, hudBar.right - 8, hudBar.bottom - 4 };
        DrawTextW(hdc, L"§ 24,800  |  Léon & Enzo — C710 HUD", -1, &rHudText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdc, fDlg);
    SetTextColor(hdc, CompensatedInkColor(pal, 15, FALSE));
    {
        RECT rDlgText = { dlgBox.left + 8, dlgBox.top + 6, dlgBox.right - 8, dlgBox.bottom - 6 };
        DrawTextW(hdc, sample, -1, &rDlgText, DT_LEFT | DT_TOP | DT_WORDBREAK);
    }

    SelectObject(hdc, fHud);
    SetTextColor(hdc, pal->inkHighContrast);
    DrawTextW(hdc, L"CONTINUE >", -1, &aeroBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldF);
    if (fHud) DeleteObject(fHud);
    if (fDlg) DeleteObject(fDlg);
    DeleteObject(pen);
    DeleteObject(brPanel);
    DeleteObject(brAccent);
}

/* Specimen View 3: Glyph & Kerning Matrix with optical baseline & x-height grid */
static void DrawGlyphGridView(HDC hdc, const RECT* area, const Palette565* pal, const FontEntry* fe) {
    static const wchar_t* rows[] = {
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZ",
        L"abcdefghijklmnopqrstuvwxyz",
        L"0123456789!@#$%^&*()-+=[]",
        L"Alex Leon Enzo Liam Rory Jake"
    };
    int rowCount = (int)(sizeof(rows) / sizeof(rows[0]));
    int y = area->top + 6;
    int i;

    for (i = 0; i < rowCount; i++) {
        int px = 16;
        int cellH = 26;
        RECT rRow;

        if (y + cellH > area->bottom) break;

        rRow.left = area->left + 6;
        rRow.top = y;
        rRow.right = area->right - 6;
        rRow.bottom = y + cellH;

        if (g_showGrid) {
            HPEN gPen = CreatePen(PS_DOT, 1, pal->hairline);
            HPEN oldP = (HPEN)SelectObject(hdc, gPen);
            int baseY = rRow.bottom - 5;
            int xHtY = rRow.bottom - 13;

            MoveToEx(hdc, rRow.left, xHtY, NULL);
            LineTo(hdc, rRow.right, xHtY);

            MoveToEx(hdc, rRow.left, baseY, NULL);
            LineTo(hdc, rRow.right, baseY);

            SelectObject(hdc, oldP);
            DeleteObject(gPen);
        }

        if (fe && fe->fontType == FTYPE_CUSTOM_SHEET && fe->hSheetBmp) {
            BlitCustomSheetText(hdc, fe, rows[i], rRow.left, rRow.top + 2);
        } else {
            HFONT fGly = BuildScaledGdiFont(hdc, fe ? fe->faceName : L"Tahoma", px, FALSE);
            HFONT oldF = (HFONT)SelectObject(hdc, fGly);
            SetTextColor(hdc, CompensatedInkColor(pal, px, FALSE));
            DrawTextW(hdc, rows[i], -1, &rRow, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, oldF);
            if (fGly) DeleteObject(fGly);
        }

        y += cellH + 4;
    }
}

/* Specimen View 4: Custom Text Cycle */
static void DrawTextCycleView(HDC hdc, const RECT* area, const Palette565* pal, const FontEntry* fe) {
    const wchar_t* line = g_cycleTexts[g_textCycleIdx % CYCLE_TEXT_COUNT];
    RECT rBig;
    RECT rSmall;
    HFONT fBig;
    HFONT fSmall;
    HFONT oldF;

    rBig.left = area->left + 8;
    rBig.top = area->top + 8;
    rBig.right = area->right - 8;
    rBig.bottom = area->top + ((area->bottom - area->top) * 2) / 3;

    rSmall.left = area->left + 8;
    rSmall.top = rBig.bottom + 4;
    rSmall.right = area->right - 8;
    rSmall.bottom = area->bottom - 6;

    fBig = BuildScaledGdiFont(hdc, fe ? fe->faceName : L"Tahoma", 22, FALSE);
    fSmall = BuildScaledGdiFont(hdc, fe ? fe->faceName : L"Tahoma", 12, FALSE);
    oldF = (HFONT)SelectObject(hdc, fBig);

    SetTextColor(hdc, CompensatedInkColor(pal, 22, FALSE));
    DrawTextW(hdc, line, -1, &rBig, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

    SelectObject(hdc, fSmall);
    SetTextColor(hdc, CompensatedInkColor(pal, 12, TRUE));
    DrawTextW(hdc, line, -1, &rSmall, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

    SelectObject(hdc, oldF);
    if (fBig) DeleteObject(fBig);
    if (fSmall) DeleteObject(fSmall);
}

/* Save active RGB565 frame buffer to \My Flash Disk\font_preview.bmp */
static BOOL SaveScreenshotBmp(void) {
    HANDLE hFile;
    BITMAPFILEHEADER bfh;
    BITMAPINFOHEADER bih;
    DWORD rowBytes;
    DWORD imgBytes;
    DWORD written = 0;

    if (!g_memBits || g_bufW <= 0 || g_bufH <= 0) {
        return FALSE;
    }

    hFile = CreateFileW(
        L"\\My Flash Disk\\font_preview.bmp",
        GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    rowBytes = (DWORD)g_bufW * 2;
    imgBytes = rowBytes * (DWORD)g_bufH;

    memset(&bfh, 0, sizeof(bfh));
    bfh.bfType = 0x4D42; /* 'BM' */
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + imgBytes;

    memset(&bih, 0, sizeof(bih));
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = g_bufW;
    bih.biHeight = -g_bufH;
    bih.biPlanes = 1;
    bih.biBitCount = 16;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = imgBytes;

    WriteFile(hFile, &bfh, sizeof(bfh), &written, NULL);
    WriteFile(hFile, &bih, sizeof(bih), &written, NULL);
    WriteFile(hFile, g_memBits, imgBytes, &written, NULL);

    CloseHandle(hFile);
    return (written == imgBytes);
}

static void RenderFullFrame(HWND hwnd) {
    DWORD tStart = GetTickCount();
    RECT rc;
    const Palette565* pal = GetPalette(g_paletteIdx);
    const FontEntry* fe = (g_activeFontIdx >= 0 && g_activeFontIdx < g_fontCount) ? &g_fonts[g_activeFontIdx] : NULL;
    const wchar_t* sample = g_cycleTexts[g_textCycleIdx % CYCLE_TEXT_COUNT];
    int topHdrH = 22;
    int diagH = 18;
    int ctrlRowsH = 54;
    RECT rCanvas;
    RECT rDiag;
    HFONT fDiag;
    HFONT oldF;
    SIZE extSz = {0, 0};
    MEMORYSTATUS ms;

    GetClientRect(hwnd, &rc);
    if (!EnsureOffscreenBuffer(GetDC(hwnd), rc.right - rc.left, rc.bottom - rc.top)) {
        return;
    }

    /* Background fill (never pure #000000 or #FFFFFF) */
    {
        HBRUSH bgBr = CreateSolidBrush(pal->bg);
        FillRect(g_memDc, &rc, bgBr);
        DeleteObject(bgBr);
    }

    SetBkMode(g_memDc, TRANSPARENT);

    /* Top compact status header */
    {
        RECT rHdr = { 4, 2, rc.right - 4, topHdrH };
        wchar_t hdrBuf[128];
        HBRUSH hBr = CreateSolidBrush(pal->panel);
        HPEN hPen = CreatePen(PS_SOLID, 1, pal->hairline);
        HBRUSH oBr = (HBRUSH)SelectObject(g_memDc, hBr);
        HPEN oPn = (HPEN)SelectObject(g_memDc, hPen);

        Rectangle(g_memDc, rHdr.left, rHdr.top, rHdr.right, rHdr.bottom);
        SelectObject(g_memDc, oPn);
        SelectObject(g_memDc, oBr);
        DeleteObject(hPen);
        DeleteObject(hBr);

        fDiag = BuildScaledGdiFont(g_memDc, L"Tahoma", 11, TRUE);
        oldF = (HFONT)SelectObject(g_memDc, fDiag);
        SetTextColor(g_memDc, pal->accent);

        if (fe) {
            _snwprintf(
                hdrBuf,
                127,
                L"[%d/%d] %s | %s",
                g_activeFontIdx + 1,
                g_fontCount,
                fe->faceName,
                pal->name
            );
        } else {
            _snwprintf(hdrBuf, 127, L"[0/0] SysFallback | %s", pal->name);
        }
        hdrBuf[127] = L'\0';

        rHdr.left += 6;
        DrawTextW(g_memDc, hdrBuf, -1, &rHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(g_memDc, oldF);
        if (fDiag) DeleteObject(fDiag);
    }

    /* Main specimen canvas */
    rCanvas.left = 4;
    rCanvas.top = topHdrH + 3;
    rCanvas.right = rc.right - 4;
    rCanvas.bottom = rc.bottom - ctrlRowsH - diagH - 4;
    if (rCanvas.bottom < rCanvas.top + 40) {
        rCanvas.bottom = rCanvas.top + 40;
    }

    {
        HBRUSH cBr = CreateSolidBrush(pal->panel);
        HPEN cPen = CreatePen(PS_SOLID, 1, pal->hairline);
        HBRUSH oBr = (HBRUSH)SelectObject(g_memDc, cBr);
        HPEN oPn = (HPEN)SelectObject(g_memDc, cPen);

        Rectangle(g_memDc, rCanvas.left, rCanvas.top, rCanvas.right, rCanvas.bottom);
        SelectObject(g_memDc, oPn);
        SelectObject(g_memDc, oBr);
        DeleteObject(cPen);
        DeleteObject(cBr);
    }

    if (g_modeIdx == MODE_WATERFALL) {
        DrawWaterfallView(g_memDc, &rCanvas, pal, fe, sample);
    } else if (g_modeIdx == MODE_GAME_HUD) {
        DrawGameHudView(g_memDc, &rCanvas, pal, fe, sample);
    } else if (g_modeIdx == MODE_GLYPH_GRID) {
        DrawGlyphGridView(g_memDc, &rCanvas, pal, fe);
    } else {
        DrawTextCycleView(g_memDc, &rCanvas, pal, fe);
    }

    /* Diagnostic readout line (GetTextExtentPoint32, render ms, free RAM) */
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);

    fDiag = BuildScaledGdiFont(g_memDc, L"Tahoma", 10, FALSE);
    oldF = (HFONT)SelectObject(g_memDc, fDiag);
    if (g_activeHFont) {
        HFONT prevFont = (HFONT)SelectObject(g_memDc, g_activeHFont);
        GetTextExtentPoint32W(g_memDc, sample, (int)wcslen(sample), &extSz);
        SelectObject(g_memDc, prevFont);
    }

    g_lastRenderMs = GetTickCount() - tStart;

    rDiag.left = 4;
    rDiag.top = rCanvas.bottom + 2;
    rDiag.right = rc.right - 4;
    rDiag.bottom = rDiag.top + diagH;

    SetTextColor(g_memDc, pal->ink);
    {
        wchar_t dBuf[140];
        DWORD freeKb = (DWORD)(ms.dwAvailPhys / 1024);
        _snwprintf(
            dBuf,
            139,
            L"%ldx%ldpx | %lums | RAM:%luKB | %s",
            extSz.cx,
            extSz.cy,
            g_lastRenderMs,
            freeKb,
            g_toastMsg
        );
        dBuf[139] = L'\0';
        DrawTextW(g_memDc, dBuf, -1, &rDiag, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(g_memDc, oldF);
    if (fDiag) DeleteObject(fDiag);

    /* Blit completed offscreen frame to screen DC */
    {
        HDC winDc = GetDC(hwnd);
        if (winDc) {
            BitBlt(winDc, 0, 0, g_bufW, g_bufH, g_memDc, 0, 0, SRCCOPY);
            ReleaseDC(hwnd, winDc);
        }
    }
}

/* Compact 22px-26px stylus controls */
static void LayoutControls(HWND hwnd) {
    RECT rc;
    int w, h;
    int btnH = 24;
    int pad = 4;
    int gap = 3;
    int row1Y;
    int row2Y;
    int topW;
    int botW;

    GetClientRect(hwnd, &rc);
    w = rc.right - rc.left;
    h = rc.bottom - rc.top;

    row2Y = h - btnH - pad;
    row1Y = row2Y - btnH - gap;

    /* Row 1: PREV | NEXT | PAL | MODE | ROT */
    topW = (w - 2 * pad - 4 * gap) / 5;
    if (topW < 28) topW = 28;

    MoveWindow(g_btnPrev,    pad + 0 * (topW + gap), row1Y, topW, btnH, TRUE);
    MoveWindow(g_btnNext,    pad + 1 * (topW + gap), row1Y, topW, btnH, TRUE);
    MoveWindow(g_btnPalette, pad + 2 * (topW + gap), row1Y, topW, btnH, TRUE);
    MoveWindow(g_btnMode,    pad + 3 * (topW + gap), row1Y, topW, btnH, TRUE);
    MoveWindow(g_btnRotate,  pad + 4 * (topW + gap), row1Y, w - pad - (pad + 4 * (topW + gap)), btnH, TRUE);

    /* Row 2: TXT | GRID | BMP | EXIT */
    botW = (w - 2 * pad - 3 * gap) / 4;
    if (botW < 34) botW = 34;

    MoveWindow(g_btnText, pad + 0 * (botW + gap), row2Y, botW, btnH, TRUE);
    MoveWindow(g_btnGrid, pad + 1 * (botW + gap), row2Y, botW, btnH, TRUE);
    MoveWindow(g_btnSnap, pad + 2 * (botW + gap), row2Y, botW, btnH, TRUE);
    MoveWindow(g_btnExit, pad + 3 * (botW + gap), row2Y, w - pad - (pad + 3 * (botW + gap)), btnH, TRUE);
}

static void ApplyOrientation(HWND hwnd) {
    int targetW = g_landscape ? 320 : 240;
    int targetH = g_landscape ? 240 : 320;
    SetWindowPos(hwnd, NULL, 0, 0, targetW, targetH, SWP_NOZORDER | SWP_NOACTIVATE);
    LayoutControls(hwnd);
    RenderFullFrame(hwnd);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            LPCREATESTRUCTW cs = (LPCREATESTRUCTW)lParam;
            HINSTANCE hInst = cs->hInstance;
            DWORD bStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW;

            g_btnPrev    = CreateWindowW(L"BUTTON", L"<",    bStyle, 0, 0, 30, 24, hwnd, (HMENU)IDC_BTN_PREV,    hInst, NULL);
            g_btnNext    = CreateWindowW(L"BUTTON", L">",    bStyle, 0, 0, 30, 24, hwnd, (HMENU)IDC_BTN_NEXT,    hInst, NULL);
            g_btnPalette = CreateWindowW(L"BUTTON", L"PAL",  bStyle, 0, 0, 30, 24, hwnd, (HMENU)IDC_BTN_PALETTE, hInst, NULL);
            g_btnMode    = CreateWindowW(L"BUTTON", L"MODE", bStyle, 0, 0, 30, 24, hwnd, (HMENU)IDC_BTN_MODE,    hInst, NULL);
            g_btnRotate  = CreateWindowW(L"BUTTON", L"ROT",  bStyle, 0, 0, 30, 24, hwnd, (HMENU)IDC_BTN_ROTATE,  hInst, NULL);

            g_btnText    = CreateWindowW(L"BUTTON", L"TXT",  bStyle, 0, 0, 40, 24, hwnd, (HMENU)IDC_BTN_TEXT,    hInst, NULL);
            g_btnGrid    = CreateWindowW(L"BUTTON", L"GRID", bStyle, 0, 0, 40, 24, hwnd, (HMENU)IDC_BTN_GRID,    hInst, NULL);
            g_btnSnap    = CreateWindowW(L"BUTTON", L"BMP",  bStyle, 0, 0, 40, 24, hwnd, (HMENU)IDC_BTN_SNAP,    hInst, NULL);
            g_btnExit    = CreateWindowW(L"BUTTON", L"EXIT", bStyle, 0, 0, 40, 24, hwnd, (HMENU)IDC_BTN_EXIT,    hInst, NULL);

            DiscoverAllFonts();
            {
                HDC hdc = GetDC(hwnd);
                ActivateFontIndex(hdc, 0, 16);
                ReleaseDC(hwnd, hdc);
            }

            LayoutControls(hwnd);
            RenderFullFrame(hwnd);
            break;
        }

        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lParam;
            const Palette565* pal = GetPalette(g_paletteIdx);
            BOOL hi = FALSE;

            if (!dis) return FALSE;
            if (dis->CtlID == IDC_BTN_GRID && g_showGrid) hi = TRUE;
            if (dis->CtlID == IDC_BTN_ROTATE && g_landscape) hi = TRUE;

            DrawHairlineButton(dis, pal, hi);
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            HDC hdc = GetDC(hwnd);

            if (id == IDC_BTN_PREV) {
                ActivateFontIndex(hdc, g_activeFontIdx - 1, g_activeFontPx);
                SetToast(L"Prev font");
            } else if (id == IDC_BTN_NEXT) {
                ActivateFontIndex(hdc, g_activeFontIdx + 1, g_activeFontPx);
                SetToast(L"Next font");
            } else if (id == IDC_BTN_PALETTE) {
                g_paletteIdx = (g_paletteIdx + 1) % PAL_COUNT;
                SetToast(GetPalette(g_paletteIdx)->name);
            } else if (id == IDC_BTN_MODE) {
                g_modeIdx = (g_modeIdx + 1) % MODE_COUNT;
                SetToast(L"Mode switched");
            } else if (id == IDC_BTN_ROTATE) {
                g_landscape = !g_landscape;
                SetToast(g_landscape ? L"320x240 Land" : L"240x320 Port");
                if (hdc) ReleaseDC(hwnd, hdc);
                ApplyOrientation(hwnd);
                return 0;
            } else if (id == IDC_BTN_TEXT) {
                g_textCycleIdx = (g_textCycleIdx + 1) % CYCLE_TEXT_COUNT;
                SetToast(L"Sample cycled");
            } else if (id == IDC_BTN_GRID) {
                g_showGrid = !g_showGrid;
                SetToast(g_showGrid ? L"Grid ON" : L"Grid OFF");
            } else if (id == IDC_BTN_SNAP) {
                if (SaveScreenshotBmp()) {
                    SetToast(L"Saved font_preview.bmp");
                } else {
                    SetToast(L"BMP save failed");
                }
            } else if (id == IDC_BTN_EXIT) {
                if (hdc) ReleaseDC(hwnd, hdc);
                DestroyWindow(hwnd);
                return 0;
            }

            if (hdc) ReleaseDC(hwnd, hdc);
            RenderFullFrame(hwnd);
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            if (g_memDc && g_bufW > 0 && g_bufH > 0) {
                BitBlt(ps.hdc, 0, 0, g_bufW, g_bufH, g_memDc, 0, 0, SRCCOPY);
            } else {
                EndPaint(hwnd, &ps);
                RenderFullFrame(hwnd);
                return 0;
            }
            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY: {
            UnloadActiveFont();
            DestroyOffscreenBuffer();
            PostQuitMessage(0);
            break;
        }
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    const wchar_t* clsName = L"C710FontStudioClass";
    WNDCLASSW wc;
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    ResolveDynamicApis();

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = NULL;
    wc.lpszClassName = clsName;

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    hwnd = CreateWindowW(
        clsName,
        L"C710 Font Studio",
        WS_VISIBLE | WS_POPUP,
        0,
        0,
        240,
        320,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    RenderFullFrame(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}