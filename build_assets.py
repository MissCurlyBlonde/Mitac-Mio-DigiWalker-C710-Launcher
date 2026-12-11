#!/usr/bin/env python3
"""
build_assets.py - Automated Sprite Sheet Slicer & RGB565 C-Header Exporter
for Mio C710 DigiWalker (320x240 RGB565, 0xF81F chroma transparency).
Falls back gracefully to rich procedural 3D-shaded RGB565 assets if PNGs
have not been placed in assets/ yet so CI builds never fail.
"""

import os
import math
from PIL import Image

ASSET_DIR = "assets"
OUT_HEADER = "game_assets.h"
TRANS_KEY_565 = 0xF81F  # Magenta transparency key in RGB565

SHEETS = [
    # (filename, prefix, rows, cols, target_w, target_h, count)
    ("sheet_rooms_floors.png", "SPR_FLOOR",   2, 2, 48, 32, 4),
    ("sheet_kitchen.png",      "SPR_KITCHEN", 3, 3, 36, 40, 9),
    ("sheet_bathroom.png",     "SPR_BATH",    3, 3, 36, 40, 9),
    ("sheet_bedroom.png",      "SPR_BED",     3, 3, 44, 44, 9),
    ("sheet_living_study.png", "SPR_LIVING",  3, 3, 40, 40, 9),
    ("sheet_sims_outfits.png", "SPR_SIM",     3, 3, 22, 40, 9),
    ("sheet_ui_moods.png",     "SPR_UI",      3, 3, 18, 18, 9),
]


def rgb_to_565(r, g, b):
    """Pack 8-bit R,G,B into native 16-bit RGB565, avoiding accidental 0xF81F collision."""
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    if val == TRANS_KEY_565:
        val ^= 0x0020  # Nudge green LSB by 1 to preserve opaque pixel
    return val


def is_chroma_green(r, g, b):
    """Detect #00FF00 background with anti-spill tolerance for JPEG/PNG compression edges."""
    if g > 170 and r < 115 and b < 115 and (g - max(r, b)) > 75:
        return True
    return False


def despill_and_convert(img_rgba):
    """Key out chroma-green, remove green edge fringe, and return flat list of uint16 RGB565."""
    w, h = img_rgba.size
    px = img_rgba.load()
    out = [TRANS_KEY_565] * (w * h)
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128 or is_chroma_green(r, g, b):
                out[y * w + x] = TRANS_KEY_565
            else:
                # Despill green fringe on anti-aliased edge pixels
                rb_max = max(r, b)
                if g > rb_max + 24 and r < 140 and b < 140:
                    g = rb_max + 12
                out[y * w + x] = rgb_to_565(r, g, b)
    return out


def gen_fallback_sprite(prefix, idx, w, h):
    """Generate shaded 3D isometric / crystal fallback sprites when PNGs are absent."""
    data = [TRANS_KEY_565] * (w * h)
    cx, cy = w // 2, h // 2

    if prefix == "SPR_UI":
        # Faceted 3D Plumbob crystals (0..4) & glossy action orbs (5..8)
        palettes = [
            (46, 224, 78),   # Happy green
            (38, 208, 200),  # Inspired teal
            (150, 235, 52),  # Energized lime-gold
            (240, 148, 36),  # Uncomfortable amber
            (232, 52, 58),   # Tense crimson
            (225, 232, 242), # Cook silver
            (110, 165, 245), # Sleep blue
            (250, 210, 65),  # Fun gold
            (245, 130, 195), # Social pink
        ]
        br, bg, bb = palettes[idx % len(palettes)]
        for y in range(h):
            dy = abs(y - cy)
            if idx < 5:
                hw = max(0, int((cx - 1) * (1.0 - dy / max(1, cy))))
            else:
                r2 = (cx - 1) ** 2 - (y - cy) ** 2
                hw = int(math.sqrt(r2)) if r2 > 0 else 0
            for x in range(cx - hw, cx + hw + 1):
                if 0 <= x < w:
                    shade = 1.18 if x < cx else 0.78
                    if y > cy:
                        shade *= 0.85
                    r = min(255, int(br * shade))
                    g = min(255, int(bg * shade))
                    b = min(255, int(bb * shade))
                    data[y * w + x] = rgb_to_565(r, g, b)
        return data

    if prefix == "SPR_FLOOR":
        # Isometric diamond floor tiles with procedural plank/marble grain
        colors = [
            (196, 154, 108), # Kitchen oak
            (138, 96, 64),   # Living walnut
            (156, 162, 174), # Bedroom plush carpet
            (228, 234, 242), # Bathroom Carrara marble
        ]
        br, bg, bb = colors[idx % len(colors)]
        for y in range(h):
            ny = abs(y - cy) / max(1.0, float(cy))
            hw = int(cx * (1.0 - ny))
            for x in range(cx - hw, cx + hw):
                if 0 <= x < w:
                    grain = ((x * 7 + y * 13 + idx * 19) % 17) - 8
                    r = max(0, min(255, br + grain))
                    g = max(0, min(255, bg + grain))
                    b = max(0, min(255, bb + grain))
                    data[y * w + x] = rgb_to_565(r, g, b)
        return data

    if prefix == "SPR_SIM":
        # Stylized 3D shaded Sims characters (0..4 Sim A, 5..8 Sim B)
        is_leo = idx >= 5
        skin = (224, 174, 132) if is_leo else (246, 202, 170)
        hair = (218, 175, 82) if is_leo else (78, 48, 32)
        outfits = [
            ((52, 128, 218), (42, 62, 104)),   # Casual
            ((36, 42, 54),   (28, 32, 42)),    # Formal
            ((165, 195, 235),(130, 160, 210)), # Sleepwear
            ((46, 168, 112), (34, 44, 56)),    # Athletic
            ((235, 92, 128), (54, 165, 215)),  # Swimwear
        ]
        top_c, bot_c = outfits[idx % len(outfits)]
        for y in range(2, h - 1):
            for x in range(2, w - 2):
                dx = (x - cx) / max(1.0, (w * 0.34))
                if y < 10:
                    dy = (y - 6) / 4.2
                    if dx * dx + dy * dy <= 1.0:
                        col = hair if y < 5 else skin
                        shade = 1.12 - 0.25 * dx
                        data[y * w + x] = rgb_to_565(
                            min(255, int(col[0] * shade)),
                            min(255, int(col[1] * shade)),
                            min(255, int(col[2] * shade)),
                        )
                elif y < 24:
                    hw = 0.95 - (y - 10) * 0.015
                    if abs(dx) <= hw:
                        shade = 1.15 - 0.3 * dx
                        data[y * w + x] = rgb_to_565(
                            min(255, int(top_c[0] * shade)),
                            min(255, int(top_c[1] * shade)),
                            min(255, int(top_c[2] * shade)),
                        )
                else:
                    if 0.12 <= abs(dx) <= 0.72:
                        shade = 1.1 - 0.25 * dx
                        data[y * w + x] = rgb_to_565(
                            min(255, int(bot_c[0] * shade)),
                            min(255, int(bot_c[1] * shade)),
                            min(255, int(bot_c[2] * shade)),
                        )
        return data

    # Isometric 3D-shaded furniture prisms for Kitchen, Bath, Bed, Living
    base_pal = [
        (210, 218, 228), (185, 138, 92), (112, 152, 198),
        (232, 224, 206), (92, 168, 138), (168, 118, 156),
        (198, 168, 102), (124, 134, 148), (82, 148, 112),
    ]
    br, bg, bb = base_pal[(idx + len(prefix)) % len(base_pal)]
    top_y = h // 3
    bot_y = h - 3
    for y in range(top_y - 6, bot_y):
        if y < top_y:
            hw = int((cx - 3) * (1.0 - abs(y - (top_y - 3)) / 4.0))
            shade = 1.16
        else:
            hw = cx - 4
            shade = 1.0
        for x in range(cx - hw, cx + hw):
            if 0 <= x < w:
                s = shade * (0.96 if x < cx else 0.74)
                data[y * w + x] = rgb_to_565(
                    min(255, int(br * s)),
                    min(255, int(bg * s)),
                    min(255, int(bb * s)),
                )
    return data


def main():
    lines = [
        "/* Auto-generated by build_assets.py - Native RGB565 Sprite Atlas */",
        "#ifndef GAME_ASSETS_H",
        "#define GAME_ASSETS_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define ASSET_TRANSPARENT_565 0x{TRANS_KEY_565:04X}u",
        "",
    ]

    for fname, prefix, rows, cols, tw, th, count in SHEETS:
        path = os.path.join(ASSET_DIR, fname)
        has_img = os.path.isfile(path)
        sheet_img = Image.open(path).convert("RGBA") if has_img else None
        status = "SLICED_PNG" if has_img else "PROCEDURAL_FALLBACK"
        print(f"[build_assets] {prefix}: {status} ({count} sprites @ {tw}x{th})")

        lines.append(f"#define {prefix}_W {tw}")
        lines.append(f"#define {prefix}_H {th}")
        lines.append(f"#define {prefix}_COUNT {count}")
        lines.append(f"static const uint16_t {prefix}_DATA[{count}][{tw * th}] = {{")

        for idx in range(count):
            r = idx // cols
            c = idx % cols
            if sheet_img is not None:
                sw, sh = sheet_img.size
                cw = sw // cols
                ch = sh // rows
                # Trim 2% inner border to prevent neighbor bleed on 3x3 grids
                pad_x = max(1, cw // 50)
                pad_y = max(1, ch // 50)
                crop = sheet_img.crop((
                    c * cw + pad_x,
                    r * ch + pad_y,
                    (c + 1) * cw - pad_x,
                    (r + 1) * ch - pad_y,
                ))
                resized = crop.resize((tw, th), Image.Resampling.BILINEAR)
                pixels = despill_and_convert(resized)
            else:
                pixels = gen_fallback_sprite(prefix, idx, tw, th)

            hex_vals = ",".join(f"0x{p:04X}" for p in pixels)
            lines.append(f"    {{ {hex_vals} }},")

        lines.append("};")
        lines.append("")

    lines.append("#endif /* GAME_ASSETS_H */")
    with open(OUT_HEADER, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"[build_assets] Exported {OUT_HEADER} successfully.")


if __name__ == "__main__":
    main()