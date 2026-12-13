#include <windows.h>
#include <commctrl.h>
#include <string.h>
#include <wchar.h>

#define MAX_FONTS       128

#define ID_BTN_PREV     101
#define ID_BTN_NEXT     102
#define ID_BTN_FILTER   103
#define ID_BTN_VS       104
#define ID_BTN_PRESET   105
#define ID_BTN_DBG      106
#define ID_BTN_EXIT     107

#define FILTER_ALL      0
#define FILTER_CUSTOM   1
#define FILTER_BUILTIN  2

#define PRESET_UI       0
#define PRESET_MONO     1
#define PRESET_MIX      2

typedef struct {
    wchar_t faceName[128];
    wchar_t filePath[MAX_PATH];
    int addedCount;
    BOOL isCustom;
} FontEntry;

static FontEntry g_fonts[MAX_FONTS];
static int g_fontCount = 0;

static int g_viewList[MAX_FONTS];
static int g_viewCount = 0;
static int g_viewPos = -1;

static int g_filterMode = FILTER_ALL;
static int g_presetMode = PRESET_UI;
static BOOL g_sideBySide = FALSE;
static BOOL g_debugOpen = FALSE;

static int g_firstCustomIdx = -1;
static int g_firstBuiltinIdx = -1;

static HWND g_btnPrev = NULL;
static HWND g_btnNext = NULL;
static HWND g_btnFilter = NULL;
static HWND g_btnVs = NULL;
static HWND g_btnPreset = NULL;
static HWND g_btnDbg = NULL;
static HWND g_btnExit = NULL;

static wchar_t g_dbgSummary[220] = L"Init...";
static int g_customCount = 0;
static int g_builtinCount = 0;

static int ScaleBy72(int pt, int dpiY) {
    long num = (long)pt * (long)(dpiY > 0 ? dpiY : 96);
    if (num >= 0) {
        return (int)((num + 36) / 72);
    }
    return (int)((num - 36) / 72);
}

static BOOL SameFace(const wchar_t* a, const wchar_t* b) {
    return _wcsicmp(a, b) == 0;
}

static BOOL ExistsFace(const wchar_t* face) {
    int i;
    for (i = 0; i < g_fontCount; i++) {
        if (SameFace(g_fonts[i].faceName, face)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void RegisterFontItem(const wchar_t* face, const wchar_t* path, int addedCount, BOOL isCustom) {
    FontEntry* fe;
    if (g_fontCount >= MAX_FONTS) {
        return;
    }
    if (!face || face[0] == L'\0') {
        return;
    }
    if (ExistsFace(face)) {
        return;
    }

    fe = &g_fonts[g_fontCount];
    memset(fe, 0, sizeof(FontEntry));

    wcsncpy(fe->faceName, face, 127);
    fe->faceName[127] = L'\0';

    if (path) {
        wcsncpy(fe->filePath, path, MAX_PATH - 1);
        fe->filePath[MAX_PATH - 1] = L'\0';
    }

    fe->addedCount = addedCount;
    fe->isCustom = isCustom;

    if (isCustom) {
        g_customCount++;
        if (g_firstCustomIdx < 0) {
            g_firstCustomIdx = g_fontCount;
        }
    } else {
        g_builtinCount++;
        if (g_firstBuiltinIdx < 0) {
            g_firstBuiltinIdx = g_fontCount;
        }
    }

    g_fontCount++;
}

static void GuessFaceFromFilename(const wchar_t* fileName, wchar_t* outFace, size_t maxChars) {
    wcsncpy(outFace, fileName, maxChars - 1);
    outFace[maxChars - 1] = L'\0';

    wchar_t* dot = wcsrchr(outFace, L'.');
    if (dot) {
        *dot = L'\0';
    }
}

static void WalkTreeForTtf(const wchar_t* dirWithSlash, int depth) {
    wchar_t pattern[MAX_PATH] = {0};
    WIN32_FIND_DATAW ffd;
    HANDLE hFind;

    if (depth > 8 || g_fontCount >= MAX_FONTS) {
        return;
    }

    _snwprintf(pattern, MAX_PATH - 1, L"%s*", dirWithSlash);
    pattern[MAX_PATH - 1] = L'\0';

    hFind = FindFirstFileW(pattern, &ffd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (g_fontCount >= MAX_FONTS) {
            break;
        }
        if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
            continue;
        }

        if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            wchar_t nextDir[MAX_PATH] = {0};
            _snwprintf(nextDir, MAX_PATH - 1, L"%s%s\\", dirWithSlash, ffd.cFileName);
            nextDir[MAX_PATH - 1] = L'\0';
            WalkTreeForTtf(nextDir, depth + 1);
        } else {
            const wchar_t* ext = wcsrchr(ffd.cFileName, L'.');
            if (ext && _wcsicmp(ext, L".ttf") == 0) {
                wchar_t fullPath[MAX_PATH] = {0};
                wchar_t faceGuess[128] = {0};
                int added;

                _snwprintf(fullPath, MAX_PATH - 1, L"%s%s", dirWithSlash, ffd.cFileName);
                fullPath[MAX_PATH - 1] = L'\0';

                GuessFaceFromFilename(ffd.cFileName, faceGuess, 128);
                added = AddFontResourceW(fullPath);
                RegisterFontItem(faceGuess, fullPath, added, TRUE);
            }
        }
    } while (FindNextFileW(hFind, &ffd));

    FindClose(hFind);
}

static int CALLBACK EnumBuiltInFontProc(
    const LOGFONTW* lpelf,
    const TEXTMETRICW* lpntm,
    DWORD FontType,
    LPARAM lParam
) {
    (void)lpntm;
    (void)FontType;
    (void)lParam;

    if (!lpelf || g_fontCount >= MAX_FONTS) {
        return 0;
    }

    if (lpelf->lfFaceName[0] != L'\0') {
        RegisterFontItem(lpelf->lfFaceName, L"<ROM / Built-in GDI>", 1, FALSE);
    }

    return 1;
}

static void RebuildFilteredView(void) {
    int i;
    g_viewCount = 0;

    for (i = 0; i < g_fontCount; i++) {
        BOOL match = FALSE;
        if (g_filterMode == FILTER_ALL) {
            match = TRUE;
        } else if (g_filterMode == FILTER_CUSTOM && g_fonts[i].isCustom) {
            match = TRUE;
        } else if (g_filterMode == FILTER_BUILTIN && !g_fonts[i].isCustom) {
            match = TRUE;
        }

        if (match && g_viewCount < MAX_FONTS) {
            g_viewList[g_viewCount++] = i;
        }
    }

    g_viewPos = (g_viewCount > 0) ? 0 : -1;
}

static void DiscoverAllFonts(void) {
    HDC hdc;

    g_fontCount = 0;
    g_customCount = 0;
    g_builtinCount = 0;
    g_firstCustomIdx = -1;
    g_firstBuiltinIdx = -1;

    /* 1. Tree walk pe intregul dispozitiv (flash + SD) pentru fonturi custom .ttf */
    WalkTreeForTtf(L"\\", 0);

    /* 2. Enumerare fonturi built-in din sistem */
    hdc = GetDC(NULL);
    if (hdc) {
        EnumFontFamiliesW(hdc, NULL, EnumBuiltInFontProc, 0);
        ReleaseDC(NULL, hdc);
    }

    RebuildFilteredView();

    _snwprintf(
        g_dbgSummary,
        219,
        L"Custom .ttf: %d | Built-in: %d | Total: %d",
        g_customCount,
        g_builtinCount,
        g_fontCount
    );
    g_dbgSummary[219] = L'\0';
}

static void CleanupCustomFonts(void) {
    int i;
    for (i = 0; i < g_fontCount; i++) {
        if (g_fonts[i].isCustom && g_fonts[i].addedCount > 0 && g_fonts[i].filePath[0] != L'\0') {
            RemoveFontResourceW(g_fonts[i].filePath);
        }
    }
}

static HFONT MakeFont(HDC hdc, int pt, BOOL bold, const wchar_t* face) {
    int dpiY = GetDeviceCaps(hdc, LOGPIXELSY);
    int h = -ScaleBy72(pt, dpiY);

    return CreateFontW(
        h,
        0,
        0,
        0,
        bold ? FW_BOLD : FW_NORMAL,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_TT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        face
    );
}

static void DrawGradient(HDC hdc, const RECT* rc, COLORREF cTop, COLORREF cBot) {
    int h = rc->bottom - rc->top;
    int w = rc->right - rc->left;
    int y;

    if (h <= 0 || w <= 0) {
        return;
    }

    for (y = 0; y < h; y++) {
        int r = GetRValue(cTop) + ((GetRValue(cBot) - GetRValue(cTop)) * y) / h;
        int g = GetGValue(cTop) + ((GetGValue(cBot) - GetGValue(cTop)) * y) / h;
        int b = GetBValue(cTop) + ((GetBValue(cBot) - GetBValue(cTop)) * y) / h;

        HPEN pen = CreatePen(PS_SOLID, 1, RGB(r, g, b));
        HPEN oldPen = (HPEN)SelectObject(hdc, pen);
        MoveToEx(hdc, rc->left, rc->top + y, NULL);
        LineTo(hdc, rc->right, rc->top + y);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }
}

static void DrawPanel(HDC hdc, const RECT* rc, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, border);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, br);
    HPEN oldPn = (HPEN)SelectObject(hdc, pn);

    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, 7, 7);

    SelectObject(hdc, oldPn);
    SelectObject(hdc, oldBr);
    DeleteObject(pn);
    DeleteObject(br);
}

static void DrawRatioBar(HDC hdc, const RECT* rc) {
    int w = rc->right - rc->left;
    int total = g_customCount + g_builtinCount;
    int customW = 0;

    DrawPanel(hdc, rc, RGB(34, 41, 52), RGB(64, 75, 92));

    if (w > 4 && total > 0) {
        customW = ((w - 4) * g_customCount) / total;
        if (g_customCount > 0 && customW < 4) {
            customW = 4;
        }
        if (customW > w - 4) {
            customW = w - 4;
        }

        if (customW > 0) {
            RECT rC = { rc->left + 2, rc->top + 2, rc->left + 2 + customW, rc->bottom - 2 };
            HBRUSH brC = CreateSolidBrush(RGB(82, 185, 145));
            FillRect(hdc, &rC, brC);
            DeleteObject(brC);
        }

        if (rc->left + 2 + customW < rc->right - 2) {
            RECT rB = { rc->left + 2 + customW, rc->top + 2, rc->right - 2, rc->bottom - 2 };
            HBRUSH brB = CreateSolidBrush(RGB(96, 152, 225));
            FillRect(hdc, &rB, brB);
            DeleteObject(brB);
        }
    }
}

static void DrawOwnerBtn(const DRAWITEMSTRUCT* dis, COLORREF accentBorder, COLORREF activeTop, COLORREF activeBot) {
    BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
    BOOL focused = (dis->itemState & ODS_FOCUS) != 0;

    COLORREF top = pressed ? activeTop : RGB(44, 52, 65);
    COLORREF bot = pressed ? activeBot : RGB(31, 37, 47);
    COLORREF brd = (focused || pressed) ? accentBorder : RGB(78, 90, 108);

    DrawGradient(dis->hDC, &dis->rcItem, top, bot);

    HPEN pen = CreatePen(PS_SOLID, 1, brd);
    HBRUSH oldBr = (HBRUSH)SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
    HPEN oldPn = (HPEN)SelectObject(dis->hDC, pen);
    Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top, dis->rcItem.right, dis->rcItem.bottom);
    SelectObject(dis->hDC, oldPn);
    SelectObject(dis->hDC, oldBr);
    DeleteObject(pen);

    wchar_t txt[32] = {0};
    GetWindowTextW(dis->hwndItem, txt, 31);

    HFONT fnt = MakeFont(dis->hDC, 9, TRUE, L"Tahoma");
    HFONT oldFnt = (HFONT)SelectObject(dis->hDC, fnt);

    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, RGB(236, 241, 247));

    RECT tr = dis->rcItem;
    if (pressed) {
        OffsetRect(&tr, 1, 1);
    }
    DrawTextW(dis->hDC, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dis->hDC, oldFnt);
    if (fnt) DeleteObject(fnt);
}

static const wchar_t* GetFilterName(void) {
    if (g_filterMode == FILTER_CUSTOM) return L"CUSTOM";
    if (g_filterMode == FILTER_BUILTIN) return L"BUILT-IN";
    return L"ALL";
}

static const wchar_t* GetPresetName(void) {
    if (g_presetMode == PRESET_MONO) return L"MONO";
    if (g_presetMode == PRESET_MIX) return L"MIX";
    return L"UI";
}

static const wchar_t* GetSampleLine(void) {
    if (g_presetMode == PRESET_MONO) {
        return L"ID-042 12:00:01 [OK] 0123456789 A-Z a-z";
    }
    if (g_presetMode == PRESET_MIX) {
        return L"Titlu Clar 123 — Abc Def Ghj 0123456789";
    }
    return L"Interfata curata: ABCDEF abcdef 0123456789";
}

static int PickComparisonPartner(const FontEntry* current) {
    if (!current) {
        return -1;
    }
    if (current->isCustom) {
        return g_firstBuiltinIdx;
    }
    return g_firstCustomIdx;
}

static void DrawSingleColumn(HDC hdc, const RECT* rc, const FontEntry* fe, const wchar_t* badge, COLORREF badgeCol) {
    DrawPanel(hdc, rc, RGB(28, 34, 44), badgeCol);

    HFONT fMeta = MakeFont(hdc, 8, TRUE, L"Tahoma");
    HFONT oldFnt = (HFONT)SelectObject(hdc, fMeta);
    SetBkMode(hdc, TRANSPARENT);

    RECT rTag = { rc->left + 6, rc->top + 4, rc->right - 6, rc->top + 18 };
    SetTextColor(hdc, badgeCol);
    DrawTextW(hdc, badge, -1, &rTag, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (!fe) {
        SetTextColor(hdc, RGB(185, 196, 210));
        RECT rNo = { rc->left + 6, rc->top + 22, rc->right - 6, rc->bottom - 6 };
        DrawTextW(hdc, L"Indisponibil in aceasta categorie", -1, &rNo, DT_LEFT | DT_TOP | DT_WORDBREAK);
        SelectObject(hdc, oldFnt);
        if (fMeta) DeleteObject(fMeta);
        return;
    }

    HFONT fHead = MakeFont(hdc, 12, TRUE, fe->faceName);
    HFONT fBody = MakeFont(hdc, 10, FALSE, fe->faceName);

    RECT rName = { rc->left + 6, rc->top + 20, rc->right - 6, rc->top + 46 };
    RECT rTxt = { rc->left + 6, rc->top + 48, rc->right - 6, rc->bottom - 6 };

    SelectObject(hdc, fHead);
    SetTextColor(hdc, RGB(242, 246, 250));
    DrawTextW(hdc, fe->faceName, -1, &rName, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, fBody);
    SetTextColor(hdc, RGB(202, 214, 228));
    DrawTextW(hdc, GetSampleLine(), -1, &rTxt, DT_LEFT | DT_TOP | DT_WORDBREAK);

    SelectObject(hdc, oldFnt);
    if (fHead) DeleteObject(fHead);
    if (fBody) DeleteObject(fBody);
    if (fMeta) DeleteObject(fMeta);
}

static void DrawScene(HWND hwnd, HDC hdc) {
    RECT rc;
    GetClientRect(hwnd, &rc);

    DrawGradient(hdc, &rc, RGB(26, 31, 40), RGB(17, 21, 28));

    int pad = 6;
    int topBarH = 26;
    int botAreaH = 68;

    RECT rTop = { pad, pad, rc.right - pad - 46, pad + topBarH };
    RECT rRatio = { pad, rTop.bottom + 4, rc.right - pad, rTop.bottom + 12 };
    RECT rMain = { pad, rRatio.bottom + 5, rc.right - pad, rc.bottom - botAreaH - pad };

    if (rMain.bottom < rMain.top + 36) {
        rMain.bottom = rMain.top + 36;
    }

    DrawPanel(hdc, &rTop, RGB(33, 40, 52), RGB(70, 84, 106));
    DrawRatioBar(hdc, &rRatio);

    HFONT fUi = MakeFont(hdc, 9, TRUE, L"Tahoma");
    HFONT oldFnt = (HFONT)SelectObject(hdc, fUi);
    SetBkMode(hdc, TRANSPARENT);

    const FontEntry* cur = NULL;
    if (g_viewPos >= 0 && g_viewCount > 0) {
        cur = &g_fonts[g_viewList[g_viewPos]];
    }

    wchar_t hdr[180] = {0};
    if (cur) {
        _snwprintf(
            hdr,
            179,
            L"[%s %d/%d] %s (%s)",
            GetFilterName(),
            g_viewPos + 1,
            g_viewCount,
            cur->faceName,
            cur->isCustom ? L"CUSTOM" : L"BUILT-IN"
        );
    } else {
        _snwprintf(hdr, 179, L"[%s 0/0] Nimic selectat", GetFilterName());
    }
    hdr[179] = L'\0';

    SetTextColor(hdc, cur && cur->isCustom ? RGB(105, 215, 168) : RGB(130, 184, 245));
    RECT rHdrTxt = { rTop.left + 6, rTop.top + 2, rTop.right - 6, rTop.bottom - 2 };
    DrawTextW(hdc, hdr, -1, &rHdrTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (g_debugOpen) {
        DrawPanel(hdc, &rMain, RGB(24, 29, 38), RGB(215, 165, 75));

        RECT rDbg1 = { rMain.left + 8, rMain.top + 6, rMain.right - 8, rMain.top + 24 };
        RECT rDbg2 = { rMain.left + 8, rMain.top + 26, rMain.right - 8, rMain.top + 44 };
        RECT rDbg3 = { rMain.left + 8, rMain.top + 46, rMain.right - 8, rMain.bottom - 6 };

        SetTextColor(hdc, RGB(240, 195, 105));
        DrawTextW(hdc, g_dbgSummary, -1, &rDbg1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetTextColor(hdc, RGB(180, 200, 224));
        if (cur) {
            wchar_t line2[260] = {0};
            _snwprintf(line2, 259, L"Sursa: %s", cur->filePath);
            line2[259] = L'\0';
            DrawTextW(hdc, line2, -1, &rDbg2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            wchar_t line3[200] = {0};
            _snwprintf(
                line3,
                199,
                L"Tip: %s | AddFontResourceW: %d | Preset: %s",
                cur->isCustom ? L"Custom TTF" : L"Built-in",
                cur->addedCount,
                GetPresetName()
            );
            line3[199] = L'\0';
            DrawTextW(hdc, line3, -1, &rDbg3, DT_LEFT | DT_TOP | DT_WORDBREAK);
        } else {
            DrawTextW(hdc, L"Niciun font activ pentru detalii.", -1, &rDbg2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    } else if (g_sideBySide) {
        int midX = (rMain.left + rMain.right) / 2;
        RECT rLeft = { rMain.left, rMain.top, midX - 3, rMain.bottom };
        RECT rRight = { midX + 3, rMain.top, rMain.right, rMain.bottom };

        int partnerIdx = PickComparisonPartner(cur);
        const FontEntry* partner = (partnerIdx >= 0) ? &g_fonts[partnerIdx] : NULL;

        if (cur && cur->isCustom) {
            DrawSingleColumn(hdc, &rLeft, cur, L"CUSTOM (.TTF)", RGB(82, 185, 145));
            DrawSingleColumn(hdc, &rRight, partner, L"BUILT-IN", RGB(96, 152, 225));
        } else {
            DrawSingleColumn(hdc, &rLeft, partner, L"CUSTOM (.TTF)", RGB(82, 185, 145));
            DrawSingleColumn(hdc, &rRight, cur, L"BUILT-IN", RGB(96, 152, 225));
        }
    } else {
        COLORREF cardBorder = (cur && cur->isCustom) ? RGB(82, 185, 145) : RGB(96, 152, 225);
        DrawPanel(hdc, &rMain, RGB(28, 34, 44), cardBorder);

        if (cur) {
            HFONT fTitle = MakeFont(hdc, 15, TRUE, cur->faceName);
            HFONT fSample = MakeFont(hdc, 11, FALSE, cur->faceName);

            RECT rBadge = { rMain.left + 8, rMain.top + 6, rMain.right - 8, rMain.top + 22 };
            RECT rTitle = { rMain.left + 8, rMain.top + 24, rMain.right - 8, rMain.top + 54 };
            RECT rSample = { rMain.left + 8, rMain.top + 56, rMain.right - 8, rMain.bottom - 20 };
            RECT rFoot = { rMain.left + 8, rMain.bottom - 18, rMain.right - 8, rMain.bottom - 4 };

            SetTextColor(hdc, cur->isCustom ? RGB(105, 215, 168) : RGB(130, 184, 245));
            DrawTextW(
                hdc,
                cur->isCustom ? L"CUSTOM FONT (SD / DEVICE .TTF)" : L"BUILT-IN FONT (SYSTEM / ROM)",
                -1,
                &rBadge,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE
            );

            SelectObject(hdc, fTitle);
            SetTextColor(hdc, RGB(242, 246, 250));
            DrawTextW(hdc, cur->faceName, -1, &rTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, fSample);
            SetTextColor(hdc, RGB(204, 216, 230));
            DrawTextW(hdc, GetSampleLine(), -1, &rSample, DT_LEFT | DT_TOP | DT_WORDBREAK);

            SelectObject(hdc, fUi);
            SetTextColor(hdc, RGB(154, 174, 198));
            DrawTextW(hdc, cur->filePath, -1, &rFoot, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, fUi);
            if (fTitle) DeleteObject(fTitle);
            if (fSample) DeleteObject(fSample);
        } else {
            SetTextColor(hdc, RGB(215, 224, 236));
            RECT rEmpty = { rMain.left + 10, rMain.top + 10, rMain.right - 10, rMain.bottom - 10 };
            DrawTextW(
                hdc,
                L"Niciun font in filtrul curent. Apasa FILTER pentru ALL / CUSTOM / BUILT-IN.",
                -1,
                &rEmpty,
                DT_LEFT | DT_TOP | DT_WORDBREAK
            );
        }
    }

    SelectObject(hdc, oldFnt);
    if (fUi) DeleteObject(fUi);
}

static void LayoutButtons(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);

    int pad = 6;
    int gap = 6;
    int topBarH = 26;
    int rowH = 30;
    int row2Y = rc.bottom - rowH - pad;
    int row1Y = row2Y - rowH - 5;

    if (row1Y < topBarH + 18) {
        row1Y = topBarH + 18;
        row2Y = row1Y + rowH + 5;
    }

    /* Buton EXIT rapid in dreapta sus */
    if (g_btnExit) {
        MoveWindow(g_btnExit, rc.right - pad - 40, pad, 40, topBarH, TRUE);
    }

    /* Randul 1: < Prev | Next > | FILTER | VS */
    int w1 = (rc.right - (2 * pad) - (3 * gap)) / 4;
    if (w1 < 36) w1 = 36;

    if (g_btnPrev) MoveWindow(g_btnPrev, pad, row1Y, w1, rowH, TRUE);
    if (g_btnNext) MoveWindow(g_btnNext, pad + (w1 + gap), row1Y, w1, rowH, TRUE);
    if (g_btnFilter) MoveWindow(g_btnFilter, pad + 2 * (w1 + gap), row1Y, w1, rowH, TRUE);
    if (g_btnVs) MoveWindow(g_btnVs, pad + 3 * (w1 + gap), row1Y, w1, rowH, TRUE);

    /* Randul 2: PRESET | DBG */
    int w2 = (rc.right - (2 * pad) - gap) / 2;
    if (w2 < 50) w2 = 50;

    if (g_btnPreset) MoveWindow(g_btnPreset, pad, row2Y, w2, rowH, TRUE);
    if (g_btnDbg) MoveWindow(g_btnDbg, pad + w2 + gap, row2Y, w2, rowH, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            LPCREATESTRUCTW cs = (LPCREATESTRUCTW)lParam;

            g_btnExit = CreateWindowW(
                L"BUTTON", L"EXIT",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 40, 26, hwnd, (HMENU)ID_BTN_EXIT, cs->hInstance, NULL
            );

            g_btnPrev = CreateWindowW(
                L"BUTTON", L"< Prev",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 60, 30, hwnd, (HMENU)ID_BTN_PREV, cs->hInstance, NULL
            );

            g_btnNext = CreateWindowW(
                L"BUTTON", L"Next >",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 60, 30, hwnd, (HMENU)ID_BTN_NEXT, cs->hInstance, NULL
            );

            g_btnFilter = CreateWindowW(
                L"BUTTON", L"FILTER",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 60, 30, hwnd, (HMENU)ID_BTN_FILTER, cs->hInstance, NULL
            );

            g_btnVs = CreateWindowW(
                L"BUTTON", L"VS",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 60, 30, hwnd, (HMENU)ID_BTN_VS, cs->hInstance, NULL
            );

            g_btnPreset = CreateWindowW(
                L"BUTTON", L"PRESET: UI",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 100, 30, hwnd, (HMENU)ID_BTN_PRESET, cs->hInstance, NULL
            );

            g_btnDbg = CreateWindowW(
                L"BUTTON", L"DBG",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 100, 30, hwnd, (HMENU)ID_BTN_DBG, cs->hInstance, NULL
            );

            DiscoverAllFonts();
            LayoutButtons(hwnd);
            break;
        }

        case WM_SIZE: {
            LayoutButtons(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        }

        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lParam;
            if (!dis) break;

            if (dis->CtlID == ID_BTN_EXIT) {
                DrawOwnerBtn(dis, RGB(235, 110, 110), RGB(125, 38, 46), RGB(85, 24, 30));
                return TRUE;
            }
            if (dis->CtlID == ID_BTN_VS && g_sideBySide) {
                DrawOwnerBtn(dis, RGB(95, 205, 160), RGB(26, 86, 66), RGB(16, 58, 44));
                return TRUE;
            }
            if (dis->CtlID == ID_BTN_DBG && g_debugOpen) {
                DrawOwnerBtn(dis, RGB(235, 180, 75), RGB(112, 82, 24), RGB(76, 54, 14));
                return TRUE;
            }
            DrawOwnerBtn(dis, RGB(115, 175, 240), RGB(34, 72, 118), RGB(22, 48, 82));
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);

            if (id == ID_BTN_EXIT) {
                DestroyWindow(hwnd);
            } else if (id == ID_BTN_PREV && g_viewCount > 0) {
                g_viewPos = (g_viewPos - 1 + g_viewCount) % g_viewCount;
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == ID_BTN_NEXT && g_viewCount > 0) {
                g_viewPos = (g_viewPos + 1) % g_viewCount;
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == ID_BTN_FILTER) {
                g_filterMode = (g_filterMode + 1) % 3;
                RebuildFilteredView();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == ID_BTN_VS) {
                g_sideBySide = !g_sideBySide;
                if (g_sideBySide) {
                    g_debugOpen = FALSE;
                }
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == ID_BTN_PRESET) {
                g_presetMode = (g_presetMode + 1) % 3;
                if (g_btnPreset) {
                    wchar_t buf[32] = {0};
                    _snwprintf(buf, 31, L"PRESET: %s", GetPresetName());
                    buf[31] = L'\0';
                    SetWindowTextW(g_btnPreset, buf);
                }
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == ID_BTN_DBG) {
                g_debugOpen = !g_debugOpen;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            DrawScene(hwnd, hdc);
            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY: {
            CleanupCustomFonts();
            PostQuitMessage(0);
            break;
        }
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    const wchar_t* clsName = L"C710FontComparatorWnd";

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = NULL;
    wc.lpszClassName = clsName;

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
    if (w <= 0) w = 320;
    if (h <= 0) h = 240;

    HWND hwnd = CreateWindowW(
        clsName,
        L"Font Test — Custom vs Built-in",
        WS_VISIBLE | WS_POPUP,
        0,
        0,
        w,
        h,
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

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}