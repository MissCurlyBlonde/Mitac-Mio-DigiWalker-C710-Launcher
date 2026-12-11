#!/usr/bin/env python3
"""
build_assets.py - Dual-Set Sprite Sheet Slicer & RGB565 C-Header Exporter
for Mitac Mio C710 DigiWalker (320x240 RGB565, ARM920T, 0xF81F chroma key).

Implements:
- Approved high-detail target sprite dimensions:
    SPR_FLOOR   : 48x32 (8 sprites: _1=0..3, _2=4..7; center diamond floor extraction)
    SPR_KITCHEN : 38x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_BATH    : 38x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_BED     : 46x46 (18 sprites: _1=0..8, _2=9..17)
    SPR_LIVING  : 42x42 (18 sprites: _1=0..8, _2=9..17)
    SPR_SIM     : 32x48 (18 sprites: _1=0..8, _2=9..17; aspect-preserving bottom-aligned)
    SPR_UI      : 24x24 (18 sprites: _1=0..8, _2=9..17)
- Chroma-key (#00FF00) removal with 1-px alpha edge erosion & green de-spill.
- Premultiplied-style foreground RGB bleed dilation prior to downsampling so
  interpolation never pulls green/black background pixels into sprite borders.
- Aspect-preserving bounding-box fit (centered X, bottom-aligned Y for characters
  and furniture; centered X/Y for UI badges) so 1:1 cells are never squashed.
- Strict alpha threshold (a >= 192) -> native 16-bit RGB565 with 0xF81F collision guard.
"""

import argparse
import io
import math
import os
import sys
from PIL import Image

DEFAULT_ASSET_DIR = "assets"
DEFAULT_OUT_HEADER = "game_assets.h"
TRANS_KEY_565 = 0xF81F  # Pure magenta chroma key in RGB565

# (base_name, prefix, rows, cols, target_w, target_h, per_sheet_count, fit_mode)
# fit_mode:
#   "floor_diamond" -> crops inner floor diamond from isometric room box & fits 48x32
#   "bottom_fit"    -> crops foreground bbox, preserves aspect ratio, centers X, aligns feet/base to bottom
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


def rgb_to_565(r, g, b):
    """Pack 8-bit R,G,B into native 16-bit RGB565 without colliding with 0xF81F."""
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    if val == TRANS_KEY_565:
        val = 0xF01F
    return val


def is_chroma_green(r, g, b):
    """Detect #00FF00 chroma screen background and bright green-screen spill."""
    max_rb = r if r >= b else b
    if g >= 135 and max_rb <= 130 and (g - max_rb) >= 42:
        return True
    # Catch darker green fringe pixels where green strongly dominates red & blue
    if g >= 85 and max_rb <= 60 and (g - max_rb) >= 48:
        return True
    return False


def is_chroma_magenta(r, g, b):
    """Detect accidental magenta key-bleed pixels in pre-keyed source sheets."""
    return r >= 210 and b >= 210 and g <= 55


def despill_pixel(r, g, b):
    """Remove green bounce/halo from edge pixels while preserving natural skin/cloth colors."""
    max_rb = r if r >= b else b
    if g > max_rb:
        excess = g - max_rb
        # Suppress green dominance proportionally on fringe pixels
        if max_rb < 165 and excess > 12:
            g = max_rb + (excess // 4)
        elif excess > 24:
            g = max_rb + 18
    return r, g, b


def key_and_clean_crop(crop_rgba):
    """
    Key out chroma green/magenta, erode 1px alpha fringe on full-res crops,
    de-spill edge pixels, and dilate foreground RGB into transparent neighbors
    so resizing never interpolates green or black background colors.
    """
    w, h = crop_rgba.size
    src = crop_rgba.load()

    # Step 1: Initial chroma-key classification
    alpha = [[0] * w for _ in range(h)]
    rgb = [[(0, 0, 0)] * w for _ in range(h)]

    for y in range(h):
        for x in range(w):
            r, g, b, a = src[x, y]
            if a < 128 or is_chroma_green(r, g, b) or is_chroma_magenta(r, g, b):
                alpha[y][x] = 0
                rgb[y][x] = (0, 0, 0)
            else:
                alpha[y][x] = 255
                rgb[y][x] = despill_pixel(r, g, b)

    # Step 2: 1-pixel morphological alpha erosion on high-res crops (>= 64px)
    # strips residual 1px green-screen anti-aliased fringe before downscaling.
    if w >= 64 and h >= 64:
        eroded = [row[:] for row in alpha]
        for y in range(1, h - 1):
            for x in range(1, w - 1):
                if alpha[y][x] == 255:
                    if (
                        alpha[y - 1][x] == 0
                        or alpha[y + 1][x] == 0
                        or alpha[y][x - 1] == 0
                        or alpha[y][x + 1] == 0
                    ):
                        # Only erode if this boundary pixel still has noticeable green tint
                        pr, pg, pb = rgb[y][x]
                        if pg > max(pr, pb) + 4:
                            eroded[y][x] = 0
                        else:
                            # Extra de-spill on surviving outer boundary pixel
                            lim = max(pr, pb)
                            if pg > lim:
                                rgb[y][x] = (pr, lim, pb)
        alpha = eroded

    # Step 3: 3-pass RGB bleed dilation from opaque foreground into transparent pixels.
    # Prevents bilinear/box downsampling from averaging (0,0,0) into edge pixels.
    cur_alpha = [row[:] for row in alpha]
    cur_rgb = [row[:] for row in rgb]
    for _ in range(3):
        next_alpha = [row[:] for row in cur_alpha]
        next_rgb = [row[:] for row in cur_rgb]
        for y in range(h):
            y0 = 0 if y == 0 else y - 1
            y1 = h - 1 if y == h - 1 else y + 1
            for x in range(w):
                if cur_alpha[y][x] > 0:
                    continue
                x0 = 0 if x == 0 else x - 1
                x1 = w - 1 if x == w - 1 else x + 1
                sr = sg = sb = cnt = 0
                for ny in range(y0, y1 + 1):
                    for nx in range(x0, x1 + 1):
                        if cur_alpha[ny][nx] > 0:
                            pr, pg, pb = cur_rgb[ny][nx]
                            sr += pr
                            sg += pg
                            sb += pb
                            cnt += 1
                if cnt > 0:
                    next_rgb[y][x] = (sr // cnt, sg // cnt, sb // cnt)
                    next_alpha[y][x] = 1  # Mark RGB valid for next dilation pass, real alpha stays 0
        cur_alpha = next_alpha
        cur_rgb = next_rgb

    out = Image.new("RGBA", (w, h))
    dst = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b = cur_rgb[y][x]
            dst[x, y] = (r, g, b, alpha[y][x])
    return out


def find_opaque_bbox(img_rgba):
    """Return (left, top, right, bottom) of pixels with alpha >= 128, or full rect if empty."""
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
    Extract a clean isometric diamond floor tile from sheet_rooms_floors cells
    without including the miniature cutaway room walls.
    """
    bbox = find_opaque_bbox(clean_rgba)
    sub = clean_rgba.crop(bbox)
    sw, sh = sub.size

    # In isometric room diorama cells, the upper ~42% is the two vertical back walls
    # and the lower ~58% is the isometric floor diamond. Crop to the floor zone.
    floor_top = int(sh * 0.44)
    floor_bot = max(floor_top + 4, int(sh * 0.96))
    floor_left = int(sw * 0.12)
    floor_right = max(floor_left + 4, int(sw * 0.88))
    patch = sub.crop((floor_left, floor_top, floor_right, floor_bot))

    # Resize patch to target diamond size and apply crisp 2:1 isometric diamond mask
    resample = Image.Resampling.BOX if (patch.width >= tw * 2 and patch.height >= th * 2) else Image.Resampling.BILINEAR
    scaled = patch.resize((tw, th), resample)
    px = scaled.load()

    canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    cpx = canvas.load()
    cx = (tw - 1) * 0.5
    cy = (th - 1) * 0.5
    rx = tw * 0.5
    ry = th * 0.5

    # Sample average valid floor color as fallback if diamond corner hits transparent edge
    sr = sg = sb = cnt = 0
    for y in range(th):
        for x in range(tw):
            r, g, b, a = px[x, y]
            if a >= 192:
                sr += r
                sg += g
                sb += b
                cnt += 1
    avg_rgb = (sr // cnt, sg // cnt, sb // cnt) if cnt > 0 else (168, 128, 88)

    for y in range(th):
        ny = abs(y - cy) / max(1.0, ry)
        for x in range(tw):
            nx = abs(x - cx) / max(1.0, rx)
            if nx + ny <= 1.0:
                r, g, b, a = px[x, y]
                if a >= 192:
                    cpx[x, y] = (r, g, b, 255)
                else:
                    # Subtle wood/tile grain variation for seamless floor continuity
                    grain = ((x * 5 + y * 11) % 9) - 4
                    cpx[x, y] = (
                        max(0, min(255, avg_rgb[0] + grain)),
                        max(0, min(255, avg_rgb[1] + grain)),
                        max(0, min(255, avg_rgb[2] + grain)),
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

    resample = Image.Resampling.BOX if (sw >= new_w * 2 and sh >= new_h * 2) else Image.Resampling.BILINEAR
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
    """Generate clean 3D-shaded RGB565 fallback sprites if a PNG sheet is absent."""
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
            # Close-up roommate portraits (9..17)
            skin_tones = [
                (238, 188, 152), (238, 188, 152), (238, 188, 152),  # 9..11 Alex
                (244, 204, 174), (244, 204, 174), (244, 204, 174),  # 12..14 Leo
                (246, 210, 184),                                    # 15 Liam
                (242, 198, 170),                                    # 16 Ryan
                (120, 175, 235),                                    # 17 Room badge
            ]
            hair_tones = [
                (44, 30, 22), (44, 30, 22), (44, 30, 22),
                (226, 194, 108), (226, 194, 108), (226, 194, 108),
                (198, 156, 82),
                (142, 68, 38),
                (64, 118, 188),
            ]
            p_i = global_idx - 9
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
                            min(255, int(col[0] * shade)),
                            min(255, int(col[1] * shade)),
                            min(255, int(col[2] * shade)),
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
                    min(255, int(br * shade)),
                    min(255, int(bg * shade)),
                    min(255, int(bb * shade)),
                )
        return data

    if prefix == "SPR_FLOOR":
        v = global_idx // 4
        f_idx = global_idx % 4
        colors = [
            (184, 142, 98)  if v == 0 else (154, 112, 74),   # Living hardwood
            (214, 198, 174) if v == 0 else (188, 172, 148),  # Kitchen travertine
            (126, 138, 158) if v == 0 else (98, 112, 134),   # Bedroom plush carpet
            (204, 218, 232) if v == 0 else (176, 194, 212),  # Bathroom ceramic tile
        ]
        br, bg, bb = colors[f_idx]
        for y in range(h):
            ny = abs(y - cy) / max(1.0, float(cy))
            hw = int(cx * (1.0 - ny))
            for x in range(max(0, cx - hw), min(w, cx + hw)):
                grain = ((x * 7 + y * 13 + global_idx * 19) % 13) - 6
                data[y * w + x] = rgb_to_565(
                    max(0, min(255, br + grain)),
                    max(0, min(255, bg + grain)),
                    max(0, min(255, bb + grain)),
                )
        return data

    if prefix == "SPR_SIM":
        # Male muscular silhouettes at 32x48 with natural shoulder width & bottom-aligned feet
        is_second_guy = idx >= 5
        if variant == 0:
            skin = (242, 202, 172) if is_second_guy else (234, 184, 146)
            hair = (224, 188, 96) if is_second_guy else (46, 32, 22)
        else:
            skin = (238, 194, 164) if is_second_guy else (244, 206, 178)
            hair = (146, 72, 40) if is_second_guy else (196, 154, 82)

        fit_id = idx % 5
        outfits = [
            ((42, 114, 204), (36, 54, 92)),    # 0: Casual fitted tee + jeans
            ((30, 36, 48),   (24, 28, 38)),    # 1: Formal tailored suit
            (skin,           (44, 72, 124)),   # 2: Sleepwear (shirtless + lounge shorts)
            ((40, 148, 98),  (30, 38, 48)),    # 3: Athletic tank + shorts
            (skin,           (32, 124, 196)),  # 4: Swimwear (shirtless + trunks)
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
                            min(255, int(col[0] * shade)),
                            min(255, int(col[1] * shade)),
                            min(255, int(col[2] * shade)),
                        )
                elif y < torso_end:
                    ty = (y - head_end) / max(1.0, float(torso_end - head_end))
                    hw = 1.12 - ty * 0.34
                    if abs(dx) <= hw:
                        shade = 1.16 - 0.28 * dx
                        if top_c == skin:
                            if 0.24 < ty < 0.46 and 0.14 < abs(dx) < 0.68:
                                shade *= 0.85
                            elif ty >= 0.48 and abs(dx) < 0.08:
                                shade *= 0.88
                        data[y * w + x] = rgb_to_565(
                            min(255, int(top_c[0] * shade)),
                            min(255, int(top_c[1] * shade)),
                            min(255, int(top_c[2] * shade)),
                        )
                else:
                    leg_c = skin if (fit_id in (2, 4) and y > knee_y) else bot_c
                    if 0.10 <= abs(dx) <= 0.74:
                        shade = 1.10 - 0.22 * dx
                        data[y * w + x] = rgb_to_565(
                            min(255, int(leg_c[0] * shade)),
                            min(255, int(leg_c[1] * shade)),
                            min(255, int(leg_c[2] * shade)),
                        )
        return data

    # Isometric shaded furniture fallback (bottom-aligned to y = h - 1)
    base_pal = [
        (206, 214, 224), (178, 132, 88), (104, 144, 192),
        (224, 216, 198), (84, 158, 128), (128, 138, 156),
        (192, 162, 98),  (114, 124, 138), (76, 140, 104),
    ]
    br, bg, bb = base_pal[(idx + len(prefix)) % len(base_pal)]
    if variant == 1:
        br = min(255, int(br * 0.85 + 32))
        bg = min(255, int(bg * 0.85 + 24))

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
                min(255, int(br * s)),
                min(255, int(bg * s)),
                min(255, int(bb * s)),
            )
    return data


def resolve_sheet_paths(asset_dir, base_name):
    """Resolve [set1_path, set2_path] supporting _1/_2 or single shared sheet."""
    p1 = os.path.join(asset_dir, f"{base_name}_1.png")
    p2 = os.path.join(asset_dir, f"{base_name}_2.png")
    p_single = os.path.join(asset_dir, f"{base_name}.png")

    s1 = p1 if os.path.isfile(p1) else (p_single if os.path.isfile(p_single) else None)
    s2 = p2 if os.path.isfile(p2) else s1
    return [s1, s2]


def parse_args():
    parser = argparse.ArgumentParser(description="Build RGB565 sprite header for Mio C710.")
    parser.add_argument("--asset-dir", default=DEFAULT_ASSET_DIR, help="Directory containing PNG sheets")
    parser.add_argument("--out", default=DEFAULT_OUT_HEADER, help="Output C header path")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if any PNG sheet is missing instead of generating fallback sprites",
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

    for base_name, prefix, rows, cols, tw, th, per_sheet, fit_mode in SHEETS:
        paths = resolve_sheet_paths(args.asset_dir, base_name)
        total_count = per_sheet * 2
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

        for set_idx in range(2):
            sheet_path = paths[set_idx]
            sheet_img = Image.open(sheet_path).convert("RGBA") if sheet_path else None
            for local_idx in range(per_sheet):
                global_idx = set_idx * per_sheet + local_idx
                r = local_idx // cols
                c = local_idx % cols
                if sheet_img is not None:
                    sw, sh = sheet_img.size
                    cw = max(1, sw // cols)
                    ch = max(1, sh // rows)
                    # Trim 2.5% border per cell to avoid grid-divider pixel bleed
                    pad_x = max(2, cw // 40)
                    pad_y = max(2, ch // 40)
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

                hex_line = ",".join(f"0x{p:04X}" for p in pixels)
                buf.write(f"    {{ {hex_line} }},\n")

        buf.write("};\n\n")

    buf.write("#endif /* GAME_ASSETS_H */\n")

    if args.strict and missing_sheets:
        print(
            f"[build_assets] ERROR: Missing PNG sheets in strict mode: {', '.join(missing_sheets)}",
            file=sys.stderr,
        )
        return 1

    with open(args.out, "w", encoding="utf-8") as f:
        f.write(buf.getvalue())

    print(
        f"[build_assets] Wrote {args.out} ({total_bytes:,} bytes / {total_bytes / 1024:.2f} KB)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())