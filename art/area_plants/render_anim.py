#!/usr/bin/env python3
"""
Full animation frame & life-cycle generator for the three chosen plants:
  - biodome-c : Terrarium Bell-Gourd
  - rock-a    : Stone-Speckled Plum
  - willow-c  : Pearl-Drop Sea-Willow

Reuses engine3d.py and the exact forms/colours/lighting from out/ to produce
in out-anim/:
  - <name>-plant.png : 22 frames of 48x48 in one row (1056 x 48)
  - <name>-fruit.png : 10 frames of 48x24 in one row (480 x 24)
  - <name>-cycle.gif : 4x nearest-neighbour looping full life cycle
  - sheet-anim.png   : all frames of all 3 plants at 4x on place-tinted panels
  - NOTES.md         : brief notes on decisions for each plant
"""

import math
import os
import time
import numpy as np
from PIL import Image, ImageDraw, ImageFont

from engine3d import (
    Scene3D,
    bezier2,
    bezier3,
    catmull_rom,
    fbm3,
    noise3,
    normalize,
    rot_matrix,
    smin,
)

OUT_DIR = os.path.dirname(os.path.abspath(__file__))

# Hanging offsets of the 48x24 fruit sprite top-left relative to the 48x48 plant top-left:
# Left fruit: 10 px left of plant centre, 5 px below plant top edge -> (-10, +5)
# Right fruit: 10 px right of plant centre, 20 px below plant top edge -> (+10, +20)
HANG_LEFT_PX = (-10, 5)
HANG_RIGHT_PX = (10, 20)

# Because the 48x24 fruit rests on its bottom row (y_world = 0 of fruit):
# Placing a 48x24 fruit at (dx, dy) on a 48x48 plant maps fruit world (0, y_f)
# to plant world (dx, 24.0 - dy + y_f):
#   left  (dx=-10, dy=5)  -> plant world x = -10.0, y_base = 19.0
#   right (dx=+10, dy=20) -> plant world x = +10.0, y_base = 4.0
LEFT_WORLD_BASE = (float(HANG_LEFT_PX[0]), 24.0 - float(HANG_LEFT_PX[1]))    # (-10.0, 19.0)
RIGHT_WORLD_BASE = (float(HANG_RIGHT_PX[0]), 24.0 - float(HANG_RIGHT_PX[1]))  # (+10.0, 4.0)


PLACE_LIGHTING = {
    "biodome": {
        "key_color": (1.02, 1.03, 1.05),
        "sky_ambient": (0.30, 0.36, 0.42),
        "ground_ambient": (0.18, 0.16, 0.14),
    },
    "rock": {
        "key_color": (1.02, 1.02, 0.99),
        "sky_ambient": (0.32, 0.35, 0.34),
        "ground_ambient": (0.18, 0.18, 0.16),
    },
    "willow": {
        "key_color": (1.00, 1.03, 1.05),
        "sky_ambient": (0.25, 0.36, 0.41),
        "ground_ambient": (0.17, 0.21, 0.19),
    },
}

PLACE_TINTS = {
    "biodome": {
        "top": (54, 72, 86),
        "bot": (40, 54, 66),
        "brd": (76, 98, 114),
        "gnd": (32, 43, 52),
        "lbl": (218, 232, 240),
        "title": "1. The Biodomes — Terrarium Bell-Gourd (biodome-c)",
    },
    "rock": {
        "top": (66, 75, 67),
        "bot": (49, 57, 50),
        "brd": (92, 104, 92),
        "gnd": (39, 46, 40),
        "lbl": (226, 234, 224),
        "title": "2. The Grey Rock with the Stone Head — Stone-Speckled Plum (rock-a)",
    },
    "willow": {
        "top": (26, 62, 72),
        "bot": (18, 45, 54),
        "brd": (44, 92, 104),
        "gnd": (14, 36, 44),
        "lbl": (214, 238, 236),
        "title": "3. The Willow Garden in a Glass Sphere by the Sea — Pearl-Drop Sea-Willow (willow-c)",
    },
}


# ---------------------------------------------------------------------------
# Color & geometry interpolation helpers
# ---------------------------------------------------------------------------

def lerp(a, b, t):
    return a + (b - a) * t


def lerp_rgb(c0, c1, t):
    t = float(np.clip(t, 0.0, 1.0))
    return (
        c0[0] * (1.0 - t) + c1[0] * t,
        c0[1] * (1.0 - t) + c1[1] * t,
        c0[2] * (1.0 - t) + c1[2] * t,
    )


def wither_leaf_color(rgb, w):
    """Shift foliage naturally from healthy green -> yellow-olive -> dry tan -> dark brown."""
    if w <= 0.0:
        return rgb
    yellow = (0.52, 0.48, 0.22)
    brown = (0.36, 0.27, 0.17)
    dark_dry = (0.25, 0.20, 0.15)
    if w < 0.40:
        return lerp_rgb(rgb, yellow, w / 0.40 * 0.78)
    elif w < 0.78:
        c_mid = lerp_rgb(rgb, yellow, 0.78)
        return lerp_rgb(c_mid, brown, (w - 0.40) / 0.38)
    else:
        return lerp_rgb(brown, dark_dry, (w - 0.78) / 0.22)


def wither_stem_color(rgb, w):
    if w <= 0.0:
        return rgb
    dry = (0.30, 0.24, 0.17)
    return lerp_rgb(rgb, dry, min(1.0, w * 1.05))


def anchor_bottom_only(img, solid_thresh=140):
    """
    Shift ONLY vertically so the lowest solid pixel sits on the exact bottom row
    (y = H - 1). Preserves X anchoring 100% identically across all animation frames!
    """
    arr = np.asarray(img)
    alpha = arr[..., 3]
    ys = np.where(alpha >= solid_thresh)[0]
    if len(ys) == 0:
        ys = np.where(alpha > 12)[0]
    if len(ys) == 0:
        return img
    y_bot = int(ys.max())
    shift_y = (img.height - 1) - y_bot
    if shift_y == 0:
        return img
    out = Image.new("RGBA", img.size, (0, 0, 0, 0))
    out.paste(img, (0, shift_y))
    return out


# ===========================================================================
# FRUIT GEOMETRY & 10-FRAME FRUIT RENDERERS (48 x 24)
# ===========================================================================
# All three fruits are built so that at scale=1.0, frame 0 sits naturally with
# its bottom at y_base (y=0 in 48x24) and top stem at y_base + ~17.5, centered
# at x = 0.0. That way placing the 48x24 sprite at (-10, +5) or (+10, +20)
# aligns identically with the swelling fruit drawn on plant frames 10 and 14!

def _add_seed_pip(scene, kind, center, scale=1.0, split=False):
    """Shared seed/stone/pip used in Fruit frame 9 and Plant frame 0."""
    cx, cy, cz = center
    if kind == "biodome-c":
        # Smooth pale jade-cream teardrop gourd pip
        rx, ry, rz = 3.5 * scale, 2.5 * scale, 2.8 * scale
        def sdf(x, y, z):
            t = np.clip((x / rx + 1.0) * 0.5, 0.0, 1.0)
            w = 0.72 + 0.36 * np.sin(t * math.pi)
            d = (np.sqrt((x / rx) ** 2 + (y / (ry * w)) ** 2 + (z / rz) ** 2) - 1.0) * (2.4 * scale)
            if split:
                crack = np.sqrt((x / (1.8 * scale)) ** 2 + ((y - ry * 0.85) / (1.6 * scale)) ** 2 + (z / (3.0 * scale)) ** 2) - 1.0
                d = np.maximum(d, -crack * (1.5 * scale))
            return d
        def col(x, y, z, nx, ny, nz):
            n = fbm3(x * 0.8 + 1.0, y * 0.8, z * 0.8, 2)
            c0 = np.array([0.66, 0.74, 0.62], dtype=np.float32)
            c1 = np.array([0.84, 0.86, 0.74], dtype=np.float32)
            return c0 * (1.0 - n[..., None]) + c1 * n[..., None]
        scene.add_sdf_solid((cx, cy + ry * 0.92, cz), 5.2 * scale, sdf, col, rot=(0.08, 0.1, 0.12), spec=0.30, shininess=24.0, subsurface=0.18)

    elif kind == "rock-a":
        # Textured warm tan-brown plum stone/pit
        rx, ry, rz = 4.2 * scale, 2.8 * scale, 3.0 * scale
        def sdf(x, y, z):
            n = fbm3(x * 0.95 + 2.0, y * 0.95 + 5.0, z * 0.95, 2)
            d = (np.sqrt((x / rx) ** 2 + (y / ry) ** 2 + (z / rz) ** 2) - (1.0 + 0.10 * (n - 0.5))) * (2.6 * scale)
            if split:
                crack = np.sqrt((x / (1.8 * scale)) ** 2 + ((y - ry * 0.8) / (1.6 * scale)) ** 2 + (z / (3.2 * scale)) ** 2) - 1.0
                d = np.maximum(d, -crack * (1.5 * scale))
            return d
        def col(x, y, z, nx, ny, nz):
            n = fbm3(x * 0.9 + 4.0, y * 0.9, z * 0.9, 2)
            c0 = np.array([0.46, 0.34, 0.24], dtype=np.float32)
            c1 = np.array([0.64, 0.50, 0.36], dtype=np.float32)
            return c0 * (1.0 - n[..., None]) + c1 * n[..., None]
        scene.add_sdf_solid((cx, cy + ry * 0.92, cz), 5.8 * scale, sdf, col, rot=(0.08, 0.12, -0.08), spec=0.12, shininess=14.0, subsurface=0.05)

    else:  # willow-c
        # Glossy warm chestnut-cream pear pip
        rx, ry, rz = 3.4 * scale, 2.4 * scale, 2.7 * scale
        def sdf(x, y, z):
            t = np.clip((x / rx + 1.0) * 0.5, 0.0, 1.0)
            w = 0.65 + 0.42 * np.sin(t * math.pi)
            d = (np.sqrt((x / rx) ** 2 + (y / (ry * w)) ** 2 + (z / rz) ** 2) - 1.0) * (2.2 * scale)
            if split:
                crack = np.sqrt((x / (1.7 * scale)) ** 2 + ((y - ry * 0.85) / (1.5 * scale)) ** 2 + (z / (3.0 * scale)) ** 2) - 1.0
                d = np.maximum(d, -crack * (1.5 * scale))
            return d
        def col(x, y, z, nx, ny, nz):
            n = fbm3(x * 0.8 + 3.0, y * 0.8, z * 0.8, 2)
            c0 = np.array([0.56, 0.42, 0.28], dtype=np.float32)
            c1 = np.array([0.78, 0.66, 0.48], dtype=np.float32)
            return c0 * (1.0 - n[..., None]) + c1 * n[..., None]
        scene.add_sdf_solid((cx, cy + ry * 0.92, cz), 5.0 * scale, sdf, col, rot=(0.08, 0.1, 0.10), spec=0.35, shininess=26.0, subsurface=0.14)


def add_fruit_object(
    scene,
    kind,
    base_pos,
    scale=1.0,
    state="ripe",
    with_stem=True,
    add_glow_light=False,
    flip_tilt=False,
):
    """
    Unified 3D fruit builder supporting every life-cycle state:
      - "green"      : small unripe green fruit (plant frames 9, 13)
      - "swelling"   : swelling nearly-ripe fruit (plant frames 10, 14)
      - "ripe"       : fruit frame 0 (freshly ripe, also hanging on plant)
      - "deep_ripe"  : fruit frame 1 (a touch deeper in colour)
      - "overripe"   : fruit frame 2 (softening & starting to spot)
      - "rot1"       : fruit frame 3 (soft & brown-spotted)
      - "rot2"       : fruit frame 4 (shrivelled & dark)
      - "bite1"      : fruit frame 5 (bitten once)
      - "bite2"      : fruit frame 6 (half eaten)
      - "bite3"      : fruit frame 7 (mostly eaten)
      - "core"       : fruit frame 8 (core or stone left)
      - "seed"       : fruit frame 9 (just the seed/stone/pip)

    base_pos = (bx, by, bz) is the BOTTOM-CENTER resting point of the fruit!
    """
    bx, by, bz = float(base_pos[0]), float(base_pos[1]), float(base_pos[2])

    if state == "seed":
        _add_seed_pip(scene, kind, (bx, by, bz), scale=scale, split=False)
        return

    # State shape modifiers (squat/slump when rotting)
    sx, sy, sz = 1.0, 1.0, 1.0
    wrinkle = 0.0
    if state == "deep_ripe":
        sx, sy = 1.02, 0.99
    elif state == "overripe":
        sx, sy = 1.05, 0.92
        wrinkle = 0.25
    elif state == "rot1":
        sx, sy = 1.08, 0.78
        wrinkle = 0.65
    elif state == "rot2":
        sx, sy, sz = 0.80, 0.54, 0.80
        wrinkle = 1.25

    # Core-only frame (fruit frame 8)
    if state == "core":
        if kind == "rock-a":
            # Prominent textured plum stone with tiny shreds of dark-plum skin/pulp & stem
            _add_seed_pip(scene, "rock-a", (bx, by + 0.5 * scale, bz), scale=1.22 * scale, split=False)
            # Tiny remnant pulp blob on left side of stone
            def pulp_sdf(x, y, z):
                return (np.sqrt((x / (2.2 * scale)) ** 2 + (y / (1.8 * scale)) ** 2 + (z / (2.0 * scale)) ** 2) - 1.0) * (1.8 * scale)
            scene.add_sdf_solid(
                (bx - 3.0 * scale, by + 2.6 * scale, bz + 0.4 * scale), 3.4 * scale, pulp_sdf,
                lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array([0.74, 0.56, 0.36], dtype=np.float32), (len(x), 3)),
                spec=0.22, subsurface=0.20,
            )
            s_pts = bezier2([bx, by + 5.6 * scale, bz], [bx + 0.6 * scale, by + 8.5 * scale, bz], [bx + 1.8 * scale, by + 10.2 * scale, bz], n=7)
            scene.add_tube(s_pts, [0.9 * scale, 0.55 * scale], color=(0.38, 0.35, 0.28), spec=0.06)
            return
        else:
            # Solid, unmistakable eaten gourd/pear core (solid capsule waist + wider top/bottom caps!)
            core_h = 11.8 * scale
            def core_sdf(x, y, z):
                # Vertical capsule waist so it NEVER pinches out!
                yc = np.clip(y, 2.2 * scale, core_h - 2.2 * scale)
                d_waist = np.sqrt(x * x + (y - yc) ** 2 + z * z) - (2.35 * scale)
                d_bot = (np.sqrt((x / (4.0 * scale)) ** 2 + ((y - 1.9 * scale) / (2.2 * scale)) ** 2 + (z / (3.8 * scale)) ** 2) - 1.0) * (2.2 * scale)
                d_top = (np.sqrt((x / (3.6 * scale)) ** 2 + ((y - (core_h - 1.8 * scale)) / (2.2 * scale)) ** 2 + (z / (3.5 * scale)) ** 2) - 1.0) * (2.2 * scale)
                return smin(d_waist, np.minimum(d_bot, d_top), k=1.2 * scale)
            flesh_c = np.array([0.84, 0.90, 0.78], dtype=np.float32) if kind == "biodome-c" else np.array([0.94, 0.86, 0.66], dtype=np.float32)
            skin_c = np.array([0.38, 0.66, 0.54], dtype=np.float32) if kind == "biodome-c" else np.array([0.86, 0.64, 0.40], dtype=np.float32)
            def core_col(x, y, z, nx, ny, nz):
                h = np.clip(y / core_h, 0.0, 1.0)
                is_end = (h < 0.22) | (h > 0.80)
                col = np.where(is_end[..., None], skin_c, flesh_c)
                # Two crisp visible seeds/pips nestled in the core waist
                seed_spot = np.exp(-(((x - 0.85 * scale) ** 2 + (y - core_h * 0.45) ** 2) / (1.35 * scale) ** 2))
                seed_spot += np.exp(-(((x + 0.95 * scale) ** 2 + (y - core_h * 0.56) ** 2) / (1.35 * scale) ** 2))
                sc_rgb = np.array([0.42, 0.30, 0.18], dtype=np.float32)
                sm = np.clip(seed_spot, 0.0, 1.0)[..., None] * 0.82
                return col * (1.0 - sm) + sc_rgb * sm
            scene.add_sdf_solid((bx, by + 0.2 * scale, bz), 13.0 * scale, core_sdf, core_col, spec=0.26, shininess=18.0, subsurface=0.22)
            s_pts = bezier2([bx, by + core_h * 0.92, bz], [bx - 0.5 * scale, by + core_h + 2.0 * scale, bz], [bx - 1.6 * scale, by + core_h + 3.0 * scale, bz], n=7)
            stem_c = (0.24, 0.46, 0.34) if kind == "biodome-c" else (0.44, 0.48, 0.34)
            scene.add_tube(s_pts, [0.90 * scale, 0.55 * scale], color=stem_c, spec=0.08)
            return

    # ------------------------------------------------------------------
    # Full / Rotting / Bitten / Unripe 3D Fruit Body
    # ------------------------------------------------------------------
    tilt_sgn = -1.0 if flip_tilt else 1.0

    if kind == "biodome-c":
        # Plump translucent celadon-jade bell-gourd (~16 x 17 px at scale=1.0)
        body_h = 15.2 * scale * sy
        cy = by + body_h * 0.50
        rot = (0.08, 0.10 * tilt_sgn, 0.05 * tilt_sgn)
        flesh_rgb = np.array([0.84, 0.93, 0.86], dtype=np.float32)

        def base_sdf(x, y, z):
            xs = x / sx
            ys = y / sy
            zs = z / sz
            d_belly = np.sqrt((xs / (7.0 * scale)) ** 2 + ((ys + 1.9 * scale) / (5.8 * scale)) ** 2 + (zs / (6.8 * scale)) ** 2) - 1.0
            d_neck = np.sqrt((xs / (4.1 * scale)) ** 2 + ((ys - 3.3 * scale) / (4.3 * scale)) ** 2 + (zs / (4.1 * scale)) ** 2) - 1.0
            d = smin(d_belly * (5.6 * scale), d_neck * (3.8 * scale), k=2.7 * scale)
            ang = np.arctan2(zs, xs)
            flute = 0.14 * scale * np.cos(6.0 * ang) * np.clip(1.0 - (ys / (7.8 * scale)) ** 2, 0.0, 1.0)
            return d - flute

        def base_color(x, y, z, nx, ny, nz):
            h = np.clip((y / (7.8 * scale * sy) + 1.0) * 0.5, 0.0, 1.0)
            n = fbm3(x * 0.28 + 1.5, y * 0.28 + 4.3, z * 0.28, octaves=2)
            if state == "green":
                c_bot = np.array([0.28, 0.56, 0.36], dtype=np.float32)
                c_top = np.array([0.20, 0.46, 0.32], dtype=np.float32)
                col = c_bot * (1.0 - h[..., None]) + c_top * h[..., None]
            elif state == "swelling":
                c_bot = np.array([0.48, 0.74, 0.58], dtype=np.float32)
                c_top = np.array([0.30, 0.58, 0.46], dtype=np.float32)
                col = c_bot * (1.0 - h[..., None]) + c_top * h[..., None]
            else:
                jade_neck = np.array([0.36, 0.66, 0.56], dtype=np.float32)
                dew_belly = np.array([0.66, 0.86, 0.76], dtype=np.float32)
                blush = np.array([0.88, 0.84, 0.72], dtype=np.float32)
                if state == "deep_ripe":
                    jade_neck = np.array([0.28, 0.58, 0.48], dtype=np.float32)
                    dew_belly = np.array([0.58, 0.80, 0.68], dtype=np.float32)
                    blush = np.array([0.92, 0.78, 0.58], dtype=np.float32)
                col = dew_belly * (1.0 - h[..., None]) + jade_neck * h[..., None]
                belly_m = np.exp(-(((h - 0.30) / 0.28) ** 2))
                col = col * (1.0 - 0.38 * belly_m[..., None]) + blush * (0.38 * belly_m[..., None])
            return col * (0.94 + 0.10 * n[..., None])

        def base_emissive(x, y, z, nx, ny, nz):
            if state in ("green", "rot1", "rot2"):
                return np.zeros((len(x), 3), dtype=np.float32)
            mult = 0.55 if state in ("swelling", "overripe") else 1.0
            center_glow = np.power(np.clip(nz, 0.0, 1.0), 1.5) * np.exp(-((y / (7.6 * scale * sy) + 0.20) / 0.58) ** 2)
            return np.array([0.13, 0.21, 0.17], dtype=np.float32) * (center_glow * mult)[..., None]

        spec_v, shine_v, sss_v = 0.68, 42.0, 0.38
        stem_top_y = cy + 7.2 * scale * sy
        stem_color = (0.24, 0.46, 0.34)
        glow_col = (0.55, 0.88, 0.78)

    elif kind == "rock-a":
        # Plump granite-speckled dusky-violet plum (~18 x 16 px at scale=1.0)
        body_h = 14.0 * scale * sy
        cy = by + body_h * 0.50
        rot = (0.10, 0.16 * tilt_sgn, -0.05 * tilt_sgn)
        flesh_rgb = np.array([0.86, 0.72, 0.44], dtype=np.float32)

        def base_sdf(x, y, z):
            rx_p = 8.3 * scale * sx
            ry_p = 6.9 * scale * sy
            rz_p = 7.6 * scale * sz
            nx = x / rx_p
            ny = y / ry_p
            nz = z / rz_p
            cleft = 0.055 * np.exp(-(((nx - 0.22) / 0.24) ** 2)) * (nz > 0.0) * np.clip(1.0 - ny * ny, 0.0, 1.0)
            taper = 1.0 + 0.06 * ny
            r = np.sqrt((nx / taper) ** 2 + ny * ny + (nz / taper) ** 2)
            return (r - (1.0 - cleft)) * (6.4 * scale)

        def base_color(x, y, z, nx, ny, nz):
            h = np.clip((y / (6.9 * scale * sy) + 1.0) * 0.5, 0.0, 1.0)
            mottle = fbm3(x * 0.32 + 4.1, y * 0.32 + 8.3, z * 0.32, octaves=2)
            speck_n = noise3(x * 1.25 + 11.2, y * 1.25 + 3.7, z * 1.25 + 5.1)
            speck = np.power(np.clip((speck_n - 0.56) / 0.44, 0.0, 1.0), 1.35)
            dark_speck = np.power(np.clip((0.32 - speck_n) / 0.32, 0.0, 1.0), 1.8)

            if state == "green":
                c0 = np.array([0.36, 0.48, 0.24], dtype=np.float32)
                c1 = np.array([0.48, 0.58, 0.28], dtype=np.float32)
                col = c0 * (1.0 - h[..., None]) + c1 * h[..., None]
                return col * (0.90 + 0.18 * mottle[..., None])
            elif state == "swelling":
                c0 = np.array([0.46, 0.42, 0.36], dtype=np.float32)
                c1 = np.array([0.58, 0.44, 0.46], dtype=np.float32)
                bloom = np.array([0.70, 0.70, 0.66], dtype=np.float32)
                col = c0 * (1.0 - h[..., None]) + c1 * h[..., None]
                col = col * (0.90 + 0.18 * mottle[..., None])
                return col * (1.0 - 0.42 * speck[..., None]) + bloom * (0.42 * speck[..., None])
            else:
                plum_deep = np.array([0.48, 0.30, 0.48], dtype=np.float32)
                plum_warm = np.array([0.68, 0.41, 0.55], dtype=np.float32)
                bloom = np.array([0.76, 0.74, 0.78], dtype=np.float32)
                if state == "deep_ripe":
                    plum_deep = np.array([0.38, 0.20, 0.42], dtype=np.float32)
                    plum_warm = np.array([0.58, 0.30, 0.48], dtype=np.float32)
                col = plum_deep * (1.0 - h[..., None]) + plum_warm * h[..., None]
                col = col * (0.88 + 0.22 * mottle[..., None])
                velvet = np.clip(1.0 - nz, 0.0, 1.0) * 0.20
                col = col * (1.0 - velvet[..., None]) + bloom * velvet[..., None]
                col = col * (1.0 - 0.62 * speck[..., None]) + bloom * (0.62 * speck[..., None])
                col = col * (1.0 - 0.28 * dark_speck[..., None])
                return col

        base_emissive = None
        spec_v, shine_v, sss_v = 0.36, 24.0, 0.26
        stem_top_y = cy + 6.4 * scale * sy
        stem_color = (0.40, 0.37, 0.31)
        glow_col = None

    else:  # willow-c
        # Graceful opalescent cream-apricot pear-drop (~15 x 17 px at scale=1.0)
        body_h = 15.6 * scale * sy
        cy = by + body_h * 0.50
        rot = (0.08, 0.10 * tilt_sgn, 0.05 * tilt_sgn)
        flesh_rgb = np.array([0.96, 0.93, 0.84], dtype=np.float32)

        def base_sdf(x, y, z):
            xs = x / sx
            ys = y / sy
            zs = z / sz
            d_drop = np.sqrt((xs / (6.6 * scale)) ** 2 + ((ys + 2.1 * scale) / (6.0 * scale)) ** 2 + (zs / (6.5 * scale)) ** 2) - 1.0
            d_neck = np.sqrt((xs / (3.6 * scale)) ** 2 + ((ys - 3.4 * scale) / (4.8 * scale)) ** 2 + (zs / (3.6 * scale)) ** 2) - 1.0
            return smin(d_drop * (5.6 * scale), d_neck * (3.5 * scale), k=3.2 * scale)

        def base_color(x, y, z, nx, ny, nz):
            h = np.clip((y / (8.2 * scale * sy) + 1.0) * 0.5, 0.0, 1.0)
            n = fbm3(x * 0.30 + 3.7, y * 0.25 + 1.9, z * 0.30, octaves=2)
            if state == "green":
                c0 = np.array([0.40, 0.56, 0.36], dtype=np.float32)
                c1 = np.array([0.52, 0.66, 0.44], dtype=np.float32)
                col = c0 * (1.0 - h[..., None]) + c1 * h[..., None]
            elif state == "swelling":
                c0 = np.array([0.74, 0.72, 0.52], dtype=np.float32)
                c1 = np.array([0.58, 0.68, 0.46], dtype=np.float32)
                col = c0 * (1.0 - h[..., None]) + c1 * h[..., None]
            else:
                apricot = np.array([0.96, 0.70, 0.44], dtype=np.float32)
                pearl_cream = np.array([0.98, 0.89, 0.69], dtype=np.float32)
                sage_neck = np.array([0.62, 0.74, 0.50], dtype=np.float32)
                if state == "deep_ripe":
                    apricot = np.array([0.94, 0.56, 0.30], dtype=np.float32)
                    pearl_cream = np.array([0.96, 0.78, 0.52], dtype=np.float32)
                    sage_neck = np.array([0.56, 0.66, 0.40], dtype=np.float32)
                t_mid = np.clip(h / 0.62, 0.0, 1.0)[..., None]
                t_top = np.clip((h - 0.60) / 0.40, 0.0, 1.0)[..., None]
                col = apricot * (1.0 - t_mid) + pearl_cream * t_mid
                col = col * (1.0 - t_top) + sage_neck * t_top
            return col * (0.94 + 0.10 * n[..., None])

        def base_emissive(x, y, z, nx, ny, nz):
            if state in ("green", "rot1", "rot2"):
                return np.zeros((len(x), 3), dtype=np.float32)
            mult = 0.50 if state in ("swelling", "overripe") else 1.0
            h = np.clip((y / (8.2 * scale * sy) + 1.0) * 0.5, 0.0, 1.0)
            glow = np.power(np.clip(nz, 0.0, 1.0), 1.25) * np.exp(-((h - 0.32) / 0.38) ** 2)
            return np.array([0.28, 0.19, 0.09], dtype=np.float32) * (glow * mult)[..., None]

        spec_v, shine_v, sss_v = 0.58, 38.0, 0.35
        stem_top_y = cy + 7.5 * scale * sy
        stem_color = (0.44, 0.50, 0.34)
        glow_col = (0.98, 0.80, 0.52)

    # Bite cavity SDFs (3D CSG subtraction for frames 5, 6, 7!)
    def bite_sdf(x, y, z):
        if state == "bite1":
            # Clean bite carved out of upper-right side
            bx1, by1, bz1, br1 = 5.4 * scale, 1.6 * scale, 1.8 * scale, 4.9 * scale
            scallop = 0.22 * scale * np.sin(y * 1.4)
            return np.sqrt((x - bx1) ** 2 + (y - by1) ** 2 + (z - bz1) ** 2) - (br1 + scallop)
        elif state == "bite2":
            # Half-eaten: large bite across right half + upper right
            d1 = np.sqrt((x - 4.4 * scale) ** 2 + (y - 1.5 * scale) ** 2 + (z - 1.2 * scale) ** 2) - 6.3 * scale
            d2 = np.sqrt((x - 4.8 * scale) ** 2 + (y + 3.2 * scale) ** 2 + (z - 1.0 * scale) ** 2) - 5.2 * scale
            return np.minimum(d1, d2)
        elif state == "bite3":
            # Mostly eaten: bitten heavily from both right and upper-left, leaving bottom/core chunk
            d1 = np.sqrt((x - 3.6 * scale) ** 2 + (y - 0.6 * scale) ** 2 + (z - 0.5 * scale) ** 2) - 6.6 * scale
            d2 = np.sqrt((x + 5.2 * scale) ** 2 + (y - 3.0 * scale) ** 2 + (z - 0.8 * scale) ** 2) - 5.4 * scale
            d3 = np.sqrt((x - 0.2 * scale) ** 2 + (y - 5.8 * scale) ** 2 + (z - 0.5 * scale) ** 2) - 4.8 * scale
            return np.minimum(np.minimum(d1, d2), d3)
        return np.full_like(x, 1e4)

    def final_sdf(x, y, z):
        d = base_sdf(x, y, z)
        if wrinkle > 0.0:
            wn = fbm3(x * 0.55 + 2.3, y * 0.55 + 1.1, z * 0.55 + 4.7, octaves=3)
            d = d - (wn - 0.52) * (wrinkle * 1.8 * scale)
        if state in ("bite1", "bite2", "bite3"):
            d = np.maximum(d, -bite_sdf(x, y, z))
        return d

    def final_color(x, y, z, nx, ny, nz):
        col = base_color(x, y, z, nx, ny, nz)

        # Rotting bruise spots & browning
        if state == "overripe":
            sp = fbm3(x * 0.42 + 7.1, y * 0.42 + 2.4, z * 0.42 + 1.3, octaves=2)
            # Add 3 distinct organic bruise spots so overripe reads clearly vs deep_ripe!
            spot = np.clip((sp - 0.52) / 0.22, 0.0, 1.0)
            spot = np.maximum(spot, np.exp(-(((x - 2.6 * scale) ** 2 + (y + 1.4 * scale) ** 2) / (2.5 * scale) ** 2)))
            spot = np.maximum(spot, np.exp(-(((x + 3.2 * scale) ** 2 + (y - 1.8 * scale) ** 2) / (2.1 * scale) ** 2)))
            bruise = np.array([0.40, 0.29, 0.16], dtype=np.float32)
            dull_tint = np.array([0.62, 0.54, 0.34], dtype=np.float32)
            col = col * 0.80 + dull_tint * 0.20
            col = col * (1.0 - 0.68 * spot[..., None]) + bruise * (0.68 * spot[..., None])
        elif state == "rot1":
            sp = fbm3(x * 0.44 + 7.1, y * 0.44 + 2.4, z * 0.44 + 1.3, octaves=3)
            spot = np.clip((sp - 0.44) / 0.30, 0.0, 1.0)
            dull = np.array([0.42, 0.36, 0.22], dtype=np.float32)
            rot_dark = np.array([0.26, 0.20, 0.13], dtype=np.float32)
            col = col * 0.42 + dull * 0.58
            col = col * (1.0 - 0.72 * spot[..., None]) + rot_dark * (0.72 * spot[..., None])
        elif state == "rot2":
            sp = fbm3(x * 0.55 + 3.1, y * 0.55 + 5.2, z * 0.55, octaves=3)
            c_dark = np.array([0.20, 0.16, 0.12], dtype=np.float32)
            c_mott = np.array([0.32, 0.25, 0.17], dtype=np.float32)
            col = c_dark * (1.0 - sp[..., None]) + c_mott * sp[..., None]

        # Juicy inner flesh inside bite cavities (with crisp shaded bite rim!)
        if state in ("bite1", "bite2", "bite3"):
            db = bite_sdf(x, y, z)
            in_bite = np.clip((0.60 * scale - db) / (0.45 * scale), 0.0, 1.0)
            # Subtle shaded skin-lip right at the cut boundary so bite reads clearly on pale fruits too
            lip = np.exp(-(((db - 0.48 * scale) / (0.32 * scale)) ** 2))
            flesh_tex = 0.92 + 0.12 * noise3(x * 1.1, y * 1.1, z * 1.1)
            flesh_col = flesh_rgb * flesh_tex[..., None]
            # Show hint of inner pit/seed in half-eaten / mostly-eaten bites
            if state in ("bite2", "bite3"):
                pit_r = np.sqrt((x / (2.6 * scale)) ** 2 + ((y + 0.5 * scale) / (3.1 * scale)) ** 2)
                pit_m = np.clip((1.0 - pit_r) * 3.0, 0.0, 1.0) * in_bite
                pit_c = np.array([0.48, 0.34, 0.20], dtype=np.float32)
                flesh_col = flesh_col * (1.0 - pit_m[..., None]) + pit_c * pit_m[..., None]
            col = col * (1.0 - in_bite[..., None]) + flesh_col * in_bite[..., None]
            col = col * (1.0 - 0.30 * lip[..., None])

        return col

    # Specular & subsurface decay when rotting
    if state == "overripe":
        spec_v *= 0.65
    elif state == "rot1":
        spec_v *= 0.28
        sss_v *= 0.35
    elif state == "rot2":
        spec_v *= 0.12
        sss_v = 0.05

    scene.add_sdf_solid(
        (bx, cy, bz),
        bound_radius=11.0 * scale,
        sdf_fn=final_sdf,
        color_fn=final_color,
        emissive_fn=base_emissive if state not in ("bite2", "bite3") else None,
        rot=rot,
        spec=spec_v,
        shininess=shine_v,
        subsurface=sss_v,
        rim_strength=0.80,
    )

    # Calyx cap for biodome-c bell-gourd (unless eaten away in bite3 or heavily shrivelled)
    if kind == "biodome-c" and state not in ("bite3", "rot2"):
        cap_c = np.array([bx, stem_top_y, bz + 0.2 * scale], dtype=np.float32)
        cap_col = (0.26, 0.34, 0.22) if state in ("rot1", "overripe") else (0.24, 0.48, 0.36)
        scene.add_sdf_solid(
            cap_c, 3.2 * scale,
            lambda x, y, z: (np.sqrt((x / (2.6 * scale)) ** 2 + (y / (1.1 * scale)) ** 2 + (z / (2.6 * scale)) ** 2) - 1.0) * (1.4 * scale),
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array(cap_col, dtype=np.float32), (len(x), 3)),
            rot=rot, spec=0.14, shininess=16.0,
        )

    # Short neat stem (drooping/shrivelled when rotting, absent on bite3)
    if with_stem and state not in ("bite3",):
        if state in ("rot1", "rot2"):
            s_pts = bezier2(
                [bx, stem_top_y - 0.2 * scale, bz],
                [bx + 1.0 * scale, stem_top_y + 1.0 * scale, bz],
                [bx + 2.2 * scale, stem_top_y + 0.3 * scale, bz],
                n=7,
            )
            sc_c = (0.26, 0.22, 0.16)
        else:
            s_dir = -1.0 if kind == "biodome-c" else 1.0
            s_pts = bezier2(
                [bx, stem_top_y - 0.1 * scale, bz + 0.2 * scale],
                [bx + s_dir * 0.4 * scale, stem_top_y + 1.8 * scale, bz + 0.2 * scale],
                [bx + s_dir * 1.4 * scale, stem_top_y + 2.5 * scale, bz],
                n=8,
            )
            sc_c = stem_color
        scene.add_tube(s_pts, [0.92 * scale, 0.56 * scale], color=sc_c, spec=0.10)

    if add_glow_light and glow_col is not None and state in ("ripe", "deep_ripe", "swelling"):
        scene.add_point_light((bx, cy, bz), color=glow_col, radius=20.0 * scale, intensity=0.38)


FRUIT_STATES = [
    "ripe",       # 0: ripe, freshly fallen (also how it looks hanging on plant)
    "deep_ripe",  # 1: fully ripe, a touch deeper in colour
    "overripe",   # 2: overripe, starting to soften and spot
    "rot1",       # 3: rotting (soft and brown-spotted)
    "rot2",       # 4: rotting (shrivelled and dark)
    "bite1",      # 5: bitten once
    "bite2",      # 6: half eaten
    "bite3",      # 7: mostly eaten
    "core",       # 8: core or stone left
    "seed",       # 9: just the seed, stone, or pip
]


def render_fruit_frame(kind, frame_idx):
    """Render one 48x24 RGBA fruit frame, centred horizontally, resting on bottom row."""
    place = "biodome" if kind.startswith("biodome") else ("rock" if kind.startswith("rock") else "willow")
    pl = PLACE_LIGHTING[place]
    sc = Scene3D(48, 24, ss=5, y_bottom=0.0)
    state = FRUIT_STATES[frame_idx]
    add_fruit_object(sc, kind, (0.0, 0.35, 0.0), scale=0.96, state=state, with_stem=True)
    img = sc.render(
        key_color=pl["key_color"],
        sky_ambient=pl["sky_ambient"],
        ground_ambient=pl["ground_ambient"],
        ground_ao=False,
        shadow_strength=0.22,
        shadow_scale=0.50,
        ao_strength=0.24,
    )
    return anchor_bottom_only(img, solid_thresh=140)


# ===========================================================================
# SHARED REGROWING FRUIT STAGE HELPER (plant frames 7..10 & 11..14)
# ===========================================================================

def _add_regrow_stage(scene, kind, base_world, stem_tip_world, stage, is_right=False):
    """
    Draw fruit regrowth stages on the grown plant:
      stage 1 (frames 7, 11)  : small tight bud at the stem tip
      stage 2 (frames 8, 12)  : open flower blossom at the stem tip
      stage 3 (frames 9, 13)  : small green unripe fruit hanging below stem tip
      stage 4 (frames 10, 14) : swelling nearly-ripe fruit in the EXACT hanging spot
                                so fruit 0 replaces it seamlessly!
    """
    bx, by = base_world
    tx, ty, tz = stem_tip_world

    if stage == 1:
        # Tight closed botanical bud
        bud_c = (0.34, 0.62, 0.46) if kind == "biodome-c" else ((0.64, 0.28, 0.24) if kind == "rock-a" else (0.72, 0.78, 0.56))
        def bud_sdf(x, y, z):
            return (np.sqrt((x / 2.2) ** 2 + (y / 2.9) ** 2 + (z / 2.2) ** 2) - 1.0) * 2.2
        scene.add_sdf_solid(
            (tx, ty - 1.8, tz + 0.5), 3.8, bud_sdf,
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array(bud_c, dtype=np.float32), (len(x), 3)),
            spec=0.24, shininess=22.0, subsurface=0.25,
        )

    elif stage == 2:
        # Open flower blossom
        if kind == "biodome-c":
            scene.add_blossom((tx, ty - 2.2, tz + 1.2), radius=4.2, n_petals=5, tilt_x=0.18,
                              petal_color=(0.90, 0.94, 0.92), petal_tip=(0.96, 0.98, 0.97), center_color=(0.74, 0.84, 0.44))
        elif kind == "rock-a":
            scene.add_blossom((tx, ty - 2.0, tz + 1.2), radius=4.1, n_petals=5, tilt_x=0.18,
                              petal_color=(0.78, 0.24, 0.22), petal_tip=(0.90, 0.38, 0.30), center_color=(0.88, 0.78, 0.30))
        else:  # willow-c
            scene.add_blossom((tx, ty - 2.2, tz + 1.2), radius=4.2, n_petals=5, tilt_x=0.18,
                              petal_color=(0.90, 0.88, 0.72), petal_tip=(0.96, 0.94, 0.82), center_color=(0.86, 0.72, 0.36),
                              emissive=(0.12, 0.10, 0.04))

    elif stage == 3:
        # Small firm green unripe fruit hanging cleanly from the stem tip (~55% size)
        s = 0.54
        top_offset = 14.5 * s
        add_fruit_object(
            scene, kind, (bx, ty - top_offset + 0.5, tz + 0.5),
            scale=s, state="green", with_stem=False, flip_tilt=is_right,
        )

    elif stage == 4:
        # Swelling nearly-ripe fruit in the EXACT hanging position of fruit 0 (~88% size)
        s = 0.88
        # Keep bottom/center matched tightly to where fruit 0 (scale 0.96) lands at base_world
        add_fruit_object(
            scene, kind, (bx, by + 1.0, tz + 0.5),
            scale=s, state="swelling", with_stem=False, add_glow_light=(kind == "willow-c"), flip_tilt=is_right,
        )


# ===========================================================================
# SHARED SEEDLING FRAME 0 BUILDER (split seed + tiny shoot)
# ===========================================================================

def _build_seedling_frame0(sc, kind):
    """Frame 0: the fruit's seed/stone/pip just split open with a tiny fresh sprout."""
    # Tiny speck of soil/pebble/turf directly under the seed (anchored on bottom row y=0)
    if kind == "biodome-c":
        g_col = (0.30, 0.23, 0.18)
        shoot_c0, shoot_c1 = (0.24, 0.54, 0.36), (0.42, 0.74, 0.50)
    elif kind == "rock-a":
        g_col = (0.42, 0.45, 0.42)
        shoot_c0, shoot_c1 = (0.42, 0.54, 0.22), (0.60, 0.70, 0.26)
    else:
        g_col = (0.26, 0.45, 0.30)
        shoot_c0, shoot_c1 = (0.44, 0.62, 0.44), (0.66, 0.80, 0.58)

    if kind == "biodome-c":
        def speck_sdf(x, y, z):
            d = np.sqrt((x / 5.5) ** 2 + ((y - 0.4) / 1.8) ** 2 + (z / 4.0) ** 2) - 1.0
            return np.maximum(d * 1.8, -(y - 0.1))

        sc.add_sdf_solid(
            (0.0, 0.6, -0.5), 7.0, speck_sdf,
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array(g_col, dtype=np.float32), (len(x), 3)),
            spec=0.05, subsurface=0.05,
        )

        # Split seed matching fruit frame 9!
        _add_seed_pip(sc, kind, (0.0, 0.4, 0.4), scale=0.98, split=True)

        # Tiny fresh pale-green sprout (~7 px total height, clearly smaller than frame 1!)
        stem = bezier2((0.0, 2.4, 0.6), (-0.3, 4.4, 0.8), (0.1, 6.2, 1.0), n=8)
        sc.add_tube(stem, [0.85, 0.55], color=shoot_c0, color_end=shoot_c1, spec=0.14, subsurface=0.28)
        sc.add_leaf((0.0, 5.5, 1.0), (-3.2, 7.6, 1.8), width=2.6, arch=0.8, droop=0.4, shape="ovate",
                    color_base=shoot_c0, color_tip=shoot_c1, vein_strength=0.06, spec=0.16, subsurface=0.30)
        sc.add_leaf((0.1, 5.7, 1.0), (3.2, 7.4, 1.8), width=2.5, arch=0.8, droop=0.4, shape="ovate",
                    color_base=shoot_c0, color_tip=shoot_c1, vein_strength=0.06, spec=0.16, subsurface=0.30)
    else:
        # Flat-grounded base pebble (rock-a) or green leaf/turf pad (willow-c) on world y = 0.0
        # so nothing ever pokes below the base!
        def base_pad_sdf(x, y, z):
            d = np.sqrt((x / 6.2) ** 2 + ((y - 0.3) / 2.2) ** 2 + (z / 4.4) ** 2) - 1.0
            return np.maximum(d * 2.0, -y)

        sc.add_sdf_solid(
            (0.0, 0.0, -0.3), 8.0, base_pad_sdf,
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array(g_col, dtype=np.float32), (len(x), 3))
            * (0.88 + 0.24 * fbm3(x * 0.6, y * 0.6, z * 0.6, 2)[..., None]),
            spec=0.05, subsurface=0.08,
        )

        # Split seed seated cleanly ON TOP of the base (never below y=0)
        _add_seed_pip(sc, kind, (0.0, 1.4, 0.5), scale=0.95, split=True)

        # Tiny fresh sprout emerging upward from the split seed (base >= y=3.2)
        stem = bezier2((0.0, 3.3, 0.7), (-0.3, 5.0, 0.9), (0.1, 6.6, 1.0), n=8)
        sc.add_tube(stem, [0.80, 0.52], color=shoot_c0, color_end=shoot_c1, spec=0.14, subsurface=0.28)
        sc.add_leaf((0.0, 6.0, 1.0), (-3.2, 8.0, 1.8), width=2.6, arch=0.8, droop=0.4, shape="ovate",
                    color_base=shoot_c0, color_tip=shoot_c1, vein_strength=0.06, spec=0.16, subsurface=0.30)
        sc.add_leaf((0.1, 6.2, 1.0), (3.2, 7.8, 1.8), width=2.5, arch=0.8, droop=0.4, shape="ovate",
                    color_base=shoot_c0, color_tip=shoot_c1, vein_strength=0.06, spec=0.16, subsurface=0.30)


# ===========================================================================
# PLANT 1: biodome-c — TERRARIUM BELL-GOURD (22 frames, 48x48)
# ===========================================================================

def render_biodome_c_frame(frame_idx):
    sc = Scene3D(48, 48, ss=5, y_bottom=0.0)
    pl = PLACE_LIGHTING["biodome"]

    if frame_idx == 0:
        _build_seedling_frame0(sc, "biodome-c")
    else:
        # Determine growth g in (0..1], wither w in [0..1], and fruit regrowth stages
        growth_table = {1: 0.32, 2: 0.47, 3: 0.62, 4: 0.78, 5: 0.90}
        g = growth_table.get(frame_idx, 1.0)
        w = 0.0
        if frame_idx >= 15:
            w = (frame_idx - 14) / 7.0  # 1/7 .. 7/7

        left_stage = (frame_idx - 6) if 7 <= frame_idx <= 10 else 0
        right_stage = (frame_idx - 10) if 11 <= frame_idx <= 14 else 0

        # Vertical collapse factor during withering
        collapse = 1.0 - 0.78 * (w ** 1.25)
        spread = 1.0 + 0.08 * math.sin(w * math.pi) - 0.35 * (w ** 1.6)
        sc_xy = g * spread
        sc_y = g * collapse

        # Soil base mound anchored at y=0
        soil_rx = lerp(5.5, 11.2, min(1.0, g * 1.15)) * (1.0 - 0.12 * w)
        soil_ry = lerp(2.0, 3.4, min(1.0, g * 1.15)) * (1.0 - 0.20 * w)
        def base_sdf(x, y, z):
            n = fbm3(x * 0.35 + 1.5, y * 0.35, z * 0.35, 2)
            d = np.sqrt((x / soil_rx) ** 2 + ((y - 0.5) / soil_ry) ** 2 + (z / (soil_rx * 0.68)) ** 2) - (1.0 + 0.10 * (n - 0.5))
            return np.maximum(d * 3.0, -(y - 0.1))
        sc.add_sdf_solid(
            (0.0, 1.4, -0.8), soil_rx + 3.0, base_sdf,
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array([0.29, 0.23, 0.19], dtype=np.float32), (len(x), 3))
            * (0.86 + 0.26 * fbm3(x * 0.5, y * 0.5, z * 0.5, 2)[..., None]),
            spec=0.05, shininess=10.0, subsurface=0.0,
        )

        # Broad glossy emerald rosette leaves with pale mint-white veins
        # Tall central pair starts right at frame 1 so 0->1->2->3->4->5->6 grows smoothly every step!
        rosette = [
            # (base, tip, width, arch, droop, ts, min_g, max_w)
            ((-1.0, 3.5, -2), (-12.5, 27.5, -3), 12.6, 3.0, 2.0, -0.02, 0.0, 0.78),
            ((1.0, 3.5, -2), (12.5, 28.0, -3), 12.6, 3.0, 2.0, -0.02, 0.0, 0.78),
            ((-1.5, 3.5, 1), (-16.5, 9.5, 5), 11.2, 2.5, 2.8, 0.02, 0.0, 1.01),
            ((1.5, 3.5, 1), (16.5, 10.0, 5), 11.2, 2.5, 2.8, 0.02, 0.0, 1.01),
            ((-2.0, 4.0, 0), (-20.0, 19.0, 1), 12.6, 3.2, 3.0, 0.01, 0.36, 0.92),
            ((2.0, 4.0, 0), (19.5, 18.0, 0.5), 12.2, 3.0, 3.0, 0.01, 0.36, 0.92),
            ((0.0, 3.5, 3), (-5.5, 14.5, 6.2), 10.5, 2.4, 2.4, 0.03, 0.55, 0.85),
            ((0.0, 3.5, 3), (6.0, 14.0, 6.2), 10.5, 2.4, 2.4, 0.03, 0.55, 0.85),
        ]
        for b, t, width_l, arch_l, droop_l, ts, min_g, max_w in rosette:
            if g < min_g or w > max_w:
                continue
            lf = min(1.0, (g - min_g) / max(0.28, 1.0 - min_g)) if min_g > 0 else 1.0
            wf_shrink = 1.0 - 0.52 * (w ** 1.4)
            bx_l, by_l, bz_l = b[0] * sc_xy, max(1.2, b[1] * sc_y), b[2]
            tx_l = t[0] * sc_xy * (0.65 + 0.35 * lf)
            # Leaves scale smoothly upward with g and droop toward ground as w -> 1
            ty_l = max(1.6, (t[1] * (0.20 + 0.80 * g) * (0.65 + 0.35 * lf)) * collapse - 10.0 * (w ** 1.3))
            tz_l = t[2]
            cb = wither_leaf_color((0.14 + ts, 0.37 + ts, 0.28 + ts), w)
            ct = wither_leaf_color((0.25 + ts, 0.52 + ts, 0.40 + ts), w)
            vc = wither_leaf_color((0.76, 0.88, 0.82), w * 0.9)
            sc.add_leaf(
                (bx_l, by_l, bz_l), (tx_l, ty_l, tz_l),
                width=width_l * (0.42 + 0.58 * lf) * wf_shrink,
                arch=arch_l * (1.0 - 0.7 * w),
                droop=droop_l + 4.5 * w,
                fold=0.22, cup=0.24,
                face_dir=(0.0, 0.45, 1.0), shape="broad",
                color_base=cb, color_tip=ct, vein_color=vc, vein_strength=0.34 * (1.0 - 0.5 * w),
                spec=0.22 * (1.0 - 0.75 * w), shininess=24.0, subsurface=0.24 * (1.0 - 0.7 * w),
            )

        # Twin arched emerald fruiting stems:
        # Left stem ends at world (-10.0, 35.8, 5.8) -> holds left fruit at LEFT_WORLD_BASE (-10.0, 19.0)
        # Right stem ends at world (+10.0, 20.8, 5.8) -> holds right fruit at RIGHT_WORLD_BASE (+10.0, 4.0)
        if g >= 0.30 and w < 0.96:
            st_f = min(1.0, (g - 0.14) / 0.86)
            c_st0 = wither_stem_color((0.18, 0.44, 0.32), w)
            c_st1 = wither_stem_color((0.28, 0.56, 0.40), w)

            # Left high arched stem (peaks cleanly around y=42.5 at full growth)
            l_p0 = (-1.2 * sc_xy, max(1.8, 6.0 * sc_y), 1.0)
            l_p1 = (-5.5 * sc_xy * st_f, max(3.5, (36.0 * st_f) * collapse - 4.0 * w), 2.8)
            l_p2 = (-12.5 * sc_xy * st_f, max(3.8, (48.0 * st_f) * collapse - 8.0 * w), 5.0)
            l_p3 = (-10.0 * sc_xy * st_f, max(2.2, (35.8 * st_f) * collapse - 10.0 * w), 5.8)
            stem_l = bezier3(l_p0, l_p1, l_p2, l_p3, n=16)
            sc.add_tube(stem_l, np.linspace(1.8, 0.95, len(stem_l)) * (0.65 + 0.35 * st_f) * (1.0 - 0.35 * w), color=c_st0, color_end=c_st1, spec=0.18 * (1.0 - 0.7 * w), subsurface=0.20 * (1.0 - w))

            # Right lower arched stem
            r_p0 = (1.2 * sc_xy, max(1.8, 6.0 * sc_y), 1.0)
            r_p1 = (6.5 * sc_xy * st_f, max(3.0, (24.0 * st_f) * collapse - 3.0 * w), 3.0)
            r_p2 = (12.5 * sc_xy * st_f, max(3.2, (28.5 * st_f) * collapse - 6.0 * w), 5.2)
            r_p3 = (10.0 * sc_xy * st_f, max(2.0, (20.8 * st_f) * collapse - 7.0 * w), 5.8)
            stem_r = bezier3(r_p0, r_p1, r_p2, r_p3, n=16)
            sc.add_tube(stem_r, np.linspace(1.7, 0.95, len(stem_r)) * (0.65 + 0.35 * st_f) * (1.0 - 0.35 * w), color=c_st0, color_end=c_st1, spec=0.18 * (1.0 - 0.7 * w), subsurface=0.20 * (1.0 - w))

            # Central floral shoot with crisp white greenhouse blossoms (fading as it withers)
            if g >= 0.72 and w < 0.55:
                fl_f = min(1.0, (g - 0.68) / 0.32)
                fl_top = (1.5 * sc_xy, max(5.0, 35.5 * fl_f * collapse), 2.8)
                fl_stem = bezier2((0.0, max(2.0, 9.0 * sc_y), 0.8), (0.0, max(3.5, 22.0 * fl_f * collapse), 1.8), fl_top, n=10)
                sc.add_tube(fl_stem, [1.05, 0.62], color=c_st0, spec=0.14 * (1.0 - w))
                if w < 0.35:
                    pc = lerp_rgb((0.90, 0.92, 0.88), (0.68, 0.62, 0.48), w / 0.35)
                    sc.add_blossom((fl_top[0], fl_top[1] + 0.5, 3.6), radius=3.5 * fl_f * (1.0 - 0.3 * w), n_petals=5, tilt_x=0.15, petal_color=pc, petal_tip=pc)
                    if g >= 0.88:
                        sc.add_blossom((fl_top[0] - 3.0, fl_top[1] - 7.5, 3.6), radius=2.9 * (1.0 - 0.3 * w), n_petals=5, tilt_x=0.2, tilt_y=-0.2, petal_color=pc, petal_tip=pc)

        # Final dry collapsed heap at w >= 0.75 (frames 20-21)
        if w >= 0.72:
            hf = (w - 0.72) / 0.28
            def heap_sdf(x, y, z):
                n = fbm3(x * 0.55 + 2.0, y * 0.55 + 1.0, z * 0.55, 3)
                d = np.sqrt((x / (11.5 * (0.7 + 0.3 * hf))) ** 2 + ((y - 1.5) / (4.8 * (0.75 + 0.25 * hf))) ** 2 + (z / 7.0) ** 2) - (1.0 + 0.22 * (n - 0.5))
                return np.maximum(d * 3.5, -(y - 0.1))
            sc.add_sdf_solid(
                (0.0, 2.2, 0.5), 14.0, heap_sdf,
                lambda x, y, z, nx, ny, nz: (
                    np.array([0.24, 0.19, 0.14], dtype=np.float32) * (1.0 - fbm3(x * 0.6, y * 0.6, z * 0.6, 2)[..., None])
                    + np.array([0.38, 0.30, 0.20], dtype=np.float32) * fbm3(x * 0.6, y * 0.6, z * 0.6, 2)[..., None]
                ),
                spec=0.04, shininess=8.0, subsurface=0.0,
            )

        # Regrowing left / right fruit stages (frames 7-10, 11-14)
        if left_stage > 0:
            _add_regrow_stage(sc, "biodome-c", LEFT_WORLD_BASE, (-10.0, 35.8, 5.8), left_stage, is_right=False)
        if right_stage > 0:
            _add_regrow_stage(sc, "biodome-c", RIGHT_WORLD_BASE, (10.0, 20.8, 5.8), right_stage, is_right=True)

    img = sc.render(
        key_color=pl["key_color"],
        sky_ambient=pl["sky_ambient"],
        ground_ambient=pl["ground_ambient"],
        shadow_scale=0.65,
        ground_ao_height=3.6,
    )
    return anchor_bottom_only(img, solid_thresh=140)


# ===========================================================================
# PLANT 2: rock-a — STONE-SPECKLED PLUM (22 frames, 48x48)
# ===========================================================================

def render_rock_a_frame(frame_idx):
    sc = Scene3D(48, 48, ss=5, y_bottom=0.0)
    pl = PLACE_LIGHTING["rock"]

    if frame_idx == 0:
        _build_seedling_frame0(sc, "rock-a")
    else:
        growth_table = {1: 0.30, 2: 0.45, 3: 0.61, 4: 0.77, 5: 0.90}
        g = growth_table.get(frame_idx, 1.0)
        w = 0.0
        if frame_idx >= 15:
            w = (frame_idx - 14) / 7.0

        left_stage = (frame_idx - 6) if 7 <= frame_idx <= 10 else 0
        right_stage = (frame_idx - 10) if 11 <= frame_idx <= 14 else 0

        collapse = 1.0 - 0.76 * (w ** 1.25)
        sc_xy = g * (1.0 - 0.30 * (w ** 1.5))
        sc_y = g * collapse

        # Weathered mossy grey granite boulder sitting FLAT on world y = 0.0 (bottom row!)
        # Nothing sits below the rock; the woody trunk grows out of the top/back of the rock.
        rk_s = min(1.0, 0.42 + 0.58 * g) * (1.0 - 0.16 * (w ** 1.5))
        rk_w = 10.8 * rk_s
        rk_h = 10.5 * rk_s
        def rock_sdf(x, y, z):
            n = fbm3(x * 0.22 + 3.2, y * 0.22 + 1.4, z * 0.22 + 2.0, octaves=3)
            ny = y / max(rk_h, 2.0)
            w_r = rk_w * (1.0 - 0.24 * np.clip(ny, 0.0, 1.0))
            d = np.sqrt((x / w_r) ** 2 + ((y - rk_h * 0.12) / rk_h) ** 2 + (z / (rk_w * 0.80)) ** 2) - (1.0 + 0.14 * (n - 0.5))
            # Clip cleanly flat at world y = 0.0 (since center y = 0.0!)
            return np.maximum(d * 6.5, -y)

        moss_rgb = wither_leaf_color((0.35, 0.48, 0.22), w * 0.75)
        def rock_col(x, y, z, nx, ny, nz):
            n = fbm3(x * 0.36 + 6.1, y * 0.36 + 2.2, z * 0.36, octaves=3)
            sp = noise3(x * 1.4 + 3.0, y * 1.4, z * 1.4)
            granite_d = np.array([0.36, 0.38, 0.37], dtype=np.float32)
            granite_l = np.array([0.58, 0.60, 0.58], dtype=np.float32)
            moss_c = np.array(moss_rgb, dtype=np.float32)
            col = granite_d * (1.0 - n[..., None]) + granite_l * n[..., None]
            col = col * (0.90 + 0.20 * sp[..., None])
            moss_m = np.clip((ny - 0.36) * 2.2, 0.0, 1.0) * np.clip(n * 1.3 - 0.25, 0.0, 1.0)
            return col * (1.0 - moss_m[..., None]) + moss_c * moss_m[..., None]

        sc.add_sdf_solid((-2.0 * rk_s, 0.0, -1.5), rk_w + 5.5, rock_sdf, rock_col, spec=0.05, shininess=10.0, subsurface=0.0)

        # Gnarled woody creeper rooted INSIDE/BEHIND the upper rock shoulder (never below y=3.6!)
        c_wood0 = wither_stem_color((0.36, 0.34, 0.28), w)
        c_wood1 = wither_stem_color((0.44, 0.46, 0.26), w)
        stem_floor = max(3.6, rk_h * 0.52)

        if w < 0.94:
            def _pt(x, y, z):
                return (x * sc_xy, max(stem_floor, y * sc_y), z)

            root_y = max(stem_floor, rk_h * 0.62)
            main_pts = catmull_rom([
                (-1.2 * rk_s, root_y, -1.0),
                (-2.2 * sc_xy, max(root_y + 1.2, 13.5 * sc_y), 1.8),
                (-5.0 * sc_xy, max(stem_floor + 1.2, 23.0 * sc_y), 2.0),
                (-2.5 * sc_xy, max(stem_floor + 1.4, 34.0 * sc_y), 1.5),
                (3.0 * sc_xy, max(stem_floor + 1.2, 41.5 * sc_y), 1.2),
            ], samples_per_seg=9)
            sc.add_tube(main_pts, np.linspace(2.2, 1.1, len(main_pts)) * (0.55 + 0.45 * g) * (1.0 - 0.3 * w),
                        color=c_wood0, color_end=c_wood1, bark_freq=0.45, bark_amp=0.18, spec=0.05)

            # Left high fruiting bough reaching smoothly to (-10.0, 35.8, 5.4)
            if g >= 0.45:
                bf = min(1.0, (g - 0.40) / 0.55)
                bl_pts = catmull_rom([
                    _pt(-3.5, 30.0, 1.8),
                    (-10.5 * sc_xy * bf, max(stem_floor + 1.0, 39.0 * sc_y * bf), 3.6),
                    (-10.0 * sc_xy * bf, max(stem_floor + 0.8, 35.8 * sc_y * bf), 5.4),
                ], samples_per_seg=8)
                sc.add_tube(bl_pts, np.linspace(1.55, 0.88, len(bl_pts)) * (1.0 - 0.3 * w), color=c_wood0, color_end=c_wood1, spec=0.05)

            # Right lower fruiting bough reaching smoothly to (+10.0, 20.8, 5.4)
            if g >= 0.35:
                bf = min(1.0, (g - 0.30) / 0.60)
                br_pts = catmull_rom([
                    _pt(-2.0, 21.0, 2.2),
                    (6.0 * sc_xy * bf, max(stem_floor + 1.0, 24.5 * sc_y * bf), 3.8),
                    (10.0 * sc_xy * bf, max(stem_floor + 0.8, 20.8 * sc_y * bf), 5.4),
                ], samples_per_seg=8)
                sc.add_tube(br_pts, np.linspace(1.65, 0.88, len(br_pts)) * (1.0 - 0.3 * w), color=c_wood0, color_end=c_wood1, spec=0.05)

            # Extra upper-right canopy twig for balanced silhouette
            if g >= 0.62:
                bf = min(1.0, (g - 0.58) / 0.42)
                bu_pts = catmull_rom([
                    _pt(-1.0, 34.5, 1.4),
                    (8.0 * sc_xy * bf, max(stem_floor + 1.0, 37.5 * sc_y * bf), 1.6),
                    (14.5 * sc_xy * bf, max(stem_floor + 0.8, 34.5 * sc_y * bf), 1.8),
                ], samples_per_seg=7)
                sc.add_tube(bu_pts, np.linspace(1.4, 0.85, len(bu_pts)) * (1.0 - 0.3 * w), color=c_wood0, color_end=c_wood1, spec=0.05)

        # Bold yellow-green 5-lobed STAR creeper leaves (kept cleanly above y=0!)
        stars = [
            # (center, radius, tx, ty, spin, sh, min_g, max_w)
            ((-4.5, 14.0, 3.2), 7.2, 0.22, -0.15, 0.2, -0.01, 0.0, 0.88),
            ((4.0, 15.5, 3.0), 7.0, 0.22, 0.20, 0.7, 0.00, 0.22, 0.88),
            ((-13.0, 23.0, 2.0), 7.8, 0.20, -0.30, 0.4, 0.00, 0.36, 0.78),
            ((-2.5, 28.0, 1.0), 8.2, 0.18, 0.0, 0.9, 0.01, 0.48, 0.72),
            ((13.0, 29.0, 1.8), 7.8, 0.22, 0.28, 0.5, 0.02, 0.58, 0.72),
            ((-13.5, 37.0, 2.0), 8.0, 0.20, -0.22, 0.8, 0.02, 0.68, 0.64),
            ((4.5, 40.0, 1.4), 8.0, 0.16, 0.10, 0.3, 0.03, 0.74, 0.64),
            ((-3.5, 41.0, 1.8), 7.6, 0.16, -0.10, 0.6, 0.04, 0.82, 0.56),
        ]
        for c, rad, tx, ty, sp, sh, min_g, max_w in stars:
            if g < min_g or w > max_w:
                continue
            lf = min(1.0, (g - min_g) / max(0.26, 1.0 - min_g)) if min_g > 0 else min(1.0, g / 0.45)
            wf = 1.0 - 0.55 * (w ** 1.3)
            r_eff = rad * (0.45 + 0.55 * lf) * wf
            cx_s = c[0] * sc_xy
            # Keep star leaf bottom safely above y = 0.8 so leaves never dip below the rock base
            cy_s = max(r_eff + 1.0, c[1] * sc_y - 7.0 * (w ** 1.4))
            cc = wither_leaf_color((0.40 + sh, 0.51 + sh, 0.20 + sh * 0.4), w)
            ct = wither_leaf_color((0.56 + sh, 0.65 + sh, 0.23 + sh * 0.4), w)
            sc.add_star_leaf(
                (cx_s, cy_s, c[2]), radius=r_eff,
                n_lobes=5, tilt_x=tx + 0.45 * w, tilt_y=ty, spin=sp,
                color_center=cc, color_tip=ct, spec=0.09 * (1.0 - 0.7 * w), subsurface=0.24 * (1.0 - 0.7 * w),
            )

        # Two crisp muted crimson cave blossoms on mature healthy creeper
        if g >= 0.85 and w < 0.32:
            pc0 = lerp_rgb((0.78, 0.24, 0.22), (0.56, 0.32, 0.24), w / 0.32)
            pc1 = lerp_rgb((0.88, 0.36, 0.28), (0.62, 0.38, 0.28), w / 0.32)
            sc.add_blossom((11.5 * sc_xy, 36.0 * sc_y, 4.4), radius=3.2 * (1.0 - 0.3 * w), n_petals=5, tilt_x=0.2, tilt_y=0.2, petal_color=pc0, petal_tip=pc1)
            sc.add_blossom((-3.0 * sc_xy, 33.5 * sc_y, 4.4), radius=3.0 * (1.0 - 0.3 * w), n_petals=5, tilt_x=0.2, tilt_y=-0.15, petal_color=pc0, petal_tip=pc1)

        # Dry withered creeper heap draped across the rock, flat-grounded at world y = 0.0
        if w >= 0.70:
            hf = (w - 0.70) / 0.30
            def heap_sdf(x, y, z):
                n = fbm3(x * 0.58 + 1.0, y * 0.58 + 3.0, z * 0.58, 3)
                d = np.sqrt((x / (12.0 * (0.7 + 0.3 * hf))) ** 2 + ((y - 0.5) / (5.8 * (0.75 + 0.25 * hf))) ** 2 + (z / 7.5) ** 2) - (1.0 + 0.24 * (n - 0.5))
                return np.maximum(d * 3.2, -y)
            sc.add_sdf_solid(
                (0.5, 0.0, 2.0), 15.5, heap_sdf,
                lambda x, y, z, nx, ny, nz: (
                    np.array([0.25, 0.20, 0.14], dtype=np.float32) * (1.0 - fbm3(x * 0.65, y * 0.65, z * 0.65, 2)[..., None])
                    + np.array([0.39, 0.31, 0.21], dtype=np.float32) * fbm3(x * 0.65, y * 0.65, z * 0.65, 2)[..., None]
                ),
                spec=0.04, shininess=8.0, subsurface=0.0,
            )

        # Regrowing left / right fruit stages
        if left_stage > 0:
            _add_regrow_stage(sc, "rock-a", LEFT_WORLD_BASE, (-10.0, 35.8, 5.4), left_stage, is_right=False)
        if right_stage > 0:
            _add_regrow_stage(sc, "rock-a", RIGHT_WORLD_BASE, (10.0, 20.8, 5.4), right_stage, is_right=True)

    img = sc.render(
        key_color=pl["key_color"],
        sky_ambient=pl["sky_ambient"],
        ground_ambient=pl["ground_ambient"],
        shadow_scale=0.65,
        ground_ao_height=3.6,
    )
    return anchor_bottom_only(img, solid_thresh=140)


# ===========================================================================
# PLANT 3: willow-c — PEARL-DROP SEA-WILLOW (22 frames, 48x48)
# ===========================================================================

def render_willow_c_frame(frame_idx):
    sc = Scene3D(48, 48, ss=5, y_bottom=0.0)
    pl = PLACE_LIGHTING["willow"]

    if frame_idx == 0:
        _build_seedling_frame0(sc, "willow-c")
    else:
        growth_table = {1: 0.31, 2: 0.46, 3: 0.61, 4: 0.77, 5: 0.90}
        g = growth_table.get(frame_idx, 1.0)
        w = 0.0
        if frame_idx >= 15:
            w = (frame_idx - 14) / 7.0

        left_stage = (frame_idx - 6) if 7 <= frame_idx <= 10 else 0
        right_stage = (frame_idx - 10) if 11 <= frame_idx <= 14 else 0

        collapse = 1.0 - 0.78 * (w ** 1.25)
        sc_xy = g * (1.0 - 0.28 * (w ** 1.5))
        sc_y = g * collapse

        # Soft grassy turf & leaf-rosette base sitting FLAT on world y = 0.0 (bottom row!)
        # All stems emerge strictly from the top of this base (never poking below y = 0).
        tr_x = lerp(6.0, 10.2, min(1.0, g * 1.15)) * (1.0 - 0.10 * w)
        tr_y = lerp(2.6, 3.8, min(1.0, g * 1.15)) * (1.0 - 0.18 * w)
        turf_rgb = wither_leaf_color((0.28, 0.47, 0.31), w * 0.85)
        def turf_sdf(x, y, z):
            n = fbm3(x * 0.38 + 1.0, y * 0.38, z * 0.38, 2)
            d = np.sqrt((x / tr_x) ** 2 + ((y - 0.2) / tr_y) ** 2 + (z / (tr_x * 0.68)) ** 2) - (1.0 + 0.12 * (n - 0.5))
            # Flat bottom strictly on world y = 0.0 (since center y = 0.0!)
            return np.maximum(d * 2.8, -y)

        sc.add_sdf_solid(
            (0.0, 0.0, -0.3), tr_x + 3.5, turf_sdf,
            lambda x, y, z, nx, ny, nz: np.broadcast_to(np.array(turf_rgb, dtype=np.float32), (len(x), 3))
            * (0.86 + 0.26 * fbm3(x * 0.5, y * 0.5, z * 0.5, 2)[..., None]),
            spec=0.05, subsurface=0.14 * (1.0 - 0.7 * w),
        )

        c_cane0 = wither_stem_color((0.45, 0.49, 0.39), w)
        c_cane1 = wither_stem_color((0.52, 0.60, 0.44), w)
        lb_w = wither_leaf_color((0.47, 0.63, 0.47), w)
        lt_w = wither_leaf_color((0.64, 0.76, 0.58), w)

        # Canes emerge cleanly from the top of the green base (y >= 3.0 so capsule never pokes below base!)
        base_stem_y = max(3.0, tr_y * 0.88)

        if w < 0.94:
            # Left high sweeping willow arch -> curls down to (-10.0, 35.8, 5.8)
            cane_l = catmull_rom([
                (0.6 * sc_xy, base_stem_y, 0.3),
                (-1.8 * sc_xy, max(base_stem_y + 1.0, 14.5 * sc_y), 0.8),
                (-3.5 * sc_xy, max(base_stem_y + 1.5, 28.0 * sc_y), 1.0),
                (-9.5 * sc_xy, max(base_stem_y + 1.8, 42.5 * sc_y), 2.5),
                (-13.8 * sc_xy, max(base_stem_y + 1.2, 41.5 * sc_y - 4.0 * w), 4.2),
                (-10.0 * sc_xy, max(base_stem_y + 0.5, 35.8 * sc_y - 6.0 * w), 5.8),
            ], samples_per_seg=10)
            sc.add_tube(cane_l, np.linspace(2.0, 0.82, len(cane_l)) * (0.55 + 0.45 * g) * (1.0 - 0.3 * w),
                        color=c_cane0, color_end=c_cane1, spec=0.09 * (1.0 - 0.6 * w), subsurface=0.15 * (1.0 - w))

            # Right lower weeping willow arch -> curls down cleanly to (+10.0, 20.8, 5.8)
            cane_r = catmull_rom([
                (-0.6 * sc_xy, base_stem_y, -0.3),
                (1.8 * sc_xy, max(base_stem_y + 1.0, 13.0 * sc_y), 0.0),
                (4.5 * sc_xy, max(base_stem_y + 1.4, 25.5 * sc_y), 1.2),
                (11.5 * sc_xy, max(base_stem_y + 1.6, 30.5 * sc_y - 3.0 * w), 3.4),
                (13.0 * sc_xy, max(base_stem_y + 1.0, 26.0 * sc_y - 4.5 * w), 4.8),
                (10.0 * sc_xy, max(base_stem_y + 0.4, 20.8 * sc_y - 5.0 * w), 5.8),
            ], samples_per_seg=10)
            sc.add_tube(cane_r, np.linspace(2.0, 0.82, len(cane_r)) * (0.55 + 0.45 * g) * (1.0 - 0.3 * w),
                        color=c_cane0, color_end=c_cane1, spec=0.09 * (1.0 - 0.6 * w), subsurface=0.15 * (1.0 - w))

            # Center-right graceful upper plume stem (balances the silhouette vertically!)
            if g >= 0.45:
                pf = min(1.0, (g - 0.40) / 0.55)
                cane_c = catmull_rom([
                    (0.0, max(base_stem_y + 0.8, 14.0 * sc_y), -0.8),
                    (2.0 * sc_xy * pf, max(base_stem_y + 1.4, 31.0 * sc_y * pf), -1.6),
                    (7.5 * sc_xy * pf, max(base_stem_y + 1.8, 43.0 * sc_y * pf - 5.0 * w), -1.0),
                    (14.5 * sc_xy * pf, max(base_stem_y + 1.2, 39.5 * sc_y * pf - 7.0 * w), 0.0),
                ], samples_per_seg=8)
                sc.add_tube(cane_c, np.linspace(1.6, 0.72, len(cane_c)) * (1.0 - 0.3 * w), color=c_cane0, color_end=c_cane1, spec=0.09 * (1.0 - 0.6 * w))

            # Trailing silvery-sage weeping willow shoots draping softly from the arches
            if g >= 0.35 and w < 0.84:
                df = min(1.0, (g - 0.30) / 0.60)
                wf = 1.0 - 0.50 * (w ** 1.3)
                drapes = [
                    ([(-13.2, 41.5, 0.5), (-18.0, 30.0, 0.5), (-18.2, 16.5, 1.0)], 5, 5.0, 2.1, 0.50),
                    ([(-4.5, 39.0, -2.0), (-5.5, 27.5, -2.0), (-5.5, 16.0, -1.0)], 4, 4.8, 2.0, 0.35),
                    ([(4.0, 39.5, -2.0), (5.0, 28.0, -2.0), (5.0, 16.5, -1.0)], 4, 4.8, 2.0, 0.45),
                    ([(14.0, 39.5, -0.5), (18.2, 28.0, 0.0), (18.2, 15.5, 0.5)], 5, 5.0, 2.1, 0.60),
                ]
                for spts, nl, ll, lw, min_g in drapes:
                    if g < min_g:
                        continue
                    pts_s = [(p[0] * sc_xy * df, max(base_stem_y + 1.5, p[1] * sc_y * df - 5.0 * w), p[2]) for p in spts]
                    sc.add_willow_strand(
                        pts_s, n_leaves=max(2, int(round(nl * (0.5 + 0.5 * df) * (1.0 - 0.45 * w)))),
                        leaf_len=ll * (0.55 + 0.45 * df) * wf,
                        leaf_w=lw * wf,
                        stem_r=0.40 * (1.0 - 0.3 * w),
                        stem_color=c_cane1, leaf_base=lb_w, leaf_tip=lt_w,
                        spec=0.11 * (1.0 - 0.7 * w), subsurface=0.30 * (1.0 - 0.7 * w),
                    )

            # Soft crest plumes & drooping lawn-rosette leaves sitting flush over the turf base
            sprays = [
                ((-1.5, 2.8, 2.0), (-11.0, 5.8, 4.5), 4.8, 1.8, 2.0, 0.0),
                ((1.5, 2.8, 2.0), (11.0, 5.8, 4.5), 4.8, 1.8, 2.0, 0.0),
                ((-7, 39, 1.5), (-16, 44.5, 2.5), 6.0, 1.8, 1.8, 0.55),
                ((5, 40, 1.0), (15, 45.2, 2.0), 6.0, 1.8, 1.8, 0.60),
                ((-1, 39, -0.5), (3, 46.2, 1.0), 5.8, 1.6, 1.4, 0.65),
            ]
            for b, t, width_l, a, d, min_g in sprays:
                if g < min_g or w > 0.85:
                    continue
                lf = min(1.0, (g - min_g) / max(0.28, 1.0 - min_g)) if min_g > 0 else min(1.0, g / 0.45)
                is_base_leaf = (min_g == 0.0)
                by_s = 2.4 if is_base_leaf else max(base_stem_y + 1.0, b[1] * sc_y)
                ty_s = max(2.2, t[1] * (0.45 + 0.55 * lf) * (1.0 - 0.35 * w)) if is_base_leaf else max(base_stem_y + 1.2, t[1] * sc_y * (0.5 + 0.5 * lf) - 6.0 * w)
                droop_s = (d * (1.0 - 0.2 * w)) if is_base_leaf else (d + 3.0 * w)
                sc.add_leaf(
                    (b[0] * sc_xy, by_s, b[2]),
                    (t[0] * sc_xy * (0.5 + 0.5 * lf), ty_s, t[2]),
                    width=width_l * (0.5 + 0.5 * lf) * (1.0 - 0.45 * w),
                    arch=a * (1.0 - 0.6 * w), droop=droop_s, fold=0.20, cup=0.18,
                    face_dir=(0.0, 0.35, 1.0), shape="lanceolate",
                    color_base=lb_w, color_tip=lt_w, vein_strength=0.10,
                    spec=0.12 * (1.0 - 0.7 * w), subsurface=0.30 * (1.0 - 0.7 * w),
                )

        # Collapsed dry willow heap flat-grounded at world y = 0.0 in frames 20-21
        if w >= 0.72:
            hf = (w - 0.72) / 0.28
            def heap_sdf(x, y, z):
                n = fbm3(x * 0.55 + 4.0, y * 0.55 + 2.0, z * 0.55, 3)
                d = np.sqrt((x / (11.5 * (0.7 + 0.3 * hf))) ** 2 + ((y - 0.4) / (5.2 * (0.75 + 0.25 * hf))) ** 2 + (z / 6.8) ** 2) - (1.0 + 0.22 * (n - 0.5))
                return np.maximum(d * 3.2, -y)
            sc.add_sdf_solid(
                (0.0, 0.0, 0.6), 14.5, heap_sdf,
                lambda x, y, z, nx, ny, nz: (
                    np.array([0.28, 0.24, 0.18], dtype=np.float32) * (1.0 - fbm3(x * 0.6, y * 0.6, z * 0.6, 2)[..., None])
                    + np.array([0.42, 0.36, 0.26], dtype=np.float32) * fbm3(x * 0.6, y * 0.6, z * 0.6, 2)[..., None]
                ),
                spec=0.04, shininess=8.0, subsurface=0.0,
            )

        # Regrowing left / right fruit stages
        if left_stage > 0:
            _add_regrow_stage(sc, "willow-c", LEFT_WORLD_BASE, (-10.0, 35.8, 5.8), left_stage, is_right=False)
        if right_stage > 0:
            _add_regrow_stage(sc, "willow-c", RIGHT_WORLD_BASE, (10.0, 20.8, 5.8), right_stage, is_right=True)

    img = sc.render(
        key_color=pl["key_color"],
        sky_ambient=pl["sky_ambient"],
        ground_ambient=pl["ground_ambient"],
        shadow_scale=0.65,
        ground_ao_height=3.6,
    )
    return anchor_bottom_only(img, solid_thresh=140)


# ===========================================================================
# CATALOGUE, STRIPS, 4x LIFE-CYCLE GIFS, AND 4x SHEET-ANIM
# ===========================================================================

PLANTS = [
    {
        "id": "biodome-c",
        "place": "biodome",
        "name": "Terrarium Bell-Gourd",
        "render_plant": render_biodome_c_frame,
        "note": "Adjusted the right arched stem to hang lower at (+10, +20) alongside the high left arch at (-10, +5) so the 48x24 translucent gourd sprites align seamlessly across frames 10/14 and 6; added mint-flesh 3D bite cavities and a pale gourd-pip seed.",
    },
    {
        "id": "rock-a",
        "place": "rock",
        "name": "Stone-Speckled Plum",
        "render_plant": render_rock_a_frame,
        "note": "Shaped the gnarled creeper with a high left twig (-10, +5) and lower right twig (+10, +20) over its mossy granite stone, adding golden-flesh 3D plum bites down to a textured plum stone that cracks open in frame 0.",
    },
    {
        "id": "willow-c",
        "place": "willow",
        "name": "Pearl-Drop Sea-Willow",
        "render_plant": render_willow_c_frame,
        "note": "Curved the left cane high (-10, +5) and right cane low (+10, +20) with a balancing silvery upper-right plume, creamy-flesh pear bites down to a slender core and pip, and soft warm glow during ripening.",
    },
]


def _load_font(size, bold=False):
    candidates = (
        [
            "/usr/share/fonts/truetype/intos-zorin-os/Intos-Bold.ttf",
            "/usr/share/fonts/truetype/intos-zorin-os/Intos-Semibold.ttf",
        ]
        if bold
        else [
            "/usr/share/fonts/truetype/intos-zorin-os/Intos-Regular.ttf",
            "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
        ]
    )
    for path in candidates:
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def _make_tinted_bg(w, h, tint, ground_y):
    arr = np.zeros((h, w, 4), dtype=np.uint8)
    t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    for ch in range(3):
        arr[:, :, ch] = np.round(tint["top"][ch] * (1.0 - t) + tint["bot"][ch] * t).astype(np.uint8)
    arr[:, :, 3] = 255
    bg = Image.fromarray(arr, mode="RGBA")
    d = ImageDraw.Draw(bg)
    d.rectangle([0, ground_y, w - 1, h - 1], fill=tint["gnd"] + (255,))
    d.line([(0, ground_y), (w - 1, ground_y)], fill=tint["brd"] + (200,), width=1)
    return bg


def build_cycle_gif(plant_cfg, p_frames, f_frames, out_path):
    """
    Build looping 4x nearest-neighbour life-cycle GIF covering all 7 beats:
      1. Ripe fruit lies on ground (fruit 0, hold)
      2. Eaten (fruit 5, 6, 7, 8, 9)
      3. Seed roots & grows where it lay (plant 0..6)
      4. Two ripe fruit hang on grown plant (plant 6 + fruit 0 at left & right, hold)
      5. Left fruit drops beside plant; regrows (7..10) & hangs ripe again;
         then right fruit drops beside plant; regrows (11..14) & hangs ripe again
      6. Dropped fruit ripens & rots (fruit 1..4) while plant withers (plant 15..21)
      7. New shoot rises from rotted fruit (plant 0) -> loops!
    """
    scale = 4
    stage_w, stage_h = 104, 62  # logical pixels -> 416 x 248 at 4x
    ground_y_log = 54
    caption_h = 38

    W = stage_w * scale
    H = stage_h * scale + caption_h
    ground_y_px = ground_y_log * scale

    tint = PLACE_TINTS[plant_cfg["place"]]
    font_cap = _load_font(16, bold=True)
    font_name = _load_font(12, bold=False)

    base_bg = _make_tinted_bg(W, H, tint, ground_y_px)
    bd = ImageDraw.Draw(base_bg)
    bd.rectangle([0, H - caption_h, W - 1, H - 1], fill=(20, 24, 28, 255))
    bd.line([(0, H - caption_h), (W - 1, H - caption_h)], fill=tint["brd"] + (255,), width=1)
    bd.rectangle([0, 0, W - 1, H - 1], outline=tint["brd"] + (255,), width=1)
    bd.text((12, 8), plant_cfg["name"], fill=tint["lbl"] + (190,), font=font_name)

    # Plant top-left in logical coords (48x48 standing on ground_y_log=54)
    # Plant centre X = 46 -> top-left x = 22, y = 6
    PX, PY = 22, ground_y_log - 48  # (22, 6)
    # Fruit resting on ground at same anchor as plant: (22, 54 - 24) = (22, 30)
    FY_GND = ground_y_log - 24
    # Hanging positions on plant:
    LX, LY = PX + HANG_LEFT_PX[0], PY + HANG_LEFT_PX[1]    # (12, 11)
    RX, RY = PX + HANG_RIGHT_PX[0], PY + HANG_RIGHT_PX[1]  # (32, 26)
    # Dropped fruit beside plant on left & right:
    DROP_L_X = PX - 19   # centre at x=27 -> nicely left of plant base
    DROP_R_X = PX + 26   # centre at x=72 -> nicely right of plant base

    gif_frames = []
    durations = []

    def add_step(caption, items, dur_ms=200):
        """
        items: list of (sprite_img, log_x, log_y) composited in logical space
        then scaled 4x nearest-neighbour onto the place-tinted stage.
        """
        layer = Image.new("RGBA", (stage_w, stage_h), (0, 0, 0, 0))
        for spr, lx, ly in items:
            layer.alpha_composite(spr, (int(round(lx)), int(round(ly))))
        layer4 = layer.resize((stage_w * scale, stage_h * scale), Image.NEAREST)

        frame = base_bg.copy()
        frame.alpha_composite(layer4, (0, 0))
        d = ImageDraw.Draw(frame)
        bbox = d.textbbox((0, 0), caption, font=font_cap)
        tw = bbox[2] - bbox[0]
        d.text(((W - tw) // 2, H - caption_h + 10), caption, fill=tint["lbl"] + (255,), font=font_cap)

        # Quantize cleanly without dithering to keep crisp 4x nearest-neighbour look
        pal_frame = frame.convert("RGB").quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        gif_frames.append(pal_frame)
        durations.append(dur_ms)

    # 1. Ripe fruit lies on the ground (fruit 0, hold)
    add_step("Ripe fruit", [(f_frames[0], PX, FY_GND)], dur_ms=950)

    # 2. It is eaten (fruit 5, 6, 7, 8, 9)
    for fi, dur in [(5, 240), (6, 240), (7, 240), (8, 260), (9, 480)]:
        add_step("Eaten", [(f_frames[fi], PX, FY_GND)], dur_ms=dur)

    # 3. Seed roots & grows where the seed lay (plant 0..6)
    add_step("Rooting", [(p_frames[0], PX, PY)], dur_ms=420)
    for pi in range(1, 6):
        add_step("Growing", [(p_frames[pi], PX, PY)], dur_ms=210)
    add_step("Grown", [(p_frames[6], PX, PY)], dur_ms=340)

    # 4. Two ripe fruit hang on the grown plant (plant 6 + fruit 0 at left & right, hold)
    add_step("Fruiting", [(p_frames[6], PX, PY), (f_frames[0], LX, LY), (f_frames[0], RX, RY)], dur_ms=950)

    # 5a. Left fruit drops beside plant -> regrows left (7..10) -> hangs ripe again
    for frac in (0.32, 0.68, 1.0):
        fx = lerp(LX, DROP_L_X, frac)
        fy = lerp(LY, FY_GND, frac * frac)
        add_step("Fruit drops", [(p_frames[6], PX, PY), (f_frames[0], RX, RY), (f_frames[0], fx, fy)], dur_ms=130)

    for pi in (7, 8, 9, 10):
        add_step("Regrowing (left)", [(p_frames[pi], PX, PY), (f_frames[0], RX, RY), (f_frames[0], DROP_L_X, FY_GND)], dur_ms=240)

    add_step("Fruiting", [(p_frames[6], PX, PY), (f_frames[0], LX, LY), (f_frames[0], RX, RY)], dur_ms=650)

    # 5b. Right fruit drops beside plant -> regrows right (11..14) -> hangs ripe again
    for frac in (0.35, 0.72, 1.0):
        fx = lerp(RX, DROP_R_X, frac)
        fy = lerp(RY, FY_GND, frac * frac)
        add_step("Fruit drops", [(p_frames[6], PX, PY), (f_frames[0], LX, LY), (f_frames[0], fx, fy)], dur_ms=130)

    for pi in (11, 12, 13, 14):
        add_step("Regrowing (right)", [(p_frames[pi], PX, PY), (f_frames[0], LX, LY), (f_frames[0], DROP_R_X, FY_GND)], dur_ms=240)

    add_step("Fruiting", [(p_frames[6], PX, PY), (f_frames[0], LX, LY), (f_frames[0], RX, RY)], dur_ms=700)

    # 6. A dropped fruit ripens & rots (fruit 1..4) while the plant withers (plant 15..21)
    # Drop right fruit to the ground beside it first
    add_step("Fruit drops", [(p_frames[6], PX, PY), (f_frames[0], DROP_R_X, FY_GND)], dur_ms=200)

    wither_rot_pairs = [
        (15, 1, "Withering & ripening", 220),
        (16, 1, "Withering & ripening", 220),
        (17, 2, "Withering & overripe", 230),
        (18, 2, "Withering & overripe", 230),
        (19, 3, "Withering & rotting", 240),
        (20, 3, "Withering & rotting", 240),
        (21, 4, "Withered & rotted", 520),
    ]
    for pi, fi, cap, dur in wither_rot_pairs:
        add_step(cap, [(p_frames[pi], PX, PY), (f_frames[fi], DROP_R_X, FY_GND)], dur_ms=dur)

    # 7. A new shoot rises from the rotted fruit (plant 0) where the rotted fruit lay, then loops!
    add_step("New shoot", [(p_frames[21], PX, PY), (f_frames[4], DROP_R_X, FY_GND), (p_frames[0], DROP_R_X, PY)], dur_ms=420)
    add_step("New shoot", [(p_frames[21], PX, PY), (p_frames[0], DROP_R_X, PY)], dur_ms=650)

    gif_frames[0].save(
        out_path,
        save_all=True,
        append_images=gif_frames[1:],
        duration=durations,
        loop=0,
        disposal=2,
        optimize=False,
    )


def build_sheet_anim(all_data):
    """
    Build out-anim/sheet-anim.png:
      - Every frame of all three plants at 4x (nearest-neighbour)
      - One block per plant: plant row (22 frames of 48x48 -> 192x192 each),
        then fruit row (10 frames of 48x24 -> 192x96 each)
      - Each frame numbered under it, on place-tinted panels, with plant name heading
    """
    scale = 4
    cell_w = 48 * scale       # 192
    p_cell_h = 48 * scale     # 192
    f_cell_h = 24 * scale     # 96
    gap = 6
    num_h = 22
    pad_x = 18
    pad_top = 42
    pad_mid = 14
    pad_bot = 16
    block_gap = 22
    margin = 24
    header_h = 46

    block_w = pad_x * 2 + 22 * cell_w + 21 * gap
    block_h = pad_top + p_cell_h + num_h + pad_mid + f_cell_h + num_h + pad_bot

    sheet_w = margin * 2 + block_w
    sheet_h = margin + header_h + 3 * block_h + 2 * block_gap + margin

    sheet = Image.new("RGBA", (sheet_w, sheet_h), (22, 26, 30, 255))
    draw = ImageDraw.Draw(sheet)

    font_title = _load_font(24, bold=True)
    font_head = _load_font(18, bold=True)
    font_sub = _load_font(13, bold=True)
    font_num = _load_font(13, bold=False)

    draw.text(
        (margin, margin + 4),
        "Full Life-Cycle Sprite Sheets  (4x nearest-neighbour — 22 plant frames 48x48, 10 fruit frames 48x24)",
        fill=(228, 234, 238, 255),
        font=font_title,
    )

    for b_idx, pcfg in enumerate(PLANTS):
        pid = pcfg["id"]
        tint = PLACE_TINTS[pcfg["place"]]
        p_frames, f_frames = all_data[pid]

        bx = margin
        by = margin + header_h + b_idx * (block_h + block_gap)

        # Block background panel
        arr = np.zeros((block_h, block_w, 4), dtype=np.uint8)
        t = np.linspace(0.0, 1.0, block_h, dtype=np.float32)[:, None]
        for ch in range(3):
            arr[:, :, ch] = np.round(tint["top"][ch] * (1.0 - t) + tint["bot"][ch] * t).astype(np.uint8)
        arr[:, :, 3] = 255
        block = Image.fromarray(arr, mode="RGBA")
        bd = ImageDraw.Draw(block)
        bd.rectangle([0, 0, block_w - 1, block_h - 1], outline=tint["brd"] + (255,), width=2)
        bd.text((pad_x, 11), tint["title"], fill=tint["lbl"] + (255,), font=font_head)

        # Plant row (0..21)
        py = pad_top
        for i, pf in enumerate(p_frames):
            cx = pad_x + i * (cell_w + gap)
            bd.rectangle([cx, py, cx + cell_w - 1, py + p_cell_h - 1], fill=tint["bot"] + (180,), outline=tint["brd"] + (160,), width=1)
            bd.line([(cx, py + p_cell_h - 1), (cx + cell_w - 1, py + p_cell_h - 1)], fill=tint["brd"] + (240,), width=1)
            p4 = pf.resize((cell_w, p_cell_h), Image.NEAREST)
            block.alpha_composite(p4, (cx, py))
            lbl = str(i)
            tb = bd.textbbox((0, 0), lbl, font=font_num)
            bd.text((cx + (cell_w - (tb[2] - tb[0])) // 2, py + p_cell_h + 3), lbl, fill=tint["lbl"] + (220,), font=font_num)

        # Fruit row (0..9) + compact hanging-alignment preview cell at slot 11!
        fy = pad_top + p_cell_h + num_h + pad_mid
        for i, ff in enumerate(f_frames):
            cx = pad_x + i * (cell_w + gap)
            bd.rectangle([cx, fy, cx + cell_w - 1, fy + f_cell_h - 1], fill=tint["gnd"] + (210,), outline=tint["brd"] + (160,), width=1)
            f4 = ff.resize((cell_w, f_cell_h), Image.NEAREST)
            block.alpha_composite(f4, (cx, fy))
            lbl = f"f{i}"
            tb = bd.textbbox((0, 0), lbl, font=font_num)
            bd.text((cx + (cell_w - (tb[2] - tb[0])) // 2, fy + f_cell_h + 3), lbl, fill=tint["lbl"] + (220,), font=font_num)

        # Helpful row legend to the right of the fruit row
        legend_x = pad_x + 10 * (cell_w + gap) + 24
        bd.text((legend_x, fy + 10), "Plant frames:  0 seed/shoot   |   1-5 growing   |   6 full (bare)   |   7-10 left fruit regrow   |   11-14 right fruit regrow   |   15-21 withering", fill=tint["lbl"] + (220,), font=font_sub)
        bd.text((legend_x, fy + 38), "Fruit frames:  f0 ripe/hanging   |   f1 deeper ripe   |   f2 overripe   |   f3-f4 rotting   |   f5-f7 eaten   |   f8 core/stone   |   f9 seed/pip", fill=tint["lbl"] + (200,), font=font_sub)
        bd.text((legend_x, fy + 66), "Hanging fruit offsets on frame 6:   left (-10, +5)   |   right (+10, +20)", fill=tint["lbl"] + (180,), font=font_num)

        sheet.paste(block, (bx, by))

    return sheet


def write_notes():
    lines = [
        "# Animation Sprite Notes",
        "",
    ]
    for pcfg in PLANTS:
        lines.append(f"- **{pcfg['id']} ({pcfg['name']})**: {pcfg['note']}")
    lines += [
        "",
        "- **Base grounding fix (`rock-a`, `willow-c`)**: Flat-grounded the granite rock base (`rock-a`) and green leaf/turf rosette base (`willow-c`) directly on the bottom row across all 22 frames (including seedling frame 0 and withering frames 15–21), and rooted every stem strictly into the top/back of the base so no stem ever shows below it.",
        "",
    ]
    with open(os.path.join(OUT_DIR, "NOTES.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def main():
    t0 = time.time()
    all_data = {}

    for pcfg in PLANTS:
        pid = pcfg["id"]
        ts = time.time()

        p_frames = [pcfg["render_plant"](i) for i in range(22)]
        f_frames = [render_fruit_frame(pid, i) for i in range(10)]
        all_data[pid] = (p_frames, f_frames)

        # Assemble 1056x48 plant strip & 480x24 fruit strip
        p_strip = Image.new("RGBA", (22 * 48, 48), (0, 0, 0, 0))
        for i, pf in enumerate(p_frames):
            p_strip.paste(pf, (i * 48, 0))
        p_strip.save(os.path.join(OUT_DIR, f"{pid}-plant.png"))

        f_strip = Image.new("RGBA", (10 * 48, 24), (0, 0, 0, 0))
        for i, ff in enumerate(f_frames):
            f_strip.paste(ff, (i * 48, 0))
        f_strip.save(os.path.join(OUT_DIR, f"{pid}-fruit.png"))

        # Build 4x animated life-cycle GIF
        gif_path = os.path.join(OUT_DIR, f"{pid}-cycle.gif")
        build_cycle_gif(pcfg, p_frames, f_frames, gif_path)

        print(f"Built {pid:10s} | plant strip {p_strip.size} | fruit strip {f_strip.size} | gif ok ({time.time() - ts:.2f}s)")

    sheet = build_sheet_anim(all_data)
    sheet_path = os.path.join(OUT_DIR, "sheet-anim.png")
    sheet.save(sheet_path)
    write_notes()
    print(f"Done in {time.time() - t0:.2f}s -> {sheet_path} ({sheet.size})")


if __name__ == "__main__":
    main()
