#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x400
#endif

extern BOOL VirtualCopy(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);

/* =========================================================================
 * HARDWARE & DISPLAY CONSTANTS (Verified MiTAC Mio C710 / S3C2440A)
 * ========================================================================= */
#define SCREEN_W            320
#define SCREEN_H            240
#define SCREEN_PIXELS       (SCREEN_W * SCREEN_H)
#define FB_PHYS_ADDR        0x33F72000
#define FB_BYTE_SIZE        (SCREEN_PIXELS * 2)
#define GPIO_PHYS_BASE      0x56000000
#define REG_GPFDAT          (0x54 / 4)
#define REG_GPGDAT          (0x64 / 4)

#define RGB565(r, g, b)     ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

/* =========================================================================
 * SUBAGENT 1: ZERO-FLOAT 16.16 FIXED-POINT 3D MATH & PROJECTION PIPELINE
 * ========================================================================= */
typedef int32_t fx16;

#define FX_SHIFT            16
#define FX_ONE              (1 << FX_SHIFT)
#define FX_HALF             (1 << (FX_SHIFT - 1))
#define INT_TO_FX(x)        ((fx16)((x) << FX_SHIFT))
#define FX_TO_INT(x)        ((int32_t)((x) >> FX_SHIFT))
#define MUL16(a, b)         ((fx16)(((int64_t)(a) * (int64_t)(b)) >> FX_SHIFT))
#define DIV16(a, b)         ((fx16)(((int64_t)(a) << FX_SHIFT) / (int64_t)(b)))

typedef struct { fx16 x, y, z; } Vec3;
typedef struct { fx16 m[4][4]; } Mat4;

/* 256-entry 16.16 Fixed-Point Sine Table (0..255 = 0..2*PI) */
static const int32_t g_sin256[256] = {
        0,   1608,   3216,   4821,   6424,   8022,   9616,  11204,
    12785,  14359,  15924,  17479,  19024,  20557,  22078,  23586,
    25080,  26558,  28020,  29466,  30893,  32303,  33692,  35062,
    36410,  37736,  39040,  40320,  41576,  42806,  44011,  45190,
    46341,  47464,  48559,  49624,  50660,  51665,  52639,  53581,
    54491,  55368,  56212,  57022,  57798,  58538,  59244,  59914,
    60547,  61145,  61705,  62228,  62714,  63162,  63572,  63944,
    64277,  64571,  64827,  65043,  65220,  65358,  65457,  65516,
    65536,  65516,  65457,  65358,  65220,  65043,  64827,  64571,
    64277,  63944,  63572,  63162,  62714,  62228,  61705,  61145,
    60547,  59914,  59244,  58538,  57798,  57022,  56212,  55368,
    54491,  53581,  52639,  51665,  50660,  49624,  48559,  47464,
    46341,  45190,  44011,  42806,  41576,  40320,  39040,  37736,
    36410,  35062,  33692,  32303,  30893,  29466,  28020,  26558,
    25080,  23586,  22078,  20557,  19024,  17479,  15924,  14359,
    12785,  11204,   9616,   8022,   6424,   4821,   3216,   1608,
        0,  -1608,  -3216,  -4821,  -6424,  -8022,  -9616, -11204,
   -12785, -14359, -15924, -17479, -19024, -20557, -22078, -23586,
   -25080, -26558, -28020, -29466, -30893, -32303, -33692, -35062,
   -36410, -37736, -39040, -40320, -41576, -42806, -44011, -45190,
   -46341, -47464, -48559, -49624, -50660, -51665, -52639, -53581,
   -54491, -55368, -56212, -57022, -57798, -58538, -59244, -59914,
   -60547, -61145, -61705, -62228, -62714, -63162, -63572, -63944,
   -64277, -64571, -64827, -65043, -65220, -65358, -65457, -65516,
   -65536, -65516, -65457, -65358, -65220, -65043, -64827, -64571,
   -64277, -63944, -63572, -63162, -62714, -62228, -61705, -61145,
   -60547, -59914, -59244, -58538, -57798, -57022, -56212, -55368,
   -54491, -53581, -52639, -51665, -50660, -49624, -48559, -47464,
   -46341, -45190, -44011, -42806, -41576, -40320, -39040, -37736,
   -36410, -35062, -33692, -32303, -30893, -29466, -28020, -26558,
   -25080, -23586, -22078, -20557, -19024, -17479, -15924, -14359,
   -12785, -11204,  -9616,  -8022,  -6424,  -4821,  -3216,  -1608
};

static inline fx16 fx_sin(int32_t ang256) { return g_sin256[ang256 & 255]; }
static inline fx16 fx_cos(int32_t ang256) { return g_sin256[(ang256 + 64) & 255]; }

/* Fast integer square root for 32-bit unsigned values */
static uint32_t isqrt32(uint32_t n) {
    uint32_t root = 0, bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= root + bit) {
            n -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

static Vec3 vec3_sub(Vec3 a, Vec3 b) {
    Vec3 r = { a.x - b.x, a.y - b.y, a.z - b.z };
    return r;
}

static Vec3 vec3_cross(Vec3 a, Vec3 b) {
    Vec3 r = {
        MUL16(a.y, b.z) - MUL16(a.z, b.y),
        MUL16(a.z, b.x) - MUL16(a.x, b.z),
        MUL16(a.x, b.y) - MUL16(a.y, b.x)
    };
    return r;
}

static inline fx16 vec3_dot(Vec3 a, Vec3 b) {
    return MUL16(a.x, b.x) + MUL16(a.y, b.y) + MUL16(a.z, b.z);
}

static Vec3 vec3_normalize(Vec3 v) {
    /* Shift down by 4 bits before squaring so |v| up to 2048 never overflows uint32_t */
    int32_t sx = v.x >> 4, sy = v.y >> 4, sz = v.z >> 4;
    uint32_t mag2 = (uint32_t)(sx * sx + sy * sy + sz * sz);
    uint32_t mag = isqrt32(mag2) << 4;
    if (mag == 0) {
        Vec3 z = { 0, FX_ONE, 0 };
        return z;
    }
    Vec3 r = {
        (fx16)(((int64_t)v.x << FX_SHIFT) / (int64_t)mag),
        (fx16)(((int64_t)v.y << FX_SHIFT) / (int64_t)mag),
        (fx16)(((int64_t)v.z << FX_SHIFT) / (int64_t)mag)
    };
    return r;
}

static void mat4_identity(Mat4 *out) {
    memset(out, 0, sizeof(Mat4));
    out->m[0][0] = out->m[1][1] = out->m[2][2] = out->m[3][3] = FX_ONE;
}

static void mat4_mul(Mat4 *out, const Mat4 *a, const Mat4 *b) {
    Mat4 tmp;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            tmp.m[r][c] = MUL16(a->m[r][0], b->m[0][c]) +
                          MUL16(a->m[r][1], b->m[1][c]) +
                          MUL16(a->m[r][2], b->m[2][c]) +
                          MUL16(a->m[r][3], b->m[3][c]);
        }
    }
    *out = tmp;
}

static void mat4_build_view(Mat4 *view, Vec3 eye, int32_t yaw256, int32_t pitch256) {
    fx16 cy = fx_cos(yaw256),   sy = fx_sin(yaw256);
    fx16 cp = fx_cos(pitch256), sp = fx_sin(pitch256);

    /* Forward vector into the screen (+Z in view space) */
    Vec3 fwd = { MUL16(sy, cp), -sp, MUL16(cy, cp) };
    Vec3 right = { cy, 0, -sy };
    Vec3 up = vec3_cross(fwd, right);

    mat4_identity(view);
    view->m[0][0] = right.x; view->m[0][1] = right.y; view->m[0][2] = right.z;
    view->m[0][3] = -vec3_dot(right, eye);

    view->m[1][0] = up.x;    view->m[1][1] = up.y;    view->m[1][2] = up.z;
    view->m[1][3] = -vec3_dot(up, eye);

    view->m[2][0] = fwd.x;   view->m[2][1] = fwd.y;   view->m[2][2] = fwd.z;
    view->m[2][3] = -vec3_dot(fwd, eye);
}

static inline Vec3 mat4_transform_pt(const Mat4 *m, Vec3 p) {
    Vec3 r;
    r.x = MUL16(m->m[0][0], p.x) + MUL16(m->m[0][1], p.y) + MUL16(m->m[0][2], p.z) + m->m[0][3];
    r.y = MUL16(m->m[1][0], p.x) + MUL16(m->m[1][1], p.y) + MUL16(m->m[1][2], p.z) + m->m[1][3];
    r.z = MUL16(m->m[2][0], p.x) + MUL16(m->m[2][1], p.y) + MUL16(m->m[2][2], p.z) + m->m[2][3];
    return r;
}

/* =========================================================================
 * SUBAGENT 2: ARM9 SCANLINE RASTERIZER, Z-BUFFER & SILICON FRAMEBUFFER
 * ========================================================================= */
typedef struct {
    int32_t sx, sy;     /* Screen coordinates */
    uint16_t z16;       /* 16-bit normalized depth (0 = near, 65535 = far) */
} ScreenVert;

#define MAT_COUNT           8
#define SHADE_LEVELS        32

enum {
    MAT_SNOW = 0,
    MAT_GRANITE,
    MAT_PINE,
    MAT_MEADOW,
    MAT_ASPHALT,
    MAT_CAR_BODY,
    MAT_CAR_GLASS,
    MAT_WHEEL_TIRE
};

static uint16_t  g_shadeLut[MAT_COUNT][SHADE_LEVELS];
static uint16_t *g_backBuf   = NULL;
static uint16_t *g_zBuf      = NULL;
static volatile uint32_t *g_hwFb32 = NULL;
static void     *g_hwFbAlloc = NULL;
static volatile uint32_t *g_hwPwm = NULL;
static volatile uint32_t *g_hwGpio = NULL;
static uint32_t  g_origPwmDuty = 0x00E6;

/* Precompute 32-step directional lighting + Carpathian horizon fog LUTs */
static void InitShadeTables(void) {
    static const uint8_t baseRGB[MAT_COUNT][3] = {
        { 246, 250, 255 }, /* MAT_SNOW */
        { 118, 128, 146 }, /* MAT_GRANITE */
        {  34, 108,  72 }, /* MAT_PINE */
        {  68, 134,  76 }, /* MAT_MEADOW */
        {  54,  58,  68 }, /* MAT_ASPHALT */
        { 232,  46,  64 }, /* MAT_CAR_BODY (Crimson GT) */
        {  32,  64, 102 }, /* MAT_CAR_GLASS */
        {  28,  30,  34 }  /* MAT_WHEEL_TIRE */
    };

    for (int m = 0; m < MAT_COUNT; m++) {
        for (int s = 0; s < SHADE_LEVELS; s++) {
            /* Ambient floor 28% + directional ramp up to 100% */
            int lit = 72 + (s * 183) / (SHADE_LEVELS - 1);
            int r = (baseRGB[m][0] * lit) >> 8;
            int g = (baseRGB[m][1] * lit) >> 8;
            int b = (baseRGB[m][2] * lit) >> 8;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            g_shadeLut[m][s] = RGB565(r, g, b);
        }
    }
}

/* Blend shaded RGB565 pixel toward alpine mist color at far Z */
static inline uint16_t ApplyDepthFog(uint16_t col, uint16_t z16) {
    if (z16 < 36000) return col;
    uint32_t fogFactor = (z16 - 36000) >> 11; /* 0..14 */
    if (fogFactor > 14) fogFactor = 14;
    uint32_t inv = 16 - fogFactor;

    /* Fog color = RGB565(132, 178, 224) -> R=16, G=44, B=28 */
    uint32_t r = (((col >> 11) & 0x1F) * inv + 16 * fogFactor) >> 4;
    uint32_t g = (((col >> 5)  & 0x3F) * inv + 44 * fogFactor) >> 4;
    uint32_t b = (( col        & 0x1F) * inv + 28 * fogFactor) >> 4;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* Clear Z-buffer (0xFFFF) and render smooth Carpathian sky gradient in 32-bit bursts */
static void ClearBuffersFast(void) {
    uint32_t *z32 = (uint32_t *)g_zBuf;
    for (int i = 0; i < SCREEN_PIXELS / 2; i += 8) {
        z32[i + 0] = 0xFFFFFFFFu; z32[i + 1] = 0xFFFFFFFFu;
        z32[i + 2] = 0xFFFFFFFFu; z32[i + 3] = 0xFFFFFFFFu;
        z32[i + 4] = 0xFFFFFFFFu; z32[i + 5] = 0xFFFFFFFFu;
        z32[i + 6] = 0xFFFFFFFFu; z32[i + 7] = 0xFFFFFFFFu;
    }

    uint32_t *fb32 = (uint32_t *)g_backBuf;
    for (int y = 0; y < SCREEN_H; y++) {
        int r = 18 + (y * 124) / SCREEN_H;
        int g = 68 + (y * 122) / SCREEN_H;
        int b = 148 + (y * 92) / SCREEN_H;
        uint16_t c = RGB565(r, g, b);
        uint32_t packed = ((uint32_t)c << 16) | c;
        uint32_t *row = fb32 + y * (SCREEN_W / 2);
        for (int x = 0; x < SCREEN_W / 2; x += 8) {
            row[x + 0] = packed; row[x + 1] = packed;
            row[x + 2] = packed; row[x + 3] = packed;
            row[x + 4] = packed; row[x + 5] = packed;
            row[x + 6] = packed; row[x + 7] = packed;
        }
    }
}

/* Fast Scanline Triangle Rasterizer with 16-bit Z-Buffering */
static void RasterizeTriZ(ScreenVert v0, ScreenVert v1, ScreenVert v2, uint16_t color, BOOL wireframe) {
    if (wireframe) {
        ScreenVert pts[3] = { v0, v1, v2 };
        for (int e = 0; e < 3; e++) {
            int x0 = pts[e].sx, y0 = pts[e].sy;
            int x1 = pts[(e + 1) % 3].sx, y1 = pts[(e + 1) % 3].sy;
            int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
            int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
            int err = dx + dy;
            for (;;) {
                if ((unsigned)x0 < SCREEN_W && (unsigned)y0 < SCREEN_H) {
                    g_backBuf[y0 * SCREEN_W + x0] = color;
                }
                if (x0 == x1 && y0 == y1) break;
                int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x0 += sx; }
                if (e2 <= dx) { err += dx; y0 += sy; }
            }
        }
        return;
    }

    /* Sort vertices by Y ascending: v0.sy <= v1.sy <= v2.sy */
    if (v0.sy > v1.sy) { ScreenVert t = v0; v0 = v1; v1 = t; }
    if (v1.sy > v2.sy) { ScreenVert t = v1; v1 = v2; v2 = t; }
    if (v0.sy > v1.sy) { ScreenVert t = v0; v0 = v1; v1 = t; }

    int32_t totalH = v2.sy - v0.sy;
    if (totalH <= 0 || v2.sy < 0 || v0.sy >= SCREEN_H) return;

    int32_t yStart = (v0.sy < 0) ? 0 : v0.sy;
    int32_t yEnd   = (v2.sy >= SCREEN_H) ? (SCREEN_H - 1) : v2.sy;

    for (int32_t y = yStart; y <= yEnd; y++) {
        BOOL secondHalf = (y > v1.sy) || (v1.sy == v0.sy);
        int32_t segH = secondHalf ? (v2.sy - v1.sy) : (v1.sy - v0.sy);
        if (segH <= 0) segH = 1;

        int32_t alphaNum = y - v0.sy;
        int32_t betaNum  = secondHalf ? (y - v1.sy) : (y - v0.sy);

        int32_t ax = v0.sx + ((v2.sx - v0.sx) * alphaNum) / totalH;
        int32_t az = (int32_t)v0.z16 + (((int32_t)v2.z16 - (int32_t)v0.z16) * alphaNum) / totalH;

        int32_t bx = secondHalf
                   ? (v1.sx + ((v2.sx - v1.sx) * betaNum) / segH)
                   : (v0.sx + ((v1.sx - v0.sx) * betaNum) / segH);
        int32_t bz = secondHalf
                   ? ((int32_t)v1.z16 + (((int32_t)v2.z16 - (int32_t)v1.z16) * betaNum) / segH)
                   : ((int32_t)v0.z16 + (((int32_t)v1.z16 - (int32_t)v0.z16) * betaNum) / segH);

        if (ax > bx) {
            int32_t tx = ax; ax = bx; bx = tx;
            int32_t tz = az; az = bz; bz = tz;
        }

        int32_t spanW = bx - ax;
        if (spanW <= 0 || bx < 0 || ax >= SCREEN_W) continue;

        fx16 zCur  = (fx16)(az << 16);
        fx16 zStep = (fx16)(((bz - az) << 16) / spanW);

        int32_t xStart = ax;
        int32_t xEnd   = bx;
        if (xStart < 0) {
            zCur += zStep * (-xStart);
            xStart = 0;
        }
        if (xEnd >= SCREEN_W) xEnd = SCREEN_W - 1;

        uint16_t *fbRow = g_backBuf + y * SCREEN_W;
        uint16_t *zbRow = g_zBuf + y * SCREEN_W;

        for (int32_t x = xStart; x <= xEnd; x++) {
            uint16_t zTest = (uint16_t)(zCur >> 16);
            if (zTest < zbRow[x]) {
                zbRow[x] = zTest;
                fbRow[x] = color;
            }
            zCur += zStep;
        }
    }
}

/* =========================================================================
 * SUBAGENT 3: PROCEDURAL CARPATHIAN MESH & ARTICULATED GT SUPERCAR
 * ========================================================================= */
#define TERRAIN_N           32
#define TERRAIN_VERTS       (TERRAIN_N * TERRAIN_N)
#define TERRAIN_TRIS        ((TERRAIN_N - 1) * (TERRAIN_N - 1) * 2)

typedef struct {
    uint16_t v0, v1, v2;
    uint8_t  matId;
    uint8_t  shadeIdx;
} TriMeshItem;

static Vec3        g_terrainVerts[TERRAIN_VERTS];
static TriMeshItem g_terrainTris[TERRAIN_TRIS];

/* Evaluate Carpathian pass heightfield and road centerline at (gx, gz) */
static fx16 EvalRoadCenterX(fx16 zWorld) {
    /* Sinusoidal mountain pass road curve */
    int32_t ang = FX_TO_INT(zWorld * 3) & 255;
    return MUL16(fx_sin(ang), INT_TO_FX(7));
}

static void BuildCarpathianTerrain(void) {
    /* Light direction: crisp high alpine sun from upper-left-front */
    Vec3 sunDir = { FX_ONE / 2, (FX_ONE * 3) / 4, -FX_ONE / 2 };
    sunDir = vec3_normalize(sunDir);

    for (int gz = 0; gz < TERRAIN_N; gz++) {
        for (int gx = 0; gx < TERRAIN_N; gx++) {
            /* World span: X in [-32..+32], Z in [-32..+32] */
            fx16 wx = INT_TO_FX((gx - TERRAIN_N / 2) * 2);
            fx16 wz = INT_TO_FX((gz - TERRAIN_N / 2) * 2);

            fx16 roadX = EvalRoadCenterX(wz);
            fx16 distRoad = wx - roadX;
            if (distRoad < 0) distRoad = -distRoad;

            /* Multi-octave integer trig ridge synthesis */
            int32_t a1 = (gx * 11 + gz * 7) & 255;
            int32_t a2 = (gx * 23 - gz * 17) & 255;
            int32_t a3 = (gx * 5 + gz * 13) & 255;

            fx16 ridge1 = fx_sin(a1) + FX_ONE;
            fx16 ridge2 = fx_cos(a2) + FX_ONE;
            fx16 valleyBowl = MUL16(distRoad, distRoad) >> 4;
            if (valleyBowl > INT_TO_FX(16)) valleyBowl = INT_TO_FX(16);

            fx16 h = MUL16(ridge1, INT_TO_FX(4)) +
                     MUL16(ridge2, INT_TO_FX(2)) +
                     MUL16(fx_sin(a3), INT_TO_FX(1)) +
                     valleyBowl - INT_TO_FX(4);

            /* Carve smooth flat asphalt pass along the valley road corridor */
            if (distRoad < INT_TO_FX(3)) {
                h = INT_TO_FX(0);
            } else if (distRoad < INT_TO_FX(6)) {
                fx16 blend = DIV16(distRoad - INT_TO_FX(3), INT_TO_FX(3));
                h = MUL16(h, blend);
            }

            g_terrainVerts[gz * TERRAIN_N + gx].x = wx;
            g_terrainVerts[gz * TERRAIN_N + gx].y = h;
            g_terrainVerts[gz * TERRAIN_N + gx].z = wz;
        }
    }

    int tIdx = 0;
    for (int gz = 0; gz < TERRAIN_N - 1; gz++) {
        for (int gx = 0; gx < TERRAIN_N - 1; gx++) {
            uint16_t i00 = (uint16_t)(gz * TERRAIN_N + gx);
            uint16_t i10 = (uint16_t)(i00 + 1);
            uint16_t i01 = (uint16_t)(i00 + TERRAIN_N);
            uint16_t i11 = (uint16_t)(i01 + 1);

            uint16_t quads[2][3] = { { i00, i01, i10 }, { i10, i01, i11 } };
            for (int q = 0; q < 2; q++) {
                Vec3 p0 = g_terrainVerts[quads[q][0]];
                Vec3 p1 = g_terrainVerts[quads[q][1]];
                Vec3 p2 = g_terrainVerts[quads[q][2]];

                Vec3 n = vec3_normalize(vec3_cross(vec3_sub(p1, p0), vec3_sub(p2, p0)));
                fx16 ndotl = vec3_dot(n, sunDir);
                int32_t shade = FX_TO_INT(ndotl * (SHADE_LEVELS - 1));
                if (shade < 2) shade = 2;
                if (shade >= SHADE_LEVELS) shade = SHADE_LEVELS - 1;

                fx16 avgY = (p0.y + p1.y + p2.y) / 3;
                fx16 avgX = (p0.x + p1.x + p2.x) / 3;
                fx16 avgZ = (p0.z + p1.z + p2.z) / 3;
                fx16 dRoad = avgX - EvalRoadCenterX(avgZ);
                if (dRoad < 0) dRoad = -dRoad;

                uint8_t mat = MAT_MEADOW;
                if (dRoad < ((INT_TO_FX(5)) >> 1)) mat = MAT_ASPHALT;
                else if (avgY > INT_TO_FX(10))    mat = MAT_SNOW;
                else if (avgY > INT_TO_FX(6))     mat = MAT_GRANITE;
                else if (avgY > INT_TO_FX(2))     mat = MAT_PINE;

                g_terrainTris[tIdx].v0 = quads[q][0];
                g_terrainTris[tIdx].v1 = quads[q][1];
                g_terrainTris[tIdx].v2 = quads[q][2];
                g_terrainTris[tIdx].matId = mat;
                g_terrainTris[tIdx].shadeIdx = (uint8_t)shade;
                tIdx++;
            }
        }
    }
}

/* Render Articulated 3D GT Supercar with Spinning Wheels on the Mountain Pass */
static void RenderArticulatedSupercar(const Mat4 *viewMat, Vec3 carPos, int32_t carYaw256,
                                      int32_t wheelSpin256, BOOL wireframe,
                                      uint32_t *outDrawn, uint32_t *outCulled) {
    fx16 cy = fx_cos(carYaw256), sy = fx_sin(carYaw256);

    /* Local-to-World helper for the GT chassis */
    #define CAR_PT(lx, ly, lz) (Vec3){ \
        carPos.x + MUL16((lx), cy) + MUL16((lz), sy), \
        carPos.y + (ly), \
        carPos.z - MUL16((lx), sy) + MUL16((lz), cy) \
    }

    /* Sculpted Low-Poly GT Supercar Body Vertices */
    Vec3 b[12] = {
        CAR_PT(-FX_ONE,        FX_ONE / 3,  INT_TO_FX(2)),   /* 0: Front Splitter L */
        CAR_PT( FX_ONE,        FX_ONE / 3,  INT_TO_FX(2)),   /* 1: Front Splitter R */
        CAR_PT(-FX_ONE,        FX_ONE,      FX_ONE),         /* 2: Hood L */
        CAR_PT( FX_ONE,        FX_ONE,      FX_ONE),         /* 3: Hood R */
        CAR_PT(-(FX_ONE*3)/4, (FX_ONE*7)/4, 0),              /* 4: Roof Front L */
        CAR_PT( (FX_ONE*3)/4, (FX_ONE*7)/4, 0),              /* 5: Roof Front R */
        CAR_PT(-(FX_ONE*3)/4, (FX_ONE*7)/4, -FX_ONE),        /* 6: Roof Rear L */
        CAR_PT( (FX_ONE*3)/4, (FX_ONE*7)/4, -FX_ONE),        /* 7: Roof Rear R */
        CAR_PT(-FX_ONE,       (FX_ONE*5)/4, -INT_TO_FX(2)),  /* 8: Rear Deck L */
        CAR_PT( FX_ONE,       (FX_ONE*5)/4, -INT_TO_FX(2)),  /* 9: Rear Deck R */
        CAR_PT(-FX_ONE,        FX_ONE / 3,  -INT_TO_FX(2)),  /* 10: Diffuser L */
        CAR_PT( FX_ONE,        FX_ONE / 3,  -INT_TO_FX(2))   /* 11: Diffuser R */
    };

    static const uint8_t bodyFaces[14][4] = {
        { 0, 2, 1, MAT_CAR_BODY }, { 1, 2, 3, MAT_CAR_BODY },   /* Nose Slope */
        { 2, 4, 3, MAT_CAR_GLASS}, { 3, 4, 5, MAT_CAR_GLASS},  /* Windshield */
        { 4, 6, 5, MAT_CAR_BODY }, { 5, 6, 7, MAT_CAR_BODY },   /* Roof */
        { 6, 8, 7, MAT_CAR_GLASS}, { 7, 8, 9, MAT_CAR_GLASS},  /* Rear Glass */
        { 8,10, 9, MAT_CAR_BODY }, { 9,10,11, MAT_CAR_BODY },   /* Rear Tail */
        { 0,10, 2, MAT_CAR_BODY }, { 2,10, 8, MAT_CAR_BODY },   /* Left Flank */
        { 1, 3,11, MAT_CAR_BODY }, { 3, 9,11, MAT_CAR_BODY }    /* Right Flank */
    };

    const fx16 FOV_SCALE = INT_TO_FX(210);
    const fx16 Z_NEAR    = INT_TO_FX(2);
    const fx16 Z_FAR     = INT_TO_FX(96);

    for (int f = 0; f < 14; f++) {
        Vec3 v0 = mat4_transform_pt(viewMat, b[bodyFaces[f][0]]);
        Vec3 v1 = mat4_transform_pt(viewMat, b[bodyFaces[f][1]]);
        Vec3 v2 = mat4_transform_pt(viewMat, b[bodyFaces[f][2]]);

        if (v0.z < Z_NEAR || v1.z < Z_NEAR || v2.z < Z_NEAR ||
            v0.z > Z_FAR  || v1.z > Z_FAR  || v2.z > Z_FAR) {
            (*outCulled)++;
            continue;
        }

        ScreenVert sv[3];
        Vec3 vp[3] = { v0, v1, v2 };
        for (int k = 0; k < 3; k++) {
            sv[k].sx = (SCREEN_W / 2) + FX_TO_INT(DIV16(MUL16(vp[k].x, FOV_SCALE), vp[k].z));
            sv[k].sy = (SCREEN_H / 2) - FX_TO_INT(DIV16(MUL16(vp[k].y, FOV_SCALE), vp[k].z));
            int32_t zNorm = FX_TO_INT(((int64_t)(vp[k].z - Z_NEAR) * 65535) / (Z_FAR - Z_NEAR));
            sv[k].z16 = (uint16_t)(zNorm < 0 ? 0 : (zNorm > 65535 ? 65535 : zNorm));
        }

        /* 2D Signed Area Back-Face Cull */
        int32_t area = (sv[1].sx - sv[0].sx) * (sv[2].sy - sv[0].sy) -
                       (sv[1].sy - sv[0].sy) * (sv[2].sx - sv[0].sx);
        if (area <= 0) {
            (*outCulled)++;
            continue;
        }

        uint8_t shade = (uint8_t)(16 + (f % 14));
        uint16_t col = g_shadeLut[bodyFaces[f][3]][shade];
        RasterizeTriZ(sv[0], sv[1], sv[2], col, wireframe);
        (*outDrawn)++;
    }

    /* 4 Articulated Spinning 3D Octagonal Wheels */
    static const fx16 wOffsets[4][3] = {
        { -FX_ONE - (FX_ONE/6), FX_ONE/2,  (FX_ONE*5)/4 },
        {  FX_ONE + (FX_ONE/6), FX_ONE/2,  (FX_ONE*5)/4 },
        { -FX_ONE - (FX_ONE/6), FX_ONE/2, -(FX_ONE*5)/4 },
        {  FX_ONE + (FX_ONE/6), FX_ONE/2, -(FX_ONE*5)/4 }
    };

    for (int w = 0; w < 4; w++) {
        Vec3 wc = CAR_PT(wOffsets[w][0], wOffsets[w][1], wOffsets[w][2]);
        Vec3 vc = mat4_transform_pt(viewMat, wc);
        if (vc.z < Z_NEAR || vc.z > Z_FAR) continue;

        for (int seg = 0; seg < 6; seg++) {
            int32_t a0 = (wheelSpin256 + seg * 42) & 255;
            int32_t a1 = (wheelSpin256 + (seg + 1) * 42) & 255;
            fx16 r = FX_ONE / 2;

            Vec3 p1 = CAR_PT(wOffsets[w][0], wOffsets[w][1] + MUL16(fx_sin(a0), r), wOffsets[w][2] + MUL16(fx_cos(a0), r));
            Vec3 p2 = CAR_PT(wOffsets[w][0], wOffsets[w][1] + MUL16(fx_sin(a1), r), wOffsets[w][2] + MUL16(fx_cos(a1), r));

            Vec3 vp[3] = { vc, mat4_transform_pt(viewMat, p1), mat4_transform_pt(viewMat, p2) };
            ScreenVert sv[3];
            for (int k = 0; k < 3; k++) {
                sv[k].sx = (SCREEN_W / 2) + FX_TO_INT(DIV16(MUL16(vp[k].x, FOV_SCALE), vp[k].z));
                sv[k].sy = (SCREEN_H / 2) - FX_TO_INT(DIV16(MUL16(vp[k].y, FOV_SCALE), vp[k].z));
                int32_t zn = FX_TO_INT(((int64_t)(vp[k].z - Z_NEAR) * 65535) / (Z_FAR - Z_NEAR));
                sv[k].z16 = (uint16_t)(zn < 0 ? 0 : (zn > 65535 ? 65535 : zn));
            }
            uint16_t spokeCol = (seg & 1) ? RGB565(210, 220, 235) : g_shadeLut[MAT_WHEEL_TIRE][12];
            RasterizeTriZ(sv[0], sv[1], sv[2], spokeCol, wireframe);
            (*outDrawn)++;
        }
    }
    #undef CAR_PT
}

/* =========================================================================
 * SUBAGENT 4: ZERO-ALLOCATION 5x7 BITMAP FONT, TELEMETRY & C710 CONTROLS
 * ========================================================================= */
static const uint8_t g_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x63,0x13,0x08,0x64,0x63}, /* '%' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}  /* 'Z' */
};

static int GlyphIdx(char c) {
    if (c == ' ') return 0;
    if (c >= '0' && c <= '9') return 1 + (c - '0');
    if (c == ':') return 11;
    if (c == '.') return 12;
    if (c == '/') return 13;
    if (c == '-') return 14;
    if (c == '+') return 15;
    if (c == '%') return 16;
    static const char alpha[] = "ABCDEFGHIKLMNOPRSTUVWXYZ";
    for (int i = 0; alpha[i]; i++) if (alpha[i] == c) return 17 + i;
    return 0;
}

static void DrawHudText(int x, int y, const char *str, uint16_t col) {
    for (int i = 0; str[i]; i++) {
        int idx = GlyphIdx(str[i]);
        for (int cx = 0; cx < 5; cx++) {
            uint8_t bits = g_font5x7[idx][cx];
            int px = x + i * 6 + cx;
            if ((unsigned)px >= SCREEN_W) continue;
            for (int cy = 0; cy < 7; cy++) {
                if ((bits >> cy) & 1) {
                    int py = y + cy;
                    if ((unsigned)py < SCREEN_H) g_backBuf[py * SCREEN_W + px] = col;
                }
            }
        }
    }
}

static void DrawHudBox(int x, int y, int w, int h, uint16_t fill, uint16_t border) {
    for (int py = y; py < y + h; py++) {
        if ((unsigned)py >= SCREEN_H) continue;
        uint16_t *row = g_backBuf + py * SCREEN_W;
        for (int px = x; px < x + w; px++) {
            if ((unsigned)px >= SCREEN_W) continue;
            BOOL isEdge = (py == y || py == y + h - 1 || px == x || px == x + w - 1);
            row[px] = isEdge ? border : fill;
        }
    }
}

/* Silicon Mapping Helpers */
static void *MapPhys(uint32_t phys, uint32_t bytes, void **outAlloc) {
    uint32_t off = phys & 0xFFF;
    uint32_t base = phys & ~0xFFF;
    uint32_t span = (bytes + off + 0xFFF) & ~0xFFF;
    void *va = VirtualAlloc(NULL, span, MEM_RESERVE, PAGE_NOACCESS);
    if (!va) return NULL;
    if (!VirtualCopy(va, (LPVOID)(base >> 8), span, PAGE_READWRITE | PAGE_NOCACHE | PAGE_PHYSICAL)) {
        VirtualFree(va, 0, MEM_RELEASE);
        return NULL;
    }
    if (outAlloc) *outAlloc = va;
    return (void *)((uint8_t *)va + off);
}

static void InitSiliconHardware(void) {
    g_hwFb32 = (volatile uint32_t *)MapPhys(FB_PHYS_ADDR, FB_BYTE_SIZE, &g_hwFbAlloc);
    g_hwPwm  = (volatile uint32_t *)MapPhys(0x51000000, 0x1000, NULL);
    g_hwGpio = (volatile uint32_t *)MapPhys(GPIO_PHYS_BASE, 0x1000, NULL);
    if (g_hwPwm) {
        g_origPwmDuty = g_hwPwm[0x10 / 4] & 0xFFFF;
        /* Boost backlight PWM to 100% (0x02FF) for crisp 3D showcase */
        g_hwPwm[0x10 / 4] = 0x02FF;
        uint32_t tcon = g_hwPwm[0x08 / 4];
        g_hwPwm[0x08 / 4] = (tcon | (1 << 1));
        g_hwPwm[0x08 / 4] = (tcon & ~(1 << 1)) | (1 << 0) | (1 << 3);
    }
}

static void ShutdownSiliconHardware(void) {
    if (g_hwPwm) {
        g_hwPwm[0x10 / 4] = g_origPwmDuty;
        uint32_t tcon = g_hwPwm[0x08 / 4];
        g_hwPwm[0x08 / 4] = (tcon | (1 << 1));
        g_hwPwm[0x08 / 4] = (tcon & ~(1 << 1)) | (1 << 0) | (1 << 3);
        VirtualFree((void *)g_hwPwm, 0, MEM_RELEASE);
    }
    if (g_hwGpio) VirtualFree((void *)g_hwGpio, 0, MEM_RELEASE);
    if (g_hwFbAlloc) VirtualFree(g_hwFbAlloc, 0, MEM_RELEASE);
}

/* Interactive Benchmark State */
static int32_t g_camYaw     = 24;
static int32_t g_camPitch   = 22;
static fx16    g_camDist    = INT_TO_FX(22);
static BOOL    g_autoOrbit  = TRUE;
static BOOL    g_wireframe  = FALSE;
static BOOL    g_chaseCam   = FALSE;
static BOOL    g_running    = TRUE;
static int32_t g_dragStartX = -1, g_dragStartY = -1;
static int32_t g_dragYaw0   = 0, g_dragPitch0 = 0;
static fx16    g_carZ       = -INT_TO_FX(18);
static int32_t g_wheelSpin  = 0;

/* Render Full 3D Scene + Telemetry Overlay */
static void RenderSceneFrame(HDC hdcFallback, uint32_t fps, uint32_t frameMs, uint32_t cpuPct) {
    ClearBuffersFast();

    /* Update GT Supercar spline trajectory along Carpathian pass */
    g_carZ += (FX_ONE / 3);
    if (g_carZ > INT_TO_FX(24)) g_carZ = -INT_TO_FX(24);
    g_wheelSpin = (g_wheelSpin + 14) & 255;

    fx16 carX = EvalRoadCenterX(g_carZ);
    fx16 nextX = EvalRoadCenterX(g_carZ + FX_ONE);
    int32_t carYaw = FX_TO_INT((nextX - carX) * 18);
    Vec3 carPos = { carX, FX_ONE / 8, g_carZ };

    if (g_autoOrbit && g_dragStartX < 0) {
        g_camYaw = (g_camYaw + 1) & 255;
    }

    Vec3 target = g_chaseCam ? carPos : (Vec3){ 0, INT_TO_FX(2), 0 };
    Vec3 eye;
    eye.x = target.x - MUL16(MUL16(fx_sin(g_camYaw), fx_cos(g_camPitch)), g_camDist);
    eye.y = target.y + MUL16(fx_sin(g_camPitch), g_camDist);
    eye.z = target.z - MUL16(MUL16(fx_cos(g_camYaw), fx_cos(g_camPitch)), g_camDist);

    Mat4 viewMat;
    mat4_build_view(&viewMat, eye, g_camYaw, g_camPitch);

    /* Transform all 1,024 Carpathian terrain vertices once per frame */
    static Vec3 viewVerts[TERRAIN_VERTS];
    static ScreenVert scrVerts[TERRAIN_VERTS];
    static uint8_t vertValid[TERRAIN_VERTS];

    const fx16 FOV_SCALE = INT_TO_FX(210);
    const fx16 Z_NEAR    = INT_TO_FX(2);
    const fx16 Z_FAR     = INT_TO_FX(96);

    for (int i = 0; i < TERRAIN_VERTS; i++) {
        Vec3 vp = mat4_transform_pt(&viewMat, g_terrainVerts[i]);
        viewVerts[i] = vp;
        if (vp.z < Z_NEAR || vp.z > Z_FAR) {
            vertValid[i] = 0;
        } else {
            vertValid[i] = 1;
            scrVerts[i].sx = (SCREEN_W / 2) + FX_TO_INT(DIV16(MUL16(vp.x, FOV_SCALE), vp.z));
            scrVerts[i].sy = (SCREEN_H / 2) - FX_TO_INT(DIV16(MUL16(vp.y, FOV_SCALE), vp.z));
            int32_t zn = FX_TO_INT(((int64_t)(vp.z - Z_NEAR) * 65535) / (Z_FAR - Z_NEAR));
            scrVerts[i].z16 = (uint16_t)(zn < 0 ? 0 : (zn > 65535 ? 65535 : zn));
        }
    }

    uint32_t drawnTris = 0, culledTris = 0;

    /* Rasterize Carpathian Terrain Mesh */
    for (int t = 0; t < TERRAIN_TRIS; t++) {
        uint16_t i0 = g_terrainTris[t].v0;
        uint16_t i1 = g_terrainTris[t].v1;
        uint16_t i2 = g_terrainTris[t].v2;

        if (!vertValid[i0] || !vertValid[i1] || !vertValid[i2]) {
            culledTris++;
            continue;
        }

        ScreenVert sv0 = scrVerts[i0], sv1 = scrVerts[i1], sv2 = scrVerts[i2];

        /* Guard-band frustum cull */
        if ((sv0.sx < 0 && sv1.sx < 0 && sv2.sx < 0) ||
            (sv0.sx >= SCREEN_W && sv1.sx >= SCREEN_W && sv2.sx >= SCREEN_W) ||
            (sv0.sy < 0 && sv1.sy < 0 && sv2.sy < 0) ||
            (sv0.sy >= SCREEN_H && sv1.sy >= SCREEN_H && sv2.sy >= SCREEN_H)) {
            culledTris++;
            continue;
        }

        /* Back-face cull in screen space */
        int32_t area = (sv1.sx - sv0.sx) * (sv2.sy - sv0.sy) -
                       (sv1.sy - sv0.sy) * (sv2.sx - sv0.sx);
        if (area <= 0) {
            culledTris++;
            continue;
        }

        uint16_t baseCol = g_shadeLut[g_terrainTris[t].matId][g_terrainTris[t].shadeIdx];
        uint16_t avgZ = (uint16_t)(((uint32_t)sv0.z16 + sv1.z16 + sv2.z16) / 3);
        uint16_t litCol = ApplyDepthFog(baseCol, avgZ);

        RasterizeTriZ(sv0, sv1, sv2, litCol, g_wireframe);
        drawnTris++;
    }

    /* Rasterize Articulated GT Supercar */
    RenderArticulatedSupercar(&viewMat, carPos, carYaw, g_wheelSpin, g_wireframe, &drawnTris, &culledTris);

    /* Top Live Telemetry Strip */
    DrawHudBox(4, 4, 312, 22, RGB565(10, 18, 34), RGB565(78, 152, 224));
    char tele[64];
    uint32_t trisPerSec = drawnTris * fps;
    _snprintf(tele, sizeof(tele) - 1, "FPS:%lu %lums TRI:%lu/%lu %luK/S CPU:%lu%%",
              (unsigned long)fps, (unsigned long)frameMs,
              (unsigned long)drawnTris, (unsigned long)(drawnTris + culledTris),
              (unsigned long)(trisPerSec / 1000), (unsigned long)cpuPct);
    tele[sizeof(tele) - 1] = '\0';
    DrawHudText(10, 11, tele, RGB565(132, 244, 198));

    /* Bottom Touch Control Pills */
    DrawHudBox(4,   216, 48, 20, g_autoOrbit ? RGB565(20, 124, 94) : RGB565(24, 44, 76), RGB565(120, 210, 255));
    DrawHudText(14, 222, "AUTO", RGB565(255, 255, 255));

    DrawHudBox(56,  216, 48, 20, g_wireframe ? RGB565(168, 92, 24) : RGB565(24, 44, 76), RGB565(120, 210, 255));
    DrawHudText(66, 222, g_wireframe ? "WIRE" : "SOL", RGB565(255, 255, 255));

    DrawHudBox(108, 216, 48, 20, g_chaseCam ? RGB565(112, 56, 148) : RGB565(24, 44, 76), RGB565(120, 210, 255));
    DrawHudText(118, 222, g_chaseCam ? "CAR" : "ORB", RGB565(255, 255, 255));

    DrawHudBox(160, 216, 36, 20, RGB565(24, 44, 76), RGB565(120, 210, 255));
    DrawHudText(172, 222, "Z+", RGB565(255, 255, 255));

    DrawHudBox(200, 216, 36, 20, RGB565(24, 44, 76), RGB565(120, 210, 255));
    DrawHudText(212, 222, "Z-", RGB565(255, 255, 255));

    DrawHudBox(268, 216, 48, 20, RGB565(148, 36, 44), RGB565(255, 160, 160));
    DrawHudText(280, 222, "EXIT", RGB565(255, 255, 255));

    /* Burst Copy Backbuffer to Physical LCD Framebuffer (0x33F72000) */
    if (g_hwFb32) {
        const uint32_t *src = (const uint32_t *)g_backBuf;
        volatile uint32_t *dst = g_hwFb32;
        for (int i = 0; i < SCREEN_PIXELS / 2; i += 8) {
            dst[i + 0] = src[i + 0]; dst[i + 1] = src[i + 1];
            dst[i + 2] = src[i + 2]; dst[i + 3] = src[i + 3];
            dst[i + 4] = src[i + 4]; dst[i + 5] = src[i + 5];
            dst[i + 6] = src[i + 6]; dst[i + 7] = src[i + 7];
        }
    } else if (hdcFallback) {
        SetDIBitsToDevice(hdcFallback, 0, 0, SCREEN_W, SCREEN_H, 0, 0, 0, SCREEN_H, g_backBuf,
                          &(BITMAPINFO){{sizeof(BITMAPINFOHEADER), SCREEN_W, -SCREEN_H, 1, 16, BI_RGB}}, DIB_RGB_COLORS);
    }
}

static LRESULT CALLBACK BenchWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            if (ty >= 214) {
                if (tx >= 4 && tx <= 52)        g_autoOrbit = !g_autoOrbit;
                else if (tx >= 56 && tx <= 104) g_wireframe = !g_wireframe;
                else if (tx >= 108 && tx <= 156) g_chaseCam = !g_chaseCam;
                else if (tx >= 160 && tx <= 196) { if (g_camDist > INT_TO_FX(8))  g_camDist -= INT_TO_FX(3); }
                else if (tx >= 200 && tx <= 236) { if (g_camDist < INT_TO_FX(44)) g_camDist += INT_TO_FX(3); }
                else if (tx >= 268 && tx <= 316) { g_running = FALSE; PostQuitMessage(0); }
                return 0;
            }
            g_dragStartX = tx;
            g_dragStartY = ty;
            g_dragYaw0   = g_camYaw;
            g_dragPitch0 = g_camPitch;
            SetCapture(hwnd);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (g_dragStartX >= 0) {
                int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
                g_camYaw = (g_dragYaw0 + ((tx - g_dragStartX) >> 1)) & 255;
                int np = g_dragPitch0 + ((ty - g_dragStartY) >> 2);
                if (np < 6) np = 6;
                if (np > 58) np = 58;
                g_camPitch = np;
            }
            return 0;
        }
        case WM_LBUTTONUP:
            g_dragStartX = -1;
            ReleaseCapture();
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_LEFT)  g_camYaw = (g_camYaw - 4) & 255;
            if (wParam == VK_RIGHT) g_camYaw = (g_camYaw + 4) & 255;
            if (wParam == VK_UP && g_camPitch < 58) g_camPitch += 2;
            if (wParam == VK_DOWN && g_camPitch > 6) g_camPitch -= 2;
            if (wParam == VK_ESCAPE) { g_running = FALSE; PostQuitMessage(0); }
            return 0;
        case WM_DESTROY:
            g_running = FALSE;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd; (void)nShow;

    g_backBuf = (uint16_t *)VirtualAlloc(NULL, FB_BYTE_SIZE, MEM_COMMIT, PAGE_READWRITE);
    g_zBuf    = (uint16_t *)VirtualAlloc(NULL, FB_BYTE_SIZE, MEM_COMMIT, PAGE_READWRITE);
    if (!g_backBuf || !g_zBuf) return 1;

    InitShadeTables();
    BuildCarpathianTerrain();
    InitSiliconHardware();

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = BenchWndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"C710_3D_Bench";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710_3D_Bench", L"C710 3D Bench", WS_POPUP | WS_VISIBLE,
                              0, 0, SCREEN_W, SCREEN_H, NULL, NULL, hInst, NULL);
    HDC hdc = GetDC(hwnd);

    uint32_t fps = 60, frameMs = 16, cpuPct = 50;
    uint32_t frameCounter = 0;
    DWORD secStartTick = GetTickCount();
    uint32_t accumWorkMs = 0;

    MSG msg;
    while (g_running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = FALSE;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        /* Hardware GPIO D-Pad Poll (Active-Low Bits on GPF/GPG) */
        if (g_hwGpio) {
            uint32_t gpf = g_hwGpio[REG_GPFDAT];
            if (!(gpf & (1 << 0))) g_camYaw = (g_camYaw - 2) & 255;
            if (!(gpf & (1 << 1))) g_camYaw = (g_camYaw + 2) & 255;
        }

        DWORD t0 = GetTickCount();
        RenderSceneFrame(hdc, fps, frameMs, cpuPct);
        DWORD t1 = GetTickCount();

        DWORD dt = (t1 >= t0) ? (t1 - t0) : 1;
        accumWorkMs += dt;
        frameCounter++;

        DWORD elapsedSec = t1 - secStartTick;
        if (elapsedSec >= 1000) {
            fps = (frameCounter * 1000) / elapsedSec;
            frameMs = (frameCounter > 0) ? (accumWorkMs / frameCounter) : 0;
            cpuPct = (accumWorkMs * 100) / elapsedSec;
            if (cpuPct > 100) cpuPct = 100;
            frameCounter = 0;
            accumWorkMs = 0;
            secStartTick = t1;
        }
    }

    ReleaseDC(hwnd, hdc);
    ShutdownSiliconHardware();
    VirtualFree(g_zBuf, 0, MEM_RELEASE);
    VirtualFree(g_backBuf, 0, MEM_RELEASE);
    return 0;
}