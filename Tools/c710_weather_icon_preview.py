#!/usr/bin/env python3
"""Renders ONE sample weather icon (partly cloudy, day) the way the C710 could show it: a picture made on the PC
(glossy layers, 8x supersampling), shrunk to 56 px and reduced to the device's 16-bit colour (RGB555).
Run:  python c710_weather_icon_preview.py out.png      (needs Pillow, numpy)"""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
N = 448                                    # 8x of 56 px

def blur(im, r): return im.filter(ImageFilter.GaussianBlur(r))
def disc_mask(cx, cy, r):
    m = Image.new('L', (N, N), 0); ImageDraw.Draw(m).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255); return m
def radial(cx, cy, r, stops):
    yy, xx = np.mgrid[0:N, 0:N]; d = np.clip(np.hypot(xx - cx, yy - cy) / r, 0, 1)
    out = np.zeros((N, N, 3))
    for c in range(3): out[..., c] = np.interp(d, [s[0] for s in stops], [s[1][c] for s in stops])
    return Image.fromarray(out.astype(np.uint8))
def layer(rgb_img, mask, alpha=1.0):
    a = mask.point(lambda v: int(v * alpha)); im = rgb_img.convert('RGBA'); im.putalpha(a); return im
def solid(c): return Image.new('RGB', (N, N), c)

def render():
    cv = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    sx, sy, sr = 0.36 * N, 0.36 * N, 0.20 * N
    # sun: glow, rays, disc, shine
    cv = Image.alpha_composite(cv, layer(solid((255, 196, 60)), blur(disc_mask(sx, sy, sr * 1.7), 26), 0.60))
    rays = Image.new('L', (N, N), 0); d = ImageDraw.Draw(rays)
    for k in range(12):
        a = k * np.pi / 6; x0, y0 = sx + np.cos(a) * sr * 1.22, sy + np.sin(a) * sr * 1.22
        x1, y1 = sx + np.cos(a) * sr * 1.62, sy + np.sin(a) * sr * 1.62
        d.line([x0, y0, x1, y1], fill=255, width=int(N * 0.034))
    cv = Image.alpha_composite(cv, layer(solid((255, 188, 40)), blur(rays, 2.2), 0.95))
    sun = radial(sx - sr * 0.25, sy - sr * 0.3, sr * 1.45, [(0, (255, 250, 190)), (0.45, (255, 214, 70)), (1, (255, 148, 18))])
    cv = Image.alpha_composite(cv, layer(sun, blur(disc_mask(sx, sy, sr), 1.2)))
    sh = Image.new('L', (N, N), 0); ImageDraw.Draw(sh).ellipse([sx - sr * 0.62, sy - sr * 0.78, sx - sr * 0.05, sy - sr * 0.30], fill=255)
    cv = Image.alpha_composite(cv, layer(solid((255, 255, 255)), blur(sh, 7), 0.55))
    # cloud
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    for (cx, cy, r) in ((0.36, 0.64, 0.14), (0.54, 0.55, 0.19), (0.72, 0.65, 0.13)):
        d.ellipse([(cx - r) * N, (cy - r) * N, (cx + r) * N, (cy + r) * N], fill=255)
    d.rounded_rectangle([0.22 * N, 0.62 * N, 0.85 * N, 0.80 * N], radius=int(0.09 * N), fill=255)
    cm = blur(m, 1.4)
    cv = Image.alpha_composite(cv, layer(solid((40, 60, 100)), blur(Image.eval(m, lambda v: v).transform((N, N), Image.AFFINE, (1, 0, 0, 0, 1, -0.035 * N)), 9), 0.40))
    yy = np.mgrid[0:N, 0:N][0].astype(float) / N
    t = np.clip((yy - 0.36) / (0.80 - 0.36), 0, 1)
    body = np.zeros((N, N, 3))
    for c, (a, b) in enumerate(((255, 168), (255, 188), (255, 222))): body[..., c] = a + (b - a) * t ** 1.3
    cv = Image.alpha_composite(cv, layer(Image.fromarray(body.astype(np.uint8)), cm))
    hl = Image.new('L', (N, N), 0); ImageDraw.Draw(hl).ellipse([0.40 * N, 0.40 * N, 0.66 * N, 0.50 * N], fill=255)
    hl = Image.fromarray(np.minimum(np.asarray(blur(hl, 10)), np.asarray(cm)))
    cv = Image.alpha_composite(cv, layer(solid((255, 255, 255)), hl, 0.85))
    return cv

def to555(img):                            # what the device can show: 5 bits per colour
    a = np.asarray(img).astype(int); out = a.copy()
    for c in range(3): out[..., c] = ((a[..., c] >> 3) << 3) | (a[..., c] >> 5)
    return Image.fromarray(out.astype(np.uint8), 'RGBA')

def on(bg, icon, size):
    base = Image.new('RGBA', (size, size), bg + (255,)); base.alpha_composite(icon.resize((size, size), Image.LANCZOS)); return base

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'weather_icon_sample.png'
    big = render(); small = to555(big.resize((56, 56), Image.LANCZOS))
    bgs = [((120, 28, 44), 'red card'), ((30, 70, 52), 'green card'), ((86, 76, 92), 'grey glass'), ((18, 22, 40), 'night')]
    W = 20 + len(bgs) * 250
    sheet = Image.new('RGB', (W, 330), (24, 24, 28)); d = ImageDraw.Draw(sheet)
    try: f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 13)
    except Exception: f = ImageFont.load_default()
    for i, (bg, nm) in enumerate(bgs):
        x = 14 + i * 250
        sheet.paste(on(bg, big, 224).convert('RGB'), (x, 34))                    # 4x zoom of the 56 px icon
        sheet.paste(on(bg, small, 56).convert('RGB'), (x, 270))                   # real size on the device (RGB555)
        d.text((x, 10), nm + ' - zoom 4x', font=f, fill=(230, 230, 230)); d.text((x + 70, 290), '<- real size, 56 px', font=f, fill=(170, 170, 180))
    sheet.save(out); big.save(out.replace('.png', '_alpha_master.png')); print('saved', out)
