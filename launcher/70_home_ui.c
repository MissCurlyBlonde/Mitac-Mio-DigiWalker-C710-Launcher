/* ============================================================================================
 * SECTION 24 - HOME PAGE: BATTERY, SD CARD, MEMORY, WEATHER, WIDGETS
 * What it does : Reads power/SD/memory, draws the stat bars, the weather icons and text, and the
 *               whole Home page (draw_widgets).
 * Main parts   : get_pwr, refresh_stats, fmt_mb, card_blit, stat_bar, good_color, stat_bar_glow,
 *               wx_kind, wx_cond, wx_cloud, wx_sun, wx_moon ... (+4 more)
 ============================================================================================= */

/* ---- the Home page: glanceable widgets (clock, battery, SD card, memory) ---- */
typedef BOOL (WINAPI *PFN_PWR)(PwrStatus *, BOOL);
static PFN_PWR get_pwr(void)
{
    static PFN_PWR fn = NULL;
    static BOOL tried = FALSE;
    if (!tried) {
        HMODULE lib = LoadLibrary(L"coredll.dll");
        tried = TRUE;
        if (lib)
            fn = (PFN_PWR)GetProcAddress(lib, (void *)L"GetSystemPowerStatusEx");
        if (!fn && c710_power_status)
            fn = c710_power_status;
        log_line(fn ? L"battery: power call found" : L"battery: power call NOT found in coredll.dll");
    }
    return fn;
}

static void refresh_stats(BOOL with_sd)
{
    PwrStatus ps;
    ULARGE_INTEGER avail, total, freeb;
    MEMORYSTATUS ms;

    memset(&ps, 0, sizeof(ps));
    g_batt_pct = -1;
    {
        PFN_PWR pf = get_pwr();
        BOOL have = (pf != NULL), ok = FALSE;
        static DWORD last_sig = 0xFFFFFFFF;
        static int logged = 0;
        DWORD sig;
        if (have)
            ok = pf(&ps, TRUE);
        if (ok) {
            if (ps.BatteryLifePercent <= 100)
                g_batt_pct = ps.BatteryLifePercent;
            g_batt_ac = (ps.ACLineStatus == 1);
            g_batt_chg = (ps.BatteryFlag != 255 && (ps.BatteryFlag & 8)) ? 1 : 0;
        }
        if (ok && g_batt_pct >= 0) {                   /* how long does each step last? (written to the log) */
            static int last_pct = -1;
            static DWORD last_pct_tick = 0;
            if (g_batt_pct != last_pct) {
                if (last_pct >= 0) {
                    WCHAR mm[96];
                    wsprintf(mm, L"battery: %d -> %d percent after %lu min", last_pct, g_batt_pct,
                             (GetTickCount() - last_pct_tick) / 60000);
                    log_line(mm);
                }
                last_pct = g_batt_pct;
                last_pct_tick = GetTickCount();
            }
        }
        /* one log line per distinct answer (at most 6), so launcher_log.txt shows what the Mio reports */
        sig = (have ? 1 : 0) | (ok ? 2 : 0) | ((DWORD)ps.ACLineStatus << 8) |
              ((DWORD)ps.BatteryFlag << 16) | ((DWORD)ps.BatteryLifePercent << 24);
        if (sig != last_sig && logged < 6) {
            WCHAR m[120];
            last_sig = sig;
            logged++;
            wsprintf(m, L"battery: api=%d ok=%d ac=%d flag=%d percent=%d", have ? 1 : 0, ok ? 1 : 0,
                     ps.ACLineStatus, ps.BatteryFlag, ps.BatteryLifePercent);
            log_line(m);
        }
    }
    if (with_sd) {
        g_sd_tot = 0;
        g_sd_free = 0;
        memset(&avail, 0, sizeof(avail));
        memset(&total, 0, sizeof(total));
        memset(&freeb, 0, sizeof(freeb));
        if (GetDiskFreeSpaceEx(L"\\Storage Card", &avail, &total, &freeb)) {
            g_sd_tot = (int)(total.QuadPart >> 20);
            g_sd_free = (int)(avail.QuadPart >> 20);
        }
        g_sd_tick = GetTickCount();
    }
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    g_mem_tot = (int)(ms.dwTotalPhys >> 20);
    g_mem_used = (int)((ms.dwTotalPhys - ms.dwAvailPhys) >> 20);
    g_stat_tick = GetTickCount();
}

static void fmt_mb(int mb, WCHAR *out)
{
    if (mb >= 1024)
        wsprintf(out, L"%d.%d GB", mb / 1024, (mb % 1024) * 10 / 1024);
    else
        wsprintf(out, L"%d MB", mb);
}

static void card_blit(HDC dc, int k, int rx, int ry, int w, int h, int cidx)
{
    static WORD cpix[(SCR_W + 16) * (SCR_H / 2 + 16)];
    GTile *g = &g_wc[k];
    int ow = w + 8, oh = h + 8, stride = ((ow * 16 + 31) / 32) * 4, y;

    if (!(g_glass && g_gtdc)) {
        grad_rrect(dc, rx, ry, rx + w, ry + h, g_ctop[cidx], g_cbot[cidx]);
        return;
    }
    if (!g->bm) {
        glass_tile(g_bgpix, g_bgblur, rx, ry, w, h, 10,
                   GetRValue(g_ctop[cidx]), GetGValue(g_ctop[cidx]), GetBValue(g_ctop[cidx]),
                   GetRValue(g_cbot[cidx]), GetGValue(g_cbot[cidx]), GetBValue(g_cbot[cidx]),
                   cpix, ow, oh);
        g->bm = dib16_only(dc, ow, oh, &g->bits);
        if (!g->bm)
            return;
        for (y = 0; y < oh; y++)
            memcpy(g->bits + (size_t)(oh - 1 - y) * stride, cpix + (size_t)y * ow, (size_t)ow * 2);
    }
    SelectObject(g_gtdc, g->bm);
    BitBlt(dc, rx, ry, ow, oh, g_gtdc, 0, 0, SRCCOPY);
    SelectObject(g_gtdc, g_gtold);
}

static void stat_bar(HDC dc, int x, int y, int w, int pct, COLORREF fill)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    box(dc, x, y, x + w, y + 4, C_TRACK);
    if (pct > 0)
        box(dc, x, y, x + w * pct / 100, y + 4, fill);
}

/* colour of a "how good is it" value: 0 = red, 50 = amber, 100 = green */
static COLORREF good_color(int good)
{
    if (good < 0) good = 0;
    if (good > 100) good = 100;
    if (good < 50)
        return lerp(RGB(232, 56, 48), RGB(242, 182, 44), good, 50);
    return lerp(RGB(242, 182, 44), RGB(70, 222, 112), good - 50, 50);
}

/* Home bar with the seconds bar's look: colour from red to green, a highlight line on top, a bright tip and a soft glow past the end.
   fillpct = length of the bar, goodpct = how good the value is (battery: the charge; SD card / memory: the free part) */
static void stat_bar_glow(HDC dc, int x, int y, int w, int fillpct, int goodpct)
{
    COLORREF c = good_color(goodpct), wh = RGB(255, 255, 255);
    int n;
    if (fillpct < 0) fillpct = 0;
    if (fillpct > 100) fillpct = 100;
    n = w * fillpct / 100;
    box(dc, x, y, x + w, y + 5, C_TRACK);
    if (n <= 0)
        return;
    box(dc, x, y, x + n, y + 5, lerp(c, RGB(0, 0, 0), 28, 100));        /* body (darker underside) */
    box(dc, x, y + 1, x + n, y + 4, c);
    box(dc, x, y, x + n, y + 1, lerp(c, wh, 45, 100));                 /* highlight line */
    {
        int t0 = n > 7 ? n - 7 : 0;                                     /* bright tip */
        box(dc, x + t0, y, x + n, y + 5, lerp(c, wh, 35, 100));
        box(dc, x + (n > 3 ? n - 3 : 0), y, x + n, y + 5, lerp(c, wh, 62, 100));
    }
    if (n < w) {                                                        /* glow just ahead of the end */
        box(dc, x + n, y + 1, x + (n + 2 < w ? n + 2 : w), y + 4, lerp(C_TRACK, c, 45, 100));
        if (n + 2 < w)
            box(dc, x + n + 2, y + 2, x + (n + 4 < w ? n + 4 : w), y + 3, lerp(C_TRACK, c, 22, 100));
    }
}

/* ---- weather: icon, texts ---- */
enum { W_SUN, W_PART, W_CLOUD, W_FOG, W_RAIN, W_SNOW, W_STORM, W_MOON, W_MOONCLOUD };

static int wx_kind(int code, int day)
{
    if (code == 0 || code == 1) return day ? W_SUN : W_MOON;
    if (code == 2) return day ? W_PART : W_MOONCLOUD;
    if (code == 3) return W_CLOUD;
    if (code == 45 || code == 48) return W_FOG;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return W_RAIN;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return W_SNOW;
    if (code >= 95) return W_STORM;
    return W_CLOUD;
}

/* the condition in Romanian, or how old the data is when the PC has been away for hours */
static void wx_cond(WCHAR *out, int n)
{
    const WCHAR *s;
    DWORD age = (GetTickCount() - g_wx_tick) / 60000;

    if (age > 180) {
        wsprintf(out, L"acum %lu h", age / 60);
        return;
    }
    switch (g_wx_code) {
    case 0:  s = L"Senin"; break;
    case 1:  s = L"Aproape senin"; break;
    case 2:  s = L"Par" U_T L"ial noros"; break;
    case 3:  s = L"Noros"; break;
    case 45: case 48: s = L"Cea" U_T U_A; break;
    case 51: case 53: case 55: s = L"Burni" U_T U_A; break;
    case 56: case 57: s = L"Burni" U_T U_A L" rece"; break;
    case 61: s = L"Ploaie u" U_S L"oar" U_A; break;
    case 63: s = L"Ploaie"; break;
    case 65: s = L"Ploaie puternic" U_A; break;
    case 66: case 67: s = L"Ploaie " U_I L"nghe" U_T L"at" U_A; break;
    case 71: s = L"Ninsoare u" U_S L"oar" U_A; break;
    case 73: s = L"Ninsoare"; break;
    case 75: s = L"Ninsoare puternic" U_A; break;
    case 77: s = L"Ninsoare fin" U_A; break;
    case 80: case 81: case 82: s = L"Averse"; break;
    case 85: case 86: s = L"Averse de ninsoare"; break;
    case 95: s = L"Furtun" U_A; break;
    case 96: case 99: s = L"Furtun" U_A L", grindin" U_A; break;
    default: s = L"Variabil"; break;
    }
    lstrcpyn(out, s, n);
}

static void wx_cloud(HDC dc, int cx, int cy, COLORREF c, COLORREF shade)
{
    ell(dc, cx - 17, cy - 2, cx - 3, cy + 12, shade, NONE);
    ell(dc, cx + 3, cy - 2, cx + 17, cy + 12, shade, NONE);
    ell(dc, cx - 11, cy - 11, cx + 5, cy + 5, c, NONE);
    ell(dc, cx - 3, cy - 8, cx + 11, cy + 6, c, NONE);
    rrect(dc, cx - 15, cy + 2, cx + 15, cy + 12, 5, c, NONE);
}

static void wx_sun(HDC dc, int cx, int cy, int r)
{
    static const int ux[8] = { 10, 7, 0, -7, -10, -7, 0, 7 };
    static const int uy[8] = { 0, 7, 10, 7, 0, -7, -10, -7 };
    int i;
    for (i = 0; i < 8; i++)
        seg(dc, cx + ux[i] * (r + 3) / 10, cy + uy[i] * (r + 3) / 10,
            cx + ux[i] * (r + 7) / 10, cy + uy[i] * (r + 7) / 10, RGB(255, 214, 74), 2);
    ell(dc, cx - r, cy - r, cx + r, cy + r, RGB(255, 222, 96), NONE);
}

static void wx_moon(HDC dc, int cx, int cy, int r)
{
    ell(dc, cx - r, cy - r, cx + r, cy + r, RGB(244, 236, 204), NONE);
    ell(dc, cx - r / 2 - 1, cy - r / 2, cx - 1, cy, RGB(216, 207, 174), NONE);
    ell(dc, cx + 1, cy + 1, cx + r / 2 + 2, cy + r / 2 + 2, RGB(216, 207, 174), NONE);
}

static void draw_wx_icon(HDC dc, int kind, int cx, int cy)
{
    COLORREF cw = RGB(244, 247, 253), cs = RGB(206, 214, 230), cd = RGB(196, 204, 222), cds = RGB(160, 170, 196);
    int i;
    switch (kind) {
    case W_SUN:  wx_sun(dc, cx, cy, 9); break;
    case W_MOON: wx_moon(dc, cx, cy, 10); break;
    case W_PART:
        wx_sun(dc, cx - 7, cy - 7, 7);
        wx_cloud(dc, cx + 3, cy + 5, cw, cs);
        break;
    case W_MOONCLOUD:
        wx_moon(dc, cx - 7, cy - 7, 8);
        wx_cloud(dc, cx + 3, cy + 5, cw, cs);
        break;
    case W_CLOUD: wx_cloud(dc, cx, cy, cw, cs); break;
    case W_FOG:
        for (i = 0; i < 3; i++)
            seg(dc, cx - 15 + (i == 1 ? 4 : 0), cy - 8 + i * 8, cx + 15 - (i == 1 ? 0 : 4), cy - 8 + i * 8, cd, 3);
        break;
    case W_RAIN:
        wx_cloud(dc, cx, cy - 6, cd, cds);
        for (i = 0; i < 3; i++)
            seg(dc, cx - 10 + i * 9, cy + 9, cx - 13 + i * 9, cy + 17, RGB(110, 190, 255), 2);
        break;
    case W_SNOW:
        wx_cloud(dc, cx, cy - 6, cw, cs);
        for (i = 0; i < 3; i++)
            ell(dc, cx - 12 + i * 9, cy + 10 + (i == 1 ? 3 : 0), cx - 8 + i * 9, cy + 14 + (i == 1 ? 3 : 0), RGB(255, 255, 255), NONE);
        break;
    default: {                                  /* storm */
        POINT m[6];
        wx_cloud(dc, cx, cy - 6, cd, cds);
        m[0].x = cx + 3;  m[0].y = cy + 3;
        m[1].x = cx - 4;  m[1].y = cy + 12;
        m[2].x = cx;      m[2].y = cy + 12;
        m[3].x = cx - 3;  m[3].y = cy + 20;
        m[4].x = cx + 7;  m[4].y = cy + 9;
        m[5].x = cx + 2;  m[5].y = cy + 9;
        poly(dc, m, 6, RGB(255, 222, 80));
        break;
    }
    }
}

/* the weather on the right of the Home clock card */
static void draw_weather_block(HDC dc, int l, int t, int r, int b)
{
    WCHAR s[48];
    (void)b;
    if (!g_wx_ok) {
        text(dc, f_label, C_DIM, L"Meteo", l, t + 14, r, t + 38, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"conecteaz" U_A L" PC-ul", l, t + 40, r, t + 60, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    if (!v2_draw_wx_56(dc, l + 10, t + 14, g_wx_code, g_wx_day)) draw_wx_icon(dc, wx_kind(g_wx_code, g_wx_day), l + 22, t + 26);
    wsprintf(s, L"%d\x00B0", g_wx_temp);
    shadowed(dc, f_over, C_TEXT, s, l + 46, t + 6, r, t + 44, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    wsprintf(s, L"se simte %d\x00B0", g_wx_feel);
    text(dc, f_small, C_DATE, s, l, t + 46, r, t + 62, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    wx_cond(s, 48);
    ro_fix(s);
    text(dc, f_small, C_DIM, s, l, t + 62, r, t + 78, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* one line for the foot of the Rose gold screen: "7 deg  .  se simte 4 deg  .  Senin" */
static BOOL wx_line(WCHAR *out, int n)
{
    WCHAR c[40];
    if (!g_wx_ok)
        return FALSE;
    wx_cond(c, 40);
    wsprintf(out, L"%d\x00B0  \x00B7  se simte %d\x00B0  \x00B7  %s", g_wx_temp, g_wx_feel, c);
    ro_fix(out);
    (void)n;
    return TRUE;
}

static void draw_widgets(HDC dc)
{
    SYSTEMTIME st;
    WCHAR t[48], v[24], u[24];
    int colw = (SCR_W - GAP * (COLS + 1)) / COLS;
    int rowh = (SCR_H - BAR_H - FOOT_H - GAP * (ROWS + 1)) / ROWS;
    int x0 = GAP, y0 = BAR_H + GAP, y1 = y0 + rowh + GAP;
    int cx, pct, x;
    COLORREF w1 = g_ft ? C_TEXT : RGB(255, 255, 255);

    if (!g_stat_tick || GetTickCount() - g_stat_tick > 60000)
        refresh_stats(!g_sd_tick || GetTickCount() - g_sd_tick > 300000);
    GetLocalTime(&st);
    draw_bg(dc);
    draw_topbar_ex(dc, L"Home", 1);

    /* clock card across the top */
    if (!g_ft)
        card_blit(dc, 0, x0, y0, SCR_W - 2 * GAP, rowh, 0);
    wsprintf(t, L"%02u:%02u", st.wHour, st.wMinute);
    shadowed(dc, f_clk, C_TEXT, t, x0 + 10, y0 + 0, x0 + 168, y0 + 60,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        WCHAR dt2[64];
        SIZE sz;
        HFONT fd = f_small;
        wsprintf(dt2, L"%s %u %s %u%s", g_rdays[st.wDayOfWeek % 7], st.wDay,
                 g_rmonths[(st.wMonth + 11) % 12], st.wYear, (g_timesrc <= 1) ? L" ~" : L"");
        ro_fix(dt2);
        SelectObject(dc, f_small);
        if (GetTextExtentPoint32(dc, dt2, lstrlen(dt2), &sz) && sz.cx > 158)
            fd = f_tiny;                                /* long names (Miercuri 26 Septembrie) use the small font */
        text(dc, fd, C_DATE, dt2, x0 + 12, y0 + 60, x0 + 170, y0 + 80, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    box(dc, x0 + 172, y0 + 12, x0 + 173, y0 + rowh - 12, C_EDGE);
    draw_weather_block(dc, x0 + 176, y0, x0 + 304, y0 + rowh);

    /* battery */
    x = GAP;
    cx = x + colw / 2;
    if (!g_ft)
        card_blit(dc, 1, x, y1, colw, rowh, 6);
    pct = g_batt_pct < 0 ? 0 : g_batt_pct;
    if (!(g_ft_icons & 1)) {                    /* (a file theme may already have this icon in its picture) */
    rrect(dc, cx - 17, y1 + 9, cx + 13, y1 + 29, 3, NONE, w1);
    box(dc, cx + 13, y1 + 15, cx + 16, y1 + 23, w1);
    if (pct > 0)
        box(dc, cx - 14, y1 + 12, cx - 14 + 24 * pct / 100, y1 + 26, g_batt_pct < 20 ? RGB(255, 110, 110) : w1);
    }
    if (g_batt_chg && !(g_ft_icons & 1)) {
        POINT m[6];
        m[0].x = cx + 2;  m[0].y = y1 + 10;
        m[1].x = cx - 6;  m[1].y = y1 + 20;
        m[2].x = cx - 1;  m[2].y = y1 + 20;
        m[3].x = cx - 3;  m[3].y = y1 + 28;
        m[4].x = cx + 6;  m[4].y = y1 + 17;
        m[5].x = cx + 1;  m[5].y = y1 + 17;
        poly(dc, m, 6, C_DARK);
    }
    if (g_batt_pct >= 0) {
        wsprintf(v, L"%d", g_batt_pct);
        lstrcat(v, L"%");
    } else {
        lstrcpy(v, L"--");
    }
    shadowed(dc, f_med, C_TEXT, v, x, y1 + 34, x + colw, y1 + 54, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    stat_bar_glow(dc, x + 12, y1 + 57, colw - 24, g_batt_pct, g_batt_pct);
    text(dc, f_small, C_DIM, g_batt_chg ? L"Charging" : (g_batt_ac ? L"On power" : L"Battery"),
         x, y1 + 63, x + colw, y1 + 80, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* SD card */
    x = GAP + (colw + GAP);
    cx = x + colw / 2;
    if (!g_ft)
        card_blit(dc, 2, x, y1, colw, rowh, 1);
    if (!(g_ft_icons & 2)) {
        rrect(dc, cx - 10, y1 + 7, cx + 10, y1 + 31, 3, w1, NONE);
        for (pct = 0; pct < 4; pct++)
            box(dc, cx - 7 + pct * 5, y1 + 9, cx - 5 + pct * 5, y1 + 15, C_DARK);
    }
    if (g_sd_tot > 0) {
        fmt_mb(g_sd_free, u);
        wsprintf(v, L"%s free", u);
        pct = (int)((long)(g_sd_tot - g_sd_free) * 100 / g_sd_tot);
    } else {
        lstrcpy(v, L"No card");
        pct = 0;
    }
    shadowed(dc, f_label, C_TEXT, v, x, y1 + 34, x + colw, y1 + 54, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    stat_bar_glow(dc, x + 12, y1 + 57, colw - 24, pct, 100 - pct);
    text(dc, f_small, C_DIM, L"SD card", x, y1 + 63, x + colw, y1 + 80, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* memory */
    x = GAP + 2 * (colw + GAP);
    cx = x + colw / 2;
    if (!g_ft)
        card_blit(dc, 3, x, y1, colw, rowh, 3);
    if (!(g_ft_icons & 4)) {
        rrect(dc, cx - 11, y1 + 11, cx + 11, y1 + 29, 2, w1, NONE);
        box(dc, cx - 5, y1 + 16, cx + 5, y1 + 24, C_DARK);
        for (pct = 0; pct < 3; pct++) {
            box(dc, cx - 15, y1 + 13 + pct * 6, cx - 11, y1 + 15 + pct * 6, w1);
            box(dc, cx + 11, y1 + 13 + pct * 6, cx + 15, y1 + 15 + pct * 6, w1);
        }
    }
    wsprintf(v, L"%d / %d MB", g_mem_used, g_mem_tot);
    shadowed(dc, f_label, C_TEXT, v, x, y1 + 34, x + colw, y1 + 54, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    stat_bar_glow(dc, x + 12, y1 + 57, colw - 24, g_mem_tot > 0 ? (int)(g_mem_used * 100 / g_mem_tot) : 0,
                  g_mem_tot > 0 ? 100 - (int)(g_mem_used * 100 / g_mem_tot) : 100);
    text(dc, f_small, C_DIM, L"Memory", x, y1 + 63, x + colw, y1 + 80, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    draw_footer(dc);
}

/* ============================================================================================
 * SECTION 25 - DEAD CODE: ATELIER CAROUSEL (switched off, to be removed)
 * What it does : The old rose-gold carousel layout. Never runs (layout is always 0). Remove only
 *               together with car_*, f_serif and the layout field.
 * Main parts   : atelier_header, atelier_card, atelier_footer, draw_atelier
 ============================================================================================= */

/* ---- the Rose gold shell: centred time and date, cream cards framed in gold, weather underneath ---- */
static void atelier_header(HDC dc)
{
    SYSTEMTIME st;
    WCHAR t[48], d[72];

    GetLocalTime(&st);
    wsprintf(t, L"%s%02u:%02u", time_mark(), st.wHour, st.wMinute);
    shadowed(dc, f_over, C_TEXT, t, 0, 2, SCR_W, 34, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    wsprintf(d, L"%s %u %s %u", g_rdays[st.wDayOfWeek % 7], st.wDay,
             g_rmonths[(st.wMonth + 11) % 12], st.wYear);
    ro_fix(d);
    ro_upper(d);
    text(dc, f_small, C_DATE, d, 0, 34, SCR_W, 50, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    box(dc, SCR_W / 2 - 18, 53, SCR_W / 2 + 18, 54, C_ACCENT);
}

static void atelier_card(HDC dc, const Tile *t, int l, int top, int r, int b, BOOL centre, BOOL down)
{
    int cx = (l + r) / 2, my = top + (centre ? 50 : 40);
    COLORREF gold = RGB(199, 154, 78), c1, c2;

    if (centre) {
        c1 = RGB(255, 247, 238);
        c2 = RGB(240, 206, 194);
    } else {
        c1 = RGB(208, 162, 152);
        c2 = RGB(172, 124, 122);
    }
    if (down) {
        c1 = lerp(c1, RGB(255, 255, 255), 35, 100);
        c2 = lerp(c2, RGB(255, 255, 255), 35, 100);
    }
    grad_rrect(dc, l + 5, top + 9, r + 5, b + 9, RGB(56, 34, 44), RGB(56, 34, 44));      /* shadow, soft outer edge */
    grad_rrect(dc, l + 3, top + 6, r + 3, b + 6, RGB(34, 20, 28), RGB(34, 20, 28));      /* shadow, core */
    grad_rrect(dc, l, top, r, b, c1, c2);
    rrect(dc, l, top, r, b, 8, NONE, centre ? gold : lerp(gold, c2, 45, 100));
    if (centre)
        rrect(dc, l + 5, top + 5, r - 5, b - 5, 5, NONE, RGB(224, 190, 130));
    ell(dc, cx - 31, my - 31, cx + 31, my + 31, gold, NONE);                              /* gold ring */
    ell(dc, cx - 28, my - 28, cx + 28, my + 28, g_cbot[t->color], NONE);                  /* medallion */
    ell(dc, cx - 24, my - 25, cx + 24, my + 23, lerp(g_ctop[t->color], g_cbot[t->color], 35, 100), NONE);
    draw_icon(dc, t, cx, my);
}

static void atelier_footer(HDC dc)
{
    int n = g_ntiles, i, x0, step, y = 213;
    WCHAR w[72];

    if (n > 1) {
        step = n > 14 ? 8 : 12;
        x0 = SCR_W / 2 - (n * step) / 2 + step / 2;
        for (i = 0; i < n; i++) {
            int x = x0 + i * step;
            if (i == g_car)
                ell(dc, x - 3, y - 3, x + 4, y + 4, C_ACCENT, NONE);
            else
                ell(dc, x - 1, y - 1, x + 2, y + 2, C_EDGE, NONE);
        }
    }
    if (wx_line(w, 72))
        text(dc, f_small, C_DIM, w, 0, 220, SCR_W, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_atelier(HDC dc)
{
    WCHAR num[24];
    const Tile *t;

    if (g_car >= g_ntiles)
        g_car = 0;
    t = &g_tiles[g_car];
    atelier_header(dc);
    if (g_car > 0)
        atelier_card(dc, &g_tiles[g_car - 1], -34, 78, 62, 186, FALSE, FALSE);
    if (g_car < g_ntiles - 1)
        atelier_card(dc, &g_tiles[g_car + 1], 258, 78, 354, 186, FALSE, FALSE);
    atelier_card(dc, t, CAR_L, CAR_T, CAR_R, CAR_B, TRUE, g_pressed == g_car);
    text(dc, f_serif, RGB(90, 47, 58), t->name, CAR_L + 4, CAR_T + 84, CAR_R - 4, CAR_T + 112,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    wsprintf(num, L"%d / %d", g_car + 1, g_ntiles);
    text(dc, f_small, RGB(120, 80, 90), num, CAR_L + 4, CAR_T + 114, CAR_R - 4, CAR_T + 132,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    atelier_footer(dc);
}

/* ============================================================================================
 * SECTION 26 - TILE MENU DRAWING
 * What it does : Draws a tile page: background, tiles, names, footer, jewel.
 * Main parts   : draw_menu
 ============================================================================================= */

static void draw_menu(HDC dc)
{
    int slot, first;

    if (g_wpage && g_page == 0) {
        draw_widgets(dc);
        return;
    }
    first = tile_page() * g_per;
    draw_bg(dc);
    if (car_active()) {
        draw_atelier(dc);
        return;
    }
    draw_topbar_ex(dc, NULL, 2);
    for (slot = 0; slot < g_per; slot++) {
        int idx = first + slot;
        if (idx >= g_ntiles)
            break;
        draw_tile(dc, idx, slot);
    }
    draw_footer(dc);
}

/* the clock widget comes in two sizes: normal (photo frame) and large (clock screen) */
#define SC_W 216
#define SC_H 96
#define SL_W 284
#define SL_H 132

/* ============================================================================================
 * SECTION 27 - CLOCK SCREEN
 * What it does : The big clock, its position/size, the seconds bar timer and statistics,
 *               draw_clock.
 * Main parts   : clock_size, clock_pos, soft_clock, bar_ready, bar_now, bar_save, bar_range,
 *               clock_bench, bar_stats, bar_timer, draw_clock
 ============================================================================================= */

static void clock_size(int *w, int *h)
{
    if (g_mode == M_CLOCK) {
        *w = SL_W;
        *h = SL_H;
    } else {
        *w = SC_W;
        *h = SC_H;
    }
}

static void clock_pos(int *x, int *y)
{
    int w, h;
    clock_size(&w, &h);
    if (g_mode == M_FRAME) {
        *x = (g_fclk_x >= 0) ? g_fclk_x : SCR_W - w - 2;
        *y = (g_fclk_y >= 0) ? g_fclk_y : SCR_H - h - 2;
    } else {
        *x = (g_clk_x >= 0) ? g_clk_x : (SCR_W - w) / 2;
        *y = (g_clk_y >= 0) ? g_clk_y : 28;
    }
    if (*x > SCR_W - w) *x = SCR_W - w;
    if (*y > SCR_H - h) *y = SCR_H - h;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}

/* time and date with a soft, diffused shadow under the letters */
static void soft_clock(HDC dc, int rx, int ry, BOOL fast)
{
    static BYTE a1[SL_W * SL_H], a2[SL_W * SL_H];
    SYSTEMTIME st;
    WCHAR tm[8], dt[40];
    HDC tdc = NULL, mdc = NULL;
    HBITMAP tbm, mbm;
    HGDIOBJ told = NULL, mold = NULL;
    BYTE *tb = NULL, *mb = NULL;
    int w, h, i, ty, dy, key[12];
    HFONT ft;

    clock_size(&w, &h);
    if (w == SL_W) {
        ft = f_big;
        ty = 94;
        dy = 126;
    } else {
        ft = f_clk;
        ty = 62;
        dy = 92;
    }
    GetLocalTime(&st);
    wsprintf(tm, L"%s%02u:%02u", time_mark(), st.wHour, st.wMinute);
    if (w == SL_W) {
        wsprintf(dt, L"%s %u %s %u", g_rdays[st.wDayOfWeek % 7], st.wDay,
                 g_rmonths[(st.wMonth + 11) % 12], st.wYear);
        if (lstrlen(dt) > 24)
            wsprintf(dt, L"%s %u %s %u", g_rdays[st.wDayOfWeek % 7], st.wDay,
                     g_rmonths3[(st.wMonth + 11) % 12], st.wYear);
    } else {
        wsprintf(dt, L"%s %u %s %u", g_rdays3[st.wDayOfWeek % 7], st.wDay,
                 g_rmonths3[(st.wMonth + 11) % 12], st.wYear);
    }
    ro_fix(dt);

    key[0] = g_mode; key[1] = rx; key[2] = ry; key[3] = w; key[4] = h;
    key[5] = st.wHour; key[6] = st.wMinute; key[7] = st.wDay;
    key[8] = g_frame_serial; key[9] = g_theme; key[10] = g_hasck; key[11] = g_cfull;
    if (!fast && g_wcvalid && g_wcdc && memcmp(key, g_wckey, sizeof(key)) == 0) {
        BitBlt(dc, rx, ry, w, h, g_wcdc, 0, 0, SRCCOPY);        /* nothing changed: reuse it */
        return;
    }

    if (fast) {                      /* while it is being dragged: simple shadow, follows the finger */
        text(dc, ft, RGB(0, 0, 0), tm, rx + 2, ry + 3, rx + w + 2, ry + ty + 3,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        text(dc, f_date, RGB(0, 0, 0), dt, rx + 1, ry + ty + 1, rx + w + 1, ry + dy + 1,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        tbm = make_dib16(dc, w, h, &tdc, &told, &tb);
        mbm = make_dib16(dc, w, h, &mdc, &mold, &mb);
        if (tbm && mbm) {
            const WORD *mp = (const WORD *)mb;
            WORD *tp = (WORD *)tb;
            /* the part of the picture under the clock, and the text as a mask */
            BitBlt(tdc, 0, 0, w, h, dc, rx, ry, SRCCOPY);
            box(mdc, 0, 0, w, h, RGB(0, 0, 0));
            text(mdc, ft, RGB(255, 255, 255), tm, 2, 3, w + 2, ty + 3, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            text(mdc, f_date, RGB(255, 255, 255), dt, 2, ty + 2, w + 2, dy + 2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            for (i = 0; i < w * h; i++)
                a1[i] = (BYTE)((mp[i] & 31) * 8);
            blur_h(a1, a2, w, h, 6);
            blur_v(a2, a1, w, h, 6);
            blur_h(a1, a2, w, h, 5);
            blur_v(a2, a1, w, h, 5);
            for (i = 0; i < w * h; i++) {
                int d = (a1[i] * 5) >> 1;
                WORD p = tp[i];
                int r, g, b;
                if (d > 150)
                    d = 150;
                r = (((p >> 10) & 31) * (256 - d)) >> 8;
                g = (((p >> 5) & 31) * (256 - d)) >> 8;
                b = ((p & 31) * (256 - d)) >> 8;
                tp[i] = (WORD)((r << 10) | (g << 5) | b);
            }
            BitBlt(dc, rx, ry, w, h, tdc, 0, 0, SRCCOPY);
        }
        if (mdc) { SelectObject(mdc, mold); DeleteDC(mdc); }
        if (tdc) { SelectObject(tdc, told); DeleteDC(tdc); }
        if (mbm) DeleteObject(mbm);
        if (tbm) DeleteObject(tbm);
    }
    {
        HDC fdc = NULL;
        HBITMAP fbm;
        HGDIOBJ fold = NULL;
        BYTE *fb = NULL;
        fbm = make_dib16(dc, w, h, &fdc, &fold, &fb);
        if (fbm && fb) {
            WORD *fp = (WORD *)fb;
            BitBlt(fdc, 0, 0, w, h, dc, rx, ry, SRCCOPY);
            text(fdc, ft, RGB(255, 255, 255), tm, 0, 0, w, ty, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            text(fdc, f_date, C_DATE, dt, 0, ty, w, dy, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            /* Blend crisp foreground at 75% opacity (25% frosted background transparency) */
            tbm = make_dib16(dc, w, h, &tdc, &told, &tb);
            if (tbm && tb) {
                WORD *bp = (WORD *)tb;
                BitBlt(tdc, 0, 0, w, h, dc, rx, ry, SRCCOPY);
                for (i = 0; i < w * h; i++) {
                    if (fp[i] != bp[i]) {
                        int fr = (fp[i] >> 10) & 31, fg = (fp[i] >> 5) & 31, fb2 = fp[i] & 31;
                        int br = (bp[i] >> 10) & 31, bg = (bp[i] >> 5) & 31, bb2 = bp[i] & 31;
                        int r = (fr * 3 + br) >> 2, g = (fg * 3 + bg) >> 2, b = (fb2 * 3 + bb2) >> 2;
                        bp[i] = (WORD)((r << 10) | (g << 5) | b);
                    }
                }
                BitBlt(dc, rx, ry, w, h, tdc, 0, 0, SRCCOPY);
            }
            if (tdc) { SelectObject(tdc, told); DeleteDC(tdc); }
            if (tbm) DeleteObject(tbm);
            if (fdc) { SelectObject(fdc, fold); DeleteDC(fdc); }
            DeleteObject(fbm);
            goto clock_cached;
        }
        if (fdc) { SelectObject(fdc, fold); DeleteDC(fdc); }
        if (fbm) DeleteObject(fbm);
    }
    text(dc, ft, RGB(255, 255, 255), tm, rx, ry, rx + w, ry + ty, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, f_date, C_DATE, dt, rx, ry + ty, rx + w, ry + dy, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

clock_cached:
    if (!fast) {                                    /* remember the finished widget */
        if (!g_wcbm)
            g_wcbm = make_dib16(dc, SL_W, SL_H, &g_wcdc, &g_wcold, &g_wcbits);
        if (g_wcbm) {
            BitBlt(g_wcdc, 0, 0, w, h, dc, rx, ry, SRCCOPY);
            memcpy(g_wckey, key, sizeof(key));
            g_wcvalid = TRUE;
        }
    }
}

/* ---- the seconds bar: runs round the four edges of the screen; only the few pixels around its moving end are repainted ---- */
static HBITMAP g_wkbm, g_cbbm;                  /* work picture (the ring is laid on it), clean picture under the ring: both the whole screen */
static HDC g_wkdc, g_cbdc;
static HGDIOBJ g_wkold, g_cbold;
static BYTE *g_wkbits, *g_cbbits;
static int g_rd_logged = 0;

#define RGB555(c) (((((c) & 255) >> 3) << 10) | (((((c) >> 8) & 255) >> 3) << 5) | ((((c) >> 16) & 255) >> 3))

static BOOL bar_ready(void)
{
    if (!g_wkdc)
        g_wkbm = make_dib16(g_back, SCR_W, SCR_H, &g_wkdc, &g_wkold, &g_wkbits);
    if (!g_cbdc)
        g_cbbm = make_dib16(g_back, SCR_W, SCR_H, &g_cbdc, &g_cbold, &g_cbbits);
    if (g_wkdc && g_cbdc && !sb_built)
        sb_build();                             /* the round-corner pixel list: built once, takes a few ms */
    return g_wkdc && g_cbdc;
}

/* ms into the minute, smooth: see sb_time() */
static long bar_now(void)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    return sb_time(&g_barclk, (int)st.wSecond, GetTickCount());
}

/* the picture under the ring is kept apart, so the bar can be laid on a clean copy at every frame. Only the four bands that hold the
   ring (and its round corners) are copied; the work picture gets the same, so the little rectangles that are repainted match the screen */
static void bar_save(HDC dc)
{
    static const int band[4][4] = {
        { 0, 0, SCR_W, SB_RO },                         /* top, with both corners */
        { 0, SCR_H - SB_RO, SCR_W, SB_RO },             /* bottom, with both corners */
        { 0, SB_RO, SB_RO, SCR_H - 2 * SB_RO },         /* left */
        { SCR_W - SB_RO, SB_RO, SB_RO, SCR_H - 2 * SB_RO } /* right */
    };
    int i;
    for (i = 0; i < 4; i++) {
        BitBlt(g_cbdc, band[i][0], band[i][1], band[i][2], band[i][3], dc, band[i][0], band[i][1], SRCCOPY);
        BitBlt(g_wkdc, band[i][0], band[i][1], band[i][2], band[i][3], g_cbdc, band[i][0], band[i][1], SRCCOPY);
    }
}

/* paints the part of the bar between arc positions lo and hi on dst: the bar is laid on the clean picture, then every piece
   (corner half or straight part) that changed is copied over with one small BitBlt */
static void bar_range(HDC dst, long lo, long hi, long arc256)
{
    int sg, l, t, r, b;
    if (lo < 0)
        lo = 0;
    if (hi > SB_TOTAL)
        hi = SB_TOTAL;
    if (hi <= lo)
        return;
    sb_paint((const WORD *)g_cbbits, (WORD *)g_wkbits, lo, hi, arc256, RGB555(C_ACCENT), RGB555(C_TRACK));
    for (sg = 0; sg < SB_NSEG; sg++)
        if (sb_seg_box(lo, hi, sg, &l, &t, &r, &b))
            BitBlt(dst, l, t, r - l, b - t, g_wkdc, l, t, SRCCOPY);
}

/* how fast is this device? measured once, written to the log: it tells what animation the screen can take */
static void clock_bench(void)
{
    static BOOL done = FALSE;
    DWORD t0, a, b, c;
    int i;
    HDC wdc;
    WCHAR msg[160];
    if (done || !g_wnd || !g_back || !bar_ready())
        return;
    done = TRUE;
    wdc = GetDC(g_wnd);
    if (!wdc)
        return;
    bar_save(g_back);                           /* a real clean picture under the ring for the test */
    t0 = GetTickCount();
    for (i = 0; i < 10; i++)
        BitBlt(wdc, 0, 0, SCR_W, SCR_H, g_back, 0, 0, SRCCOPY);
    a = GetTickCount() - t0;
    t0 = GetTickCount();
    for (i = 0; i < 100; i++)
        bar_range(wdc, 100 + (i & 7), 140 + (i & 7), 120L * 256L);
    b = GetTickCount() - t0;
    t0 = GetTickCount();
    for (i = 0; i < 5; i++)
        bar_range(wdc, 0, SB_TOTAL, 500L * 256L);
    c = GetTickCount() - t0;
    ReleaseDC(g_wnd, wdc);
    wsprintf(msg, L"bench: 10 full-screen blits %lu ms, 100 bar updates (40 px) %lu ms, 5 whole-ring paints %lu ms", a, b, c);
    log_line(msg);
}

/* every 5 s: the real frame rate and cost of the bar; the first 4 times go to the log (also when every frame was skipped) */
static void bar_stats(void)
{
    static int logged = 0;
    DWORD el = GetTickCount() - g_bar_t0;
    int avg10, fps;
    if (el < 5000)
        return;
    avg10 = g_bar_frames ? (int)(g_bar_cost * 10 / (DWORD)g_bar_frames) : 0;
    fps = (int)((DWORD)g_bar_frames * 1000 / el);
    if (logged < 4) {
        WCHAR msg[160];
        wsprintf(msg, L"clock: seconds bar %d frames/s (timer %d ms), %d.%d ms per frame, %d skipped", fps, g_bar_int,
                 avg10 / 10, avg10 % 10, g_bar_skip);
        log_line(msg);
        logged++;
    }
    if (avg10 >= 80 && g_bar_int < 66) {                 /* a frame takes 8 ms or more: ease off, the bar stays smooth at 15 a second */
        g_bar_int = 66;
        SetTimer(g_wnd, ID_BAR, g_bar_int, NULL);
        log_line(L"clock: seconds bar slowed to 15 frames/s (device busy)");
    }
    g_bar_frames = 0;
    g_bar_cost = 0;
    g_bar_skip = 0;
    g_bar_t0 = GetTickCount();
}

static void bar_timer(void)
{
    HDC wdc;
    long arc, lo, hi;
    DWORD t0;
    if (g_mode != M_CLOCK || !g_bar_ok)
        return;
    bar_stats();
    if (g_wd == 2 || GetForegroundWindow() != g_wnd) {  /* being dragged (the full redraw does it) or another program in front */
        g_bar_skip++;
        return;
    }
    t0 = GetTickCount();
    arc = sb_arc256(bar_now());
    if (arc != g_bar_prev) {
        wdc = GetDC(g_wnd);
        if (wdc) {
            if (g_bar_prev < 0 || arc < g_bar_prev) {   /* a new minute: the bar starts again from nothing */
                lo = 0;
                hi = SB_TOTAL;
            } else {
                lo = (g_bar_prev >> 8) - SB_BACK;
                hi = (arc >> 8) + SB_AHEAD + 1;
            }
            bar_range(wdc, lo, hi, arc);
            ReleaseDC(g_wnd, wdc);
            g_bar_prev = arc;
        }
    }
    g_bar_frames++;
    g_bar_cost += GetTickCount() - t0;
}

static void draw_clock(HDC dc)
{
    int rx, ry;
    DWORD t0 = GetTickCount();

    if (ft_wall(dc))
        ;
    else if (g_hasck)
        BitBlt(dc, 0, 0, SCR_W, SCR_H, g_ckdc, 0, 0, SRCCOPY);
    else
        draw_bg(dc);
    clock_pos(&rx, &ry);
    soft_clock(dc, rx, ry, g_wd == 2);

    if (bar_ready()) {                          /* the seconds bar, all the way round the screen */
        long arc = sb_arc256(bar_now());
        bar_save(dc);                           /* keep the clean picture under the ring for the fast updates */
        bar_range(dc, 0, SB_TOTAL, arc);
        g_bar_prev = arc;
        g_bar_ok = TRUE;
    }
    if (g_rd_logged < 3 && g_wd != 2) {         /* how long does a whole Clock screen take? (once a minute it is drawn again) */
        WCHAR msg[80];
        wsprintf(msg, L"clock: whole screen drawn in %lu ms", GetTickCount() - t0);
        log_line(msg);
        g_rd_logged++;
    }
}

/* ============================================================================================
 * SECTION 28 - PHOTO FRAME, PC SCREEN, SET TIME SCREEN AND THE MAIN render()
 * What it does : Draws the photo frame, the PC (Display) screen, the Set Time screen and chooses
 *               what render() paints.
 * Main parts   : draw_frame, blit_image, draw_pc, pm_button, draw_settime, render
 ============================================================================================= */

static void draw_frame(HDC dc)
{
    if (g_cfull && g_img && g_imgdc) {
        BitBlt(dc, 0, 0, SCR_W, SCR_H, g_imgdc, 0, 0, SRCCOPY);
    } else {
        if (!ft_plain(dc) && !ft_wall(dc))
            draw_bg(dc);
        icon_photo(dc, SCR_W / 2, 70, g_cbot[0]);
        text(dc, f_med, C_TEXT, L"No pictures found", 0, 100, SCR_W, 124, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"Put .bmp pictures in", 0, 130, SCR_W, 148, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_ACCENT, L"\\Storage Card\\Frame", 0, 148, SCR_W, 166, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"Tap the top-left corner to go back", 0, 190, SCR_W, 208, DT_CENTER | DT_SINGLELINE);
    }
    if (g_showclock) {
        int rx, ry;
        clock_pos(&rx, &ry);
        soft_clock(dc, rx, ry, g_wd == 2);
    }
}

static void blit_image(HDC dc)
{
    if (g_iw == SCR_W && g_ih == SCR_H) {
        BitBlt(dc, 0, 0, SCR_W, SCR_H, g_imgdc, 0, 0, SRCCOPY);
    } else {
        int dw, dh;
        if (g_iw * SCR_H > g_ih * SCR_W) {
            dw = SCR_W;
            dh = g_ih * SCR_W / g_iw;
        } else {
            dh = SCR_H;
            dw = g_iw * SCR_H / g_ih;
        }
        StretchBlt(dc, (SCR_W - dw) / 2, (SCR_H - dh) / 2, dw, dh,
                   g_imgdc, 0, 0, g_iw, g_ih, SRCCOPY);
    }
}

static void draw_pc(HDC dc)
{
    if (g_gotframe && g_img && g_imgdc) {
        box(dc, 0, 0, SCR_W, SCR_H, RGB(0, 0, 0));
        blit_image(dc);
        if (g_nosig) {
            rrect(dc, SCR_W - 104, 6, SCR_W - 6, 30, 10, RGB(0, 0, 0), NONE);
            text(dc, f_small, C_ACCENT, L"no signal", SCR_W - 104, 6, SCR_W - 6, 30,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    } else {
        draw_bg(dc);
        icon_monitor(dc, SCR_W / 2, 66, g_cbot[0], C_DATE);
        text(dc, f_med, C_TEXT, L"Waiting for your PC...", 0, 98, SCR_W, 122, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"Plug in the USB cable, then run", 0, 128, SCR_W, 146, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_ACCENT, L"c710_display.py on your PC", 0, 146, SCR_W, 164, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"Tap the top-left corner to go back", 0, 190, SCR_W, 208, DT_CENTER | DT_SINGLELINE);
    }
}

static void pm_button(HDC dc, int x0, int y0, int plus, BOOL tall)
{
    int cx = x0 + 26, cy = y0 + 25;
    COLORREF w = RGB(255, 255, 255);
    (void)tall;
    grad_rrect(dc, x0, y0, x0 + 52, y0 + 50, g_ctop[0], g_cbot[0]);
    seg(dc, cx - 9, cy, cx + 9, cy, w, 3);
    if (plus)
        seg(dc, cx, cy - 9, cx, cy + 9, w, 3);
}

static void draw_settime(HDC dc)
{
    static const WCHAR *lab[5] = { L"Day", L"Month", L"Year", L"Hour", L"Min" };
    int i;
    WCHAR t[16];

    draw_bg(dc);
    draw_topbar(dc, L"Set date and time");
    for (i = 0; i < 5; i++) {
        int x0 = 20 + i * 56;
        text(dc, f_small, C_DIM, lab[i], x0, 30, x0 + 52, 44, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        pm_button(dc, x0, 44, 1, TRUE);
        rrect(dc, x0, 98, x0 + 52, 142, 6, C_DARK, C_EDGE);
        if (i == 2)
            wsprintf(t, L"%04d", g_f[i]);
        else
            wsprintf(t, L"%02d", g_f[i]);
        text(dc, f_date, C_TEXT, t, x0, 98, x0 + 52, 142, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        pm_button(dc, x0, 146, 0, TRUE);
    }
    grad_rrect(dc, 20, 202, 150, 234, g_ctop[0], g_cbot[0]);
    shadowed(dc, f_med, C_TEXT, L"Save", 20, 202, 150, 234, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    grad_rrect(dc, 170, 202, 300, 234, g_ctop[4], g_cbot[4]);
    shadowed(dc, f_med, C_TEXT, L"Cancel", 170, 202, 300, 234, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void render(HDC dc)
{
    g_ld_vis = FALSE;                           /* the top bar sets it again when it is drawn */
    switch (g_mode) {
    case M_CLOCK:   draw_clock(dc); break;
    case M_FRAME:   draw_frame(dc); break;
    case M_SETTIME: draw_settime(dc); break;
    case M_PC:      draw_pc(dc); break;
    case M_VIDEO:   draw_video(dc); break;
    case M_KEYS:    draw_keys(dc); break;
    case M_THEME:   draw_theme(dc); break;
    case M_SETTING: draw_setting(dc); break;
    default:        draw_menu(dc); break;
    }
    if (g_toast[0] && GetTickCount() < g_toast_until)
        draw_toast(dc);
}

