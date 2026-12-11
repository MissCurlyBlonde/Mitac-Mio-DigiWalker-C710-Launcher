#!/usr/bin/env python3
"""
build_assets.py - Scalable Dual/Multi-Set Sprite Sheet Slicer & RGB565 C-Header Exporter
for Mitac Mio C710 DigiWalker (320x240 RGB565, ARM920T / ARMv4T, 0xF81F chroma key).

===============================================================================
3-STEP FUTURE EXPANSION RECIPE (ROOMS, FURNITURE SETS & CHARACTERS)
===============================================================================
1. Drop new numbered sheet variants into assets/ using <base_name>_<N>.<ext>
   (e.g., sheet_rooms_floors_3.jpg, sheet_kitchen_3.jpg, sheet_sims_outfits_3.jpg)
   or register a brand-new sheet tuple in SHEETS below.
2. Re-run `python3 build_assets.py --asset-dir assets --out game_assets.h`.
   The exporter automatically discovers all <base>_1, <base>_2, ... <base>_N sets
   and emits <PREFIX>_SET_COUNT, <PREFIX>_PER_SET, and <PREFIX>_COUNT macros.
3. Add matching entries to the data-driven registry tables in C710_Gemini_Sims.c
   (RoomDef / PropCatalogDef / SimArchetypeDef); no slicer or renderer rewrites
   are required for additional sets.
===============================================================================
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
TRANS_KEY_565 = 0xF81F   # Pure magenta chroma key in RGB565
TRANS_SAFE_565 = 0xF813  # Distinct RGB565 value (11111 000000 10011) avoiding 0xF81F

# Sheet registry:
# (base_name, prefix, rows, cols, target_w, target_h, fit_mode)
# fit_mode:
#   "room_shell" -> preserves entire 3D isometric room diorama (walls, trim, floor)
#                   aspect-fitted onto a tw x th canvas with outer green keyed out
#   "bottom_fit" -> crops foreground bbox, preserves aspect ratio, centers X,
#                   aligns base/feet to bottom edge
#   "center_fit" -> crops foreground bbox, preserves aspect ratio, centers X and Y
SHEETS = [
    ("sheet_rooms_floors", "SPR_ROOM",    2, 2, 224, 168, "room_shell"),
    ("sheet_kitchen",      "SPR_KITCHEN", 3, 3,  38,  42, "bottom_fit"),
    ("sheet_bathroom",     "SPR_BATH",    3, 3,  38,  42, "bottom_fit"),
    ("sheet_bedroom",      "SPR_BED",     3, 3,  46,  46, "bottom_fit"),
    ("sheet_living_study", "SPR_LIVING",  3, 3,  42,  42, "bottom_fit"),
    ("sheet_sims_outfits", "SPR_SIM",     3, 3,  32,  48, "bottom_fit"),
    ("sheet_ui_moods",     "SPR_UI",      3, 3,  24,  24, "center_fit"),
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


def is_green_chroma_or_halo(r, g, b, a):
    """
    Detect outer #00FF00 green-screen pixels and JPEG compression green-dominant
    fringe/spill while keeping natural wood, warm skin, and foliage intact.
    """
    if a < 64:
        return True
    max_rb = r if r >= b else b
    # Bright/saturated chroma green or JPEG green-screen bleed
    if g >= 96 and (g - max_rb) >= 44 and r <= 175 and b <= 175:
        return True
    # Darker green-screen fringe pixels created by JPEG DCT ringing
    if g >= 52 and (g - max_rb) >= 34 and r <= 125 and b <= 125:
        return True
    return False


def is_border_chroma_magenta(r, g, b):
    """Detect pure magenta key-bleed pixels on sheet borders."""
    return r >= 220 and b >= 220 and g <= 40


def estimate_key_seed_rgb(src_px, w, h):
    """
    Estimate dominant green-screen background RGB from crop border pixels so
    flood-fill adapts cleanly across PNG or JPEG sheets.
    """
    sr = sg = sb = cnt = 0
    for x in range(w):
        for y in (0, h - 1):
            r, g, b, a = src_px[x, y]
            if a >= 64 and g > r + 20 and g > b + 20:
                sr += r
                sg += g
                sb += b
                cnt += 1
    for y in range(h):
        for x in (0, w - 1):
            r, g, b, a = src_px[x, y]
            if a >= 64 and g > r + 20 and g > b + 20:
                sr += r
                sg += g
                sb += b
                cnt += 1
    if cnt == 0:
        return (0.0, 255.0, 0.0)
    return (sr / cnt, sg / cnt, sb / cnt)


def is_similar_to_bg(r, g, b, a, seed_r, seed_g, seed_b):
    """Check whether a pixel connected to the border matches the chroma-key background."""
    if a < 64:
        return True
    if is_border_chroma_magenta(r, g, b):
        return True
    if not is_green_chroma_or_halo(r, g, b, a):
        return False

    dr = abs(float(r) - seed_r)
    dg = abs(float(g) - seed_g)
    db = abs(float(b) - seed_b)
    max_rb = r if r >= b else b
    if (dr + db) <= 230.0 and dg <= 210.0 and (g - max_rb) >= 32:
        return True
    return False


def despill_boundary_pixel(r, g, b):
    """
    Neutralize green spill strictly on boundary pixels touching keyed background
    without mutating interior skin, wood, or fabric tones.
    """
    max_rb = r if r >= b else b
    if g > max_rb:
        clean_g = max_rb + min(8, (g - max_rb) // 4)
        return r, clean_g, b
    return r, g, b


def clear_trapped_green_pockets(bg_mask, src_px, w, h, max_pocket_area=260):
    """
    Remove small enclosed chroma-green pockets (e.g., between arms/torso or
    furniture legs) that are surrounded by opaque pixels and not connected to
    the outer border, without touching large natural foliage or interior art.
    """
    visited = [[False] * w for _ in range(h)]
    for y in range(1, h - 1):
        for x in range(1, w - 1):
            if bg_mask[y][x] or visited[y][x]:
                continue
            r, g, b, a = src_px[x, y]
            max_rb = r if r >= b else b
            # Only consider bright chroma-green pockets
            if not (a >= 64 and g >= 165 and (g - max_rb) >= 85 and r <= 120 and b <= 120):
                continue

            comp = []
            touches_edge = False
            q = deque([(x, y)])
            visited[y][x] = True

            while q:
                cx, cy = q.popleft()
                comp.append((cx, cy))
                if cx == 0 or cy == 0 or cx == w - 1 or cy == h - 1:
                    touches_edge = True
                if len(comp) > max_pocket_area:
                    break
                for nx, ny in (
                    (cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1),
                    (cx - 1, cy - 1), (cx + 1, cy - 1), (cx - 1, cy + 1), (cx + 1, cy + 1),
                ):
                    if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx] and not bg_mask[ny][nx]:
                        nr, ng, nb, na = src_px[nx, ny]
                        nmax = nr if nr >= nb else nb
                        if na >= 64 and ng >= 140 and (ng - nmax) >= 70 and nr <= 135 and nb <= 135:
                            visited[ny][nx] = True
                            q.append((nx, ny))

            if not touches_edge and len(comp) <= max_pocket_area:
                for px, py in comp:
                    bg_mask[py][px] = True


def key_and_clean_crop(crop_rgba):
    """
    1. 8-way flood-fill from crop borders to key #00FF00 background & JPEG halo.
    2. Clear small enclosed chroma-green pockets inside silhouettes.
    3. Clean surviving boundary pixels touching transparency (de-spill / strip heavy green fringe).
    4. Dilate opaque foreground RGB into transparent neighbors (alpha=0) so downsampling
       never pulls background green into sprite silhouettes.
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
        for nx, ny in (
            (x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1),
            (x - 1, y - 1), (x + 1, y - 1), (x - 1, y + 1), (x + 1, y + 1),
        ):
            if 0 <= nx < w and 0 <= ny < h and not bg_mask[ny][nx]:
                r, g, b, a = src[nx, ny]
                if is_similar_to_bg(r, g, b, a, seed_r, seed_g, seed_b):
                    bg_mask[ny][nx] = True
                    q.append((nx, ny))

    clear_trapped_green_pockets(bg_mask, src, w, h)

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
                    if g >= 115 and (g - max_rb) >= 40 and r <= 165 and b <= 165:
                        eroded[y][x] = 0
                    else:
                        cleaned_rgb[y][x] = despill_boundary_pixel(r, g, b)
        alpha = eroded
        rgb = cleaned_rgb

    # Dilate opaque foreground RGB into transparent pixels (alpha stays 0)
    # so downsampling never blends keyed background colors into edges.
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


def fit_sprite_preserve_aspect(clean_rgba, tw, th, align_bottom=True):
    """
    Crop to tight foreground bounding box, scale uniformly preserving aspect ratio,
    center horizontally, and align either bottom (room shells / feet / furniture base)
    or vertical center.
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

    if prefix == "SPR_ROOM":
        r_idx = global_idx % 4
        set_idx = global_idx // 4
        wall_c = [
            (226, 224, 218), (228, 216, 194),
            (218, 206, 198), (64, 72, 84),
        ][r_idx]
        floor_c = [
            (184, 142, 98), (148, 108, 72),
            (196, 186, 174), (218, 224, 232),
        ][r_idx]
        if set_idx > 0:
            wall_c = (clamp_u8(wall_c[0] * 0.9), clamp_u8(wall_c[1] * 0.92), clamp_u8(wall_c[2] * 0.95))
        for y in range(8, h - 8):
            for x in range(12, w - 12):
                dx = abs(x - cx) / max(1.0, float(w) * 0.44)
                dy = (y - (h * 0.56)) / max(1.0, float(h) * 0.36)
                if dy < 0.0 and (dx + abs(dy)) <= 1.0:
                    col = wall_c if x < cx else (clamp_u8(wall_c[0] * 0.88), clamp_u8(wall_c[1] * 0.88), clamp_u8(wall_c[2] * 0.88))
                    data[y * w + x] = rgb_to_565(col[0], col[1], col[2])
                elif dy >= 0.0 and (dx + dy) <= 1.0:
                    grain = ((x * 5 + y * 9 + global_idx * 17) % 9) - 4
                    data[y * w + x] = rgb_to_565(
                        clamp_u8(floor_c[0] + grain),
                        clamp_u8(floor_c[1] + grain),
                        clamp_u8(floor_c[2] + grain),
                    )
        return data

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


def discover_sheet_sets(asset_dir, base_name):
    """
    Dynamically discover all numbered sheet sets (<base>_1, <base>_2, ... <base>_N).
    Falls back to a single shared <base> sheet or empty fallback list if none found.
    """
    sets = []
    idx = 1
    while True:
        found = find_sheet_file(asset_dir, f"{base_name}_{idx}")
        if found is None:
            break
        sets.append(found)
        idx += 1

    if not sets:
        shared = find_sheet_file(asset_dir, base_name)
        if shared is not None:
            sets.append(shared)
    return sets


def parse_args():
    parser = argparse.ArgumentParser(description="Build RGB565 sprite header for Mio C710.")
    parser.add_argument("--asset-dir", default=DEFAULT_ASSET_DIR, help="Directory containing sprite sheets")
    parser.add_argument("--out", default=DEFAULT_OUT_HEADER, help="Output C header path")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if any sheet set is missing instead of generating fallback sprites",
    )
    return parser.parse_args()


def main():
    args = parse_args()
    buf = io.StringIO()

    buf.write("/* Auto-generated by build_assets.py - Scalable Native RGB565 Sprite Atlas */\n")
    buf.write("#ifndef GAME_ASSETS_H\n")
    buf.write("#define GAME_ASSETS_H\n\n")
    buf.write("#include <stdint.h>\n\n")
    buf.write(f"#define ASSET_TRANSPARENT_565 0x{TRANS_KEY_565:04X}u\n\n")

    total_bytes = 0
    missing_sheets = []
    expected_total_sprites = 0

    for base_name, prefix, rows, cols, tw, th, fit_mode in SHEETS:
        per_sheet = rows * cols
        discovered = discover_sheet_sets(args.asset_dir, base_name)
        if len(discovered) >= 2:
            set_paths = discovered
            set_count = len(discovered)
            loaded_sets = len(discovered)
        elif len(discovered) == 1:
            # Mirror single discovered sheet across 2 sets so dual-set indices exist
            set_paths = [discovered[0], discovered[0]]
            set_count = 2
            loaded_sets = 1
            missing_sheets.append(base_name)
        else:
            set_paths = [None, None]
            set_count = 2
            loaded_sets = 0
            missing_sheets.append(base_name)

        total_count = per_sheet * set_count
        expected_total_sprites += total_count
        sheet_bytes = total_count * tw * th * 2
        total_bytes += sheet_bytes

        print(
            f"[build_assets] {prefix:11s}: {loaded_sets}/{set_count} sets active "
            f"({total_count:2d} sprites @ {tw}x{th}, {sheet_bytes / 1024:6.2f} KB, mode={fit_mode})"
        )

        buf.write(f"#define {prefix}_W {tw}\n")
        buf.write(f"#define {prefix}_H {th}\n")
        buf.write(f"#define {prefix}_SET_COUNT {set_count}\n")
        buf.write(f"#define {prefix}_PER_SET {per_sheet}\n")
        buf.write(f"#define {prefix}_COUNT {total_count}\n")
        buf.write(f"static const uint16_t {prefix}_DATA[{total_count}][{tw * th}] = {{\n")

        emitted_for_sheet = 0
        for set_idx in range(set_count):
            sheet_path = set_paths[set_idx]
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
                    pad_x = max(1, cw // 100)
                    pad_y = max(1, ch // 100)
                    left = min(sw - 1, c * cw + pad_x)
                    top = min(sh - 1, r * ch + pad_y)
                    right = max(left + 1, min(sw, (c + 1) * cw - pad_x))
                    bottom = max(top + 1, min(sh, (r + 1) * ch - pad_y))
                    raw_crop = sheet_img.crop((left, top, right, bottom))

                    clean_crop = key_and_clean_crop(raw_crop)
                    if fit_mode == "room_shell":
                        fitted = fit_sprite_preserve_aspect(clean_crop, tw, th, align_bottom=True)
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