/* ============================================================================================
 * SECTION 33 - TIMERS
 * What it does : The timer handler: clock tick, bar timer, slideshow, key timer, sync polling.
 * Main parts   : on_timer
 ============================================================================================= */

static void on_timer(UINT id)
{
    if (id == ID_REPEAT) {
        st_step(g_rep_field, g_rep_dir);
        redraw();
    } else if (id == ID_POLL) {
        check_mirror_req();
        if (GetFileAttributes(PC_FRAME) != 0xFFFFFFFF) {
            if (apply_patch(PC_FRAME)) {
                pc_seen();
                if (g_cfull)
                    g_gotframe = TRUE;
                if (g_nosig)
                    log_line(L"pc: pictures resumed");
                g_nosig = FALSE;
                g_lastframe = GetTickCount();
            }
            DeleteFile(PC_FRAME);           /* tells the PC it can send the next one */
            redraw();
        } else if (g_gotframe && !g_nosig && GetTickCount() - g_lastframe > 12000) {
            g_nosig = TRUE;
            log_line(L"pc: no pictures for 12 s");
            redraw();
        }
    } else if (id == ID_SLIDE) {
        if (g_mode == M_FRAME && g_nfiles > 1 && g_wd == 0) {
            show_frame(1);
            redraw();
        }
    } else if (id == ID_KEY) {
        check_mirror_req();
        on_key_timer();
    } else if (id == ID_TICK) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        g_tickn++;
        apply_info();                           /* time and weather from the PC, when it sent some */
        pc_link_poll();                         /* is the PC there? the dot in the top bar shows it */
        link_dot_tick();
        check_mirror_req();
        if (g_wx_wait && GetTickCount() > g_wx_wait_until) {
            g_wx_wait = FALSE;
            toast(L"The PC did not answer");
        }
        if (g_tickn % 600 == 0)
            save_time();                        /* so a reset starts from a recent time */
        if (g_toast[0] && GetTickCount() < g_toast_until) {
        InvalidateRect(g_wnd, NULL, FALSE);
    }
    if (g_toast[0] && GetTickCount() >= g_toast_until) {
            g_toast[0] = 0;
            redraw();
        }
        if (keeps_awake(g_mode) && g_tickn % 5 == 0) {
            pm_activity(TRUE);                            /* screen and USB link stay on */
            if (g_tickn % 20 == 0)
                signal_evt(L"EVENT_APP_DISABLE_SUSPEND");
        }
        if (!g_updating && !g_child_active && g_tickn % 3 == 0)
            check_update();
        if (g_child_active) {
            if (GetForegroundWindow() == g_wnd && GetTickCount() - g_child_tick > 6000) {
                if (g_home)
                    ShowWindow(g_home, SW_HIDE);          /* back on the launcher by itself */
                g_child_active = FALSE;
                update_key_timer();
            } else if (g_home && g_homebtn_on) {
                SetWindowPos(g_home, HWND_TOPMOST, g_home_x, g_home_y, 0, 0,
                             SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            }
        } else if (g_rekill > 0) {
            g_rekill--;
            kill_apps();
            SetForegroundWindow(g_wnd);
        }
        /* keep the USB link to the PC alive while the PC screen is showing */
        if (g_mode == M_PC && g_tickn % 3 == 0) {
            BOOL up = sync_running();
            if (up != g_sync_up) {
                g_sync_up = up;
                log_line(up ? L"pc: repllog.exe is running" : L"pc: repllog.exe is NOT running");
            }
            if (!up) {
                sync_start();
            } else if (g_gotframe && g_nosig && GetTickCount() - g_lastframe > 25000 &&
                       GetTickCount() - g_lastrestart > 25000) {
                log_line(L"pc: no pictures for 25 s, restarting ActiveSync");
                sync_kill();
                Sleep(600);
                sync_start();
                g_lastrestart = GetTickCount();
            }
        }
        if (g_mode == M_CLOCK) {
            if ((int)st.wMinute != g_lastmin)
                redraw();                   /* the bar has its own timer; the figures change once a minute */
        } else if (g_mode != M_SETTIME && (int)st.wMinute != g_lastmin) {
            redraw();                       /* only when the minute changes */
        }
        g_lastmin = (int)st.wMinute;
    } else if (id == ID_MIRROR) {
        check_mirror_req();
    } else if (id == ID_BAR) {
        bar_timer();
    }
}

/* ============================================================================================
 * SECTION 34 - WINDOW PROCEDURE
 * What it does : Receives every Windows message and sends it to the right section.
 * Main parts   : WndProc
 ============================================================================================= */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (g_back) {
            render(g_back);
            BitBlt(dc, 0, 0, SCR_W, SCR_H, g_back, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        on_down((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_LBUTTONUP:
        on_up((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_MOUSEMOVE:
        on_move((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_mode == M_KEYS)
            key_msg((int)wp, (int)((lp >> 16) & 0xFF));
        return 0;
    case WM_TIMER:
        on_timer((UINT)wp);
        return 0;
    case WM_DESTROY:
        if (keeps_awake(g_mode))
            signal_evt(L"EVENT_APP_ENABLE_SUSPEND");
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

/* ============================================================================================
 * SECTION 35 - FONT SETUP AND PICTURE FILE ASSOCIATIONS
 * What it does : Checks Tahoma / Courier New Romanian glyphs, creates the fonts, registers .bmp
 *               for the viewer.
 * Main parts   : face_exists, glyph_ok, setup_fonts_ro, bmp_reg_default, register_bmp
 ============================================================================================= */

/* ---- fonts: which families this Windows CE really has, and does the font have the Romanian letters? ---- */
static BOOL face_exists(HDC dc, const WCHAR *face)
{
    HFONT f = mkfont_ex(16, 0, 0, face), old;
    WCHAR got[48];
    BOOL ok;
    if (!f)
        return FALSE;
    old = (HFONT)SelectObject(dc, f);
    got[0] = 0;
    GetTextFace(dc, 48, got);
    ok = (lstrcmpi(got, face) == 0);
    SelectObject(dc, old);
    DeleteObject(f);
    return ok;
}

/* draws the letter next to one that cannot exist: if the pictures are the same the font has no such letter */
static BOOL glyph_ok(WCHAR ch)
{
    HDC sdc = GetDC(g_wnd), a = NULL, b = NULL;
    HGDIOBJ ao = NULL, bo = NULL;
    BYTE *pa = NULL, *pb = NULL;
    HBITMAP ba, bb;
    WCHAR s[2];
    BOOL ok = TRUE;

    ba = make_dib16(sdc, 24, 24, &a, &ao, &pa);
    bb = make_dib16(sdc, 24, 24, &b, &bo, &pb);
    if (ba && bb && pa && pb) {
        box(a, 0, 0, 24, 24, RGB(0, 0, 0));
        box(b, 0, 0, 24, 24, RGB(0, 0, 0));
        s[1] = 0;
        s[0] = ch;
        text(a, f_med, RGB(255, 255, 255), s, 0, 0, 24, 24, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        s[0] = 0xE000;
        text(b, f_med, RGB(255, 255, 255), s, 0, 0, 24, 24, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        ok = memcmp(pa, pb, 24 * 24 * 2) != 0;
    }
    if (a) { SelectObject(a, ao); DeleteDC(a); }
    if (b) { SelectObject(b, bo); DeleteDC(b); }
    if (ba) DeleteObject(ba);
    if (bb) DeleteObject(bb);
    ReleaseDC(g_wnd, sdc);
    return ok;
}

static void setup_fonts_ro(void)
{
    static const WCHAR *serif[] = { L"Georgia", L"Palatino Linotype", L"Times New Roman", L"Book Antiqua", L"Garamond", NULL };
    static const WCHAR *probe[] = { L"Tahoma", L"Verdana", L"Arial", L"Courier New", L"Segoe UI", L"Frutiger Linotype",
                                    L"Trebuchet MS", L"Georgia", L"Times New Roman", L"Palatino Linotype", NULL };
    HDC sdc = GetDC(g_wnd);
    WCHAR msg[96];
    int i;

    f_tiny = mkfont(11, 0);
    for (i = 0; probe[i]; i++) {
        if (face_exists(sdc, probe[i])) {
            wsprintf(msg, L"font: %s is installed", probe[i]);
            log_line(msg);
        }
    }
    f_serif = NULL;
    for (i = 0; serif[i] && !f_serif; i++) {
        if (face_exists(sdc, serif[i])) {
            f_serif = mkfont_ex(22, 0, 1, serif[i]);
            f_serif_s = mkfont_ex(15, 0, 1, serif[i]);
            wsprintf(msg, L"font: Rose gold titles use %s italic", serif[i]);
            log_line(msg);
        }
    }
    if (!f_serif) {
        f_serif = mkfont_ex(22, 0, 1, L"Tahoma");
        f_serif_s = mkfont_ex(15, 0, 1, L"Tahoma");
        log_line(L"font: no serif family found, Rose gold titles use Tahoma italic");
    }
    ReleaseDC(g_wnd, sdc);

    g_ro_a = glyph_ok(0x0103);
    g_ro_s = glyph_ok(0x015F);
    g_ro_t = glyph_ok(0x0163);
    wsprintf(msg, L"font: Romanian letters a-breve=%d s-cedilla=%d t-cedilla=%d (0 = shown without the mark)",
             g_ro_a ? 1 : 0, g_ro_s ? 1 : 0, g_ro_t ? 1 : 0);
    log_line(msg);
}

/* ---- picture viewer: make .bmp files open in C710view.exe ---- */
static BOOL bmp_reg_default(const WCHAR *key, const WCHAR *val)
{
    HKEY k;
    DWORD d;
    LONG r;
    if (RegCreateKeyEx(HKEY_CLASSES_ROOT, key, 0, NULL, 0, 0, NULL, &k, &d) != ERROR_SUCCESS)
        return FALSE;
    r = RegSetValueEx(k, NULL, 0, REG_SZ, (const BYTE *)val, (DWORD)((lstrlen(val) + 1) * sizeof(WCHAR)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void register_bmp(void)
{
    WCHAR exe[100], cmd[140], ico[110];
    BOOL ok;

    if (!find_prog(L"C710view.exe", exe)) {
        log_line(L"viewer: C710view.exe not found (put it on the SD card or in My Flash Disk), .bmp association left alone");
        return;
    }
    lstrcpy(cmd, L"\"");
    lstrcat(cmd, exe);
    lstrcat(cmd, L"\" \"%1\"");
    lstrcpy(ico, exe);
    lstrcat(ico, L",0");
    ok = bmp_reg_default(L".bmp", L"C710bmp");
    ok = bmp_reg_default(L"C710bmp", L"Bitmap image") && ok;
    ok = bmp_reg_default(L"C710bmp\\DefaultIcon", ico) && ok;
    ok = bmp_reg_default(L"C710bmp\\Shell\\Open\\Command", cmd) && ok;
    log_line(ok ? L"viewer: .bmp files now open in C710view.exe" : L"viewer: could not write the .bmp association");
}

/* ============================================================================================
 * SECTION 36 - PROGRAM START (WinMain)
 * What it does : Creates the window, loads settings and the theme, starts the timers and runs
 *               the message loop.
 * Main parts   : WinMain
 ============================================================================================= */

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow)
{
    WNDCLASS wc;
    MSG msg;
    HDC sdc;
    HANDLE mtx;

    if (lpCmd && starts_with(lpCmd, L"/swap "))
        return do_swap(lpCmd + 6);                 /* helper copy: install an update */

    mtx = CreateMutex(NULL, TRUE, L"C710AutoLauncher");
    if (mtx && GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;

    GetModuleFileName(NULL, g_exepath, 130);

    f_small  = mkfont(13, 0);
    f_label  = mkfont(15, 1);
    f_med    = mkfont(17, 1);
    f_big    = mkfont(88, 1);
    f_date   = mkfont(21, 0);
    f_over   = mkfont(30, 1);
    f_letter = mkfont(28, 1);
    f_clk    = mkfont(58, 1);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710Launcher";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);

    g_wnd = CreateWindow(L"C710Launcher", L"Launcher", WS_POPUP | WS_VISIBLE,
                         0, 0, SCR_W, SCR_H, NULL, NULL, hInst, NULL);
    if (!g_wnd)
        return 1;

    sdc = GetDC(g_wnd);
    g_back = CreateCompatibleDC(sdc);
    g_backbmp = CreateCompatibleBitmap(sdc, SCR_W, SCR_H);
    g_backold = SelectObject(g_back, g_backbmp);
    g_bgbmp = make_dib16(sdc, SCR_W, SCR_H, &g_bgdc, &g_bgold, &g_bgbits);
    g_ckbmp = make_dib16(sdc, SCR_W, SCR_H, &g_ckdc, &g_ckold, &g_ckbits);
    g_gtdc = CreateCompatibleDC(sdc);
    {
        HBITMAP dummy = CreateCompatibleBitmap(sdc, 1, 1);
        g_gtold = SelectObject(g_gtdc, dummy);
    }
    ReleaseDC(g_wnd, sdc);

    setup_fonts_ro();
    build_tiles();
    ft_scan();                                                           /* the file themes, before the saved choice is read */
    load_saved();
    restore_time();
    register_bmp();
    g_th = &g_themes[g_theme];
    g_wpage = g_widgets ? 1 : 0;
    g_page = (g_wpage && g_startw) ? 0 : g_wpage;
    if (g_bgbits) {
        make_background();
        g_hasmenubg = load_bg_file(L"\\Storage Card\\menu_bg.bmp", g_bgbits);   /* optional wallpaper */
    }
    if (g_ckbmp && load_bg_file(L"\\Storage Card\\clock_bg.bmp", g_ckbits))
        g_hasck = TRUE;                                                  /* optional clock background */
    if (g_glass && g_bgbits)
        build_glass_base();
    else
        g_glass = FALSE;
    if (g_theme >= NBUILTIN) {                                           /* the saved theme is a file theme */
        lstrcpy(g_ftdir, g_ftlist[g_theme - NBUILTIN]);
        if (!ft_load())
            g_theme = 0, g_th = &g_themes[0];                            /* pictures missing: the first theme instead */
    }
    g_ev2nd = CreateEvent(NULL, FALSE, FALSE, L"EVENT_2NDKEY_DOWN");

    {
        WNDCLASS hc;
        memset(&hc, 0, sizeof(hc));
        hc.lpfnWndProc = HomeProc;
        hc.hInstance = hInst;
        hc.lpszClassName = L"C710Home";
        hc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        RegisterClass(&hc);
        g_home = CreateWindowEx(WS_EX_TOPMOST, L"C710Home", L"", WS_POPUP, 0, 0, HOME_W, HOME_H,
                                NULL, NULL, hInst, NULL);
    }

    ShowWindow(g_wnd, SW_SHOW);
    UpdateWindow(g_wnd);
    SetForegroundWindow(g_wnd);
    SetTimer(g_wnd, ID_TICK, 1000, NULL);

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    free_image();
    SelectObject(g_bgdc, g_bgold);
    DeleteObject(g_bgbmp);
    DeleteDC(g_bgdc);
    SelectObject(g_back, g_backold);
    DeleteObject(g_backbmp);
    DeleteDC(g_back);
    return (int)msg.wParam;
}
