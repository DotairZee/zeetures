#!/usr/bin/env python3
"""The domed lab's cryo cabinet, its dry-ice fog, and its reader on the lab's
green monitor (owner, 2026-12-11: the experimentation chamber's pod is the
cryo cabinet, style 4 of the second round of mock-ups; redrawn 2026-12-19
as option C of the redraws, the industrial freezer cabinet on a plain steel
plinth, the hazard stripes taken off at the owner's request). zcrf, zcrb,
and zcrc are drawn procedurally from scratch (numpy and Pillow, 4x
supersampled, fixed seeds; no picture is read to make them), first drawn
through Antigravity's CLI from our brief (tools/mockups/experiment-chamber/
ingame/brief.md in the project folder), checked and placed in the game by
us.

  zcry  22 frames, 100 x 176: the cabinet, two layers (additions/
        cryo-chamber.cos draws part 0 behind a creature inside, part 1 in
        front). Cut from three masters (the cabinet shut, open, and
        frozen, drawn by Nano Banana 3 on 2026-12-19 from our earlier
        masters; kept in the project folder, not committed) by
        zcry_from_masters(); the frames are committed as
        art/cryo_cabinet/zcry_frames.png and generate_zcry() reads them.
        0-3 the back: the cabinet with its door away, the inside dark,
        flickering on, lit, cryo (cyan, frost). 4-21 the front with the
        doorway cut out, and the door: 4 shut and dark; 5 screen on, lamp
        amber; 6 seals lit; 7 seals lit, vapor; 8 door unsealed (lamp
        green); 9-13 swinging open on its left hinges (20-100 degrees);
        14 open; 15 shut and sealed (lamp cyan); 16-19 frost spreading
        over the window; 20-21 frozen (a slow shimmer; the window glass
        partly clear, so a creature behind it shows). Plinth bottom at
        y 175, body x 13-88, doorway x 25-76, y 40-160 (DOORWAY_1X).
  zcrf  16 frames, 240 x 60: fog rolling out along the floor from the
        cabinet's base (floor line y 48, plinth x 80-159): 0 first jets,
        1-5 rolling out both ways, 6-8 churning, 9-15 thinning away. No
        partial transparency: the thin parts are checkered (dither_fog).
  zcrb  24 frames, 59 x 51: the reader's screen without the creature,
        laid exactly over the screen of the lab's monitor (3 10 8; opaque
        only inside the screen's rounded shape): 0-3 idle, 4-11 a slow
        steady heartbeat, 12-23 the heart racing while a change is made.
        The reader's 64 pictures (zcrt) are made from these on the
        player's machine, with outlines of the real creatures from their
        own game (art/cryo_reader.py, madeart/cryo_reader.cpp).
  zcrc  28 frames, 15 x 10: the splice counter laid over the cabinet's
        screen at the top right (0-25 the count, 26 unlocked, 27 off).

    python3 art/cryo_cabinet.py OUT_DIR [REF_DIR]
    python3 art/cryo_cabinet.py --from-masters MASTER_DIR

the second cuts zcry's frames again from MASTER_DIR's cryo-shut.png,
cryo-open.png, and cryo-frozen.png into art/cryo_cabinet/zcry_frames.png.
The first writes OUT_DIR/zcry.png, zcrf.png, zcrb.png, zcrc.png (frames
stacked, counted in an openc2e-frames tEXt chunk; art/sprites has them) and
preview sheets; the
previews that show the room use REF_DIR's spot-1x.png and monitor-1x.png
if given (crops of the player's own game, never committed).
"""

import math
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, PngImagePlugin

S = 4  # Supersampling factor for smooth anti-aliased rendering


# ---------------------------------------------------------------------------
# General helpers: noise, SDFs, compositing, sprite-sheet saving
# ---------------------------------------------------------------------------

def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0 + 1e-12), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def make_noise(h, w, scale, seed):
    """Smooth bilinear value noise in [0, 1] of shape (h, w)."""
    rng = np.random.default_rng(seed)
    gh = max(2, int(math.ceil(h / scale)) + 2)
    gw = max(2, int(math.ceil(w / scale)) + 2)
    grid = rng.random((gh, gw), dtype=np.float32)
    im = Image.fromarray((grid * 255.0).astype(np.uint8), mode="L")
    im = im.resize((w, h), Image.BICUBIC)
    return np.asarray(im, dtype=np.float32) / 255.0


def make_fbm(h, w, octaves, seed):
    """Multi-octave fractional Brownian motion in [0, 1].
    octaves: list of (scale, weight)
    """
    acc = np.zeros((h, w), dtype=np.float32)
    wsum = 0.0
    for i, (sc, wt) in enumerate(octaves):
        acc += wt * make_noise(h, w, sc, seed + i * 97)
        wsum += wt
    return acc / max(wsum, 1e-6)


def blur_arr(arr, radius):
    """Gaussian blur a float32 HxW or HxWxC array in [0, 1]."""
    if radius <= 0.05:
        return arr.copy()
    if arr.ndim == 2:
        im = Image.fromarray(np.clip(arr * 255.0, 0, 255).astype(np.uint8), mode="L")
        im = im.filter(ImageFilter.GaussianBlur(radius=radius))
        return np.asarray(im, dtype=np.float32) / 255.0
    chans = []
    for c in range(arr.shape[2]):
        chans.append(blur_arr(arr[:, :, c], radius))
    return np.stack(chans, axis=2)


def sdf_rrect(x, y, x0, y0, x1, y1, r):
    """Signed distance to rounded rectangle [x0, x1] x [y0, y1] with corner radius r."""
    cx = 0.5 * (x0 + x1)
    cy = 0.5 * (y0 + y1)
    hx = max(0.0, 0.5 * (x1 - x0) - r)
    hy = max(0.0, 0.5 * (y1 - y0) - r)
    qx = np.abs(x - cx) - hx
    qy = np.abs(y - cy) - hy
    out = np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0))
    ins = np.minimum(np.maximum(qx, qy), 0.0)
    return out + ins - r


def sdf_segment(x, y, x0, y0, x1, y1):
    """Distance from (x, y) to line segment (x0, y0)-(x1, y1)."""
    dx = x1 - x0
    dy = y1 - y0
    l2 = dx * dx + dy * dy + 1e-12
    t = np.clip(((x - x0) * dx + (y - y0) * dy) / l2, 0.0, 1.0)
    px = x0 + t * dx
    py = y0 + t * dy
    return np.hypot(x - px, y - py)


def sdf_capsule(x, y, x0, y0, x1, y1, r):
    return sdf_segment(x, y, x0, y0, x1, y1) - r


def sdf_ellipse(x, y, cx, cy, rx, ry):
    """Approximate signed distance to ellipse."""
    nx = (x - cx) / max(rx, 1e-6)
    ny = (y - cy) / max(ry, 1e-6)
    d = np.hypot(nx, ny)
    return (d - 1.0) * math.sqrt(rx * ry)


def blend_over(dst, src):
    """Porter-Duff source-over on float32 RGBA arrays in [0, 1]. Returns new array."""
    sa = src[:, :, 3:4]
    da = dst[:, :, 3:4]
    out_a = sa + da * (1.0 - sa)
    out_rgb = (src[:, :, :3] * sa + dst[:, :, :3] * da * (1.0 - sa)) / np.maximum(out_a, 1e-6)
    out = np.concatenate([np.clip(out_rgb, 0.0, 1.0), np.clip(out_a, 0.0, 1.0)], axis=2)
    return out


def blend_layer_inplace(dst, rgb, alpha):
    """Blend rgb (H,W,3) or (3,) with alpha (H,W) onto dst (H,W,4) in-place."""
    a = np.clip(alpha, 0.0, 1.0)[:, :, None]
    if np.ndim(rgb) == 1:
        rgb = np.asarray(rgb, dtype=np.float32)[None, None, :]
    da = dst[:, :, 3:4]
    out_a = a + da * (1.0 - a)
    out_rgb = (rgb * a + dst[:, :, :3] * da * (1.0 - a)) / np.maximum(out_a, 1e-6)
    dst[:, :, :3] = np.clip(out_rgb, 0.0, 1.0)
    dst[:, :, 3:4] = np.clip(out_a, 0.0, 1.0)


def add_glow_inplace(dst, rgb, strength):
    """Additive light/glow that respects alpha (raises alpha where bright)."""
    s = np.clip(strength, 0.0, 1.0)[:, :, None]
    if np.ndim(rgb) == 1:
        rgb = np.asarray(rgb, dtype=np.float32)[None, None, :]
    dst[:, :, :3] = np.clip(dst[:, :, :3] + rgb * s, 0.0, 1.0)
    dst[:, :, 3:4] = np.clip(np.maximum(dst[:, :, 3:4], s * 0.85), 0.0, 1.0)


def arr_to_pil(arr):
    return Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="RGBA")


def downsample_rgba(arr, target_w, target_h):
    """Downsample float32 RGBA (premultiplied to prevent dark edge halos) with LANCZOS."""
    a = np.clip(arr[:, :, 3:4], 0.0, 1.0)
    pm = np.concatenate([arr[:, :, :3] * a, a], axis=2)
    im = Image.fromarray(np.clip(pm * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="RGBA")
    im = im.resize((target_w, target_h), Image.LANCZOS)
    out = np.asarray(im, dtype=np.float32) / 255.0
    oa = out[:, :, 3:4]
    rgb = np.where(oa > 1e-4, out[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    res = np.concatenate([np.clip(rgb, 0.0, 1.0), np.clip(oa, 0.0, 1.0)], axis=2)
    return arr_to_pil(res)


def save_spritesheet(frames, path):
    """Stack RGBA PIL frames vertically and attach openc2e-frames tEXt chunk."""
    w, h = frames[0].size
    sheet = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, fr in enumerate(frames):
        sheet.paste(fr, (0, i * h))
    info = PngImagePlugin.PngInfo()
    info.add_text("openc2e-frames", str(len(frames)))
    sheet.save(path, pnginfo=info)


def find_perspective_coeffs(src_pts, dst_pts):
    """Compute 8 perspective transform coefficients mapping dst -> src for PIL.Image.transform."""
    matrix = []
    for (sx, sy), (dx, dy) in zip(src_pts, dst_pts):
        matrix.append([dx, dy, 1, 0, 0, 0, -sx * dx, -sx * dy])
        matrix.append([0, 0, 0, dx, dy, 1, -sy * dx, -sy * dy])
    A = np.array(matrix, dtype=np.float64)
    B = np.array([c for pt in src_pts for c in pt], dtype=np.float64)
    res = np.linalg.solve(A, B)
    return tuple(res.tolist())


def warp_rgba_quad(src_arr, dst_w, dst_h, dst_quad):
    """Perspective-warp float32 RGBA array onto (dst_h, dst_w) quad [TL, TR, BR, BL]."""
    sh, sw = src_arr.shape[:2]
    src_quad = [(0.0, 0.0), (float(sw), 0.0), (float(sw), float(sh)), (0.0, float(sh))]
    coeffs = find_perspective_coeffs(src_quad, dst_quad)
    a = np.clip(src_arr[:, :, 3:4], 0.0, 1.0)
    pm = np.concatenate([src_arr[:, :, :3] * a, a], axis=2)
    im = Image.fromarray(np.clip(pm * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="RGBA")
    warped = im.transform((dst_w, dst_h), Image.PERSPECTIVE, coeffs, resample=Image.BICUBIC)
    out = np.asarray(warped, dtype=np.float32) / 255.0
    oa = out[:, :, 3:4]
    rgb = np.where(oa > 1e-4, out[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    return np.concatenate([np.clip(rgb, 0.0, 1.0), np.clip(oa, 0.0, 1.0)], axis=2)


# ---------------------------------------------------------------------------
# SPRITE 1: zcry.png — Cryo Cabinet (22 frames of 100 x 176 px)
# ---------------------------------------------------------------------------
#
# The industrial freezer cabinet (owner, 2026-12-19: option C of the redraw
# mock-ups, "Industrial freezer cabinet", "but remove the black and yellow
# stripes at the bottom"). Drawn by Nano Banana 3 (the nano-banana plug-in;
# Antigravity's image quota had run out) from our brief: the domed lab and
# the console beside the cabinet described in words and colours sampled from
# earlier in-game shots; nothing of Gameware's art was shown to it. Three
# masters, registered to the pixel: shut, open (the door swung out to the
# left, the empty chamber lit) and frozen (the window frosted, the chamber
# glowing cyan); each was edited so the plinth is plain steel, and the shut
# one so the control panel's small screen is big enough for the splice
# counter (whose panel, with its knobs and lamp, is put on the other two).
# They are in the project folder (previews/redraws-2026-12-19/masters/ship,
# cryo-shut.png, cryo-open.png, cryo-frozen.png; about 2 MB each, not
# committed). `--from-masters DIR` cuts the 22 frames from them into
# art/cryo_cabinet/zcry_frames.png, which is committed; making the sprites
# reads that sheet.
#
# The layers (additions/cryo-chamber.cos): part 0 (frames 0-3) is the
# cabinet with the open master's chamber in its doorway, dark, flickering
# on, lit, or glowing cold; part 1 (frames 4-21) is the front with the
# doorway cut out and the door, drawn over a creature inside. The window's
# glass is partly see-through (shut 62% opaque; frozen, the frost opaque and
# the clear middle 45%), so a creature inside shows through it. Part 1's
# poses: 0 shut, dark, lamp off; 1 lamp amber; 2 the door's seals lit; 3
# vapor at the seams; 4 the lamp green, the door unsealed; 5-9 the door
# swinging open on its left hinges (20, 40, 60, 80 and 100 degrees: the shut
# door warped in perspective, then the open door turned back); 10 open (the
# open master); 11 shut, lamp cyan; 12-15 frost spreading in from the
# window's edges and over the top and plinth; 16 and 17 frozen (a slow
# shimmer).

CAB_W, CAB_H = 100, 176
ZCRY_SHEET = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cryo_cabinet", "zcry_frames.png")
# the cabinet in the frame (the doorway, the body, the small screen: also in
# creatures/Experiments.cpp and additions/cryo-chamber.cos)
DOORWAY_1X = (24.6, 40.2, 76.4, 160.1)   # x0, y0, x1, y1
BODY_1X = (13.4, 87.6)


def make_grid(w=CAB_W, h=CAB_H, s=S):
    """Return 1x-scaled coordinate grids (X, Y) at supersampled resolution (h*s, w*s)."""
    ys = (np.arange(h * s, dtype=np.float32) + 0.5) / s
    xs = (np.arange(w * s, dtype=np.float32) + 0.5) / s
    return np.meshgrid(xs, ys)


# In the masters' pixels (756 x 1344; the body x 131-624, rows 91-1260, the
# open door reaching x 44): rows 91-1260 become the frame's 176, the body
# centred on x 50.5 (so the open door just fits the frame's left edge).
M_SCALE = 176.0 / 1170.0
M_X0 = 377.5 - 50.5 / M_SCALE
M_Y0 = 91.0
M_HOLE = (207, 360, 548, 1155, 22)      # the doorway (x0, y0, x1, y1, corner)
M_DOOR = (203, 355, 552, 1162, 18)      # the door's panel, shut
M_WINDOW = (297, 448, 465, 1085, 30)    # its window's glass
M_HINGE_X = 203.0
M_PANEL = (350, 255, 540, 340)          # the control panel (from the shut master)
M_LAMP = (405.0, 280.0)                 # the status lamp's middle
M_SCREEN = (432, 262, 532, 330)         # the small screen's bezel
M_CAMERA = 4000.0                       # distance for the swinging door's perspective
WIN_ALPHA_SHUT = 0.62
WIN_ALPHA_FROST = 0.45


def _rr(shape, rect, soft=1.5):
    """1 inside a rounded rectangle (x0, y0, x1, y1, corner), softened."""
    h, w = shape[:2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    x0, y0, x1, y1, r = rect
    d = sdf_rrect(xs + 0.5, ys + 0.5, x0, y0, x1 + 1, y1 + 1, r)
    return np.clip(0.5 - d / max(soft, 1e-3), 0, 1)[:, :, None], d


def _mix(a, b, m):
    return a * (1.0 - m) + b * m


def _with_alpha(arr, m, alpha):
    """arr with its alpha set to `alpha` (a number or an array) where m is 1."""
    out = arr.copy()
    out[:, :, 3:4] = arr[:, :, 3:4] * (1 - m) + np.minimum(arr[:, :, 3:4], alpha) * m
    return out


def _lamp(arr, mode):
    """The status lamp off, amber (as drawn), green or cyan."""
    out = arr.copy()
    h, w = arr.shape[:2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    r = np.hypot(xs - M_LAMP[0], ys - M_LAMP[1])
    rgb = arr[:, :, :3]
    glow = np.clip(((rgb[:, :, 0] - rgb[:, :, 2]) - 0.12) / 0.3, 0, 1) * np.clip((26 - r) / 8, 0, 1)
    lum = rgb.max(axis=2)
    tint = {"off": (0.42, 0.42, 0.40), "amber": None, "green": (0.62, 1.0, 0.55), "cyan": (0.55, 0.95, 1.0)}[mode]
    if tint is None:
        return out
    col = lum[:, :, None] * np.array(tint, np.float32)[None, None, :]
    if mode == "off":
        col = col * 0.8 + 0.08
    out[:, :, :3] = _mix(rgb, np.clip(col, 0, 1), glow[:, :, None])
    return out


def _vapor(shape, amount, seed):
    """Soft white wisps along the door's seams (an RGBA layer)."""
    h, w = shape[:2]
    rng = np.random.default_rng(seed)
    x0, y0, x1, y1, _ = M_DOOR
    a = np.zeros((h // 4 + 1, w // 4 + 1), np.float32)
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(np.float32) * 4
    spots = [(x0 + rng.uniform(-8, 4), rng.uniform(y0 + 40, y1 - 40)) for _ in range(6)]
    spots += [(x1 + rng.uniform(-4, 8), rng.uniform(y0 + 40, y1 - 40)) for _ in range(6)]
    spots += [(rng.uniform(x0 + 60, x1 - 60), y0 + rng.uniform(-6, 2)) for _ in range(3)]
    for sx, sy in spots:
        sig = rng.uniform(22, 34)
        dx = rng.uniform(-10, 10)
        # a wisp: wide, drifting up and out from the seam
        a = a + np.exp(-(((xs - sx - dx) / (sig * 1.6)) ** 2 + ((ys - sy + sig * 0.4) / (sig * 1.1)) ** 2)) * rng.uniform(0.35, 0.6)
    a = np.clip(a, 0, 1)
    a = np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR), np.float32) / 255.0
    lay = np.zeros((h, w, 4), np.float32)
    lay[:, :, :3] = (0.93, 0.97, 1.0)
    lay[:, :, 3] = np.clip(a * amount, 0, 1)
    return lay


def _over(dst, src):
    """src over dst (straight-alpha float RGBA)."""
    sa, da = src[:, :, 3:4], dst[:, :, 3:4]
    oa = sa + da * (1 - sa)
    rgb = np.where(oa > 1e-4, (src[:, :, :3] * sa + dst[:, :, :3] * da * (1 - sa)) / np.maximum(oa, 1e-4), 0)
    return np.concatenate([rgb, oa], axis=2)


def _seal_glow(shape, amount):
    _, d = _rr(shape, M_DOOR)
    g = np.exp(-(np.abs(d) / 6.0) ** 2) * amount
    lay = np.zeros(shape[:2] + (4,), np.float32)
    lay[:, :, :3] = (0.55, 0.92, 1.0)
    lay[:, :, 3] = g
    return lay


def _swung(door, angle):
    """The shut door (its own crop, RGBA) turned `angle` degrees out on its
    left hinges, in perspective: (layer, x offset) in master pixels."""
    x0, y0, x1, y1, _ = M_DOOR
    w = x1 + 1 - x0
    th = math.radians(angle)
    f = M_CAMERA / (M_CAMERA - w * math.sin(th))
    cx, cy = 377.5, (y0 + y1 + 1) / 2.0
    xf = cx + (x0 + w * math.cos(th) - cx) * f
    yt, yb = cy + (y0 - cy) * f, cy + (y1 + 1 - cy) * f
    left = int(math.floor(min(x0, xf))) - 2
    top = int(math.floor(yt)) - 2
    ww = int(math.ceil(max(x0, xf))) + 2 - left
    hh = int(math.ceil(yb)) + 2 - top
    quad = [(x0 - left, y0 - top), (xf - left, yt - top), (xf - left, yb - top), (x0 - left, y1 + 1 - top)]
    lay = warp_rgba_quad(door, ww, hh, quad)
    # turned toward the light from the upper left, a little brighter
    lay[:, :, :3] = np.clip(lay[:, :, :3] * (1.0 + 0.10 * math.sin(th)), 0, 1)
    return lay, left, top


def _place(shape, lay, left, top):
    out = np.zeros(shape[:2] + (4,), np.float32)
    h, w = lay.shape[:2]
    H, W = shape[:2]
    sx0, sy0 = max(0, -left), max(0, -top)
    dx0, dy0 = max(0, left), max(0, top)
    dx1, dy1 = min(W, left + w), min(H, top + h)
    out[dy0:dy1, dx0:dx1] = lay[sy0:sy0 + dy1 - dy0, sx0:sx0 + dx1 - dx0]
    return out


def zcry_from_masters(master_dir):
    """The 22 frames (100 x 176 PIL images) from the three masters."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import master_cut as mc
    shut = mc.load(os.path.join(master_dir, "cryo-shut.png"))
    opened = mc.load(os.path.join(master_dir, "cryo-open.png"))
    frozen = mc.load(os.path.join(master_dir, "cryo-frozen.png"))
    shape = shut.shape
    panel = mc.feather_rect(shape, *M_PANEL, soft=4.0)
    opened = _mix(opened, shut, panel)
    frozen = _mix(frozen, shut, panel)

    hole, _ = _rr(shape, M_HOLE)
    door_m, _ = _rr(shape, M_DOOR)
    win_m, win_d = _rr(shape, M_WINDOW)

    # part 0: the shut cabinet with the open master's chamber in its doorway
    inside = opened[:, :, :3]
    lit = _mix(shut, opened, door_m)
    dark = lit.copy()
    dark[:, :, :3] = _mix(lit[:, :, :3], inside * 0.38 + inside.mean(axis=2, keepdims=True) * 0.04, door_m)
    flicker = lit.copy()
    flicker[:, :, :3] = _mix(lit[:, :, :3], inside * 0.68, door_m)
    cold = lit.copy()
    cold_rgb = np.clip(inside * np.array([1.4, 2.6, 3.0]) + np.array([0.05, 0.12, 0.16]), 0, 1)
    cold[:, :, :3] = _mix(lit[:, :, :3], cold_rgb, door_m)
    backs = [dark, flicker, lit, cold]

    # part 1: the front. The shut and frozen pictures with see-through glass
    shut_t = _with_alpha(shut, win_m, WIN_ALPHA_SHUT)
    frost = np.clip((frozen[:, :, :3].min(axis=2, keepdims=True) - 0.45) / 0.35, 0, 1)
    frozen_t = _lamp(_with_alpha(frozen, win_m, WIN_ALPHA_FROST + (1 - WIN_ALPHA_FROST) * frost), "cyan")
    # the front without its door (open master's doorway cut out, for the
    # swinging door to go over), and the open picture itself
    frame_only = _with_alpha(shut_t, door_m, 0.0)
    open_front = _with_alpha(opened, hole, 0.0)
    # the shut door alone, to be turned
    x0, y0, x1, y1, _ = M_DOOR
    door = _with_alpha(shut_t, 1 - door_m, 0.0)[y0:y1 + 1, x0:x1 + 1].copy()
    # the open door alone (left of the hinge in the open master), turned back
    h, w = shape[:2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    top_edge = 390 - (xs - 75) * 33.0 / 128.0
    bot_edge = 1258 - (xs - 85) * 93.0 / 118.0
    od_m = ((xs <= M_HINGE_X) & ((xs < 131) | ((ys >= top_edge - 3) & (ys <= bot_edge + 3)))).astype(np.float32)[:, :, None]
    open_door = _with_alpha(opened, 1 - od_m, 0.0)

    fronts = []
    fronts.append(_lamp(shut_t, "off"))                                     # 0
    fronts.append(shut_t)                                                   # 1
    fronts.append(_over(shut_t, _seal_glow(shape, 0.85)))                   # 2
    fronts.append(_over(_over(shut_t, _seal_glow(shape, 0.7)), _vapor(shape, 0.85, 701)))  # 3
    unsealed = _lamp(shut_t, "green")
    gap = np.exp(-(((xs - (x1 + 1)) / 3.0) ** 2)) * ((ys > y0) & (ys < y1)).astype(np.float32)
    unsealed[:, :, :3] *= (1 - 0.6 * gap)[:, :, None]
    fronts.append(_over(unsealed, _vapor(shape, 0.6, 702)))                 # 4
    base_open = _lamp(frame_only, "green")
    for k, ang in enumerate((20, 40, 60, 80)):                              # 5-8
        lay, left, top = _swung(door, ang)
        fr = _over(base_open, _place(shape, lay, left, top))
        if k < 2:
            fr = _over(fr, _vapor(shape, 0.35 - 0.15 * k, 703 + k))
        fronts.append(fr)
    # 9: the open door turned back to about 100 degrees (squeezed toward the hinge)
    od = open_door.copy()
    sq = np.zeros_like(od)
    k = 0.63
    src_x = M_HINGE_X - (M_HINGE_X - xs) / k
    inside_x = (src_x >= 0) & (xs <= M_HINGE_X)
    sx = np.clip(np.round(src_x).astype(int), 0, w - 1)
    sq[inside_x] = od[ys.astype(int)[inside_x], sx[inside_x]]
    fronts.append(_over(base_open, sq))
    fronts.append(_lamp(open_front, "green"))                               # 10
    fronts.append(_lamp(shut_t, "cyan"))                                    # 11
    dn = np.clip(-win_d / 84.0, 0, 1)[:, :, None]                           # 0 at the glass's edge, 1 deep inside
    for reach in (0.2, 0.4, 0.65, 1.0):                                     # 12-15
        m = win_m * np.clip((reach * 1.15 - dn) / 0.15, 0, 1) + (1 - win_m) * reach
        fronts.append(_mix(_lamp(shut_t, "cyan"), frozen_t, m))
    shimmer = frozen_t.copy()                                               # 16, 17
    rng = np.random.default_rng(717)
    sparkle = (rng.random(shape[:2]) > 0.985).astype(np.float32)[:, :, None] * frost * win_m
    shimmer[:, :, :3] = np.clip(shimmer[:, :, :3] * (1 + 0.07 * win_m) + sparkle * 0.35, 0, 1)
    fronts += [frozen_t, shimmer]

    pics = backs + fronts
    assert len(pics) == 22
    return [mc.cut(p, M_X0, M_Y0, M_SCALE, CAB_W, CAB_H) for p in pics]


def generate_zcry():
    """The 22 frames, from the committed frame sheet."""
    sheet = Image.open(ZCRY_SHEET).convert("RGBA")
    assert sheet.size == (CAB_W, CAB_H * 22), sheet.size
    return [sheet.crop((0, i * CAB_H, CAB_W, (i + 1) * CAB_H)) for i in range(22)]

# ---------------------------------------------------------------------------
# SPRITE 2: zcrf.png — Rolling Dry-Ice Fog (16 frames of 240 x 60 px)
# ---------------------------------------------------------------------------

FOG_W, FOG_H = 240, 60
FOG_FLOOR_Y = 48.0


def generate_zcrf():
    """Generate 16 frames (240 x 60 RGBA) of realistic rolling dry-ice floor fog.

    Features many overlapping round billows of varied sizes (bigger near cabinet,
    smaller at leading edges), curl-warped wispy tops, denser whiter low floor pool,
    thin leading-edge tendrils, and organic shape-shifting from frame to frame.
    """
    S_fog = 2
    X, Y = make_grid(FOG_W, FOG_H, S_fog)
    H, W = X.shape

    # Pre-generate smooth multi-scale noise fields for curl warp & wispy detail
    warp_nx_a = make_fbm(H, W, [(6.0 * S_fog, 0.40), (14.0 * S_fog, 0.60)], 5101)
    warp_nx_b = make_fbm(H, W, [(5.5 * S_fog, 0.45), (13.0 * S_fog, 0.55)], 5107)
    warp_ny_a = make_fbm(H, W, [(6.0 * S_fog, 0.40), (14.0 * S_fog, 0.60)], 5203)
    warp_ny_b = make_fbm(H, W, [(5.5 * S_fog, 0.45), (13.0 * S_fog, 0.55)], 5209)
    wisp_a    = make_fbm(H, W, [(2.2 * S_fog, 0.35), (5.5 * S_fog, 0.40), (13.0 * S_fog, 0.25)], 5301)
    wisp_b    = make_fbm(H, W, [(2.0 * S_fog, 0.40), (5.0 * S_fog, 0.35), (11.0 * S_fog, 0.25)], 5309)
    fine_n    = make_fbm(H, W, [(1.4 * S_fog, 0.55), (3.6 * S_fog, 0.45)], 5401)

    # Build a rich hierarchy of ~95 round overlapping billows across 3 depth layers (0=back, 1=mid, 2=front)
    # Tuple: (depth, x0, y0, vx, vy, r_base, aspect, phase, morph_freq, birth, wt, kind)
    rng = np.random.default_rng(7711)
    billows = []

    # A) Big round core billows mounding around the cabinet plinth (x 74..166)
    for i in range(24):
        depth = i % 3
        u = (i + 0.5) / 24.0
        x0 = 76.0 + u * 88.0 + rng.uniform(-5.0, 5.0)
        dist_c = abs(x0 - 120.0) / 46.0
        arch = max(0.25, 1.0 - 0.42 * dist_c * dist_c)
        # Bigger near cabinet, round (aspect close to 1.0-1.22, NOT long sausages!)
        r_base = rng.uniform(7.5, 13.5) * (0.78 + 0.30 * arch)
        aspect = rng.uniform(0.95, 1.24)
        # Stacked heights: back layer slightly taller, front layer hugging lower
        layer_lift = [7.5, 4.0, 0.8][depth]
        y0 = 46.5 - rng.uniform(0.5, 11.5 * arch) - layer_lift * arch * rng.uniform(0.4, 1.0)
        vx = (x0 - 120.0) * rng.uniform(0.05, 0.14) + rng.uniform(-1.2, 1.2)
        vy = rng.uniform(-0.35, 0.15)
        phase = rng.uniform(0.0, 2.0 * math.pi)
        mfreq = rng.uniform(0.55, 0.95)
        birth = rng.uniform(0.0, 0.9)
        wt = rng.uniform(0.72, 1.05) * (0.85 if depth == 0 else 1.0)
        billows.append((depth, x0, y0, vx, vy, r_base, aspect, phase, mfreq, birth, wt, "core"))

    # B) Medium & small rolling billows spreading outward left & right to x ~ 8..232
    #    Radius shrinks clearly with distance from cabinet -> bigger near cabinet, smaller at leading edges!
    for side in (-1.0, 1.0):
        for k in range(26):
            depth = k % 3
            frac = (k + rng.uniform(0.1, 0.9)) / 26.0  # 0 = near cabinet, 1 = leading edge
            x0 = 120.0 + side * (26.0 + rng.uniform(-8.0, 10.0))
            target_dist = 18.0 + (frac ** 0.92) * 94.0 + rng.uniform(-4.0, 4.0)
            vx = side * (target_dist / 5.0)
            # Clear size progression: r ~ 9-12 near cabinet -> r ~ 3.5-5.8 at leading edge!
            r_base = (10.8 * (1.0 - 0.62 * frac) + 1.4) * rng.uniform(0.75, 1.22)
            aspect = rng.uniform(0.92, 1.26)
            # Height envelope: taller near cabinet, low & tumbling near leading edges
            max_lift = (14.5 * (1.0 - 0.72 * frac) + 2.0) * ([1.0, 0.72, 0.42][depth])
            y0 = 47.0 - rng.uniform(0.0, max_lift)
            vy = rng.uniform(-0.30, 0.18)
            phase = rng.uniform(0.0, 2.0 * math.pi)
            mfreq = rng.uniform(0.60, 1.15)
            birth = 0.10 + 0.55 * frac
            wt = (0.95 - 0.25 * frac) * rng.uniform(0.75, 1.05)
            billows.append((depth, x0, y0, vx, vy, r_base, aspect, phase, mfreq, birth, wt, "roll"))

    # C) Small curling crest puffs perched along the upper surface (give bumpy, curling wispy tops!)
    for i in range(26):
        side = -1.0 if (i % 2 == 0) else 1.0
        frac = (i // 2 + rng.uniform(0.0, 0.9)) / 13.0
        x0 = 120.0 + side * (8.0 + frac * 28.0)
        vx = side * (frac * 15.0 + rng.uniform(0.0, 3.0))
        r_base = (6.2 * (1.0 - 0.45 * frac) + 1.5) * rng.uniform(0.75, 1.15)
        aspect = rng.uniform(0.85, 1.15)
        y0 = 42.5 - (15.0 * (1.0 - 0.68 * frac)) * rng.uniform(0.55, 1.05)
        vy = rng.uniform(-0.65, -0.15)  # gently curls upward
        phase = rng.uniform(0.0, 2.0 * math.pi)
        mfreq = rng.uniform(0.75, 1.25)
        birth = 0.45 + 0.75 * frac
        wt = rng.uniform(0.45, 0.72)
        billows.append((0, x0, y0, vx, vy, r_base, aspect, phase, mfreq, birth, wt, "crest"))

    # D) Thin wispy tendrils creeping ahead at the left/right leading edges & draping over floor lip
    tendrils = []
    for side in (-1.0, 1.0):
        for k in range(5):
            y_t = 46.8 + rng.uniform(-3.0, 2.2)
            x_reach = 82.0 + k * 8.5 + rng.uniform(-3.0, 4.0)
            rx_t = rng.uniform(10.0, 18.0)
            ry_t = rng.uniform(1.8, 3.2)
            phase = rng.uniform(0.0, 2.0 * math.pi)
            tendrils.append((side, x_reach, y_t, rx_t, ry_t, phase, "lead"))
    for k in range(14):
        # Soft wispy drapes hanging gently over the floor front edge y=48..57
        u = (k + rng.uniform(0.15, 0.85)) / 14.0
        x_end = 18.0 + u * 204.0
        y_t = 50.2 + rng.uniform(0.0, 3.6)
        rx_t = rng.uniform(5.5, 10.5)
        ry_t = rng.uniform(2.6, 4.6)
        phase = rng.uniform(0.0, 2.0 * math.pi)
        tendrils.append((1.0, x_end, y_t, rx_t, ry_t, phase, "drape"))

    frames = []
    for f in range(16):
        # Same timing of growth, full churn, and fading as before:
        # 0: initial dense jets at plinth seams
        # 1-5: billows grow & roll out left & right reaching x ~ 5..235
        # 6-8: full, thick, billows shifting shape and churning
        # 9-15: thins, lifts slightly, breaks into soft wisps, faint wisps at 15
        if f == 0:
            t_adv = 0.08
            global_alpha = 0.88
            evap = 0.0
            rise = 0.0
            spread_clip = 48.0
        elif f <= 5:
            p = f / 5.0
            t_adv = 0.45 + 4.75 * (1.0 - (1.0 - p) ** 1.38)
            global_alpha = 0.90 + 0.10 * p
            evap = 0.0
            rise = 0.0
            spread_clip = 50.0 + 68.0 * p
        elif f <= 8:
            t_adv = 5.20 + (f - 5) * 0.58
            global_alpha = 1.00 - 0.02 * (f - 6)
            evap = 0.03 * (f - 5)
            rise = 0.45 * (f - 5)
            spread_clip = 118.0
        else:
            p = (f - 8) / 7.0
            t_adv = 6.95 + (f - 8) * 0.36
            global_alpha = 0.94 * ((1.0 - p) ** 1.15) + 0.16 * (1.0 - 0.35 * p)
            evap = 0.10 + 0.64 * p
            rise = 1.3 + 6.5 * p
            spread_clip = 118.0

        # Time-evolving curl warp field so billow shapes genuinely curl & morph from frame to frame!
        blend_t = 0.5 + 0.5 * math.sin(f * 0.48)
        sx_a = int(round(f * 3.4 * S_fog))
        sy_a = int(round(-f * 1.4 * S_fog))
        sx_b = int(round(-f * 2.6 * S_fog))
        sy_b = int(round(-f * 0.9 * S_fog))

        wx_n = (1.0 - blend_t) * np.roll(np.roll(warp_nx_a, sx_a, axis=1), sy_a, axis=0) + \
               blend_t * np.roll(np.roll(warp_nx_b, sx_b, axis=1), sy_b, axis=0)
        wy_n = (1.0 - blend_t) * np.roll(np.roll(warp_ny_a, sx_b, axis=1), sy_a, axis=0) + \
               blend_t * np.roll(np.roll(warp_ny_b, sx_a, axis=1), sy_b, axis=0)

        # Curl stronger near the wispy tops (y < 42), calmer in the dense heavy floor pool (y ~ 45..49)
        top_curl_w = smoothstep(49.0, 22.0, Y) * (0.65 + 0.35 * min(f / 5.0, 1.0)) + 0.18
        # Slight outward horizontal curl away from cabinet center on tops!
        out_dir = np.tanh((X - 120.0) / 35.0)
        Xw = X + ((wx_n - 0.5) * 9.5 - out_dir * 2.5 * smoothstep(44.0, 20.0, Y)) * top_curl_w
        Yw = Y + (wy_n - 0.5) * 6.5 * top_curl_w

        wisp_n = 0.55 * np.roll(np.roll(wisp_a, sx_a, axis=1), sy_a, axis=0) + \
                 0.45 * np.roll(np.roll(wisp_b, sx_b, axis=1), sy_b, axis=0)
        fine_shift = np.roll(fine_n, int(round(f * 2.2 * S_fog)), axis=1)

        # Layer-by-layer volumetric composition (back -> mid -> front) so individual round billows
        # read clearly with soft cool blue-gray crevices between overlapping puffs!
        canvas = np.zeros((H, W, 4), dtype=np.float32)

        # Soft boundary envelopes
        edge_x = smoothstep(0.0, 10.0, X) * smoothstep(239.0, 229.0, X)
        top_fade = smoothstep(8.0, 21.0, Y)
        drape_lim = 54.0 + 5.2 * (wisp_n - 0.5)
        bot_fade = 1.0 - smoothstep(FOG_FLOOR_Y - 1.0, drape_lim, Y) * (0.62 + 0.38 * smoothstep(54.0, 59.0, Y))
        bot_fade *= smoothstep(59.8, 56.5, Y)

        # Cool shadow vs bright white dry-ice palette
        col_deep = np.array([0.52, 0.63, 0.77], dtype=np.float32)
        col_mid  = np.array([0.78, 0.85, 0.93], dtype=np.float32)
        col_hi   = np.array([0.99, 0.995, 1.00], dtype=np.float32)

        # Low-height boost: real dry-ice fog is densest and brightest white low down near the floor!
        low_dense = smoothstep(32.0, 47.0, Y) * smoothstep(55.0, 47.5, Y)

        # Render each depth layer (0=back/crests, 1=mid, 2=front)
        for layer_d in (0, 1, 2):
            lay_dens = np.zeros((H, W), dtype=np.float32)
            lay_lit  = np.zeros((H, W), dtype=np.float32)
            lay_dom  = np.zeros((H, W), dtype=np.float32)  # strongest single-billow prominence for crisp puff domes

            for (depth, x0, y0, vx, vy, r_base, aspect, phase, mfreq, birth, wt, kind) in billows:
                if depth != layer_d:
                    continue
                age = t_adv - birth
                if age <= -0.30:
                    continue
                grow = min(1.0, max(0.0, (age + 0.30) / 1.25))
                if f == 0 and kind != "core":
                    continue

                # Billows shift shape, pulse in radius, and tumble organically from frame to frame!
                pulse = 1.0 + 0.20 * math.sin(phase + f * mfreq)
                asp_t = aspect * (1.0 + 0.14 * math.cos(phase * 1.4 + f * mfreq * 0.85))
                wob_x = 3.2 * math.sin(phase + f * 0.62)
                wob_y = 2.2 * math.cos(phase * 1.2 + f * 0.56)

                cx = x0 + vx * max(age, 0.0) + wob_x
                dx_c = cx - 120.0
                if abs(dx_c) > spread_clip - 6.0:
                    cx = 120.0 + math.copysign(spread_clip - 6.0, dx_c)
                cy = y0 + vy * max(age, 0.0) + wob_y - rise * (0.50 + 0.50 * math.sin(phase + 0.7))

                r = r_base * (0.45 + 0.62 * grow) * pulse
                if f == 0:
                    r *= 0.56
                rx = max(2.2, r * asp_t)
                ry = max(2.0, r / math.sqrt(asp_t))

                # Evaluate puff in curl-warped coordinates so edges & tops curl into organic wisps!
                nx = (Xw - cx) / rx
                ny = (Yw - cy) / ry
                r2 = nx * nx + ny * ny
                k = np.maximum(1.0 - r2, 0.0)
                if k.max() <= 0.0:
                    continue
                # Smooth billow kernel (full rounded interior, soft feathered outer ramp)
                k_val = (k * k) * wt * grow

                # Individual round puff shading: bright upper-left dome, cool underside/crevice
                puff_shade = np.clip(0.56 - 0.54 * ny - 0.18 * nx + 0.18 * (1.0 - r2), 0.0, 1.0)
                if kind == "crest":
                    # Wispy curling tops are slightly airier & backlit bright white
                    k_val *= 0.72
                    puff_shade = np.clip(puff_shade + 0.18, 0.0, 1.0)

                lay_dens += k_val
                lay_lit  += k_val * puff_shade
                lay_dom   = np.maximum(lay_dom, k_val * (0.45 + 0.55 * puff_shade))

            # Frame 0-2 irregular billowing seam jets bursting from plinth base (x 78..162)
            if layer_d == 2 and f <= 2:
                jet_s = 1.0 - 0.34 * f
                for (jx, jy, jrx, jry, jw) in [
                    (78.0 - f * 6.5, 46.5, 8.5 + f * 4.5, 5.2 + f * 2.2, 1.05),
                    (86.0 - f * 3.0, 44.8, 10.5 + f * 3.0, 7.0 + f * 2.2, 0.95),
                    (98.0 - f * 1.0, 46.2, 11.5 + f * 2.5, 6.2 + f * 2.0, 0.90),
                    (112.0,          44.5, 13.0 + f * 2.5, 8.2 + f * 2.6, 1.00),
                    (126.0,          45.8, 12.0 + f * 2.5, 6.8 + f * 2.2, 0.95),
                    (141.0 + f * 1.0, 44.6, 10.8 + f * 2.5, 7.2 + f * 2.2, 0.92),
                    (154.0 + f * 3.5, 45.8, 9.8 + f * 3.5, 6.0 + f * 2.2, 0.96),
                    (163.0 + f * 6.5, 46.6, 8.0 + f * 4.5, 4.8 + f * 2.0, 1.05),
                ]:
                    nx = (Xw - jx) / jrx
                    ny = (Yw - jy) / jry
                    k = np.maximum(1.0 - (nx * nx + ny * ny), 0.0)
                    k2 = k * k * jw * jet_s
                    lay_dens += k2
                    lay_lit += k2 * np.clip(0.66 - 0.45 * ny - 0.12 * nx, 0.0, 1.0)
                    lay_dom = np.maximum(lay_dom, k2)

            # Carve curling wispy texture: keep round billow bodies full & sculptural,
            # while curling/fraying the upper tops into soft wisps!
            top_wisp_carve = 0.08 + 0.30 * smoothstep(42.0, 20.0, Y) + 0.36 * evap
            w_mod = smoothstep(top_wisp_carve - 0.25, top_wisp_carve + 0.42, wisp_n * 0.72 + fine_shift * 0.28)
            body_full = 0.56 - 0.28 * smoothstep(42.0, 22.0, Y) - 0.26 * evap
            lay_d = lay_dens * (np.clip(body_full, 0.14, 0.62) + 0.68 * w_mod) * edge_x * top_fade * bot_fade

            # Gentle layer-specific softness (preserves overlapping round billow domes!)
            lay_d = blur_arr(np.clip(lay_d / 2.2, 0.0, 1.0), radius=0.60 * S_fog) * 2.2

            # Layer alpha (back layer fuller/billowy, front layer denser & brighter low down)
            layer_gain = [1.05, 1.25, 1.45][layer_d]
            lay_a = (1.0 - np.exp(-lay_d * layer_gain)) * global_alpha

            # Individual billow lighting + directional slope highlight + dense white floor glow
            avg_sh = lay_lit / np.maximum(lay_dens, 1e-4)
            gy, gx = np.gradient(lay_d)
            slope_hi = np.clip(0.54 - 2.4 * gy - 0.65 * gx, 0.0, 1.0)
            # Crevice shading tucked between overlapping round billows
            crevice = np.clip(lay_d * 0.24 - lay_dom * 0.46, 0.0, 0.42)
            depth_tint = [-0.05, 0.02, 0.10][layer_d]
            under_ao = smoothstep(FOG_FLOOR_Y + 0.5, FOG_FLOOR_Y + 8.5, Y) * 0.32
            lum = np.clip(
                0.34 + 0.36 * avg_sh + 0.25 * slope_hi + 0.22 * low_dense + depth_tint
                - crevice * 0.58 - under_ao + (fine_shift - 0.5) * 0.10,
                0.0, 1.0
            )
            # Smooth 3-stop shading: cool blue-gray hollow -> soft blue-white -> bright snowy white
            rgb = np.where(
                lum[:, :, None] < 0.5,
                col_deep * (1.0 - 2.0 * lum[:, :, None]) + col_mid * (2.0 * lum[:, :, None]),
                col_mid * (2.0 - 2.0 * lum[:, :, None]) + col_hi * (2.0 * lum[:, :, None] - 1.0),
            )
            blend_layer_inplace(canvas, np.clip(rgb, 0.0, 1.0), np.clip(lay_a, 0.0, 0.90))

        # Dense bright-white low-lying dry-ice pool hugging the floor (y 42..49) so low fog reads heavy & bright!
        if f >= 1:
            pool_half = min(spread_clip - 10.0, 40.0 + t_adv * 12.5)
            pool_x = smoothstep(pool_half + 14.0, pool_half * 0.30, np.abs(X - 120.0))
            pool_y = np.exp(-(((Y - (46.5 - rise * 0.50)) / 3.6) ** 2))
            pool_n = smoothstep(0.18 + 0.40 * evap, 0.74 + 0.15 * evap, wisp_n * 0.7 + fine_shift * 0.3)
            pool_a = pool_x * pool_y * (0.50 + 0.50 * pool_n) * (1.0 - 0.78 * evap) * global_alpha * 0.68
            pool_a = blur_arr(np.clip(pool_a, 0.0, 1.0), radius=0.8 * S_fog) * edge_x * bot_fade
            blend_layer_inplace(canvas, (0.97, 0.99, 1.00), pool_a)

        # Thin wispy tendrils snaking ahead at the leading front edges & soft drapes over the floor lip!
        tend_a = np.zeros((H, W), dtype=np.float32)
        for (side, x_param, y_t, rx_t, ry_t, phase, kind) in tendrils:
            if kind == "lead":
                if f < 2:
                    continue
                reach = min(spread_clip - 2.5, (x_param * min(t_adv / 4.8, 1.16)))
                cx_t = 120.0 + side * reach + 3.2 * math.sin(phase + f * 0.55)
                cy_t = y_t - rise * 0.45 + 1.4 * math.cos(phase + f * 0.5)
                # Curl-warped thin tapering horizontal tendril
                nx = (Xw - cx_t) / (rx_t * 1.15)
                ny = (Yw - cy_t) / (ry_t * 0.85)
                k = np.maximum(1.0 - (nx * nx + ny * ny), 0.0)
                tend_a = np.maximum(tend_a, (k * k) * 0.72 * (0.45 + 0.55 * wisp_n))
            else:
                # Floor-edge drapes curling softly down over y=48..57
                if f < 1:
                    continue
                dist_f = abs(x_param - 120.0)
                if dist_f > spread_clip - 6.0:
                    continue
                cx_t = x_param + 2.5 * math.sin(phase + f * 0.5)
                cy_t = y_t - rise * 0.35 + 0.8 * math.cos(phase + f * 0.45)
                nx = (Xw - cx_t) / rx_t
                ny = (Yw - cy_t) / ry_t
                k = np.maximum(1.0 - (nx * nx + ny * ny), 0.0)
                tend_a = np.maximum(tend_a, (k * k) * 0.48 * (0.40 + 0.60 * wisp_n))

        tend_a = blur_arr(np.clip(tend_a * global_alpha * (1.0 - 0.30 * evap), 0.0, 1.0),
                          radius=0.55 * S_fog) * edge_x * bot_fade
        tend_col = np.where(
            (Y < FOG_FLOOR_Y)[:, :, None],
            np.array([0.94, 0.97, 1.00], dtype=np.float32),
            np.array([0.74, 0.82, 0.91], dtype=np.float32),
        )
        blend_layer_inplace(canvas, tend_col, tend_a)

        # Evaporation breakup on frames 9-15 (smooth coherent drifting wisps rising & fading; frame 15 retains visible faint wisps)
        if f >= 9:
            p = (f - 8) / 7.0
            # Patchy lift off the floor + gentle large-scale ribbon breakup (coherent wisps, NOT tiny noisy dots!)
            lift_gap = smoothstep(FOG_FLOOR_Y + 2.5, FOG_FLOOR_Y - 9.0, Y + (wx_n - 0.5) * 14.0)
            ribbon_n = 0.68 * wx_n + 0.32 * wisp_n
            wisp_keep = smoothstep(0.22 + 0.22 * p, 0.72 + 0.14 * p, ribbon_n + 0.28 * canvas[:, :, 3])
            new_a = canvas[:, :, 3] * (0.45 * (1.0 - p) + 0.85 * wisp_keep) * (1.0 - 0.34 * p * (1.0 - lift_gap))
            new_a = blur_arr(np.clip(new_a, 0.0, 1.0), radius=(0.85 + 0.95 * p) * S_fog) * edge_x * bot_fade
            if f >= 12:
                peak = float(new_a.max())
                target_peak = [0.60, 0.44, 0.30, 0.20][f - 12]
                if peak > 1e-4:
                    new_a = new_a * (target_peak / peak)
                # Thin evaporating wisps scatter light softly (pale cool white, no dark outline rims)
                fade_w = smoothstep(11.0, 14.5, float(f))
                wisp_col = np.array([0.84, 0.90, 0.97], dtype=np.float32)
                canvas[:, :, :3] = canvas[:, :, :3] * (1.0 - 0.75 * fade_w) + wisp_col * (0.75 * fade_w)
            canvas[:, :, 3] = np.clip(new_a, 0.0, 0.90)
        else:
            canvas[:, :, 3] = np.clip(canvas[:, :, 3] * edge_x * top_fade * bot_fade, 0.0, 0.92)

        frames.append(dither_fog(downsample_rgba(canvas, FOG_W, FOG_H)))

    return frames


# the fog's see-through parts are checkered, as Creatures 2's own sprites fake
# translucency (owner, 2026-12-11): every pixel is either fully opaque or
# fully transparent. Where the fog is thick it stays solid; thinner, every
# other pixel (a checkerboard); thinner still, one in four; the faintest gone.
FOG_SOLID, FOG_CHECKER, FOG_SPARSE = 190, 95, 40


def dither_fog(im):
    a = np.asarray(im).copy()
    al = a[:, :, 3].astype(int)
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    checker = (xs + ys) % 2 == 0
    sparse = (xs % 2 == 0) & (ys % 2 == 0)
    keep = (al >= FOG_SOLID) | ((al >= FOG_CHECKER) & checker) | ((al >= FOG_SPARSE) & sparse)
    a[:, :, 3] = np.where(keep, 255, 0)
    a[~keep, :3] = 0
    return Image.fromarray(a, "RGBA")


# ---------------------------------------------------------------------------
# SPRITE 3: zcrb.png — Lab CRT Monitor Readout, without the creature (24 frames of 59 x 51 px)
# ---------------------------------------------------------------------------

CRT_W, CRT_H = 59, 51

# Exact horizontal span [x_start, x_end) per row matching ref/screen-mask.png (59x51)
# Guarantees 100% pixel-exact opacity inside the bezel glass without reading any reference pixels.
SCREEN_MASK_SPANS = [
    (15, 46), (6, 54), (3, 56), (3, 56), (2, 57), (2, 57), (2, 58), (1, 58),
    (1, 58), (1, 58), (1, 58), (1, 58), (1, 58), (1, 58), (1, 58), (1, 58),
    (1, 58), (1, 58), (1, 59), (1, 59), (1, 59), (0, 59), (0, 59), (0, 59),
    (0, 59), (0, 59), (1, 59), (1, 59), (1, 59), (1, 59), (1, 59), (1, 59),
    (1, 59), (1, 59), (1, 59), (1, 59), (1, 59), (1, 59), (1, 58), (1, 58),
    (1, 58), (1, 58), (2, 58), (2, 58), (2, 58), (2, 58), (3, 57), (3, 57),
    (3, 56), (5, 54), (10, 46),
]


def get_screen_mask():
    """Return boolean (51, 59) mask matching ref/screen-mask.png exactly."""
    m = np.zeros((CRT_H, CRT_W), dtype=bool)
    for y, (x0, x1) in enumerate(SCREEN_MASK_SPANS):
        m[y, x0:x1] = True
    return m


def _sdf_union(*sdfs):
    out = sdfs[0]
    for s in sdfs[1:]:
        out = np.minimum(out, s)
    return out


def _sdf_smin(a, b, k=1.8):
    """Smooth minimum union for organic silhouettes."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1.0 - h) + a * h - k * h * (1.0 - h)


def ecg_waveform(phase):
    """Classic P-QRS-T ECG wave height in [-0.38, 1.0] for phase in [0, 1) (repeating)."""
    p = phase % 1.0
    # P wave (gentle positive bump around 0.22)
    val = 0.20 * math.exp(-((p - 0.22) / 0.045) ** 2)
    # Q dip (small negative around 0.34)
    val -= 0.16 * math.exp(-((p - 0.34) / 0.018) ** 2)
    # R spike (sharp tall positive spike at 0.38)
    val += 1.00 * math.exp(-((p - 0.38) / 0.017) ** 2)
    # S dip (sharp negative dip at 0.425)
    val -= 0.36 * math.exp(-((p - 0.425) / 0.019) ** 2)
    # T wave (medium smooth positive hump at 0.58)
    val += 0.30 * math.exp(-((p - 0.58) / 0.060) ** 2)
    return val


def render_crt_frame(mask, base_bg, scan_mult, glass_hi, vignette, mode, sub_idx=0):
    """Render one 59 x 51 CRT readout frame at 1x: the screen and its heart
    monitor, without the creature (art/cryo_reader.py adds the creature's
    outline and the change effects on the player's machine).
    Opaque (alpha=255) strictly inside `mask` and transparent (alpha=0) outside.
    """
    ys, xs = np.mgrid[0:CRT_H, 0:CRT_W].astype(np.float32)

    # Phosphor emission buffer (intensity in [0, 1.5])
    phosphor = np.zeros((CRT_H, CRT_W), dtype=np.float32)

    if mode == "idle":
        # Dark nearly black-green screen, dim flat ECG baseline, slowly blinking standby pip
        # Flat dim baseline along y=43
        bl = np.exp(-((ys - 43.0) / 0.55) ** 2) * (xs >= 5) * (xs <= 53) * 0.18
        phosphor += bl
        # Slow blink cycle over frames 0..3: bright on 1-2, dim on 0 & 3
        blink = [0.18, 0.55, 0.82, 0.42][sub_idx % 4]
        # Small clean standby block pip in center-ish (4x3 px, no letters/numbers)
        pip = ((xs >= 27) & (xs <= 31) & (ys >= 21) & (ys <= 23)).astype(np.float32) * blink
        # Tiny sweeping dim dot on baseline
        dot_x = 12.0 + (sub_idx % 4) * 11.5
        dot = np.exp(-((xs - dot_x) ** 2 + (ys - 43.0) ** 2) / 1.8) * 0.48
        phosphor += pip + dot

        # Very dark green-black CRT field
        field = np.zeros((CRT_H, CRT_W, 3), dtype=np.float32)
        field[:, :, 0] = 0.025
        field[:, :, 1] = 0.095
        field[:, :, 2] = 0.028
        field *= vignette[:, :, None] * scan_mult[:, :, None]
        # Add phosphor glow
        bloom = blur_arr(np.clip(phosphor, 0, 1), radius=1.8)
        p_col = np.stack([
            0.18 * phosphor + 0.08 * bloom,
            0.85 * phosphor + 0.42 * bloom,
            0.20 * phosphor + 0.10 * bloom,
        ], axis=2)
        rgb = np.clip(field + p_col + glass_hi[:, :, None] * 0.12, 0.0, 1.0)
        rgba = np.zeros((CRT_H, CRT_W, 4), dtype=np.float32)
        rgba[:, :, :3] = rgb
        rgba[:, :, 3] = mask.astype(np.float32)
        return arr_to_pil(rgba)

    # ---- Heart Monitor (ECG) along bottom band (y 38..48, baseline y=44.5) ----
    ecg_x0, ecg_x1 = 4, 54
    ecg_w = ecg_x1 - ecg_x0  # 50 px
    base_y = 44.5

    # Thin dim baseline across band
    bl = np.exp(-(((ys - base_y) / 0.55) ** 2)) * (xs >= ecg_x0) * (xs <= ecg_x1) * 0.16
    phosphor = np.maximum(phosphor, bl)

    # Write-head position (sweeps left to right, wrapping seamlessly!)
    if mode == "steady":
        # 1 full sweep across ecg_w over 8 frames, 1 beat across width
        head_u = (sub_idx / 8.0) % 1.0
        beats_across = 1.0
        amp_px = 5.4
        erase_gap = 0.11  # fraction of width erased ahead of write head
    else:
        # Racing: 2 full sweeps per 12 frames (6 frames/sweep -> seamless loop!), 3.5 beats across width
        head_u = ((sub_idx * 2.0) / 12.0) % 1.0
        beats_across = 3.0  # Integer beats across width ensures seamless continuity at wrap!
        amp_px = 6.2
        erase_gap = 0.10

    # Sample polyline across ecg_x0..ecg_x1 at 0.5 px resolution for crisp connected QRS spikes!
    num_pts = ecg_w * 2 + 1
    us = np.linspace(0.0, 1.0, num_pts)
    pxs = ecg_x0 + us * ecg_w
    pys = np.array([base_y - amp_px * ecg_waveform(u * beats_across) for u in us], dtype=np.float32)

    ecg_img = np.zeros((CRT_H, CRT_W), dtype=np.float32)
    for i in range(num_pts - 1):
        u_mid = 0.5 * (us[i] + us[i + 1])
        # Age behind write head (wrapping in [0, 1)): 0 = right at write head, 1 = just ahead of write head
        age = (head_u - u_mid) % 1.0
        if age > (1.0 - erase_gap):
            # Erased gap ahead of write head!
            continue
        # Trail brightness decays smoothly behind write head (bright & crisp!)
        trail = max(0.24, (1.0 - age / (1.0 - erase_gap)) ** 1.25)
        # Segment distance on pixels in bounding box
        x_lo = max(0, int(min(pxs[i], pxs[i + 1])) - 2)
        x_hi = min(CRT_W, int(max(pxs[i], pxs[i + 1])) + 3)
        y_lo = max(36, int(min(pys[i], pys[i + 1])) - 2)
        y_hi = min(CRT_H, int(max(pys[i], pys[i + 1])) + 3)
        dseg = sdf_segment(xs[y_lo:y_hi, x_lo:x_hi], ys[y_lo:y_hi, x_lo:x_hi],
                           pxs[i], pys[i], pxs[i + 1], pys[i + 1])
        seg_val = (1.0 - smoothstep(0.38, 0.98, dseg)) * (1.22 * trail)
        ecg_img[y_lo:y_hi, x_lo:x_hi] = np.maximum(ecg_img[y_lo:y_hi, x_lo:x_hi], seg_val)

    # Bright glowing write-head dot right at head_u
    hx = ecg_x0 + head_u * ecg_w
    hy = base_y - amp_px * ecg_waveform(head_u * beats_across)
    head_dot = np.exp(-((xs - hx) ** 2 + (ys - hy) ** 2) / 1.85) * 1.50
    ecg_img = np.maximum(ecg_img, head_dot)

    phosphor = np.maximum(phosphor, ecg_img)

    # ---- Phosphor bloom & CRT green color mapping (matching ref/screen-now-4x.png green family) ----
    p_clip = np.clip(phosphor, 0.0, 1.5)
    bloom_tight = blur_arr(np.clip(p_clip, 0, 1), radius=1.2)
    bloom_wide = blur_arr(np.clip(p_clip, 0, 1), radius=3.0)

    # Rich dark phosphor green field + bright vibrant emerald-lime strokes + hot white-green peaks
    hot = smoothstep(0.85, 1.45, p_clip)
    rgb = base_bg.copy()
    # Add glow & strokes in the exact bright green family of ref/screen-now-4x.png
    rgb[:, :, 0] += 0.22 * p_clip + 0.14 * bloom_tight + 0.06 * bloom_wide + 0.45 * hot
    rgb[:, :, 1] += 0.72 * p_clip + 0.34 * bloom_tight + 0.16 * bloom_wide + 0.22 * hot
    rgb[:, :, 2] += 0.20 * p_clip + 0.12 * bloom_tight + 0.05 * bloom_wide + 0.40 * hot

    # Subtle scanlines, corner vignette, and faint upper-left curved glass highlight
    rgb *= scan_mult[:, :, None]
    rgb *= vignette[:, :, None]
    rgb += glass_hi[:, :, None] * np.array([0.24, 0.30, 0.24], dtype=np.float32)

    rgba = np.zeros((CRT_H, CRT_W, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(rgb, 0.0, 1.0)
    rgba[:, :, 3] = mask.astype(np.float32)
    return arr_to_pil(rgba)


def generate_zcrb():
    """Generate the reader's 24 base frames (59 x 51 RGBA): 0-3 idle, 4-11 a
    slow steady heartbeat, 12-23 the heart racing while a change is made.
    The creature is not in them: art/cryo_reader.py (madeart/cryo_reader.cpp
    in the engine) lays the outline of a real creature over them, from the
    player's own game, and makes the reader's 64 pictures (zcrt)."""
    mask = get_screen_mask()
    ys, xs = np.mgrid[0:CRT_H, 0:CRT_W].astype(np.float32)

    # CRT screen curvature shading: vignette toward rounded corners, faint upper-left glass highlight, scanlines
    nx = (xs - 29.0) / 29.5
    ny = (ys - 25.0) / 25.5
    r2 = nx * nx + ny * ny
    vignette = np.clip(1.04 - 0.34 * (r2 ** 1.25), 0.50, 1.0)

    # Subtle horizontal CRT scanlines (14% darker on odd rows)
    scan_mult = np.where((np.arange(CRT_H)[:, None] % 2) == 0, 1.02, 0.87).astype(np.float32)
    scan_mult = np.broadcast_to(scan_mult, (CRT_H, CRT_W)).copy()

    # Faint curved glass highlight in upper-left
    gh = np.exp(-(((xs - 14.0) / 14.0) ** 2 + ((ys - 10.0) / 9.0) ** 2)) * 0.42
    gh += np.exp(-(((xs - 9.0) / 5.5) ** 2 + ((ys - 7.5) / 4.0) ** 2)) * 0.25

    # Active background phosphor field (darker green matching screen-now-4x emerald family)
    center_glow = np.exp(-((xs - 29.0) ** 2 / 480.0 + (ys - 21.0) ** 2 / 360.0))
    base_bg = np.stack([
        0.045 + 0.055 * center_glow,
        0.240 + 0.155 * center_glow,
        0.048 + 0.052 * center_glow,
    ], axis=2).astype(np.float32)

    frames = []
    for i in range(4):
        frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "idle", i))
    for i in range(8):
        frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "steady", i))
    for i in range(12):
        frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "change", i))
    return frames


# ---------------------------------------------------------------------------
# SPRITE 4: zcrc.png — the cabinet's splice counter (28 frames)
# ---------------------------------------------------------------------------

# The cabinet's small screen's bezel (M_SCREEN in the masters, x 58.7-73.9,
# y 25.7-36.1 of the frame), in the cabinet sprite's pixels; the counter
# covers it exactly
CNT_X0, CNT_Y0, CNT_W, CNT_H = 59, 26, 15, 10

# 3 x 5 digits, rows top to bottom, "#" lit
DIGITS = {
    "0": ["###", "#.#", "#.#", "#.#", "###"],
    "1": [".#.", "##.", ".#.", ".#.", "###"],
    "2": ["###", "..#", "###", "#..", "###"],
    "3": ["###", "..#", ".##", "..#", "###"],
    "4": ["#.#", "#.#", "###", "..#", "..#"],
    "5": ["###", "#..", "###", "..#", "###"],
    "6": ["###", "#..", "###", "#.#", "###"],
    "7": ["###", "..#", ".#.", ".#.", ".#."],
    "8": ["###", "#.#", "###", "#.#", "###"],
    "9": ["###", "#.#", "###", "..#", "###"],
}
SNOWFLAKE = [
    "#..#..#",
    ".#.#.#.",
    "..###..",
    "#######",
    "..###..",
    ".#.#.#.",
    "#..#..#",
]


def counter_mask():
    """The counter's pixels: the whole bezel but its corners, CNT_H x CNT_W."""
    m = np.ones((CNT_H, CNT_W), bool)
    for y, x in ((0, 0), (0, CNT_W - 1), (CNT_H - 1, 0), (CNT_H - 1, CNT_W - 1)):
        m[y, x] = False
    return m


def generate_zcrc(zcry_frames):
    """The splice counter on the cabinet's small screen (2 3 303 in
    additions/cryo-chamber.cos, laid exactly over it): 0-25 the number of
    two-creature splices so far ("00"-"25") with a bar filling toward the 25
    needed, 26 unlocked (a snowflake), 27 the screen off (the cabinet's own
    dark screen). Green phosphor on a lit glass inside the screen's bezel
    (the bezel's own pixels kept); 15 x 10, the bezel's whole size."""
    m = counter_mask()
    crop = (CNT_X0, CNT_Y0, CNT_X0 + CNT_W, CNT_Y0 + CNT_H)
    off = np.asarray(zcry_frames[4].crop(crop)).astype(np.float32) / 255.0
    ys, xs = np.mgrid[0:CNT_H, 0:CNT_W]
    glass = (xs >= 1) & (xs <= CNT_W - 2) & (ys >= 1) & (ys <= CNT_H - 2)
    # the glass, lit but dim so the digits stand out; scanlines
    field = np.where(glass[:, :, None], off[:, :, :3] * 0.35 + np.array([0.03, 0.13, 0.06]), off[:, :, :3])
    field *= np.where(glass & (ys % 2 == 0), 1.0, np.where(glass, 0.86, 1.0))[:, :, None]
    on = np.array([0.62, 1.00, 0.58])     # a lit stroke
    dim = np.array([0.10, 0.36, 0.11])    # the bar's unlit part

    def finish(rgb):
        a = np.zeros((CNT_H, CNT_W, 4), np.float32)
        a[:, :, :3] = np.clip(rgb, 0.0, 1.0)
        a[:, :, 3] = m
        return arr_to_pil(a)

    def glow(level):
        """A stroke's soft spill onto the glass around it."""
        g = np.zeros_like(level)
        p = np.pad(level, 1)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            g = np.maximum(g, p[1 + dy:1 + dy + CNT_H, 1 + dx:1 + dx + CNT_W])
        return np.clip(g - level, 0, 1) * 0.22 * glass

    frames = []
    for n in range(26):
        level = np.zeros((CNT_H, CNT_W), np.float32)
        text = f"{n:02d}"
        x0 = 4                      # two digits, 3 px each and a gap: x 4-10
        for k, ch in enumerate(text):
            for r, row in enumerate(DIGITS[ch]):
                for c, v in enumerate(row):
                    if v == "#":
                        level[1 + r, x0 + k * 4 + c] = 1.0
        rgb = field + glow(level)[:, :, None] * on + level[:, :, None] * (on - field)
        # the bar: 11 px at x 2-12, row 7, lit in proportion to 25
        filled = n * 11 // 25
        for i in range(11):
            col = on * 0.85 if i < filled else dim
            rgb[7, 2 + i] = col
        frames.append(finish(rgb))
    # 26: unlocked
    level = np.zeros((CNT_H, CNT_W), np.float32)
    for r, row in enumerate(SNOWFLAKE):
        for c, v in enumerate(row):
            if v == "#":
                level[1 + r, 4 + c] = 1.0
    ice = np.array([0.70, 1.00, 0.86])
    rgb = field + glow(level)[:, :, None] * ice + level[:, :, None] * (ice - field)
    frames.append(finish(rgb))
    # 27: off, the cabinet's own dark screen
    frames.append(finish(off[:, :, :3]))
    return frames


# ---------------------------------------------------------------------------
# Previews (for visual verification)
# ---------------------------------------------------------------------------

def make_standin_creature(w=55, h=90):
    """Simple neutral gray stand-in creature silhouette (55 x 90) for in-room.png panel 3."""
    X, Y = make_grid(w, h, 2)
    cx = w * 0.5
    head = sdf_ellipse(X, Y, cx, 29.0, 14.0, 12.5)
    ear_l = sdf_capsule(X, Y, cx - 7.5, 20.0, cx - 12.5, 6.0, 4.2)
    ear_r = sdf_capsule(X, Y, cx + 7.5, 20.0, cx + 12.5, 6.0, 4.2)
    torso = sdf_ellipse(X, Y, cx, 55.0, 13.5, 16.0)
    arm_l = sdf_capsule(X, Y, cx - 12.5, 45.0, cx - 18.5, 64.0, 4.2)
    arm_r = sdf_capsule(X, Y, cx + 12.5, 45.0, cx + 18.5, 64.0, 4.2)
    leg_l = sdf_capsule(X, Y, cx - 6.8, 67.0, cx - 8.0, 84.5, 4.8)
    leg_r = sdf_capsule(X, Y, cx + 6.8, 67.0, cx + 8.0, 84.5, 4.8)
    d = _sdf_smin(_sdf_smin(head, _sdf_union(ear_l, ear_r), 2.0), torso, 3.0)
    d = _sdf_smin(d, _sdf_union(arm_l, arm_r), 2.0)
    d = _sdf_smin(d, _sdf_union(leg_l, leg_r), 2.0)
    m = 1.0 - smoothstep(-0.4, 0.4, d)
    # Soft 3D gray shading so it reads as a creature inside
    sh = np.clip(0.56 - 0.14 * ((X - cx) / 22.0) - 0.10 * ((Y - 40.0) / 45.0), 0.25, 0.72)
    rgba = np.stack([sh, sh * 1.01, sh * 1.03, m], axis=2)
    return downsample_rgba(rgba, w, h)


def build_previews(out_dir, ref_dir, zcry_frames, zcrf_frames, zcrt_frames):
    """Build the 4 verification previews requested by brief.md."""

    # 1. out/sheet-zcry.png: every zcry frame at 3x (NEAREST), composited pairs + back frames, mid gray, numbered
    scale = 3
    cw, ch = CAB_W * scale, CAB_H * scale
    pad = 12
    lbl_h = 18
    # Layout: 22 cells total (4 standalone backs 0..3 + 18 composited fronts 4..21) in 6 cols x 4 rows
    pairs = [
        ("0 (back)", zcry_frames[0], None),
        ("1 (back)", zcry_frames[1], None),
        ("2 (back)", zcry_frames[2], None),
        ("3 (back)", zcry_frames[3], None),
    ]
    for fi in range(4, 22):
        bi = 0 if fi <= 5 else (1 if fi == 6 else (2 if fi <= 15 else 3))
        pairs.append((f"{bi}+{fi}", zcry_frames[bi], zcry_frames[fi]))

    cols = 6
    rows = int(math.ceil(len(pairs) / cols))
    sheet = Image.new("RGB", (cols * (cw + pad) + pad, rows * (ch + lbl_h + pad) + pad), (128, 128, 128))
    draw = ImageDraw.Draw(sheet)
    for idx, (label, b_im, f_im) in enumerate(pairs):
        r, c = divmod(idx, cols)
        ox = pad + c * (cw + pad)
        oy = pad + r * (ch + lbl_h + pad)
        comp = b_im.copy()
        if f_im is not None:
            comp = Image.alpha_composite(comp, f_im)
        comp_s = comp.resize((cw, ch), Image.NEAREST)
        sheet.paste(comp_s, (ox, oy + lbl_h), comp_s)
        draw.text((ox + 4, oy + 2), label, fill=(245, 245, 245))
    sheet.save(os.path.join(out_dir, "sheet-zcry.png"))

    # 2. out/sheet-zcrf.png: every fog frame at 2x on dark background AND on the room crop
    spot_path = os.path.join(ref_dir, "spot-1x.png")
    spot = Image.open(spot_path).convert("RGBA") if os.path.exists(spot_path) else Image.new("RGBA", (280, 260), (60, 50, 40, 255))
    # Crop 240x60 floor strip from spot-1x at offset (15, 176)
    room_strip = spot.crop((15, 176, 15 + FOG_W, 176 + FOG_H)).resize((FOG_W * 2, FOG_H * 2), Image.NEAREST)
    fw, fh = FOG_W * 2, FOG_H * 2
    fpad = 8
    flbl = 16
    # 2 columns x 16 rows: left = on dark background, right = on room crop (Wait: 4 cols x 8 rows is more compact!)
    # Let's do 2 side-by-side blocks (dark + room) per frame, arranged 2 frames per row x 8 rows = 4 cols
    f_cols = 2  # 2 frames per row, each frame has [dark | room]
    f_rows = 8
    pair_w = fw * 2 + fpad
    fsheet = Image.new("RGB", (f_cols * (pair_w + fpad) + fpad, f_rows * (fh + flbl + fpad) + fpad), (32, 34, 38))
    fdraw = ImageDraw.Draw(fsheet)
    dark_bg = Image.new("RGBA", (fw, fh), (18, 22, 28, 255))
    for i, fr in enumerate(zcrf_frames):
        r, c = divmod(i, f_cols)
        ox = fpad + c * (pair_w + fpad)
        oy = fpad + r * (fh + flbl + fpad)
        fr2 = fr.resize((fw, fh), Image.NEAREST)
        on_dark = Image.alpha_composite(dark_bg, fr2).convert("RGB")
        on_room = Image.alpha_composite(room_strip, fr2).convert("RGB")
        fsheet.paste(on_dark, (ox, oy + flbl))
        fsheet.paste(on_room, (ox + fw + fpad, oy + flbl))
        fdraw.text((ox + 4, oy + 2), f"frame {i:02d} (dark)", fill=(220, 230, 240))
        fdraw.text((ox + fw + fpad + 4, oy + 2), f"frame {i:02d} (room)", fill=(220, 230, 240))
    fsheet.save(os.path.join(out_dir, "sheet-zcrf.png"))

    # 3. out/in-room.png: spot-1x at 3x in 3 panels side by side:
    #    Panel 1: 0+4 at (85, 48)
    #    Panel 2: 2+14 at (85, 48)
    #    Panel 3: 3 + standin(55x90) + 20 at (85, 48) + fog frame 7 at (15, 176)
    sw, sh = spot.size
    gap = 6
    in_room = Image.new("RGB", (sw * 3 * 3 + gap * 2, sh * 3), (30, 30, 30))
    standin = make_standin_creature(55, 90)
    panel_specs = [
        (0, 4, False, False),
        (2, 14, False, False),
        (3, 20, True, True),
    ]
    for pi, (bi, fi, has_crea, has_fog) in enumerate(panel_specs):
        p = spot.copy()
        # Back layer at (85, 48)
        p.alpha_composite(zcry_frames[bi], (85, 48))
        # Stand-in creature between layers in panel 3 (standing on the cabin's floor, y 154)
        if has_crea:
            # the doorway's middle is x 50.5 -> left = 50.5 - 27.5 = 23
            # the cabin's floor is y 154 -> top = 154 - 90 = 64
            p.alpha_composite(standin, (85 + 23, 48 + 64))
        # Front layer at (85, 48)
        p.alpha_composite(zcry_frames[fi], (85, 48))
        # Fog frame 7 at (15, 176)
        if has_fog:
            p.alpha_composite(zcrf_frames[7], (15, 176))
        p3 = p.convert("RGB").resize((sw * 3, sh * 3), Image.NEAREST)
        in_room.paste(p3, (pi * (sw * 3 + gap), 0))
    in_room.save(os.path.join(out_dir, "in-room.png"))

    # 4. out/sheet-zcrb.png: every screen frame (0..23) at 4x (NEAREST), numbered,
    #    laid over ref/monitor-1x.png (scaled 4x) at offset (12, 14)
    mon_path = os.path.join(ref_dir, "monitor-1x.png")
    mon = Image.open(mon_path).convert("RGBA") if os.path.exists(mon_path) else Image.new("RGBA", (84, 100), (80, 80, 80, 255))
    mw, mh = mon.size
    ms = 4
    mon4 = mon.resize((mw * ms, mh * ms), Image.NEAREST)
    cell_w, cell_h = mw * ms, mh * ms
    cpad = 10
    clbl = 18
    ccols, crows = 8, 8
    csheet = Image.new("RGB", (ccols * (cell_w + cpad) + cpad, crows * (cell_h + clbl + cpad) + cpad), (44, 46, 50))
    cdraw = ImageDraw.Draw(csheet)
    for i, fr in enumerate(zcrt_frames):
        r, c = divmod(i, ccols)
        ox = cpad + c * (cell_w + cpad)
        oy = cpad + r * (cell_h + clbl + cpad)
        cell = mon4.copy()
        fr4 = fr.resize((CRT_W * ms, CRT_H * ms), Image.NEAREST)
        cell.alpha_composite(fr4, (12 * ms, 14 * ms))
        csheet.paste(cell.convert("RGB"), (ox, oy + clbl))
        cdraw.text((ox + 4, oy + 2), f"{i:02d}", fill=(235, 245, 235))
    csheet.save(os.path.join(out_dir, "sheet-zcrb.png"))


# ---------------------------------------------------------------------------
# Main CLI entry point
# ---------------------------------------------------------------------------

def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--from-masters":
        frames = zcry_from_masters(sys.argv[2])
        os.makedirs(os.path.dirname(ZCRY_SHEET), exist_ok=True)
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import master_cut
        master_cut.write_frames(ZCRY_SHEET, frames)
        print("wrote", ZCRY_SHEET)
        return
    if len(sys.argv) < 2:
        print("Usage: python3 cryo_cabinet.py OUT_DIR [REF_DIR]\n"
              "       python3 cryo_cabinet.py --from-masters MASTER_DIR", file=sys.stderr)
        sys.exit(1)

    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    script_dir = os.path.dirname(os.path.abspath(__file__))
    ref_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(script_dir, "ref")

    print("Reading zcry (22 frames, 100x176) from art/cryo_cabinet/zcry_frames.png...")
    zcry_frames = generate_zcry()
    save_spritesheet(zcry_frames, os.path.join(out_dir, "zcry.png"))

    print("Generating zcrf.png (16 frames, 240x60)...")
    zcrf_frames = generate_zcrf()
    save_spritesheet(zcrf_frames, os.path.join(out_dir, "zcrf.png"))

    print("Generating zcrb.png (24 frames, 59x51)...")
    zcrt_frames = generate_zcrb()
    save_spritesheet(zcrt_frames, os.path.join(out_dir, "zcrb.png"))

    print("Generating zcrc.png (28 frames, 15x10)...")
    save_spritesheet(generate_zcrc(zcry_frames), os.path.join(out_dir, "zcrc.png"))

    print("Generating previews...")
    build_previews(out_dir, ref_dir, zcry_frames, zcrf_frames, zcrt_frames)
    print("Done!")


if __name__ == "__main__":
    main()
