#!/usr/bin/env python3
"""
build_assets.py - Dual-Set Sprite Sheet Slicer & RGB565 C-Header Exporter
for Mio C710 DigiWalker (320x240 RGB565, 0xF81F chroma transparency).

Features:
- Upgrades SPR_SIM to 26x48 and SPR_UI to 24x24 for crisper facial & physique detail.
- Applies chroma-key (#00FF00) alpha masking & edge de-spill on full-res crops
  before resizing with Image.Resampling.LANCZOS to prevent green halos.
- Fast buffered C header emission with clean CLI options (--strict, --asset-dir, --out).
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

SHEETS = [
    # (base_name, prefix, rows, cols, target_w, target_h, per_sheet_count)
    ("sheet_rooms_floors", "SPR_FLOOR",   2, 2, 48, 32, 4),
    ("sheet_kitchen",      "SPR_KITCHEN", 3, 3, 36, 40, 9),
    ("sheet_bathroom",     "SPR_BATH",    3, 3, 36, 40, 9),
    ("sheet_bedroom",      "SPR_BED",     3, 3, 44, 44, 9),
    ("sheet_living_study", "SPR_LIVING",  3, 3, 40, 40, 9),
    ("sheet_sims_outfits", "SPR_SIM",     3, 3, 26, 48, 9),
    ("sheet_ui_moods",     "SPR_UI",      3, 3, 24, 24, 9),
]


def rgb_to_565(r, g, b):
    """Pack 8-bit R,G,B into native 16-bit RGB565 without colliding with 0xF81F."""
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    if val == TRANS_KEY_565:
        # Nudge red channel by 1 RGB565 step so magenta doesn't turn transparent
        val = 0xF01F
    return val


def is_chroma_green(r, g, b):
    """Detect #00FF00 chroma screen background with tolerance for slight lighting shifts."""
    return g > 160 and r < 125 and b < 125 and (g - max(r, b)) > 65


def mask_and_despill_fullres(crop_rgba):
    """Apply chroma-key alpha mask and de-spill on full-res crop prior to Lanczos resize."""
    masked = crop_rgba.copy()
    w, h = masked.size
    px = masked.load()

    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128 or is_chroma_green(r, g, b):
                px[x, y] = (0, 0, 0, 0)
                continue

            # Suppress green bounce on semi-lit edges without crushing warm/cool tones
            rb_max = max(r, b)
            if g > rb_max + 20 and r < 150 and b < 150:
                g = rb_max + 8

            px[x, y] = (r, g, b, 255)

    return masked


def pack_rgba_to_565(img_rgba):
    """Convert opaque pixels (alpha >= 128) to RGB565 and map transparent pixels to 0xF81F."""
    w, h = img_rgba.size
    px = img_rgba.load()
    out = [TRANS_KEY_565] * (w * h)

    for y in range(h):
        row_offset = y * w
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128:
                out[row_offset + x] = TRANS_KEY_565
            else:
                out[row_offset + x] = rgb_to_565(r, g, b)

    return out


def gen_fallback_sprite(prefix, global_idx, w, h):
    """Generate shaded RGB565 fallback sprites when a PNG sheet is missing."""
    data = [TRANS_KEY_565] * (w * h)
    cx = w // 2
    cy = h // 2
    variant = global_idx // 9
    idx = global_idx % 9

    if prefix == "SPR_UI":
        palettes = [
            (46, 224, 78),   # Happy emerald
            (38, 208, 200),  # Inspired teal
            (150, 235, 52),  # Energized lime-gold
            (240, 148, 36),  # Uncomfortable amber
            (232, 52, 58),   # Tense crimson
            (225, 232, 242), # Gourmet silver
            (110, 165, 245), # Sleep blue
            (250, 210, 65),  # Fun gold
            (72, 185, 245),  # Social blue
        ]
        br, bg, bb = palettes[idx % len(palettes)]
        if variant == 1:
            br = min(255, br + 16)
            bb = min(255, bb + 16)

        for y in range(h):
            dy = abs(y - cy)
            if idx < 5:
                hw = max(0, int((cx - 1) * (1.0 - dy / max(1, cy))))
            else:
                rad_sq = max(0, (cx - 1) ** 2 - (y - cy) ** 2)
                hw = int(math.sqrt(rad_sq))

            for x in range(max(0, cx - hw), min(w, cx + hw + 1)):
                shade = 1.18 if x < cx else 0.78
                if y > cy:
                    shade *= 0.85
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
            (196, 154, 108) if v == 0 else (164, 118, 76),
            (138, 96, 64)   if v == 0 else (92, 68, 52),
            (142, 152, 168) if v == 0 else (104, 116, 134),
            (226, 232, 240) if v == 0 else (188, 198, 210),
        ]
        br, bg, bb = colors[f_idx]
        for y in range(h):
            ny = abs(y - cy) / max(1.0, float(cy))
            hw = int(cx * (1.0 - ny))
            for x in range(max(0, cx - hw), min(w, cx + hw)):
                grain = ((x * 7 + y * 13 + global_idx * 19) % 17) - 8
                data[y * w + x] = rgb_to_565(
                    max(0, min(255, br + grain)),
                    max(0, min(255, bg + grain)),
                    max(0, min(255, bb + grain)),
                )
        return data

    if prefix == "SPR_SIM":
        # Male muscular silhouettes at 26x48 with hair, jaw/stubble, pecs & abs
        is_blond_set = idx >= 5
        skin = (224, 174, 132) if is_blond_set else (242, 196, 162)
        hair = (218, 175, 82) if is_blond_set else (56, 36, 24)
        if variant == 1:
            skin = (205, 155, 114) if is_blond_set else (230, 182, 146)
            hair = (196, 152, 64) if is_blond_set else (34, 24, 18)

        fit_id = idx % 5
        outfits = [
            ((42, 114, 204), (36, 54, 92)),    # Casual tee + jeans
            ((28, 34, 46),   (22, 26, 36)),    # Formal suit
            (skin,           (44, 72, 124)),   # Sleepwear (shirtless + lounge shorts)
            ((40, 148, 98),  (30, 38, 48)),    # Athletic tank + shorts
            (skin,           (32, 124, 196)),  # Swimwear (shirtless + trunks)
        ]
        top_c, bot_c = outfits[fit_id]

        head_end = int(h * 0.25)
        torso_end = int(h * 0.60)
        knee_y = int(h * 0.75)

        for y in range(2, h - 1):
            for x in range(1, w - 1):
                dx = (x - cx) / max(1.0, (w * 0.38))
                if y < head_end:
                    dy = (y - (head_end * 0.58)) / max(1.0, (head_end * 0.42))
                    if dx * dx + dy * dy <= 1.0:
                        col = hair if y < int(head_end * 0.42) else skin
                        shade = 1.15 - 0.25 * dx
                        if variant == 1 and y > int(head_end * 0.72):
                            shade *= 0.84
                        data[y * w + x] = rgb_to_565(
                            min(255, int(col[0] * shade)),
                            min(255, int(col[1] * shade)),
                            min(255, int(col[2] * shade)),
                        )
                elif y < torso_end:
                    ty = (y - head_end) / max(1.0, float(torso_end - head_end))
                    hw = 1.16 - ty * 0.36
                    if abs(dx) <= hw:
                        shade = 1.18 - 0.32 * dx
                        if top_c == skin:
                            if 0.24 < ty < 0.46 and 0.14 < abs(dx) < 0.68:
                                shade *= 0.84
                            elif ty >= 0.48 and abs(dx) < 0.09:
                                shade *= 0.88
                        data[y * w + x] = rgb_to_565(
                            min(255, int(top_c[0] * shade)),
                            min(255, int(top_c[1] * shade)),
                            min(255, int(top_c[2] * shade)),
                        )
                else:
                    leg_c = skin if (fit_id in (2, 4) and y > knee_y) else bot_c
                    if 0.09 <= abs(dx) <= 0.78:
                        shade = 1.12 - 0.25 * dx
                        data[y * w + x] = rgb_to_565(
                            min(255, int(leg_c[0] * shade)),
                            min(255, int(leg_c[1] * shade)),
                            min(255, int(leg_c[2] * shade)),
                        )
        return data

    # Isometric shaded prop fallback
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
    bot_y = h - 3
    for y in range(max(0, top_y - 6), min(h, bot_y)):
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

    for base_name, prefix, rows, cols, tw, th, per_sheet in SHEETS:
        paths = resolve_sheet_paths(args.asset_dir, base_name)
        total_count = per_sheet * 2
        loaded_sets = sum(1 for p in paths if p is not None)
        if loaded_sets < 2:
            missing_sheets.append(base_name)

        sheet_bytes = total_count * tw * th * 2
        total_bytes += sheet_bytes
        print(
            f"[build_assets] {prefix:11s}: {loaded_sets}/2 sets loaded "
            f"({total_count:2d} sprites @ {tw}x{th}, {sheet_bytes / 1024:6.2f} KB)"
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
                    pad_x = max(1, cw // 50)
                    pad_y = max(1, ch // 50)
                    left = min(sw - 1, c * cw + pad_x)
                    top = min(sh - 1, r * ch + pad_y)
                    right = max(left + 1, min(sw, (c + 1) * cw - pad_x))
                    bottom = max(top + 1, min(sh, (r + 1) * ch - pad_y))
                    crop = sheet_img.crop((left, top, right, bottom))
                    masked = mask_and_despill_fullres(crop)
                    resized = masked.resize((tw, th), Image.Resampling.LANCZOS)
                    pixels = pack_rgba_to_565(resized)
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