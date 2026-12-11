#!/usr/bin/env python3
"""
build_assets.py - Dual-Set Sprite Sheet Slicer & RGB565 C-Header Exporter
for Mitac Mio C710 DigiWalker (320x240 RGB565, ARM920T, 0xF81F chroma key).

Implements:
- Approved high-detail target sprite dimensions:
    SPR_FLOOR   : 48x32 (8 sprites: _1=0..3, _2=4..7; pure floor-plane diamond extraction)
    SPR_KITCHEN : 38x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_BATH    : 38x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_BED     : 46x46 (18 sprites: _1=0..8, _2=9..17)
    SPR_LIVING  : 42x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_SIM     : 32x48 (18 sprites: _1=0..8, _2=9..17; aspect-preserving bottom-aligned)
    SPR_UI      : 24x24 (18 sprites: _1=0..8, _2=9..17)
- Border-anchored flood-fill chroma keying (#00FF00 + JPEG green-halo tolerance)
  so interior warm skin tones, wood grain, foliage, and cloth are never punched out.
- Boundary-only fringe erosion and localized edge de-spilling (never global interior
  color muting or 0xF01F magenta shifts).
- Opaque-only RGB bleed dilation prior to downsampling so interpolation never pulls
  keyed/background colors into sprite edges.
- Safe RGB565 packing with 0xF81F transparency key avoidance (remapping collisions
  to 0xF81E) and automatic .png / .jpg / .jpeg sheet resolution.
"""

import argparse
from collections import deque
import io
import math
import os
import sys
from PIL import Image

DEFAULT_ASSET_DIR = "assets"
DEFAULT_OUT_HEADER = "game_assets.h"
TRANS_KEY_565 = 0xF81F  # Pure magenta chroma key in RGB565
TRANS_SAFE_565 = 0xF81E  # 1-LSB blue nudge to avoid colliding with 0xF81F

# (base_name, prefix, rows, cols, target_w, target_h, per_sheet_count, fit_mode)
# fit_mode:
#   "floor_diamond" -> samples strictly inside the walkable floor diamond of isometric room cells
#   "bottom_fit"    -> crops foreground bbox, preserves aspect ratio, centers X, aligns base/feet to bottom
#   "center_fit"    -> crops foreground bbox, preserves aspect ratio, centers X and Y
SHEETS = [
    ("sheet_rooms_floors", "SPR_FLOOR",   2, 2, 48, 32, 4, "floor_diamond"),
    ("sheet_kitchen",      "SPR_KITCHEN", 3, 3, 38, 42, 9, "bottom_fit"),
    ("sheet_bathroom",     "SPR_BATH",    3, 3, 38, 42, 9, "bottom_fit"),
    ("sheet_bedroom",      "SPR_BED",     3, 3, 46, 46, 9, "bottom_fit"),
    ("sheet_living_study", "SPR_LIVING",  3, 3, 42, 42, 9, "bottom_fit"),
    ("sheet_sims_outfits", "SPR_SIM",     3, 3, 32, 48, 9, "bottom_fit"),
    ("sheet_ui_moods",     "SPR_UI",      3, 3, 24, 24, 9, "center_fit"),
]


def clamp_u8(v):
    """Clamp an integer or float to [0, 255]."""
    iv = int(round(v))
    if iv < 0:
        return 0
    if iv > 255:
        return 255
    return iv


def rgb_to_565(r, g, b):
    """Pack 8-bit R, G, B into native 16-bit RGB565 without colliding with 0xF81F."""
    r5 = (clamp_u8(r) >> 3) & 0x1F
    g6 = (clamp_u8(g) >> 2) & 0x3F
    b5 = (clamp_u8(b) >> 3) & 0x1F
    val = (r5 << 11) | (g6 << 5) | b5
    if val == TRANS_KEY_565:
        return TRANS_SAFE_565
    return val


def is_bg_key_candidate(r, g, b, a):
    """
    Determine whether a pixel is part of the outer chroma-key green screen or
    JPEG-compressed green background/halo connected to the cell border.
    """
    if a < 64:
        return True
    # Pure/near-pure chroma green or strong green-dominant background/halo
    max_rb = r if r >= b else b
    if g >= 110 and (g - max_rb) >= 48 and r <= 165 and b <= 165:
        return True
    # Catch darker green-screen fringe pixels around #00FF00 after JPEG compression
    if g >= 64 and (g - max_rb) >= 38 and r <= 120 and b <= 120:
        return True
    return False


def is_border_chroma_magenta(r, g, b):
    """Detect pure magenta key-bleed pixels on sheet borders."""
    return r >= 220 and b >= 220 and g <= 40


def estimate_key_seed_rgb(src_px, w, h):
    """
    Estimate the dominant green-screen background RGB from border pixels so
    flood-fill can track JPEG-shifted green backgrounds accurately.
    """
    sr = sg = sb = cnt = 0
    for x in range(w):
        for y in (0, h - 1):
            r, g, b, a = src_px[x, y]
            if a >= 64 and g > r + 24 and g > b + 24:
                sr += r
                sg += g
                sb += b
                cnt += 1
    for y in range(h):
        for x in (0, w - 1):
            r, g, b, a = src_px[x, y]
            if a >= 64 and g > r + 24 and g > b + 24:
                sr += r
                sg += g
                sb += b
                cnt += 1
    if cnt == 0:
        return (0.0, 255.0, 0.0)
    return (sr / cnt, sg / cnt, sb / cnt)


def is_similar_to_bg(r, g, b, a, seed_r, seed_g, seed_b):
    """
    Check if a pixel connected to the outer border belongs to the green-screen
    background or its immediate compression halo.
    """
    if a < 64:
        return True
    if is_border_chroma_magenta(r, g, b):
        return True
    if not is_bg_key_candidate(r, g, b, a):
        return False

    dr = abs(float(r) - seed_r)
    dg = abs(float(g) - seed_g)
    db = abs(float(b) - seed_b)
    # Allow generous green variation while keeping tight bounds on red/blue
    max_rb = r if r >= b else b
    if (dr + db) <= 210.0 and dg <= 195.0 and (g - max_rb) >= 36:
        return True
    return False


def despill_boundary_pixel(r, g, b):
    """
    Remove green spill strictly on sprite boundary pixels adjacent to keyed background
    without altering warm skin, wood, or cloth colors across interior pixels.
    """
    max_rb = r if r >= b else b
    if g > max_rb:
        # Cap green slightly above max(R, B) so green rim bleed is neutralized
        # while retaining natural color warmth.
        clean_g = max_rb + min(10, (g - max_rb) // 4)
        return r, clean_g, b
    return r, g, b


def key_and_clean_crop(crop_rgba):
    """
    1. Flood-fill from crop borders to key #00FF00 background & halo without
       touching enclosed interior features.
    2. Erode 1px outer green-fringe pixels on high-res crops and de-spill
       surviving boundary pixels touching keyed background.
    3. Dilate opaque foreground RGB into keyed neighbors (keeping alpha=0)
       so resizing never samples background green/black into sprite edges.
    """
    w, h = crop_rgba.size
    if w <= 0 or h <= 0:
        return Image.new("RGBA", (1, 1), (0, 0, 0, 0))

    src = crop_rgba.load()
    seed_r, seed_g, seed_b = estimate_key_seed_rgb(src, w, h)

    bg_mask = [[False] * w for _ in range(h)]
    q = deque()

    def try_seed(x, y):
        if 0 <= x < w and 0 <= y < h and not bg_mask[y][x]:
            r, g, b, a = src[x, y]
            if is_similar_to_bg(r, g, b, a, seed_r, seed_g, seed_b):
                bg_mask[y][x] = True
                q.append((x, y))

    for x in range(w):
        try_seed(x, 0)
        try_seed(x, h - 1)
    for y in range(h):
        try_seed(0, y)
        try_seed(w - 1, y)

    while q:
        x, y = q.popleft()
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < w and 0 <= ny < h and not bg_mask[ny][nx]:
                r, g, b, a = src[nx, ny]
                if is_similar_to_bg(r, g, b, a, seed_r, seed_g, seed_b):
                    bg_mask[ny][nx] = True
                    q.append((nx, ny))

    alpha = [[0] * w for _ in range(h)]
    rgb = [[(0, 0, 0)] * w for _ in range(h)]

    for y in range(h):
        for x in range(w):
            r, g, b, a = src[x, y]
            if bg_mask[y][x] or a < 128:
                alpha[y][x] = 0
                rgb[y][x] = (0, 0, 0)
            else:
                alpha[y][x] = 255
                rgb[y][x] = (r, g, b)

    # Boundary-only fringe cleanup on high-resolution crops (>= 64px)
    if w >= 64 and h >= 64:
        eroded = [row[:] for row in alpha]
        cleaned_rgb = [row[:] for row in rgb]
        for y in range(1, h - 1):
            for x in range(1, w - 1):
                if alpha[y][x] == 0:
                    continue
                touches_bg = (
                    alpha[y - 1][x] == 0
                    or alpha[y + 1][x] == 0
                    or alpha[y][x - 1] == 0
                    or alpha[y][x + 1] == 0
                )
                if touches_bg:
                    r, g, b = rgb[y][x]
                    max_rb = r if r >= b else b
                    # Strip heavy green-keyed edge fringe; de-spill milder edge rim
                    if g >= 120 and (g - max_rb) >= 42:
                        eroded[y][x] = 0
                    else:
                        cleaned_rgb[y][x] = despill_boundary_pixel(r, g, b)
        alpha = eroded
        rgb = cleaned_rgb

    # Dilate opaque foreground RGB into transparent pixels (alpha stays 0)
    # so downsampling never blends background colors into sprite silhouettes.
    has_opaque = [[a > 0 for a in row] for row in alpha]
    cur_rgb = [row[:] for row in rgb]
    for _ in range(3):
        next_has = [row[:] for row in has_opaque]
        next_rgb = [row[:] for row in cur_rgb]
        for y in range(h):
            y0 = 0 if y == 0 else y - 1
            y1 = h - 1 if y == h - 1 else y + 1
            for x in range(w):
                if has_opaque[y][x]:
                    continue
                x0 = 0 if x == 0 else x - 1
                x1 = w - 1 if x == w - 1 else x + 1
                sr = sg = sb = cnt = 0
                for ny in range(y0, y1 + 1):
                    for nx in range(x0, x1 + 1):
                        if has_opaque[ny][nx]:
                            pr, pg, pb = cur_rgb[ny][nx]
                            sr += pr
                            sg += pg
                            sb += pb
                            cnt += 1
                if cnt > 0:
                    next_rgb[y][x] = (sr // cnt, sg // cnt, sb // cnt)
                    next_has[y][x] = True
        has_opaque = next_has
        cur_rgb = next_rgb

    out = Image.new("RGBA", (w, h))
    dst = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b = cur_rgb[y][x]
            dst[x, y] = (r, g, b, alpha[y][x])
    return out


def find_opaque_bbox(img_rgba):
    """Return (left, top, right, bottom) of opaque pixels, or full rect if empty."""
    w, h = img_rgba.size
    px = img_rgba.load()
    min_x, min_y = w, h
    max_x, max_y = -1, -1

    for y in range(h):
        for x in range(w):
            if px[x, y][3] >= 128:
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_y:
                    min_y = y
                if y > max_y:
                    max_y = y

    if max_x < min_x or max_y < min_y:
        return (0, 0, w, h)

    pad = 1
    return (
        max(0, min_x - pad),
        max(0, min_y - pad),
        min(w, max_x + 1 + pad),
        min(h, max_y + 1 + pad),
    )


def extract_floor_diamond(clean_rgba, tw, th):
    """
    Sample strictly inside the isometric floor diamond of a room diorama cell,
    avoiding vertical cutaway walls, baseboards, and outer slab edges, and
    render a clean tw x th isometric diamond tile.
    """
    bbox = find_opaque_bbox(clean_rgba)
    sub = clean_rgba.crop(bbox)
    sw, sh = sub.size
    px = sub.load()

    # In a 2:1 isometric room diorama cell, the back walls occupy the upper ~55%
    # and the lower slab edge sits near the bottom ~10%. The walkable floor
    # diamond lies centrally around y in [0.56*sh .. 0.84*sh] and x in [0.26*sw .. 0.74*sw].
    fx0 = max(0, min(sw - 2, int(sw * 0.26)))
    fx1 = max(fx0 + 2, min(sw, int(sw * 0.74)))
    fy0 = max(0, min(sh - 2, int(sh * 0.56)))
    fy1 = max(fy0 + 2, min(sh, int(sh * 0.84)))

    floor_patch = sub.crop((fx0, fy0, fx1, fy1))
    resample = (
        Image.Resampling.BOX
        if (floor_patch.width >= tw * 2 and floor_patch.height >= th * 2)
        else Image.Resampling.BILINEAR
    )
    scaled = floor_patch.resize((tw, th), resample)
    spx = scaled.load()

    # Compute average valid floor RGB from the interior patch as a clean fallback
    sr = sg = sb = cnt = 0
    for y in range(fy0, fy1):
        for x in range(fx0, fx1):
            r, g, b, a = px[x, y]
            if a >= 192:
                sr += r
                sg += g
                sb += b
                cnt += 1
    if cnt == 0:
        for y in range(sh):
            for x in range(sw):
                r, g, b, a = px[x, y]
                if a >= 192:
                    sr += r
                    sg += g
                    sb += b
                    cnt += 1
    avg_rgb = (sr // cnt, sg // cnt, sb // cnt) if cnt > 0 else (172, 134, 94)

    canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    cpx = canvas.load()
    cx = (tw - 1) * 0.5
    cy = (th - 1) * 0.5
    rx = max(1.0, tw * 0.5)
    ry = max(1.0, th * 0.5)

    for y in range(th):
        ny = abs(y - cy) / ry
        for x in range(tw):
            nx = abs(x - cx) / rx
            if nx + ny <= 1.0:
                r, g, b, a = spx[x, y]
                if a >= 192:
                    cpx[x, y] = (r, g, b, 255)
                else:
                    grain = ((x * 5 + y * 11) % 7) - 3
                    cpx[x, y] = (
                        clamp_u8(avg_rgb[0] + grain),
                        clamp_u8(avg_rgb[1] + grain),
                        clamp_u8(avg_rgb[2] + grain),
                        255,
                    )
    return canvas


def fit_sprite_preserve_aspect(clean_rgba, tw, th, align_bottom=True):
    """
    Crop to tight foreground bounding box, scale uniformly preserving aspect ratio,
    center horizontally, and align either bottom (feet/furniture base) or vertical center.
    """
    bbox = find_opaque_bbox(clean_rgba)
    sub = clean_rgba.crop(bbox)
    sw, sh = sub.size
    if sw <= 0 or sh <= 0:
        return Image.new("RGBA", (tw, th), (0, 0, 0, 0))

    scale = min(float(tw) / float(sw), float(th) / float(sh))
    new_w = max(1, min(tw, int(round(sw * scale))))
    new_h = max(1, min(th, int(round(sh * scale))))

    resample = (
        Image.Resampling.BOX
        if (sw >= new_w * 2 and sh >= new_h * 2)
        else Image.Resampling.BILINEAR
    )
    resized = sub.resize((new_w, new_h), resample)

    canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    paste_x = (tw - new_w) // 2
    paste_y = (th - new_h) if align_bottom else ((th - new_h) // 2)
    canvas.paste(resized, (paste_x, paste_y))
    return canvas


def pack_rgba_to_565(img_rgba):
    """Convert opaque pixels (alpha >= 192) to RGB565 and transparent pixels to 0xF81F."""
    w, h = img_rgba.size
    px = img_rgba.load()
    out = [TRANS_KEY_565] * (w * h)

    for y in range(h):
        row_offset = y * w
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 192:
                out[row_offset + x] = TRANS_KEY_565
            else:
                out[row_offset + x] = rgb_to_565(r, g, b)

    return out


def gen_fallback_sprite(prefix, global_idx, w, h):
    """Generate clean 3D-shaded RGB565 fallback sprites if a sheet file is absent."""
    data = [TRANS_KEY_565] * (w * h)
    cx = w // 2
    cy = h // 2
    variant = global_idx // 9
    idx = global_idx % 9

    if prefix == "SPR_UI":
        palettes = [
            (46, 224, 78),   # 0: Happy Plumbob
            (38, 208, 200),  # 1: Inspired Plumbob
            (150, 235, 52),  # 2: Energized Plumbob
            (240, 148, 36),  # 3: Uncomfortable Plumbob
            (232, 52, 58),   # 4: Tense Plumbob
            (225, 232, 242), # 5: Eat Icon
            (110, 165, 245), # 6: Sleep / Shower Icon
            (250, 210, 65),  # 7: Relax / Fun Icon
            (72, 185, 245),  # 8: Social Icon
        ]
        if global_idx >= 9:
            skin_tones = [
                (238, 188, 152), (238, 188, 152), (238, 188, 152),
                (244, 204, 174), (244, 204, 174), (244, 204, 174),
                (246, 210, 184),
                (242, 198, 170),
                (120, 175, 235),
            ]
            hair_tones = [
                (44, 30, 22), (44, 30, 22), (44, 30, 22),
                (226, 194, 108), (226, 194, 108), (226, 194, 108),
                (198, 156, 82),
                (142, 68, 38),
                (64, 118, 188),
            ]
            p_i = min(global_idx - 9, len(skin_tones) - 1)
            sk = skin_tones[p_i]
            hr = hair_tones[p_i]
            for y in range(2, h - 2):
                for x in range(2, w - 2):
                    dx = (x - cx) / max(1.0, (w * 0.34))
                    dy = (y - (h * 0.46)) / max(1.0, (h * 0.36))
                    if y > int(h * 0.74) and abs(dx) < 1.15:
                        data[y * w + x] = rgb_to_565(46, 86, 148)
                    elif dx * dx + dy * dy <= 1.0:
                        col = hr if y < int(h * 0.34) else sk
                        shade = 1.10 - 0.20 * dx
                        data[y * w + x] = rgb_to_565(
                            clamp_u8(col[0] * shade),
                            clamp_u8(col[1] * shade),
                            clamp_u8(col[2] * shade),
                        )
            return data

        br, bg, bb = palettes[idx % len(palettes)]
        for y in range(h):
            dy = abs(y - cy)
            if idx < 5:
                hw = max(0, int((cx - 2) * (1.0 - dy / max(1, cy - 1))))
            else:
                rad_sq = max(0, (cx - 2) ** 2 - (y - cy) ** 2)
                hw = int(math.sqrt(rad_sq))
            for x in range(max(0, cx - hw), min(w, cx + hw + 1)):
                shade = 1.16 if x < cx else 0.78
                if y > cy:
                    shade *= 0.86
                data[y * w + x] = rgb_to_565(
                    clamp_u8(br * shade),
                    clamp_u8(bg * shade),
                    clamp_u8(bb * shade),
                )
        return data

    if prefix == "SPR_FLOOR":
        v = global_idx // 4
        f_idx = global_idx % 4
        colors = [
            (184, 142, 98)  if v == 0 else (154, 112, 74),
            (214, 198, 174) if v == 0 else (188, 172, 148),
            (126, 138, 158) if v == 0 else (98, 112, 134),
            (204, 218, 232) if v == 0 else (176, 194, 212),
        ]
        br, bg, bb = colors[f_idx]
        for y in range(h):
            ny = abs(y - cy) / max(1.0, float(cy))
            hw = int(cx * (1.0 - ny))
            for x in range(max(0, cx - hw), min(w, cx + hw)):
                grain = ((x * 7 + y * 13 + global_idx * 19) % 13) - 6
                data[y * w + x] = rgb_to_565(
                    clamp_u8(br + grain),
                    clamp_u8(bg + grain),
                    clamp_u8(bb + grain),
                )
        return data

    if prefix == "SPR_SIM":
        is_second_guy = idx >= 5
        if variant == 0:
            skin = (242, 202, 172) if is_second_guy else (234, 184, 146)
            hair = (224, 188, 96) if is_second_guy else (46, 32, 22)
        else:
            skin = (238, 194, 164) if is_second_guy else (244, 206, 178)
            hair = (146, 72, 40) if is_second_guy else (196, 154, 82)

        fit_id = idx % 5
        outfits = [
            ((42, 114, 204), (36, 54, 92)),
            ((30, 36, 48),   (24, 28, 38)),
            (skin,           (44, 72, 124)),
            ((40, 148, 98),  (30, 38, 48)),
            (skin,           (32, 124, 196)),
        ]
        top_c, bot_c = outfits[fit_id]

        head_end = int(h * 0.24)
        torso_end = int(h * 0.58)
        knee_y = int(h * 0.76)

        for y in range(2, h):
            for x in range(2, w - 2):
                dx = (x - cx) / max(1.0, (w * 0.34))
                if y < head_end:
                    dy = (y - (head_end * 0.56)) / max(1.0, (head_end * 0.44))
                    if dx * dx + dy * dy <= 1.0:
                        col = hair if y < int(head_end * 0.42) else skin
                        shade = 1.14 - 0.22 * dx
                        data[y * w + x] = rgb_to_565(
                            clamp_u8(col[0] * shade),
                            clamp_u8(col[1] * shade),
                            clamp_u8(col[2] * shade),
                        )
                elif y < torso_end:
                    ty = (y - head_end) / max(1.0, float(torso_end - head_end))
                    hw = 1.12 - ty * 0.34
                    if abs(dx) <= hw:
                        shade = 1.16 - 0.28 * dx
                        data[y * w + x] = rgb_to_565(
                            clamp_u8(top_c[0] * shade),
                            clamp_u8(top_c[1] * shade),
                            clamp_u8(top_c[2] * shade),
                        )
                else:
                    leg_c = skin if (fit_id in (2, 4) and y > knee_y) else bot_c
                    if 0.10 <= abs(dx) <= 0.74:
                        shade = 1.10 - 0.22 * dx
                        data[y * w + x] = rgb_to_565(
                            clamp_u8(leg_c[0] * shade),
                            clamp_u8(leg_c[1] * shade),
                            clamp_u8(leg_c[2] * shade),
                        )
        return data

    base_pal = [
        (206, 214, 224), (178, 132, 88), (104, 144, 192),
        (224, 216, 198), (84, 158, 128), (128, 138, 156),
        (192, 162, 98),  (114, 124, 138), (76, 140, 104),
    ]
    br, bg, bb = base_pal[(idx + len(prefix)) % len(base_pal)]
    if variant == 1:
        br = clamp_u8(br * 0.85 + 32)
        bg = clamp_u8(bg * 0.85 + 24)

    top_y = h // 3
    for y in range(max(2, top_y - 6), h):
        if y < top_y:
            hw = int((cx - 3) * (1.0 - abs(y - (top_y - 3)) / 4.0))
            shade = 1.16
        else:
            hw = cx - 4
            shade = 1.0
        for x in range(max(0, cx - hw), min(w, cx + hw)):
            s = shade * (0.96 if x < cx else 0.74)
            data[y * w + x] = rgb_to_565(
                clamp_u8(br * s),
                clamp_u8(bg * s),
                clamp_u8(bb * s),
            )
    return data


def find_sheet_file(asset_dir, stem):
    """Find an existing image file for stem checking .png first, then .jpg / .jpeg."""
    for ext in (".png", ".jpg", ".jpeg"):
        candidate = os.path.join(asset_dir, f"{stem}{ext}")
        if os.path.isfile(candidate):
            return candidate
    return None


def resolve_sheet_paths(asset_dir, base_name):
    """Resolve [set1_path, set2_path] supporting _1/_2 or single shared sheet."""
    s1 = find_sheet_file(asset_dir, f"{base_name}_1")
    if s1 is None:
        s1 = find_sheet_file(asset_dir, base_name)

    s2 = find_sheet_file(asset_dir, f"{base_name}_2")
    if s2 is None:
        s2 = s1
    return [s1, s2]


def parse_args():
    parser = argparse.ArgumentParser(description="Build RGB565 sprite header for Mio C710.")
    parser.add_argument("--asset-dir", default=DEFAULT_ASSET_DIR, help="Directory containing sprite sheets")
    parser.add_argument("--out", default=DEFAULT_OUT_HEADER, help="Output C header path")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if any PNG/JPG sheet is missing instead of generating fallback sprites",
    )
    return parser.parse_args()


def main():
    args = parse_args()
    buf = io.StringIO()

    buf.write("/* Auto-generated by build_assets.py - Dual-Set Native RGB565 Sprite Atlas */\n")
    buf.write("#ifndef GAME_ASSETS_H\n")
    buf.write("#define GAME_ASSETS_H\n\n")
    buf.write("#include <stdint.h>\n\n")
    buf.write(f"#define ASSET_TRANSPARENT_565 0x{TRANS_KEY_565:04X}u\n\n")

    total_bytes = 0
    missing_sheets = []
    expected_total_sprites = 0

    for base_name, prefix, rows, cols, tw, th, per_sheet, fit_mode in SHEETS:
        if rows * cols != per_sheet:
            raise ValueError(
                f"Sheet {base_name} grid {rows}x{cols} != per_sheet {per_sheet}"
            )

        paths = resolve_sheet_paths(args.asset_dir, base_name)
        total_count = per_sheet * 2
        expected_total_sprites += total_count
        loaded_sets = sum(1 for p in paths if p is not None)
        if loaded_sets < 2:
            missing_sheets.append(base_name)

        sheet_bytes = total_count * tw * th * 2
        total_bytes += sheet_bytes
        print(
            f"[build_assets] {prefix:11s}: {loaded_sets}/2 sets loaded "
            f"({total_count:2d} sprites @ {tw}x{th}, {sheet_bytes / 1024:6.2f} KB, mode={fit_mode})"
        )

        buf.write(f"#define {prefix}_W {tw}\n")
        buf.write(f"#define {prefix}_H {th}\n")
        buf.write(f"#define {prefix}_PER_SET {per_sheet}\n")
        buf.write(f"#define {prefix}_COUNT {total_count}\n")
        buf.write(f"static const uint16_t {prefix}_DATA[{total_count}][{tw * th}] = {{\n")

        emitted_for_sheet = 0
        for set_idx in range(2):
            sheet_path = paths[set_idx]
            sheet_img = Image.open(sheet_path).convert("RGBA") if sheet_path else None
            for local_idx in range(per_sheet):
                global_idx = set_idx * per_sheet + local_idx
                if global_idx != emitted_for_sheet:
                    raise RuntimeError(
                        f"Index mismatch in {prefix}: expected {emitted_for_sheet}, got {global_idx}"
                    )
                r = local_idx // cols
                c = local_idx % cols
                if sheet_img is not None:
                    sw, sh = sheet_img.size
                    cw = max(1, sw // cols)
                    ch = max(1, sh // rows)
                    # Trim a tiny margin per cell to avoid grid-divider pixel bleed
                    pad_x = max(1, cw // 80)
                    pad_y = max(1, ch // 80)
                    left = min(sw - 1, c * cw + pad_x)
                    top = min(sh - 1, r * ch + pad_y)
                    right = max(left + 1, min(sw, (c + 1) * cw - pad_x))
                    bottom = max(top + 1, min(sh, (r + 1) * ch - pad_y))
                    raw_crop = sheet_img.crop((left, top, right, bottom))

                    clean_crop = key_and_clean_crop(raw_crop)
                    if fit_mode == "floor_diamond":
                        fitted = extract_floor_diamond(clean_crop, tw, th)
                    elif fit_mode == "bottom_fit":
                        fitted = fit_sprite_preserve_aspect(clean_crop, tw, th, align_bottom=True)
                    else:
                        fitted = fit_sprite_preserve_aspect(clean_crop, tw, th, align_bottom=False)

                    pixels = pack_rgba_to_565(fitted)
                else:
                    pixels = gen_fallback_sprite(prefix, global_idx, tw, th)

                if len(pixels) != tw * th:
                    raise RuntimeError(
                        f"Pixel count mismatch for {prefix}[{global_idx}]: {len(pixels)} != {tw * th}"
                    )

                hex_line = ",".join(f"0x{p:04X}" for p in pixels)
                buf.write(f"    {{ {hex_line} }},\n")
                emitted_for_sheet += 1

        if emitted_for_sheet != total_count:
            raise RuntimeError(
                f"Incomplete sprite count for {prefix}: {emitted_for_sheet} != {total_count}"
            )
        buf.write("};\n\n")

    buf.write("#endif /* GAME_ASSETS_H */\n")

    if args.strict and missing_sheets:
        print(
            f"[build_assets] ERROR: Missing sheets in strict mode: {', '.join(missing_sheets)}",
            file=sys.stderr,
        )
        return 1

    with open(args.out, "w", encoding="utf-8") as f:
        f.write(buf.getvalue())

    print(
        f"[build_assets] Wrote {args.out} ({expected_total_sprites} sprites, "
        f"{total_bytes:,} bytes / {total_bytes / 1024:.2f} KB)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())