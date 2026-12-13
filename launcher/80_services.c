/* ============================================================================================
 * SECTION 29 - UPDATING THE LAUNCHER FROM THE PC
 * What it does : C710auto.new on the card is swapped in by a temporary copy of the launcher.
 * Main parts   : exe_dir, check_update, do_swap
 ============================================================================================= */

/* ---- input ---- */
/* ---- update the launcher from the PC over the USB cable ----
   The PC puts the new program on the card as C710auto.new. The launcher then starts a copy of
   itself from \Temp, which swaps the files once the launcher has closed and starts the new one. */
static void exe_dir(WCHAR *dir)
{
    int n;
    lstrcpyn(dir, g_exepath, 130);
    n = lstrlen(dir);
    while (n > 0 && dir[n - 1] != L'\\')
        n--;
    if (n > 0)
        n--;
    dir[n] = 0;
}

static void check_update(void)
{
    WCHAR dir[130], neu[150], helper[40], arg[170];
    PROCESS_INFORMATION pi;
    HANDLE h;
    DWORD size, got = 0;
    BYTE mz[2];

    if (!g_exepath[0])
        return;
    exe_dir(dir);
    wsprintf(neu, L"%s\\C710auto.new", dir);
    if (!file_exists(neu))
        return;
    h = CreateFile(neu, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                   FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    size = GetFileSize(h, NULL);
    if (!ReadFile(h, mz, 2, &got, NULL))
        got = 0;
    CloseHandle(h);
    if (size < 30000 || size > 4000000 || got != 2 || mz[0] != 'M' || mz[1] != 'Z') {
        log_line(L"update: ignoring a bad C710auto.new");
        DeleteFile(neu);
        return;
    }
    g_updating = TRUE;                          /* from here on there are no retries */
    toast(L"Updating the launcher...");
    log_line(L"update: found C710auto.new, restarting into it");
    lstrcpy(helper, L"\\Temp\\c710swap.exe");
    DeleteFile(helper);
    if (!CopyFile(g_exepath, helper, FALSE)) {
        log_line(L"update: could not copy the launcher to \\Temp");
        return;
    }
    wsprintf(arg, L"/swap %s", dir);
    if (CreateProcess(helper, arg, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        DestroyWindow(g_wnd);
    } else {
        log_line(L"update: could not start the helper");
    }
}

/* runs as the helper copy: waits for the launcher to close, swaps the files, starts the new one */
static int do_swap(const WCHAR *dir_in)
{
    WCHAR dir[130], exe[150], neu[150], old[150];
    PROCESS_INFORMATION pi;
    int i;

    lstrcpyn(dir, dir_in, 130);

    wsprintf(exe, L"%s\\C710auto.exe", dir);
    wsprintf(neu, L"%s\\C710auto.new", dir);
    wsprintf(old, L"%s\\C710auto.old", dir);
    for (i = 0; i < 24; i++) {
        Sleep(500);
        DeleteFile(old);
        if (MoveFile(exe, old))
            break;
    }
    if (i == 24) {
        log_line(L"update: could not free C710auto.exe, keeping the old launcher");
    } else if (!MoveFile(neu, exe)) {
        MoveFile(old, exe);
        log_line(L"update: could not install the new file, restored the old launcher");
    } else {
        log_line(L"update: new launcher installed (the old one is C710auto.old)");
    }
    if (CreateProcess(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return 0;
}

/* ============================================================================================
 * SECTION 30 - TOUCH INPUT
 * What it does : on_down / on_move / on_up and the taps of every screen (home widgets, tiles,
 *               themes list, settings, clock...).
 * Main parts   : on_widget, on_move, on_down, request_weather, home_tap, on_up, put_le32,
 *               put_le16
 ============================================================================================= */

static BOOL on_widget(int x, int y)
{
    int rx, ry, w, h;
    if (!(g_mode == M_CLOCK || (g_mode == M_FRAME && g_showclock)))
        return FALSE;
    clock_pos(&rx, &ry);
    clock_size(&w, &h);
    return (x >= rx && x < rx + w && y >= ry && y < ry + h) ? TRUE : FALSE;
}

static void on_move(int x, int y)
{
    int w, h, nx, ny;
    if (g_wd == 0)
        return;
    if (g_wd == 1 && (iabs(x - g_wd_sx) > 8 || iabs(y - g_wd_sy) > 8))
        g_wd = 2;
    if (g_wd == 2) {
        clock_size(&w, &h);
        nx = g_wd_ox + (x - g_wd_sx);
        ny = g_wd_oy + (y - g_wd_sy);
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
        if (nx > SCR_W - w) nx = SCR_W - w;
        if (ny > SCR_H - h) ny = SCR_H - h;
        if (g_mode == M_FRAME) {
            g_fclk_x = nx;
            g_fclk_y = ny;
        } else {
            g_clk_x = nx;
            g_clk_y = ny;
        }
        redraw();
    }
}

static void on_down(int x, int y)
{
    int field, dir;
    g_wd = 0;
    if (on_widget(x, y)) {
        int rx, ry;
        clock_pos(&rx, &ry);
        g_wd = 1;
        g_wd_sx = x;
        g_wd_sy = y;
        g_wd_ox = rx;
        g_wd_oy = ry;
    }
    g_downx = x;
    g_downy = y;
    if (g_mode == M_MENU) {
        g_pressed = tile_at(x, y);
        if (g_pressed >= 0)
            snd_play(0);
        redraw();
    } else if (g_mode == M_SETTING) {
        tap_setting(x, y);
    } else if (g_mode == M_THEME) {
        g_thpress = theme_row_at(x, y);
        redraw();
    } else if (g_mode == M_VIDEO) {
        g_vpress = video_row_at(x, y);
        redraw();
    } else if (g_mode == M_SETTIME) {
        if (st_button(x, y, &field, &dir)) {
            g_rep_field = field;
            g_rep_dir = dir;
            st_step(field, dir);
            SetTimer(g_wnd, ID_REPEAT, 150, NULL);
            redraw();
        }
    }
}

/* ---- tap a Home card to refresh it ---- */
static void request_weather(void)
{
    write_ascii(L"\\Temp\\c710want.txt", "1\n");          /* c710_sync.py looks for this file */
    g_wx_wait = TRUE;
    g_wx_wait_until = GetTickCount() + 9000;
    toast(L"Asking the PC for fresh weather...");
}

static void home_tap(int x, int y)
{
    int colw = (SCR_W - GAP * (COLS + 1)) / COLS;
    int rowh = (SCR_H - BAR_H - FOOT_H - GAP * (ROWS + 1)) / ROWS;
    int y0 = BAR_H + GAP, y1 = y0 + rowh + GAP;
    WCHAR m[48];

    if (y >= y0 && y < y0 + rowh) {
        if (x >= GAP + 172)
            request_weather();                  /* the weather comes from the PC */
        else
            redraw();                           /* the clock card needs nothing */
        return;
    }
    if (y < y1 || y >= y1 + rowh)
        return;
    refresh_stats(TRUE);                        /* battery, SD card and memory: read them again right now */
    g_stat_tick = GetTickCount();
    if (x < GAP + colw + GAP / 2) {
        if (g_batt_pct >= 0)
        {
            wsprintf(m, L"Battery %d", g_batt_pct);
            lstrcat(m, L"% (the Mio reports 25% steps)");
        }
        else
            lstrcpy(m, L"The Mio does not report the battery");
    } else if (x < GAP + 2 * colw + GAP * 3 / 2) {
        wsprintf(m, L"SD card: %d MB free of %d MB", g_sd_free, g_sd_tot);
    } else {
        wsprintf(m, L"Memory: %d of %d MB in use", g_mem_used, g_mem_tot);
    }
    toast(m);
}

static void on_up(int x, int y)
{
    int dx = x - g_downx, dy = y - g_downy;

    if (g_wd == 2) {                            /* the clock was dragged: remember where it is */
        g_wd = 0;
        save_clock_pos();
        redraw();
        return;
    }
    g_wd = 0;

    if (g_mode == M_MENU) {
        int t = tile_at(x, y);
        int hit = g_pressed;
        g_pressed = -1;
        if (iabs(dx) >= 50 && iabs(dx) > 2 * iabs(dy)) {
            if (car_active())
                car_step(dx < 0 ? 1 : -1);
            else
                change_page(dx < 0 ? 1 : -1);
        } else if (g_wpage && g_page == 0 && iabs(dx) < 20 && iabs(dy) < 20 && y < SCR_H - 30) {
            home_tap(x, y);
        } else if (car_active()) {
            int k = car_hit(x, y);
            if (k == 0 && hit == g_car)
                do_tile(g_car);
            else if (k == -1 || k == 1)
                car_step(k);
        } else if (t >= 0 && t == hit) {
            do_tile(t);
        } else if (y >= SCR_H - 30 && total_pages() > 1) {
            if (x < 100)
                change_page(-1);
            else if (x >= 220)
                change_page(1);
        }
        redraw();
    } else if (g_mode == M_CLOCK) {
        set_mode(M_MENU);
    } else if (g_mode == M_PC) {
        if (x < 60 && y < 60)
            set_mode(M_MENU);
    } else if (g_mode == M_FRAME) {
        if (x < 60 && y < 60) {
            set_mode(M_MENU);
        } else if (iabs(dx) >= 50 && iabs(dx) > 2 * iabs(dy)) {
            show_frame(dx < 0 ? 1 : -1);
            reset_slide();
            redraw();
        } else if (x < SCR_W / 3) {
            show_frame(-1);
            reset_slide();
            redraw();
        } else if (x >= 2 * SCR_W / 3) {
            show_frame(1);
            reset_slide();
            redraw();
        } else {
            g_showclock = !g_showclock;
            redraw();
        }
    } else if (g_mode == M_THEME) {
        int row = theme_row_at(x, y), hit = g_thpress;
        g_thpress = -1;
        if (row >= 0 && row == hit) {
            apply_theme(row);
            save_theme();
            toast(g_themes[row].name);
            snd_play(3);
        } else if (y >= 212 && x < 100) {
            set_mode(M_MENU);
        } else if (y >= 212 && x >= 204 && g_nthemes > TH_PER) {
            g_thpage = (g_thpage + 1) % ((g_nthemes + TH_PER - 1) / TH_PER);
        }
        redraw();
    } else if (g_mode == M_KEYS) {
        if (y >= 212) {
            if (x < 100) {
                set_mode(M_MENU);
            } else if (x < 208) {
                g_learning = TRUE;
                khist_add(L"waiting for a button...");
            } else {
                g_homekey = 0;
                g_learning = FALSE;
                DeleteFile(L"\\Storage Card\\launcher_key.txt");
                toast(L"Home key cleared");
            }
        }
        redraw();
    } else if (g_mode == M_VIDEO) {
        int row = video_row_at(x, y), hit = g_vpress;
        g_vpress = -1;
        if (iabs(dy) >= 40 && iabs(dy) > 2 * iabs(dx)) {
            video_scroll(dy < 0 ? VROWS : -VROWS);
        } else if (row >= 0 && row == hit) {
            launch_video(row);
        } else if (y >= 212) {
            if (x < 100)
                set_mode(M_MENU);
            else if (x < 208)
                video_scroll(-VROWS);
            else
                video_scroll(VROWS);
        }
        redraw();
    } else if (g_mode == M_SETTIME) {
        KillTimer(g_wnd, ID_REPEAT);
        if (y >= 202 && y < 234) {
            if (x >= 20 && x < 150) {
                st_save();
                set_mode(M_MENU);
            } else if (x >= 170 && x < 300) {
                set_mode(M_MENU);
            }
        }
    }
}

/* ---- screen mirror: the PC (c710_mirror.py) asks for a picture of the screen, we write it as a BMP ---- */
#define MIRROR_REQ  L"\\Temp\\c710cap.req"
#define MIRROR_TMP  L"\\Temp\\c710screen.new"
#define MIRROR_BMP  L"\\Temp\\c710screen.bmp"
static DWORD g_mirror_until = 0;
static HBITMAP make_dib16(HDC like, int w, int h, HDC *pdc, HGDIOBJ *pold, BYTE **pbits);

/* byte by byte: this ARM chip cannot store a 32-bit number at an address that is not a multiple of 4 */
static void put_le32(BYTE *p, DWORD v)
{
    p[0] = (BYTE)v;
    p[1] = (BYTE)(v >> 8);
    p[2] = (BYTE)(v >> 16);
    p[3] = (BYTE)(v >> 24);
}

static void put_le16(BYTE *p, WORD v)
{
    p[0] = (BYTE)v;
    p[1] = (BYTE)(v >> 8);
}

/* ============================================================================================
 * SECTION 31 - SCREENSHOT AND MIRROR REQUEST
 * What it does : Saves the screen as a BMP (C710_screen_*.bmp) and answers the PC's
 *               mirror/screenshot request.
 * Main parts   : capture_screen_bmp, check_mirror_req
 ============================================================================================= */

static BOOL capture_screen_bmp(const WCHAR *tmp_path, const WCHAR *final_path)
{
    HDC sdc = GetDC(NULL), mdc = NULL;
    HBITMAP bm;
    HGDIOBJ old = NULL;
    BYTE *bits = NULL;
    BYTE hdr[54];
    HANDLE hf;
    DWORD w1_bytes = 0, w2_bytes = 0;
    DWORD img_sz = (DWORD)SCR_W * 2 * SCR_H;
    BOOL ok = FALSE;

    if (!sdc)
        return FALSE;
    bm = make_dib16(sdc, SCR_W, SCR_H, &mdc, &old, &bits);
    if (!bm || !bits) {
        if (mdc)
            DeleteDC(mdc);
        ReleaseDC(NULL, sdc);
        return FALSE;
    }
    BitBlt(mdc, 0, 0, SCR_W, SCR_H, sdc, 0, 0, SRCCOPY);
    ReleaseDC(NULL, sdc);

    memset(hdr, 0, sizeof(hdr));                /* 16 bit, no compression (5-5-5), rows bottom-up like the DIB */
    hdr[0] = 'B';
    hdr[1] = 'M';
    put_le32(hdr + 2, sizeof(hdr) + img_sz);
    put_le32(hdr + 10, sizeof(hdr));
    put_le32(hdr + 14, 40);
    put_le32(hdr + 18, SCR_W);
    put_le32(hdr + 22, SCR_H);
    put_le16(hdr + 26, 1);
    put_le16(hdr + 28, 16);
    put_le32(hdr + 34, img_sz);

    DeleteFile(tmp_path);
    hf = CreateFile(tmp_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf != INVALID_HANDLE_VALUE) {
        BOOL w1 = WriteFile(hf, hdr, sizeof(hdr), &w1_bytes, NULL);
        BOOL w2 = WriteFile(hf, bits, img_sz, &w2_bytes, NULL);
        CloseHandle(hf);
        if (w1 && w2 && w1_bytes == sizeof(hdr) && w2_bytes == img_sz) {
            DeleteFile(final_path);
            if (MoveFile(tmp_path, final_path)) {
                ok = TRUE;
            } else if (CopyFile(tmp_path, final_path, FALSE)) {
                DeleteFile(tmp_path);
                ok = TRUE;
            } else {
                DeleteFile(tmp_path);
            }
        } else {
            DeleteFile(tmp_path);
        }
    }
    SelectObject(mdc, old);
    DeleteObject(bm);
    DeleteDC(mdc);
    return ok;
}

/* checked every second, and every 80 ms for 8 seconds after the last request, so the mirror feels live */
static void check_mirror_req(void)
{
    static BOOL logged_err = FALSE;
    if (GetFileAttributes(MIRROR_REQ) != 0xFFFFFFFF) {
        BOOL ok = capture_screen_bmp(MIRROR_TMP, MIRROR_BMP);
        pc_seen();
        DeleteFile(MIRROR_REQ);                 /* the PC waits for this to disappear, then reads the picture */
        if (!ok && !logged_err) {
            logged_err = TRUE;
            log_line(L"mirror: capturing the screen failed");
        }
        if (!g_mirror_until)
            SetTimer(g_wnd, ID_MIRROR, 80, NULL);
        g_mirror_until = GetTickCount() + 8000;
    } else if (g_mirror_until && GetTickCount() > g_mirror_until) {
        KillTimer(g_wnd, ID_MIRROR);
        g_mirror_until = 0;
    }
}

/* ============================================================================================
 * SECTION 32 - INFORMATION FROM THE PC: CLOCK, WEATHER, BATTERY
 * What it does : Reads the PC sync text (key=value), sets the clock, weather and the rest
 *               (apply_info), remembers time across resets.
 * Main parts   : kv_find, kv_int, app_num, save_time, restore_time, sync_clock, apply_info
 ============================================================================================= */

/* ---- the clock: what the PC says, and what we remember across a reset ---- */
static BOOL kv_find(const char *b, const char *key, const char **val)
{
    size_t kl = strlen(key);
    const char *p = b;
    while (*p) {
        if ((p == b || p[-1] == '\n') && strncmp(p, key, kl) == 0 && p[kl] == '=') {
            *val = p + kl + 1;
            return TRUE;
        }
        while (*p && *p != '\n')
            p++;
        if (*p)
            p++;
    }
    return FALSE;
}

static BOOL kv_int(const char *b, const char *key, int *out)
{
    const char *v = NULL;
    if (!kv_find(b, key, &v))
        return FALSE;
    *out = atoi(v);
    return TRUE;
}

static void app_num(char *b, int v)
{
    char t[16];
    num_to_ascii(v, t);
    strcat(b, t);
    strcat(b, " ");
}

static void save_time(void)
{
    SYSTEMTIME st;
    char b[80];
    GetLocalTime(&st);
    if (st.wYear < 2024)
        return;
    b[0] = 0;
    app_num(b, st.wYear);
    app_num(b, st.wMonth);
    app_num(b, st.wDay);
    app_num(b, st.wHour);
    app_num(b, st.wMinute);
    write_ascii(L"\\Storage Card\\launcher_time.txt", b);
}

/* the C710 forgets the time when it is switched off: start from the last time we saw */
static void restore_time(void)
{
    SYSTEMTIME st, nw;
    char b[80];
    int y = 0, mo = 0, d = 0, h = 0, mi = 0;
    const char *p;

    GetLocalTime(&st);
    if (st.wYear >= 2024) {
        g_timesrc = 3;
        return;
    }
    if (read_ascii(L"\\Storage Card\\launcher_time.txt", b, sizeof(b)) <= 0)
        return;
    p = ascii_int(b, &y);
    p = ascii_int(p, &mo);
    p = ascii_int(p, &d);
    p = ascii_int(p, &h);
    p = ascii_int(p, &mi);
    (void)p;
    if (y < 2024 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59)
        return;
    memset(&nw, 0, sizeof(nw));
    nw.wYear = (WORD)y;
    nw.wMonth = (WORD)mo;
    nw.wDay = (WORD)d;
    nw.wHour = (WORD)h;
    nw.wMinute = (WORD)mi;
    SetLocalTime(&nw);
    g_timesrc = 1;
    g_wcvalid = FALSE;
    log_line(L"time: the clock had been reset, restored the last saved time (approximate)");
}

static void sync_clock(int y, int mo, int d, int h, int mi, int s)
{
    SYSTEMTIME cur, nw;
    FILETIME fc, fn;
    ULARGE_INTEGER uc, un;
    long long diff;

    if (y < 2024 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59)
        return;
    GetLocalTime(&cur);
    memset(&nw, 0, sizeof(nw));
    nw.wYear = (WORD)y;
    nw.wMonth = (WORD)mo;
    nw.wDay = (WORD)d;
    nw.wHour = (WORD)h;
    nw.wMinute = (WORD)mi;
    nw.wSecond = (WORD)s;
    if (!SystemTimeToFileTime(&cur, &fc) || !SystemTimeToFileTime(&nw, &fn))
        return;
    uc.LowPart = fc.dwLowDateTime;
    uc.HighPart = fc.dwHighDateTime;
    un.LowPart = fn.dwLowDateTime;
    un.HighPart = fn.dwHighDateTime;
    diff = ((long long)un.QuadPart - (long long)uc.QuadPart) / 10000000LL;
    if (diff < 0)
        diff = -diff;
    if (g_timesrc == 2 && diff <= 3)
        return;                                 /* already right: do not jiggle the seconds */
    SetLocalTime(&nw);
    g_timesrc = 2;
    g_wcvalid = FALSE;
    save_time();
    log_line(diff > 3 ? L"time: clock set from the PC" : L"time: clock confirmed by the PC");
    if (diff > 3) {                             /* it really changed: say so, with the notification sound */
        toast(L"Clock set from the PC");
        snd_play(2);
    }
    redraw();
}

/* the PC (c710_sync.py) drops a small file with its time and the weather; we read it and delete it */
static void apply_info(void)
{
    char b[512];
    int n, y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, ok = 0;

    if (GetFileAttributes(PC_INFO) == 0xFFFFFFFF)
        return;
    n = read_ascii(PC_INFO, b, sizeof(b));
    DeleteFile(PC_INFO);
    pc_seen();
    if (n <= 0)
        return;
    if (kv_int(b, "y", &y) && kv_int(b, "mo", &mo) && kv_int(b, "d", &d) &&
        kv_int(b, "h", &h) && kv_int(b, "mi", &mi) && kv_int(b, "s", &s))
        sync_clock(y, mo, d, h, mi, s);
    if (kv_int(b, "wx", &ok) && ok &&
        kv_int(b, "temp", &g_wx_temp) && kv_int(b, "feel", &g_wx_feel) &&
        kv_int(b, "code", &g_wx_code) && kv_int(b, "day", &g_wx_day)) {
        if (!kv_int(b, "hi", &g_wx_hi))
            g_wx_hi = g_wx_temp;
        if (!kv_int(b, "lo", &g_wx_lo))
            g_wx_lo = g_wx_temp;
        g_wx_ok = TRUE;
        g_wx_tick = GetTickCount();
        if (g_wx_wait) {
            g_wx_wait = FALSE;
            toast(L"Weather updated");
            snd_play(2);
        }
        redraw();
    }
}

