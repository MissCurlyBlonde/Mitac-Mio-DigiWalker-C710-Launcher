/* ============================================================================================
 * SECTION 13 - PC SCREEN (Display) AND PHOTO FRAME: BUFFERS AND PICTURES
 * What it does : Canvas and patches of the Display/Mirror function, keyframe requests, photo
 *               frame scanning and picture loading (BMP, imgdecmp attempt).
 * Main parts   : free_image, make_canvas, apply_bmp_patch, apply_patch, request_keyframe,
 *               scan_frames, ce_img_read, ce_img_prog, try_decmp_dll, load_imgdecmp_fit,
 *               load_frame, show_frame ... (+1 more)
 ============================================================================================= */

/* ---- photo frame ---- */
static void free_image(void)
{
    if (g_imgdc) {
        SelectObject(g_imgdc, g_imgold);
        DeleteDC(g_imgdc);
        g_imgdc = NULL;
    }
    if (g_img) {
        DeleteObject(g_img);
        g_img = NULL;
    }
    g_cbits = NULL;
    g_cfull = FALSE;
}

/* ---- PC companion: persistent canvas that picture patches are copied into ---- */
static BOOL make_canvas(void)
{
    BITMAPINFO bi;
    HDC sdc;
    void *bits = NULL;

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = SCR_W;
    bi.bmiHeader.biHeight = SCR_H;              /* bottom-up */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 16;
    bi.bmiHeader.biCompression = BI_RGB;
    sdc = GetDC(g_wnd);
    g_img = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!g_img || !bits) {
        ReleaseDC(g_wnd, sdc);
        g_img = NULL;
        return FALSE;
    }
    g_imgdc = CreateCompatibleDC(sdc);
    g_imgold = SelectObject(g_imgdc, g_img);
    ReleaseDC(g_wnd, sdc);
    g_cbits = (BYTE *)bits;
    memset(g_cbits, 0, SCR_W * SCR_H * 2);
    g_iw = SCR_W;
    g_ih = SCR_H;
    g_cfull = FALSE;
    return TRUE;
}

/* A patch is a 16-bit BMP whose "pixels per metre" header fields carry the x,y position
   where it goes on the screen. A full picture is just a 320x240 patch at 0,0. */
/* the older single-rectangle format: a 16-bit BMP whose header holds the x,y position */
static BOOL apply_bmp_patch(const BYTE *b, DWORD n)
{
    DWORD off, size;
    int w, ph, x, y, j;
    if (n < 54 || b[0] != 'B' || b[1] != 'M')
        return FALSE;
    off = rd32(b + 10);
    w = (int)rd32(b + 18);
    ph = (int)rd32(b + 22);
    x = (int)rd32(b + 38);
    y = (int)rd32(b + 42);
    if (rd32(b + 14) != 40 || rd16(b + 28) != 16 || rd32(b + 30) != 0 ||
        w < 2 || (w & 1) || ph < 1 || x < 0 || y < 0 || x + w > SCR_W || y + ph > SCR_H)
        return FALSE;
    size = (DWORD)w * 2 * (DWORD)ph;
    if (off > n || size > n - off)
        return FALSE;
    for (j = 0; j < ph; j++)
        memcpy(g_cbits + (size_t)(SCR_H - y - ph + j) * SCR_W * 2 + (size_t)x * 2,
               b + off + (size_t)j * w * 2, (size_t)w * 2);
    if (w == SCR_W && ph == SCR_H)
        g_cfull = TRUE;
    return TRUE;
}

static BOOL apply_patch(const WCHAR *path)
{
    HANDLE h;
    DWORD got = 0;
    int full = 0;

    h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                   FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return FALSE;
    if (!ReadFile(h, g_patchbuf, sizeof(g_patchbuf), &got, NULL))
        got = 0;
    CloseHandle(h);
    if (got < 6)
        return FALSE;
    if (!g_img && !make_canvas())
        return FALSE;
    if (memcmp(g_patchbuf, "C7M2", 4) == 0) {
        if (!apply_c7m2(g_patchbuf, (int)got, g_cbits, g_rawbuf, (int)sizeof(g_rawbuf), &full))
            return FALSE;
        if (full)
            g_cfull = TRUE;
        return TRUE;
    }
    return apply_bmp_patch(g_patchbuf, got);
}

/* asks the PC script for a complete picture (it checks for this file) */
static void request_keyframe(void)
{
    HANDLE h = CreateFile(L"\\Temp\\c710need.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
}

static void scan_frames(void)
{
    static const WCHAR *dirs[] = { L"\\Storage Card\\Frame", L"\\My Flash Disk\\Frame", NULL };
    int d, i, j;
    WIN32_FIND_DATA fd;
    HANDLE h;
    WCHAR pat[100];

    g_nfiles = 0;
    g_cur = 0;
    g_dir[0] = 0;
    for (d = 0; dirs[d] && g_nfiles == 0; d++) {
        static const WCHAR *exts[] = { L"*.bmp", L"*.jpg", L"*.jpeg", L"*.png", L"*.gif", NULL };
        int ei;
        lstrcpy(g_dir, dirs[d]);
        for (ei = 0; exts[ei]; ei++) {
            wsprintf(pat, L"%s\\%s", dirs[d], exts[ei]);
            h = FindFirstFile(pat, &fd);
            if (h == INVALID_HANDLE_VALUE)
                continue;
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    g_nfiles < MAX_FILES && lstrlen(fd.cFileName) < 72)
                    lstrcpy(g_files[g_nfiles++], fd.cFileName);
            } while (FindNextFile(h, &fd));
            FindClose(h);
        }
    }
    for (i = 1; i < g_nfiles; i++) {            /* alphabetical, so numbered pictures play in order */
        for (j = i; j > 0 && lstrcmpi(g_files[j - 1], g_files[j]) > 0; j--) {
            WCHAR t[72];
            lstrcpy(t, g_files[j]);
            lstrcpy(g_files[j], g_files[j - 1]);
            lstrcpy(g_files[j - 1], t);
        }
    }
}

/* Native JPEG/PNG/GIF decoder via self-contained ImgDcmp2.dll on SD card */
typedef struct {
    DWORD dwSize;
    void *pStream;
    DWORD (CALLBACK *pfnGetData)(LPSTR, DWORD, LPARAM);
    LPARAM lParam;
    HBITMAP hbmImage;
    HPALETTE hpalImage;
    void (CALLBACK *pfnProgress)(void *, BOOL, DWORD);
    LPARAM lParamProgress;
    DWORD dwFlags;
    int iBitDepth;
    COLORREF crTransparentOverride;
} CE_DECMP_INFO;

static DWORD CALLBACK ce_img_read(LPSTR buf, DWORD sz, LPARAM lp) {
    DWORD got = 0;
    return ReadFile((HANDLE)lp, buf, sz, &got, NULL) ? got : 0;
}

static void CALLBACK ce_img_prog(void *p, BOOL b, DWORD d) {
    (void)p; (void)b; (void)d;
}

static BOOL try_decmp_dll(const WCHAR *dllName, const WCHAR *path) {
    HMODULE hDec = LoadLibraryW(dllName);
    HRESULT (WINAPI *pDecompress)(CE_DECMP_INFO *) = NULL;
    HANDLE hf;
    CE_DECMP_INFO di;
    BITMAP bm;
    HDC sdc, ddc;
    HBITMAP dbm;
    HGDIOBJ sold, dold;
    BYTE *dbits = NULL;
    int j;

    if (!hDec) return FALSE;
    pDecompress = (void *)GetProcAddressW(hDec, L"DecompressImageIndirect");
    if (!pDecompress) { FreeLibrary(hDec); return FALSE; }

    hf = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) { FreeLibrary(hDec); return FALSE; }

    memset(&di, 0, sizeof(di));
    di.dwSize = sizeof(di);
    di.pfnGetData = ce_img_read;
    di.lParam = (LPARAM)hf;
    di.pfnProgress = ce_img_prog;
    di.iBitDepth = 16;
    if (FAILED(pDecompress(&di)) || !di.hbmImage) {
        CloseHandle(hf);
        FreeLibrary(hDec);
        return FALSE;
    }
    CloseHandle(hf);

    memset(&bm, 0, sizeof(bm));
    GetObject(di.hbmImage, sizeof(bm), &bm);
    if (bm.bmWidth < 1 || bm.bmHeight < 1) {
        DeleteObject(di.hbmImage);
        if (di.hpalImage) DeleteObject(di.hpalImage);
        FreeLibrary(hDec);
        return FALSE;
    }

    sdc = CreateCompatibleDC(NULL);
    sold = SelectObject(sdc, di.hbmImage);
    dbm = make_dib16(sdc, bm.bmWidth, bm.bmHeight, &ddc, &dold, &dbits);
    if (dbm && dbits) {
        BitBlt(ddc, 0, 0, bm.bmWidth, bm.bmHeight, sdc, 0, 0, SRCCOPY);
        compose_fit(dbits, bm.bmWidth, bm.bmHeight, 16, 0, g_comp, 0);
        for (j = 0; j < SCR_H; j++)
            memcpy(g_cbits + (size_t)(SCR_H - 1 - j) * SCR_W * 2, g_comp + (size_t)j * SCR_W, SCR_W * 2);
        g_cfull = TRUE;
        g_frame_serial++;
    }
    if (ddc) { SelectObject(ddc, dold); DeleteDC(ddc); }
    if (dbm) DeleteObject(dbm);
    SelectObject(sdc, sold);
    DeleteDC(sdc);
    DeleteObject(di.hbmImage);
    if (di.hpalImage) DeleteObject(di.hpalImage);
    FreeLibrary(hDec);
    return g_cfull;
}

static BOOL load_imgdecmp_fit(const WCHAR *path) {
    if (try_decmp_dll(L"\\Storage Card\\ImgDcmp2.dll", path)) return TRUE;
    if (try_decmp_dll(L"ImgDcmp2.dll", path)) return TRUE;
    if (try_decmp_dll(L"\\Storage Card\\IMGDECMP.DLL", path)) return TRUE;
    return FALSE;
}

/* loads a BMP/JPG/PNG/GIF of any aspect ratio, scaled to fit with blurred background */
static BOOL load_frame(const WCHAR *path)
{
    int w, h, bpp, td, j;
    DWORD off;
    BYTE *buf;
    if (!g_img && !make_canvas())
        return FALSE;
    buf = read_bmp(path, &w, &h, &bpp, &td, &off);
    if (!buf)
        return load_imgdecmp_fit(path);
    compose_fit(buf + off, w, h, bpp, td, g_comp, 0);
    free(buf);
    for (j = 0; j < SCR_H; j++)
        memcpy(g_cbits + (size_t)(SCR_H - 1 - j) * SCR_W * 2, g_comp + (size_t)j * SCR_W,
               SCR_W * 2);
    g_cfull = TRUE;
    g_frame_serial++;
    return TRUE;
}

/* dir: +1 next, -1 previous, 0 show current */
static void show_frame(int dir)
{
    int step = (dir < 0) ? -1 : 1;
    int tries;

    g_cfull = FALSE;
    if (g_nfiles == 0)
        return;
    if (dir != 0)
        g_cur = (g_cur + step + g_nfiles) % g_nfiles;
    for (tries = 0; tries < g_nfiles; tries++) {
        WCHAR path[160];
        wsprintf(path, L"%s\\%s", g_dir, g_files[g_cur]);
        if (load_frame(path))
            return;
        g_cur = (g_cur + step + g_nfiles) % g_nfiles;
    }
}

static void reset_slide(void)
{
    if (g_mode == M_FRAME) {
        KillTimer(g_wnd, ID_SLIDE);
        SetTimer(g_wnd, ID_SLIDE, g_frame_ms, NULL);
    }
}

/* ============================================================================================
 * SECTION 14 - FILE ASSOCIATIONS, VIDEO LIST AND PLAYER
 * What it does : Registers file types, command line, finds videos, picks the player, launches
 *               it, draws the video list.
 * Main parts   : reg_default, parse_cmd, is_video_ext, scan_dir, scan_videos, pick_player,
 *               reg_handler, launch_video, video_row_at, video_scroll, draw_video
 ============================================================================================= */

/* ---- videos ---- */
static BOOL reg_default(const WCHAR *subkey, WCHAR *out, DWORD cch)
{
    HKEY k;
    DWORD type = 0, cb = cch * sizeof(WCHAR);
    LONG r;
    if (RegOpenKeyEx(HKEY_CLASSES_ROOT, subkey, 0, 0, &k) != ERROR_SUCCESS)
        return FALSE;
    out[0] = 0;
    r = RegQueryValueEx(k, NULL, NULL, &type, (LPBYTE)out, &cb);
    RegCloseKey(k);
    return (r == ERROR_SUCCESS && type == REG_SZ && out[0]) ? TRUE : FALSE;
}

/* split a registered "open" command into program + arguments, filling in %1 */
static void parse_cmd(const WCHAR *cmd, const WCHAR *file, WCHAR *exe, WCHAR *args)
{
    const WCHAR *q = cmd;
    int n = 0, hasarg = 0;
    while (*q == L' ')
        q++;
    if (*q == L'"') {
        q++;
        while (*q && *q != L'"' && n < 119)
            exe[n++] = *q++;
        if (*q == L'"')
            q++;
    } else {
        while (*q && *q != L' ' && n < 119)
            exe[n++] = *q++;
    }
    exe[n] = 0;
    while (*q == L' ')
        q++;
    n = 0;
    while (*q && n < 180) {
        if (q[0] == L'%' && q[1] == L'1') {
            const WCHAR *f = file;
            BOOL quoted_before = (n > 0 && args[n - 1] == L'"');
            if (!quoted_before)
                args[n++] = L'"';
            while (*f && n < 190)
                args[n++] = *f++;
            if (q[2] != L'"')
                args[n++] = L'"';
            q += 2;
            hasarg = 1;
        } else {
            args[n++] = *q++;
        }
    }
    args[n] = 0;
    if (!hasarg) {
        const WCHAR *f = file;
        if (n > 0)
            args[n++] = L' ';
        args[n++] = L'"';
        while (*f && n < 195)
            args[n++] = *f++;
        args[n++] = L'"';
        args[n] = 0;
    }
}

static BOOL is_video_ext(const WCHAR *n)
{
    static const WCHAR *ex[] = { L".avi", L".wmv", L".asf", L".mpg", L".mpeg", L".mp4",
                                 L".3gp", L".m4v", L".mov", L".divx", L".xvid", NULL };
    int len = lstrlen(n), i;
    for (i = 0; ex[i]; i++) {
        int el = lstrlen(ex[i]);
        if (len > el && !lstrcmpi(n + len - el, ex[i]))
            return TRUE;
    }
    return FALSE;
}

static void scan_dir(const WCHAR *dir)
{
    WIN32_FIND_DATA fd;
    HANDLE h;
    WCHAR pat[120];

    wsprintf(pat, L"%s\\*.*", dir);
    h = FindFirstFile(pat, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && is_video_ext(fd.cFileName) &&
            g_nvid < MAX_VID && lstrlen(dir) + lstrlen(fd.cFileName) < 96) {
            VidFile *v = &g_vid[g_nvid++];
            WCHAR *dot, *c;
            lstrcpyn(v->name, fd.cFileName, 44);
            wsprintf(v->path, L"%s\\%s", dir, fd.cFileName);
            v->mb = fd.nFileSizeLow / 1048576;
            dot = NULL;
            for (c = v->name; *c; c++) {
                if (*c == L'.')
                    dot = c;
            }
            if (dot)
                *dot = 0;
        }
    } while (FindNextFile(h, &fd));
    FindClose(h);
}

static void scan_videos(void)
{
    int i, j;
    g_nvid = 0;
    g_vtop = 0;
    g_vpress = -1;
    scan_dir(L"\\Storage Card");
    scan_dir(L"\\Storage Card\\Video");
    scan_dir(L"\\Storage Card\\Videos");
    scan_dir(L"\\Storage Card\\Movies");
    scan_dir(L"\\My Flash Disk");
    scan_dir(L"\\My Flash Disk\\Video");
    for (i = 1; i < g_nvid; i++) {           /* simple alphabetical sort */
        for (j = i; j > 0 && lstrcmpi(g_vid[j - 1].name, g_vid[j].name) > 0; j--) {
            VidFile t = g_vid[j];
            g_vid[j] = g_vid[j - 1];
            g_vid[j - 1] = t;
        }
    }
}

/* the video players installed on the device */
static BOOL pick_player(WCHAR *exe)
{
    static const WCHAR *tcpmp[] = {
        L"\\My Flash Disk\\Storage Card\\TCPMP\\PLAYER.EXE", L"\\Storage Card\\TCPMP\\player.exe",
        L"\\Storage Card\\Important programs\\Media Player\\player.exe",
        L"\\Storage Card\\MioAutoRun\\TCPMP\\player.exe", L"\\My Flash Disk\\TCPMP\\player.exe",
        L"\\Storage Card\\Media Player\\player.exe", NULL };
    static const WCHAR *core[] = {
        L"\\My Flash Disk\\Storage Card\\CorePlayer\\videoplayer.exe",
        L"\\Storage Card\\CorePlayer\\videoplayer.exe",
        L"\\Storage Card\\MioAutoRun\\CorePlayer\\videoplayer.exe", NULL };
    const WCHAR **first = (g_vidpref == 2) ? core : tcpmp;
    const WCHAR **second = (g_vidpref == 2) ? tcpmp : core;
    int i;
    for (i = 0; first[i]; i++) {
        if (file_exists(first[i])) {
            lstrcpy(exe, first[i]);
            return TRUE;
        }
    }
    for (i = 0; second[i]; i++) {
        if (file_exists(second[i])) {
            lstrcpy(exe, second[i]);
            return TRUE;
        }
    }
    return FALSE;
}

/* a program registered for this file type (never the music player) */
static BOOL reg_handler(const WCHAR *p, WCHAR *exe, WCHAR *args)
{
    WCHAR cmd[220], progid[80], key[120], ext[16];
    const WCHAR *c, *dot = NULL;
    BOOL ok = FALSE;
    for (c = p; *c; c++) {
        if (*c == L'.')
            dot = c;
    }
    if (!dot || lstrlen(dot) >= 12)
        return FALSE;
    lstrcpy(ext, dot);
    if (reg_default(ext, progid, 80)) {
        wsprintf(key, L"%s\\Shell\\Open\\Command", progid);
        if (reg_default(key, cmd, 220)) {
            parse_cmd(cmd, p, exe, args);
            ok = TRUE;
        }
    }
    if (!ok) {
        wsprintf(key, L"%s\\Shell\\Open\\Command", ext);
        if (reg_default(key, cmd, 220)) {
            parse_cmd(cmd, p, exe, args);
            ok = TRUE;
        }
    }
    if (ok && !lstrcmpi(base_name(exe), L"MP3Player.exe"))
        ok = FALSE;
    return ok;
}

static void launch_video(int idx)
{
    WCHAR cmd[420], exe[130], args[220];
    const WCHAR *p = g_vid[idx].path;
    BOOL found = FALSE;

    exe[0] = 0;
    args[0] = 0;
    if (g_videoapp[0]) {
        lstrcpy(exe, g_videoapp);
        found = TRUE;
    } else if (pick_player(exe)) {
        found = TRUE;
    }
    if (found)
        wsprintf(args, L"\"%s\"", p);
    else
        found = reg_handler(p, exe, args);
    if (!found) {
        log_line(L"video: no video player found (TCPMP / CorePlayer)");
        toast(L"No video player found");
        return;
    }
    wsprintf(cmd, L"video: %s  %s", exe, args);
    log_line(cmd);
    run_app(exe, args);
}

static int video_row_at(int x, int y)
{
    int rel = y - (BAR_H + 4), i;
    if (rel < 0 || x < 8 || x >= SCR_W - 8)
        return -1;
    i = rel / 34;
    if (i >= VROWS || rel % 34 >= 32)
        return -1;
    i += g_vtop;
    return (i < g_nvid) ? i : -1;
}

static void video_scroll(int d)
{
    int maxtop = g_nvid - VROWS;
    g_vtop += d;
    if (g_vtop > maxtop)
        g_vtop = maxtop;
    if (g_vtop < 0)
        g_vtop = 0;
}

static void draw_video(HDC dc)
{
    int i, y0 = BAR_H + 4;
    WCHAR t[24];

    draw_bg(dc);
    draw_topbar(dc, L"Videos");
    if (g_nvid == 0) {
        icon_video(dc, SCR_W / 2, 74, g_cbot[0]);
        text(dc, f_med, C_TEXT, L"No videos found", 0, 104, SCR_W, 128, DT_CENTER | DT_SINGLELINE);
        text(dc, f_small, C_DIM, L"Put .avi .wmv .asf .mpg files on the SD card", 0, 134, SCR_W, 152,
             DT_CENTER | DT_SINGLELINE);
    }
    for (i = 0; i < VROWS; i++) {
        int idx = g_vtop + i, y = y0 + i * 34;
        COLORREF c1 = g_ctop[5], c2 = g_cbot[5];
        if (idx >= g_nvid)
            break;
        if (idx == g_vpress) {
            c1 = lerp(c1, RGB(255, 255, 255), 30, 100);
            c2 = lerp(c2, RGB(255, 255, 255), 30, 100);
        }
        grad_rrect(dc, 8, y, SCR_W - 8, y + 32, c1, c2);
        box(dc, 15, y + 1, SCR_W - 15, y + 2, lerp(c1, RGB(255, 255, 255), 45, 100));
        icon_video(dc, 28, y + 16, c2);
        text(dc, f_label, C_TEXT, g_vid[idx].name, 52, y, SCR_W - 70, y + 32,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        wsprintf(t, L"%u MB", g_vid[idx].mb);
        text(dc, f_small, C_TEXT, t, SCR_W - 70, y, SCR_W - 14, y + 32,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    /* footer: Back / Up / Down */
    grad_rrect(dc, 8, 214, 96, 238, g_ctop[4], g_cbot[4]);
    shadowed(dc, f_label, C_TEXT, L"Back", 8, 214, 96, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    grad_rrect(dc, 104, 214, 204, 238, g_ctop[0], g_cbot[0]);
    seg(dc, 144, 229, 154, 221, C_TEXT, 3);
    seg(dc, 154, 221, 164, 229, C_TEXT, 3);
    grad_rrect(dc, 212, 214, 312, 238, g_ctop[0], g_cbot[0]);
    seg(dc, 252, 221, 262, 229, C_TEXT, 3);
    seg(dc, 262, 229, 272, 221, C_TEXT, 3);
}

/* ============================================================================================
 * SECTION 15 - KEY TESTER SCREEN
 * What it does : The screen that shows which hardware key was pressed (history list).
 * Main parts   : khist_add, key_msg, on_key_timer, draw_keys
 ============================================================================================= */

/* ---- hardware button learn / test screen ---- */
static void khist_add(const WCHAR *t)
{
    int i;
    for (i = 6; i > 0; i--)
        lstrcpy(g_khist[i], g_khist[i - 1]);
    lstrcpyn(g_khist[0], t, 40);
    if (g_nkh < 7)
        g_nkh++;
}

static void key_msg(int vk, int sc)
{
    WCHAR b[40];
    wsprintf(b, L"message: 0x%02X (%d)  scan 0x%02X", vk, vk, sc);
    khist_add(b);
    if (g_learning && vk > 7 && vk < 255) {
        g_homekey = vk;
        g_learning = FALSE;
        save_homekey();
        toast(L"Home key saved");
    }
    redraw();
}

static void on_key_timer(void)
{
    int vk;
    if ((g_mode == M_KEYS || g_child_active) && g_ev2nd &&
        WaitForSingleObject(g_ev2nd, 0) == WAIT_OBJECT_0) {      /* the Menu button, as Mio's own event */
        g_ev2n++;
        if (g_mode == M_KEYS) {
            khist_add(L"event: EVENT_2NDKEY_DOWN (Menu button)");
            redraw();
        } else if (g_child_active && g_use2nd) {
            go_home();
            return;
        }
    }
    if (g_mode == M_KEYS) {
        BOOL changed = FALSE;
        for (vk = 8; vk < 255; vk++) {
            BYTE d = key_down(vk) ? 1 : 0;
            if (d && !g_kbase[vk]) {
                WCHAR b[40];
                wsprintf(b, L"poll: 0x%02X (%d)", vk, vk);
                khist_add(b);
                if (g_learning) {
                    g_homekey = vk;
                    g_learning = FALSE;
                    save_homekey();
                    toast(L"Home key saved");
                }
                changed = TRUE;
            }
            g_kbase[vk] = d;
        }
        if (changed)
            redraw();
    }
    if (g_child_active && g_homekey) {
        BOOL d = key_down(g_homekey);
        if (d && !g_keyprev)
            go_home();
        g_keyprev = d;
    }
}

static void draw_keys(HDC dc)
{
    int i;
    WCHAR t[60];

    draw_bg(dc);
    draw_topbar(dc, L"Hardware buttons");
    text(dc, f_small, C_DIM, L"Press any button on the device to see its code.", 10, 34, SCR_W - 10, 50,
         DT_LEFT | DT_SINGLELINE);
    if (g_homekey)
        wsprintf(t, L"Home key: 0x%02X (%d)", g_homekey, g_homekey);
    else
        lstrcpy(t, L"Home key: not set");
    text(dc, f_med, C_ACCENT, t, 10, 52, SCR_W - 10, 76, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    wsprintf(t, L"Menu-button event seen: %d times", g_ev2n);
    text(dc, f_small, C_DIM, t, 10, 76, SCR_W - 10, 92, DT_LEFT | DT_SINGLELINE);
    for (i = 0; i < g_nkh && i < 5; i++)
        text(dc, f_small, C_TEXT, g_khist[i], 10, 96 + i * 17, SCR_W - 10, 113 + i * 17,
             DT_LEFT | DT_SINGLELINE);
    if (g_learning) {
        rrect(dc, 20, 190, 300, 210, 8, C_DARK, C_ACCENT);
        text(dc, f_small, C_ACCENT, L"Now press the button you want for Home", 20, 190, 300, 210,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    grad_rrect(dc, 8, 214, 96, 238, g_ctop[4], g_cbot[4]);
    shadowed(dc, f_label, C_TEXT, L"Back", 8, 214, 96, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    grad_rrect(dc, 104, 214, 204, 238, g_ctop[0], g_cbot[0]);
    shadowed(dc, f_label, C_TEXT, L"Learn", 104, 214, 204, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    grad_rrect(dc, 212, 214, 312, 238, g_ctop[4], g_cbot[4]);
    shadowed(dc, f_label, C_TEXT, L"Clear", 212, 214, 312, 238, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

