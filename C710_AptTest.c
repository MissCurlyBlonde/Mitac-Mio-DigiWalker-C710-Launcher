/* === START SECTION 1 OF 4 === */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 320
#define SCREEN_H 240
/* True 15-bit RGB555 matching Windows CE CreateDIBSection(16, BI_RGB) */
#define RGB555(r,g,b) ((WORD)((((r) & 0xF8) << 7) | (((g) & 0xF8) << 2) | (((b) & 0xF8) >> 3)))

static HDC     g_memDC  = NULL;
static HBITMAP g_hBmp   = NULL;
static HBITMAP g_oldBm  = NULL;
static WORD   *g_fb     = NULL;
static HFONT   g_fntSm  = NULL;

static int     g_sceneMode = 0; /* 0=BALCONY, 1=LOUNGE, 2=WATCH DECOY, 3=TUXEDO */
static int     g_tick      = 0;

static void PutPx(int x, int y, WORD c) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) g_fb[y * SCREEN_W + x] = c;
}

static WORD Blend555(WORD bg, WORD fg, int alpha256) {
    int br = (bg >> 7) & 0xF8, bgc = (bg >> 2) & 0xF8, bb = (bg << 3) & 0xF8;
    int fr = (fg >> 7) & 0xF8, fgc = (fg >> 2) & 0xF8, fb = (fg << 3) & 0xF8;
    int r = br + (((fr - br) * alpha256) >> 8);
    int g = bgc + (((fgc - bgc) * alpha256) >> 8);
    int b = bb + (((fb - bb) * alpha256) >> 8);
    return RGB555(r, g, b);
}

static void FillRect555(int x, int y, int w, int h, WORD c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (int j = 0; j < h; j++) {
        WORD *row = g_fb + (y + j) * SCREEN_W + x;
        for (int i = 0; i < w; i++) row[i] = c;
    }
}

static void GradV(int x, int y, int w, int h, WORD top, WORD bot) {
    int r1 = (top >> 7) & 0xF8, g1 = (top >> 2) & 0xF8, b1 = (top << 3) & 0xF8;
    int r2 = (bot >> 7) & 0xF8, g2 = (bot >> 2) & 0xF8, b2 = (bot << 3) & 0xF8;
    for (int j = 0; j < h; j++) {
        int r = r1 + ((r2 - r1) * j) / (h > 1 ? h - 1 : 1);
        int g = g1 + ((g2 - g1) * j) / (h > 1 ? h - 1 : 1);
        int b = b1 + ((b2 - b1) * j) / (h > 1 ? h - 1 : 1);
        FillRect555(x, y + j, w, 1, RGB555(r, g, b));
    }
}

/* Smooth Lambertian + Rim-Lit Muscle & Skin Shader */
static WORD ShadeSkin(float nx, float ny, float nz, int warmTint) {
    float lx = -0.45f, ly = -0.35f, lz = 0.82f;
    float diff = nx * lx + ny * ly + nz * lz;
    if (diff < 0.0f) diff = 0.0f;
    float rim = (1.0f - nz);
    rim = rim * rim * 0.35f;
    float lit = 0.34f + diff * 0.62f + rim;
    if (lit > 1.08f) lit = 1.08f;
    int r = (int)((238 + warmTint) * lit);
    int g = (int)((182 + warmTint / 2) * lit);
    int b = (int)(146 * lit);
    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
    return RGB555(r, g, b);
}

static void SculptCapsule(float x1, float y1, float x2, float y2, float r1, float r2, WORD baseCol, int isSkin) {
    int minX = (int)((x1 < x2 ? x1 : x2) - (r1 > r2 ? r1 : r2) - 2);
    int maxX = (int)((x1 > x2 ? x1 : x2) + (r1 > r2 ? r1 : r2) + 2);
    int minY = (int)((y1 < y2 ? y1 : y2) - (r1 > r2 ? r1 : r2) - 2);
    int maxY = (int)((y1 > y2 ? y1 : y2) + (r1 > r2 ? r1 : r2) + 2);
    float vx = x2 - x1, vy = y2 - y1;
    float len2 = vx * vx + vy * vy;
    if (len2 < 0.001f) len2 = 0.001f;

    int br = (baseCol >> 7) & 0xF8, bg = (baseCol >> 2) & 0xF8, bb = (baseCol << 3) & 0xF8;

    for (int py = minY; py <= maxY; py++) {
        if ((unsigned)py >= SCREEN_H) continue;
        for (int px = minX; px <= maxX; px++) {
            if ((unsigned)px >= SCREEN_W) continue;
            float wx = (float)px - x1, wy = (float)py - y1;
            float t = (wx * vx + wy * vy) / len2;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            float cx = x1 + vx * t, cy = y1 + vy * t;
            float rad = r1 + (r2 - r1) * t;
            float dx = (float)px - cx, dy = (float)py - cy;
            float d = sqrtf(dx * dx + dy * dy);
            if (d <= rad + 1.0f) {
                float nx = dx / (rad > 0.5f ? rad : 0.5f);
                float ny = dy / (rad > 0.5f ? rad : 0.5f);
                float nz2 = 1.0f - nx * nx - ny * ny;
                float nz = nz2 > 0.0f ? sqrtf(nz2) : 0.0f;
                WORD c;
                if (isSkin) {
                    c = ShadeSkin(nx, ny, nz, 4);
                } else {
                    float lit = 0.42f + (-nx * 0.45f - ny * 0.30f + nz * 0.80f) * 0.55f;
                    if (lit < 0.25f) lit = 0.25f; if (lit > 1.15f) lit = 1.15f;
                    int r = (int)(br * lit), g = (int)(bg * lit), b = (int)(bb * lit);
                    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
                    c = RGB555(r, g, b);
                }
                if (d > rad) {
                    int aa = (int)((1.0f - (d - rad)) * 255.0f);
                    if (aa > 0) PutPx(px, py, Blend555(g_fb[py * SCREEN_W + px], c, aa));
                } else {
                    PutPx(px, py, c);
                }
            }
        }
    }
}
/* === END SECTION 1 OF 4 === */




/* === START SECTION 2 OF 4 === */
static void DrawApartmentBackground(int mode, int tick) {
    if (mode == 0) {
        /* Golden-Hour Morning Balcony overlooking City & Carpathian Peaks */
        GradV(0, 0, SCREEN_W, 136, RGB555(28, 62, 118), RGB555(236, 158, 96));
        /* Warm sun glow on horizon */
        for (int dy = -28; dy <= 28; dy++) {
            for (int dx = -28; dx <= 28; dx++) {
                int d2 = dx * dx + dy * dy;
                if (d2 < 784) {
                    int a = ((784 - d2) * 140) / 784;
                    int px = 64 + dx, py = 104 + dy;
                    if ((unsigned)px < SCREEN_W && (unsigned)py < 136) {
                        PutPx(px, py, Blend555(g_fb[py * SCREEN_W + px], RGB555(255, 232, 168), a));
                    }
                }
            }
        }
        /* Layered city buildings with lit windows */
        FillRect555(8, 88, 28, 48, RGB555(34, 46, 70));
        FillRect555(40, 74, 34, 62, RGB555(26, 36, 58));
        FillRect555(228, 82, 36, 54, RGB555(30, 42, 66));
        FillRect555(268, 68, 44, 68, RGB555(22, 32, 52));
        for (int wy = 82; wy < 126; wy += 12) {
            FillRect555(46, wy, 4, 5, RGB555(255, 224, 130));
            FillRect555(58, wy + 4, 4, 5, RGB555(255, 218, 128));
            FillRect555(276, wy, 5, 6, RGB555(255, 218, 128));
            FillRect555(292, wy + 4, 5, 6, RGB555(255, 218, 128));
        }
        /* Balcony stone floor + frosted glass & brushed steel railing */
        GradV(0, 136, SCREEN_W, 104, RGB555(68, 58, 52), RGB555(32, 28, 26));
        for (int y = 122; y < 164; y++) {
            for (int x = 0; x < SCREEN_W; x++) {
                PutPx(x, y, Blend555(g_fb[y * SCREEN_W + x], RGB555(168, 212, 244), 68));
            }
        }
        GradV(0, 118, SCREEN_W, 5, RGB555(210, 226, 240), RGB555(118, 136, 154));
        for (int x = 12; x < SCREEN_W; x += 36) {
            FillRect555(x, 123, 3, 42, RGB555(132, 150, 168));
        }
    } else if (mode == 3) {
        /* Evening Penthouse Lounge with Warm Sconce Lighting */
        GradV(0, 0, SCREEN_W, 162, RGB555(14, 22, 40), RGB555(26, 38, 64));
        GradV(0, 162, SCREEN_W, 78, RGB555(44, 30, 22), RGB555(20, 14, 10));
        for (int s = 0; s < 2; s++) {
            int sx = (s == 0) ? 52 : 268;
            for (int dy = -36; dy <= 36; dy++) {
                for (int dx = -28; dx <= 28; dx++) {
                    float d = sqrtf((float)(dx * dx) / 784.0f + (float)(dy * dy) / 1296.0f);
                    if (d < 1.0f) {
                        int a = (int)((1.0f - d) * 145.0f);
                        PutPx(sx + dx, 68 + dy, Blend555(g_fb[(68 + dy) * SCREEN_W + (sx + dx)], RGB555(255, 214, 132), a));
                    }
                }
            }
            GradV(sx - 5, 58, 10, 20, RGB555(255, 244, 210), RGB555(220, 175, 96));
        }
    } else {
        /* Modern Studio Apartment Interior (Window, Sofa & Cast-Iron Dumbbells) */
        GradV(0, 0, SCREEN_W, 158, RGB555(44, 54, 70), RGB555(28, 34, 46));
        /* Large Apartment Window with Daytime Sky & Distant Mountain Ridge */
        GradV(18, 22, 82, 88, RGB555(86, 148, 214), RGB555(178, 214, 244));
        for (int x = 18; x < 100; x++) {
            int ridge = 86 - (int)(sin((double)(x - 18) * 0.08) * 12.0);
            GradV(x, ridge, 1, 110 - ridge, RGB555(64, 92, 128), RGB555(48, 72, 104));
        }
        FillRect555(16, 20, 86, 3, RGB555(218, 226, 236));
        FillRect555(16, 109, 86, 4, RGB555(218, 226, 236));
        FillRect555(58, 22, 3, 88, RGB555(218, 226, 236));
        FillRect555(18, 64, 82, 3, RGB555(218, 226, 236));

        /* Warm Oak Hardwood Planks */
        GradV(0, 158, SCREEN_W, 82, RGB555(126, 86, 52), RGB555(78, 50, 28));
        for (int y = 168; y < 236; y += 14) FillRect555(0, y, SCREEN_W, 1, RGB555(64, 40, 22));

        /* Modern Charcoal Sofa on Left */
        GradV(10, 124, 92, 32, RGB555(58, 72, 94), RGB555(38, 48, 64));
        GradV(8, 142, 96, 26, RGB555(72, 88, 114), RGB555(44, 56, 74));

        /* Cast-Iron Gym Dumbbells on Floor (Right) */
        GradV(244, 174, 40, 4, RGB555(190, 200, 212), RGB555(110, 118, 128));
        SculptCapsule(244, 169, 244, 183, 6.0f, 6.0f, RGB555(48, 52, 60), 0);
        SculptCapsule(284, 169, 284, 183, 6.0f, 6.0f, RGB555(48, 52, 60), 0);
    }
    (void)tick;
}

static void DrawCharacterBody(int mode, int cx, int shY) {
    WORD whtCol = RGB555(242, 246, 252);
    WORD jnsCol = RGB555(48, 82, 132);
    WORD tuxCol = RGB555(22, 38, 74);

    /* --- 1. ATHLETIC LEGS & FOOTWEAR --- */
    if (mode == 1) {
        /* Relaxed Home Attire: Sculpted Quad/Calf Muscles + White Briefs + White Crew Socks */
        SculptCapsule((float)(cx - 13), 138.0f, (float)(cx - 16), 172.0f, 10.5f, 8.2f, 0, 1);
        SculptCapsule((float)(cx - 16), 172.0f, (float)(cx - 17), 202.0f, 8.0f, 5.8f, 0, 1);
        SculptCapsule((float)(cx + 13), 138.0f, (float)(cx + 16), 172.0f, 10.5f, 8.2f, 0, 1);
        SculptCapsule((float)(cx + 16), 172.0f, (float)(cx + 17), 202.0f, 8.0f, 5.8f, 0, 1);
        /* Crisp White Crew Socks */
        SculptCapsule((float)(cx - 17), 182.0f, (float)(cx - 18), 206.0f, 6.6f, 6.2f, whtCol, 0);
        SculptCapsule((float)(cx + 17), 182.0f, (float)(cx + 18), 206.0f, 6.6f, 6.2f, whtCol, 0);
        /* Fitted European White Briefs */
        SculptCapsule((float)(cx - 11), 129.0f, (float)(cx + 11), 129.0f, 9.5f, 9.5f, whtCol, 0);
        SculptCapsule((float)cx, 132.0f, (float)cx, 143.0f, 9.0f, 5.0f, whtCol, 0);
        FillRect555(cx - 20, 123, 40, 3, RGB555(198, 208, 222));
    } else if (mode == 3) {
        /* Tailored Dark Navy Tuxedo Trousers & Gloss Dress Shoes */
        SculptCapsule((float)(cx - 12), 134.0f, (float)(cx - 14), 203.0f, 10.0f, 7.6f, tuxCol, 0);
        SculptCapsule((float)(cx + 12), 134.0f, (float)(cx + 14), 203.0f, 10.0f, 7.6f, tuxCol, 0);
        SculptCapsule((float)(cx - 14), 206.0f, (float)(cx - 20), 207.0f, 4.8f, 3.8f, RGB555(24, 28, 34), 0);
        SculptCapsule((float)(cx + 14), 206.0f, (float)(cx + 20), 207.0f, 4.8f, 3.8f, RGB555(24, 28, 34), 0);
    } else {
        /* Fitted Denim Skinny Jeans & Clean White Sneakers */
        SculptCapsule((float)(cx - 12), 134.0f, (float)(cx - 14), 200.0f, 9.8f, 7.2f, jnsCol, 0);
        SculptCapsule((float)(cx + 12), 134.0f, (float)(cx + 14), 200.0f, 9.8f, 7.2f, jnsCol, 0);
        SculptCapsule((float)(cx - 14), 204.0f, (float)(cx - 21), 205.0f, 5.2f, 4.2f, whtCol, 0);
        SculptCapsule((float)(cx + 14), 204.0f, (float)(cx + 21), 205.0f, 5.2f, 4.2f, whtCol, 0);
    }

    /* --- 2. SCULPTED V-TAPER GYM TORSO (PECS, LATS & SIX-PACK RELIEF) --- */
    /* Broad Deltoid Shoulders & Trapezius */
    SculptCapsule((float)(cx - 22), (float)(shY + 2), (float)(cx + 22), (float)(shY + 2), 11.0f, 11.0f, 0, 1);

    if (mode == 3) {
        /* Luxury Dark Navy Tuxedo Jacket + Crisp White Shirt + Silk Bow Tie */
        for (int row = 0; row < 54; row++) {
            float t = (float)row / 54.0f;
            float hw = 27.5f - t * 8.5f;
            for (int dx = -(int)hw; dx <= (int)hw; dx++) {
                float nx = (float)dx / hw;
                float lit = 0.45f + (-nx * 0.40f + 0.55f) * 0.55f;
                PutPx(cx + dx, shY + row, RGB555((int)(22 * lit), (int)(40 * lit), (int)(78 * lit)));
            }
        }
        /* Crisp White V-Front Shirt & Bow Tie */
        for (int row = 0; row < 34; row++) {
            int vw = 10 - (row * 9) / 34;
            if (vw > 0) FillRect555(cx - vw, shY + row, vw * 2, 1, RGB555(250, 252, 255));
        }
        FillRect555(cx - 6, shY + 2, 12, 4, RGB555(18, 22, 30));
        PutPx(cx, shY + 13, RGB555(30, 36, 46));
        PutPx(cx, shY + 21, RGB555(30, 36, 46));
    } else {
        /* Fitted White Athletic Tank Top Over Sculpted Pectorals & Abs */
        for (int row = 0; row < 52; row++) {
            float t = (float)row / 52.0f;
            float hw = 24.5f - t * 6.8f;
            for (int dx = -(int)hw; dx <= (int)hw; dx++) {
                float nx = (float)dx / hw;
                /* Subtle anatomical pectoral & abdominal relief beneath tight cotton */
                float pecCurve = (row >= 8 && row <= 22) ? cosf(nx * 3.14f) * 0.12f : 0.0f;
                float abGroove = (row > 22 && abs(dx) < 3) ? -0.10f : 0.0f;
                float lit = 0.72f + (-nx * 0.24f) + pecCurve + abGroove;
                if (lit > 1.0f) lit = 1.0f; if (lit < 0.52f) lit = 0.52f;
                int cVal = (int)(246 * lit);
                PutPx(cx + dx, shY + row, RGB555(cVal, cVal + 2, cVal + 6));
            }
        }
        /* Deep Athletic Scoop Neckline showing Upper Chest & Clavicles */
        SculptCapsule((float)cx, (float)(shY - 2), (float)cx, (float)(shY + 7), 10.5f, 8.5f, 0, 1);
    }
}
/* === END SECTION 2 OF 4 === */




/* === START SECTION 3 OF 4 === */
static void DrawCharacterHeadAndArms(int mode, int tick, int cx, int shY, int headY) {
    WORD tuxCol = RGB555(22, 38, 74);
    int isTux = (mode == 3) ? 0 : 1;
    WORD armCol = (mode == 3) ? tuxCol : 0;

    /* Right Arm (Viewer's Left): Sculpted Deltoid, Bicep Peak & Forearm */
    SculptCapsule((float)(cx - 27), (float)(shY + 4), (float)(cx - 33), (float)(shY + 32), 8.2f, 6.8f, armCol, isTux);
    SculptCapsule((float)(cx - 33), (float)(shY + 32), (float)(cx - 29), (float)(shY + 58), 6.6f, 4.6f, armCol, isTux);
    SculptCapsule((float)(cx - 29), (float)(shY + 60), (float)(cx - 29), (float)(shY + 63), 4.5f, 3.8f, 0, 1);

    /* Left Arm (Viewer's Right): Raises Smartwatch in Mode 2 (THINKING DECOY) */
    if (mode == 2) {
        SculptCapsule((float)(cx + 27), (float)(shY + 4), (float)(cx + 36), (float)(shY + 29), 8.2f, 6.8f, armCol, isTux);
        SculptCapsule((float)(cx + 36), (float)(shY + 29), (float)(cx + 13), (float)(shY + 20), 6.6f, 4.6f, armCol, isTux);
        SculptCapsule((float)(cx + 11), (float)(shY + 19), (float)(cx + 8),  (float)(shY + 19), 4.2f, 3.6f, 0, 1);
        /* Glowing Smartwatch on Raised Wrist */
        FillRect555(cx + 14, shY + 14, 9, 10, RGB555(22, 26, 34));
        WORD pulse = ((tick / 4) % 2 == 0) ? RGB555(54, 198, 255) : RGB555(92, 242, 186);
        FillRect555(cx + 16, shY + 16, 5, 6, pulse);
    } else {
        SculptCapsule((float)(cx + 27), (float)(shY + 4), (float)(cx + 33), (float)(shY + 32), 8.2f, 6.8f, armCol, isTux);
        SculptCapsule((float)(cx + 33), (float)(shY + 32), (float)(cx + 29), (float)(shY + 58), 6.6f, 4.6f, armCol, isTux);
        SculptCapsule((float)(cx + 29), (float)(shY + 60), (float)(cx + 29), (float)(shY + 63), 4.5f, 3.8f, 0, 1);
        /* Smartwatch on Left Wrist */
        FillRect555(cx + 25, shY + 51, 8, 5, RGB555(22, 26, 34));
        FillRect555(cx + 27, shY + 52, 4, 3, RGB555(54, 188, 255));
        /* Ceramic Morning Coffee Mug with Rising Steam in Mode 0 (BALCONY) */
        if (mode == 0) {
            GradV(cx + 24, shY + 56, 11, 12, RGB555(245, 248, 252), RGB555(188, 196, 208));
            int wisp = (tick / 3) % 7;
            PutPx(cx + 29, shY + 52 - wisp, RGB555(250, 250, 255));
            PutPx(cx + 31, shY + 50 - ((wisp + 2) % 7), RGB555(235, 240, 248));
        }
    }

    /* Strong Muscular Neck */
    SculptCapsule((float)cx, (float)(headY + 11), (float)cx, (float)(shY - 1), 7.2f, 8.6f, 0, 1);

    /* Per-Pixel Shaded Handsome Face (Cheekbones, Chiseled Jaw & Nose Bridge) */
    for (int dy = -18; dy <= 18; dy++) {
        for (int dx = -15; dx <= 15; dx++) {
            float halfW = (dy > 4) ? (14.5f - (float)(dy - 4) * 0.42f) : 14.5f;
            float nx = (float)dx / halfW;
            float ny = (float)dy / 18.0f;
            float d2 = nx * nx + ny * ny;
            if (d2 <= 1.0f) {
                float nz = sqrtf(1.0f - d2);
                /* Subtle nose ridge & cheekbone highlight */
                if (abs(dx) <= 2 && dy >= -4 && dy <= 5) nz += 0.14f;
                if (nz > 1.0f) nz = 1.0f;
                PutPx(cx + dx, headY + dy, ShadeSkin(nx * 0.85f, ny * 0.85f, nz, 5));
            }
        }
    }

    /* Modern Blonde Fade Haircut (Tapered Sides + Textured Golden-Blonde Top) */
    for (int dy = -21; dy <= -8; dy++) {
        for (int dx = -15; dx <= 15; dx++) {
            float nx = (float)dx / 15.0f;
            float ny = (float)(dy + 14) / 7.5f;
            if (nx * nx + ny * ny <= 1.0f) {
                float strand = sinf((float)dx * 1.15f + (float)dy * 0.4f) * 0.12f;
                float lit = 0.65f + (-nx * 0.35f - ny * 0.25f) * 0.35f + strand;
                if (lit > 1.05f) lit = 1.05f; if (lit < 0.42f) lit = 0.42f;
                PutPx(cx + dx, headY + dy, RGB555((int)(238 * lit), (int)(204 * lit), (int)(122 * lit)));
            }
        }
    }
    /* Tapered Fade Sideburns */
    FillRect555(cx - 15, headY - 11, 2, 9, RGB555(178, 152, 96));
    FillRect555(cx + 13, headY - 11, 2, 9, RGB555(162, 138, 86));

    /* Sculpted Blonde Eyebrows & Sapphire Blue Eyes */
    FillRect555(cx - 9, headY - 5, 6, 2, RGB555(166, 138, 78));
    FillRect555(cx + 3, headY - 5, 6, 2, RGB555(166, 138, 78));
    if ((tick % 55) == 0) {
        FillRect555(cx - 8, headY - 1, 5, 1, RGB555(156, 114, 92));
        FillRect555(cx + 3, headY - 1, 5, 1, RGB555(156, 114, 92));
    } else {
        FillRect555(cx - 8, headY - 2, 5, 3, RGB555(248, 250, 255));
        FillRect555(cx + 3, headY - 2, 5, 3, RGB555(248, 250, 255));
        FillRect555(cx - 6, headY - 2, 3, 3, RGB555(38, 124, 218)); /* Sapphire blue iris */
        FillRect555(cx + 4, headY - 2, 3, 3, RGB555(38, 124, 218));
        PutPx(cx - 6, headY - 2, RGB555(255, 255, 255)); /* Eye catchlight */
        PutPx(cx + 4, headY - 2, RGB555(255, 255, 255));
    }

    /* Natural Lips & Subtle Smirk */
    if (mode == 2 && ((tick / 3) % 2 == 0)) {
        FillRect555(cx - 4, headY + 8, 8, 3, RGB555(164, 94, 88));
    } else {
        FillRect555(cx - 5, headY + 9, 10, 1, RGB555(178, 108, 100));
        FillRect555(cx - 4, headY + 10, 8, 1, RGB555(204, 134, 124));
    }
}
/* === END SECTION 3 OF 4 === */




/* === START SECTION 4 OF 4 === */
static void DrawHudOverlay(int mode) {
    GradV(294, 4, 22, 20, RGB555(215, 64, 64), RGB555(145, 28, 28));
    SelectObject(g_memDC, g_fntSm);
    SetBkMode(g_memDC, TRANSPARENT);
    SetTextColor(g_memDC, RGB(255, 255, 255));
    RECT rX = { 294, 4, 316, 24 };
    DrawTextW(g_memDC, L"X", -1, &rX, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    GradV(8, 6, 214, 20, RGB555(22, 46, 82), RGB555(12, 26, 48));
    const wchar_t *titles[4] = {
        L"BALCONY: Morning Coffee & View",
        L"LOUNGE: Relaxed Home Attire",
        L"WATCH DECOY: Checking Ping...",
        L"EVENING: Dark Navy Tuxedo"
    };
    RECT rT = { 14, 6, 218, 26 };
    SetTextColor(g_memDC, RGB(210, 238, 255));
    DrawTextW(g_memDC, titles[mode % 4], -1, &rT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const wchar_t *labels[4] = { L"BALCONY", L"LOUNGE", L"WATCH", L"TUXEDO" };
    for (int i = 0; i < 4; i++) {
        int bx = 6 + i * 78;
        BOOL act = (mode == i);
        GradV(bx, 214, 74, 22,
              act ? RGB555(46, 148, 228) : RGB555(26, 48, 82),
              act ? RGB555(22, 88, 156)  : RGB555(14, 28, 50));
        RECT rb = { bx, 214, bx + 74, 236 };
        SetTextColor(g_memDC, RGB(255, 255, 255));
        DrawTextW(g_memDC, labels[i], -1, &rb, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HDC hdc = GetDC(hwnd);
            g_memDC = CreateCompatibleDC(hdc);
            BITMAPINFO bmi;
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth       = SCREEN_W;
            bmi.bmiHeader.biHeight      = -SCREEN_H;
            bmi.bmiHeader.biPlanes      = 1;
            bmi.bmiHeader.biBitCount    = 16;
            bmi.bmiHeader.biCompression = BI_RGB;
            g_hBmp = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, (void **)&g_fb, NULL, 0);
            g_oldBm = (HBITMAP)SelectObject(g_memDC, g_hBmp);
            LOGFONTW lf;
            memset(&lf, 0, sizeof(lf));
            lf.lfHeight = 13; lf.lfWeight = FW_BOLD;
            wcscpy(lf.lfFaceName, L"Tahoma");
            g_fntSm = CreateFontIndirectW(&lf);
            ReleaseDC(hwnd, hdc);
            SetTimer(hwnd, 1, 70, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1) {
                g_tick++;
                int breath = (int)(sin((double)g_tick * 0.14) * 1.6);
                DrawApartmentBackground(g_sceneMode, g_tick);
                DrawCharacterBody(g_sceneMode, 160, 84 + breath);
                DrawCharacterHeadAndArms(g_sceneMode, g_tick, 160, 84 + breath, 56 + breath);
                DrawHudOverlay(g_sceneMode);
                HDC hdc = GetDC(hwnd);
                BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, g_memDC, 0, 0, SRCCOPY);
                ReleaseDC(hwnd, hdc);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            int tx = (short)LOWORD(lParam), ty = (short)HIWORD(lParam);
            if (tx >= 286 && ty <= 30) {
                PostQuitMessage(0);
                return 0;
            }
            if (ty >= 210) {
                int idx = (tx - 6) / 78;
                if (idx >= 0 && idx < 4) g_sceneMode = idx;
            }
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            if (g_memDC) {
                SelectObject(g_memDC, g_oldBm);
                DeleteObject(g_hBmp);
                DeleteObject(g_fntSm);
                DeleteDC(g_memDC);
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"C710_AptTest_Class";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"C710_AptTest_Class", L"C710 AptTest",
                              WS_POPUP | WS_VISIBLE, 0, 0, SCREEN_W, SCREEN_H,
                              NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
/* === END SECTION 4 OF 4 === */
