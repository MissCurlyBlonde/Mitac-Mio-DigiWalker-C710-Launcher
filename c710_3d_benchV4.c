#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define FP_SHIFT 16
#define FP_ONE   (1 << FP_SHIFT)

#define GRID_N   20
#define GRID_VERTS (GRID_N * GRID_N)
#define GRID_TRIS  ((GRID_N - 1) * (GRID_N - 1) * 2)

typedef struct {
    int32_t x, y, z;
} Vec3;

typedef struct {
    int x, y;
    int32_t z;
} ScreenPt;

typedef struct {
    int i0, i1, i2;
    uint16_t color;
} Tri;

static HDC      g_memDC   = NULL;
static HBITMAP  g_dibBmp  = NULL;
static HBITMAP  g_oldBmp  = NULL;
static uint16_t *g_fb     = NULL;
static uint16_t g_zbuf[SCREEN_W * SCREEN_H];

static int32_t  g_sin[256];
static int32_t  g_cos[256];

static Vec3     g_terrainVerts[GRID_VERTS];
static Tri      g_terrainTris[GRID_TRIS];
static ScreenPt g_projVerts[GRID_VERTS];

static Vec3     g_carVerts[16];
static Tri      g_carTris[24];
static ScreenPt g_carProj[16];

static int      g_yaw       = 28;
static int      g_pitch     = 34;
static int32_t  g_zoom      = 340;
static int      g_autoSpin  = 1;
static int      g_wireframe = 0;
static int      g_dragging  = 0;
static int      g_lastX     = 0;
static int      g_lastY     = 0;

static DWORD    g_fps       = 0;
static DWORD    g_frameMs   = 0;
static int      g_drawnTris = 0;
static int      g_totalTris = 0;

static void WriteLog(const char *msg) {
    FILE *f = fopen("\\Storage Card\\c710_3d_log.txt", "a");
    if (!f) f = fopen("\\Temp\\c710_3d_log.txt", "a");
    if (f) {
        fprintf(f, "[%lu] %s\r\n", (unsigned long)GetTickCount(), msg);
        fclose(f);
    }
}

static uint16_t MakeRGB565(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t ShadeRGB565(uint16_t c, int shade256) {
    int r = ((c >> 11) & 0x1F) * shade256 >> 8;
    int g = ((c >> 5)  & 0x3F) * shade256 >> 8;
    int b = (c & 0x1F) * shade256 >> 8;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void InitTrig(void) {
    /* Bhaskara / parabolic integer sine approximation mapped to 256 steps */
    int i;
    for (i = 0; i < 256; i++) {
        int a = i & 255;
        int sign = 1;
        int x, num, den;
        if (a >= 128) {
            sign = -1;
            a -= 128;
        }
        if (a > 64) a = 128 - a;
        /* a in [0..64], representing [0..pi/2] */
        x = (a * 180) >> 6; /* degrees 0..90 */
        num = 4 * x * (180 - x);
        den = 40500 - x * (180 - x);
        g_sin[i] = sign * (int32_t)(((int64_t)num << FP_SHIFT) / den);
    }
    for (i = 0; i < 256; i++) {
        g_cos[i] = g_sin[(i + 64) & 255];
    }
}

static int32_t IntSqrt(int32_t v) {
    int32_t res = 0;
    int32_t bit = 1 << 30;
    if (v <= 0) return 0;
    while (bit > v) bit >>= 2;
    while (bit != 0) {
        if (v >= res + bit) {
            v -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static void InitCarpathianScene(void) {
    int gz, gx, idx = 0, tidx = 0;
    for (gz = 0; gz < GRID_N; gz++) {
        for (gx = 0; gx < GRID_N; gx++) {
            int32_t wx = (gx - GRID_N / 2) * 18;
            int32_t wz = (gz - GRID_N / 2) * 18;
            int32_t d1 = (wx + 65) * (wx + 65) + (wz + 45) * (wz + 45);
            int32_t d2 = (wx - 70) * (wx - 70) + (wz - 40) * (wz - 40);
            int32_t d3 = (wx - 10) * (wx - 10) + (wz + 80) * (wz + 80);
            int32_t h1 = 92 - (IntSqrt(d1) * 7) / 10;
            int32_t h2 = 78 - (IntSqrt(d2) * 6) / 10;
            int32_t h3 = 64 - (IntSqrt(d3) * 6) / 10;
            int32_t wy = 0;
            if (h1 > wy) wy = h1;
            if (h2 > wy) wy = h2;
            if (h3 > wy) wy = h3;
            /* Carve a central valley road along wx near 0 */
            if (wx > -24 && wx < 24) {
                wy = (wy * (wx < 0 ? -wx : wx)) / 24;
            }
            g_terrainVerts[idx].x = wx;
            g_terrainVerts[idx].y = wy;
            g_terrainVerts[idx].z = wz;
            idx++;
        }
    }

    for (gz = 0; gz < GRID_N - 1; gz++) {
        for (gx = 0; gx < GRID_N - 1; gx++) {
            int i0 = gz * GRID_N + gx;
            int i1 = i0 + 1;
            int i2 = i0 + GRID_N;
            int i3 = i2 + 1;
            int32_t avgH = (g_terrainVerts[i0].y + g_terrainVerts[i1].y +
                            g_terrainVerts[i2].y + g_terrainVerts[i3].y) >> 2;
            int32_t avgX = (g_terrainVerts[i0].x + g_terrainVerts[i1].x) >> 1;
            uint16_t baseCol;

            if (avgX > -16 && avgX < 16 && avgH < 8) {
                baseCol = MakeRGB565(75, 80, 90);     /* Asphalt valley road */
            } else if (avgH > 54) {
                baseCol = MakeRGB565(238, 244, 252);  /* Carpathian snow peaks */
            } else if (avgH > 32) {
                baseCol = MakeRGB565(128, 134, 144);  /* Alpine granite ridge */
            } else if (avgH > 10) {
                baseCol = MakeRGB565(42, 118, 56);    /* Pine forest slopes */
            } else {
                baseCol = MakeRGB565(64, 148, 68);    /* Valley meadow */
            }

            g_terrainTris[tidx].i0 = i0;
            g_terrainTris[tidx].i1 = i2;
            g_terrainTris[tidx].i2 = i1;
            g_terrainTris[tidx].color = ShadeRGB565(baseCol, 245);
            tidx++;

            g_terrainTris[tidx].i0 = i1;
            g_terrainTris[tidx].i1 = i2;
            g_terrainTris[tidx].i2 = i3;
            g_terrainTris[tidx].color = ShadeRGB565(baseCol, 210);
            tidx++;
        }
    }

    /* Low-poly Crimson Supercar centered on the valley road */
    {
        Vec3 cv[16] = {
            {-11,  3, -24}, { 11,  3, -24}, { 11,  3,  24}, {-11,  3,  24}, /* 0..3 lower chassis */
            {-10, 10, -22}, { 10, 10, -22}, { 10, 11,  22}, {-10, 11,  22}, /* 4..7 beltline */
            { -8, 17,  -7}, {  8, 17,  -7}, {  8, 17,  11}, { -8, 17,  11}, /* 8..11 cabin roof */
            {-12,  0, -15}, { 12,  0, -15}, { 12,  0,  15}, {-12,  0,  15}  /* 12..15 wheel hubs */
        };
        int ct[24][4] = {
            {4, 5, 8, 0}, {5, 9, 8, 0},     /* Windshield */
            {8, 9, 10, 1}, {8, 10, 11, 1},  /* Roof */
            {11, 10, 6, 2}, {11, 6, 7, 2},  /* Rear engine deck */
            {0, 1, 5, 1}, {0, 5, 4, 1},     /* Front bumper */
            {3, 7, 6, 1}, {3, 6, 2, 1},     /* Rear diffuser */
            {0, 4, 7, 3}, {0, 7, 3, 3},     /* Left body side */
            {1, 2, 6, 3}, {1, 6, 5, 3},     /* Right body side */
            {4, 8, 11, 2}, {4, 11, 7, 2},   /* Left side glass */
            {5, 6, 10, 2}, {5, 10, 9, 2},   /* Right side glass */
            {12, 13, 1, 4}, {12, 1, 0, 4},  /* Front axle */
            {15, 3, 2, 4}, {15, 2, 14, 4},  /* Rear axle */
            {0, 3, 2, 4}, {0, 2, 1, 4}      /* Underbody */
        };
        uint16_t cols[5] = {
            MakeRGB565(45, 70, 95),    /* Tinted glass */
            MakeRGB565(225, 28, 36),   /* Rosso Corsa red */
            MakeRGB565(185, 20, 28),   /* Shaded red */
            MakeRGB565(245, 45, 52),   /* Highlight red */
            MakeRGB565(30, 32, 36)     /* Carbon/tires */
        };
        int k;
        for (k = 0; k < 16; k++) g_carVerts[k] = cv[k];
        for (k = 0; k < 24; k++) {
            g_carTris[k].i0 = ct[k][0];
            g_carTris[k].i1 = ct[k][1];
            g_carTris[k].i2 = ct[k][2];
            g_carTris[k].color = cols[ct[k][3]];
        }
    }
}

static void ProjectPoints(const Vec3 *src, ScreenPt *dst, int count, int32_t offsetZ) {
    int32_t sy = g_sin[g_yaw & 255];
    int32_t cy = g_cos[g_yaw & 255];
    int32_t sp = g_sin[g_pitch & 255];
    int32_t cp = g_cos[g_pitch & 255];
    int i;

    for (i = 0; i < count; i++) {
        int32_t x = src[i].x;
        int32_t y = src[i].y;
        int32_t z = src[i].z + offsetZ;

        /* Rotate around Y (yaw) */
        int32_t rx = (x * cy - z * sy) >> FP_SHIFT;
        int32_t rz = (x * sy + z * cy) >> FP_SHIFT;

        /* Rotate around X (pitch) */
        int32_t ry = (y * cp - rz * sp) >> FP_SHIFT;
        int32_t fz = (y * sp + rz * cp) >> FP_SHIFT;

        fz += g_zoom;
        if (fz < 40) fz = 40;

        dst[i].x = (SCREEN_W / 2) + (int)((rx * 250) / fz);
        dst[i].y = (SCREEN_H / 2 + 18) - (int)((ry * 250) / fz);
        dst[i].z = fz;
    }
}

static void DrawLine565(int x0, int y0, int x1, int y1, uint16_t col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    for (;;) {
        if ((unsigned)x0 < SCREEN_W && (unsigned)y0 < SCREEN_H) {
            g_fb[y0 * SCREEN_W + x0] = col;
        }
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void DrawTriangleZ(ScreenPt p0, ScreenPt p1, ScreenPt p2, uint16_t col) {
    int minX, maxX, minY, maxY, x, y;
    int32_t area;

    /* Back-face culling */
    area = (int32_t)(p1.x - p0.x) * (p2.y - p0.y) - (int32_t)(p1.y - p0.y) * (p2.x - p0.x);
    if (area == 0) return;

    g_drawnTris++;

    if (g_wireframe) {
        DrawLine565(p0.x, p0.y, p1.x, p1.y, col);
        DrawLine565(p1.x, p1.y, p2.x, p2.y, col);
        DrawLine565(p2.x, p2.y, p0.x, p0.y, col);
        return;
    }

    if (area < 0) {
        ScreenPt tmp = p1;
        p1 = p2;
        p2 = tmp;
        area = -area;
    }

    minX = p0.x; if (p1.x < minX) minX = p1.x; if (p2.x < minX) minX = p2.x;
Use code with caution.
maxX = p0.x; if (p1.x > maxX) maxX = p1.x; if (p2.x > maxX) maxX = p2.x;
minY = p0.y; if (p1.y < minY) minY = p1.y; if (p2.y < minY) minY = p2.y;
maxY = p0.y; if (p1.y > maxY) maxY = p1.y; if (p2.y > maxY) maxY = p2.y;
if (minX < 0) minX = 0;
if (minY < 0) minY = 0;
if (maxX >= SCREEN_W) maxX = SCREEN_W - 1;
if (maxY >= SCREEN_H) maxY = SCREEN_H - 1;
if (minX > maxX || minY > maxY) return;
for (y = minY; y <= maxY; y++) {
uint16_t *rowFb = g_fb + y * SCREEN_W;
uint16_t *rowZ  = g_zbuf + y * SCREEN_W;
for (x = minX; x <= maxX; x++) {
int32_t w0 = (int32_t)(p1.x - p0.x) * (y - p0.y) - (int32_t)(p1.y - p0.y) * (x - p0.x);
int32_t w1 = (int32_t)(p2.x - p1.x) * (y - p1.y) - (int32_t)(p2.y - p1.y) * (x - p1.x);
int32_t w2 = (int32_t)(p0.x - p2.x) * (y - p2.y) - (int32_t)(p0.y - p2.y) * (x - p2.x);
if (w0 >= 0 && w1 >= 0 && w2 >= 0) {
uint16_t z = (uint16_t)((p0.z + p1.z + p2.z) / 3);
if (z < rowZ[x]) {
rowZ[x] = z;
rowFb[x] = col;
}
}
}
}
}
static void FillRect565(int x0, int y0, int x1, int y1, uint16_t col) {
int x, y;
if (x0 < 0) x0 = 0;
if (y0 < 0) y0 = 0;
if (x1 > SCREEN_W) x1 = SCREEN_W;
if (y1 > SCREEN_H) y1 = SCREEN_H;
for (y = y0; y < y1; y++) {
uint16_t *row = g_fb + y * SCREEN_W;
for (x = x0; x < x1; x++) row[x] = col;
}
}
static void DrawHudOverlay(HDC hdc) {
WCHAR buf[128];
RECT rc;
HFONT hFont, oldFont;
/* Bottom Touch Control Buttons /
FillRect565(4,   210, 74,  238, MakeRGB565(25, 115, 210)); / AUTO /
FillRect565(80,  210, 150, 238, MakeRGB565(45, 145, 85));  / WIRE /
FillRect565(156, 210, 204, 238, MakeRGB565(70, 80, 95));   / ZOOM- /
FillRect565(208, 210, 256, 238, MakeRGB565(70, 80, 95));   / ZOOM+ /
FillRect565(260, 210, 318, 238, MakeRGB565(215, 32, 32));  / EXIT */
SetBkMode(hdc, TRANSPARENT);
SetTextColor(hdc, RGB(255, 255, 255));
hFont = (HFONT)GetStockObject(SYSTEM_FONT);
oldFont = (HFONT)SelectObject(hdc, hFont);
wsprintfW(buf, L"MIO C710 3D BENCH | %lu FPS (%lu ms) | TRIS: %d/%d",
(unsigned long)g_fps, (unsigned long)g_frameMs, g_drawnTris, g_totalTris);
SetRect(&rc, 6, 4, 316, 22);
DrawTextW(hdc, buf, -1, &rc, DT_LEFT | DT_SINGLELINE);
SetRect(&rc, 4, 210, 74, 238);
DrawTextW(hdc, g_autoSpin ? L"AUTO:ON" : L"AUTO:OFF", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
SetRect(&rc, 80, 210, 150, 238);
DrawTextW(hdc, g_wireframe ? L"WIRE" : L"SOLID", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
SetRect(&rc, 156, 210, 204, 238);
DrawTextW(hdc, L"Z-", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
SetRect(&rc, 208, 210, 256, 238);
DrawTextW(hdc, L"Z+", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
SetRect(&rc, 260, 210, 318, 238);
DrawTextW(hdc, L"EXIT", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
SelectObject(hdc, oldFont);
}
static void RenderFrame(HWND hwnd) {
DWORD t0 = GetTickCount();
int y, i;
HDC hdc;
if (!g_fb || !g_memDC) return;
/* Clear sky gradient and Z-buffer */
for (y = 0; y < SCREEN_H; y++) {
uint16_t sky = MakeRGB565(18 + (y >> 3), 36 + (y >> 2), 78 + (y >> 1));
uint16_t *row = g_fb + y * SCREEN_W;
int x;
for (x = 0; x < SCREEN_W; x++) row[x] = sky;
}
memset(g_zbuf, 0xFF, sizeof(g_zbuf));
g_drawnTris = 0;
g_totalTris = GRID_TRIS + 24;
ProjectPoints(g_terrainVerts, g_projVerts, GRID_VERTS, 0);
for (i = 0; i < GRID_TRIS; i++) {
DrawTriangleZ(g_projVerts[g_terrainTris[i].i0],
g_projVerts[g_terrainTris[i].i1],
g_projVerts[g_terrainTris[i].i2],
g_terrainTris[i].color);
}
ProjectPoints(g_carVerts, g_carProj, 16, 0);
for (i = 0; i < 24; i++) {
DrawTriangleZ(g_carProj[g_carTris[i].i0],
g_carProj[g_carTris[i].i1],
g_carProj[g_carTris[i].i2],
g_carTris[i].color);
}
DrawHudOverlay(g_memDC);
hdc = GetDC(hwnd);
if (hdc) {
BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
ReleaseDC(hwnd, hdc);
}
g_frameMs = GetTickCount() - t0;
if (g_frameMs == 0) g_frameMs = 1;
}
static int InitDisplayBuffer(HWND hwnd) {
struct {
BITMAPINFOHEADER bmiHeader;
DWORD bmiColors[3];
} bmi;
HDC hdc;
memset(&bmi, 0, sizeof(bmi));
bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
bmi.bmiHeader.biWidth       = SCREEN_W;
bmi.bmiHeader.biHeight      = -SCREEN_H; /* Top-down DIB */
bmi.bmiHeader.biPlanes      = 1;
bmi.bmiHeader.biBitCount    = 16;
bmi.bmiHeader.biCompression = BI_BITFIELDS;
bmi.bmiColors[0]            = 0xF800;
bmi.bmiColors[1]            = 0x07E0;
bmi.bmiColors[2]            = 0x001F;
hdc = GetDC(hwnd);
g_memDC = CreateCompatibleDC(hdc);
g_dibBmp = CreateDIBSection(hdc, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, (void **)&g_fb, NULL, 0);
ReleaseDC(hwnd, hdc);
if (!g_memDC || !g_dibBmp || !g_fb) {
WriteLog("ERROR: CreateDIBSection failed!");
return 0;
}
g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_dibBmp);
WriteLog("OK: CreateDIBSection 320x240 RGB565 initialized.");
return 1;
}
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
switch (msg) {
case WM_LBUTTONDOWN: {
int x = LOWORD(lParam);
int y = HIWORD(lParam);
if (y >= 210 && y <= 238) {
if (x >= 260 && x <= 318) {
WriteLog("EXIT button tapped.");
PostQuitMessage(0);
return 0;
} else if (x >= 4 && x <= 74) {
g_autoSpin = !g_autoSpin;
return 0;
} else if (x >= 80 && x <= 150) {
g_wireframe = !g_wireframe;
return 0;
} else if (x >= 156 && x <= 204) {
g_zoom += 35;
if (g_zoom > 650) g_zoom = 650;
return 0;
} else if (x >= 208 && x <= 256) {
g_zoom -= 35;
if (g_zoom < 140) g_zoom = 140;
return 0;
}
}
g_dragging = 1;
g_autoSpin = 0;
g_lastX = x;
g_lastY = y;
SetCapture(hwnd);
return 0;
}
case WM_MOUSEMOVE:
if (g_dragging) {
int x = LOWORD(lParam);
int y = HIWORD(lParam);
g_yaw   = (g_yaw + (x - g_lastX)) & 255;
g_pitch += (y - g_lastY);
if (g_pitch < 8) g_pitch = 8;
if (g_pitch > 62) g_pitch = 62;
g_lastX = x;
g_lastY = y;
}
return 0;
case WM_LBUTTONUP:
if (g_dragging) {
g_dragging = 0;
ReleaseCapture();
}
return 0;
case WM_KEYDOWN:
if (wParam == VK_ESCAPE || wParam == VK_RETURN) {
WriteLog("Hardware key exit triggered.");
PostQuitMessage(0);
} else if (wParam == VK_LEFT) {
g_yaw = (g_yaw - 4) & 255;
} else if (wParam == VK_RIGHT) {
g_yaw = (g_yaw + 4) & 255;
} else if (wParam == VK_UP) {
if (g_pitch < 62) g_pitch += 2;
} else if (wParam == VK_DOWN) {
if (g_pitch > 8) g_pitch -= 2;
}
return 0;
case WM_DESTROY:
PostQuitMessage(0);
return 0;
}
return DefWindowProcW(hwnd, msg, wParam, lParam);
}
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
WNDCLASSW wc;
HWND hwnd;
MSG msg;
DWORD fpsTimer, frameCount = 0;
(void)hPrev; (void)lpCmd; (void)nShow;
WriteLog("=== C710_3D_Bench starting ===");
memset(&wc, 0, sizeof(wc));
wc.lpfnWndProc   = WndProc;
wc.hInstance     = hInst;
wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
wc.lpszClassName = L"C710_3D_Bench_Class";
RegisterClassW(&wc);
hwnd = CreateWindowW(wc.lpszClassName, L"Mio C710 3D Bench",
WS_POPUP | WS_VISIBLE,
0, 0, SCREEN_W, SCREEN_H,
NULL, NULL, hInst, NULL);
if (!hwnd) {
WriteLog("ERROR: CreateWindowW failed!");
return 1;
}
if (!InitDisplayBuffer(hwnd)) {
DestroyWindow(hwnd);
return 1;
}
InitTrig();
InitCarpathianScene();
WriteLog("OK: Scene initialized, entering render loop.");
fpsTimer = GetTickCount();
for (;;) {
while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
if (msg.message == WM_QUIT) goto cleanup;
TranslateMessage(&msg);
DispatchMessageW(&msg);
}
if (g_autoSpin) {
g_yaw = (g_yaw + 1) & 255;
}
RenderFrame(hwnd);
frameCount++;
if (GetTickCount() - fpsTimer >= 1000) {
g_fps = frameCount;
frameCount = 0;
fpsTimer = GetTickCount();
}
}
cleanup:
WriteLog("=== C710_3D_Bench clean exit ===");
if (g_memDC) {
if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
DeleteDC(g_memDC);
}
if (g_dibBmp) DeleteObject(g_dibBmp);
return 0;
}