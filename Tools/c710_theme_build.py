#!/usr/bin/env python3
"""
c710_theme_build.py  -  turns a theme concept board into a theme folder for the Mio C710 launcher.

A board is ONE picture with four panels:  Home screen | wallpaper | tile screen 1 | tile screen 2
(the layout of "Theme Concepts/*.jpg").  The panels are cut out, shrunk to 320x240, the baked-in text
(title, date, tile names, arrows, page dots, clock, card contents) is painted out so the launcher can draw
the LIVE text on top, and every tile is saved as its own picture with soft edges and a shadow.

    python c710_theme_build.py "Theme Concepts/Festive Christmas.jpg" out_dir
    python c710_theme_build.py "Theme Concepts" out_dir          (all boards in the folder)

Output, one folder per board:   <out_dir>/<Board name>/
    theme.txt                   name + colours (hex RRGGBB) read by the launcher
    home_bg.c7i menu1_bg.c7i menu2_bg.c7i       320x240 pictures, RGB555
    t00.c7t ... t17.c7t         one per tile, 80x62 (tile + 4 px margin) RGB555 + alpha
File formats are tiny and need no library on the device (see C710auto.c, ft_load_*).
    .c7i   "C7I1", w(2 LE), h(2 LE), then w*h RGB555 little-endian words (top row first)
    .c7t   "C7T1", w(2 LE), h(2 LE), then w*h RGB555 words, then w*h alpha bytes (0-255)
Needs: Pillow, numpy, opencv-python.   Sounds also need ffmpeg on the PATH (optional).

v4 (master layout): a board with SIX screens in 3 x 2 panels (aspect wider than 1.5) follows David's MASTER BLUEPRINT:
        Home | plain wallpaper | Clock screen          (top row)
        tile screen 1 | tile screen 2 | Themes screen   (bottom row)
    Each painted panel is found by matching it against tools/master_blueprint.png (the layout never changes), so the tiles land
    exactly on the grid even when the AI image drifts a little.  Extra files written: wall.c7i (Clock screen), plain_bg.c7i (empty
    photo frame), theme_bg.c7i (Themes screen).  Board .txt (same name) may also say:
        titles=N     which titles are painted into the pictures: 1 = "Home", 2 = the Themes screen (3 = both)
        link=RRGGBB  colour of the "PC connected" text (default mint)
        cleantheme=1 paint the lettering out of the Themes screen's top bar (the launcher then writes "Themes" itself)
        cleanhome=1  same for the Home top bar

v3 (cleaned boards): the artist's own cleaned-up boards are used AS THEY ARE - nothing is painted out any more.
    The header dot, arrows, page dots and the wallpaper stay in the pictures; the launcher draws only live things.
    --paint-out       old behaviour for an un-cleaned board (text/arrows/dots are inpainted away)
    --no-sounds       skip the sounds
    A board can have a small text file next to it with the same name:  "Festive Christmas.txt"
        text=RRGGBB      colour of the live labels (default cream)
        accent=RRGGBB    colour of the dot / bars (default: the gold dot in the Home panel)
        date=RRGGBB      colour of the date line
        homeicons=1,2,3  which Home cards already have their icon in the picture (1 battery, 2 SD card, 3 memory);
                         those icons are then not drawn live. Default: none (the launcher draws live icons, so the
                         battery icon shows the real level)
    Sounds: Tap / Page turn chime / Notification / Jingle (.mp3/.wav). A folder named like the board (for example
    "Theme Concepts/Golden Dark Elegance/") holds that theme's own sounds; without one, only the Christmas themes use
    the sounds that lie next to the boards. Each theme folder gets its own WAV files.

v2 additions (see CHANGELOG):
    - Home cards are painted out with a smooth gradient (no more "X" smear from inpainting)
    - sounds: Tap / Page turn chime / Notification / Jingle (.mp3 or .wav in the board folder) are trimmed, capped,
      faded and written as 22.05 kHz mono 16-bit WAV into <out_dir>/Sounds/   (theme.txt points at them)
    - every file written is read back and checked (verify_theme); the build stops with a clear message if not
    - <out_dir>/themes.txt (list of themes + season dates) and <out_dir>/overview.png (all themes side by side)
    python c710_theme_build.py "Theme Concepts" out_dir --no-sounds     (skip the sound step)
"""
import os
import sys
import struct
import shutil
import subprocess
import wave

import numpy as np
import cv2
from PIL import Image, ImageDraw, ImageFont

W, H = 320, 240
GX0, GY0, GAP, TW, TH = 6, 36, 6, 72, 54          # the 4x3 tile grid of the launcher (v14)
MARG = 4                                          # tile pictures carry 4 px around the tile (shadow, snow cap)
TW2, TH2 = TW + 2 * MARG, TH + 2 * MARG
NTILE = 18
PAGE_COUNTS = (12, 6)                             # tiles on screen 1 / screen 2
CANVAS = 68                                       # grey around the panels in the boards
SEASON = '1201-0106'                              # MMDD-MMDD, themes whose name has one of the words below
SEASON_WORDS = ('christmas',)
# sound name in the board folder (any case, .mp3/.wav) -> (key in theme.txt, file name, max seconds)
# last number = loudness (share of full scale, the peak is brought to it): taps are soft, the jingle is the loudest
SOUNDS = (('tap', 'snd_tap', 'tap.wav', 0.6, 0.55), ('page turn chime', 'snd_page', 'page.wav', 1.5, 0.60),
          ('notification', 'snd_note', 'note.wav', 3.0, 0.80), ('jingle', 'snd_jingle', 'jingle.wav', 6.0, 0.85))
WAV_RATE = 22050
ORDER = ('Festive Christmas', 'Golden Dark Elegance', 'Magic Christmas', 'Tech', 'Girly Luxe',
         'Sophisticated Christmas')               # the order in the launcher's Themes list; the rest follows A-Z
DEFAULT_TEXT = (250, 244, 232)                    # live labels: cream
PANEL_INSET = 2                                   # px cut off each panel edge (the grey canvas may bleed in)


# ----------------------------------------------------------------- panels
def runs(ix):
    out, s, p = [], ix[0], ix[0]
    for v in ix[1:]:
        if v != p + 1:
            out.append((s, p))
            s = v
        p = v
    out.append((s, p))
    return out


def find_panels(a):
    """returns {'home','wall','t1','t2'} -> (x0, y0, x1, y1) in the board picture"""
    m = (np.abs(a.astype(int) - CANVAS).max(2) > 9)
    rr = [r for r in runs(np.where(m.mean(1) > 0.15)[0]) if r[1] - r[0] > 500]
    cc = [r for r in runs(np.where(m.mean(0) > 0.15)[0]) if r[1] - r[0] > 800]
    ok = (len(rr) == 2 and len(cc) == 2 and all(715 <= r[1] - r[0] + 1 <= 735 for r in rr)
          and all(955 <= c[1] - c[0] + 1 <= 975 for c in cc))
    if not ok:                                      # dark panels melt into the canvas: use the usual place
        rr = [(83, 807), (986, 1710)]
        cc = [(116, 1080), (1319, 2283)]
    (ya, yb), (xa, xb) = rr, cc
    return {'home': (xa[0], ya[0], xa[1] + 1, ya[1] + 1), 'wall': (xb[0], ya[0], xb[1] + 1, ya[1] + 1),
            't1': (xa[0], yb[0], xa[1] + 1, yb[1] + 1), 't2': (xb[0], yb[0], xb[1] + 1, yb[1] + 1)}


def cut(a, box):
    x0, y0, x1, y1 = box
    i = PANEL_INSET
    return cv2.resize(a[y0 + i:y1 - i, x0 + i:x1 - i], (W, H), interpolation=cv2.INTER_AREA)


# ----------------------------------------------------------------- painting things out
def dev_mask(img, box, ksize=9, thr=48):
    """pixels inside box that differ strongly from their surroundings (= lettering, arrows, dots)"""
    x0, y0, x1, y1 = box
    sub = img[y0:y1, x0:x1]
    med = cv2.medianBlur(sub, ksize)
    d = np.abs(sub.astype(int) - med.astype(int)).sum(2)
    m = np.zeros(img.shape[:2], np.uint8)
    m[y0:y1, x0:x1] = (d > thr)
    return m


def fill(img, mask, grow=1, radius=3):
    if grow:
        mask = cv2.dilate(mask, np.ones((3, 3), np.uint8), iterations=grow)
    return cv2.inpaint(img, mask * 255, radius, cv2.INPAINT_TELEA)


HEADER_BOXES = [(4, 0, 150, 31), (186, 0, 316, 31)]
FOOTER_BOXES = [(12, 216, 42, 240), (278, 216, 308, 240), (110, 220, 210, 240)]


def clean_chrome(img, with_footer=True):
    m = np.zeros(img.shape[:2], np.uint8)
    for b in HEADER_BOXES:
        m |= dev_mask(img, b, 7, 40)
    if with_footer:
        for b in FOOTER_BOXES:
            m |= dev_mask(img, b, 9, 55)
    return fill(img, m, 2, 3), m


def slot_rect(slot):
    c, r = slot % 4, slot // 4
    x = GX0 + c * (TW + GAP)
    y = GY0 + r * (TH + GAP)
    return x, y, x + TW, y + TH


def home_cards():
    colw = (W - GAP * 4) // 3
    rowh = (H - 30 - 22 - GAP * 3) // 2
    x0, y0 = GAP, 30 + GAP
    y1 = y0 + rowh + GAP
    boxes = [(x0 + 8, y0 + 8, x0 + W - 2 * GAP - 8, y0 + rowh - 3)]
    for k in range(3):
        x = GAP + k * (colw + GAP)
        boxes.append((x + 7, y1 + 6, x + colw - 7, y1 + rowh - 4))
    return boxes


def coons_fill(img, box, ring=4, smooth=15):
    """paint the inside of box with a smooth surface that follows the colours just outside it (bi-linear Coons patch).
    Used for the Home cards: the launcher draws the live clock/weather/battery on top, so the card must be plain."""
    x0, y0, x1, y1 = box
    h, w = y1 - y0, x1 - x0
    src = img.astype(np.float32)

    def strip(a, ax):                                   # median over the ring, drop specks, then low-pass hard:
        v = np.median(a, axis=ax).astype(np.float32)    # borders (candy cane, studs) must not leak in as stripes
        k = smooth | 1
        pad = np.pad(v, ((k // 2, k // 2), (0, 0)), mode='edge')
        v = np.stack([np.median(pad[i:i + k], 0) for i in range(len(v))])
        sg = max(len(v) / 6.0, 2.0)
        return cv2.GaussianBlur(v.reshape(-1, 1, 3), (1, 0), sigmaX=0.01, sigmaY=sg, borderType=cv2.BORDER_REPLICATE).reshape(-1, 3)
    T = strip(src[y0 - ring:y0, x0:x1], 0)             # (w,3) colours above
    B = strip(src[y1:y1 + ring, x0:x1], 0)             # (w,3) below
    L = strip(src[y0:y1, x0 - ring:x0], 1)             # (h,3) left
    R = strip(src[y0:y1, x1:x1 + ring], 1)             # (h,3) right
    tx = np.linspace(0, 1, w, dtype=np.float32)[None, :, None]
    ty = np.linspace(0, 1, h, dtype=np.float32)[:, None, None]
    lc = (1 - ty) * T[None, :, :] + ty * B[None, :, :]
    ld = (1 - tx) * L[:, None, :] + tx * R[:, None, :]
    c00, c10, c01, c11 = T[0], T[-1], B[0], B[-1]
    bl = (1 - ty) * ((1 - tx) * c00 + tx * c10) + ty * ((1 - tx) * c01 + tx * c11)
    patch = np.clip(lc + ld - bl, 0, 255)
    out = img.copy()
    m = np.zeros((H, W), np.float32)
    m[y0:y1, x0:x1] = 1
    m = cv2.GaussianBlur(m, (0, 0), 1.5)[..., None]    # soft edge so no seam shows
    full = out.astype(np.float32)
    full[y0:y1, x0:x1] = patch
    return np.clip(src * (1 - m) + full * m, 0, 255).astype(np.uint8)


# ----------------------------------------------------------------- tiles
def rr_mask(w, h, x0, y0, x1, y1, r, ss=4):
    im = Image.new('L', (w * ss, h * ss), 0)
    ImageDraw.Draw(im).rounded_rectangle([x0 * ss + 2, y0 * ss + 2, x1 * ss - 3, y1 * ss - 3], r * ss, fill=255)
    return np.asarray(im.resize((w, h), Image.LANCZOS)).astype(np.float32) / 255.0


def make_tile(panel, slot, clean=False):
    """returns (rgb 62x80x3 uint8 label-free, alpha 62x80 uint8, text colour guess, plate top, plate bottom)"""
    x0, y0, x1, y1 = slot_rect(slot)
    ax, ay = x0 - MARG, y0 - MARG
    crop = panel[ay:ay + TH2, ax:ax + TW2].copy()
    # label: lettering in the lower part of the tile
    lab = (MARG + 37, MARG + 3, MARG + TH, MARG + TW - 3)
    if clean:                                       # the artist already removed the lettering: keep every pixel
        txtpix = crop[:0]
    else:
        mk = dev_mask(crop, (lab[1], lab[0], lab[3], lab[2]), 11, 60)
        txtpix = crop[mk > 0]
        crop = fill(crop, mk, 2, 3)
    tcol = None
    if len(txtpix) > 20:
        lum = txtpix.astype(int).sum(1)
        plate = np.median(crop[MARG + 40:MARG + 50, MARG + 8:MARG + TW - 8].reshape(-1, 3), 0).sum()
        if np.median(lum) > plate:
            tcol = txtpix[lum >= np.percentile(lum, 90)].mean(0)
        else:
            tcol = txtpix[lum <= np.percentile(lum, 30)].mean(0)
    # shape
    inner = rr_mask(TW2, TH2, MARG, MARG, MARG + TW, MARG + TH, 8)
    # snow caps / decorations that stick out above the tile: keep what differs from the gap colour
    side = np.concatenate([crop[MARG + 8:MARG + 40, 0:2].reshape(-1, 3), crop[MARG + 8:MARG + 40, TW2 - 2:].reshape(-1, 3)])
    bgc = np.median(side, 0)
    dist = np.abs(crop.astype(int) - bgc.astype(int)).sum(2)
    ring = np.clip((dist - 40) / 60.0, 0, 1)
    top = np.zeros((TH2, TW2), np.float32)
    top[:MARG + 3, 2:TW2 - 2] = ring[:MARG + 3, 2:TW2 - 2]
    a_t = np.maximum(inner, top * (1 - inner))
    # soft shadow under the tile
    sh = cv2.GaussianBlur(np.roll(inner, 2, 0), (0, 0), 2.0) * 0.5
    a_s = sh * (1 - a_t)
    out_a = a_t + a_s
    rgb = crop.astype(np.float32) * a_t[..., None]            # shadow colour is black
    rgb = np.where(out_a[..., None] > 0.001, rgb / np.maximum(out_a[..., None], 0.001), 0)
    rgb = np.clip(rgb, 0, 255).astype(np.uint8)
    top_c = np.median(crop[MARG + 6:MARG + 10, MARG + 20:MARG + TW - 20].reshape(-1, 3), 0)
    bot_c = np.median(crop[MARG + 43:MARG + 48, MARG + 8:MARG + TW - 8].reshape(-1, 3), 0)
    return rgb, (np.clip(out_a, 0, 1) * 255 + 0.5).astype(np.uint8), tcol, top_c, bot_c


# ----------------------------------------------------------------- writing
def to555(rgb):
    r, g, b = rgb[..., 0].astype(np.uint16), rgb[..., 1].astype(np.uint16), rgb[..., 2].astype(np.uint16)
    return (((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)).astype('<u2')


def write_c7i(path, rgb):
    h, w = rgb.shape[:2]
    with open(path, 'wb') as f:
        f.write(b'C7I1' + struct.pack('<HH', w, h) + to555(rgb).tobytes())


def write_c7t(path, rgb, alpha):
    h, w = rgb.shape[:2]
    with open(path, 'wb') as f:
        f.write(b'C7T1' + struct.pack('<HH', w, h) + to555(rgb).tobytes() + alpha.tobytes())


def hexc(c):
    c = np.clip(np.asarray(c, float), 0, 255).astype(int)
    return '%02X%02X%02X' % (c[0], c[1], c[2])


def mix(a, b, t):
    return np.asarray(a, float) * (1 - t) + np.asarray(b, float) * t


# ----------------------------------------------------------------- one board
def read_sidecar(img_path):
    """optional 'Board name.txt' next to the board: key=value lines"""
    p = os.path.splitext(img_path)[0] + '.txt'
    d = {}
    if os.path.exists(p):
        for line in open(p, encoding='utf-8-sig'):
            k, _, v = line.strip().partition('=')
            if k and not k.startswith('#'):
                d[k.strip().lower()] = v.strip()
    return d


def parse_hex(v, default):
    try:
        v = v.strip().lstrip('#')
        return np.array([int(v[0:2], 16), int(v[2:4], 16), int(v[4:6], 16)], float)
    except Exception:
        return np.asarray(default, float)



# ----------------------------------------------------------------- master layout (3 x 2 panels, v4)
M6_KEYS = ('home', 'plain', 'clock', 't1', 't2', 'theme')
M6_FRAC = ((0.0229, 0.0469), (0.3484, 0.0469), (0.6742, 0.0469), (0.0229, 0.5502), (0.3484, 0.5502), (0.6742, 0.5502))
M6_PW, M6_PH = 0.3029, 0.4046


def is_master6(path):
    im = Image.open(path)
    return im.width / float(im.height) > 1.5


def clean_bar(img, x0=26, x1=165, y1=29):
    """paints lettering out of the top bar: every row is filled with the colours of the clean strip just right of the lettering,
    with soft left and right edges (a bar is smooth along its length, so nothing smears)"""
    out = img.astype(np.float32).copy()
    prof = np.median(img[0:y1, x1 + 4:x1 + 34].astype(np.float32), axis=1)          # (rows, 3)
    fillp = np.repeat(prof[:, None, :], x1 - x0, axis=1)
    m = np.ones((y1, x1 - x0), np.float32)
    ramp = np.linspace(0, 1, 5, dtype=np.float32)
    m[:, :5] *= ramp[None, :]
    m[:, -5:] *= ramp[None, ::-1]
    out[0:y1, x0:x1] = out[0:y1, x0:x1] * (1 - m[..., None]) + fillp * m[..., None]
    return np.clip(out, 0, 255).astype(np.uint8)


def m6_blueprint():
    here = os.path.dirname(os.path.abspath(__file__))
    for p in (os.path.join(here, 'master_blueprint.png'), os.path.join(here, '..', 'Concepts', 'MASTER_Blueprint_Sketch.png')):
        if os.path.exists(p):
            return p
    return None


def m6_boxes(a):
    """the six panel boxes of the blueprint (canvas colour = pixel 3,3)"""
    m = np.abs(a.astype(int) - a[3, 3].astype(int)).max(2) > 14
    cc = [r for r in runs(np.where(m.mean(0) > 0.2)[0]) if r[1] - r[0] > 500]
    rr = [r for r in runs(np.where(m.mean(1) > 0.2)[0]) if r[1] - r[0] > 400]
    if len(cc) != 3 or len(rr) != 2:
        return None
    return [(c[0], r[0], c[1] + 1, r[1] + 1) for r in rr for c in cc]


def m6_edges(g):
    g = cv2.GaussianBlur(g, (0, 0), 1.6)
    return cv2.magnitude(cv2.Sobel(g, cv2.CV_32F, 1, 0), cv2.Sobel(g, cv2.CV_32F, 0, 1))


def m6_register(cg, tpl_gray, nominal, search=40):
    """finds where the blueprint panel lies in the concept picture: (x, y, w, h), score"""
    x0, y0, x1, y1 = nominal
    w0, h0 = x1 - x0, y1 - y0
    Hc, Wc = cg.shape
    best = (-1.0, None)
    for fx in (0.985, 0.9925, 1.0, 1.0075, 1.015):
        for fy in (0.985, 0.9925, 1.0, 1.0075, 1.015):
            w, h = int(round(w0 * fx)), int(round(h0 * fy))
            sx0, sy0 = max(0, x0 - search), max(0, y0 - search)
            sx1, sy1 = min(Wc, x0 + w + search), min(Hc, y0 + h + search)
            reg = cg[sy0:sy1, sx0:sx1]
            if reg.shape[0] <= h // 2 or reg.shape[1] <= w // 2:
                continue
            te = m6_edges(cv2.resize(tpl_gray, (w, h), interpolation=cv2.INTER_AREA))
            re = m6_edges(reg)
            te2 = cv2.resize(te, (w // 2, h // 2), interpolation=cv2.INTER_AREA)
            re2 = cv2.resize(re, (reg.shape[1] // 2, reg.shape[0] // 2), interpolation=cv2.INTER_AREA)
            if re2.shape[0] < te2.shape[0] or re2.shape[1] < te2.shape[1]:
                continue
            res = cv2.matchTemplate(re2, te2, cv2.TM_CCOEFF_NORMED)
            _, mx, _, loc = cv2.minMaxLoc(res)
            if mx > best[0]:
                best = (mx, (sx0 + loc[0] * 2, sy0 + loc[1] * 2, w, h))
    if best[1] is None:
        return (x0, y0, w0, h0), 0.0
    bx, by, w, h = best[1]
    te = m6_edges(cv2.resize(tpl_gray, (w, h), interpolation=cv2.INTER_AREA))        # refine at full resolution
    sx0, sy0 = max(0, bx - 4), max(0, by - 4)
    reg = m6_edges(cg[sy0:min(Hc, by + h + 4), sx0:min(Wc, bx + w + 4)])
    if reg.shape[0] >= h and reg.shape[1] >= w:
        res = cv2.matchTemplate(reg, te, cv2.TM_CCOEFF_NORMED)
        _, mx, _, loc = cv2.minMaxLoc(res)
        return (sx0 + loc[0], sy0 + loc[1], w, h), float(mx)
    return best[1], float(best[0])


def build_master6(path, out_root, sounds=None):
    name = os.path.splitext(os.path.basename(path))[0]
    out = os.path.join(out_root, name)
    os.makedirs(out, exist_ok=True)
    opts = read_sidecar(path)
    a = np.asarray(Image.open(path).convert('RGB'))
    Hc, Wc = a.shape[:2]
    cg = cv2.cvtColor(a, cv2.COLOR_RGB2GRAY)
    bpp = m6_blueprint()
    boxes, bgray = None, None
    if bpp:
        b = np.asarray(Image.open(bpp).convert('RGB'))
        boxes = m6_boxes(b)
        bgray = cv2.cvtColor(b, cv2.COLOR_RGB2GRAY)
    reg = {}
    for i, key in enumerate(M6_KEYS):
        if boxes:
            bx0, by0, bx1, by1 = boxes[i]
            sx, sy = Wc / float(b.shape[1]), Hc / float(b.shape[0])
            nominal = (int(bx0 * sx), int(by0 * sy), int(bx1 * sx), int(by1 * sy))
            if key in ('plain', 'clock'):                    # featureless: derived from the neighbours below
                reg[key] = (nominal[0], nominal[1], nominal[2] - nominal[0], nominal[3] - nominal[1], 0.0)
                continue
            (x, y, w, h), score = m6_register(cg, bgray[by0:by1, bx0:bx1], nominal)
        else:                                                # no blueprint file: the usual fractions
            x, y = int(M6_FRAC[i][0] * Wc), int(M6_FRAC[i][1] * Hc)
            w, h, score = int(M6_PW * Wc), int(M6_PH * Hc), 0.0
        reg[key] = (x, y, w, h, score)
    if boxes:
        good = [reg[k] for k in ('home', 't1', 't2', 'theme')]
        aw = int(round(sum(g[2] for g in good) / 4.0))
        ah = int(round(sum(g[3] for g in good) / 4.0))
        reg['plain'] = (reg['t2'][0], reg['home'][1], aw, ah, 0.0)      # column of tile screen 2, row of Home
        reg['clock'] = (reg['theme'][0], reg['home'][1], aw, ah, 0.0)   # column of the Themes screen, row of Home
    panels = {}
    for key in M6_KEYS:
        x, y, w, h, score = reg[key]
        print('  panel %-6s at x %d y %d size %dx%d  %s' % (key, x, y, w, h,
              ('match %.2f%s' % (score, '  <-- LOW, check' if score < 0.3 else '')) if score else 'from its neighbours'))
        panels[key] = cv2.resize(a[y:y + h, x:x + w], (W, H), interpolation=cv2.INTER_AREA)
    if opts.get('cleantheme') == '1':
        panels['theme'] = clean_bar(panels['theme'])
    if opts.get('cleanhome') == '1':
        panels['home'] = clean_bar(panels['home'])
    home, t1, t2 = panels['home'], panels['t1'], panels['t2']
    tiles, tops, bots = [], [], []
    for i in range(NTILE):
        panel, slot = (t1, i) if i < 12 else (t2, i - 12)
        rgb, al, tc, tp, bt = make_tile(panel, slot, True)
        tiles.append((rgb, al))
        tops.append(tp)
        bots.append(bt)
    b1, b2 = t1.copy(), t2.copy()
    for (bgimg, cnt) in ((b1, PAGE_COUNTS[0]), (b2, PAGE_COUNTS[1])):
        m = np.zeros((H, W), np.uint8)
        for s_ in range(cnt):
            x0, y0, x1, y1 = slot_rect(s_)
            m[y0 - 3:y1 + 5, x0 - 3:x1 + 4] = 1
        bgimg[:] = fill(bgimg, m, 0, 3)
    for fn, img in (('home_bg', home), ('menu1_bg', b1), ('menu2_bg', b2), ('wall', panels['clock']),
                    ('plain_bg', panels['plain']), ('theme_bg', panels['theme'])):
        write_c7i(os.path.join(out, fn + '.c7i'), img)
    for i, (rgb, al) in enumerate(tiles):
        write_c7t(os.path.join(out, 't%02d.c7t' % i), rgb, al)
    text = parse_hex(opts.get('text', ''), DEFAULT_TEXT)
    accent = parse_hex(opts.get('accent', ''), (212, 175, 100))
    date_c = parse_hex(opts['date'], mix(accent, text, 0.5)) if 'date' in opts else mix(accent, text, 0.5)
    avg_bg = b2[40:200, 10:310].reshape(-1, 3).mean(0)
    bar = home[4:26, 100:150].reshape(-1, 3).mean(0)
    cols = {'bgtop': b2[40:60].reshape(-1, 3).mean(0), 'bgbot': b2[180:210].reshape(-1, 3).mean(0), 'text': text,
            'dim': mix(text, avg_bg, 0.35), 'accent': accent, 'dark': mix(bar, (0, 0, 0), 0.55),
            'track': mix(avg_bg, (0, 0, 0), 0.5), 'date': date_c, 'edge': mix(accent, avg_bg, 0.45)}
    mask = 0
    for part in opts.get('homeicons', '').replace(';', ',').split(','):
        if part.strip() in ('1', '2', '3'):
            mask |= 1 << (int(part) - 1)
    with open(os.path.join(out, 'theme.txt'), 'w') as f:
        f.write('name=%s\n' % name)
        for k, v in cols.items():
            f.write('%s=%s\n' % (k, hexc(v)))
        for i in range(8):
            f.write('ctop%d=%s\ncbot%d=%s\n' % (i, hexc(tops[i]), i, hexc(bots[i])))
        f.write('chrome=baked\nhomeicons=%d\ntitles=%d\n' % (mask, int(opts.get('titles', '0') or 0) & 3))
        if 'link' in opts:
            f.write('link=%s\n' % hexc(parse_hex(opts['link'], (130, 255, 190))))
        f.write('wall=1\ntheme_bg=1\nplain_bg=1\n')
        if in_season(name):
            f.write('season=%s\n' % SEASON)
        for k, v in (sounds or {}).items():
            f.write('%s=%s\n' % (k, v))
    for fn in ('plain_bg', 'theme_bg'):
        read_c7(os.path.join(out, fn + '.c7i'))
    # what the builder cut, for checking: the six panels, tiles laid on the tile screens
    sheet = Image.new('RGB', (W * 3 // 2 * 3 + 16, H * 3 // 2 * 2 + 8), (40, 40, 40))
    shown = [home, panels['plain'], panels['clock'], b1.copy(), b2.copy(), panels['theme']]
    for k, pg in ((3, 0), (4, 1)):
        for s_ in range(PAGE_COUNTS[pg]):
            x0, y0, _, _ = slot_rect(s_)
            paste_tile(shown[k], tiles[s_ + (0 if pg == 0 else 12)][0], tiles[s_ + (0 if pg == 0 else 12)][1], x0 - MARG, y0 - MARG)
    for i, im in enumerate(shown):
        sheet.paste(Image.fromarray(im).resize((W * 3 // 2, H * 3 // 2), Image.LANCZOS),
                    ((i % 3) * (W * 3 // 2 + 8), (i // 3) * (H * 3 // 2 + 8)))
    sheet.save(os.path.join(out, 'preview.png'))
    print('  verify:', verify_theme(out))
    return out


def build_board(path, out_root, sounds=None, clean=True):
    if is_master6(path):
        return build_master6(path, out_root, sounds)
    name = os.path.splitext(os.path.basename(path))[0]
    out = os.path.join(out_root, name)
    os.makedirs(out, exist_ok=True)
    opts = read_sidecar(path)
    a = np.asarray(Image.open(path).convert('RGB'))
    pan = find_panels(a)
    home, t1, t2, wall = cut(a, pan['home']), cut(a, pan['t1']), cut(a, pan['t2']), cut(a, pan['wall'])

    # tiles first (they are cut from the untouched panels)
    tiles, tcols, tops, bots = [], [], [], []
    for i in range(NTILE):
        panel, slot = (t1, i) if i < 12 else (t2, i - 12)
        rgb, al, tc, tp, bt = make_tile(panel, slot, clean)
        tiles.append((rgb, al))
        if tc is not None:
            tcols.append(tc)
        tops.append(tp)
        bots.append(bt)

    # header dot colour = accent (gold) from the Home panel
    dot = home[9:21, 7:19].reshape(-1, 3).astype(int)
    sat = dot.max(1) - dot.min(1)
    dl = dot.sum(1)
    bright = dot[dl >= np.percentile(dl, 85)]                     # the lit part of the dot, not its dark rim
    accent = bright.mean(0) if len(bright) else dot[sat >= np.percentile(sat, 60)].mean(0)
    hdr = home[4:28, 190:316].reshape(-1, 3).astype(int)
    lum = hdr.sum(1)
    date_c = hdr[lum >= np.percentile(lum, 97)].mean(0) if np.median(lum) < lum.max() * 0.7 else hdr[lum <= np.percentile(lum, 3)].mean(0)

    if clean:
        # the board is already clean: backgrounds are the panels as they are, except that the tiles come out of the
        # tile screens (the launcher lays its own tile pictures there, and a tile may be missing from a screen)
        hb = home.copy()
        b1, b2 = t1.copy(), t2.copy()
        for (bgimg, cnt) in ((b1, PAGE_COUNTS[0]), (b2, PAGE_COUNTS[1])):
            m = np.zeros((H, W), np.uint8)
            for s_ in range(cnt):
                x0, y0, x1, y1 = slot_rect(s_)
                m[y0 - 3:y1 + 5, x0 - 3:x1 + 4] = 1
            bgimg[:] = fill(bgimg, m, 0, 3)
    else:
        # an un-cleaned board: chrome painted out; tile pictures painted out of the tile screens
        hb, _ = clean_chrome(home, with_footer=True)
        for b in home_cards():
            hb = coons_fill(hb, b)
        b1, _ = clean_chrome(t1)
        m = np.zeros((H, W), np.uint8)
        for s_ in range(PAGE_COUNTS[0]):
            x0, y0, x1, y1 = slot_rect(s_)
            m[y0 - 3:y1 + 5, x0 - 3:x1 + 4] = 1
        b1 = fill(b1, m, 0, 3)
        b2, _ = clean_chrome(t2)
        m = np.zeros((H, W), np.uint8)
        for s_ in range(PAGE_COUNTS[1]):
            x0, y0, x1, y1 = slot_rect(s_)
            m[y0 - 3:y1 + 5, x0 - 3:x1 + 4] = 1
        b2 = fill(b2, m, 0, 3)
    write_c7i(os.path.join(out, 'home_bg.c7i'), hb)
    write_c7i(os.path.join(out, 'menu1_bg.c7i'), b1)
    write_c7i(os.path.join(out, 'menu2_bg.c7i'), b2)
    write_c7i(os.path.join(out, 'wall.c7i'), wall)
    for i, (rgb, al) in enumerate(tiles):
        write_c7t(os.path.join(out, 't%02d.c7t' % i), rgb, al)

    # colours
    avg_bg = b2[40:200, 10:310].reshape(-1, 3).mean(0)
    bar = b2[2:28, 100:150].reshape(-1, 3).mean(0)
    if clean:
        text = parse_hex(opts.get('text', ''), DEFAULT_TEXT)
        if 'accent' in opts:
            accent = parse_hex(opts['accent'], accent)
        date_c = parse_hex(opts['date'], mix(accent, text, 0.5)) if 'date' in opts else mix(accent, text, 0.5)
    else:
        # thin lettering shrunk to 320x240 never reaches its full colour: lift it towards cream
        text = mix(np.mean(tcols, 0), (255, 250, 240), 0.55) if tcols else np.array([255, 248, 240])
    cols = {
        'bgtop': b2[40:60].reshape(-1, 3).mean(0), 'bgbot': b2[180:210].reshape(-1, 3).mean(0),
        'text': text, 'dim': mix(text, avg_bg, 0.35), 'accent': accent,
        'dark': mix(bar, (0, 0, 0), 0.55), 'track': mix(avg_bg, (0, 0, 0), 0.5),
        'date': date_c, 'edge': mix(accent, avg_bg, 0.45),
    }
    mask = 0
    for part in opts.get('homeicons', '').replace(';', ',').split(','):
        if part.strip() in ('1', '2', '3'):
            mask |= 1 << (int(part) - 1)
    with open(os.path.join(out, 'theme.txt'), 'w') as f:
        f.write('name=%s\n' % name)
        for k, v in cols.items():
            f.write('%s=%s\n' % (k, hexc(v)))
        for i in range(8):
            f.write('ctop%d=%s\ncbot%d=%s\n' % (i, hexc(tops[i]), i, hexc(bots[i])))
        f.write('chrome=%s\n' % ('baked' if clean and opts.get('chrome', 'baked') != 'live' else 'live'))
        f.write('homeicons=%d\n' % mask)
        f.write('wall=1\n')
        if in_season(name):
            f.write('season=%s\n' % SEASON)
        for k, v in (sounds or {}).items():
            f.write('%s=%s\n' % (k, v))
    preview(out, name, tiles, hb, b1, b2, cols, clean, wall)
    print('  verify:', verify_theme(out))
    return out


# ----------------------------------------------------------------- sounds
def find_sound(folder, key):
    for f in sorted(os.listdir(folder)):
        b, e = os.path.splitext(f)
        if b.lower() == key and e.lower() in ('.mp3', '.wav', '.ogg', '.m4a'):
            return os.path.join(folder, f)
    return None


def convert_sound(src, dst, max_s, level):
    """any audio -> trimmed, mono, 22.05 kHz, 16-bit WAV (what PlaySound on the C710 wants); needs ffmpeg.
    The loudest point is brought to `level` of full scale, the end is faded out."""
    if not shutil.which('ffmpeg'):
        return None
    flt = ('silenceremove=start_periods=1:start_threshold=-50dB,areverse,'
           'silenceremove=start_periods=1:start_threshold=-50dB,areverse,atrim=0:%.2f' % max_s)
    tmp = dst + '.tmp.wav'
    cmd = ['ffmpeg', '-y', '-v', 'error', '-i', src, '-af', flt, '-ac', '1', '-ar', str(WAV_RATE), '-c:a', 'pcm_s16le', tmp]
    if subprocess.call(cmd) != 0 or not os.path.exists(tmp):
        return None
    with wave.open(tmp, 'rb') as w:
        n, p = w.getnframes(), w.getparams()
        d = np.frombuffer(w.readframes(n), '<i2').astype(np.float32)
    if len(d) < 200 or np.abs(d).max() < 50:
        os.remove(tmp)
        return None
    d *= level * 32767.0 / np.abs(d).max()
    a = min(int(0.004 * WAV_RATE), len(d))                  # 4 ms fade in: no click
    d[:a] *= np.linspace(0, 1, a, dtype=np.float32)
    k = min(int(min(0.25, max_s / 4) * WAV_RATE), len(d))   # fade out at the end
    if k > 1:
        d[-k:] *= np.linspace(1, 0, k, dtype=np.float32) ** 1.5
    d = np.clip(d, -32768, 32767).astype('<i2')
    with wave.open(dst, 'wb') as w:
        w.setparams(p)
        w.writeframes(d.tobytes())
    os.remove(tmp)
    return len(d) / float(WAV_RATE)


def build_sounds(folder, name, outdir):
    """writes this theme's sounds into its own folder; returns {theme.txt key: file name}"""
    sub = os.path.join(folder, name)
    if os.path.isdir(sub):
        src_dir = sub
    elif in_season(name):
        src_dir = folder
    else:
        return {}
    got = {}
    for key, tkey, fname, mx, lv in SOUNDS:
        src = find_sound(src_dir, key)
        if not src:
            continue
        sec = convert_sound(src, os.path.join(outdir, fname), mx, lv)
        if sec is None:
            print('  sound skipped (ffmpeg missing, or the file is silent):', os.path.basename(src))
            continue
        print('  sound %-10s %.2f s  %d KB' % (fname, sec, os.path.getsize(os.path.join(outdir, fname)) // 1024))
        got[tkey] = fname
    return got


# ----------------------------------------------------------------- verify (read every file back the way the device does)
def read_c7(path):
    b = open(path, 'rb').read()
    magic, (w, h) = b[:4], struct.unpack('<HH', b[4:8])
    need = {b'C7I1': 8 + w * h * 2, b'C7T1': 8 + w * h * 3}.get(magic)
    if need is None or len(b) != need:
        raise ValueError('%s: bad header or size (%s, %dx%d, %d bytes)' % (path, magic, w, h, len(b)))
    px = np.frombuffer(b, '<u2', w * h, 8)
    return magic, w, h, px


def verify_theme(out):
    """raises on the first problem, returns a short summary string"""
    bad = []
    for f in ('home_bg', 'menu1_bg', 'menu2_bg'):
        try:
            m, w, h, px = read_c7(os.path.join(out, f + '.c7i'))
            if (w, h) != (W, H) or (px >> 15).any():
                bad.append('%s.c7i size/bit15' % f)
        except Exception as e:
            bad.append(str(e))
    for i in range(NTILE):
        try:
            m, w, h, px = read_c7(os.path.join(out, 't%02d.c7t' % i))
            al = np.frombuffer(open(os.path.join(out, 't%02d.c7t' % i), 'rb').read(), np.uint8, w * h, 8 + w * h * 2).reshape(h, w)
            if (w, h) != (TW2, TH2) or al.max() < 200 or (px >> 15).any():
                bad.append('t%02d.c7t empty/size' % i)
        except Exception as e:
            bad.append(str(e))
    keys = open(os.path.join(out, 'theme.txt')).read()
    for k in ('name', 'bgtop', 'text', 'accent', 'ctop7', 'cbot7'):
        if '\n' + k + '=' not in '\n' + keys:
            bad.append('theme.txt lacks ' + k)
    if '\nwall=1' in '\n' + keys:
        try:
            m, w, h, px = read_c7(os.path.join(out, 'wall.c7i'))
            if (w, h) != (W, H):
                bad.append('wall.c7i size')
        except Exception as e:
            bad.append(str(e))
    nsnd = 0
    for line in keys.splitlines():
        if line.startswith('snd_'):
            fn = os.path.join(out, line.split('=', 1)[1].strip())
            try:
                with wave.open(fn, 'rb') as w:
                    d = np.frombuffer(w.readframes(w.getnframes()), '<i2')
                    if (w.getframerate(), w.getnchannels(), w.getsampwidth()) != (WAV_RATE, 1, 2) or np.abs(d.astype(int)).max() < 3000:
                        bad.append('%s: wrong format or too quiet' % os.path.basename(fn))
                    nsnd += 1
            except Exception as e:
                bad.append('%s: %s' % (os.path.basename(fn), e))
    if bad:
        raise SystemExit('VERIFY FAILED in %s:\n  ' % out + '\n  '.join(bad))
    return '3 backgrounds + wall, %d tiles, %d sounds, theme.txt ok' % (NTILE, nsnd)


def in_season(name):
    return any(w in name.lower() for w in SEASON_WORDS)


def order_names(names):
    return sorted(names, key=lambda n: (ORDER.index(n) if n in ORDER else len(ORDER), n))


def write_index(out_root, names):
    names = order_names(names)
    with open(os.path.join(out_root, 'themes.txt'), 'w') as f:
        f.write('# one line per theme folder:  folder | season (MMDD-MMDD, empty = always)\n')
        for n in names:
            f.write('%s|%s\n' % (n, SEASON if in_season(n) else ''))


def write_overview(out_root, names):
    """every theme's three screens, 3 per row-pair, one picture for choosing"""
    cell = (W * 2 // 3, H * 2 // 3)
    ims = []
    for n in names:
        p = os.path.join(out_root, n, 'preview.png')
        if os.path.exists(p):
            ims.append((n, Image.open(p).convert('RGB')))
    if not ims:
        return
    pw = ims[0][1].width
    sc = 1.0
    row_h = ims[0][1].height + 18
    sheet = Image.new('RGB', (pw, row_h * len(ims)), (24, 24, 24))
    d = ImageDraw.Draw(sheet)
    for i, (n, im) in enumerate(ims):
        d.text((4, i * row_h + 2), n, font=font(12, True), fill=(235, 235, 235))
        sheet.paste(im, (0, i * row_h + 18))
    sheet.save(os.path.join(out_root, 'overview.png'))


# ----------------------------------------------------------------- preview (a PC mock-up of what the device draws)
def font(sz, bold=False):
    for p in ('C:/Windows/Fonts/tahomabd.ttf' if bold else 'C:/Windows/Fonts/tahoma.ttf',
              '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf' if bold else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'):
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


NAMES = ['Photos', 'Videos', 'Music', 'Paint', 'Solitaire', 'Screenshot', 'Tasks', 'Files', 'Clock', 'PC screen',
         'Set time', 'ActiveSync', 'Taskbar', 'Desktop', 'Buttons', 'Themes', 'Suspend', 'Restart']


def paste_tile(canvas, rgb, al, x, y):
    cv = canvas[y:y + TH2, x:x + TW2].astype(np.float32)
    a = (al.astype(np.float32) / 255)[..., None]
    canvas[y:y + TH2, x:x + TW2] = np.clip(cv * (1 - a) + rgb.astype(np.float32) * a, 0, 255).astype(np.uint8)


def preview(out, name, tiles, hb, b1, b2, cols, clean=False, wall=None):
    def col(k):
        h = cols[k]
        return tuple(int(v) for v in np.clip(h, 0, 255))
    sheets = []
    for pg in range(2):
        bg = (b1 if pg == 0 else b2).copy()
        for s in range(PAGE_COUNTS[pg]):
            i = s + (0 if pg == 0 else 12)
            x0, y0, _, _ = slot_rect(s)
            paste_tile(bg, tiles[i][0], tiles[i][1], x0 - MARG, y0 - MARG)
        im = Image.fromarray(bg)
        d = ImageDraw.Draw(im)
        f13, f17 = font(11), font(15, True)
        for s in range(PAGE_COUNTS[pg]):
            x0, y0, x1, y1 = slot_rect(s)
            t = NAMES[s + (0 if pg == 0 else 12)]
            w = d.textlength(t, font=f13)
            d.text((x0 + (TW - w) / 2 + 1, y0 + 40), t, font=f13, fill=(0, 0, 0))
            d.text((x0 + (TW - w) / 2, y0 + 39), t, font=f13, fill=col('text'))
        if not clean:
            d.ellipse([9, 11, 17, 19], fill=col('accent'))
        d.text((24, 6), 'Mio C710', font=f17, fill=col('text'))
        d.text((200, 9), 'Miercuri 2 Dec  04:51', font=f13, fill=col('text'))
        sheets.append(im)
    hm = Image.fromarray(hb)
    d = ImageDraw.Draw(hm)
    if not clean:
        d.ellipse([9, 11, 17, 19], fill=col('accent'))
    d.text((24, 6), 'Home', font=font(15, True), fill=col('text'))
    ims = [hm] + sheets
    if wall is not None:                                   # the clock screen: the wallpaper with the big clock
        wi = Image.fromarray(wall)
        ImageDraw.Draw(wi).text((W // 2, H // 2), '04:51', font=font(54, True), fill=col('text'), anchor='mm')
        ims.append(wi)
    pv = Image.new('RGB', (W * len(ims) * 3 // 2, H * 3 // 2), (40, 40, 40))
    for k, im in enumerate(ims):
        pv.paste(im.resize((W * 3 // 2, H * 3 // 2), Image.LANCZOS), (k * W * 3 // 2, 0))
    pv.save(os.path.join(out, 'preview.png'))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    flags = [a for a in sys.argv[1:] if a.startswith('--')]
    if len(args) < 2:
        print(__doc__)
        return
    src, dst = args[0], args[1]
    files = [src] if os.path.isfile(src) else [os.path.join(src, f) for f in os.listdir(src) if f.lower().endswith(('.jpg', '.png'))]
    files.sort(key=lambda f: (order_names([os.path.splitext(os.path.basename(f))[0]]) and
                              (ORDER.index(os.path.splitext(os.path.basename(f))[0]) if os.path.splitext(os.path.basename(f))[0] in ORDER else len(ORDER)),
                              f))
    folder = os.path.dirname(files[0]) if os.path.isfile(src) else src
    os.makedirs(dst, exist_ok=True)
    names, nsnd = [], 0
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        print('building', f)
        out = os.path.join(dst, name)
        os.makedirs(out, exist_ok=True)
        sounds = {} if '--no-sounds' in flags else build_sounds(folder, name, out)
        nsnd += len(sounds)
        print('  ->', build_board(f, dst, sounds, clean='--paint-out' not in flags))
        names.append(name)
    write_index(dst, names)
    write_overview(dst, order_names(names))
    print('done: %d theme(s), %d sound(s) -> %s' % (len(names), nsnd, dst))


if __name__ == '__main__':
    main()
