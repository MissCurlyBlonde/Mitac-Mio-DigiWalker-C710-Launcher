/* ============================================================================================
 * SECTION 18 - BACKGROUND PICTURES
 * What it does : Gradient background, menu_bg.bmp / clock_bg.bmp loading, the blurred glass base
 *               used by the built-in themes.
 * Main parts   : make_background, read_bmp, load_bg_file, build_glass_base
 ============================================================================================= */

/* ---- drawing ---- */
static void make_background(void)
{
    int x, y;
    for (y = 0; y < SCR_H; y++) {
        COLORREF c0 = lerp(BG_TOP, BG_BOT, y, SCR_H - 1);
        WORD *row = (WORD *)(g_bgbits + (size_t)(SCR_H - 1 - y) * SCR_W * 2);
        for (x = 0; x < SCR_W; x++) {
            COLORREF c = c0;
            if (g_th->layout == 1) {            /* soft glow behind the centre card */
                int dx = x - SCR_W / 2, dy = y - 122;
                int r2 = dx * dx + dy * dy * 2;
                if (r2 < 26000)
                    c = lerp(c0, RGB(246, 208, 196), (26000 - r2) * 34 / 26000, 100);
            }
            row[x] = pack555d(GetRValue(c), GetGValue(c), GetBValue(c), x, y);
        }
    }
}

/* reads a whole BMP file (16, 24 or 32 bit) into memory; the caller frees the result */
static BYTE *read_bmp(const WCHAR *path, int *pw, int *ph, int *pbpp, int *ptd, DWORD *poff)
{
    HANDLE h;
    DWORD size, got = 0, off, stride;
    BYTE *buf;
    int w, ah, bpp;
    LONG hgt;

    h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                   FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    size = GetFileSize(h, NULL);
    if (size < 54 || size > 9u * 1024u * 1024u) {
        CloseHandle(h);
        return NULL;
    }
    buf = (BYTE *)malloc(size);
    if (!buf) {
        CloseHandle(h);
        return NULL;
    }
    if (!ReadFile(h, buf, size, &got, NULL) || got != size || buf[0] != 'B' || buf[1] != 'M') {
        CloseHandle(h);
        free(buf);
        return NULL;
    }
    CloseHandle(h);
    off = rd32(buf + 10);
    w = (int)rd32(buf + 18);
    hgt = (LONG)rd32(buf + 22);
    bpp = (int)rd16(buf + 28);
    ah = (hgt < 0) ? (int)(-hgt) : (int)hgt;
    stride = (((DWORD)w * (DWORD)bpp + 31) / 32) * 4;
    if (rd32(buf + 14) < 40 || rd16(buf + 26) != 1 || rd32(buf + 30) != 0 ||
        (bpp != 16 && bpp != 24 && bpp != 32) || w < 1 || w > 4096 || ah < 1 || ah > 4096 ||
        off > size || stride * (DWORD)ah > size - off) {
        free(buf);
        return NULL;
    }
    *pw = w;
    *ph = ah;
    *pbpp = bpp;
    *ptd = (hgt < 0);
    *poff = off;
    return buf;
}

/* stretches a BMP file over the whole screen into a 16-bit bitmap's memory */
static BOOL load_bg_file(const WCHAR *path, BYTE *dstbits)
{
    int w, h, bpp, td, j;
    DWORD off;
    BYTE *buf = read_bmp(path, &w, &h, &bpp, &td, &off);
    if (!buf)
        return FALSE;
    compose_fit(buf + off, w, h, bpp, td, g_comp, 1);
    free(buf);
    for (j = 0; j < SCR_H; j++)
        memcpy(dstbits + (size_t)(SCR_H - 1 - j) * SCR_W * 2, g_comp + (size_t)j * SCR_W,
               SCR_W * 2);
    return TRUE;
}

/* the blurred copy of the background that the glass tiles are made from */
static void build_glass_base(void)
{
    static BYTE pl[3][SCR_W * SCR_H], tmp[SCR_W * SCR_H];
    int x, y, c, k;
    for (y = 0; y < SCR_H; y++) {
        const WORD *row = (const WORD *)(g_bgbits + (size_t)(SCR_H - 1 - y) * SCR_W * 2);
        for (x = 0; x < SCR_W; x++) {
            int r, g, b;
            g_bgpix[y * SCR_W + x] = row[x];
            unpack555(row[x], &r, &g, &b);
            pl[0][y * SCR_W + x] = (BYTE)r;
            pl[1][y * SCR_W + x] = (BYTE)g;
            pl[2][y * SCR_W + x] = (BYTE)b;
        }
    }
    for (c = 0; c < 3; c++) {
        for (k = 0; k < 2; k++) {
            blur_h(pl[c], tmp, SCR_W, SCR_H, 6);
            blur_v(tmp, pl[c], SCR_W, SCR_H, 6);
        }
    }
    for (y = 0; y < SCR_H; y++)
        for (x = 0; x < SCR_W; x++)
            g_bgblur[y * SCR_W + x] = pack555d(pl[0][y * SCR_W + x], pl[1][y * SCR_W + x],
                                               pl[2][y * SCR_W + x], x, y);
}

/* ---- file themes: loading the pictures into memory and drawing them (v15, v16) ---- */
static HBITMAP g_ftbm[FT_NBG];                  /* 0 home, 1 tile screen 1, 2 tile screen 2, 3 clock wallpaper, 4 Themes screen, 5 plain wallpaper (320x240) */
static HDC g_ftdc[FT_NBG];
static HGDIOBJ g_ftold[FT_NBG];
static BYTE *g_ftbits[FT_NBG];
static WORD *g_ftt[FT_NT];                      /* tile pictures: FT_TW*FT_TH colour words, then the same count of alpha bytes */
static HBITMAP g_fttbm;                         /* scratch bitmap one tile big */
static HDC g_fttdc;
static HGDIOBJ g_fttold;
static BYTE *g_fttbits;


/* ==================== THEME FILE SYSTEM v2 (SPEC v2) ==================== */
static void ft_path(WCHAR *out, const WCHAR *folder, const WCHAR *file);
static BYTE *ft_read(const WCHAR *path, DWORD *psize);
static void ft_unload(void);

static int g_ft_names = 1; /* theme.txt names=0|1 (default 1 = draw live tile labels) */
static u8 *g_v2_plate = NULL;
static u8 *g_v2_tile_rgba[MAX_TILES];
static u8 *g_v2_press_rgba[MAX_TILES];
static u8 *g_v2_status_rgba[3]; /* 0 = green, 1 = orange, 2 = red (24x24) */
static int g_v2_led_mode = -1;

typedef struct { UINT LedNum; INT OffOnBlink; LONG TotalCycleTime; LONG OnTime; LONG OffTime; INT MetaCycleOn; INT MetaCycleOff; } V2_NLED_INFO;
typedef BOOL (WINAPI *PFN_V2_NLED)(UINT, void *);

/* ============================================================================================
 * SECTION 19 - THEME FILE SYSTEM v2 (PNG themes) AND LEDS
 * What it does : Reads PNG pictures straight from the theme folder: screens, tile
 *               plate/icon/press layers, weather 56 px, jewel animation, image sequences, active
 *               theme, LEDs.
 * Main parts   : v2_sync_leds, v2_slug, v2_load_rgba_file, v2_load_asset_rgba, v2_blit_rgba,
 *               v2_wx_group, v2_draw_wx_56, v2_load_toast, v2_free_extra, v2_load_jwl_anims,
 *               v2_ensure_seq, v2_blit_seq ... (+6 more)
 ============================================================================================= */

static void v2_sync_leds(int statusIdx) {
    static PFN_V2_NLED fnLed = NULL;
    static BOOL probed = FALSE;
    V2_NLED_INFO info;
    if (!probed) {
        HMODULE h = LoadLibraryW(L"coredll.dll");
        probed = TRUE;
        if (h) fnLed = (PFN_V2_NLED)GetProcAddressW(h, L"NLedSetDevice");
        log_line(fnLed ? L"v2: NLedSetDevice ready" : L"v2: NLedSetDevice not exported");
    }
    if (!fnLed || g_v2_led_mode == statusIdx) return;
    g_v2_led_mode = statusIdx;
    memset(&info, 0, sizeof(info));
    info.LedNum = 1; /* Blue status LED: on when PC linked (0), blink on warning (1), off when disconnected (2) */
    info.OffOnBlink = (statusIdx == 0) ? 1 : ((statusIdx == 1) ? 2 : 0);
    info.TotalCycleTime = 800000L;
    info.OnTime = 200000L;
    info.OffTime = 600000L;
    fnLed(2, &info);
}

static void v2_slug(const WCHAR *in, WCHAR *out, int cap) {
    int j = 0, i;
    for (i = 0; in[i] && j < cap - 1; i++) {
        WCHAR c = in[i];
        if (c >= L'A' && c <= L'Z') c = (WCHAR)(c + 32);
        if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) out[j++] = c;
    }
    out[j] = 0;
}

static u8 *v2_load_rgba_file(const WCHAR *path, int maxw, int maxh, int *ow, int *oh) {
    DWORD sz = 0;
    BYTE *raw = ft_read(path, &sz);
    u8 *rgba;
    if (!raw) return NULL;
    rgba = c7i_decode_rgba(raw, (u32)sz, ow, oh, maxw, maxh);
    free(raw);
    return rgba;
}

static u8 *v2_load_asset_rgba(const WCHAR *baseNoExt, int maxw, int maxh, int *ow, int *oh) {
    static const WCHAR *exts[] = { L".png", L".gif", L".jpg", L".jpeg", L".bmp", NULL };
    WCHAR fn[80], path[180];
    int e;
    for (e = 0; exts[e]; e++) {
        wsprintfW(fn, L"%s%s", baseNoExt, exts[e]);
        ft_path(path, g_ftdir, fn);
        u8 *rgba = v2_load_rgba_file(path, maxw, maxh, ow, oh);
        if (rgba) return rgba;
    }
    return NULL;
}

static void v2_blit_rgba(HDC dc, int dstX, int dstY, int w, int h, const u8 *rgba, int liftPct) {
    HBITMAP bm; HDC mdc; HGDIOBJ old; BYTE *bits = NULL;
    int x, y;
    if (!rgba) return;
    bm = make_dib16(dc, w, h, &mdc, &old, &bits);
    if (!bm || !bits) return;
    BitBlt(mdc, 0, 0, w, h, dc, dstX, dstY, SRCCOPY);
    for (y = 0; y < h; y++) {
        WORD *row = (WORD *)(bits + (size_t)(h - 1 - y) * (size_t)(((w * 16 + 31) / 32) * 4));
        const u8 *s = rgba + (size_t)y * (size_t)w * 4;
        for (x = 0; x < w; x++) {
            int a = s[x * 4 + 3];
            if (a <= 0) continue;
            int sr = s[x * 4], sg = s[x * 4 + 1], sb = s[x * 4 + 2];
            if (liftPct > 0) {
                sr += (255 - sr) * liftPct / 100;
                sg += (255 - sg) * liftPct / 100;
                sb += (255 - sb) * liftPct / 100;
            }
            if (a >= 255) {
                row[x] = pack555(sr, sg, sb);
            } else {
                int br, bg, bb;
                unpack555(row[x], &br, &bg, &bb);
                row[x] = pack555((sr * a + br * (255 - a) + 127) / 255,
                                 (sg * a + bg * (255 - a) + 127) / 255,
                                 (sb * a + bb * (255 - a) + 127) / 255);
            }
        }
    }
    BitBlt(dc, dstX, dstY, w, h, mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, old);
    DeleteDC(mdc);
    DeleteObject(bm);
}


/* ==== SPEC v2 WIRING: Weather 56x56, Status Jewel, Active Boot, Sequences ==== */
static u8 *g_v2_wx_rgba = NULL;
static int g_v2_wx_key = -1;
static u8 *g_v2_jwl_anim[3][24];
static int g_v2_jwl_cnt[3] = {0, 0, 0};
static int g_v2_jwl_idx = 0;
static DWORD g_v2_jwl_tick = 0;
static HBITMAP g_v2_seq_bm[2][80];
static HDC g_v2_seq_dc[2][80];
static HGDIOBJ g_v2_seq_old[2][80];
static int g_v2_seq_cnt[2] = {0, 0};
static int g_v2_seq_idx[2] = {0, 0};
static DWORD g_v2_seq_tick[2] = {0, 0};
static int g_v2_seq_loaded[2] = {0, 0};

static const WCHAR *v2_wx_group(int c) {
    if (c == 0) return L"clear";
    if (c == 1) return L"mostlyclear";
    if (c == 2) return L"partlycloudy";
    if (c == 3) return L"overcast";
    if (c == 45 || c == 48) return L"fog";
    if (c >= 51 && c <= 55) return L"drizzle";
    if (c == 56 || c == 57) return L"freezingdrizzle";
    if (c == 61) return L"rainlight";
    if (c == 63) return L"rain";
    if (c == 65) return L"heavyrain";
    if (c == 66 || c == 67) return L"freezingrain";
    if (c == 71) return L"snowlight";
    if (c == 73) return L"snow";
    if (c == 75) return L"heavysnow";
    if (c == 77) return L"snowgrains";
    if (c >= 80 && c <= 82) return L"showers";
    if (c == 85 || c == 86) return L"snowshowers";
    if (c == 95) return L"thunder";
    if (c == 96 || c == 99) return L"thunderhail";
    return L"overcast";
}

static BOOL v2_draw_wx_56(HDC dc, int x, int y, int code, int is_day) {
    int key, w = 0, h = 0;
    WCHAR bn[48];
    WCHAR dn = is_day ? L'd' : L'n';
    if (!g_ft) return FALSE;
    key = (code << 1) | (is_day ? 1 : 0);
    if (key != g_v2_wx_key) {
        if (g_v2_wx_rgba) { free(g_v2_wx_rgba); g_v2_wx_rgba = NULL; }
    if (g_v2_toast_rgba) { free(g_v2_toast_rgba); g_v2_toast_rgba = NULL; g_v2_toast_w = 0; g_v2_toast_h = 0; }
        wsprintfW(bn, L"wx_%d_%c", code, dn);
        g_v2_wx_rgba = v2_load_asset_rgba(bn, 56, 56, &w, &h);
        if (!g_v2_wx_rgba) {
            wsprintfW(bn, L"wx_%s_%c", v2_wx_group(code), dn);
            g_v2_wx_rgba = v2_load_asset_rgba(bn, 56, 56, &w, &h);
        }
        if (!g_v2_wx_rgba && !is_day) {
            wsprintfW(bn, L"wx_%d_d", code);
            g_v2_wx_rgba = v2_load_asset_rgba(bn, 56, 56, &w, &h);
            if (!g_v2_wx_rgba) {
                wsprintfW(bn, L"wx_%s_d", v2_wx_group(code));
                g_v2_wx_rgba = v2_load_asset_rgba(bn, 56, 56, &w, &h);
            }
        }
        g_v2_wx_key = key;
    }
    if (!g_v2_wx_rgba) return FALSE;
    v2_blit_rgba(dc, x, y, 56, 56, g_v2_wx_rgba, 0);
    return TRUE;
}


static void v2_load_toast(void) {
    if (g_v2_toast_rgba) { free(g_v2_toast_rgba); g_v2_toast_rgba = NULL; }
    g_v2_toast_w = 0;
    g_v2_toast_h = 0;
    if (g_ft)
        g_v2_toast_rgba = v2_load_asset_rgba(L"toast", 240, 32, &g_v2_toast_w, &g_v2_toast_h);
}

static void v2_free_extra(void) {
    int s, f;
    if (g_v2_wx_rgba) { free(g_v2_wx_rgba); g_v2_wx_rgba = NULL; }
    g_v2_wx_key = -1;
    for (s = 0; s < 3; s++) {
        for (f = 0; f < g_v2_jwl_cnt[s]; f++) {
            if (g_v2_jwl_anim[s][f]) { free(g_v2_jwl_anim[s][f]); g_v2_jwl_anim[s][f] = NULL; }
        }
        g_v2_jwl_cnt[s] = 0;
    }
    for (s = 0; s < 2; s++) {
        for (f = 0; f < g_v2_seq_cnt[s]; f++) {
            if (g_v2_seq_dc[s][f]) { SelectObject(g_v2_seq_dc[s][f], g_v2_seq_old[s][f]); DeleteDC(g_v2_seq_dc[s][f]); g_v2_seq_dc[s][f] = NULL; }
            if (g_v2_seq_bm[s][f]) { DeleteObject(g_v2_seq_bm[s][f]); g_v2_seq_bm[s][f] = NULL; }
        }
        g_v2_seq_cnt[s] = 0;
        g_v2_seq_idx[s] = 0;
        g_v2_seq_loaded[s] = 0;
    }
}

static void v2_load_jwl_anims(void) {
    static const WCHAR *names[3] = { L"status_green", L"status_orange", L"status_red" };
    int s, f, w, h;
    WCHAR bn[48];
    for (s = 0; s < 3; s++) {
        g_v2_jwl_cnt[s] = 0;
        for (f = 1; f <= 24; f++) {
            wsprintfW(bn, L"%s_%02d", names[s], f);
            u8 *p = v2_load_asset_rgba(bn, 24, 24, &w, &h);
            if (!p) break;
            if (w == 24 && h == 24) g_v2_jwl_anim[s][g_v2_jwl_cnt[s]++] = p;
            else free(p);
        }
    }
}

static void v2_ensure_seq(int slot) {
    const WCHAR *base = (slot == 0) ? L"screensaver" : L"wallpaper";
    int f, w, h, y, x;
    WCHAR bn[48];
    if (!g_ft || g_v2_seq_loaded[slot]) return;
    g_v2_seq_loaded[slot] = 1;
    for (f = 1; f <= 80; f++) {
        wsprintfW(bn, L"%s_%03d", base, f);
        u8 *rgba = v2_load_asset_rgba(bn, SCR_W, SCR_H, &w, &h);
        if (!rgba) break;
        if (w == SCR_W && h == SCR_H) {
            BYTE *bits = NULL;
            HDC sdc = NULL;
            HGDIOBJ sold = NULL;
            HBITMAP bm = make_dib16(g_back, SCR_W, SCR_H, &sdc, &sold, &bits);
            if (bm && sdc && bits) {
                int idx = g_v2_seq_cnt[slot];
                for (y = 0; y < SCR_H; y++) {
                    WORD *dst = (WORD *)(bits + (size_t)(SCR_H - 1 - y) * SCR_W * 2);
                    const u8 *src = rgba + (size_t)y * SCR_W * 4;
                    for (x = 0; x < SCR_W; x++)
                        dst[x] = pack555d(src[x * 4], src[x * 4 + 1], src[x * 4 + 2], x, y);
                }
                g_v2_seq_bm[slot][idx] = bm;
                g_v2_seq_dc[slot][idx] = sdc;
                g_v2_seq_old[slot][idx] = sold;
                g_v2_seq_cnt[slot]++;
            } else if (bm) DeleteObject(bm);
        }
        free(rgba);
    }
}

static BOOL v2_blit_seq(HDC dc, int slot) {
    HDC mdc;
    HGDIOBJ old;
    DWORD now;
    if (!g_ft) return FALSE;
    v2_ensure_seq(slot);
    if (g_v2_seq_cnt[slot] <= 0) return FALSE;
    now = GetTickCount();
    if (now - g_v2_seq_tick[slot] >= 83) {
        g_v2_seq_idx[slot] = (g_v2_seq_idx[slot] + 1) % g_v2_seq_cnt[slot];
        g_v2_seq_tick[slot] = now;
    }
    (void)mdc; (void)old;
    BitBlt(dc, 0, 0, SCR_W, SCR_H, g_v2_seq_dc[slot][g_v2_seq_idx[slot]], 0, 0, SRCCOPY);
    return TRUE;
}

static void v2_load_active(void) {
    HANDLE h = CreateFileW(L"\\Storage Card\\Themes\\active.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    char buf[128];
    WCHAR wname[64];
    DWORD rd = 0;
    int i, n;
    if (h == INVALID_HANDLE_VALUE) return;
    if (ReadFile(h, buf, sizeof(buf) - 1, &rd, NULL) && rd > 0) {
        buf[rd] = 0;
        while (rd > 0 && (buf[rd - 1] == '\r' || buf[rd - 1] == '\n' || buf[rd - 1] == ' ')) buf[--rd] = 0;
        n = MultiByteToWideChar(CP_UTF8, 0, buf, -1, wname, 63);
        if (n > 1) {
            for (i = 0; i < NBUILTIN; i++) {
                if (!lstrcmpiW(wname, g_themes[i].name)) { g_theme = i; g_th = &g_themes[i]; CloseHandle(h); return; }
            }
            for (i = 0; i < g_ftn; i++) {
                if (!lstrcmpiW(wname, g_ftlist[i])) {
                    g_theme = NBUILTIN + i;
                    lstrcpyW(g_ftdir, g_ftlist[i]);
                    CloseHandle(h);
                    return;
                }
            }
        }
    }
    CloseHandle(h);
}

static void v2_free_all(void) {
    v2_free_extra();
    int i;
    free(g_v2_plate); g_v2_plate = NULL;
    for (i = 0; i < MAX_TILES; i++) {
        free(g_v2_tile_rgba[i]); g_v2_tile_rgba[i] = NULL;
        free(g_v2_press_rgba[i]); g_v2_press_rgba[i] = NULL;
    }
    for (i = 0; i < 3; i++) {
        free(g_v2_status_rgba[i]); g_v2_status_rgba[i] = NULL;
    }
    g_ft_names = 1;
}

static void v2_save_active(void) {
    HANDLE h = CreateFileW(L"\\Storage Card\\Themes\\active.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        char buf[64];
        DWORD wr = 0;
        const WCHAR *nm = (g_theme >= NBUILTIN) ? g_ftdir : g_themes[g_theme].name;
        int n = WideCharToMultiByte(CP_UTF8, 0, nm, -1, buf, sizeof(buf) - 1, NULL, NULL);
        if (n > 1) WriteFile(h, buf, (DWORD)(n - 1), &wr, NULL);
        CloseHandle(h);
    }
}

static BOOL v2_load_bg_slot(int slot, const WCHAR *baseNoExt) {
    int w = 0, h = 0, y, x;
    u8 *rgba = v2_load_asset_rgba(baseNoExt, SCR_W, SCR_H, &w, &h);
    if (!rgba || w != SCR_W || h != SCR_H) { free(rgba); return FALSE; }
    g_ftbm[slot] = make_dib16(g_back, SCR_W, SCR_H, &g_ftdc[slot], &g_ftold[slot], &g_ftbits[slot]);
    if (!g_ftbm[slot]) { free(rgba); return FALSE; }
    for (y = 0; y < SCR_H; y++) {
        WORD *dst = (WORD *)(g_ftbits[slot] + (size_t)(SCR_H - 1 - y) * SCR_W * 2);
        const u8 *s = rgba + (size_t)y * SCR_W * 4;
        for (x = 0; x < SCR_W; x++)
            dst[x] = pack555d(s[x * 4], s[x * 4 + 1], s[x * 4 + 2], x, y);
    }
    free(rgba);
    return TRUE;
}

static BOOL v2_try_load_theme(void) {
    int i, w = 0, h = 0, gotAny = 0;
    char tb[2048];
    WCHAR p[160], slug[32], pslug[40];
    if (!v2_load_bg_slot(0, L"home")) return FALSE;
    if (!v2_load_bg_slot(1, L"tilescreen1")) { ft_unload(); return FALSE; }
    if (!v2_load_bg_slot(2, L"tilescreen2")) { ft_unload(); return FALSE; }
    v2_load_bg_slot(3, L"screensaver");
    if (!g_ftdc[3]) v2_load_bg_slot(3, L"wallpaper");
    if (!v2_load_bg_slot(4, L"themescreen")) v2_load_bg_slot(4, L"themes");   /* "themes.png" is the Themes TILE icon (80x62), so the screen is themescreen.png */
    v2_load_bg_slot(5, L"wallpaper");
    if (!g_ftdc[5]) v2_load_bg_slot(5, L"plain");

    g_v2_plate = v2_load_asset_rgba(L"tileplate", FT_TW, FT_TH, &w, &h);
    if (g_v2_plate && (w != FT_TW || h != FT_TH)) { free(g_v2_plate); g_v2_plate = NULL; }
    if (g_v2_plate) gotAny++;

    for (i = 0; i < g_ntiles && i < MAX_TILES; i++) {
        v2_slug(g_tiles[i].name, slug, 32);
        if (!slug[0]) continue;
        g_v2_tile_rgba[i] = v2_load_asset_rgba(slug, FT_TW, FT_TH, &w, &h);
        if (g_v2_tile_rgba[i] && (w != FT_TW || h != FT_TH)) { free(g_v2_tile_rgba[i]); g_v2_tile_rgba[i] = NULL; }
        if (g_v2_tile_rgba[i]) gotAny++;

        wsprintfW(pslug, L"%s_press", slug);
        g_v2_press_rgba[i] = v2_load_asset_rgba(pslug, FT_TW, FT_TH, &w, &h);
        if (g_v2_press_rgba[i] && (w != FT_TW || h != FT_TH)) { free(g_v2_press_rgba[i]); g_v2_press_rgba[i] = NULL; }
    }

    g_v2_status_rgba[0] = v2_load_asset_rgba(L"status_green", 24, 24, &w, &h);
    g_v2_status_rgba[1] = v2_load_asset_rgba(L"status_orange", 24, 24, &w, &h);
    g_v2_status_rgba[2] = v2_load_asset_rgba(L"status_red", 24, 24, &w, &h);
    v2_load_jwl_anims();
    v2_load_toast();

    ft_path(p, g_ftdir, L"theme.txt");
    if (read_ascii(p, tb, sizeof(tb)) > 0) {
        ft_extra(tb, &g_ft_chrome, &g_ft_icons, g_snd, &g_ft_titles, &g_ft_linkc);
        if (strstr(tb, "names=0")) g_ft_names = 0;
    }
    for (i = 0; i < 4; i++)
        if (g_snd[i][0]) ft_path(g_sndpath[i], g_ftdir, g_snd[i]);

    g_ft = TRUE;
    log_line(gotAny ? L"v2: loaded PNG theme folder cleanly" : L"v2: loaded PNG screens");
    return TRUE;
}

static BOOL v2_draw_tile(HDC dc, int idx, const RECT *rc, BOOL down) {
    int off = down ? 1 : 0;
    int x = rc->left - FT_MARG + off, y = rc->top - FT_MARG + off;
    if (!g_v2_plate && !g_v2_tile_rgba[idx]) return FALSE;
    if (down && g_v2_press_rgba[idx]) {
        v2_blit_rgba(dc, x, y, FT_TW, FT_TH, g_v2_press_rgba[idx], 0);
        return TRUE;
    }
    if (g_v2_plate) v2_blit_rgba(dc, x, y, FT_TW, FT_TH, g_v2_plate, down ? 26 : 0);
    if (g_v2_tile_rgba[idx]) v2_blit_rgba(dc, x, y, FT_TW, FT_TH, g_v2_tile_rgba[idx], down ? 26 : 0);
    return TRUE;
}

/* ============================================================================================
 * SECTION 20 - FILE THEMES v1 (.c7i / .c7t made by the builder)
 * What it does : The older theme loader: backgrounds, tile pictures, sounds, theme list,
 *               colours. Kept working for the old themes.
 * Main parts   : ft_path, ft_read, ft_add, ft_colours, ft_scan, ft_unload, ft_load_bg, ft_load,
 *               snd_play, ft_bg_index, ft_plain, ft_wall ... (+1 more)
 ============================================================================================= */

static void ft_path(WCHAR *out, const WCHAR *folder, const WCHAR *file)
{
    wsprintf(out, L"\\Storage Card\\Themes\\%s\\%s", folder, file);
}

static BYTE *ft_read(const WCHAR *path, DWORD *psize)
{
    HANDLE h;
    DWORD size, got = 0;
    BYTE *buf;
    h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    size = GetFileSize(h, NULL);
    if (size < 8 || size > 1024u * 1024u) {
        CloseHandle(h);
        return NULL;
    }
    buf = (BYTE *)malloc(size);
    if (buf && (!ReadFile(h, buf, size, &got, NULL) || got != size)) {
        free(buf);
        buf = NULL;
    }
    CloseHandle(h);
    *psize = size;
    return buf;
}

/* adds a folder name to the list (once) */
static void ft_add(const WCHAR *name)
{
    int i;
    if (!name[0] || g_ftn >= FT_MAX)
        return;
    for (i = 0; i < g_ftn; i++)
        if (!lstrcmpi(g_ftlist[i], name))
            return;
    lstrcpyn(g_ftlist[g_ftn], name, 40);
    g_ftn++;
}

/* reads the colours and the name of list entry k from its theme.txt into g_themes[NBUILTIN + k]; FALSE if it has none */
static BOOL ft_colours(int k)
{
    WCHAR p[160], nm[40];
    char b[2048];
    Theme *t = &g_themes[NBUILTIN + k];
    ft_path(p, g_ftlist[k], L"theme.txt");
    if (read_ascii(p, b, sizeof(b)) <= 0)
        return FALSE;
    *t = g_ftdefault;
    nm[0] = 0;
    if (ft_parse(b, t, nm, 40) <= 0)
        return FALSE;
    lstrcpy(g_ftdisp[k], nm[0] ? nm : g_ftlist[k]);
    t->name = g_ftdisp[k];
    return TRUE;
}

/* the list of file themes: Themes\themes.txt (plus @filetheme=), each one checked */
static void ft_scan(void)
{
    char b[1280];
    WCHAR names[FT_MAX][40];
    int n, i, k;
    WCHAR keep[FT_MAX][40];
    {
        WIN32_FIND_DATAW fd;
        HANDLE hf = FindFirstFileW(L"\\Storage Card\\Themes\\*", &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.')
                    ft_add(fd.cFileName);
            } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
    }
    if (read_ascii(L"\\Storage Card\\Themes\\themes.txt", b, sizeof(b)) > 0) {
        n = ft_list(b, names, FT_MAX);
        for (i = 0; i < n; i++)
            ft_add(names[i]);
    }
    n = 0;                                      /* keep only the folders that really have a theme.txt */
    for (k = 0; k < g_ftn; k++) {
        lstrcpy(keep[n], g_ftlist[k]);
        lstrcpy(g_ftlist[n], g_ftlist[k]);
        if (ft_colours(n))
            n++;
        else
            log_line(L"theme: folder has no usable theme.txt, left out of the list");
    }
    g_ftn = n;
    g_nthemes = NBUILTIN + n;
}

static void ft_unload(void)
{
    v2_free_all();
    int i;
    g_ft = FALSE;
    g_ft_chrome = 0;
    g_ft_icons = 0;
    for (i = 0; i < 4; i++)
        g_sndpath[i][0] = 0;
    g_ft_titles = 0;
    g_ft_linkc = 0;
    for (i = 0; i < FT_NBG; i++) {
        if (g_ftdc[i]) {
            SelectObject(g_ftdc[i], g_ftold[i]);
            DeleteDC(g_ftdc[i]);
            g_ftdc[i] = NULL;
        }
        if (g_ftbm[i]) {
            DeleteObject(g_ftbm[i]);
            g_ftbm[i] = NULL;
        }
        g_ftbits[i] = NULL;
    }
    for (i = 0; i < FT_NT; i++) {
        free(g_ftt[i]);
        g_ftt[i] = NULL;
    }
    if (g_fttdc) {
        SelectObject(g_fttdc, g_fttold);
        DeleteDC(g_fttdc);
        g_fttdc = NULL;
    }
    if (g_fttbm) {
        DeleteObject(g_fttbm);
        g_fttbm = NULL;
    }
}

/* reads one 320x240 .c7i into slot i (0 home, 1 tile screen 1, 2 tile screen 2, 3 wallpaper); FALSE if missing or bad */
static BOOL ft_load_bg(int i, const WCHAR *file)
{
    WCHAR p[160];
    DWORD sz = 0;
    BYTE *b;
    int y;
    ft_path(p, g_ftdir, file);
    b = ft_read(p, &sz);
    if (!b || !ft_ok(b, sz, "C7I1", SCR_W, SCR_H, 2)) {
        free(b);
        return FALSE;
    }
    g_ftbm[i] = make_dib16(g_back, SCR_W, SCR_H, &g_ftdc[i], &g_ftold[i], &g_ftbits[i]);
    if (!g_ftbm[i]) {
        free(b);
        return FALSE;
    }
    for (y = 0; y < SCR_H; y++)                 /* the file runs top row first, a DIB bottom row first */
        memcpy(g_ftbits[i] + (size_t)(SCR_H - 1 - y) * SCR_W * 2, b + 8 + (size_t)y * SCR_W * 2, SCR_W * 2);
    free(b);
    return TRUE;
}

/* loads \Storage Card\Themes\<g_ftdir>\ ; TRUE when the three backgrounds and at least one tile are good */
static BOOL ft_load(void)
{
    static const WCHAR *const bn[3] = { L"home_bg.c7i", L"menu1_bg.c7i", L"menu2_bg.c7i" };
    WCHAR p[160], fn[24], msg[120];
    char tb[2048];
    DWORD sz;
    BYTE *b;
    int i, ntile = 0;

    ft_unload();
    if (!g_back || !g_ftdir[0])
        return FALSE;
    if (v2_try_load_theme())
        return TRUE;
    for (i = 0; i < 3; i++) {
        if (!ft_load_bg(i, bn[i])) {
            wsprintf(msg, L"theme: cannot use %s in %s", bn[i], g_ftdir);
            log_line(msg);
            ft_unload();
            return FALSE;
        }
    }
    if (!ft_load_bg(3, L"wall.c7i"))            /* the wallpaper is optional */
        log_line(L"theme: no wall.c7i (the clock screen keeps its old background)");
    ft_load_bg(4, L"theme_bg.c7i");             /* optional: the Themes screen */
    ft_load_bg(5, L"plain_bg.c7i");             /* optional: the empty photo frame */
    for (i = 0; i < FT_NT; i++) {
        wsprintf(fn, L"t%02d.c7t", i);
        ft_path(p, g_ftdir, fn);
        b = ft_read(p, &sz);
        if (b && ft_ok(b, sz, "C7T1", FT_TW, FT_TH, 3)) {
            g_ftt[i] = (WORD *)malloc((size_t)FT_TW * FT_TH * 3);      /* malloc'ed memory is aligned: word reads are safe */
            if (g_ftt[i]) {
                memcpy(g_ftt[i], b + 8, (size_t)FT_TW * FT_TH * 3);
                ntile++;
            }
        } else {
            wsprintf(msg, L"theme: tile picture %s missing or bad", fn);
            log_line(msg);
        }
        free(b);
    }
    g_fttbm = make_dib16(g_back, FT_TW, FT_TH, &g_fttdc, &g_fttold, &g_fttbits);
    if (ntile == 0 || !g_fttbm) {
        ft_unload();
        return FALSE;
    }
    /* chrome / home icons / sounds from theme.txt */
    ft_path(p, g_ftdir, L"theme.txt");
    if (read_ascii(p, tb, sizeof(tb)) > 0)
        ft_extra(tb, &g_ft_chrome, &g_ft_icons, g_snd, &g_ft_titles, &g_ft_linkc);
    for (i = 0; i < 4; i++)
        if (g_snd[i][0])
            ft_path(g_sndpath[i], g_ftdir, g_snd[i]);
    wsprintf(msg, L"theme: loaded %s (%d of %d tiles, wallpaper %s, header %s, sounds %s, Themes screen %s, titles %d)", g_ftdir, ntile, FT_NT,
             g_ftdc[3] ? L"yes" : L"no", g_ft_chrome ? L"in picture" : L"live", g_sndpath[0][0] ? L"yes" : L"no",
             g_ftdc[4] ? L"yes" : L"no", g_ft_titles);
    log_line(msg);
    g_ft = TRUE;
    return TRUE;
}

/* plays one of the theme's sounds: 0 tap, 1 page turn, 2 notification, 3 jingle. PlaySoundW is looked up at run time
   (like the power call) and the first result is logged. */
typedef BOOL (WINAPI *PFN_PLAYSOUND)(const WCHAR *, HMODULE, DWORD);
static void snd_play(int k)
{
    static PFN_PLAYSOUND fn = NULL;
    static BOOL tried = FALSE;
    if (!g_ft || !g_sndon || k < 0 || k > 3 || !g_sndpath[k][0])
        return;
    if (!tried) {
        HMODULE lib = LoadLibrary(L"coredll.dll");
        tried = TRUE;
        if (lib)
            fn = (PFN_PLAYSOUND)GetProcAddress(lib, (void *)L"PlaySoundW");
        log_line(fn ? L"sound: PlaySoundW found" : L"sound: PlaySoundW NOT found in coredll.dll");
    }
    if (fn)
        fn(g_sndpath[k], NULL, 0x00020000 | 0x0001 | 0x0002);       /* SND_FILENAME | SND_ASYNC | SND_NODEFAULT */
}

/* which of the three backgrounds belongs to what is on screen */
static int ft_bg_index(void)
{
    if (g_mode == M_THEME && g_ftdc[4])
        return 4;
    if (g_mode != M_MENU)
        return 1;
    if (g_wpage && g_page == 0)
        return 0;
    return tile_page() > 0 ? 2 : 1;
}

/* the theme's wallpaper (the second panel of the board) as the background of the clock screen and the empty photo frame */
/* the plain wallpaper (top middle panel of the board): the empty photo frame */
static BOOL ft_plain(HDC dc)
{
    if (!g_ft || !g_ftdc[5])
        return FALSE;
    if (!v2_blit_seq(dc, 1)) BitBlt(dc, 0, 0, SCR_W, SCR_H, g_ftdc[5], 0, 0, SRCCOPY);
    return TRUE;
}

static BOOL ft_wall(HDC dc)
{
    if (!g_ft || !g_ftdc[3])
        return FALSE;
    if (!v2_blit_seq(dc, 0)) BitBlt(dc, 0, 0, SCR_W, SCR_H, g_ftdc[3], 0, 0, SRCCOPY);
    return TRUE;
}

/* draws the picture of one tile over what is already on dc; FALSE when this tile has no picture (the glass is used) */
static BOOL ft_tile(HDC dc, int idx, const RECT *rc, BOOL down)
{
    int fi = ft_find(g_tiles[idx].name);
    int x = rc->left - FT_MARG + (down ? 1 : 0), y = rc->top - FT_MARG + (down ? 1 : 0);
    if (fi < 0 || !g_ftt[fi] || !g_fttdc)
        return FALSE;
    BitBlt(g_fttdc, 0, 0, FT_TW, FT_TH, dc, x, y, SRCCOPY);
    ft_blend((WORD *)g_fttbits, FT_TW, TRUE, FT_TW, FT_TH, g_ftt[fi],
             (const BYTE *)g_ftt[fi] + (size_t)FT_TW * FT_TH * 2, down ? 70 : 0);
    BitBlt(dc, x, y, FT_TW, FT_TH, g_fttdc, 0, 0, SRCCOPY);
    return TRUE;
}

/* ============================================================================================
 * SECTION 21 - BACKGROUND DRAWING AND THE STATUS JEWEL (link light)
 * What it does : draw_bg picks the right background; the jewel at the top left shows the PC
 *               link; pc_link_poll watches the USB link.
 * Main parts   : draw_bg, pc_seen, ld_alpha, ld_patch, link_dot, link_dot_tick, pc_link_poll,
 *               usb_glyph
 ============================================================================================= */

static void draw_bg(HDC dc)
{
    if (g_ft && (g_mode == M_MENU || g_mode == M_THEME)) {
        int k = ft_bg_index();
        if (g_ftdc[k]) {
            BitBlt(dc, 0, 0, SCR_W, SCR_H, g_ftdc[k], 0, 0, SRCCOPY);
            return;
        }
    }
    BitBlt(dc, 0, 0, SCR_W, SCR_H, g_bgdc, 0, 0, SRCCOPY);
}

/* ---- is the PC there? (v19) ----
   The PC helpers (c710_sync.py, and the mirror / PC screen scripts) leave a sign of life every few seconds: a tiny file \Temp\c710pc.txt
   that is read and deleted here, or they simply send a picture / time / mirror request. "Linked" = a sign within the last 20 seconds.
   The little round dot at the left end of the top bar (it is in every theme's picture) turns into a soft, slowly breathing mint-green
   light while the PC is linked; on the Home screen the right end of the top bar says it in words. */
#define PC_BEAT     L"\\Temp\\c710pc.txt"
#define PC_LINK_MS  20000UL
#define LD_X0 1                                  /* the patch laid over the dot: 24 x 24 pixels, top left corner on the screen */
#define LD_Y0 3
#define LD_N  24
#define LD_CX16 205                              /* centre of the dot in 1/16 px (the baked dots sit at about 12.8 / 14.5) */
#define LD_CY16 232
static DWORD g_pc_tick = 0;                      /* GetTickCount() of the last sign of the PC (0 = none yet) */
static int g_pc_link = 0;                        /* 1 = the PC was seen in the last 20 s */
static int g_ld_phase = 0;                       /* breathing phase 0..3 */
static BOOL g_ld_vis = FALSE;                    /* the top bar with the dot is on the screen right now */
static HBITMAP g_ld_cbm, g_ld_pbm;               /* clean picture under the dot, patch with the glow */
static HDC g_ld_cdc, g_ld_pdc;
static HGDIOBJ g_ld_cold, g_ld_pold;
static BYTE *g_ld_cbits, *g_ld_pbits;
static int g_ld_ok = 0;                          /* 1 = bitmaps ready, -1 = could not be made */

static void pc_seen(void)
{
    g_pc_tick = GetTickCount();
    if (!g_pc_tick)
        g_pc_tick = 1;
}

/* the glow: strength 0..256 at distance d4 (1/4 px) from the centre, for breathing phase ph */
static int ld_alpha(int d4, int ph, int *core)
{
    static const int halo[4] = { 55, 90, 125, 90 };
    int a = 0, h;
    *core = 0;
    if (d4 <= 14)
        *core = 256;                             /* the dot itself, recoloured */
    else if (d4 < 24)
        *core = 256 - ((d4 - 14) * 256) / 10;
    if (d4 > 18 && d4 < 46) {                    /* the halo round it, brighter and dimmer as it breathes */
        h = 46 - d4;
        a = (halo[ph & 3] * h * h) / (28 * 28);
        if (d4 < 28)
            a = a * (d4 - 18) / 10;              /* no hard line where the dot ends */
    }
    return a;
}

/* lays the glow for phase ph on the saved clean picture and puts the result in the patch bitmap */
static void ld_patch(int ph)
{
    const WORD *cl = (const WORD *)g_ld_cbits;
    WORD *dst = (WORD *)g_ld_pbits;
    int x, y;
    for (y = 0; y < LD_N; y++) {
        for (x = 0; x < LD_N; x++) {
            size_t o = (size_t)(LD_N - 1 - y) * LD_N + (size_t)x;
            int dx = ((LD_X0 + x) * 16 + 8 - LD_CX16) / 4;       /* quarter pixels */
            int dy = ((LD_Y0 + y) * 16 + 8 - LD_CY16) / 4;
            int d4 = (int)sb_isqrt((unsigned long)(dx * dx + dy * dy));
            int core, a = ld_alpha(d4, ph, &core);
            int p = cl[o], r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
            if (a > 0) {                                         /* soft mint halo */
                r = sb_mix(r, 14, a);
                g = sb_mix(g, 30, a);
                b = sb_mix(b, 20, a);
            }
            if (core > 0) {                                      /* the dot: mint, with a pale bright centre */
                int cr = 12, cg = 29, cb = 19;
                if (d4 < 8) {
                    cr = 22; cg = 31; cb = 27;
                }
                r = sb_mix(r, cr, core);
                g = sb_mix(g, cg, core);
                b = sb_mix(b, cb, core);
            }
            dst[o] = (WORD)((r << 10) | (g << 5) | b);
        }
    }
}

/* called by the top bar after it drew the plain dot: remember what is under it and, when the PC is linked, lay the glow over it */
static void link_dot(HDC dc)
{
    if (g_ld_ok == 0) {
        g_ld_cbm = make_dib16(g_back, LD_N, LD_N, &g_ld_cdc, &g_ld_cold, &g_ld_cbits);
        g_ld_pbm = make_dib16(g_back, LD_N, LD_N, &g_ld_pdc, &g_ld_pold, &g_ld_pbits);
        g_ld_ok = (g_ld_cdc && g_ld_pdc) ? 1 : -1;
    }
    if (g_ld_ok < 0)
        return;
    BitBlt(g_ld_cdc, 0, 0, LD_N, LD_N, dc, LD_X0, LD_Y0, SRCCOPY);
    g_ld_vis = TRUE;
    if (g_pc_link) {
        ld_patch(g_ld_phase);
        BitBlt(dc, LD_X0, LD_Y0, LD_N, LD_N, g_ld_pdc, 0, 0, SRCCOPY);
    }
}

/* once a second: the glow breathes (only the 24 x 24 patch is repainted, on the screen and in the back picture) */
static void link_dot_tick(void)
{
    HDC wdc;
    if (g_ft) {
        int st = g_pc_link ? 0 : (g_batt_ac ? 1 : 2);
        u8 *jwl = NULL;
        v2_sync_leds(st);
        if (g_v2_jwl_cnt[st] > 0) {
            DWORD now = GetTickCount();
            if (now - g_v2_jwl_tick >= 125) {
                g_v2_jwl_idx = (g_v2_jwl_idx + 1) % g_v2_jwl_cnt[st];
                g_v2_jwl_tick = now;
            }
            jwl = g_v2_jwl_anim[st][g_v2_jwl_idx % g_v2_jwl_cnt[st]];
        } else {
            jwl = g_v2_status_rgba[st];
        }
        if (jwl && g_wnd && GetForegroundWindow() == g_wnd) {
            v2_blit_rgba(g_back, 1, 3, 24, 24, jwl, 0);
            wdc = GetDC(g_wnd);
            if (wdc) { BitBlt(wdc, 1, 3, 24, 24, g_back, 1, 3, SRCCOPY); ReleaseDC(g_wnd, wdc); }
        }
    }
    if (!g_pc_link || !g_ld_vis || g_ld_ok < 0 || !g_wnd || GetForegroundWindow() != g_wnd)
        return;
    g_ld_phase = (g_ld_phase + 1) & 3;
    ld_patch(g_ld_phase);
    BitBlt(g_back, LD_X0, LD_Y0, LD_N, LD_N, g_ld_pdc, 0, 0, SRCCOPY);
    wdc = GetDC(g_wnd);
    if (wdc) {
        BitBlt(wdc, LD_X0, LD_Y0, LD_N, LD_N, g_ld_pdc, 0, 0, SRCCOPY);
        ReleaseDC(g_wnd, wdc);
    }
}

/* once a second: look for the PC's sign of life and tell the screen when the answer changes */
static void pc_link_poll(void)
{
    int now;
    if (GetFileAttributes(PC_BEAT) != 0xFFFFFFFF) {
        DeleteFile(PC_BEAT);
        pc_seen();
    }
    now = (g_pc_tick != 0 && GetTickCount() - g_pc_tick < PC_LINK_MS) ? 1 : 0;
    if (now != g_pc_link) {
        g_pc_link = now;
        log_line(now ? L"link: the PC is there" : L"link: no sign of the PC for 20 s");
        if (g_ld_vis)
            redraw();
    }
}

/* the USB trident, about 19 x 11 pixels, drawn with its left end at gx and its middle line at cy */
static void usb_glyph(HDC dc, int gx, int cy, COLORREF c)
{
    POINT t1[3], t2[3];
    seg(dc, gx, cy, gx + 12, cy, c, 1);
    ell(dc, gx - 3, cy - 2, gx + 2, cy + 3, c, NONE);
    seg(dc, gx + 4, cy, gx + 6, cy - 3, c, 1);
    seg(dc, gx + 6, cy - 3, gx + 10, cy - 3, c, 1);
    seg(dc, gx + 4, cy, gx + 6, cy + 3, c, 1);
    seg(dc, gx + 6, cy + 3, gx + 9, cy + 3, c, 1);
    box(dc, gx + 9, cy + 1, gx + 13, cy + 6, c);
    t1[0].x = gx + 10; t1[0].y = cy - 6;
    t1[1].x = gx + 10; t1[1].y = cy;
    t1[2].x = gx + 14; t1[2].y = cy - 3;
    poly(dc, t1, 3, c);
    t2[0].x = gx + 12; t2[0].y = cy - 3;
    t2[1].x = gx + 12; t2[1].y = cy + 3;
    t2[2].x = gx + 17; t2[2].y = cy;
    poly(dc, t2, 3, c);
}

/* ============================================================================================
 * SECTION 22 - TOP BAR
 * What it does : The top bar text: title, date and time, PC text; skipped parts when the picture
 *               already has them.
 * Main parts   : tb_text, text_w, draw_topbar_ex, draw_topbar
 ============================================================================================= */

static void tb_text(HDC dc, HFONT f, COLORREF c, const WCHAR *s, int l, int t, int r, int b, UINT fmt)
{
    if (g_ft)
        shadowed(dc, f, c, s, l, t, r, b, fmt);
    else
        text(dc, f, c, s, l, t, r, b, fmt);
}

/* the width of s in font f */
static int text_w(HDC dc, HFONT f, const WCHAR *s)
{
    SIZE sz;
    SelectObject(dc, f);
    if (GetTextExtentPoint32(dc, s, lstrlen(s), &sz))
        return sz.cx;
    return 999;
}

/* mode 0: title left, short date + time right (Videos, Themes ...);  mode 1: Home: title left, the PC link in words right;
   mode 2: tile pages: the time left (next to the dot), the whole date right (v19: "Mio C710" and the doubled date are gone) */
#define TB_TX 28                                /* text starts here: the link-light's glow reaches x 21, so 24 touched the first letter */
static void draw_topbar_ex(HDC dc, const WCHAR *title, int mode)
{
    SYSTEMTIME st;
    WCHAR t[64];
    int y;

    if (!g_ft) {
        for (y = 0; y < BAR_H; y++)             /* darkened strip that fades into the background */
            box(dc, 0, y, SCR_W, y + 1,
                lerp(C_DARK, lerp(BG_TOP, BG_BOT, y, SCR_H - 1), y, BAR_H));
        box(dc, 0, BAR_H - 1, SCR_W, BAR_H, lerp(C_ACCENT, BG_TOP, 55, 100));
        ell(dc, 9, 11, 17, 19, C_ACCENT, NONE);
    } else if (!g_ft_chrome) {
        ell(dc, 9, 11, 17, 19, C_ACCENT, NONE);
    }
    link_dot(dc);                               /* the dot lights up when the PC is linked */
    GetLocalTime(&st);

    if (mode == 2) {
        int tw, avail;
        const WCHAR *mo = g_rmonths[(st.wMonth + 11) % 12];
        HFONT fd = f_small;
        wsprintf(t, L"%s%02u:%02u", time_mark(), st.wHour, st.wMinute);
        tb_text(dc, f_med, C_TEXT, t, TB_TX, 0, 104, BAR_H - 1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        tw = text_w(dc, f_med, t);
        avail = SCR_W - 8 - (TB_TX + tw + 10);
        wsprintf(t, L"%s %u %s %u", g_rdays[st.wDayOfWeek % 7], st.wDay, mo, st.wYear);
        ro_fix(t);
        if (text_w(dc, f_small, t) > avail) {
            wsprintf(t, L"%s %u %s %u", g_rdays[st.wDayOfWeek % 7], st.wDay, g_rmonths3[(st.wMonth + 11) % 12], st.wYear);
            ro_fix(t);
        }
        if (text_w(dc, f_small, t) > avail)
            fd = f_tiny;
        tb_text(dc, fd, C_DATE, t, TB_TX + tw + 6, 0, SCR_W - 8, BAR_H - 1, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    if (!(g_ft && ((mode == 1 && (g_ft_titles & 1)) || (g_mode == M_THEME && (g_ft_titles & 2)))))   /* a painted title stays */
        tb_text(dc, f_med, C_TEXT, title, TB_TX, 0, 190, BAR_H - 1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (mode == 1) {
        const WCHAR *s;
        if (g_toast[0] && GetTickCount() < g_toast_until) return;
        COLORREF c;
        int w;
        if (g_pc_link) {
            s = L"PC connected";
            c = (g_ft && (g_ft_linkc & 0x80000000UL)) ? (COLORREF)(g_ft_linkc & 0x00FFFFFFUL) : RGB(130, 255, 190);
        } else if (g_batt_ac) {
            s = L"Power, no PC";
            c = C_DATE;
        } else {
            s = L"Not connected";
            c = C_DIM;
        }
        w = text_w(dc, f_small, s);
        tb_text(dc, f_small, c, s, 150, 0, SCR_W - 8, BAR_H - 1, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        usb_glyph(dc, SCR_W - 8 - w - 26, BAR_H / 2 - 1, c);
        return;
    }
    wsprintf(t, L"%s %u %s  %s%02u:%02u", g_rdays[st.wDayOfWeek % 7], st.wDay,
             g_rmonths3[(st.wMonth + 11) % 12], time_mark(), st.wHour, st.wMinute);
    ro_fix(t);
    tb_text(dc, f_small, g_ft ? C_DATE : C_TEXT, t, 150, 0, SCR_W - 8, BAR_H - 1, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void draw_topbar(HDC dc, const WCHAR *title)
{
    draw_topbar_ex(dc, title, 0);
}

/* ============================================================================================
 * SECTION 23 - APPLYING THEMES, GLASS TILES, TILE DRAWING, FOOTER
 * What it does : apply_theme / save_theme, the glass tile look, draw_tile (plate, icon, name,
 *               press), the page dots and arrows (built-in themes only).
 * Main parts   : glass_reset, save_theme, apply_theme, glass_blit, shrink555, draw_icon_small,
 *               draw_tile, draw_footer
 ============================================================================================= */

/* forgets the cached glass bitmaps so they are rebuilt (after a theme change) */
static void glass_reset(void)
{
    int i;
    for (i = 0; i < MAX_TILES; i++) {
        if (g_gt[i].bm) {
            DeleteObject(g_gt[i].bm);
            g_gt[i].bm = NULL;
            g_gt[i].bits = NULL;
        }
    }
    for (i = 0; i < 4; i++) {
        if (g_wc[i].bm) {
            DeleteObject(g_wc[i].bm);
            g_wc[i].bm = NULL;
            g_wc[i].bits = NULL;
        }
    }
}

static void save_theme(void)
{
    char b[48];
    v2_load_active();
    if (g_theme >= NBUILTIN) {                  /* a file theme is saved by its folder name, so the list may change */
        const WCHAR *f = g_ftlist[g_theme - NBUILTIN];
        int i;
        b[0] = 'f'; b[1] = 't'; b[2] = ':';
        for (i = 0; i < 40 && f[i]; i++)
            b[3 + i] = (char)f[i];
        b[3 + i] = 0;
    } else {
        num_to_ascii(g_theme, b);
    }
    write_ascii(L"\\Storage Card\\launcher_theme.txt", b);
}

static void apply_theme(int i)
{
    if (i < 0 || i >= g_nthemes)
        i = 0;
    g_theme = i;
    g_th = &g_themes[i];
    ft_unload();
    if (i >= NBUILTIN)
        lstrcpy(g_ftdir, g_ftlist[i - NBUILTIN]);
    if (g_page >= total_pages())
        g_page = total_pages() > 0 ? total_pages() - 1 : 0;
    if (g_car >= g_ntiles)
        g_car = 0;
    if (g_bgbits) {
        make_background();
        if (g_hasmenubg)
            load_bg_file(L"\\Storage Card\\menu_bg.bmp", g_bgbits);
        if (g_glass)
            build_glass_base();
    }
    glass_reset();
    if (i >= NBUILTIN && !ft_load())
        toast(L"Theme files not found");
    v2_save_active();
}

/* draws one frosted-glass tile (built once, then kept) */
static void glass_blit(HDC dc, int idx, const RECT *rc, BOOL down)
{
    static WORD pix[(SCR_W / 3 + 16) * (SCR_H / 2 + 16)];
    int w = rc->right - rc->left, h = rc->bottom - rc->top;
    int ow = w + 8, oh = h + 8, stride = ((ow * 16 + 31) / 32) * 4, y;
    const Tile *t = &g_tiles[idx];
    GTile *g = &g_gt[idx];
    int tr = GetRValue(g_ctop[t->color]), tg = GetGValue(g_ctop[t->color]), tb = GetBValue(g_ctop[t->color]);
    int br = GetRValue(g_cbot[t->color]), bg = GetGValue(g_cbot[t->color]), bb = GetBValue(g_cbot[t->color]);

    if (!down && g->bm) {
        SelectObject(g_gtdc, g->bm);
        BitBlt(dc, rc->left, rc->top, ow, oh, g_gtdc, 0, 0, SRCCOPY);
        SelectObject(g_gtdc, g_gtold);
        return;
    }
    if (down) {                                 /* pressed: lighter glass */
        tr += (255 - tr) * 30 / 100; tg += (255 - tg) * 30 / 100; tb += (255 - tb) * 30 / 100;
        br += (255 - br) * 30 / 100; bg += (255 - bg) * 30 / 100; bb += (255 - bb) * 30 / 100;
    }
    glass_tile(g_bgpix, g_bgblur, rc->left, rc->top, w, h, g_cols >= 4 ? 8 : 10, tr, tg, tb, br, bg, bb, pix, ow, oh);
    if (!down) {
        g->bm = dib16_only(dc, ow, oh, &g->bits);
        if (!g->bm)
            return;
        for (y = 0; y < oh; y++)
            memcpy(g->bits + (size_t)(oh - 1 - y) * stride, pix + (size_t)y * ow, (size_t)ow * 2);
        SelectObject(g_gtdc, g->bm);
        BitBlt(dc, rc->left, rc->top, ow, oh, g_gtdc, 0, 0, SRCCOPY);
        SelectObject(g_gtdc, g_gtold);
    } else {
        if (!g_gtpbm)
            g_gtpbm = dib16_only(dc, ow, oh, &g_gtpbits);
        if (!g_gtpbm)
            return;
        for (y = 0; y < oh; y++)
            memcpy(g_gtpbits + (size_t)(oh - 1 - y) * stride, pix + (size_t)y * ow, (size_t)ow * 2);
        SelectObject(g_gtdc, g_gtpbm);
        BitBlt(dc, rc->left + 1, rc->top + 1, ow, oh, g_gtdc, 0, 0, SRCCOPY);
        SelectObject(g_gtdc, g_gtold);
    }
}

/* ---- compact icons (4x3 grid): the 40 px icon is drawn on a copy of the tile's own pixels, then
   shrunk with an area-averaging filter that we do ourselves (no new Windows calls, no jagged edges) ---- */
#define IS_SRC 44                               /* icons are drawn inside a 44x44 box ... */
#define IS_DST 30                               /* ... and shown 30x30 */
static HDC g_icdc = NULL, g_icdc2 = NULL;
static HBITMAP g_icbm = NULL, g_icbm2 = NULL;
static BYTE *g_icbits = NULL, *g_icbits2 = NULL;
static HGDIOBJ g_icold = NULL, g_icold2 = NULL;

static void shrink555(const BYTE *src, BYTE *dst)   /* both 16-bit bottom-up DIBs, rows padded to 4 bytes */
{
    int sst = ((IS_SRC * 16 + 31) / 32) * 4, dst_st = ((IS_DST * 16 + 31) / 32) * 4;
    int dx, dy;
    for (dy = 0; dy < IS_DST; dy++) {
        int y0 = dy * IS_SRC * 256 / IS_DST, y1 = (dy + 1) * IS_SRC * 256 / IS_DST;
        for (dx = 0; dx < IS_DST; dx++) {
            int x0 = dx * IS_SRC * 256 / IS_DST, x1 = (dx + 1) * IS_SRC * 256 / IS_DST;
            long sr = 0, sg = 0, sb = 0, sw = 0;
            int sy, sx;
            for (sy = y0 >> 8; sy * 256 < y1 && sy < IS_SRC; sy++) {
                int wy = (sy + 1) * 256 < y1 ? (sy + 1) * 256 : y1;
                if (wy > sy * 256 + 256) wy = sy * 256 + 256;
                wy -= (sy * 256 > y0 ? sy * 256 : y0);
                for (sx = x0 >> 8; sx * 256 < x1 && sx < IS_SRC; sx++) {
                    int wx = (sx + 1) * 256 < x1 ? (sx + 1) * 256 : x1;
                    int r, g, b;
                    long wgt;
                    WORD px = (WORD)(src[sy * sst + sx * 2] | (src[sy * sst + sx * 2 + 1] << 8));
                    wx -= (sx * 256 > x0 ? sx * 256 : x0);
                    wgt = (long)wx * wy;
                    unpack555(px, &r, &g, &b);
                    sr += r * wgt; sg += g * wgt; sb += b * wgt; sw += wgt;
                }
            }
            if (sw > 0) {
                WORD o = pack555((int)(sr / sw), (int)(sg / sw), (int)(sb / sw));
                dst[dy * dst_st + dx * 2] = (BYTE)(o & 255);
                dst[dy * dst_st + dx * 2 + 1] = (BYTE)(o >> 8);
            }
        }
    }
}

/* draws the icon of tile t, centred on cx,cy, at about 3/4 size; background = what is on dc now */
static void draw_icon_small(HDC dc, const Tile *t, int cx, int cy)
{
    if (!g_icdc) {
        g_icbm = make_dib16(dc, IS_SRC, IS_SRC, &g_icdc, &g_icold, &g_icbits);
        g_icbm2 = make_dib16(dc, IS_DST, IS_DST, &g_icdc2, &g_icold2, &g_icbits2);
        if (!g_icbm || !g_icbm2) {              /* no memory: fall back to the full-size icon */
            g_icdc = NULL;
            draw_icon(dc, t, cx, cy);
            return;
        }
    }
    BitBlt(g_icdc, 0, 0, IS_SRC, IS_SRC, dc, cx - IS_SRC / 2, cy - IS_SRC / 2, SRCCOPY);
    draw_icon(g_icdc, t, IS_SRC / 2, IS_SRC / 2);
    shrink555(g_icbits, g_icbits2);
    BitBlt(dc, cx - IS_DST / 2, cy - IS_DST / 2, IS_DST, IS_DST, g_icdc2, 0, 0, SRCCOPY);
}

static void draw_tile(HDC dc, int idx, int slot)
{
    RECT rc;
    const Tile *t = &g_tiles[idx];
    BOOL down = (idx == g_pressed);
    COLORREF c1 = g_ctop[t->color], c2 = g_cbot[t->color];
    int off = down ? 1 : 0;
    int cx;

    tile_rect(slot, &rc);
    cx = (rc.left + rc.right) / 2;

    if (g_ft && g_cols >= 4 && (v2_draw_tile(dc, idx, &rc, down) || ft_tile(dc, idx, &rc, down))) {
        if (g_ft_names)
            shadowed(dc, f_small, C_TEXT, t->name, rc.left + 1 + (down ? 1 : 0), rc.top + 38 + (down ? 1 : 0),
                     rc.right - 1 + (down ? 1 : 0), rc.bottom + 6 + (down ? 1 : 0),
                     DT_CENTER | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    if (g_glass && g_gtdc) {
        glass_blit(dc, idx, &rc, down);
    } else {
        if (down) {
            c1 = lerp(c1, RGB(255, 255, 255), 28, 100);
            c2 = lerp(c2, RGB(255, 255, 255), 28, 100);
        } else {
            /* soft shadow */
            grad_rrect(dc, rc.left + 2, rc.top + 3, rc.right + 2, rc.bottom + 3,
                       C_DARK, C_DARK);
        }
        grad_rrect(dc, rc.left + off, rc.top + off, rc.right + off, rc.bottom + off, c1, c2);
        /* gloss line along the top edge */
        box(dc, rc.left + off + 7, rc.top + off + 1, rc.right + off - 7, rc.top + off + 2,
            lerp(c1, RGB(255, 255, 255), 45, 100));
    }

    if (g_cols >= 4) {                          /* compact tile: small icon, small label under it */
        draw_icon_small(dc, t, cx + off, rc.top + off + 22);
        /* the box must be at least as tall as the font's line (about 16 px), or this Windows CE draws nothing;
           so it reaches down into the gap below the tile and the text is pinned to its top */
        shadowed(dc, f_small, C_TEXT, t->name, rc.left + 1 + off, rc.top + 38 + off,
                 rc.right - 1 + off, rc.bottom + 6 + off,
                 DT_CENTER | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    draw_icon(dc, t, cx + off, rc.top + off + 33);
    shadowed(dc, f_label, C_TEXT, t->name, rc.left + 2 + off, rc.top + 56 + off,
             rc.right - 2 + off, rc.bottom - 2 + off,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_footer(HDC dc)
{
    int pages = total_pages(), p, x0;
    COLORREF dim_c = C_EDGE;

    if (pages < 2)
        return;
    if (g_ft && g_ft_chrome && g_wpage && pages == 3)       /* the pictures carry the page dots and arrows */
        return;
    x0 = SCR_W / 2 - (pages * 14) / 2 + 4;
    for (p = 0; p < pages; p++) {
        int x = x0 + p * 14;
        if (p == g_page)
            ell(dc, x - 1, SCR_H - 14, x + 9, SCR_H - 4, C_ACCENT, NONE);
        else
            ell(dc, x + 1, SCR_H - 12, x + 7, SCR_H - 6, dim_c, NONE);
    }
    /* chevrons */
    seg(dc, 34, SCR_H - 17, 26, SCR_H - 9, C_TEXT, 2);
    seg(dc, 26, SCR_H - 9, 34, SCR_H - 1, C_TEXT, 2);
    seg(dc, SCR_W - 34, SCR_H - 17, SCR_W - 26, SCR_H - 9, C_TEXT, 2);
    seg(dc, SCR_W - 26, SCR_H - 9, SCR_W - 34, SCR_H - 1, C_TEXT, 2);
}

