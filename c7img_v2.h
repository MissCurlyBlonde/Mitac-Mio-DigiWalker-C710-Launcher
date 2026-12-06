/* c7img_v2.h - True 8-bit RGBA PNG/GIF/JPEG decoder for Theme File System v2 */
#ifndef C7IMG_V2_H
#define C7IMG_V2_H

#include "c7img.h"
/*
 * c7img.h - PNG, GIF and JPEG decoders for the C710 picture viewer.
 *
 * Pure C: no Windows calls, no libraries, so the same code is tested on a PC against real pictures.
 *
 *   u8 *c7ir_decode(const u8 *data, u32 size, int *w, int *h, int maxw, int maxh);
 *
 * Returns the picture as RGB, 3 bytes per pixel, top row first (malloc'ed: free() it), or NULL with c7ir_err set.
 * Pictures larger than maxw x maxh are shrunk (box average, best quality) while they are decoded.
 *   PNG   all colour types, 1/2/4/8/16 bit, palette, transparency, interlaced (Adam7)
 *   GIF   the first picture of the file, palettes, interlaced, transparency
 *   JPEG  baseline / extended sequential, 1 or 3 components, any sampling, restart markers, EXIF rotation
 *         (progressive JPEG is not supported: c7ir_err says so)
 * Transparent areas are shown over a grey chequerboard.
 */
#ifndef C7IMG_V2_RGBA_H
#define C7IMG_V2_RGBA_H

#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

static const char *c7ir_err = "";
#define C7I_MAX_RAW (56u * 1024u * 1024u)       /* biggest PNG data we unpack */
#define C7I_MAX_PLANES (40u * 1024u * 1024u)    /* biggest JPEG planes we keep */

static u8 c7ir_checker(int x, int y)
{
    return (u8)((((x >> 3) + (y >> 3)) & 1) ? 176 : 128);
}

static void c7ir_blend(u8 *o, int r, int g, int b, int a, int x, int y)
{
    (void)x; (void)y;
    o[0] = (u8)r; o[1] = (u8)g; o[2] = (u8)b; o[3] = (u8)a;
}

/* ---------------------------------------------------------------- shrinking (box average) */
static u8 *c7ir_shrink(u8 *src, int w, int h, int ow, int oh)
{
    u8 *out = (u8 *)malloc((size_t)ow * oh * 4);
    u32 *acc;
    u32 *cc;
    int x, y, dy = -1, lastdy = 0;
    u32 rows = 0;
    if (!out)
        return NULL;
    acc = (u32 *)calloc((size_t)ow * 4, sizeof(u32));
    cc = (u32 *)calloc((size_t)ow, sizeof(u32));
    if (!acc || !cc) {
        free(out); free(acc); free(cc);
        return NULL;
    }
    for (x = 0; x < w; x++)
        cc[(size_t)x * ow / w]++;
    for (y = 0; y <= h; y++) {
        dy = (y < h) ? (int)((size_t)y * oh / h) : -2;
        if (y > 0 && (dy != lastdy)) {                 /* flush the finished output row */
            u8 *o = out + (size_t)lastdy * ow * 4;
            for (x = 0; x < ow; x++) {
                u32 n = cc[x] * rows;
                if (!n) n = 1;
                o[x * 4] = (u8)((acc[x * 4] + n / 2) / n);
                o[x * 4 + 1] = (u8)((acc[x * 4 + 1] + n / 2) / n);
                o[x * 4 + 2] = (u8)((acc[x * 4 + 2] + n / 2) / n);
            }
            memset(acc, 0, (size_t)ow * 4 * sizeof(u32));
            rows = 0;
        }
        if (y == h)
            break;
        {
            const u8 *s = src + (size_t)y * w * 4;
            for (x = 0; x < w; x++) {
                size_t dx = (size_t)x * ow / w;
                acc[dx * 4] += s[x * 4];
                acc[dx * 4 + 1] += s[x * 4 + 1];
                acc[dx * 4 + 2] += s[x * 4 + 2];
            }
        }
        rows++;
        lastdy = dy;
    }
    free(acc);
    free(cc);
    return out;
}

/* applies the size limit to a finished RGB picture */
static u8 *c7ir_fit(u8 *rgb, int *w, int *h, int maxw, int maxh)
{
    if (rgb && maxw > 0 && maxh > 0 && (*w > maxw || *h > maxh)) {
        int ow, oh;
        u8 *n;
        if ((u32)maxw * (u32)*h <= (u32)maxh * (u32)*w) {          /* integer maths only: the device has no FPU */
            ow = maxw; oh = (int)(((u32)*h * (u32)maxw + (u32)*w / 2) / (u32)*w);
        } else {
            oh = maxh; ow = (int)(((u32)*w * (u32)maxh + (u32)*h / 2) / (u32)*h);
        }
        if (ow < 1) ow = 1;
        if (oh < 1) oh = 1;
        n = c7ir_shrink(rgb, *w, *h, ow, oh);
        free(rgb);
        if (!n) {
            c7ir_err = "Not enough memory";
            return NULL;
        }
        *w = ow; *h = oh;
        return n;
    }
    return rgb;
}

/* ================================================================ inflate (zlib) */
typedef struct { const u8 *p, *e; u32 buf; int cnt; } c7ir_br;

static void c7ir_fill(c7ir_br *b)
{
    while (b->cnt <= 24) {
        u32 v = (b->p < b->e) ? *b->p++ : 0;
        b->buf |= v << b->cnt;
        b->cnt += 8;
    }
}

static u32 c7ir_bits(c7ir_br *b, int n)
{
    u32 r;
    if (n == 0)
        return 0;
    c7ir_fill(b);
    r = b->buf & ((1u << n) - 1u);
    b->buf >>= n;
    b->cnt -= n;
    return r;
}

typedef struct { u16 cnt[16]; u16 sym[320]; u16 fast[512]; } c7ir_huff;

static void c7ir_hbuild(c7ir_huff *h, const u8 *len, int n)
{
    int i, l;
    u16 offs[17];
    unsigned code = 0, next[17];
    memset(h->cnt, 0, sizeof(h->cnt));
    memset(h->fast, 0, sizeof(h->fast));
    for (i = 0; i < n; i++)
        h->cnt[len[i]]++;
    h->cnt[0] = 0;
    offs[1] = 0;
    for (l = 1; l < 15; l++)
        offs[l + 1] = (u16)(offs[l] + h->cnt[l]);
    for (i = 0; i < n; i++)
        if (len[i])
            h->sym[offs[len[i]]++] = (u16)i;
    for (l = 1; l <= 15; l++) {
        code = (code + h->cnt[l - 1]) << 1;
        next[l] = code;
    }
    for (i = 0; i < n; i++) {
        l = len[i];
        if (l && l <= 9) {
            unsigned c = next[l]++, r = 0, k;
            for (k = 0; k < (unsigned)l; k++)
                r |= ((c >> k) & 1u) << (l - 1 - k);
            for (k = r; k < 512; k += 1u << l)
                h->fast[k] = (u16)((l << 9) | i);
        } else if (l) {
            next[l]++;
        }
    }
}

static int c7ir_hdec(c7ir_br *b, const c7ir_huff *h)
{
    int len, code = 0, first = 0, index = 0;
    u16 e;
    c7ir_fill(b);
    e = h->fast[b->buf & 511];
    if (e) {
        int l = e >> 9;
        b->buf >>= l;
        b->cnt -= l;
        return e & 511;
    }
    for (len = 1; len <= 15; len++) {
        int count;
        code |= (int)c7ir_bits(b, 1);
        count = h->cnt[len];
        if (code - count < first)
            return h->sym[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static const u16 c7ir_lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const u8 c7ir_lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const u16 c7ir_dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const u8 c7ir_dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

/* zlib stream -> out (exactly outcap bytes expected); returns the number of bytes made, or -1 */
static long c7ir_inflate(const u8 *in, u32 inn, u8 *out, u32 outcap)
{
    c7ir_br b;
    c7ir_huff lit, dist;
    u32 op = 0;
    int last;
    if (inn < 2)
        return -1;
    b.p = in + 2; b.e = in + inn; b.buf = 0; b.cnt = 0;
    do {
        int type;
        last = (int)c7ir_bits(&b, 1);
        type = (int)c7ir_bits(&b, 2);
        if (type == 0) {
            u32 len, i;
            b.buf >>= (b.cnt & 7);
            b.cnt -= (b.cnt & 7);
            len = c7ir_bits(&b, 16);
            c7ir_bits(&b, 16);
            for (i = 0; i < len && op < outcap; i++)
                out[op++] = (u8)c7ir_bits(&b, 8);
            continue;
        }
        if (type == 1) {
            u8 l[320];
            int i;
            for (i = 0; i < 144; i++) l[i] = 8;
            for (; i < 256; i++) l[i] = 9;
            for (; i < 280; i++) l[i] = 7;
            for (; i < 288; i++) l[i] = 8;
            c7ir_hbuild(&lit, l, 288);
            for (i = 0; i < 30; i++) l[i] = 5;
            c7ir_hbuild(&dist, l, 30);
        } else if (type == 2) {
            static const u8 ord[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            u8 l[320];
            c7ir_huff cl;
            int nlit = (int)c7ir_bits(&b, 5) + 257, ndist = (int)c7ir_bits(&b, 5) + 1, ncl = (int)c7ir_bits(&b, 4) + 4;
            int i = 0;
            if (nlit > 286 || ndist > 30)
                return -1;
            memset(l, 0, sizeof(l));
            for (i = 0; i < ncl; i++)
                l[ord[i]] = (u8)c7ir_bits(&b, 3);
            c7ir_hbuild(&cl, l, 19);
            memset(l, 0, sizeof(l));
            i = 0;
            while (i < nlit + ndist) {
                int s = c7ir_hdec(&b, &cl);
                if (s < 0)
                    return -1;
                if (s < 16) {
                    l[i++] = (u8)s;
                } else {
                    int rep, v = 0;
                    if (s == 16) {
                        if (i == 0)
                            return -1;
                        v = l[i - 1];
                        rep = 3 + (int)c7ir_bits(&b, 2);
                    } else if (s == 17) {
                        rep = 3 + (int)c7ir_bits(&b, 3);
                    } else {
                        rep = 11 + (int)c7ir_bits(&b, 7);
                    }
                    if (i + rep > nlit + ndist)
                        return -1;
                    while (rep--)
                        l[i++] = (u8)v;
                }
            }
            c7ir_hbuild(&lit, l, nlit);
            c7ir_hbuild(&dist, l + nlit, ndist);
        } else {
            return -1;
        }
        for (;;) {
            int s = c7ir_hdec(&b, &lit);
            if (s < 0)
                return -1;
            if (s < 256) {
                if (op >= outcap)
                    return -1;
                out[op++] = (u8)s;
            } else if (s == 256) {
                break;
            } else {
                int len, d;
                u32 dd, i;
                s -= 257;
                if (s >= 29)
                    return -1;
                len = c7ir_lbase[s] + (int)c7ir_bits(&b, c7ir_lext[s]);
                d = c7ir_hdec(&b, &dist);
                if (d < 0 || d >= 30)
                    return -1;
                dd = c7ir_dbase[d] + c7ir_bits(&b, c7ir_dext[d]);
                if (dd > op || op + (u32)len > outcap)
                    return -1;
                for (i = 0; i < (u32)len; i++, op++)
                    out[op] = out[op - dd];
            }
        }
    } while (!last);
    return (long)op;
}

/* ================================================================ PNG */
static u32 c7ir_be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }

static int c7ir_paeth(int a, int b, int c)
{
    int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

static u8 *c7ir_png(const u8 *d, u32 n, int *pw, int *ph, int maxw, int maxh)
{
    static const u8 ax[7] = { 0, 4, 0, 2, 0, 1, 0 }, ay[7] = { 0, 0, 4, 0, 2, 0, 1 };
    static const u8 sx[7] = { 8, 8, 4, 4, 2, 2, 1 }, sy[7] = { 8, 8, 8, 4, 4, 2, 2 };
    u32 pos = 8, w = 0, h = 0, idatn = 0, rawn = 0, rawgot, off = 0;
    int depth = 0, ctype = 0, inter = 0, pass, npass, bits, chan, bpp;
    u8 plt[768], trns[256], *idat = NULL, *raw = NULL, *rgb = NULL, *prev = NULL;
    int ntrns = 0, hasplt = 0, has_tk = 0;
    u32 tkr = 0, tkg = 0, tkb = 0;
    memset(plt, 0, sizeof(plt));
    memset(trns, 255, sizeof(trns));
    while (pos + 12 <= n) {
        u32 len = c7ir_be32(d + pos);
        const u8 *t = d + pos + 4, *c = d + pos + 8;
        if (len > n - pos - 12)
            break;
        if (!memcmp(t, "IHDR", 4) && len >= 13) {
            w = c7ir_be32(c); h = c7ir_be32(c + 4);
            depth = c[8]; ctype = c[9]; inter = c[12];
        } else if (!memcmp(t, "PLTE", 4)) {
            u32 i;
            for (i = 0; i < len && i < 768; i++)
                plt[i] = c[i];
            hasplt = 1;
        } else if (!memcmp(t, "tRNS", 4)) {
            if (ctype == 3) {
                u32 i;
                for (i = 0; i < len && i < 256; i++)
                    trns[i] = c[i];
                ntrns = (int)len;
            } else if (ctype == 0 && len >= 2) {
                tkr = (c[0] << 8) | c[1]; has_tk = 1;
            } else if (ctype == 2 && len >= 6) {
                tkr = (c[0] << 8) | c[1]; tkg = (c[2] << 8) | c[3]; tkb = (c[4] << 8) | c[5]; has_tk = 1;
            }
        } else if (!memcmp(t, "IDAT", 4)) {
            idatn += len;
        } else if (!memcmp(t, "IEND", 4)) {
            break;
        }
        pos += 12 + len;
    }
    (void)ntrns;
    if (w < 1 || h < 1 || w > 16384 || h > 16384 || !idatn) {
        c7ir_err = "Damaged PNG picture";
        return NULL;
    }
    if ((ctype != 0 && ctype != 2 && ctype != 3 && ctype != 4 && ctype != 6) ||
        (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) ||
        (ctype == 3 && depth == 16) || ((ctype == 2 || ctype == 4 || ctype == 6) && depth < 8) || inter > 1) {
        c7ir_err = "Unsupported PNG format";
        return NULL;
    }
    if (ctype == 3 && !hasplt) {
        c7ir_err = "Damaged PNG picture";
        return NULL;
    }
    chan = (ctype == 0 || ctype == 3) ? 1 : (ctype == 2 ? 3 : (ctype == 4 ? 2 : 4));
    bits = chan * depth;
    bpp = bits >= 8 ? bits / 8 : 1;
    npass = inter ? 7 : 1;
    for (pass = 0; pass < npass; pass++) {                   /* size of the unpacked data */
        u32 pw = inter ? (w - ax[pass] + sx[pass] - 1) / sx[pass] : w;
        u32 ph = inter ? (h - ay[pass] + sy[pass] - 1) / sy[pass] : h;
        if (inter && (w <= ax[pass] || h <= ay[pass]))
            continue;
        rawn += ph * (((pw * (u32)bits + 7) / 8) + 1);
        if (rawn > C7I_MAX_RAW) {
            c7ir_err = "The PNG picture is too large";
            return NULL;
        }
    }
    idat = (u8 *)malloc(idatn);
    raw = (u8 *)malloc(rawn + 16);
    if (!idat || !raw) {
        free(idat); free(raw);
        c7ir_err = "Not enough memory";
        return NULL;
    }
    pos = 8;
    off = 0;
    while (pos + 12 <= n) {                                   /* gather the IDAT chunks */
        u32 len = c7ir_be32(d + pos);
        if (len > n - pos - 12)
            break;
        if (!memcmp(d + pos + 4, "IDAT", 4) && off + len <= idatn) {
            memcpy(idat + off, d + pos + 8, len);
            off += len;
        }
        pos += 12 + len;
    }
    {
        long rg = c7ir_inflate(idat, off, raw, rawn);
        rawgot = rg < 0 ? 0 : (u32)rg;
    }
    free(idat);
    if (rawgot < rawn)
        memset(raw + rawgot, 0, rawn - rawgot);               /* a cut-off picture: the rest stays black */
    rgb = (u8 *)malloc((size_t)w * h * 4);
    if (!rgb) {
        free(raw);
        c7ir_err = "Not enough memory";
        return NULL;
    }
    memset(rgb, 0, (size_t)w * h * 4);
    off = 0;
    for (pass = 0; pass < npass; pass++) {
        u32 pw = inter ? (w - ax[pass] + sx[pass] - 1) / sx[pass] : w;
        u32 ph = inter ? (h - ay[pass] + sy[pass] - 1) / sy[pass] : h;
        u32 rb, y, x;
        if (inter && (w <= ax[pass] || h <= ay[pass]))
            continue;
        rb = (pw * (u32)bits + 7) / 8;
        prev = NULL;
        for (y = 0; y < ph; y++) {
            u8 *row = raw + off + 1;
            int ft = raw[off];
            u32 i;
            for (i = 0; i < rb; i++) {                        /* undo the filter */
                int a = (i >= (u32)bpp) ? row[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= (u32)bpp) ? prev[i - bpp] : 0, v = row[i];
                switch (ft) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) >> 1; break;
                case 4: v += c7ir_paeth(a, b, c); break;
                default: break;
                }
                row[i] = (u8)v;
            }
            for (x = 0; x < pw; x++) {                        /* make RGB */
                u32 dx = inter ? ax[pass] + x * sx[pass] : x, dy = inter ? ay[pass] + y * sy[pass] : y;
                int r, g, b, a = 255;
                u32 v;
                if (ctype == 3 || ctype == 0) {
                    u32 sv;
                    if (depth == 8) sv = row[x];
                    else if (depth == 16) sv = (row[x * 2] << 8) | row[x * 2 + 1];
                    else {
                        u32 bit = x * (u32)depth;
                        sv = (row[bit >> 3] >> (8 - depth - (bit & 7))) & ((1u << depth) - 1u);
                    }
                    if (ctype == 3) {
                        r = plt[sv * 4]; g = plt[sv * 4 + 1]; b = plt[sv * 4 + 2]; a = trns[sv];
                    } else {
                        v = depth == 16 ? sv >> 8 : (depth == 8 ? sv : sv * 255u / ((1u << depth) - 1u));
                        r = g = b = (int)v;
                        if (has_tk && sv == tkr) a = 0;
                    }
                } else if (ctype == 2) {
                    if (depth == 8) { r = row[x * 4]; g = row[x * 4 + 1]; b = row[x * 4 + 2];
                        if (has_tk && (u32)r == tkr && (u32)g == tkg && (u32)b == tkb) a = 0; }
                    else { r = row[x * 6]; g = row[x * 6 + 2]; b = row[x * 6 + 4];
                        if (has_tk && (u32)((row[x * 6] << 8) | row[x * 6 + 1]) == tkr && (u32)((row[x * 6 + 2] << 8) | row[x * 6 + 3]) == tkg &&
                            (u32)((row[x * 6 + 4] << 8) | row[x * 6 + 5]) == tkb) a = 0; }
                } else if (ctype == 4) {
                    int st = depth == 8 ? 2 : 4;
                    r = g = b = row[x * st]; a = row[x * st + (depth == 8 ? 1 : 2)];
                } else {
                    int st = depth == 8 ? 4 : 8, o = depth == 8 ? 1 : 2;
                    r = row[x * st]; g = row[x * st + o]; b = row[x * st + 2 * o]; a = row[x * st + 3 * o];
                }
                c7ir_blend(rgb + ((size_t)dy * w + dx) * 4, r, g, b, a, (int)dx, (int)dy);
            }
            prev = row;
            off += rb + 1;
        }
    }
    free(raw);
    *pw = (int)w; *ph = (int)h;
    return c7ir_fit(rgb, pw, ph, maxw, maxh);
}

/* ================================================================ GIF */
static u8 *c7ir_gif(const u8 *d, u32 n, int *pw, int *ph, int maxw, int maxh)
{
    u32 pos = 13;
    int w, h, gcs = 0, trans = -1, x, y;
    u8 gpal[768], lpal[768], *pal, *idx = NULL, *rgb = NULL;
    memset(gpal, 0, sizeof(gpal));
    if (n < 13) {
        c7ir_err = "Damaged GIF picture";
        return NULL;
    }
    w = d[6] | (d[7] << 8);
    h = d[8] | (d[9] << 8);
    if (w < 1 || h < 1 || (u32)w * (u32)h > 64u * 1024u * 1024u) {
        c7ir_err = "Damaged GIF picture";
        return NULL;
    }
    if (d[10] & 0x80) {
        gcs = 2 << (d[10] & 7);
        if (pos + (u32)gcs * 4 > n) {
            c7ir_err = "Damaged GIF picture";
            return NULL;
        }
        memcpy(gpal, d + pos, (size_t)gcs * 4);
        pos += (u32)gcs * 4;
    }
    while (pos < n) {
        u8 t = d[pos++];
        if (t == 0x21) {                                      /* extension */
            u8 lab;
            if (pos >= n) break;
            lab = d[pos++];
            if (lab == 0xF9 && pos + 5 < n && d[pos] >= 4) {
                if (d[pos + 1] & 1)
                    trans = d[pos + 4];
            }
            while (pos < n && d[pos]) pos += (u32)d[pos] + 1;
            pos++;
        } else if (t == 0x2C) {                               /* the picture */
            int ix, iy, iw, ih, flags, mincode, interlace, lcs = 0;
            static u16 prefix[4096];
            static u8 suffix[4096], stack[4097];
            u32 sp = 0, outn, op = 0;
            int clear, eoi, avail, codesize, codemask, old = -1, firstc = 0;
            u32 bitbuf = 0;
            int bitcnt = 0;
            u32 blkend = 0, bp = 0;
            if (pos + 9 > n) break;
            ix = d[pos] | (d[pos + 1] << 8); iy = d[pos + 2] | (d[pos + 3] << 8);
            iw = d[pos + 4] | (d[pos + 5] << 8); ih = d[pos + 6] | (d[pos + 7] << 8);
            flags = d[pos + 8];
            pos += 9;
            pal = gpal;
            if (flags & 0x80) {
                lcs = 2 << (flags & 7);
                if (pos + (u32)lcs * 4 > n) break;
                memcpy(lpal, d + pos, (size_t)lcs * 4);
                pal = lpal;
                pos += (u32)lcs * 4;
            }
            interlace = (flags & 0x40) != 0;
            if (pos >= n) break;
            mincode = d[pos++];
            if (mincode < 2 || mincode > 11 || iw < 1 || ih < 1) {
                c7ir_err = "Damaged GIF picture";
                return NULL;
            }
            outn = (u32)iw * (u32)ih;
            idx = (u8 *)malloc(outn);
            if (!idx) {
                c7ir_err = "Not enough memory";
                return NULL;
            }
            memset(idx, 0, outn);
            clear = 1 << mincode; eoi = clear + 1; avail = clear + 2;
            codesize = mincode + 1; codemask = (1 << codesize) - 1;
            while (op < outn) {                               /* LZW */
                int code, in;
                while (bitcnt < codesize) {
                    if (bp >= blkend) {                       /* next data block */
                        if (pos >= n || d[pos] == 0) { bp = blkend = 0; goto lzw_done; }
                        blkend = pos + 1 + d[pos]; bp = pos + 1;
                        if (blkend > n) blkend = n;
                        pos = blkend;
                    }
                    bitbuf |= (u32)d[bp++] << bitcnt;
                    bitcnt += 8;
                }
                code = (int)(bitbuf & (u32)codemask);
                bitbuf >>= codesize; bitcnt -= codesize;
                if (code == clear) {
                    avail = clear + 2; codesize = mincode + 1; codemask = (1 << codesize) - 1; old = -1;
                    continue;
                }
                if (code == eoi)
                    break;
                if (old < 0) {
                    if (code >= clear) goto lzw_done;
                    idx[op++] = (u8)code; old = code; firstc = code;
                    continue;
                }
                in = code;
                if (code >= avail) {
                    if (code > avail) goto lzw_done;
                    stack[sp++] = (u8)firstc;
                    code = old;
                }
                while (code >= clear) {
                    if (sp >= 4096) goto lzw_done;
                    stack[sp++] = suffix[code];
                    code = prefix[code];
                }
                firstc = code;
                stack[sp++] = (u8)code;
                while (sp && op < outn)
                    idx[op++] = stack[--sp];
                sp = 0;
                if (avail < 4096) {
                    prefix[avail] = (u16)old; suffix[avail] = (u8)firstc; avail++;
                    if (avail == (1 << codesize) && codesize < 12) {
                        codesize++; codemask = (1 << codesize) - 1;
                    }
                }
                old = in;
            }
lzw_done:
            rgb = (u8 *)malloc((size_t)w * h * 4);
            if (!rgb) {
                free(idx);
                c7ir_err = "Not enough memory";
                return NULL;
            }
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++)
                    c7ir_blend(rgb + ((size_t)y * w + x) * 4, 0, 0, 0, 0, x, y);
            {
                int row;
                for (row = 0; row < ih; row++) {
                    int dy = row;
                    if (interlace) {                          /* rows come in four passes: 0,8,16.. 4,12.. 2,6,10.. 1,3,5.. */
                        static const u8 st[4] = { 8, 8, 4, 2 }, fs[4] = { 0, 4, 2, 1 };
                        int p, i2 = row;
                        for (p = 0; p < 4; p++) {
                            int cnt = ih > fs[p] ? (ih - fs[p] + st[p] - 1) / st[p] : 0;
                            if (i2 < cnt) { dy = fs[p] + i2 * st[p]; break; }
                            i2 -= cnt;
                        }
                    }
                    for (x = 0; x < iw; x++) {
                        int px = ix + x, py = iy + dy, v;
                        if (px >= w || py >= h || px < 0 || py < 0) continue;
                        v = idx[(size_t)row * iw + x];
                        if (v == trans) continue;
                        c7ir_blend(rgb + ((size_t)py * w + px) * 4, pal[v * 4], pal[v * 4 + 1], pal[v * 4 + 2], 255, px, py);
                    }
                }
            }
            free(idx);
            *pw = w; *ph = h;
            return c7ir_fit(rgb, pw, ph, maxw, maxh);
        } else if (t == 0x3B) {
            break;
        } else {
            break;
        }
    }
    free(idx);
    c7ir_err = "Damaged GIF picture";
    return NULL;
}

/* ================================================================ JPEG */
typedef struct {
    u16 q[64];
} c7ir_qt;

typedef struct {
    u8 bits[17];
    u8 val[256];
    u16 fast[512];                      /* (len << 8) | symbol for codes up to 9 bits */
    int maxcode[18], valptr[17], mincode[17];
    int ok;
} c7ir_jh;

typedef struct { const u8 *p, *e; u32 buf; int cnt; int hit; } c7ir_jb;

static void c7ir_jbuild(c7ir_jh *h)
{
    int i, l, k = 0, code = 0;
    memset(h->fast, 0, sizeof(h->fast));
    for (l = 1; l <= 16; l++) {
        h->valptr[l] = k;
        h->mincode[l] = code;
        for (i = 0; i < h->bits[l]; i++, k++, code++) {
            if (l <= 9) {
                int pre = code << (9 - l), j;
                for (j = 0; j < (1 << (9 - l)); j++)
                    h->fast[pre + j] = (u16)((l << 8) | h->val[k]);
            }
        }
        h->maxcode[l] = h->bits[l] ? code - 1 : -1;
        code <<= 1;
    }
    h->maxcode[17] = 0x7fffffff;
    h->ok = 1;
}

static void c7ir_jfill(c7ir_jb *b)
{
    while (b->cnt <= 24) {
        u32 v = 0;
        if (!b->hit && b->p < b->e) {
            v = *b->p++;
            if (v == 0xFF) {
                u8 nx = (b->p < b->e) ? *b->p : 0;
                if (nx == 0) b->p++;
                else { b->hit = 1; b->p--; v = 0; }           /* a marker: feed zeros */
            }
        }
        b->buf |= v << (24 - b->cnt);
        b->cnt += 8;
    }
}

static int c7ir_jbits(c7ir_jb *b, int n)
{
    int r;
    if (!n) return 0;
    c7ir_jfill(b);
    r = (int)(b->buf >> (32 - n));
    b->buf <<= n;
    b->cnt -= n;
    return r;
}

static int c7ir_jdec(c7ir_jb *b, const c7ir_jh *h)
{
    int l, code;
    u16 e;
    c7ir_jfill(b);
    e = h->fast[b->buf >> 23];
    if (e) {
        int len = e >> 8;
        b->buf <<= len;
        b->cnt -= len;
        return e & 255;
    }
    code = (int)(b->buf >> 22);                              /* 10 bits */
    for (l = 10; l <= 16; l++) {
        if (h->maxcode[l] >= 0 && code <= h->maxcode[l] && code >= h->mincode[l]) {
            b->buf <<= l;
            b->cnt -= l;
            return h->val[h->valptr[l] + code - h->mincode[l]];
        }
        code = (int)(b->buf >> (32 - l - 1));
    }
    b->buf <<= 16;
    b->cnt -= 16;
    return 0;
}

static const u8 c7ir_zz[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

#define C7I_CB 13
#define C7I_P1 2
#define C7I_DESC(x, n) (((x) + (1 << ((n) - 1))) >> (n))
#define C7I_LIM(x) ((x) < -16383 ? -16383 : ((x) > 16383 ? 16383 : (x)))   /* only damaged files get near this */
static int c7ir_dq(int v, int q)                              /* v * q, kept within +-8191 (32-bit maths only) */
{
    u32 a = (u32)(v < 0 ? -v : v) * (u32)q;
    if (a > 8191u) a = 8191u;
    return v < 0 ? -(int)a : (int)a;
}

/* slow-but-exact integer IDCT (the one of the Independent JPEG Group) */
static void c7ir_idct(const int *in, u8 *out, int ostride)
{
    int ws[64], i;
    for (i = 0; i < 8; i++) {                                 /* columns */
        const int *c = in + i;
        int *o = ws + i;
        int z1, z2, z3, z4, z5, t0, t1, t2, t3, t10, t11, t12, t13;
        z2 = c[16]; z3 = c[48];
        z1 = (z2 + z3) * 4433;
        t2 = z1 + z3 * (-15137);
        t3 = z1 + z2 * 6270;
        z2 = c[0]; z3 = c[32];
        t0 = (z2 + z3) * (1 << C7I_CB);
        t1 = (z2 - z3) * (1 << C7I_CB);
        t10 = t0 + t3; t13 = t0 - t3; t11 = t1 + t2; t12 = t1 - t2;
        t0 = c[56]; t1 = c[40]; t2 = c[24]; t3 = c[8];
        z1 = t0 + t3; z2 = t1 + t2; z3 = t0 + t2; z4 = t1 + t3;
        z5 = (z3 + z4) * 9633;
        t0 *= 2446; t1 *= 16819; t2 *= 25172; t3 *= 12299;
        z1 *= -7373; z2 *= -20995; z3 *= -16069; z4 *= -3196;
        z3 += z5; z4 += z5;
        t0 += z1 + z3; t1 += z2 + z4; t2 += z2 + z3; t3 += z1 + z4;
        o[0] = C7I_LIM(C7I_DESC(t10 + t3, C7I_CB - C7I_P1));
        o[56] = C7I_LIM(C7I_DESC(t10 - t3, C7I_CB - C7I_P1));
        o[8] = C7I_LIM(C7I_DESC(t11 + t2, C7I_CB - C7I_P1));
        o[48] = C7I_LIM(C7I_DESC(t11 - t2, C7I_CB - C7I_P1));
        o[16] = C7I_LIM(C7I_DESC(t12 + t1, C7I_CB - C7I_P1));
        o[40] = C7I_LIM(C7I_DESC(t12 - t1, C7I_CB - C7I_P1));
        o[24] = C7I_LIM(C7I_DESC(t13 + t0, C7I_CB - C7I_P1));
        o[32] = C7I_LIM(C7I_DESC(t13 - t0, C7I_CB - C7I_P1));
    }
    for (i = 0; i < 8; i++) {                                 /* rows */
        const int *c = ws + i * 8;
        u8 *o = out + i * ostride;
        int z1, z2, z3, z4, z5, t0, t1, t2, t3, t10, t11, t12, t13, v, sh = C7I_CB + C7I_P1 + 3;
        z2 = c[2]; z3 = c[6];
        z1 = (z2 + z3) * 4433;
        t2 = z1 + z3 * (-15137);
        t3 = z1 + z2 * 6270;
        t0 = (c[0] + c[4]) * (1 << C7I_CB);
        t1 = (c[0] - c[4]) * (1 << C7I_CB);
        t10 = t0 + t3; t13 = t0 - t3; t11 = t1 + t2; t12 = t1 - t2;
        t0 = c[7]; t1 = c[5]; t2 = c[3]; t3 = c[1];
        z1 = t0 + t3; z2 = t1 + t2; z3 = t0 + t2; z4 = t1 + t3;
        z5 = (z3 + z4) * 9633;
        t0 *= 2446; t1 *= 16819; t2 *= 25172; t3 *= 12299;
        z1 *= -7373; z2 *= -20995; z3 *= -16069; z4 *= -3196;
        z3 += z5; z4 += z5;
        t0 += z1 + z3; t1 += z2 + z4; t2 += z2 + z3; t3 += z1 + z4;
#define C7I_PUT(k, e) v = C7I_DESC(e, sh) + 128; o[k] = (u8)(v < 0 ? 0 : (v > 255 ? 255 : v))
        C7I_PUT(0, t10 + t3); C7I_PUT(7, t10 - t3); C7I_PUT(1, t11 + t2); C7I_PUT(6, t11 - t2);
        C7I_PUT(2, t12 + t1); C7I_PUT(5, t12 - t1); C7I_PUT(3, t13 + t0); C7I_PUT(4, t13 - t0);
#undef C7I_PUT
    }
}

static u8 *c7ir_jpeg(const u8 *d, u32 n, int *pw, int *ph, int maxw, int maxh)
{
    c7ir_qt qt[4];
    c7ir_jh hdc[4], hac[4];
    int ncomp = 0, W = 0, H = 0, restart = 0, orient = 1;
    struct { int id, hs, vs, tq, td, ta, pw, ph, bw, bh, pred; u8 *pl; } cm[3];
    int hmax = 1, vmax = 1, mcux, mcuy, i, got_sof = 0;
    u32 pos = 2;
    u8 *rgb = NULL;
    memset(qt, 0, sizeof(qt)); memset(hdc, 0, sizeof(hdc)); memset(hac, 0, sizeof(hac)); memset(cm, 0, sizeof(cm));
    while (pos + 4 <= n) {
        u32 len;
        int m;
        if (d[pos] != 0xFF) { pos++; continue; }
        m = d[pos + 1];
        if (m == 0xFF) { pos++; continue; }
        pos += 2;
        if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) continue;
        if (m == 0xD9) break;
        if (pos + 2 > n) break;
        len = ((u32)d[pos] << 8) | d[pos + 1];
        if (len < 2 || pos + len > n) break;
        if (m == 0xDB) {                                      /* quantisation tables */
            u32 p = pos + 2;
            while (p + 65 <= pos + len) {
                int pq = d[p] >> 4, tq = d[p] & 15, k;
                p++;
                if (tq > 3) break;
                for (k = 0; k < 64; k++) {
                    qt[tq].q[c7ir_zz[k]] = pq ? (u16)((d[p] << 8) | d[p + 1]) : d[p];
                    p += pq ? 2 : 1;
                }
            }
        } else if (m == 0xC4) {                               /* Huffman tables */
            u32 p = pos + 2;
            while (p + 17 <= pos + len) {
                int tc = d[p] >> 4, th = d[p] & 15, k, tot = 0;
                c7ir_jh *h;
                if (th > 3) break;
                h = tc ? &hac[th] : &hdc[th];
                h->bits[0] = 0;
                for (k = 1; k <= 16; k++) { h->bits[k] = d[p + k]; tot += h->bits[k]; }
                p += 17;
                if (tot > 256 || p + (u32)tot > pos + len) break;
                memcpy(h->val, d + p, (size_t)tot);
                p += (u32)tot;
                c7ir_jbuild(h);
            }
        } else if (m == 0xC0 || m == 0xC1 || m == 0xC2) {     /* frame header */
            if (m == 0xC2) {
                c7ir_err = "Progressive JPEG is not supported yet";
                return NULL;
            }
            if (d[pos + 2] != 8 || len < 8) {
                c7ir_err = "Unsupported JPEG format";
                return NULL;
            }
            H = (d[pos + 3] << 8) | d[pos + 4];
            W = (d[pos + 5] << 8) | d[pos + 6];
            ncomp = d[pos + 7];
            if (W < 1 || H < 1 || (ncomp != 1 && ncomp != 3) || len < 8u + 3u * (u32)ncomp) {
                c7ir_err = "Unsupported JPEG format";
                return NULL;
            }
            for (i = 0; i < ncomp; i++) {
                cm[i].id = d[pos + 8 + i * 4];
                cm[i].hs = d[pos + 9 + i * 4] >> 4;
                cm[i].vs = d[pos + 9 + i * 4] & 15;
                cm[i].tq = d[pos + 10 + i * 4] & 3;
                if (cm[i].hs < 1 || cm[i].hs > 4 || cm[i].vs < 1 || cm[i].vs > 4) {
                    c7ir_err = "Unsupported JPEG format";
                    return NULL;
                }
                if (cm[i].hs > hmax) hmax = cm[i].hs;
                if (cm[i].vs > vmax) vmax = cm[i].vs;
            }
            got_sof = 1;
        } else if (m == 0xDD) {
            restart = (d[pos + 2] << 8) | d[pos + 3];
        } else if (m == 0xE1 && len >= 16 && !memcmp(d + pos + 2, "Exif\0\0", 6)) {   /* EXIF orientation */
            const u8 *t = d + pos + 8;
            int le = (t[0] == 'I');
            u32 ifd, cnt, k;
#define C7I_R16(p) (le ? (t[(p)] | (t[(p) + 1] << 8)) : ((t[(p)] << 8) | t[(p) + 1]))
#define C7I_R32(p) (le ? (t[(p)] | (t[(p) + 1] << 8) | (t[(p) + 2] << 16) | ((u32)t[(p) + 3] << 24)) : (((u32)t[(p)] << 24) | (t[(p) + 1] << 16) | (t[(p) + 2] << 8) | t[(p) + 3]))
            if (len - 8 > 16) {
                ifd = C7I_R32(4);
                if (ifd + 2 < len - 8) {
                    cnt = (u32)C7I_R16(ifd);
                    for (k = 0; k < cnt && ifd + 2 + (k + 1) * 12 <= len - 8; k++) {
                        u32 e = ifd + 2 + k * 12;
                        if (C7I_R16(e) == 0x0112) {
                            int o = C7I_R16(e + 8);
                            if (o >= 1 && o <= 8) orient = o;
                        }
                    }
                }
            }
#undef C7I_R16
#undef C7I_R32
        } else if (m == 0xDA) {                               /* the picture data */
            int ns = d[pos + 2], k;
            c7ir_jb jb;
            int mcus, mc, rs;
            u32 planes = 0;
            if (!got_sof || ns != ncomp) {
                c7ir_err = "Unsupported JPEG format";
                return NULL;
            }
            for (k = 0; k < ns; k++) {
                int cid = d[pos + 3 + k * 2];
                for (i = 0; i < ncomp; i++)
                    if (cm[i].id == cid) {
                        cm[i].td = d[pos + 4 + k * 2] >> 4;
                        cm[i].ta = d[pos + 4 + k * 2] & 15;
                    }
            }
            mcux = (W + 8 * hmax - 1) / (8 * hmax);
            mcuy = (H + 8 * vmax - 1) / (8 * vmax);
            for (i = 0; i < ncomp; i++) {
                cm[i].bw = mcux * cm[i].hs;
                cm[i].bh = mcuy * cm[i].vs;
                cm[i].pw = cm[i].bw * 8;
                cm[i].ph = cm[i].bh * 8;
                planes += (u32)cm[i].pw * (u32)cm[i].ph;
            }
            if (planes > C7I_MAX_PLANES) {
                c7ir_err = "The JPEG picture is too large";
                return NULL;
            }
            for (i = 0; i < ncomp; i++) {
                cm[i].pl = (u8 *)malloc((size_t)cm[i].pw * cm[i].ph);
                if (!cm[i].pl) {
                    for (k = 0; k < i; k++) free(cm[k].pl);
                    c7ir_err = "Not enough memory";
                    return NULL;
                }
                memset(cm[i].pl, 128, (size_t)cm[i].pw * cm[i].ph);
            }
            jb.p = d + pos + len; jb.e = d + n; jb.buf = 0; jb.cnt = 0; jb.hit = 0;
            mcus = mcux * mcuy;
            rs = 0;
            for (mc = 0; mc < mcus; mc++) {
                int mx = mc % mcux, my = mc / mcux, c, by, bx;
                if (restart && rs == restart) {               /* restart marker: byte align, find RSTn */
                    jb.buf = 0; jb.cnt = 0;
                    while (jb.p + 1 < jb.e && !(jb.p[0] == 0xFF && jb.p[1] >= 0xD0 && jb.p[1] <= 0xD7))
                        jb.p++;
                    if (jb.p + 1 < jb.e) jb.p += 2;
                    jb.hit = 0;
                    for (c = 0; c < ncomp; c++) cm[c].pred = 0;
                    rs = 0;
                }
                rs++;
                for (c = 0; c < ncomp; c++) {
                    for (by = 0; by < cm[c].vs; by++)
                        for (bx = 0; bx < cm[c].hs; bx++) {
                            int blk[64], t, kk, s, v;
                            memset(blk, 0, sizeof(blk));
                            t = c7ir_jdec(&jb, &hdc[cm[c].td]);
                            s = t & 15;
                            v = s ? c7ir_jbits(&jb, s) : 0;
                            if (s && v < (1 << (s - 1))) v -= (1 << s) - 1;
                            cm[c].pred += v;
                            if (cm[c].pred > 32767) cm[c].pred = 32767;
                            if (cm[c].pred < -32767) cm[c].pred = -32767;
                            blk[0] = c7ir_dq(cm[c].pred, qt[cm[c].tq].q[0]);
                            for (kk = 1; kk < 64;) {
                                int rs2 = c7ir_jdec(&jb, &hac[cm[c].ta]), r = rs2 >> 4;
                                s = rs2 & 15;
                                if (!s) {
                                    if (r == 15) { kk += 16; continue; }
                                    break;
                                }
                                kk += r;
                                if (kk > 63) break;
                                v = c7ir_jbits(&jb, s);
                                if (v < (1 << (s - 1))) v -= (1 << s) - 1;
                                blk[c7ir_zz[kk]] = c7ir_dq(v, qt[cm[c].tq].q[c7ir_zz[kk]]);
                                kk++;
                            }
                            c7ir_idct(blk, cm[c].pl + (size_t)((my * cm[c].vs + by) * 8) * cm[c].pw + (size_t)(mx * cm[c].hs + bx) * 8, cm[c].pw);
                        }
                }
            }
            break;
        }
        pos += len;
    }
    if (!got_sof || !cm[0].pl) {
        c7ir_err = "Damaged JPEG picture";
        return NULL;
    }
    {   /* planes -> RGB, shrinking on the way */
        int ow = W, oh = H, x, y, dy, lastdy = 0;
        u32 *acc, *cc, rows = 0;
        u8 *out;
        if (maxw > 0 && maxh > 0 && (W > maxw || H > maxh)) {
            if ((u32)maxw * (u32)H <= (u32)maxh * (u32)W) {
                ow = maxw; oh = (int)(((u32)H * (u32)maxw + (u32)W / 2) / (u32)W);
            } else {
                oh = maxh; ow = (int)(((u32)W * (u32)maxh + (u32)H / 2) / (u32)H);
            }
            if (ow < 1) ow = 1;
            if (oh < 1) oh = 1;
        }
        out = (u8 *)malloc((size_t)ow * oh * 4);
        acc = (u32 *)calloc((size_t)ow * 4, sizeof(u32));
        cc = (u32 *)calloc((size_t)ow, sizeof(u32));
        if (!out || !acc || !cc) {
            free(out); free(acc); free(cc);
            for (i = 0; i < ncomp; i++) free(cm[i].pl);
            c7ir_err = "Not enough memory";
            return NULL;
        }
        for (x = 0; x < W; x++)
            cc[(size_t)x * ow / W]++;
        for (y = 0; y <= H; y++) {
            dy = (y < H) ? (int)((size_t)y * oh / H) : -2;
            if (y > 0 && dy != lastdy) {
                u8 *o = out + (size_t)lastdy * ow * 4;
                for (x = 0; x < ow; x++) {
                    u32 nn = cc[x] * rows;
                    if (!nn) nn = 1;
                    o[x * 4] = (u8)((acc[x * 4] + nn / 2) / nn);
                    o[x * 4 + 1] = (u8)((acc[x * 4 + 1] + nn / 2) / nn);
                    o[x * 4 + 2] = (u8)((acc[x * 4 + 2] + nn / 2) / nn);
                }
                memset(acc, 0, (size_t)ow * 4 * sizeof(u32));
                rows = 0;
            }
            if (y == H)
                break;
            for (x = 0; x < W; x++) {
                int Y = cm[0].pl[(size_t)y * cm[0].pw + x], r, g, b;
                size_t dx = (size_t)x * ow / W;
                if (ncomp == 3) {
                    int cbv[2], k;
                    for (k = 1; k <= 2; k++) {               /* smooth (bilinear) upsampling of the colour planes */
                        int hs = cm[k].hs, vs = cm[k].vs;
                        if (hs == hmax && vs == vmax) {
                            cbv[k - 1] = cm[k].pl[(size_t)y * cm[k].pw + x];
                        } else {
                            int cw = (W * hs + hmax - 1) / hmax, chh = (H * vs + vmax - 1) / vmax;
                            int fx = ((2 * x + 1) * hs * 128) / hmax - 128, fy = ((2 * y + 1) * vs * 128) / vmax - 128;   /* 1/256 px */
                            int x0 = fx >> 8, y0 = fy >> 8, ax_ = fx & 255, ay_ = fy & 255, x1, y1, p00, p10, p01, p11;
                            if (fx < 0) { x0 = -1; ax_ = fx + 256; if (fx <= -256) { x0 = -1; ax_ = 0; } }
                            if (fy < 0) { y0 = -1; ay_ = fy + 256; if (fy <= -256) { y0 = -1; ay_ = 0; } }
                            x1 = x0 + 1; y1 = y0 + 1;
                            if (x0 < 0) x0 = 0;
                            if (y0 < 0) y0 = 0;
                            if (x1 >= cw) x1 = cw - 1;
                            if (y1 >= chh) y1 = chh - 1;
                            if (x0 >= cw) x0 = cw - 1;
                            if (y0 >= chh) y0 = chh - 1;
                            p00 = cm[k].pl[(size_t)y0 * cm[k].pw + x0]; p10 = cm[k].pl[(size_t)y0 * cm[k].pw + x1];
                            p01 = cm[k].pl[(size_t)y1 * cm[k].pw + x0]; p11 = cm[k].pl[(size_t)y1 * cm[k].pw + x1];
                            cbv[k - 1] = ((p00 * (256 - ax_) + p10 * ax_) * (256 - ay_) + (p01 * (256 - ax_) + p11 * ax_) * ay_ + 32768) >> 16;
                        }
                    }
                    {
                        int cb = cbv[0] - 128, cr = cbv[1] - 128;
                        r = Y + ((91881 * cr + 32768) >> 16);
                        g = Y - ((22554 * cb + 46802 * cr + 32768) >> 16);
                        b = Y + ((116130 * cb + 32768) >> 16);
                        r = r < 0 ? 0 : (r > 255 ? 255 : r);
                        g = g < 0 ? 0 : (g > 255 ? 255 : g);
                        b = b < 0 ? 0 : (b > 255 ? 255 : b);
                    }
                } else {
                    r = g = b = Y;
                }
                acc[dx * 4] += (u32)r; acc[dx * 4 + 1] += (u32)g; acc[dx * 4 + 2] += (u32)b;
            }
            rows++;
            lastdy = dy;
        }
        free(acc);
        free(cc);
        for (i = 0; i < ncomp; i++) free(cm[i].pl);
        rgb = out;
        W = ow; H = oh;
    }
    if (orient > 1 && rgb) {                                  /* turn the picture the way the camera was held */
        int nw = (orient >= 5) ? H : W, nh = (orient >= 5) ? W : H, x, y;
        u8 *t = (u8 *)malloc((size_t)W * H * 4);
        if (t) {
            for (y = 0; y < H; y++)
                for (x = 0; x < W; x++) {
                    int nx, ny;
                    switch (orient) {
                    case 2: nx = W - 1 - x; ny = y; break;
                    case 3: nx = W - 1 - x; ny = H - 1 - y; break;
                    case 4: nx = x; ny = H - 1 - y; break;
                    case 5: nx = y; ny = x; break;
                    case 6: nx = H - 1 - y; ny = x; break;
                    case 7: nx = H - 1 - y; ny = W - 1 - x; break;
                    default: nx = y; ny = W - 1 - x; break;
                    }
                    memcpy(t + ((size_t)ny * nw + nx) * 4, rgb + ((size_t)y * W + x) * 4, 3);
                }
            free(rgb);
            rgb = t;
            W = nw; H = nh;
        }
    }
    *pw = W; *ph = H;
    return rgb;
}

/* ================================================================ entry */
static u8 *c7ir_decode(const u8 *d, u32 n, int *w, int *h, int maxw, int maxh)
{
    c7ir_err = "";
    if (n >= 8 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G')
        return c7ir_png(d, n, w, h, maxw, maxh);
    if (n >= 6 && d[0] == 'G' && d[1] == 'I' && d[2] == 'F')
        return c7ir_gif(d, n, w, h, maxw, maxh);
    if (n >= 4 && d[0] == 0xFF && d[1] == 0xD8)
        return c7ir_jpeg(d, n, w, h, maxw, maxh);
    c7ir_err = "This picture format is not supported";
    return NULL;
}

#endif

/* Decodes PNG (with full 8-bit alpha), GIF, or JPEG into R,G,B,A bytes (malloc'ed) */
static u8 *c7i_decode_rgba(const u8 *data, u32 size, int *w, int *h, int maxw, int maxh) {
    return c7ir_decode(data, size, w, h, maxw, maxh);
}
#endif
