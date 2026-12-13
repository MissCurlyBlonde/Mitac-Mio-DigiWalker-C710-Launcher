/* ============================================================================================
 * SECTION 05 - DRAWING PRIMITIVES
 * What it does : Bitmaps (make_dib16), boxes, text with shadow, rounded rectangles, ellipses,
 *               polygons, gradients: everything else draws with these.
 * Main parts   : dib16_only, make_dib16, box, text, shadowed, ink_on, ink_off, rrect, ell, poly,
 *               seg, grad_rrect
 ============================================================================================= */

/* 16-bit bitmaps whose pixels we can write to directly */
static HBITMAP dib16_only(HDC like, int w, int h, BYTE **pbits)
{
    BITMAPINFO bi;
    void *bits = NULL;
    HBITMAP bm;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 16;
    bi.bmiHeader.biCompression = BI_RGB;
    bm = CreateDIBSection(like, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm || !bits)
        return NULL;
    *pbits = (BYTE *)bits;
    return bm;
}

static HBITMAP make_dib16(HDC like, int w, int h, HDC *pdc, HGDIOBJ *pold, BYTE **pbits)
{
    HBITMAP bm = dib16_only(like, w, h, pbits);
    if (!bm)
        return NULL;
    *pdc = CreateCompatibleDC(like);
    *pold = SelectObject(*pdc, bm);
    return bm;
}

/* fast solid rectangle without creating a brush */
static void box(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    SetBkColor(dc, c);
    ExtTextOut(dc, l, t, ETO_OPAQUE, &rc, NULL, 0, NULL);
}

static void text(HDC dc, HFONT f, COLORREF c, const WCHAR *s,
                 int l, int t, int r, int b, UINT fmt)
{
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawText(dc, s, -1, &rc, fmt);
}

static void shadowed(HDC dc, HFONT f, COLORREF c, const WCHAR *s,
                     int l, int t, int r, int b, UINT fmt)
{
    text(dc, f, RGB(0, 0, 0), s, l + 1, t + 1, r + 1, b + 1, fmt);
    text(dc, f, c, s, l, t, r, b, fmt);
}

/* ---- shape drawing ---- */
typedef struct {
    HGDIOBJ op, ob, np, nb;
    int ownp, ownb;
} Ink;

static void ink_on(HDC dc, Ink *k, COLORREF fill, COLORREF line, int lw)
{
    if (line == NONE) {
        k->np = GetStockObject(NULL_PEN);
        k->ownp = 0;
    } else {
        k->np = CreatePen(PS_SOLID, lw < 1 ? 1 : lw, line);
        k->ownp = 1;
    }
    if (fill == NONE) {
        k->nb = GetStockObject(NULL_BRUSH);
        k->ownb = 0;
    } else {
        k->nb = CreateSolidBrush(fill);
        k->ownb = 1;
    }
    k->op = SelectObject(dc, k->np);
    k->ob = SelectObject(dc, k->nb);
}

static void ink_off(HDC dc, Ink *k)
{
    SelectObject(dc, k->op);
    SelectObject(dc, k->ob);
    if (k->ownp) DeleteObject(k->np);
    if (k->ownb) DeleteObject(k->nb);
}

static void rrect(HDC dc, int l, int t, int r, int b, int rad, COLORREF fill, COLORREF line)
{
    Ink k;
    ink_on(dc, &k, fill, line, 1);
    RoundRect(dc, l, t, r, b, rad * 2, rad * 2);
    ink_off(dc, &k);
}

static void ell(HDC dc, int l, int t, int r, int b, COLORREF fill, COLORREF line)
{
    Ink k;
    ink_on(dc, &k, fill, line, 1);
    Ellipse(dc, l, t, r, b);
    ink_off(dc, &k);
}

static void poly(HDC dc, const POINT *p, int n, COLORREF fill)
{
    Ink k;
    ink_on(dc, &k, fill, NONE, 1);
    Polygon(dc, p, n);
    ink_off(dc, &k);
}

static void seg(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w)
{
    Ink k;
    ink_on(dc, &k, NONE, c, w);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    ink_off(dc, &k);
}

/* rounded rectangle with a vertical gradient (radius 8, drawn row by row) */
static void grad_rrect(HDC dc, int l, int t, int r, int b, COLORREF c1, COLORREF c2)
{
    static const int inset[8] = { 5, 3, 2, 1, 1, 0, 0, 0 };
    int h = b - t, y;
    for (y = 0; y < h; y++) {
        int in = 0;
        if (y < 8) in = inset[y];
        else if (h - 1 - y < 8) in = inset[h - 1 - y];
        box(dc, l + in, t + y, r - in, t + y + 1, lerp(c1, c2, y, h > 1 ? h - 1 : 1));
    }
}

/* ============================================================================================
 * SECTION 06 - TILE ICONS (vector glyphs)
 * What it does : The small icons drawn by code for the built-in tiles (photo, clock, calendar,
 *               folder, music, monitor, power, restart...).
 * Main parts   : icon_photo, icon_clock, icon_cal, icon_folder, icon_bar, icon_home, icon_grid,
 *               icon_music, icon_monitor, icon_video, icon_sync, icon_keys ... (+11 more)
 ============================================================================================= */

/* ---- icons: drawn in a roughly 40x40 box centred on cx, cy ---- */
static void icon_photo(HDC dc, int cx, int cy, COLORREF dk)
{
    POINT m[5];
    rrect(dc, cx - 19, cy - 15, cx + 19, cy + 15, 4, RGB(255, 255, 255), NONE);
    box(dc, cx - 15, cy - 11, cx + 15, cy + 11, dk);
    ell(dc, cx + 3, cy - 9, cx + 11, cy - 1, RGB(255, 236, 160), NONE);
    m[0].x = cx - 15; m[0].y = cy + 11;
    m[1].x = cx - 6;  m[1].y = cy - 2;
    m[2].x = cx + 1;  m[2].y = cy + 6;
    m[3].x = cx + 7;  m[3].y = cy + 1;
    m[4].x = cx + 15; m[4].y = cy + 11;
    poly(dc, m, 5, RGB(236, 242, 252));
}

static void icon_clock(HDC dc, int cx, int cy, COLORREF dk)
{
    ell(dc, cx - 19, cy - 19, cx + 19, cy + 19, RGB(255, 255, 255), NONE);
    ell(dc, cx - 15, cy - 15, cx + 15, cy + 15, dk, NONE);
    seg(dc, cx, cy - 13, cx, cy - 10, RGB(255, 255, 255), 2);
    seg(dc, cx, cy + 10, cx, cy + 13, RGB(255, 255, 255), 2);
    seg(dc, cx - 13, cy, cx - 10, cy, RGB(255, 255, 255), 2);
    seg(dc, cx + 10, cy, cx + 13, cy, RGB(255, 255, 255), 2);
    seg(dc, cx, cy, cx, cy - 9, RGB(255, 255, 255), 2);
    seg(dc, cx, cy, cx + 7, cy + 4, RGB(255, 255, 255), 2);
    ell(dc, cx - 2, cy - 2, cx + 3, cy + 3, RGB(255, 255, 255), NONE);
}

static void icon_cal(HDC dc, int cx, int cy, COLORREF dk)
{
    int r, c;
    rrect(dc, cx - 18, cy - 16, cx + 18, cy + 18, 4, RGB(255, 255, 255), NONE);
    rrect(dc, cx - 18, cy - 16, cx + 18, cy - 4, 4, dk, NONE);
    box(dc, cx - 18, cy - 9, cx + 18, cy - 4, dk);
    seg(dc, cx - 9, cy - 20, cx - 9, cy - 12, RGB(255, 255, 255), 3);
    seg(dc, cx + 9, cy - 20, cx + 9, cy - 12, RGB(255, 255, 255), 3);
    for (r = 0; r < 2; r++)
        for (c = 0; c < 3; c++)
            box(dc, cx - 13 + c * 10, cy + 1 + r * 9, cx - 13 + c * 10 + 7, cy + 1 + r * 9 + 6, dk);
}

static void icon_folder(HDC dc, int cx, int cy, COLORREF lt)
{
    rrect(dc, cx - 19, cy - 15, cx - 1, cy - 4, 3, RGB(255, 255, 255), NONE);
    rrect(dc, cx - 19, cy - 8, cx + 19, cy + 16, 4, RGB(255, 255, 255), NONE);
    rrect(dc, cx - 19, cy - 3, cx + 19, cy + 16, 4, lt, NONE);
    box(dc, cx - 19, cy - 3, cx + 19, cy + 2, lt);
}

static void icon_bar(HDC dc, int cx, int cy, COLORREF dk, COLORREF lt)
{
    rrect(dc, cx - 19, cy - 15, cx + 19, cy + 15, 4, RGB(255, 255, 255), NONE);
    box(dc, cx - 15, cy - 11, cx + 15, cy + 7, dk);
    box(dc, cx - 15, cy + 8, cx + 15, cy + 11, lt);
    box(dc, cx - 14, cy + 9, cx - 10, cy + 11, RGB(255, 255, 255));
    box(dc, cx - 11, cy - 8, cx + 1, cy - 2, lt);
}

static void icon_home(HDC dc, int cx, int cy, COLORREF dk)
{
    POINT m[3];
    m[0].x = cx - 21; m[0].y = cy - 1;
    m[1].x = cx;      m[1].y = cy - 19;
    m[2].x = cx + 21; m[2].y = cy - 1;
    poly(dc, m, 3, RGB(255, 255, 255));
    rrect(dc, cx - 15, cy - 3, cx + 15, cy + 17, 3, RGB(255, 255, 255), NONE);
    box(dc, cx - 4, cy + 5, cx + 5, cy + 17, dk);
}

static void icon_grid(HDC dc, int cx, int cy, COLORREF lt)
{
    rrect(dc, cx - 18, cy - 18, cx - 2, cy - 2, 4, RGB(255, 255, 255), NONE);
    rrect(dc, cx + 2,  cy - 18, cx + 18, cy - 2, 4, RGB(255, 255, 255), NONE);
    rrect(dc, cx - 18, cy + 2,  cx - 2,  cy + 18, 4, RGB(255, 255, 255), NONE);
    rrect(dc, cx + 2,  cy + 2,  cx + 18, cy + 18, 4, lt, NONE);
}

static void icon_music(HDC dc, int cx, int cy)
{
    POINT m[4];
    COLORREF w = RGB(255, 255, 255);
    ell(dc, cx - 16, cy + 5, cx - 4, cy + 15, w, NONE);
    ell(dc, cx + 3, cy + 2, cx + 15, cy + 12, w, NONE);
    seg(dc, cx - 5, cy + 10, cx - 5, cy - 14, w, 3);
    seg(dc, cx + 14, cy + 7, cx + 14, cy - 17, w, 3);
    m[0].x = cx - 5;  m[0].y = cy - 14;
    m[1].x = cx + 14; m[1].y = cy - 18;
    m[2].x = cx + 14; m[2].y = cy - 10;
    m[3].x = cx - 5;  m[3].y = cy - 6;
    poly(dc, m, 4, w);
}

static void icon_monitor(HDC dc, int cx, int cy, COLORREF dk, COLORREF lt)
{
    rrect(dc, cx - 20, cy - 17, cx + 20, cy + 9, 4, RGB(255, 255, 255), NONE);
    box(dc, cx - 16, cy - 13, cx + 16, cy + 5, dk);
    box(dc, cx - 12, cy - 9, cx - 1, cy - 2, lt);
    box(dc, cx + 2, cy - 9, cx + 12, cy - 5, lt);
    box(dc, cx - 3, cy + 9, cx + 4, cy + 14, RGB(255, 255, 255));
    rrect(dc, cx - 11, cy + 14, cx + 11, cy + 18, 2, RGB(255, 255, 255), NONE);
}

static void icon_video(HDC dc, int cx, int cy, COLORREF dk)
{
    POINT m[3];
    rrect(dc, cx - 20, cy - 15, cx + 20, cy + 15, 5, RGB(255, 255, 255), NONE);
    box(dc, cx - 16, cy - 11, cx + 16, cy + 11, dk);
    m[0].x = cx - 5; m[0].y = cy - 8;
    m[1].x = cx - 5; m[1].y = cy + 8;
    m[2].x = cx + 9; m[2].y = cy;
    poly(dc, m, 3, RGB(255, 255, 255));
}

static void icon_sync(HDC dc, int cx, int cy)
{
    POINT a[3], b[3];
    Ink k;
    ink_on(dc, &k, NONE, RGB(255, 255, 255), 4);
    Ellipse(dc, cx - 14, cy - 14, cx + 14, cy + 14);
    ink_off(dc, &k);
    a[0].x = cx + 8;  a[0].y = cy - 21;
    a[1].x = cx + 20; a[1].y = cy - 11;
    a[2].x = cx + 6;  a[2].y = cy - 7;
    poly(dc, a, 3, RGB(255, 255, 255));
    b[0].x = cx - 8;  b[0].y = cy + 21;
    b[1].x = cx - 20; b[1].y = cy + 11;
    b[2].x = cx - 6;  b[2].y = cy + 7;
    poly(dc, b, 3, RGB(255, 255, 255));
}

static void icon_keys(HDC dc, int cx, int cy, COLORREF dk)
{
    rrect(dc, cx - 20, cy - 15, cx + 20, cy + 15, 6, RGB(255, 255, 255), NONE);
    box(dc, cx - 15, cy - 10, cx + 5, cy + 10, dk);
    ell(dc, cx + 9, cy - 4, cx + 17, cy + 4, dk, NONE);
    ell(dc, cx + 11, cy - 2, cx + 15, cy + 2, RGB(255, 255, 255), NONE);
}

static void icon_task(HDC dc, int cx, int cy, COLORREF dk)
{
    COLORREF w = RGB(255, 255, 255);
    rrect(dc, cx - 20, cy - 16, cx + 20, cy + 16, 5, w, NONE);
    box(dc, cx - 15, cy - 11, cx + 15, cy + 11, dk);
    box(dc, cx - 11, cy + 2, cx - 6, cy + 9, w);
    box(dc, cx - 3, cy - 5, cx + 2, cy + 9, w);
    box(dc, cx + 6, cy - 9, cx + 11, cy + 9, w);
}

static void icon_paint(HDC dc, int cx, int cy, COLORREF dk)
{
    ell(dc, cx - 20, cy - 16, cx + 20, cy + 16, RGB(255, 255, 255), NONE);
    ell(dc, cx + 5, cy + 4, cx + 15, cy + 13, dk, NONE);
    ell(dc, cx - 15, cy - 4, cx - 8, cy + 3, RGB(232, 70, 120), NONE);
    ell(dc, cx - 6, cy - 12, cx + 1, cy - 5, RGB(255, 190, 60), NONE);
    ell(dc, cx + 6, cy - 9, cx + 13, cy - 2, RGB(80, 170, 230), NONE);
}

static void icon_card(HDC dc, int cx, int cy)
{
    POINT m[4];
    rrect(dc, cx - 15, cy - 19, cx + 15, cy + 19, 4, RGB(255, 255, 255), NONE);
    m[0].x = cx;      m[0].y = cy - 9;
    m[1].x = cx + 9;  m[1].y = cy + 1;
    m[2].x = cx;      m[2].y = cy + 11;
    m[3].x = cx - 9;  m[3].y = cy + 1;
    poly(dc, m, 4, RGB(214, 44, 96));
    box(dc, cx - 11, cy - 15, cx - 7, cy - 11, RGB(214, 44, 96));
}

static void icon_theme(HDC dc, int cx, int cy)
{
    ell(dc, cx - 20, cy - 4, cx + 2, cy + 18, RGB(255, 255, 255), NONE);
    ell(dc, cx - 11, cy - 18, cx + 11, cy + 4, C_ACCENT, NONE);
    ell(dc, cx - 2, cy - 4, cx + 20, cy + 18, C_DATE, NONE);
    ell(dc, cx - 8, cy - 2, cx + 6, cy + 12, RGB(255, 255, 255), NONE);
}

static void icon_app(HDC dc, int cx, int cy, COLORREF dk, const WCHAR *name)
{
    WCHAR s[2];
    s[0] = name[0] ? name[0] : L'?';
    s[1] = 0;
    rrect(dc, cx - 18, cy - 18, cx + 18, cy + 18, 8, RGB(255, 255, 255), NONE);
    text(dc, f_letter, dk, s, cx - 18, cy - 18, cx + 18, cy + 18,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* sine and cosine of 0, 15, 30 ... 345 degrees, times 100 (angles run clockwise from the top) */
static const int g_sin15[24] = { 0, 26, 50, 71, 87, 97, 100, 97, 87, 71, 50, 26, 0, -26, -50, -71, -87, -97, -100, -97, -87, -71, -50, -26 };
static const int g_cos15[24] = { 100, 97, 87, 71, 50, 26, 0, -26, -50, -71, -87, -97, -100, -97, -87, -71, -50, -26, 0, 26, 50, 71, 87, 97 };

static void arc_pieces(HDC dc, int cx, int cy, int r, int from, int to, int w)
{
    int i;
    for (i = from; i < to; i++)
        seg(dc, cx + r * g_sin15[i % 24] / 100, cy - r * g_cos15[i % 24] / 100,
            cx + r * g_sin15[(i + 1) % 24] / 100, cy - r * g_cos15[(i + 1) % 24] / 100,
            RGB(255, 255, 255), w);
}

static void icon_power(HDC dc, int cx, int cy)
{
    arc_pieces(dc, cx, cy + 2, 16, 3, 21, 4);                       /* the ring, open at the top */
    seg(dc, cx, cy - 20, cx, cy - 3, RGB(255, 255, 255), 5);       /* the bar */
}

static void icon_restart(HDC dc, int cx, int cy)
{
    POINT a[3];
    arc_pieces(dc, cx, cy, 15, 4, 22, 4);                           /* 60 to 330 degrees */
    a[0].x = cx + 2;  a[0].y = cy - 18;                            /* arrow head, pointing clockwise */
    a[1].x = cx - 3;  a[1].y = cy - 6;
    a[2].x = cx - 11; a[2].y = cy - 20;
    poly(dc, a, 3, RGB(255, 255, 255));
}

static void draw_icon(HDC dc, const Tile *t, int cx, int cy)
{
    COLORREF dk = g_cbot[t->color];
    COLORREF lt = lerp(g_ctop[t->color], RGB(255, 255, 255), 55, 100);
    switch (t->icon) {
    case I_PHOTO:  icon_photo(dc, cx, cy, dk); break;
    case I_CLOCK:  icon_clock(dc, cx, cy, dk); break;
    case I_CAL:    icon_cal(dc, cx, cy, dk); break;
    case I_FOLDER: icon_folder(dc, cx, cy, lt); break;
    case I_BAR:    icon_bar(dc, cx, cy, dk, lt); break;
    case I_HOME:   icon_home(dc, cx, cy, dk); break;
    case I_GRID:   icon_grid(dc, cx, cy, lt); break;
    case I_MUSIC:  icon_music(dc, cx, cy); break;
    case I_MON:    icon_monitor(dc, cx, cy, dk, lt); break;
    case I_VIDEO:  icon_video(dc, cx, cy, dk); break;
    case I_SYNC:   icon_sync(dc, cx, cy); break;
    case I_KEYS:   icon_keys(dc, cx, cy, dk); break;
    case I_TASK:   icon_task(dc, cx, cy, dk); break;
    case I_PAINT:  icon_paint(dc, cx, cy, dk); break;
    case I_CARD:   icon_card(dc, cx, cy); break;
    case I_THEME:  icon_theme(dc, cx, cy); break;
    case I_POWER:  icon_power(dc, cx, cy); break;
    case I_RESTART: icon_restart(dc, cx, cy); break;
    default:       icon_app(dc, cx, cy, dk, t->name); break;
    }
}

static void set_mode(int m);
static BYTE *read_bmp(const WCHAR *path, int *pw, int *ph, int *pbpp, int *ptd, DWORD *poff);
static void draw_bg(HDC dc);
static void draw_topbar(HDC dc, const WCHAR *title);
static void draw_topbar_ex(HDC dc, const WCHAR *title, int mode);

static void redraw(void)
{
    if (g_wnd)
        InvalidateRect(g_wnd, NULL, FALSE);
}

static DWORD g_toast_t0 = 0;

static void toast(const WCHAR *s)
{
    lstrcpyn(g_toast, s, 48);
    g_toast_t0 = GetTickCount();
    g_toast_until = g_toast_t0 + 4500;
    redraw();
}

