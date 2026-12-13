/* ============================================================================================
 * SECTION 10 - RUNNING PROGRAMS AND THE PC SYNC PROGRAM
 * What it does : Lists and closes running programs (never the protected ones), starts/stops the
 *               ActiveSync helper process.
 * Main parts   : protected_name, scan_procs, kill_apps, sync_running, sync_kill, sync_start
 ============================================================================================= */

static BOOL protected_name(const WCHAR *n)
{
    static const WCHAR *p[] = { L"explorer.exe", L"ST.exe", L"gwes.exe", L"device.exe",
        L"filesys.exe", L"nk.exe", L"services.exe", L"rapisrv.exe", L"repllog.exe",
        L"BlueSoleil.exe", L"MioAlert.exe", L"C710auto.exe", NULL };
    int i;
    for (i = 0; p[i]; i++) {
        if (!lstrcmpi(n, p[i]))
            return TRUE;
    }
    return FALSE;
}

/* counts (and optionally closes) running programs: the names in list, plus "extra" */
static int scan_procs(const WCHAR *const *list, const WCHAR *extra, BOOL kill)
{
    HMODULE lib;
    PFN_SNAP snap;
    PFN_PROC first, next;
    PFN_CLOSESNAP closesnap;
    HANDLE sh;
    PE32W pe;
    BOOL ok;
    int count = 0;

    static HMODULE th_lib = NULL;
    static PFN_SNAP th_snap = NULL;
    static PFN_PROC th_first = NULL, th_next = NULL;
    static PFN_CLOSESNAP th_close = NULL;

    if (!th_lib) {                                  /* looked up once, then kept */
        th_lib = LoadLibrary(L"toolhelp.dll");
        if (!th_lib)
            return 0;
        th_snap = (PFN_SNAP)GetProcAddress(th_lib, (void *)L"CreateToolhelp32Snapshot");
        th_first = (PFN_PROC)GetProcAddress(th_lib, (void *)L"Process32First");
        th_next = (PFN_PROC)GetProcAddress(th_lib, (void *)L"Process32Next");
        th_close = (PFN_CLOSESNAP)GetProcAddress(th_lib, (void *)L"CloseToolhelp32Snapshot");
    }
    lib = th_lib;
    snap = th_snap;
    first = th_first;
    next = th_next;
    closesnap = th_close;
    if (snap && first && next) {
        sh = snap(0x2, 0);                      /* TH32CS_SNAPPROCESS */
        if (sh != INVALID_HANDLE_VALUE && sh != NULL) {
            memset(&pe, 0, sizeof(pe));
            pe.dwSize = sizeof(pe);
            ok = first(sh, &pe);
            while (ok) {
                BOOL match = FALSE;
                int i;
                for (i = 0; list && list[i]; i++) {
                    if (!lstrcmpi(pe.szExeFile, list[i]))
                        match = TRUE;
                }
                if (extra && extra[0] && !lstrcmpi(pe.szExeFile, extra) &&
                    !protected_name(pe.szExeFile))
                    match = TRUE;
                if (match) {
                    count++;
                    if (kill) {
                        HANDLE ph = OpenProcess(0, FALSE, pe.th32ProcessID);
                        if (ph) {
                            TerminateProcess(ph, 0);
                            CloseHandle(ph);
                        }
                    }
                }
                pe.dwSize = sizeof(pe);
                ok = next(sh, &pe);
            }
            if (closesnap)
                closesnap(sh);
            else
                CloseHandle(sh);
        }
    }
    (void)lib;
    return count;
}

/* closes the programs the launcher starts (and the one we just launched) */
static void kill_apps(void)
{
    static const WCHAR *list[] = { L"MainShell.exe", L"MP3Player.exe", L"PictureViewer.exe",
        L"MioUtility.exe", L"Contact.exe", L"Calculator.exe",
        L"PLAYER.EXE", L"playerce5.exe", L"TCPMP.EXE", L"videoplayer.exe", L"coreplayer.exe",
        NULL };
    scan_procs(list, g_child_name, TRUE);
}

/* ActiveSync (repllog.exe) is the device end of the USB link to Windows Mobile Device Center */
static BOOL sync_running(void)
{
    static const WCHAR *l[] = { L"repllog.exe", NULL };
    return scan_procs(l, NULL, FALSE) > 0;
}

static void sync_kill(void)
{
    static const WCHAR *l[] = { L"repllog.exe", NULL };
    scan_procs(l, NULL, TRUE);
}

static void sync_start(void)
{
    static DWORD last_log = 0;
    static int skipped = 0;
    PROCESS_INFORMATION pi;
    WCHAR a[24];
    lstrcpy(a, g_as_args);
    if (CreateProcess(L"\\Windows\\repllog.exe", a[0] ? a : NULL, NULL, NULL, FALSE, 0,
                      NULL, NULL, NULL, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (last_log == 0 || GetTickCount() - last_log > 30000) {      /* at most one line per 30 s */
            if (skipped > 0) {
                WCHAR m[96];
                wsprintf(m, L"sync: started repllog.exe (%d more starts not logged)", skipped);
                log_line(m);
            } else {
                log_line(L"sync: started repllog.exe");
            }
            skipped = 0;
            last_log = GetTickCount();
        } else {
            skipped++;
        }
    } else {
        log_line(L"sync: could not start repllog.exe");
    }
}

typedef SHORT (WINAPI *PFN_KEY)(int);
/* ============================================================================================
 * SECTION 11 - HARDWARE KEYS
 * What it does : Reads the device keys through GetAsyncKeyState (hardware Home key) and runs the
 *               key timer.
 * Main parts   : get_key_fn, key_down, update_key_timer
 ============================================================================================= */

static PFN_KEY get_key_fn(void)                 /* looked up on the device, like the battery call */
{
    static PFN_KEY fn = NULL;
    static BOOL tried = FALSE;
    if (!tried) {
        HMODULE lib = LoadLibrary(L"coredll.dll");
        tried = TRUE;
        if (lib)
            fn = (PFN_KEY)GetProcAddress(lib, (void *)L"GetAsyncKeyState");
        if (!fn && c710_async_key)
            fn = c710_async_key;
        log_line(fn ? L"keys: GetAsyncKeyState found" : L"keys: GetAsyncKeyState NOT found");
    }
    return fn;
}

static BOOL key_down(int vk)
{
    PFN_KEY f = get_key_fn();
    if (!f)
        return FALSE;
    return (f(vk) & 0x8000) ? TRUE : FALSE;
}

/* the key poller only runs when it is needed: learning, or while another program is open */
static void update_key_timer(void)
{
    static BOOL on = FALSE;
    BOOL want = (g_mode == M_KEYS) || g_child_active;
    if (want && !on) {
        SetTimer(g_wnd, ID_KEY, 40, NULL);
        on = TRUE;
    } else if (!want && on) {
        KillTimer(g_wnd, ID_KEY);
        on = FALSE;
    }
}

/* ============================================================================================
 * SECTION 12 - HOME BUTTON, TASKBAR, DESKTOP, STARTING PROGRAMS
 * What it does : The draggable home button, going back to the launcher, showing the
 *               taskbar/desktop, starting a program.
 * Main parts   : go_home, show_home, draw_home_btn, HomeProc, run_app, toggle_taskbar,
 *               go_desktop
 ============================================================================================= */

static void go_home(void)
{
    g_home_down = FALSE;
    kill_apps();
    if (g_home)
        ShowWindow(g_home, SW_HIDE);
    g_child_active = FALSE;
    g_child_name[0] = 0;
    update_key_timer();
    g_rekill = 2;                               /* a couple of extra sweeps in case something restarts */
    if (g_mode == M_VIDEO)
        set_mode(M_MENU);
    ShowWindow(g_wnd, SW_SHOW);
    SetForegroundWindow(g_wnd);
    redraw();
}

static void show_home(const WCHAR *path)
{
    int x, y;
    lstrcpyn(g_child_name, base_name(path), 40);
    g_child_active = TRUE;
    g_rekill = 0;
    g_child_tick = GetTickCount();
    g_keyprev = g_homekey ? key_down(g_homekey) : FALSE;
    update_key_timer();
    if (!g_home || !g_homebtn_on)
        return;
    if (g_home_custom) {
        x = g_home_x;
        y = g_home_y;
    } else {
        switch (g_homepos) {
        case 0:  x = 4;                          y = 4; break;
        case 1:  x = SCR_W - HOME_W - 4;         y = 4; break;
        case 2:  x = 4;                          y = SCR_H - HOME_H - 4; break;
        case 3:  x = SCR_W - HOME_W - 4;         y = SCR_H - HOME_H - 4; break;
        case 4:  x = (SCR_W - HOME_W) / 2;       y = 2; break;
        default: x = (SCR_W - HOME_W) / 2;       y = SCR_H - HOME_H - 2; break;
        }
    }
    g_home_x = x;
    g_home_y = y;
    SetWindowPos(g_home, HWND_TOPMOST, x, y, HOME_W, HOME_H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_home, NULL, FALSE);
}

static void draw_home_btn(HDC dc)
{
    COLORREF c1 = g_ctop[0], c2 = g_cbot[0], edge;
    POINT m[3];
    int y, cx = HOME_W / 2;

    if (g_home_down) {
        c1 = lerp(c1, RGB(255, 255, 255), 30, 100);
        c2 = lerp(c2, RGB(255, 255, 255), 30, 100);
    }
    for (y = 0; y < HOME_H; y++)
        box(dc, 0, y, HOME_W, y + 1, lerp(c1, c2, y, HOME_H - 1));
    edge = lerp(c1, RGB(255, 255, 255), 60, 100);
    box(dc, 0, 0, HOME_W, 1, edge);
    box(dc, 0, HOME_H - 1, HOME_W, HOME_H, edge);
    box(dc, 0, 0, 1, HOME_H, edge);
    box(dc, HOME_W - 1, 0, HOME_W, HOME_H, edge);
    m[0].x = cx - 13; m[0].y = 15;
    m[1].x = cx;      m[1].y = 5;
    m[2].x = cx + 13; m[2].y = 15;
    poly(dc, m, 3, RGB(255, 255, 255));
    box(dc, cx - 9, 15, cx + 9, 25, RGB(255, 255, 255));
    box(dc, cx - 2, 19, cx + 3, 25, c2);
}

static LRESULT CALLBACK HomeProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT pt;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        draw_home_btn(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        pt.x = (short)LOWORD(lp);
        pt.y = (short)HIWORD(lp);
        ClientToScreen(hwnd, &pt);
        g_home_down = TRUE;
        g_dragging = FALSE;
        g_drag_sx = pt.x;
        g_drag_sy = pt.y;
        g_drag_ox = g_home_x;
        g_drag_oy = g_home_y;
        SetCapture(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (g_home_down) {
            pt.x = (short)LOWORD(lp);
            pt.y = (short)HIWORD(lp);
            ClientToScreen(hwnd, &pt);
            if (!g_dragging && (iabs(pt.x - g_drag_sx) > 8 || iabs(pt.y - g_drag_sy) > 8))
                g_dragging = TRUE;
            if (g_dragging) {
                int nx = g_drag_ox + (pt.x - g_drag_sx);
                int ny = g_drag_oy + (pt.y - g_drag_sy);
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (nx > SCR_W - HOME_W) nx = SCR_W - HOME_W;
                if (ny > SCR_H - HOME_H) ny = SCR_H - HOME_H;
                g_home_x = nx;
                g_home_y = ny;
                SetWindowPos(hwnd, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        if (g_home_down) {
            g_home_down = FALSE;
            if (g_dragging) {                       /* it was moved, not tapped: remember the spot */
                g_dragging = FALSE;
                g_home_custom = TRUE;
                save_homepos();
                InvalidateRect(hwnd, NULL, FALSE);
            } else {
                go_home();
            }
        }
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

/* ---- running things ---- */
static void run_app(WCHAR *path, WCHAR *args)
{
    PROCESS_INFORMATION pi;
    if (CreateProcess(path, (args && args[0]) ? args : NULL,
                      NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        show_home(path);
    } else {
        MessageBox(g_wnd, L"Could not start that program.", L"Launcher", MB_OK);
    }
}

static void toggle_taskbar(void)
{
    HWND tb = FindWindow(L"HHTaskBar", NULL);
    if (!tb) {
        MessageBox(g_wnd, L"Taskbar window not found.", L"Launcher", MB_OK);
        return;
    }
    if (IsWindowVisible(tb)) {
        ShowWindow(tb, SW_HIDE);
    } else {
        ShowWindow(tb, SW_SHOW);
        EnableWindow(tb, TRUE);
    }
}

static void go_desktop(void)
{
    HWND tb = FindWindow(L"HHTaskBar", NULL);
    if (tb) {
        ShowWindow(tb, SW_SHOW);
        EnableWindow(tb, TRUE);
    }
    DestroyWindow(g_wnd);
}

