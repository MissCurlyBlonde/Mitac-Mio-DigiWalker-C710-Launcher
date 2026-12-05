#!/usr/bin/env python3
"""
c710_blueprint.py  -  draws the BLUEPRINT SKETCH board for the Mio C710 launcher.

It is a neutral, unstyled theme (grey, flat, one icon style) that follows ARTWORK_CONTRACT.txt to the pixel:
every zone, tile, card, header and footer band is exactly where the launcher expects it.  Put it on the device,
screenshot every screen (the launcher draws the live text, arrows, page dots, link light, bars and the seconds ring
on top) and give those screenshots to an AI image generator as the base to paint over.

    python c710_blueprint.py  boards_dir                 writes  "Blueprint Sketch.png" + "Blueprint Sketch.txt"
    python c710_theme_build.py boards_dir out --no-sounds  turns it into the theme folder

Board layout = the usual one: Home | wallpaper / tile screen 1 | tile screen 2, panels at 965 x 725 on a grey canvas.
Needs: Pillow, numpy.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

NAME = 'Blueprint Sketch'
CW, CH, CANVAS = 2400, 1792, 68
PW, PH, IN = 965, 725, 2                       # panel box; the builder cuts IN px off every edge
PANELS = {'home': (116, 83), 'wall': (1319, 83), 't1': (116, 986), 't2': (1319, 986)}
SS = 3                                         # supersampling
GX0, GY0, GAP, TW, TH = 6, 36, 6, 72, 54       # the 4 x 3 tile grid (contract)

BG_TOP, BG_BOT = (104, 110, 121), (78, 84, 95)
BAND, LINE = (54, 58, 66), (122, 128, 140)
CARD_T, CARD_B, CARD_O = (128, 134, 146), (100, 106, 118), (166, 172, 184)
TILE_T, TILE_B, TILE_O = (142, 148, 160), (104, 110, 122), (180, 186, 198)
ICON = (242, 244, 248)

SX = (PW - 2 * IN) / 320.0
SY = (PH - 2 * IN) / 240.0


def X(v):
    return (IN + v * SX) * SS


def Y(v):
    return (IN + v * SY) * SS


def grad(w, h, top, bot):
    t = np.linspace(0, 1, h, dtype=np.float32)[:, None, None]
    a = np.asarray(top, np.float32)[None, None, :] * (1 - t) + np.asarray(bot, np.float32)[None, None, :] * t
    return Image.fromarray(np.repeat(a, w, axis=1).astype(np.uint8))


def new_panel(top=BG_TOP, bot=BG_BOT):
    return grad(PW * SS, PH * SS, top, bot)


def band(im, y0, y1, line_at):
    d = ImageDraw.Draw(im)
    d.rectangle([0, Y(y0), PW * SS, Y(y1)], fill=BAND)
    d.rectangle([0, Y(line_at), PW * SS, Y(line_at) + SS * 2], fill=LINE)


def plate(im, x, y, w, h, r, top, bot, outline):
    b = (int(X(x)), int(Y(y)), int(X(x + w)), int(Y(y + h)))
    gw, gh = b[2] - b[0], b[3] - b[1]
    m = Image.new('L', (gw, gh), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, gw - 1, gh - 1], radius=r * SX * SS, fill=255)
    im.paste(grad(gw, gh, top, bot), (b[0], b[1]), m)
    ImageDraw.Draw(im).rounded_rectangle([b[0], b[1], b[2] - 1, b[3] - 1], radius=r * SX * SS, outline=outline,
                                         width=max(2, int(1.0 * SX * SS)))


def icon(im, cx, cy, n):
    d = ImageDraw.Draw(im)
    w = max(3, int(2.0 * SX * SS))
    K = SX * SS

    def P(x, y):
        return (X(cx + x), Y(cy + y))

    def box(x0, y0, x1, y1):
        return [*P(x0, y0), *P(x1, y1)]

    def line(pts, ww=w):
        d.line([P(*p) for p in pts], fill=ICON, width=ww, joint='curve')
        for p in (pts[0], pts[-1]):               # round the ends
            q = P(*p)
            d.ellipse([q[0] - ww / 2, q[1] - ww / 2, q[0] + ww / 2, q[1] + ww / 2], fill=ICON)

    def rect(x0, y0, x1, y1, r=2):
        d.rounded_rectangle(box(x0, y0, x1, y1), radius=r * K, outline=ICON, width=w)

    def ring(x0, y0, x1, y1):
        d.ellipse(box(x0, y0, x1, y1), outline=ICON, width=w)

    def dot(x, y, r):
        d.ellipse(box(x - r, y - r, x + r, y + r), fill=ICON)

    def poly(pts, fill=True):
        if fill:
            d.polygon([P(*p) for p in pts], fill=ICON)
        else:
            line(list(pts) + [pts[0]])

    def arrow_head(r, deg):
        a = np.radians(deg)
        p = np.array([r * np.cos(a), r * np.sin(a)])
        t = np.array([-np.sin(a), np.cos(a)])
        nn = np.array([np.cos(a), np.sin(a)])
        poly([tuple(p + t * 4.5), tuple(p + nn * 3.8), tuple(p - nn * 3.8)])

    if n == 0:                                    # Photos
        rect(-13, -10, 13, 10)
        line([(-10, 7), (-4, 0), (0, 5), (5, -2), (10, 7)])
        ring(4, -7, 8, -3)
    elif n == 1:                                  # Videos
        rect(-13, -9, 13, 9)
        poly([(-3, -5), (-3, 5), (6, 0)])
    elif n == 2:                                  # Music
        line([(-5, -9), (-5, 6)])
        line([(7, -11), (7, 4)])
        poly([(-5, -9), (7, -11), (7, -6), (-5, -4)])
        d.ellipse(box(-10, 3, -3, 9), fill=ICON)
        d.ellipse(box(2, 1, 9, 7), fill=ICON)
    elif n == 3:                                  # Paint
        d.ellipse(box(-13, -10, 13, 10), outline=ICON, width=w)
        ring(5, 2, 9, 6)
        dot(-6, -2, 1.8)
        dot(-1, -5, 1.8)
        dot(5, -5, 1.8)
    elif n == 4:                                  # Solitaire
        rect(-9, -12, 9, 12)
        poly([(0, -7), (-5.5, 0.5), (5.5, 0.5)])
        dot(-2.8, 1.8, 3.2)
        dot(2.8, 1.8, 3.2)
        poly([(0, 2), (-2.3, 8), (2.3, 8)])
    elif n == 5:                                  # Screenshot
        for sx_ in (-1, 1):
            for sy_ in (-1, 1):
                line([(sx_ * 12, sy_ * 3), (sx_ * 12, sy_ * 9), (sx_ * 6, sy_ * 9)])
        ring(-3.5, -3.5, 3.5, 3.5)
    elif n == 6:                                  # Tasks
        rect(-9, -11, 9, 12)
        d.rounded_rectangle(box(-4, -13, 4, -9), radius=1.5 * K, fill=ICON)
        for i in range(3):
            line([(-5, -3 + i * 6), (5, -3 + i * 6)])
    elif n == 7:                                  # Files
        poly([(-13, -8), (-5, -8), (-2, -5), (13, -5), (13, 10), (-13, 10)], fill=False)
        line([(-13, -1), (13, -1)])
    elif n == 8:                                  # Clock
        ring(-12, -12, 12, 12)
        line([(0, 0), (0, -7)])
        line([(0, 0), (5, 3)])
    elif n == 9:                                  # PC screen
        rect(-13, -10, 13, 6)
        line([(0, 6), (0, 10)])
        line([(-6, 10), (6, 10)])
    elif n == 10:                                 # Set time
        rect(-12, -10, 12, 11)
        d.rectangle(box(-12, -10, 12, -5), fill=ICON)
        for yy in (1, 6):
            for xx in (-7, 0, 7):
                dot(xx, yy, 1.5)
    elif n == 11:                                 # ActiveSync
        bb = box(-10, -10, 10, 10)
        d.arc(bb, 20, 150, fill=ICON, width=w)
        d.arc(bb, 200, 330, fill=ICON, width=w)
        arrow_head(10, 150)
        arrow_head(10, 330)
    elif n == 12:                                 # Taskbar
        rect(-13, -10, 13, 10)
        d.rectangle(box(-13, 5, 13, 10), fill=ICON)
    elif n == 13:                                 # Desktop
        poly([(-12, 0), (0, -11), (12, 0)], fill=False)
        rect(-8, 0, 8, 10, 1)
        rect(-2, 3.5, 2, 10, 0.5)
    elif n == 14:                                 # Buttons
        rect(-13, -8, 13, 8)
        rect(-9, -4, 3, 4, 1)
        ring(6, -4.5, 10, -0.5)
        ring(6, 0.5, 10, 4.5)
    elif n == 15:                                 # Themes
        for (xx, yy) in ((-5, 3), (5, 3), (0, -5)):
            ring(xx - 6.5, yy - 6.5, xx + 6.5, yy + 6.5)
    elif n == 16:                                 # Suspend
        d.arc(box(-9, -8, 9, 10), 305, 235, fill=ICON, width=w)
        line([(0, -12), (0, 0)])
    elif n == 17:                                 # Restart
        d.arc(box(-10, -10, 10, 10), 20, 320, fill=ICON, width=w)
        arrow_head(10, 320)


def tile(im, slot, n):
    c, r = slot % 4, slot // 4
    x, y = GX0 + c * (TW + GAP), GY0 + r * (TH + GAP)
    plate(im, x, y, TW, TH, 8, TILE_T, TILE_B, TILE_O)
    icon(im, x + TW / 2.0, y + 19, n)


def finish(im):
    return im.resize((PW, PH), Image.LANCZOS)


def build(out_dir):
    home = new_panel()
    band(home, 0, 30, 29)                          # top bar (the link light, title and PC text are drawn live)
    band(home, 218, 240, 218)                      # footer
    plate(home, 6, 36, 308, 85, 10, CARD_T, CARD_B, CARD_O)           # clock + weather card
    for x in (6, 110, 214):                                          # battery / SD card / memory
        plate(home, x, 127, 98, 85, 10, CARD_T, CARD_B, CARD_O)

    wall = new_panel((92, 100, 116), (62, 68, 84))                    # calm wallpaper: the clock and ring go on top

    t1 = new_panel()
    band(t1, 0, 30, 29)
    band(t1, 218, 240, 218)
    for i in range(12):
        tile(t1, i, i)

    t2 = new_panel()
    band(t2, 0, 30, 29)
    band(t2, 218, 240, 218)
    for i in range(6):                              # slots 6-11 of this screen stay empty (reserved)
        tile(t2, i, 12 + i)

    board = Image.new('RGB', (CW, CH), (CANVAS, CANVAS, CANVAS))
    for key, im in (('home', home), ('wall', wall), ('t1', t1), ('t2', t2)):
        board.paste(finish(im), PANELS[key])
    os.makedirs(out_dir, exist_ok=True)
    board.save(os.path.join(out_dir, NAME + '.png'))
    with open(os.path.join(out_dir, NAME + '.txt'), 'w') as f:
        f.write('# the launcher draws the link light, arrows, page dots, Home icons and bars itself\n')
        f.write('chrome=live\ntext=F4F6FA\naccent=F0C45C\ndate=D8DCE4\n')
    return os.path.join(out_dir, NAME + '.png')


if __name__ == '__main__':
    if len(sys.argv) < 2:
        print(__doc__)
    else:
        print('wrote', build(sys.argv[1]))
