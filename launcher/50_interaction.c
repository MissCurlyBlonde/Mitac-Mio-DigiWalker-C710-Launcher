/* ============================================================================================
 * SECTION 16 - THEMES LIST, SETTINGS TILE, TILE ORDER FILE, TOASTS
 * What it does : The Themes screen rows, the Settings tile (names on/off, tile order), tiles.txt
 *               saving, the file browser and the small pop-up messages.
 * Main parts   : theme_row_at, v2_subscreen_bg, v2_save_names_flag, tiles_txt_append_line,
 *               tiles_txt_save_order, tiles_txt_sync, br_scan, br_make_label, draw_setting,
 *               tap_setting, draw_theme, draw_toast_text ... (+1 more)
 ============================================================================================= */

/* ---- themes screen ---- */
static int theme_row_at(int x, int y)
{
    int rel = y - 34, i;
    if (rel < 0 || x < 8 || x >= SCR_W - 8)
        return -1;
    i = rel / 36;
    if (i >= TH_PER || rel % 36 >= 33)
        return -1;
    i += g_thpage * TH_PER;
    return i < g_nthemes ? i : -1;
}





/* Forward declarations for ITEM 1 Settings sub-screen */
static int g_v2_names = 1;
static u8 *v2_load_asset_rgba(const WCHAR *baseNoExt, int maxw, int maxh, int *ow, int *oh);
static void v2_blit_rgba(HDC dc, int dstX, int dstY, int w, int h, const u8 *rgba, int liftPct);
static void draw_footer(HDC dc);

/* ==== ITEM 1: DEDICATED SETTINGS SUB-SCREEN, + ADD PROGRAM TILE, ORGANIZE TILES ==== */
static int g_set_view = 0; /* 0 = main settings, 1 = browse storage, 2 = organize tiles */
static WCHAR g_br_dir[160] = L"\\Storage Card";
static WCHAR g_br_items[128][80];
static BYTE g_br_isdir[128];
static int g_br_cnt = 0;
static int g_br_scroll = 0;
static int g_org_sel = 0;
static int g_org_scroll = 0;

static void v2_subscreen_bg(HDC dc, const WCHAR *screen_name) {
    int w = 0, h = 0;
    if (g_ft) {
        u8 *rgba = v2_load_asset_rgba(screen_name, SCR_W, SCR_H, &w, &h);
        if (!rgba) rgba = v2_load_asset_rgba(L"wallpaper", SCR_W, SCR_H, &w, &h);
        if (!rgba) rgba = v2_load_asset_rgba(L"screensaver", SCR_W, SCR_H, &w, &h);
        if (rgba && w == SCR_W && h == SCR_H) {
            v2_blit_rgba(dc, 0, 0, SCR_W, SCR_H, rgba, 0);
            free(rgba);
            return;
        }
        if (rgba) free(rgba);
    }
    draw_bg(dc);
}

static void v2_save_names_flag(void) {
    WCHAR path[160];
    HANDLE h;
    char buf[2048], out[2200];
    DWORD rd = 0, wr = 0;
    int i = 0, o = 0, found = 0;
    if (!g_ft || !g_ftdir[0]) return;
    wsprintfW(path, L"\\Storage Card\\Themes\\%s\\theme.txt", g_ftdir);
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        ReadFile(h, buf, sizeof(buf) - 1, &rd, NULL);
        CloseHandle(h);
    }
    buf[rd] = 0;
    while (i < (int)rd && o < (int)sizeof(out) - 32) {
        int ls = i;
        while (i < (int)rd && buf[i] != '\n') i++;
        if (i - ls >= 6 && !strncmp(buf + ls, "names=", 6)) {
            out[o++] = 'n'; out[o++] = 'a'; out[o++] = 'm'; out[o++] = 'e'; out[o++] = 's'; out[o++] = '=';
            out[o++] = g_v2_names ? '1' : '0'; out[o++] = '\r'; out[o++] = '\n';
            found = 1;
        } else {
            while (ls < i && o < (int)sizeof(out) - 32) out[o++] = buf[ls++];
            if (i < (int)rd && buf[i] == '\n') out[o++] = '\n';
        }
        if (i < (int)rd && buf[i] == '\n') i++;
    }
    if (!found && o < (int)sizeof(out) - 16) {
        if (o > 0 && out[o - 1] != '\n') { out[o++] = '\r'; out[o++] = '\n'; }
        strcpy(out + o, g_v2_names ? "names=1\r\n" : "names=0\r\n");
        o += 9;
    }
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, out, (DWORD)o, &wr, NULL); CloseHandle(h); }
}

static void tiles_txt_append_line(const WCHAR *name, const WCHAR *path) {
    HANDLE h;
    char line[320];
    WCHAR wline[160];
    DWORD wr = 0;
    int len;
    wsprintfW(wline, L"%s|%s\r\n", name, path);
    len = WideCharToMultiByte(CP_UTF8, 0, wline, -1, line, sizeof(line) - 1, NULL, NULL);
    if (len <= 1) return;
    h = CreateFileW(L"\\Storage Card\\tiles.txt", GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, NULL, FILE_END);
    WriteFile(h, line, (DWORD)(len - 1), &wr, NULL);
    CloseHandle(h);
}

static void tiles_txt_save_order(void) {
    HANDLE h = CreateFileW(L"\\Storage Card\\tiles.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    char line[320];
    WCHAR wline[160];
    DWORD wr = 0;
    int i, len;
    if (h == INVALID_HANDLE_VALUE) return;
    for (i = 0; i < g_ntiles; i++) {
        if (g_tiles[i].action == A_RUN && g_tiles[i].path[0])
            wsprintfW(wline, L"%s|%s\r\n", g_tiles[i].name, g_tiles[i].path);
        else
            wsprintfW(wline, L"@builtin|%s\r\n", g_tiles[i].name);
        len = WideCharToMultiByte(CP_UTF8, 0, wline, -1, line, sizeof(line) - 1, NULL, NULL);
        if (len > 1) WriteFile(h, line, (DWORD)(len - 1), &wr, NULL);
    }
    CloseHandle(h);
}

static void tiles_txt_sync(void) {
    HANDLE h = CreateFileW(L"\\Storage Card\\tiles.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    char buf[8192];
    WCHAR wbuf[4096], *p;
    DWORD rd = 0;
    Tile orig[MAX_TILES], ordered[MAX_TILES];
    BYTE used[MAX_TILES];
    int orig_n = g_ntiles, out_n = 0, i, n;
    if (h == INVALID_HANDLE_VALUE) {
        tiles_txt_save_order();
        return;
    }
    ReadFile(h, buf, sizeof(buf) - 1, &rd, NULL);
    CloseHandle(h);
    buf[rd] = 0;
    for (i = 0; i < orig_n; i++) { orig[i] = g_tiles[i]; used[i] = 0; }
    n = MultiByteToWideChar(CP_UTF8, 0, buf, -1, wbuf, 4095);
    if (n <= 1) return;
    p = wbuf;
    while (*p && out_n < MAX_TILES) {
        WCHAR *nl = p, *bar;
        while (*nl && *nl != L'\r' && *nl != L'\n') nl++;
        if (*nl) { *nl = 0; nl++; while (*nl == L'\r' || *nl == L'\n') nl++; }
        if (*p && *p != L'#' && *p != L';') {
            bar = p;
            while (*bar && *bar != L'|') bar++;
            if (*bar == L'|') {
                *bar = 0;
                if (!lstrcmpiW(p, L"@builtin")) {
                    for (i = 0; i < orig_n; i++) {
                        if (!used[i] && !lstrcmpiW(orig[i].name, bar + 1)) {
                            ordered[out_n++] = orig[i];
                            used[i] = 1;
                            break;
                        }
                    }
                } else {
                    Tile t;
                    memset(&t, 0, sizeof(t));
                    lstrcpynW(t.name, p, 24);
                    lstrcpynW(t.path, bar + 1, 100);
                    t.action = A_RUN;
                    t.icon = I_APP;
                    ordered[out_n++] = t;
                }
            }
        }
        p = nl;
    }
    for (i = 0; i < orig_n && out_n < MAX_TILES; i++) {
        if (!used[i]) {
            ordered[out_n++] = orig[i];
            tiles_txt_append_line(L"@builtin", orig[i].name);
        }
    }
    if (out_n > 0) {
        for (i = 0; i < out_n; i++) g_tiles[i] = ordered[i];
        g_ntiles = out_n;
    }
}

static void br_scan(void) {
    WIN32_FIND_DATAW fd;
    HANDLE h;
    WCHAR pat[192];
    int i, j;
    g_br_cnt = 0;
    g_br_scroll = 0;
    wsprintfW(pat, L"%s\\*", g_br_dir);
    h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        int len = lstrlenW(fd.cFileName);
        if (fd.cFileName[0] == L'.') continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (g_br_cnt < 128) {
                lstrcpynW(g_br_items[g_br_cnt], fd.cFileName, 79);
                g_br_isdir[g_br_cnt++] = 1;
            }
        } else if (len > 4 && !lstrcmpiW(fd.cFileName + len - 4, L".exe")) {
            if (g_br_cnt < 128) {
                lstrcpynW(g_br_items[g_br_cnt], fd.cFileName, 79);
                g_br_isdir[g_br_cnt++] = 0;
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    for (i = 0; i < g_br_cnt - 1; i++) {
        for (j = i + 1; j < g_br_cnt; j++) {
            if (g_br_isdir[j] > g_br_isdir[i] || (g_br_isdir[j] == g_br_isdir[i] && lstrcmpiW(g_br_items[i], g_br_items[j]) > 0)) {
                WCHAR tmp[80]; BYTE td = g_br_isdir[i];
                lstrcpyW(tmp, g_br_items[i]); lstrcpyW(g_br_items[i], g_br_items[j]); lstrcpyW(g_br_items[j], tmp);
                g_br_isdir[i] = g_br_isdir[j]; g_br_isdir[j] = td;
            }
        }
    }
}

static void br_make_label(const WCHAR *exe, WCHAR *out) {
    int i = 0, o = 0, len = lstrlenW(exe);
    if (len > 4) len -= 4;
    for (i = 0; i < len && o < 22; i++) {
        WCHAR c = exe[i];
        if (c == L'_' || c == L'-') { if (o > 0 && out[o - 1] != L' ') out[o++] = L' '; }
        else {
            if (o > 0 && c >= L'A' && c <= L'Z' && out[o - 1] >= L'a' && out[o - 1] <= L'z' && o < 21) out[o++] = L' ';
            if (o == 0 && c >= L'a' && c <= L'z') c = (WCHAR)(c - 32);
            out[o++] = c;
        }
    }
    out[o] = 0;
}

static void draw_toast(HDC dc);
static void draw_setting(HDC dc) {
    int i, y;
    v2_subscreen_bg(dc, L"settingsscreen");
    if (g_toast[0] && GetTickCount() < g_toast_until) draw_toast(dc);
    if (g_set_view == 0) {
        rrect(dc, 16, 40, SCR_W - 16, 78, 10, C_DARK, C_ACCENT);
        text(dc, f_med, C_TEXT, g_v2_names ? L"Tile Names: ON" : L"Tile Names: OFF", 28, 40, SCR_W - 28, 78, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 16, 86, SCR_W - 16, 124, 10, C_DARK, C_ACCENT);
        text(dc, f_med, C_TEXT, L"+ Add Program Tile", 28, 86, SCR_W - 28, 124, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 16, 132, SCR_W - 16, 170, 10, C_DARK, C_ACCENT);
        text(dc, f_med, C_TEXT, L"Organize / Move Tiles", 28, 132, SCR_W - 28, 170, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 16, 178, 130, 210, 10, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"< Back", 16, 178, 130, 210, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else if (g_set_view == 1) {
        rrect(dc, 12, 34, 82, 56, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"< Back", 12, 34, 82, 56, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 88, 34, 178, 56, 7, C_DARK, C_ACCENT);
        text(dc, f_small, C_TEXT, L"SD Card", 88, 34, 178, 56, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 184, 34, 274, 56, 7, C_DARK, C_ACCENT);
        text(dc, f_small, C_TEXT, L"Flash Disk", 184, 34, 274, 56, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 280, 34, 308, 56, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"..", 280, 34, 308, 56, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        for (i = 0; i < 5 && g_br_scroll + i < g_br_cnt; i++) {
            int idx = g_br_scroll + i;
            WCHAR row[96];
            y = 62 + i * 28;
            rrect(dc, 12, y, 274, y + 24, 7, C_DARK, g_br_isdir[idx] ? C_DIM : C_ACCENT);
            wsprintfW(row, g_br_isdir[idx] ? L"[%s]" : L"+ %s", g_br_items[idx]);
            text(dc, f_small, C_TEXT, row, 20, y, 268, y + 24, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        rrect(dc, 280, 62, 308, 126, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"^", 280, 62, 308, 126, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 280, 134, 308, 198, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"v", 280, 134, 308, 198, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        for (i = 0; i < 5 && g_org_scroll + i < g_ntiles; i++) {
            int idx = g_org_scroll + i;
            y = 36 + i * 28;
            rrect(dc, 12, y, 214, y + 24, 7, idx == g_org_sel ? C_ACCENT : C_DARK, C_ACCENT);
            text(dc, f_small, C_TEXT, g_tiles[idx].name, 20, y, 208, y + 24, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        rrect(dc, 222, 36, 308, 68, 7, C_DARK, C_ACCENT);
        text(dc, f_small, C_TEXT, L"Move Up", 222, 36, 308, 68, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 222, 74, 308, 106, 7, C_DARK, C_ACCENT);
        text(dc, f_small, C_TEXT, L"Move Down", 222, 74, 308, 106, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 222, 112, 308, 144, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"Remove", 222, 112, 308, 144, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        rrect(dc, 222, 150, 308, 182, 7, C_DARK, C_DIM);
        text(dc, f_small, C_TEXT, L"Done", 222, 150, 308, 182, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    draw_footer(dc);
}

static void tap_setting(int x, int y) {
    int i;
    if (g_set_view == 0) {
        if (y >= 40 && y <= 78) {
            g_v2_names = !g_v2_names;
            v2_save_names_flag();
            toast(g_v2_names ? L"Tile names: ON" : L"Tile names: OFF");
            InvalidateRect(g_wnd, NULL, FALSE);
        } else if (y >= 86 && y <= 124) {
            g_set_view = 1;
            lstrcpyW(g_br_dir, L"\\Storage Card");
            br_scan();
            InvalidateRect(g_wnd, NULL, FALSE);
        } else if (y >= 132 && y <= 170) {
            g_set_view = 2;
            g_org_sel = 0;
            g_org_scroll = 0;
            InvalidateRect(g_wnd, NULL, FALSE);
        } else if (y >= 178 && y <= 210 && x <= 130) {
            set_mode(M_MENU);
        }
    } else if (g_set_view == 1) {
        if (y >= 34 && y <= 56) {
            if (x <= 82) { g_set_view = 0; InvalidateRect(g_wnd, NULL, FALSE); }
            else if (x <= 178) { lstrcpyW(g_br_dir, L"\\Storage Card"); br_scan(); InvalidateRect(g_wnd, NULL, FALSE); }
            else if (x <= 274) { lstrcpyW(g_br_dir, L"\\My Flash Disk"); br_scan(); InvalidateRect(g_wnd, NULL, FALSE); }
            else {
                int len = lstrlenW(g_br_dir);
                while (len > 1 && g_br_dir[len - 1] != L'\\') len--;
                if (len > 1) { g_br_dir[len - 1] = 0; br_scan(); InvalidateRect(g_wnd, NULL, FALSE); }
            }
        } else if (x >= 280 && y >= 62 && y <= 126) {
            if (g_br_scroll > 0) { g_br_scroll--; InvalidateRect(g_wnd, NULL, FALSE); }
        } else if (x >= 280 && y >= 134 && y <= 198) {
            if (g_br_scroll + 5 < g_br_cnt) { g_br_scroll++; InvalidateRect(g_wnd, NULL, FALSE); }
        } else if (x <= 274 && y >= 62 && y <= 202) {
            i = (y - 62) / 28;
            if (i >= 0 && i < 5 && g_br_scroll + i < g_br_cnt) {
                int idx = g_br_scroll + i;
                if (g_br_isdir[idx]) {
                    WCHAR next[160];
                    wsprintfW(next, L"%s\\%s", g_br_dir, g_br_items[idx]);
                    lstrcpynW(g_br_dir, next, 159);
                    br_scan();
                    InvalidateRect(g_wnd, NULL, FALSE);
                } else if (g_ntiles < MAX_TILES) {
                    WCHAR lbl[24], fullp[160];
                    br_make_label(g_br_items[idx], lbl);
                    wsprintfW(fullp, L"%s\\%s", g_br_dir, g_br_items[idx]);
                    add_tile(lbl, fullp, NULL, A_RUN, I_APP, g_ntiles);
                    tiles_txt_append_line(lbl, fullp);
                    g_set_view = 0;
                    toast(L"Added program tile");
                    InvalidateRect(g_wnd, NULL, FALSE);
                }
            }
        }
    } else {
        if (x <= 214 && y >= 36 && y <= 176) {
            i = (y - 36) / 28;
            if (i >= 0 && i < 5 && g_org_scroll + i < g_ntiles) { g_org_sel = g_org_scroll + i; InvalidateRect(g_wnd, NULL, FALSE); }
        } else if (x >= 222 && y >= 36 && y <= 68 && g_org_sel > 0) {
            Tile tmp = g_tiles[g_org_sel - 1];
            g_tiles[g_org_sel - 1] = g_tiles[g_org_sel];
            g_tiles[g_org_sel] = tmp;
            g_org_sel--;
            if (g_org_sel < g_org_scroll) g_org_scroll = g_org_sel;
            tiles_txt_save_order();
            InvalidateRect(g_wnd, NULL, FALSE);
        } else if (x >= 222 && y >= 74 && y <= 106 && g_org_sel + 1 < g_ntiles) {
            Tile tmp = g_tiles[g_org_sel + 1];
            g_tiles[g_org_sel + 1] = g_tiles[g_org_sel];
            g_tiles[g_org_sel] = tmp;
            g_org_sel++;
            if (g_org_sel >= g_org_scroll + 5) g_org_scroll = g_org_sel - 4;
            tiles_txt_save_order();
            InvalidateRect(g_wnd, NULL, FALSE);
        } else if (x >= 222 && y >= 112 && y <= 144 && g_ntiles > 1) {
            if (g_tiles[g_org_sel].action == A_RUN) {
                for (i = g_org_sel; i < g_ntiles - 1; i++) g_tiles[i] = g_tiles[i + 1];
                g_ntiles--;
                if (g_org_sel >= g_ntiles) g_org_sel = g_ntiles - 1;
                tiles_txt_save_order();
                toast(L"Removed custom tile");
                InvalidateRect(g_wnd, NULL, FALSE);
            } else {
                toast(L"Built-in tile kept");
            }
        } else if (x >= 222 && y >= 150 && y <= 182) {
            g_set_view = 0;
            InvalidateRect(g_wnd, NULL, FALSE);
        }
    }
}

static void draw_theme(HDC dc)
{
    int i, k;
    draw_bg(dc);
    draw_topbar(dc, L"Themes");
    for (i = g_thpage * TH_PER; i < g_nthemes && i < (g_thpage + 1) * TH_PER; i++) {
        const Theme *t = &g_themes[i];
        int y = 34 + (i - g_thpage * TH_PER) * 36;
        COLORREF c1 = lerp(t->bgtop, RGB(255, 255, 255), 14, 100);
        COLORREF c2 = lerp(t->bgbot, RGB(255, 255, 255), 8, 100);
        if (i == g_thpress) {
            c1 = lerp(c1, RGB(255, 255, 255), 25, 100);
            c2 = lerp(c2, RGB(255, 255, 255), 25, 100);
        }
        grad_rrect(dc, 8, y, SCR_W - 8, y + 33, c1, c2);
        box(dc, 15, y + 1, SCR_W - 15, y + 2, lerp(c1, RGB(255, 255, 255), 45, 100));
        shadowed(dc, f_label, t->text, t->name, 18, y, 216, y + 33, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        for (k = 0; k < 5; k++) {
            int sx = 222 + k * 17;
            grad_rrect(dc, sx, y + 8, sx + 14, y + 25, t->ctop[k], t->cbot[k]);
        }
        if (i == g_theme) {
            rrect(dc, 8, y, SCR_W - 8, y + 33, 8, NONE, t->accent);
            rrect(dc, 9, y + 1, SCR_W - 9, y + 32, 8, NONE, t->accent);
        }
    }
    grad_rrect(dc, 8, 214, 96, 238, g_ctop[4], g_cbot[4]);
    shadowed(dc, f_label, C_TEXT, L"Back", 8, 214, 96, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (g_nthemes > TH_PER) {
        WCHAR pg[24];
        wsprintf(pg, L"More  %d/%d", g_thpage + 1, (g_nthemes + TH_PER - 1) / TH_PER);
        grad_rrect(dc, 208, 214, 312, 238, g_ctop[0], g_cbot[0]);
        shadowed(dc, f_label, C_TEXT, pg, 208, 214, 312, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static u8 *g_v2_toast_rgba = NULL;
static int g_v2_toast_w = 0;
static int g_v2_toast_h = 0;
static void v2_blit_rgba(HDC dc, int dstX, int dstY, int w, int h, const u8 *rgba, int liftPct);

static void draw_toast_text(HDC dc, int l, int t, int r, int b)
{
    SIZE sz;
    HGDIOBJ oldf;
    int len = lstrlenW(g_toast), boxw = r - l, saved;
    if (len <= 0 || boxw <= 8) return;
    oldf = SelectObject(dc, f_small);
    sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32W(dc, g_toast, len, &sz);
    SelectObject(dc, oldf);
    if (sz.cx <= boxw) {
        text(dc, f_small, C_TEXT, g_toast, l, t, r, b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    saved = SaveDC(dc);
    IntersectClipRect(dc, l, t, r, b);
    {
        DWORD dt = GetTickCount() - g_toast_t0;
        int span = sz.cx + 36;
        int off = (dt > 550) ? (int)(((dt - 550) / 28) % (DWORD)span) : 0;
        text(dc, f_small, C_TEXT, g_toast, l - off, t, l - off + sz.cx + 8, b, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (l - off + span < r)
            text(dc, f_small, C_TEXT, g_toast, l - off + span, t, l - off + span + sz.cx + 8, b, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    RestoreDC(dc, saved);
}

static void draw_toast(HDC dc)
{
    int x0 = 58, x1 = SCR_W - 58, y0 = 3, y1 = 27;
    if (g_ft && g_v2_toast_rgba && g_v2_toast_w > 0 && g_v2_toast_h > 0) {
        int tx = (SCR_W - g_v2_toast_w) / 2;
        int ty = (BAR_H - g_v2_toast_h) / 2;
        if (ty < 0) ty = 0;
        v2_blit_rgba(dc, tx, ty, g_v2_toast_w, g_v2_toast_h, g_v2_toast_rgba, 0);
        draw_toast_text(dc, tx + 8, ty, tx + g_v2_toast_w - 8, ty + g_v2_toast_h);
    } else {
        rrect(dc, x0, y0, x1, y1, 10, C_DARK, C_ACCENT);
        draw_toast_text(dc, x0 + 8, y0, x1 - 8, y1);
    }
}

/* ============================================================================================
 * SECTION 17 - SCREEN MODES, SET TIME, SUSPEND / RESTART, TILE ACTIONS
 * What it does : set_mode (which screen is shown), dimming, the manual Set Time screen, suspend
 *               and restart, what each tile does (do_tile).
 * Main parts   : keeps_awake, set_mode, dim, begin_settime, st_step, st_button, st_save,
 *               coredll_fn, do_suspend, do_restart, do_tile
 ============================================================================================= */

/* ---- modes ---- */
static BOOL keeps_awake(int m) { return m == M_FRAME || m == M_CLOCK || m == M_PC; }

static void set_mode(int m)
{
    if (keeps_awake(g_mode) && !keeps_awake(m))
        signal_evt(L"EVENT_APP_ENABLE_SUSPEND");
    if (!keeps_awake(g_mode) && keeps_awake(m))
        signal_evt(L"EVENT_APP_DISABLE_SUSPEND");
    if ((g_mode == M_FRAME || g_mode == M_PC) && m != g_mode)
        free_image();
    if (g_mode == M_PC && m != M_PC)
        KillTimer(g_wnd, ID_POLL);
    if (g_mode == M_FRAME && m != M_FRAME)
        KillTimer(g_wnd, ID_SLIDE);
    if (g_mode == M_CLOCK && m != M_CLOCK)
        KillTimer(g_wnd, ID_BAR);
    g_wd = 0;
    if (g_mode == M_PC && m != M_PC)
        log_line(L"pc: screen mode closed");
    if (m == M_KEYS && g_mode != M_KEYS) {
        int vk;
        for (vk = 0; vk < 256; vk++)
            g_kbase[vk] = (vk >= 8 && vk < 255 && key_down(vk)) ? 1 : 0;
        g_nkh = 0;
        g_learning = FALSE;
        SetFocus(g_wnd);
    }
    if (g_mode == M_KEYS && m != M_KEYS)
        g_learning = FALSE;
    if (m == M_PC && g_mode != M_PC) {
        log_line(L"pc: screen mode started");
        if (!sync_running())
            sync_start();                       /* make sure the USB link program is up */
        g_lastframe = GetTickCount();
        g_lastrestart = 0;
        g_sync_up = FALSE;
        g_gotframe = FALSE;
        g_nosig = FALSE;
        DeleteFile(PC_FRAME);               /* drop any stale patch */
        request_keyframe();
        SetTimer(g_wnd, ID_POLL, 40, NULL);
    }
    g_mode = m;
    update_key_timer();
    g_pressed = -1;
    if (m == M_FRAME) {
        scan_frames();
        show_frame(0);
        SetTimer(g_wnd, ID_SLIDE, g_frame_ms, NULL);
    }
    if (m == M_VIDEO)
        scan_videos();
    if (m == M_CLOCK) {
        clock_bench();
        g_barclk.have = 0;                          /* find the time again */
        g_bar_ok = FALSE;
        g_bar_prev = -1;
        g_bar_frames = 0;
        g_bar_skip = 0;
        g_bar_cost = 0;
        g_bar_t0 = GetTickCount();
        SetTimer(g_wnd, ID_BAR, g_bar_int, NULL);   /* 30 frames a second is plenty: the end moves less than 1 px per frame */
    }
    g_thpress = -1;
    redraw();
}

static int dim(int m, int y)
{
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12)
        return 31;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
        return 29;
    return d[m - 1];
}

static void begin_settime(void)
{
    SYSTEMTIME st;
    int i;
    GetLocalTime(&st);
    g_f[0] = st.wDay;
    g_f[1] = st.wMonth;
    g_f[2] = st.wYear;
    g_f[3] = st.wHour;
    g_f[4] = st.wMinute;
    for (i = 0; i < 5; i++) {
        if (g_f[i] < g_fmin[i]) g_f[i] = g_fmin[i];
        if (g_f[i] > g_fmax[i]) g_f[i] = g_fmax[i];
    }
    set_mode(M_SETTIME);
}

static void st_step(int i, int dir)
{
    int v = g_f[i] + dir, d;
    if (v > g_fmax[i]) v = g_fmin[i];
    if (v < g_fmin[i]) v = g_fmax[i];
    g_f[i] = v;
    d = dim(g_f[1], g_f[2]);
    if (g_f[0] > d)
        g_f[0] = d;
}

static BOOL st_button(int x, int y, int *field, int *dir)
{
    int i;
    for (i = 0; i < 5; i++) {
        int x0 = 20 + i * 56;
        if (x >= x0 && x < x0 + 52) {
            if (y >= 44 && y < 94)   { *field = i; *dir = 1;  return TRUE; }
            if (y >= 146 && y < 196) { *field = i; *dir = -1; return TRUE; }
        }
    }
    return FALSE;
}

static void st_save(void)
{
    SYSTEMTIME st;
    int d = dim(g_f[1], g_f[2]);
    GetLocalTime(&st);
    st.wDay = (WORD)(g_f[0] > d ? d : g_f[0]);
    st.wMonth = (WORD)g_f[1];
    st.wYear = (WORD)g_f[2];
    st.wHour = (WORD)g_f[3];
    st.wMinute = (WORD)g_f[4];
    st.wSecond = 0;
    st.wMilliseconds = 0;
    SetLocalTime(&st);
    g_timesrc = 3;
    g_wcvalid = FALSE;
}

/* ---- Suspend and Restart (the Windows CE calls are looked up on the device, every step goes in the log) ---- */
typedef DWORD (WINAPI *PFN_SSPS)(LPCWSTR, DWORD, DWORD);
typedef BOOL (WINAPI *PFN_KIOC)(DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD);
static void save_time(void);

static void *coredll_fn(const WCHAR *name)
{
    HMODULE lib = LoadLibrary(L"coredll.dll");
    return lib ? (void *)GetProcAddress(lib, (void *)name) : NULL;
}

static void do_suspend(void)
{
    PFN_SSPS fn = (PFN_SSPS)coredll_fn(L"SetSystemPowerState");
    DWORD r;
    WCHAR m[96];

    save_time();                                /* the C710 may lose its clock while it sleeps */
    log_line(L"power: suspend requested");
    if (fn) {
        r = fn(NULL, 0x00200000, 0x1000);       /* POWER_STATE_SUSPEND, POWER_FORCE */
        wsprintf(m, L"power: SetSystemPowerState returned %lu", r);
        log_line(m);
        if (r == 0)
            return;
    } else {
        log_line(L"power: SetSystemPowerState is not in this Windows CE");
    }
    signal_evt(L"EVENT_POWER_OFF");             /* what Mio's own start-up program waits for on the power button */
    log_line(L"power: signalled EVENT_POWER_OFF");
    toast(L"Suspend asked, see launcher_log.txt");
}

static void do_restart(void)
{
    PFN_KIOC fn;
    WCHAR m[64];

    if (MessageBox(g_wnd, L"Restart the C710 now?", L"Restart", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    save_time();
    fn = (PFN_KIOC)coredll_fn(L"KernelIoControl");
    if (!fn) {
        log_line(L"power: KernelIoControl not found");
        toast(L"Restart is not available");
        return;
    }
    log_line(L"power: restarting (IOCTL_HAL_REBOOT)");
    Sleep(300);
    if (!fn(0x0101003C, NULL, 0, NULL, 0, NULL)) {
        wsprintf(m, L"power: restart failed, error %lu", GetLastError());
        log_line(m);
        toast(L"Restart is not available");
    }
}

static void do_tile(int idx)
{
    Tile *t = &g_tiles[idx];
    switch (t->action) {
    case A_FRAME:   set_mode(M_FRAME); break;
    case A_CLOCK:   set_mode(M_CLOCK); break;
    case A_SETTIME: begin_settime(); break;
    case A_TASKBAR: toggle_taskbar(); break;
    case A_DESKTOP: go_desktop(); break;
    case A_PC:      set_mode(M_PC); break;
    case A_VIDEO:   set_mode(M_VIDEO); break;
    case A_KEYS:    set_mode(M_KEYS); break;
    case A_THEME:   g_thpage = g_theme / TH_PER; set_mode(M_THEME); break;
    case A_SETTING: g_set_view = 0; set_mode(M_SETTING); break;
    case A_SUSPEND: do_suspend(); break;
    case A_RESTART: do_restart(); break;
    case A_SYNC:
        lstrcpyn(g_as_args, t->args, 24);       /* remember which flavour you use */
        if (sync_running()) {
            sync_kill();                        /* fresh start for a stuck connection */
            Sleep(600);
        }
        sync_start();
        toast(L"ActiveSync started");
        break;
    case A_RUN:     run_app(t->path, t->args); break;
    }
}

