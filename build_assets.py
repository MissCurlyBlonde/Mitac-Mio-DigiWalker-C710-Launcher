#!/usr/bin/env python3
"""\
Build the RGB565 asset header for the Mitac Mio C710 DigiWalker.

Target: Windows CE .NET 4.2, ARM920T / ARMv4T, 320x240 RGB565.

The generator intentionally runs on the GitHub Actions build host, not on the
C710. It may therefore use comparatively expensive, high-quality Pillow image
processing. The generated C header contains only fixed-size uint16_t arrays and
small metadata tables; the Windows CE executable has no Pillow dependency.

=============================================================================
THREE-STEP CONTENT EXPANSION GUIDE
=============================================================================
1. Add a numbered PNG sheet to assets/:
       sheet_rooms_floors_3.png
       sheet_kitchen_3.png
       sheet_sims_outfits_3.png
   Numbering must be consecutive and start at _1. The generator discovers
   _1, _2, ... _N automatically. All numbered versions of a category must
   have the same pixel dimensions and grid layout.

2. Preserve that category's existing grid:
       sheet_rooms_floors : 2 rows x 2 columns (4 room shells per set)
       all other categories: 3 rows x 3 columns (9 sprites per set)
   Use a solid #00FF00 outer background. Keep objects fully inside their own
   cell. Do not place labels, grid lines, or unrelated artwork in a cell.

3. Run:
       python build_assets.py --asset-dir assets --out game_assets.h --strict
   The generated header updates *_SET_COUNT and *_COUNT automatically. For
   room/furniture categories, numbered sets _1 through _5 correspond to
   Economy, Standard, Plush, Premium and Luxury. If fewer than five authored
   tiers exist, each unavailable higher tier resolves to the highest available
   authored tier. Add the corresponding logical entries to the C registries;
   adding an asset sheet does not itself create a new logical room, prop or Sim.

=============================================================================
ASSET SHEET SPECIFICATIONS
=============================================================================
- Sheet format: PNG recommended; JPEG is accepted but may have edge artifacts.
- Canvas: dimensions must divide evenly by the category's grid dimensions.
- Room sheets: 2x2 grid; each cell is one complete isometric room shell,
  including its two walls, architectural trim and floor. Never isolate only
  the floor diamond.
- Furniture, Sim and UI sheets: 3x3 grid; one complete sprite per cell.
- Background: uniform chroma green (#00FF00), kept outside the artwork.
- Margin: keep a small green gutter between adjacent cells and around artwork.
- Scale: keep objects visually consistent between numbered quality sheets.
- Quality ordering for rooms and furniture: _1 Economy, _2 Standard,
  _3 Plush, _4 Premium, _5 Luxury. New tiers should improve the artwork/material
  quality of the same logical item, not change its identity or grid position.
- Sim outfit and UI sheets are numbered visual/character sets, not furniture
  quality tiers. Their set indexing remains independent of the quality tables.
=============================================================================

Output compatibility:
- Existing arrays/macros: SPR_*_DATA, SPR_*_W, SPR_*_H, SPR_*_COUNT,
  SPR_*_SET_COUNT and SPR_*_PER_SET.
- The C file that owns the generated arrays includes game_assets.h normally.
  Other C modules must define GAME_ASSETS_DECLARATIONS_ONLY before including
  game_assets.h, so the 2+ MiB graphics payload is defined exactly once.
- New room background arrays: SPR_ROOM_BG_DATA and matching dimensions/counts.
- New quality metadata: ASSET_QUALITY_* and SPR_<CATEGORY>_QUALITY_SET_MAP.
- Transparency key: 0xF81F. Opaque RGB565 pixels that quantize to that reserved
  value are moved to 0xF81D.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import statistics
import sys
import tempfile
import time
from typing import Iterable, Sequence

from PIL import Image, ImageChops, ImageEnhance, ImageFilter


GENERATOR_VERSION = "2.0.0"
DEFAULT_ASSET_DIR = "assets"
DEFAULT_OUT_HEADER = "game_assets.h"

SCREEN_W = 320
SCREEN_H = 240
ROOM_SHELL_W = 240
ROOM_SHELL_H = 176
ROOM_BG_W = SCREEN_W
ROOM_BG_H = SCREEN_H
ROOM_BG_BLUR_RADIUS = 18.0

TRANS_KEY_565 = 0xF81F
TRANS_SAFE_565 = 0xF81D

QUALITY_LEVELS = (
    ("ECONOMY", "Economy"),
    ("STANDARD", "Standard"),
    ("PLUSH", "Plush"),
    ("PREMIUM", "Premium"),
    ("LUXURY", "Luxury"),
)
QUALITY_PREFIXES = (
    "SPR_ROOM",
    "SPR_KITCHEN",
    "SPR_BATH",
    "SPR_BED",
    "SPR_LIVING",
)


@dataclass(frozen=True)
class SheetSpec:
    base_name: str
    prefix: str
    rows: int
    cols: int
    target_w: int
    target_h: int
    fit_mode: str
    quality_tiers: bool = False

    @property
    def sprites_per_set(self) -> int:
        return self.rows * self.cols


# Room cells are full pre-rendered dioramas, not floor-only tiles.
SHEETS: tuple[SheetSpec, ...] = (
    SheetSpec("sheet_rooms_floors", "SPR_ROOM", 2, 2,
              ROOM_SHELL_W, ROOM_SHELL_H, "room_shell", True),
    SheetSpec("sheet_kitchen", "SPR_KITCHEN", 3, 3,
              38, 42, "bottom_fit", True),
    SheetSpec("sheet_bathroom", "SPR_BATH", 3, 3,
              38, 42, "bottom_fit", True),
    SheetSpec("sheet_bedroom", "SPR_BED", 3, 3,
              46, 46, "bottom_fit", True),
    SheetSpec("sheet_living_study", "SPR_LIVING", 3, 3,
              42, 42, "bottom_fit", True),
    SheetSpec("sheet_sims_outfits", "SPR_SIM", 3, 3,
              32, 48, "bottom_fit", False),
    SheetSpec("sheet_ui_moods", "SPR_UI", 3, 3,
              24, 24, "center_fit", False),
)

SUPPORTED_EXTENSIONS = {".png", ".jpg", ".jpeg", ".webp"}
VALUES_PER_LINE = 16


class AssetBuildError(RuntimeError):
    """Raised when input sheets cannot safely produce a compatible header."""


def clamp_u8(value: float | int) -> int:
    return max(0, min(255, int(round(value))))


def rgb_to_565(r: int, g: int, b: int) -> int:
    """Pack 8-bit RGB into RGB565, reserving 0xF81F for transparency."""
    r5 = (clamp_u8(r) >> 3) & 0x1F
    g6 = (clamp_u8(g) >> 2) & 0x3F
    b5 = (clamp_u8(b) >> 3) & 0x1F
    value = (r5 << 11) | (g6 << 5) | b5
    return TRANS_SAFE_565 if value == TRANS_KEY_565 else value


def rgb565_to_rgb(value: int) -> tuple[int, int, int]:
    """Expand an RGB565 value to 8-bit RGB (used only for fallback previews)."""
    r5 = (value >> 11) & 0x1F
    g6 = (value >> 5) & 0x3F
    b5 = value & 0x1F
    return (
        (r5 * 255 + 15) // 31,
        (g6 * 255 + 31) // 63,
        (b5 * 255 + 15) // 31,
    )


def _border_pixels(width: int, height: int, raw: bytes) -> Iterable[tuple[int, int, int, int]]:
    """Yield the perimeter pixels without double-counting corners excessively."""
    for x in range(width):
        top = (x * 4)
        bottom = ((height - 1) * width + x) * 4
        yield raw[top], raw[top + 1], raw[top + 2], raw[top + 3]
        if height > 1:
            yield raw[bottom], raw[bottom + 1], raw[bottom + 2], raw[bottom + 3]
    for y in range(1, max(1, height - 1)):
        left = (y * width) * 4
        right = (y * width + width - 1) * 4
        yield raw[left], raw[left + 1], raw[left + 2], raw[left + 3]
        if width > 1:
            yield raw[right], raw[right + 1], raw[right + 2], raw[right + 3]


def estimate_key_seed_rgb(raw: bytes, width: int, height: int) -> tuple[int, int, int] | None:
    """Estimate the chroma color from green-dominant perimeter pixels."""
    samples: list[tuple[int, int, int]] = []
    for r, g, b, a in _border_pixels(width, height, raw):
        if a >= 16 and g >= r + 24 and g >= b + 24 and g >= 100:
            samples.append((r, g, b))

    if not samples:
        return None

    # Median resists a few artwork pixels that happen to touch a cell edge.
    return (
        int(statistics.median(p[0] for p in samples)),
        int(statistics.median(p[1] for p in samples)),
        int(statistics.median(p[2] for p in samples)),
    )


def is_key_candidate(
    r: int,
    g: int,
    b: int,
    a: int,
    seed: tuple[int, int, int] | None,
) -> bool:
    """Return true only for transparent or seed-colored green-screen pixels.

    Importantly, this is a *candidate* test. A candidate is removed only when
    connected to the outside border by the flood fill below. Enclosed green
    plants, colored fabric and other interior artwork are therefore preserved.
    """
    if a < 16:
        return True
    if seed is None:
        return False

    sr, sg, sb = seed
    green_dominance = g - max(r, b)
    if g < max(88, sg - 105) or green_dominance < 24:
        return False

    dr = abs(r - sr)
    dg = abs(g - sg)
    db = abs(b - sb)

    # Chroma sheets supplied with the project use #00FF00. These tolerances
    # include modest PNG/JPEG edge contamination without globally deleting
    # green hues elsewhere in a sprite.
    weighted_distance = (dr * 0.80) + (dg * 0.45) + (db * 0.80)
    return dr <= 150 and dg <= 150 and db <= 150 and weighted_distance <= 142


def despill_boundary_pixel(r: int, g: int, b: int) -> tuple[int, int, int]:
    """Gently reduce green-screen spill on a foreground pixel at the cut edge.

    This function is called only for opaque pixels immediately adjacent to the
    border-connected transparency mask. It never processes interior foliage,
    skin shadows, wood or fabric pixels.
    """
    maximum_rb = max(r, b)
    excess = g - maximum_rb
    if excess < 22 or g < 95:
        return r, g, b

    # Remove at most 28% of the green excess, capped at 22 channel values.
    # This is deliberately conservative; it avoids magenta/gray skin shifts.
    reduction = min(22, int(round(excess * 0.28)))
    return r, max(0, g - reduction), b


def key_and_clean_crop(crop_rgba: Image.Image) -> Image.Image:
    """Key only border-connected chroma green and clean the immediate edge.

    Candidate-mask construction and boundary despill use Pillow's optimized
    image operations. A scanline flood fill then removes only candidate pixels
    connected to the outside border. No global green thresholding and no
    enclosed-pocket deletion are performed.
    """
    image = crop_rgba.convert("RGBA")
    width, height = image.size
    if width <= 0 or height <= 0:
        return Image.new("RGBA", (1, 1), (0, 0, 0, 0))

    red, green, blue, alpha = image.split()
    seed = estimate_key_seed_rgb(image.tobytes(), width, height)

    if seed is None:
        candidate_image = alpha.point(lambda value: 255 if value < 16 else 0)
    else:
        seed_r, seed_g, seed_b = seed
        max_rb = ImageChops.lighter(red, blue)
        dominance = ImageChops.subtract(green, max_rb)

        masks = [
            dominance.point(lambda value: 255 if value >= 24 else 0),
            green.point(lambda value: 255 if value >= max(88, seed_g - 105) else 0),
            ImageChops.difference(red, Image.new("L", image.size, seed_r)).point(
                lambda value: 255 if value <= 150 else 0
            ),
            ImageChops.difference(green, Image.new("L", image.size, seed_g)).point(
                lambda value: 255 if value <= 150 else 0
            ),
            ImageChops.difference(blue, Image.new("L", image.size, seed_b)).point(
                lambda value: 255 if value <= 150 else 0
            ),
        ]
        candidate_image = masks[0]
        for mask in masks[1:]:
            candidate_image = ImageChops.darker(candidate_image, mask)
        transparent_source = alpha.point(lambda value: 255 if value < 16 else 0)
        candidate_image = ImageChops.lighter(candidate_image, transparent_source)

    # A scanline flood fill is considerably quicker than a Python deque entry
    # for every green pixel. Each contiguous horizontal run is consumed once;
    # adjacent rows are searched with a one-pixel overlap for 8-way connectivity.
    candidates = bytearray(candidate_image.tobytes())
    background = bytearray(width * height)
    stack: list[int] = []

    for x in range(width):
        if candidates[x]:
            stack.append(x)
        if height > 1:
            index = (height - 1) * width + x
            if candidates[index]:
                stack.append(index)
    for y in range(1, max(1, height - 1)):
        index = y * width
        if candidates[index]:
            stack.append(index)
        if width > 1:
            index = y * width + width - 1
            if candidates[index]:
                stack.append(index)

    while stack:
        index = stack.pop()
        if not candidates[index]:
            continue

        y, x = divmod(index, width)
        row_start = y * width
        left = x
        while left > 0 and candidates[row_start + left - 1]:
            left -= 1
        right = x
        while right + 1 < width and candidates[row_start + right + 1]:
            right += 1

        for run_x in range(left, right + 1):
            run_index = row_start + run_x
            candidates[run_index] = 0
            background[run_index] = 1

        search_left = max(0, left - 1)
        search_right = min(width - 1, right + 1)
        for neighbour_y in (y - 1, y + 1):
            if neighbour_y < 0 or neighbour_y >= height:
                continue
            neighbour_row = neighbour_y * width
            scan_x = search_left
            while scan_x <= search_right:
                neighbour_index = neighbour_row + scan_x
                if candidates[neighbour_index]:
                    stack.append(neighbour_index)
                    while scan_x <= search_right and candidates[neighbour_row + scan_x]:
                        scan_x += 1
                else:
                    scan_x += 1

    background_image = Image.frombytes(
        "L", (width, height), bytes(255 if value else 0 for value in background)
    )
    opaque_alpha = ImageChops.multiply(alpha, ImageChops.invert(background_image))

    # Build a one-pixel outer ring around keyed transparency. Only those
    # adjacent foreground pixels are eligible for a restrained green despill.
    dilated_background = background_image.filter(ImageFilter.MaxFilter(3))
    boundary_ring = ImageChops.subtract(dilated_background, background_image)
    boundary_ring = ImageChops.multiply(boundary_ring, opaque_alpha)

    max_rb = ImageChops.lighter(red, blue)
    green_excess = ImageChops.subtract(green, max_rb)
    reduction = green_excess.point(
        lambda value: min(22, int(round(value * 0.28))) if value >= 22 else 0
    )
    green_channel_valid = green.point(lambda value: 255 if value >= 95 else 0)
    reduction = ImageChops.multiply(reduction, green_channel_valid)
    cleaned_green = ImageChops.subtract(green, reduction)
    final_green = Image.composite(cleaned_green, green, boundary_ring)

    return Image.merge("RGBA", (red, final_green, blue, opaque_alpha))


def find_opaque_bbox(image: Image.Image, padding: int = 0) -> tuple[int, int, int, int]:
    """Find alpha bounds using Pillow's optimized channel bounding-box code."""
    width, height = image.size
    bbox = image.getchannel("A").getbbox()
    if bbox is None:
        return (0, 0, width, height)
    left, top, right, bottom = bbox
    return (
        max(0, left - padding),
        max(0, top - padding),
        min(width, right + padding),
        min(height, bottom + padding),
    )


def fit_sprite_preserve_aspect(
    clean_rgba: Image.Image,
    target_w: int,
    target_h: int,
    align_bottom: bool = True,
    bbox_padding: int = 3,
) -> Image.Image:
    """Crop foreground bounds and uniformly fit it to the target sprite canvas."""
    if target_w <= 0 or target_h <= 0:
        raise ValueError("Sprite target dimensions must be positive")

    bbox = find_opaque_bbox(clean_rgba, padding=bbox_padding)
    cropped = clean_rgba.crop(bbox)
    source_w, source_h = cropped.size
    if source_w <= 0 or source_h <= 0 or cropped.getchannel("A").getbbox() is None:
        return Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))

    scale = min(target_w / float(source_w), target_h / float(source_h))
    resized_w = max(1, min(target_w, int(round(source_w * scale))))
    resized_h = max(1, min(target_h, int(round(source_h * scale))))
    # Pillow's RGBa mode stores premultiplied-alpha channels. Resampling in
    # this mode prevents transparent green/black pixels from bleeding into
    # the visible silhouette; no lossy RGB dilation is needed.
    premultiplied = cropped.convert("RGBa")
    resized = premultiplied.resize(
        (resized_w, resized_h),
        resample=Image.Resampling.LANCZOS,
    ).convert("RGBA")

    canvas = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    paste_x = (target_w - resized_w) // 2
    paste_y = target_h - resized_h if align_bottom else (target_h - resized_h) // 2
    canvas.alpha_composite(resized, (paste_x, paste_y))
    return canvas


def pack_rgba_to_565(image: Image.Image) -> list[int]:
    """Convert RGBA to row-major RGB565, using 0xF81F for transparent pixels."""
    rgba = image.convert("RGBA")
    raw = rgba.tobytes()
    pixels = [TRANS_KEY_565] * (rgba.width * rgba.height)
    for i in range(rgba.width * rgba.height):
        offset = i * 4
        if raw[offset + 3] < 128:
            continue
        pixels[i] = rgb_to_565(raw[offset], raw[offset + 1], raw[offset + 2])
    return pixels


def pack_rgb_to_565(image: Image.Image) -> list[int]:
    """Convert a fully opaque RGB image to row-major RGB565."""
    rgb = image.convert("RGB")
    raw = rgb.tobytes()
    pixels = [0] * (rgb.width * rgb.height)
    for i in range(rgb.width * rgb.height):
        offset = i * 3
        pixels[i] = rgb_to_565(raw[offset], raw[offset + 1], raw[offset + 2])
    return pixels


def mean_opaque_color(
    image: Image.Image,
    y_start: int,
    y_end: int,
    sample_step: int = 3,
) -> tuple[int, int, int]:
    """Calculate an alpha-aware average RGB color for a vertical image region."""
    rgba = image.convert("RGBA")
    raw = rgba.tobytes()
    width, height = rgba.size
    y_start = max(0, min(height, y_start))
    y_end = max(y_start + 1, min(height, y_end))
    sr = sg = sb = count = 0

    for y in range(y_start, y_end, max(1, sample_step)):
        row = y * width
        for x in range(0, width, max(1, sample_step)):
            offset = (row + x) * 4
            if raw[offset + 3] >= 128:
                sr += raw[offset]
                sg += raw[offset + 1]
                sb += raw[offset + 2]
                count += 1

    if count == 0:
        return (72, 76, 84)
    return (sr // count, sg // count, sb // count)


def make_blurred_room_backplate(clean_room: Image.Image) -> Image.Image:
    """Create a full-screen, non-green, softly blurred room-matched backdrop.

    The backdrop is generated off-device. It contains a muted wall-to-floor
    color gradient sampled from the actual room artwork, plus a cover-scaled,
    low-opacity version of that same cleaned artwork. A Gaussian blur softens
    the result. The sharp full room shell is rendered separately above it.
    """
    target_w, target_h = ROOM_BG_W, ROOM_BG_H
    bbox = find_opaque_bbox(clean_room, padding=8)
    room = clean_room.crop(bbox)

    source_h = room.height
    top_color = mean_opaque_color(room, 0, max(1, int(source_h * 0.55)))
    bottom_color = mean_opaque_color(room, int(source_h * 0.42), source_h)

    # Create a full-canvas wall/floor color wash. Subtle horizontal falloff
    # provides depth without introducing a hard vignette or black corners.
    gradient = bytearray(target_w * target_h * 3)
    for y in range(target_h):
        t = y / float(max(1, target_h - 1))
        base = tuple(
            (top_color[c] * (1.0 - t)) + (bottom_color[c] * t)
            for c in range(3)
        )
        for x in range(target_w):
            horizontal = abs((x - (target_w - 1) * 0.5) / max(1.0, target_w * 0.5))
            light = 0.90 + (0.10 * (1.0 - horizontal))
            # Keep the blurred layer understated so the crisp shell remains
            # the visual focus and the HUD retains good contrast.
            offset = (y * target_w + x) * 3
            gradient[offset] = clamp_u8(base[0] * 0.72 * light)
            gradient[offset + 1] = clamp_u8(base[1] * 0.72 * light)
            gradient[offset + 2] = clamp_u8(base[2] * 0.72 * light)

    background = Image.frombytes("RGB", (target_w, target_h), bytes(gradient)).convert("RGBA")

    # Cover-scale the complete room silhouette while preserving its aspect
    # ratio. Cropping is intentional only for this blurred background layer;
    # the sharp room shell is exported separately with no artwork cropping.
    scale = max(target_w / float(room.width), target_h / float(room.height))
    cover_w = max(target_w, int(round(room.width * scale)))
    cover_h = max(target_h, int(round(room.height * scale)))
    cover = room.resize((cover_w, cover_h), Image.Resampling.LANCZOS)
    cover_x = (target_w - cover_w) // 2
    cover_y = (target_h - cover_h) // 2

    layer = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    layer.alpha_composite(cover, (cover_x, cover_y))
    alpha = layer.getchannel("A").point(lambda value: (value * 78) // 255)
    layer.putalpha(alpha)

    composite = Image.alpha_composite(background, layer).convert("RGB")
    composite = composite.filter(ImageFilter.GaussianBlur(radius=ROOM_BG_BLUR_RADIUS))
    composite = ImageEnhance.Color(composite).enhance(0.82)
    composite = ImageEnhance.Brightness(composite).enhance(1.04)
    return composite


def make_fallback_backplate(room_slot: int) -> Image.Image:
    """Create a neutral full-screen backdrop when non-strict fallback is used."""
    palettes = (
        ((88, 82, 74), (142, 112, 82)),
        ((84, 80, 72), (126, 96, 70)),
        ((86, 82, 80), (146, 132, 118)),
        ((58, 64, 76), (112, 120, 132)),
    )
    top, bottom = palettes[room_slot % len(palettes)]
    rows = bytearray(ROOM_BG_W * ROOM_BG_H * 3)
    for y in range(ROOM_BG_H):
        t = y / float(max(1, ROOM_BG_H - 1))
        color = tuple(int(top[c] * (1.0 - t) + bottom[c] * t) for c in range(3))
        for x in range(ROOM_BG_W):
            offset = (y * ROOM_BG_W + x) * 3
            rows[offset:offset + 3] = bytes(color)
    return Image.frombytes("RGB", (ROOM_BG_W, ROOM_BG_H), bytes(rows))


def gen_fallback_sprite(prefix: str, global_idx: int, width: int, height: int) -> list[int]:
    """Generate a restrained RGB565 placeholder for non-strict local builds."""
    data = [TRANS_KEY_565] * (width * height)
    cx = width // 2
    cy = height // 2

    if prefix == "SPR_ROOM":
        room_idx = global_idx % 4
        wall_colors = ((226, 224, 218), (228, 216, 194), (218, 206, 198), (64, 72, 84))
        floor_colors = ((184, 142, 98), (148, 108, 72), (196, 186, 174), (218, 224, 232))
        wall = wall_colors[room_idx]
        floor = floor_colors[room_idx]
        for y in range(6, height - 5):
            for x in range(8, width - 8):
                dx = abs(x - cx) / max(1.0, width * 0.43)
                dy = (y - height * 0.54) / max(1.0, height * 0.37)
                if dy < 0 and dx + abs(dy) <= 1:
                    color = wall if x < cx else tuple(clamp_u8(c * 0.86) for c in wall)
                    data[y * width + x] = rgb_to_565(*color)
                elif dy >= 0 and dx + dy <= 1:
                    data[y * width + x] = rgb_to_565(*floor)
        return data

    if prefix == "SPR_UI":
        palette = (
            (46, 224, 78), (38, 208, 200), (150, 235, 52),
            (240, 148, 36), (232, 52, 58), (225, 232, 242),
            (110, 165, 245), (250, 210, 65), (72, 185, 245),
        )
        red, green, blue = palette[global_idx % len(palette)]
        for y in range(height):
            dy = abs(y - cy)
            half_width = max(0, int((cx - 2) * (1.0 - dy / max(1, cy))))
            for x in range(max(0, cx - half_width), min(width, cx + half_width + 1)):
                shade = 1.12 if x < cx else 0.80
                data[y * width + x] = rgb_to_565(
                    clamp_u8(red * shade),
                    clamp_u8(green * shade),
                    clamp_u8(blue * shade),
                )
        return data

    if prefix == "SPR_SIM":
        skin = (238, 194, 164)
        hair = (54, 38, 28)
        clothing = (44, 104, 174)
        for y in range(2, height):
            for x in range(2, width - 2):
                dx = abs(x - cx) / max(1.0, width * 0.34)
                if y < int(height * 0.25):
                    dy = (y - height * 0.12) / max(1.0, height * 0.12)
                    if dx * dx + dy * dy <= 1:
                        data[y * width + x] = rgb_to_565(*(hair if y < height * 0.10 else skin))
                elif y < int(height * 0.60) and dx < 0.72:
                    data[y * width + x] = rgb_to_565(*clothing)
                elif 0.12 < dx < 0.72:
                    data[y * width + x] = rgb_to_565(38, 48, 64)
        return data

    palette = (
        (206, 214, 224), (178, 132, 88), (104, 144, 192),
        (224, 216, 198), (84, 158, 128), (128, 138, 156),
    )
    color = palette[global_idx % len(palette)]
    for y in range(height // 3, height - 2):
        for x in range(3, width - 3):
            shade = 0.96 if x < cx else 0.78
            data[y * width + x] = rgb_to_565(*(clamp_u8(c * shade) for c in color))
    return data


def pixels565_to_rgba(pixels: Sequence[int], width: int, height: int) -> Image.Image:
    """Convert a fallback RGB565 sprite to RGBA for backdrop generation."""
    raw = bytearray(width * height * 4)
    for i, value in enumerate(pixels):
        offset = i * 4
        if value == TRANS_KEY_565:
            raw[offset:offset + 4] = b"\x00\x00\x00\x00"
        else:
            r, g, b = rgb565_to_rgb(value)
            raw[offset:offset + 4] = bytes((r, g, b, 255))
    return Image.frombytes("RGBA", (width, height), bytes(raw))


def find_sheet_file(asset_dir: Path, stem: str) -> Path | None:
    """Find one sheet file, preferring PNG and rejecting ambiguous duplicates."""
    matches = [
        path for path in asset_dir.iterdir()
        if path.is_file()
        and path.stem.lower() == stem.lower()
        and path.suffix.lower() in SUPPORTED_EXTENSIONS
    ] if asset_dir.exists() else []

    if len(matches) > 1:
        names = ", ".join(sorted(path.name for path in matches))
        raise AssetBuildError(f"Ambiguous files for {stem}: {names}")
    return matches[0] if matches else None


def discover_sheet_sets(asset_dir: Path, base_name: str) -> list[Path]:
    """Discover consecutive numbered variants _1.._N (or one unnumbered sheet).

    A missing index is an error rather than silently truncating the content set.
    This catches mistakes such as _1, _2, _4 where _3 was accidentally omitted.
    """
    pattern = re.compile(rf"^{re.escape(base_name)}_(\d+)$", re.IGNORECASE)
    numbered: dict[int, Path] = {}

    if asset_dir.exists():
        for path in asset_dir.iterdir():
            if not path.is_file() or path.suffix.lower() not in SUPPORTED_EXTENSIONS:
                continue
            match = pattern.match(path.stem)
            if not match:
                continue
            index = int(match.group(1))
            if index < 1:
                raise AssetBuildError(f"Numbered sheets must start at _1: {path.name}")
            if index in numbered:
                raise AssetBuildError(
                    f"Duplicate numbered sheet _{index} for {base_name}: "
                    f"{numbered[index].name} and {path.name}"
                )
            numbered[index] = path

    if numbered:
        highest = max(numbered)
        missing = [index for index in range(1, highest + 1) if index not in numbered]
        if missing:
            missing_text = ", ".join(str(index) for index in missing)
            raise AssetBuildError(
                f"Non-consecutive variants for {base_name}; missing: {missing_text}"
            )
        return [numbered[index] for index in range(1, highest + 1)]

    shared = find_sheet_file(asset_dir, base_name)
    return [shared] if shared is not None else []


def crop_sheet_cell(
    sheet: Image.Image,
    spec: SheetSpec,
    local_index: int,
) -> Image.Image:
    """Extract one cell with a small green gutter to avoid adjacent-cell bleed."""
    width, height = sheet.size
    row = local_index // spec.cols
    col = local_index % spec.cols

    # Use proportional boundaries rather than integer cell_w/cell_h. In
    # particular, 2048 / 3 is not an integer: this covers the final two
    # right/bottom pixels instead of silently dropping them.
    cell_left = int(round(col * width / float(spec.cols)))
    cell_right = int(round((col + 1) * width / float(spec.cols)))
    cell_top = int(round(row * height / float(spec.rows)))
    cell_bottom = int(round((row + 1) * height / float(spec.rows)))
    cell_w = cell_right - cell_left
    cell_h = cell_bottom - cell_top

    # Room art needs nearly all of each cell. Furniture/sprite cells use a
    # slightly wider gutter to protect against adjacent sheet artwork.
    inset_ratio = 0.0045 if spec.fit_mode == "room_shell" else 0.010
    inset_x = max(2, int(round(cell_w * inset_ratio)))
    inset_y = max(2, int(round(cell_h * inset_ratio)))

    left = cell_left + inset_x
    top = cell_top + inset_y
    right = cell_right - inset_x
    bottom = cell_bottom - inset_y
    if right <= left or bottom <= top:
        raise AssetBuildError(f"Invalid crop bounds in {spec.base_name}, cell {local_index}")
    return sheet.crop((left, top, right, bottom)).convert("RGBA")


def validate_sheet_image(path: Path, spec: SheetSpec, reference_size: tuple[int, int] | None) -> tuple[int, int]:
    """Validate file decoding, grid suitability and consistency across sets."""
    try:
        with Image.open(path) as source:
            source.verify()
        with Image.open(path) as source:
            width, height = source.size
            source.load()
    except Exception as exc:  # Pillow reports multiple format-specific errors.
        raise AssetBuildError(f"Cannot decode {path}: {exc}") from exc

    if width < spec.cols or height < spec.rows:
        raise AssetBuildError(
            f"Invalid dimensions for {path.name}: {width}x{height}; "
            f"canvas is too small for a {spec.rows}x{spec.cols} grid"
        )
    if reference_size is not None and (width, height) != reference_size:
        raise AssetBuildError(
            f"All numbered {spec.base_name} sheets must have identical dimensions; "
            f"{path.name} is {width}x{height}, expected {reference_size[0]}x{reference_size[1]}"
        )
    return width, height


def quality_set_map(set_count: int) -> list[int]:
    """Resolve five quality tiers to available numbered visual sets."""
    if set_count < 1:
        return [0] * len(QUALITY_LEVELS)
    return [min(level, set_count - 1) for level in range(len(QUALITY_LEVELS))]


def write_pixel_values(file_obj, pixels: Sequence[int], indent: str = "        ") -> None:
    """Write initializer values at a compiler- and diff-friendly line width."""
    for start in range(0, len(pixels), VALUES_PER_LINE):
        chunk = pixels[start:start + VALUES_PER_LINE]
        file_obj.write(indent)
        file_obj.write(", ".join(f"0x{value:04X}u" for value in chunk))
        file_obj.write(",\n")


def write_sprite_array_start(file_obj, prefix: str, count: int, width: int, height: int) -> None:
    file_obj.write("#ifdef GAME_ASSETS_DECLARATIONS_ONLY\n")
    file_obj.write(
        f"extern const uint16_t {prefix}_DATA[{count}][{width * height}];\n"
    )
    file_obj.write("#else\n")
    file_obj.write(
        f"const uint16_t {prefix}_DATA[{count}][{width * height}] = {{\n"
    )


def write_sprite_array_end(file_obj) -> None:
    file_obj.write("};\n#endif /* GAME_ASSETS_DECLARATIONS_ONLY */\n\n")


def write_header_prelude(file_obj) -> None:
    file_obj.write("/* Auto-generated by build_assets.py; do not edit by hand. */\n")
    file_obj.write(f"/* Generator version: {GENERATOR_VERSION} */\n")
    file_obj.write("/* Target: Mitac Mio C710, ARM920T/ARMv4T, Windows CE, RGB565. */\n")
    file_obj.write("#ifndef GAME_ASSETS_H\n#define GAME_ASSETS_H\n\n")
    file_obj.write("#include <stdint.h>\n\n")
    file_obj.write(f"#define ASSET_TRANSPARENT_565 0x{TRANS_KEY_565:04X}u\n")
    file_obj.write(f"#define ASSET_TRANSPARENT_SAFE_565 0x{TRANS_SAFE_565:04X}u\n")
    file_obj.write(f"#define ASSET_SCREEN_W {SCREEN_W}\n")
    file_obj.write(f"#define ASSET_SCREEN_H {SCREEN_H}\n")
    file_obj.write(f"#define ASSET_QUALITY_LEVEL_COUNT {len(QUALITY_LEVELS)}\n")
    for index, (macro_name, _display_name) in enumerate(QUALITY_LEVELS):
        file_obj.write(f"#define ASSET_QUALITY_{macro_name} {index}\n")
    file_obj.write("\n")
    file_obj.write(
        "static const char * const ASSET_QUALITY_NAMES[ASSET_QUALITY_LEVEL_COUNT] = {\n"
    )
    for _macro_name, display_name in QUALITY_LEVELS:
        file_obj.write(f'    "{display_name}",\n')
    file_obj.write("};\n\n")


def write_quality_metadata(file_obj, spec: SheetSpec, set_count: int) -> None:
    """Emit explicit tier-to-authored-set mappings for room/furniture sheets."""
    if not spec.quality_tiers:
        return
    mapping = quality_set_map(set_count)
    authored_tier_count = min(set_count, len(QUALITY_LEVELS))
    file_obj.write(
        f"#define {spec.prefix}_QUALITY_LEVEL_COUNT ASSET_QUALITY_LEVEL_COUNT\n"
    )
    file_obj.write(
        f"#define {spec.prefix}_QUALITY_AUTHORED_TIER_COUNT {authored_tier_count}\n"
    )
    file_obj.write(
        f"static const uint8_t {spec.prefix}_QUALITY_SET_MAP[ASSET_QUALITY_LEVEL_COUNT] = {{\n"
    )
    file_obj.write("    " + ", ".join(f"{value}u" for value in mapping) + "\n")
    file_obj.write("};\n\n")


def write_sprite_pixels(file_obj, pixels: Sequence[int]) -> None:
    file_obj.write("    {\n")
    write_pixel_values(file_obj, pixels)
    file_obj.write("    },\n")


def rgb_image_from_565_pixels(pixels: Sequence[int], width: int, height: int) -> Image.Image:
    """Convert fallback sprite pixels into an opaque preview for blur generation."""
    raw = bytearray(width * height * 4)
    for i, value in enumerate(pixels):
        offset = i * 4
        if value == TRANS_KEY_565:
            raw[offset:offset + 4] = b"\x00\x00\x00\x00"
        else:
            r, g, b = rgb565_to_rgb(value)
            raw[offset:offset + 4] = bytes((r, g, b, 255))
    return Image.frombytes("RGBA", (width, height), bytes(raw))


def prepare_asset_plan(asset_dir: Path, strict: bool) -> list[tuple[SheetSpec, list[Path | None], int]]:
    """Discover all sets and validate every sheet before writing any output."""
    plan: list[tuple[SheetSpec, list[Path | None], int]] = []
    errors: list[str] = []

    for spec in SHEETS:
        discovered = discover_sheet_sets(asset_dir, spec.base_name)
        if not discovered:
            errors.append(spec.base_name)
            if strict:
                continue
            # One fallback set is emitted; the generator never duplicates a
            # single authored sheet merely to pretend two sets exist.
            paths: list[Path | None] = [None]
        else:
            paths = list(discovered)

        reference_size = None
        for path in paths:
            if path is None:
                continue
            reference_size = validate_sheet_image(path, spec, reference_size)
        plan.append((spec, paths, len(paths)))

    if strict and errors:
        raise AssetBuildError(
            "Strict mode: missing required sprite sheet categories: " + ", ".join(errors)
        )

    if len(plan) != len(SHEETS):
        raise AssetBuildError("Asset plan is incomplete; no header was written")
    return plan


def generate_header(asset_dir: Path, output_path: Path, strict: bool) -> dict[str, int | float]:
    """Generate the complete C header atomically and return build statistics."""
    room_backplate_cache.clear()
    plan = prepare_asset_plan(asset_dir, strict)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    temp_path: Path | None = None
    total_sprite_count = 0
    total_sprite_bytes = 0
    room_backdrop_count = 0
    room_backdrop_bytes = 0
    start_time = time.perf_counter()

    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            newline="\n",
            prefix=output_path.name + ".",
            suffix=".tmp",
            dir=str(output_path.parent),
            delete=False,
        ) as file_obj:
            temp_path = Path(file_obj.name)
            write_header_prelude(file_obj)

            for spec, set_paths, set_count in plan:
                sprite_count = spec.sprites_per_set * set_count
                sprite_pixels = spec.target_w * spec.target_h
                sprite_bytes = sprite_count * sprite_pixels * 2
                total_sprite_count += sprite_count
                total_sprite_bytes += sprite_bytes

                print(
                    f"[build_assets] {spec.prefix:11s}: {set_count} set(s), "
                    f"{sprite_count:3d} sprites @ {spec.target_w}x{spec.target_h}, "
                    f"{sprite_bytes / 1024.0:8.2f} KiB, mode={spec.fit_mode}"
                )

                file_obj.write(f"#define {spec.prefix}_W {spec.target_w}\n")
                file_obj.write(f"#define {spec.prefix}_H {spec.target_h}\n")
                file_obj.write(f"#define {spec.prefix}_SET_COUNT {set_count}\n")
                file_obj.write(f"#define {spec.prefix}_PER_SET {spec.sprites_per_set}\n")
                file_obj.write(f"#define {spec.prefix}_COUNT {sprite_count}\n")
                write_quality_metadata(file_obj, spec, set_count)
                write_sprite_array_start(
                    file_obj, spec.prefix, sprite_count, spec.target_w, spec.target_h
                )

                emitted = 0
                for set_index, sheet_path in enumerate(set_paths):
                    sheet_img: Image.Image | None = None
                    if sheet_path is not None:
                        with Image.open(sheet_path) as source:
                            sheet_img = source.convert("RGBA")

                    for local_index in range(spec.sprites_per_set):
                        global_index = set_index * spec.sprites_per_set + local_index
                        if global_index != emitted:
                            raise AssetBuildError(
                                f"Sprite index mismatch for {spec.prefix}: "
                                f"expected {emitted}, got {global_index}"
                            )

                        if sheet_img is None:
                            pixels = gen_fallback_sprite(
                                spec.prefix, global_index, spec.target_w, spec.target_h
                            )
                            fitted_for_backdrop = (
                                rgb_image_from_565_pixels(pixels, spec.target_w, spec.target_h)
                                if spec.prefix == "SPR_ROOM" else None
                            )
                        else:
                            cell = crop_sheet_cell(sheet_img, spec, local_index)
                            cleaned = key_and_clean_crop(cell)
                            fitted = fit_sprite_preserve_aspect(
                                cleaned,
                                spec.target_w,
                                spec.target_h,
                                align_bottom=(spec.fit_mode != "center_fit"),
                                bbox_padding=5 if spec.fit_mode == "room_shell" else 3,
                            )
                            pixels = pack_rgba_to_565(fitted)
                            fitted_for_backdrop = cleaned if spec.prefix == "SPR_ROOM" else None

                        if len(pixels) != sprite_pixels:
                            raise AssetBuildError(
                                f"Pixel count mismatch for {spec.prefix}[{global_index}]: "
                                f"{len(pixels)} != {sprite_pixels}"
                            )

                        write_sprite_pixels(file_obj, pixels)
                        emitted += 1

                        if spec.prefix == "SPR_ROOM":
                            if fitted_for_backdrop is None:
                                backplate = make_fallback_backplate(local_index)
                            else:
                                backplate = make_blurred_room_backplate(fitted_for_backdrop)
                            bg_pixels = pack_rgb_to_565(backplate)
                            if len(bg_pixels) != ROOM_BG_W * ROOM_BG_H:
                                raise AssetBuildError(
                                    f"Room background pixel count mismatch at {global_index}"
                                )
                            # Background index matches room-shell index exactly.
                            if set_index == 0 and local_index == 0:
                                file_obj.write("\n")
                            # Backplates are buffered until the room sprite array
                            # closes, then emitted into their own aligned array.
                            room_backplate_cache.append(bg_pixels)
                            room_backdrop_count += 1
                            room_backdrop_bytes += ROOM_BG_W * ROOM_BG_H * 2

                    if sheet_img is not None:
                        sheet_img.close()

                if emitted != sprite_count:
                    raise AssetBuildError(
                        f"Incomplete {spec.prefix} array: emitted {emitted}, expected {sprite_count}"
                    )
                write_sprite_array_end(file_obj)

                if spec.prefix == "SPR_ROOM":
                    file_obj.write(f"#define SPR_ROOM_BG_W {ROOM_BG_W}\n")
                    file_obj.write(f"#define SPR_ROOM_BG_H {ROOM_BG_H}\n")
                    file_obj.write(f"#define SPR_ROOM_BG_SET_COUNT {set_count}\n")
                    file_obj.write("#define SPR_ROOM_BG_PER_SET SPR_ROOM_PER_SET\n")
                    file_obj.write(f"#define SPR_ROOM_BG_COUNT {room_backdrop_count}\n")
                    file_obj.write("#ifdef GAME_ASSETS_DECLARATIONS_ONLY\n")
                    file_obj.write(
                        f"extern const uint16_t SPR_ROOM_BG_DATA[{room_backdrop_count}]"
                        f"[{ROOM_BG_W * ROOM_BG_H}];\n"
                    )
                    file_obj.write("#else\n")
                    file_obj.write(
                        f"const uint16_t SPR_ROOM_BG_DATA[{room_backdrop_count}]"
                        f"[{ROOM_BG_W * ROOM_BG_H}] = {{\n"
                    )
                    for backplate in room_backplate_cache:
                        write_sprite_pixels(file_obj, backplate)
                    file_obj.write("};\n#endif /* GAME_ASSETS_DECLARATIONS_ONLY */\n\n")
                    file_obj.write(
                        "#define SPR_ROOM_BG_QUALITY_LEVEL_COUNT ASSET_QUALITY_LEVEL_COUNT\n"
                    )
                    file_obj.write(
                        f"#define SPR_ROOM_BG_QUALITY_AUTHORED_TIER_COUNT {min(set_count, len(QUALITY_LEVELS))}\n"
                    )
                    file_obj.write(
                        f"static const uint8_t SPR_ROOM_BG_QUALITY_SET_MAP"
                        f"[ASSET_QUALITY_LEVEL_COUNT] = {{\n    "
                        + ", ".join(f"{value}u" for value in quality_set_map(set_count))
                        + "\n};\n\n"
                    )

            file_obj.write("#endif /* GAME_ASSETS_H */\n")
            file_obj.flush()
            os.fsync(file_obj.fileno())

        if room_backdrop_count != next(
            spec.sprites_per_set * count
            for spec, _paths, count in plan if spec.prefix == "SPR_ROOM"
        ):
            raise AssetBuildError("Room-shell and blurred-backdrop indices are inconsistent")

        os.replace(temp_path, output_path)
        temp_path = None

    finally:
        if temp_path is not None:
            try:
                temp_path.unlink()
            except OSError:
                pass
        room_backplate_cache.clear()

    elapsed = time.perf_counter() - start_time
    return {
        "sprite_count": total_sprite_count,
        "sprite_bytes": total_sprite_bytes,
        "room_backdrop_count": room_backdrop_count,
        "room_backdrop_bytes": room_backdrop_bytes,
        "elapsed_seconds": elapsed,
        "output_bytes": output_path.stat().st_size,
    }


# The cache is populated in exact SPR_ROOM_DATA index order while the room
# sprite array is emitted. It is intentionally module-local to avoid holding
# unrelated sprite data in memory during the build.
room_backplate_cache: list[list[int]] = []


def parse_args(argv: Sequence[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate scalable RGB565 C assets for the Mitac Mio C710."
    )
    parser.add_argument(
        "--asset-dir", default=DEFAULT_ASSET_DIR,
        help="Directory containing numbered sprite sheets (default: assets)",
    )
    parser.add_argument(
        "--out", default=DEFAULT_OUT_HEADER,
        help="Generated C header path (default: game_assets.h)",
    )
    parser.add_argument(
        "--strict", action="store_true",
        help="Fail if any of the seven required sheet categories is missing; do not use fallbacks",
    )
    return parser.parse_args(argv)


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(argv)
    asset_dir = Path(args.asset_dir)
    output_path = Path(args.out)

    if not asset_dir.is_dir():
        print(f"[build_assets] ERROR: Asset directory does not exist: {asset_dir}", file=sys.stderr)
        return 2

    # Reset for repeatable programmatic invocations in the same interpreter.
    room_backplate_cache.clear()

    try:
        stats = generate_header(asset_dir, output_path, strict=args.strict)
    except (AssetBuildError, OSError, ValueError) as exc:
        print(f"[build_assets] ERROR: {exc}", file=sys.stderr)
        return 1

    print(
        f"[build_assets] Wrote {output_path} ({stats['sprite_count']} sprites, "
        f"{stats['sprite_bytes']:,} sprite bytes; "
        f"{stats['room_backdrop_count']} blurred room backplates, "
        f"{stats['room_backdrop_bytes']:,} bytes)."
    )
    print(
        f"[build_assets] Header size: {stats['output_bytes']:,} bytes; "
        f"generation time: {stats['elapsed_seconds']:.1f}s."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
