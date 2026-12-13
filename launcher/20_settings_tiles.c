/* ============================================================================================
 * SECTION 07 - SAVED SETTINGS AND launcher.txt
 * What it does : Reading/writing small text files on the card (positions, clock choice, theme),
 *               load_saved, add_tile and load_config (launcher.txt).
 * Main parts   : parse_num, read_ascii, write_ascii, num_to_ascii, ascii_int, save_homekey,
 *               save_clock_pos, save_homepos, load_saved, add_tile, load_config
 ============================================================================================= */

static int parse_num(const WCHAR *s)
{
    int v = 0;
    if (s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        for (s += 2; *s; s++) {
            if (*s >= L'0' && *s <= L'9') v = v * 16 + (*s - L'0');
            else if (*s >= L'a' && *s <= L'f') v = v * 16 + (*s - L'a' + 10);
            else if (*s >= L'A' && *s <= L'F') v = v * 16 + (*s - L'A' + 10);
            else break;
        }
    } else {
        for (; *s >= L'0' && *s <= L'9'; s++)
            v = v * 10 + (*s - L'0');
    }
    return v;
}

static int read_ascii(const WCHAR *path, char *buf, int n)
{
    HANDLE h;
    DWORD got = 0;
    h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                   FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (!ReadFile(h, buf, n - 1, &got, NULL))
        got = 0;
    CloseHandle(h);
    buf[got] = 0;
    return (int)got;
}

static void write_ascii(const WCHAR *path, const char *s)
{
    HANDLE h;
    DWORD put = 0;
    h = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    WriteFile(h, s, (DWORD)strlen(s), &put, NULL);
    CloseHandle(h);
}

static void num_to_ascii(int v, char *out)
{
    char t[16];
    int n = 0, i = 0;
    if (v < 0)
        v = 0;
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v > 0 && n < 14);
    while (n > 0)
        out[i++] = t[--n];
    out[i] = 0;
}

static const char *ascii_int(const char *p, int *v)
{
    *v = 0;
    while (*p == ' ' || *p == ',' || *p == '\r' || *p == '\n')
        p++;
    while (*p >= '0' && *p <= '9')
        *v = *v * 10 + (*p++ - '0');
    return p;
}

static void save_homekey(void)
{
    char b[24];
    num_to_ascii(g_homekey, b);
    write_ascii(L"\\Storage Card\\launcher_key.txt", b);
}

static void save_clock_pos(void)
{
    char a[16], b[16], c[16], d[16], out[80];
    num_to_ascii(g_fclk_x + 1, a);
    num_to_ascii(g_fclk_y + 1, b);
    num_to_ascii(g_clk_x + 1, c);
    num_to_ascii(g_clk_y + 1, d);
    strcpy(out, a); strcat(out, " "); strcat(out, b); strcat(out, " ");
    strcat(out, c); strcat(out, " "); strcat(out, d);
    write_ascii(L"\\Storage Card\\launcher_clock.txt", out);
}

static void save_homepos(void)
{
    char a[16], b[16], out[40];
    num_to_ascii(g_home_x, a);
    num_to_ascii(g_home_y, b);
    strcpy(out, a);
    strcat(out, " ");
    strcat(out, b);
    write_ascii(L"\\Storage Card\\launcher_pos.txt", out);
}

/* remembered settings written by the launcher itself */
static void load_saved(void)
{
    char b[80];
    const char *p;
    int v, v2;
    if (read_ascii(L"\\Storage Card\\launcher_theme.txt", b, sizeof(b)) > 0) {
        if (b[0] == 'f' && b[1] == 't' && b[2] == ':') {             /* file theme: find its folder in the list */
            int k, i;
            for (k = 0; k < g_ftn; k++) {
                for (i = 0; g_ftlist[k][i] && g_ftlist[k][i] == (WCHAR)(BYTE)b[3 + i]; i++)
                    ;
                if (!g_ftlist[k][i] && (b[3 + i] == 0 || b[3 + i] == '\r' || b[3 + i] == '\n')) {
                    g_theme = NBUILTIN + k;
                    break;
                }
            }
        } else {
            ascii_int(b, &v);
            if (v >= 0 && v < NBUILTIN)
                g_theme = v;
        }
    }
    if (read_ascii(L"\\Storage Card\\launcher_clock.txt", b, sizeof(b)) > 0) {
        int a, c, d;
        p = ascii_int(b, &v);
        p = ascii_int(p, &a);
        p = ascii_int(p, &c);
        ascii_int(p, &d);
        g_fclk_x = v - 1;
        g_fclk_y = a - 1;
        g_clk_x = c - 1;
        g_clk_y = d - 1;
    }
    if (read_ascii(L"\\Storage Card\\launcher_key.txt", b, sizeof(b)) > 0) {
        ascii_int(b, &v);
        if (v > 0 && v < 255)
            g_homekey = v;
    }
    if (read_ascii(L"\\Storage Card\\launcher_pos.txt", b, sizeof(b)) > 0) {
        p = ascii_int(b, &v);
        ascii_int(p, &v2);
        if (v >= 0 && v2 >= 0 && v <= SCR_W - HOME_W && v2 <= SCR_H - HOME_H) {
            g_home_x = v;
            g_home_y = v2;
            g_home_custom = TRUE;
        }
    }
}

/* ---- tiles ---- */
static void add_tile(const WCHAR *name, const WCHAR *path, const WCHAR *args,
                     int action, int icon, int color)
{
    Tile *t;
    if (g_ntiles >= MAX_TILES)
        return;
    t = &g_tiles[g_ntiles++];
    lstrcpyn(t->name, name, 28);
    lstrcpyn(t->path, path ? path : L"", 100);
    lstrcpyn(t->args, args ? args : L"", 100);
    t->action = action;
    t->icon = icon;
    t->color = color % NCOLORS;
}

static void load_config(void)
{
    static char buf[8192];
    static WCHAR w[8192];
    HANDLE h;
    DWORD got = 0;
    int n, i;

    h = CreateFile(L"\\Storage Card\\launcher.txt", GENERIC_READ, FILE_SHARE_READ,
                   NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    if (!ReadFile(h, buf, sizeof(buf) - 1, &got, NULL))
        got = 0;
    CloseHandle(h);
    if (got == 0)
        return;
    n = MultiByteToWideChar(CP_ACP, 0, buf, (int)got, w, 8191);
    if (n <= 0)
        return;
    w[n] = 0;

    i = 0;
    while (i < n) {
        WCHAR *line = w + i;
        WCHAR *e = line;
        WCHAR *p1 = NULL, *p2 = NULL, *q;

        while (*e && *e != L'\n' && *e != L'\r')
            e++;
        if (*e) {
            *e = 0;
            i = (int)(e - w) + 1;
        } else {
            i = n;
        }
        for (q = line; *q; q++) {
            if (*q == L'|') {
                if (!p1) p1 = q;
                else if (!p2) p2 = q;
            }
        }
        if (starts_with(line, L"@home=")) {
            const WCHAR *v = line + 6;
            if (!lstrcmpi(v, L"tl")) g_homepos = 0;
            else if (!lstrcmpi(v, L"tr")) g_homepos = 1;
            else if (!lstrcmpi(v, L"bl")) g_homepos = 2;
            else if (!lstrcmpi(v, L"br")) g_homepos = 3;
            else if (!lstrcmpi(v, L"tc")) g_homepos = 4;
            else if (!lstrcmpi(v, L"bc")) g_homepos = 5;
            continue;
        }
        if (starts_with(line, L"@homekey=")) {
            int v = parse_num(line + 9);
            if (v > 0 && v < 255)
                g_homekey = v;
            continue;
        }
        if (starts_with(line, L"@homebutton=")) {
            g_homebtn_on = (lstrcmpi(line + 12, L"off") != 0 && lstrcmpi(line + 12, L"0") != 0);
            continue;
        }
        if (starts_with(line, L"@activesync=")) {
            lstrcpyn(g_as_args, line + 12, 24);
            continue;
        }
        if (starts_with(line, L"@framems=")) {
            int v = parse_num(line + 9);
            g_frame_ms = (DWORD)(v < 100 ? 100 : v);
            continue;
        }
        if (starts_with(line, L"@framesecs=")) {
            int v = parse_num(line + 11);
            g_frame_ms = (DWORD)(v < 1 ? 1 : v) * 1000;
            continue;
        }
        if (starts_with(line, L"@theme=")) {
            const WCHAR *v = line + 7;
            if (!lstrcmpi(v, L"pink")) g_theme = 0;
            else if (!lstrcmpi(v, L"rosegold")) g_theme = 1;
            else if (!lstrcmpi(v, L"aero")) g_theme = 2;
            else if (!lstrcmpi(v, L"midnight")) g_theme = 3;
            continue;
        }
        if (starts_with(line, L"@filetheme=")) {
            ft_add(line + 11);
            continue;
        }
        if (starts_with(line, L"@sounds=")) {
            g_sndon = line[8] != L'0';
            continue;
        }
        if (starts_with(line, L"@tiles=")) {
            const WCHAR *v = line + 7;
            if (!lstrcmpi(v, L"3x2")) { g_cols = 3; g_rows = 2; }
            else if (!lstrcmpi(v, L"4x3")) { g_cols = 4; g_rows = 3; }
            g_per = g_cols * g_rows;
            continue;
        }
        if (starts_with(line, L"@widgets=")) {
            g_widgets = (lstrcmpi(line + 9, L"off") != 0);
            continue;
        }
        if (starts_with(line, L"@startpage=")) {
            g_startw = (lstrcmpi(line + 11, L"tiles") != 0);
            continue;
        }
        if (starts_with(line, L"@style=")) {
            g_glass = (lstrcmpi(line + 7, L"solid") != 0);
            continue;
        }
        if (starts_with(line, L"@videoplayer=")) {
            g_vidpref = (!lstrcmpi(line + 13, L"coreplayer")) ? 2 : 0;
            continue;
        }
        if (starts_with(line, L"@homeevent=")) {
            g_use2nd = (lstrcmpi(line + 11, L"off") != 0);
            continue;
        }
        if (starts_with(line, L"@video=")) {
            lstrcpyn(g_videoapp, line + 7, 100);
            continue;
        }
        if (line[0] == L'#' || !p1)
            continue;
        *p1 = 0;
        if (p2) *p2 = 0;
        add_tile(line, p1 + 1, p2 ? p2 + 1 : NULL, A_RUN, I_APP, g_ntiles);
    }
}

/* ============================================================================================
 * SECTION 08 - FINDING PROGRAMS AND BUILDING THE TILE LIST
 * What it does : find_prog/find_any look for programs on the card; build_tiles makes the tile
 *               list; tiles.txt keeps the order.
 * Main parts   : file_exists, find_prog, find_any, build_tiles
 ============================================================================================= */

static BOOL file_exists(const WCHAR *p)
{
    return GetFileAttributes(p) != 0xFFFFFFFF;
}

/* looks for a program in the usual folders on the card and in the flash disk */
static BOOL find_prog(const WCHAR *rel, WCHAR *out)
{
    static const WCHAR *bases[] = { L"\\Storage Card\\Important programs", L"\\Storage Card",
        L"\\My Flash Disk\\Storage Card\\Important programs", L"\\My Flash Disk\\Storage Card",
        L"\\My Flash Disk\\Important programs", L"\\My Flash Disk", L"\\Windows", NULL };
    int i;
    for (i = 0; bases[i]; i++) {
        wsprintf(out, L"%s\\%s", bases[i], rel);
        if (file_exists(out))
            return TRUE;
    }
    return FALSE;
}

/* the programs you like are looked for directly in "Important programs" (SD card or My Flash Disk) */
static BOOL find_any(const WCHAR *a, const WCHAR *b, WCHAR *out)
{
    return find_prog(a, out) || find_prog(b, out);
}

static void tiles_txt_sync(void);
static void build_tiles(void)
{
    WCHAR p[100];

    /* first screen: media and the programs you reach for most */
    add_tile(L"Photos",   NULL, NULL, A_FRAME,   I_PHOTO,  5);
    add_tile(L"Videos",   NULL, NULL, A_VIDEO,   I_VIDEO,  0);
    add_tile(L"Music",    L"\\Windows\\MP3Player.exe", NULL, A_RUN, I_MUSIC, 6);
    if (find_any(L"PocketArtist.exe", L"PocketArtist\\PocketArtist.exe", p))
        add_tile(L"Paint", p, NULL, A_RUN, I_PAINT, 5);
    if (find_any(L"Solitaire2.exe", L"Solitaire\\Solitaire2.exe", p))
        add_tile(L"Solitaire", p, NULL, A_RUN, I_CARD, 0);
    if (find_prog(L"PrintScreen.exe", p))
        add_tile(L"Screenshot", p, NULL, A_RUN, I_PHOTO, 2);
    /* second screen */
    if (find_prog(L"ITaskMgr.exe", p))
        add_tile(L"Tasks", p, NULL, A_RUN, I_TASK, 4);
    add_tile(L"Files",    L"\\Windows\\explorer.exe", L"\\Storage Card", A_RUN, I_FOLDER, 4);
    add_tile(L"Clock",    NULL, NULL, A_CLOCK,   I_CLOCK,  1);
    add_tile(L"PC screen", NULL, NULL, A_PC,     I_MON,    3);
    add_tile(L"Set time", NULL, NULL, A_SETTIME, I_CAL,    2);
    add_tile(L"ActiveSync", NULL, L"",        A_SYNC, I_SYNC, 7);
    /* third screen */
    add_tile(L"Taskbar",  NULL, NULL, A_TASKBAR, I_BAR,    1);
    add_tile(L"Desktop",  NULL, NULL, A_DESKTOP, I_HOME,   3);
    add_tile(L"Buttons",  NULL, NULL, A_KEYS,    I_KEYS,   6);
    add_tile(L"Themes",   NULL, NULL, A_THEME,   I_THEME,  3);
    add_tile(L"Settings",    NULL, NULL, A_SETTING, I_THEME,    3);
    add_tile(L"Suspend",  NULL, NULL, A_SUSPEND, I_POWER,  5);
    add_tile(L"Restart",  NULL, NULL, A_RESTART, I_RESTART, 0);
    load_config();
    tiles_txt_sync();
}

/* ============================================================================================
 * SECTION 09 - TILE GRID, PAGES, TOUCH HIT TEST
 * What it does : Where each tile sits (4 x 3 grid), pages, which tile was touched. Contains DEAD
 *               carousel code (car_*), to be removed.
 * Main parts   : tile_rect, page_count, total_pages, tile_page, car_active, car_hit, car_step,
 *               tile_at, change_page
 ============================================================================================= */

static void tile_rect(int slot, RECT *rc)
{
    int col = slot % g_cols, row = slot / g_cols;
    int w = (SCR_W - GAP * (g_cols + 1)) / g_cols;
    int h = (SCR_H - BAR_H - FOOT_H - GAP * (g_rows + 1)) / g_rows;
    rc->left = GAP + col * (w + GAP);
    rc->top = BAR_H + GAP + row * (h + GAP);
    rc->right = rc->left + w;
    rc->bottom = rc->top + h;
}

static int page_count(void)                     /* pages of tiles */
{
    if (g_th->layout == 1)                      /* the carousel is a single page */
        return g_ntiles > 0 ? 1 : 0;
    return (g_ntiles + g_per - 1) / g_per;
}

static int total_pages(void)                    /* plus the home page of widgets */
{
    return page_count() + g_wpage;
}

static int tile_page(void)                      /* -1 while the home page is showing */
{
    return g_page - g_wpage;
}

/* ---- Rose gold "Atelier" carousel: one big card, the neighbours peek in from the sides ---- */
#define CAR_L 104
#define CAR_T 60
#define CAR_R 216
#define CAR_B 200

static int car_active(void)
{
    return g_th->layout == 1 && tile_page() >= 0 && g_ntiles > 0;
}

static int car_hit(int x, int y)                /* 0 = centre card, -1 / 1 = side cards, 99 = nothing */
{
    if (x >= CAR_L && x < CAR_R && y >= CAR_T && y < CAR_B)
        return 0;
    if (y >= 70 && y < 196) {
        if (x < CAR_L - 30)
            return -1;
        if (x >= CAR_R + 30)
            return 1;
    }
    return 99;
}

static void car_step(int d)                     /* past either end of the cards you land back on Home */
{
    if (d > 0) {
        if (g_car < g_ntiles - 1)
            g_car++;
        else if (g_wpage)
            g_page = 0;
    } else {
        if (g_car > 0)
            g_car--;
        else if (g_wpage)
            g_page = 0;
    }
}

static int tile_at(int x, int y)
{
    int slot;
    RECT rc;
    if (tile_page() < 0)
        return -1;
    if (g_th->layout == 1)
        return car_hit(x, y) == 0 ? g_car : -1;
    for (slot = 0; slot < g_per; slot++) {
        int idx = tile_page() * g_per + slot;
        if (idx >= g_ntiles)
            break;
        tile_rect(slot, &rc);
        if (x >= rc.left && x < rc.right && y >= rc.top && y < rc.bottom)
            return idx;
    }
    return -1;
}

static void change_page(int d)
{
    int n = total_pages();
    if (n > 1) {
        g_page = (g_page + d + n) % n;
        snd_play(1);
    }
}

/* ---- the floating "home" button and app killing ---- */
typedef struct {
    DWORD dwSize, cntUsage, th32ProcessID, th32DefaultHeapID, th32ModuleID, cntThreads,
          th32ParentProcessID;
    LONG pcPriClassBase;
    DWORD dwFlags;
    WCHAR szExeFile[MAX_PATH];
    DWORD th32MemoryBase, th32AccessKey;
} PE32W;
typedef HANDLE (WINAPI *PFN_SNAP)(DWORD, DWORD);
typedef BOOL (WINAPI *PFN_PROC)(HANDLE, PE32W *);
typedef BOOL (WINAPI *PFN_CLOSESNAP)(HANDLE);

