#include "pure.h"
#include <math.h>
/* v19 test of the round-corner seconds bar (BAR PURE block of C710auto.c). Screens are plain arrays; the "DIBs" are bottom-row-first like in the launcher. */
static WORD cleanD[SCR_W * SCR_H], workD[SCR_W * SCR_H];     /* DIBs: bottom row first */
static WORD scr[SCR_H][SCR_W];                               /* the screen, top row first */
#define RGB555(r,g,b) (((r)<<10)|((g)<<5)|(b))
static int ACC = RGB555(28,22,10), TRK = RGB555(3,3,4);
static int fails = 0;
#define CHECK(c,...) do{ if(!(c)){ fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } }while(0)

static void load_clean(int mode)
{
    int x, y;
    for (y = 0; y < SCR_H; y++) for (x = 0; x < SCR_W; x++) {
        WORD v = mode ? RGB555((x*7+y)&31,(x/3+y*5)&31,(x+y*3)&31) : RGB555(6,6,8);
        cleanD[(size_t)(SCR_H-1-y)*SCR_W+x] = v;
    }
    memcpy(workD, cleanD, sizeof workD);
}
static void screen_from_clean(void)
{
    int x, y;
    for (y = 0; y < SCR_H; y++) for (x = 0; x < SCR_W; x++) scr[y][x] = cleanD[(size_t)(SCR_H-1-y)*SCR_W+x];
}
/* same as the launcher's bar_range */
static void range(long lo, long hi, long arc)
{
    int sg, l, t, r, b, x, y;
    if (lo < 0) lo = 0; if (hi > SB_TOTAL) hi = SB_TOTAL; if (hi <= lo) return;
    sb_paint(cleanD, workD, lo, hi, arc, ACC, TRK);
    for (sg = 0; sg < SB_NSEG; sg++) if (sb_seg_box(lo, hi, sg, &l, &t, &r, &b))
        for (y = t; y < b; y++) for (x = l; x < r; x++) scr[y][x] = workD[(size_t)(SCR_H-1-y)*SCR_W+x];
}
static void write_ppm(const char *name, int zoom, int x0, int y0, int w, int h)
{
    FILE *f = fopen(name, "wb"); int x, y, zx, zy;
    fprintf(f, "P6\n%d %d\n255\n", w*zoom, h*zoom);
    for (y = y0; y < y0+h; y++) for (zy = 0; zy < zoom; zy++) for (x = x0; x < x0+w; x++) for (zx = 0; zx < zoom; zx++) {
        int p = scr[y][x]; fputc(((p>>10)&31)*255/31, f); fputc(((p>>5)&31)*255/31, f); fputc((p&31)*255/31, f); }
    fclose(f);
}

int main(int argc, char **argv)
{
    int x, y, i, s;
    sb_build();
    printf("pixels in list %d, total arc %d (LEN0 %d, LEN1 %d)\n", sb_npx, SB_TOTAL, SB_LEN0, SB_LEN1);
    /* 1. list: unique pixels, inside the ring zone, sorted by arc, every arc position has pixels */
    { static int seen[SCR_H][SCR_W]; int minper = 99, maxper = 0, straightbad = 0;
      for (i = 0; i < sb_npx; i++) { SbPx *q = &sb_px[i];
        CHECK(q->x >= 0 && q->x < SCR_W && q->y >= 0 && q->y < SCR_H, "pixel outside screen");
        CHECK(++seen[q->y][q->x] == 1, "pixel %d,%d twice", q->x, q->y);
        CHECK(q->s >= 0 && q->s < SB_TOTAL, "arc out of range %d", q->s);
        CHECK(q->pr > 0 && q->pr <= 256, "strength %d", q->pr);
        if (i) CHECK(q->s >= sb_px[i-1].s, "not sorted at %d", i); }
      for (s = 0; s < SB_TOTAL; s++) { int n = sb_first[s+1] - sb_first[s]; if (n < minper) minper = n; if (n > maxper) maxper = n; }
      printf("pixels per arc position: min %d max %d\n", minper, maxper);
      CHECK(minper >= 2, "an arc position has only %d pixels (gap in the ring)", minper);
      CHECK(sb_first[SB_TOTAL] == sb_npx, "list end");
      /* straight pieces are exactly like v18: 4 rows 256,256,220,140 */
      { int sg; for (sg = 0; sg < SB_NSEG; sg++) if (sg % 3 == 1) { int a = sb_segb[sg] + 3, cnt[4] = {0,0,0,0}, j;
          for (j = sb_first[a]; j < sb_first[a+1]; j++) { int pr = sb_px[j].pr; if (pr==256) cnt[0]++; else if (pr==220) cnt[1]++; else if (pr==140) cnt[2]++; else cnt[3]++; }
          if (cnt[0]!=2 || cnt[1]!=1 || cnt[2]!=1 || cnt[3]) straightbad++; }
        CHECK(!straightbad, "a straight piece differs from the v18 profile"); } }
    /* 2. no pixel of the ring zone far from a corner is missing: every pixel with distance < 4 from an edge outside the corner squares is listed */
    { static int seen[SCR_H][SCR_W]; int miss = 0;
      for (i = 0; i < sb_npx; i++) seen[sb_px[i].y][sb_px[i].x] = 1;
      for (y = 0; y < SCR_H; y++) for (x = 0; x < SCR_W; x++) {
        int inc = (x < SB_RO || x >= SCR_W-SB_RO) && (y < SB_RO || y >= SCR_H-SB_RO);
        int ring = (x<SB_T||x>=SCR_W-SB_T||y<SB_T||y>=SCR_H-SB_T);
        if (!inc && ring && !seen[y][x]) miss++; if (!ring && !inc && seen[y][x]) miss++; }
      CHECK(miss == 0, "%d straight ring pixels wrong", miss); }
    /* 3. arc mapping: monotonic, 15 s per quarter, continuous */
    { long prev = -1; int ms;
      for (ms = 0; ms < 60000; ms += 7) { long a = sb_arc256(ms); CHECK(a >= prev, "arc not monotonic at %d", ms); prev = a; }
      CHECK(sb_arc256(0) == 0, "start"); CHECK(sb_arc256(15000) == (long)SB_LEN0*256, "15s=%ld", sb_arc256(15000));
      CHECK(sb_arc256(30000) == (long)(SB_LEN0+SB_LEN1)*256, "30s"); CHECK(sb_arc256(45000) == (long)(2*SB_LEN0+SB_LEN1)*256, "45s");
      CHECK(sb_arc256(59999) <= SB_TOTAL*256L && sb_arc256(59999) > (long)(SB_TOTAL-3)*256, "59.999s=%ld", sb_arc256(59999)); }
    /* 4. incremental update == full repaint, with patterns that cross piece borders and corners */
    { int bad = 0, tests = 0, variant, ms; static WORD ref[SCR_H][SCR_W];
      load_clean(1);
      for (variant = 0; variant < 4; variant++) {
        long step = variant==0?33:(variant==1?120:(variant==2?17:700)), prev;
        screen_from_clean(); memcpy(workD, cleanD, sizeof workD);
        range(0, SB_TOTAL, sb_arc256(0)); prev = sb_arc256(0);
        for (ms = (int)step; ms < 60000; ms += (int)step) {
          long arc = sb_arc256(ms);
          range((prev>>8)-SB_BACK, (arc>>8)+SB_AHEAD+1, arc); prev = arc;
          if (ms % 997 < step) { WORD keep[SCR_H][SCR_W]; static WORD w2[SCR_W*SCR_H]; memcpy(keep, scr, sizeof keep); memcpy(w2, workD, sizeof w2);
            screen_from_clean(); memcpy(workD, cleanD, sizeof workD); range(0, SB_TOTAL, arc); memcpy(ref, scr, sizeof ref);
            memcpy(scr, keep, sizeof keep); memcpy(workD, w2, sizeof w2); tests++;
            if (memcmp(ref, scr, sizeof ref)) bad++; } } }
      CHECK(bad == 0, "incremental differs from full in %d of %d checks", bad, tests);
      printf("incremental==full: %d checks, %d bad\n", tests, bad); }
    /* 5. only listed pixels change; the screen corners keep the wallpaper (the frame is round) */
    { int diff = 0; static int listed[SCR_H][SCR_W]; for (i = 0; i < sb_npx; i++) listed[sb_px[i].y][sb_px[i].x] = 1;
      load_clean(1); screen_from_clean(); range(0, SB_TOTAL, sb_arc256(30000));
      for (y = 0; y < SCR_H; y++) for (x = 0; x < SCR_W; x++)
        if (!listed[y][x] && scr[y][x] != cleanD[(size_t)(SCR_H-1-y)*SCR_W+x]) diff++;
      CHECK(diff == 0, "%d pixels outside the ring changed", diff);
      CHECK(!listed[0][0] && !listed[0][SCR_W-1] && !listed[SCR_H-1][0] && !listed[SCR_H-1][SCR_W-1], "a screen corner pixel is part of the ring (not round)");
      CHECK(scr[0][0] == cleanD[(size_t)(SCR_H-1)*SCR_W+0] && scr[SCR_H-1][SCR_W-1] == cleanD[SCR_W-1], "screen corner pixels were painted"); }
    /* 6. clockwise order: lit pixels at the quarter times */
    { long ts[5] = {7500,22500,37500,52500,59990}; int k;
      for (k = 0; k < 5; k++) { int top=0,right=0,bottom=0,left=0; load_clean(0); screen_from_clean(); range(0, SB_TOTAL, sb_arc256(ts[k]));
        for (y = 0; y < SCR_H; y++) for (x = 0; x < SCR_W; x++) { int p = scr[y][x]; if (((p>>10)&31) > 6) {   /* v21: 50 % opaque bar -> lower threshold */ if (y < SB_T+2 && x > 40 && x < SCR_W-40) top++; if (x >= SCR_W-SB_T-2 && y > 40 && y < SCR_H-40) right++; if (y >= SCR_H-SB_T-2 && x > 40 && x < SCR_W-40) bottom++; if (x < SB_T+2 && y > 40 && y < SCR_H-40) left++; } }
        printf("t=%ld ms lit: top %d right %d bottom %d left %d\n", ts[k], top, right, bottom, left);
        if (k == 0) CHECK(top > 100 && !right && !bottom && !left, "7.5 s");
        if (k == 1) CHECK(top > 200 && right > 80 && !bottom && !left, "22.5 s");
        if (k == 2) CHECK(top > 200 && right > 150 && bottom > 80 && !left, "37.5 s");
        if (k == 3) CHECK(top > 200 && right > 150 && bottom > 200 && left > 80, "52.5 s");
        if (k == 4) CHECK(top > 200 && right > 150 && bottom > 200 && left > 150, "59.99 s"); } }
    /* 7. pictures for the eye (zoomed corners) when a directory is given */
    if (argc > 1) { char nm[200]; long ts[4] = {12000, 14900, 15600, 59000}; int k, cr[4][2] = {{250,0},{250,0},{250,0},{0,0}};
      for (k = 0; k < 4; k++) { load_clean(0); screen_from_clean(); range(0, SB_TOTAL, sb_arc256(ts[k]));
        snprintf(nm, sizeof nm, "%s/corner_%d.ppm", argv[1], k); write_ppm(nm, 6, cr[k][0], cr[k][1], 70, 50); }
      load_clean(0); screen_from_clean(); range(0, SB_TOTAL, sb_arc256(33000)); snprintf(nm, sizeof nm, "%s/whole.ppm", argv[1]); write_ppm(nm, 3, 0, 0, SCR_W, SCR_H); }
    printf(fails ? "SOME TESTS FAILED\n" : "ALL TESTS PASSED\n");
    return fails ? 1 : 0;
}
