#!/usr/bin/env python3
"""The domed lab's cryo cabinet, its dry-ice fog, and its reader on the lab's
green monitor (owner, 2026-12-11: the experimentation chamber's pod is the
cryo cabinet, style 4 of the second round of mock-ups). Drawn procedurally
from scratch (numpy and Pillow, 4x supersampled, fixed seeds); no picture
is read to make the sprites. Drawn through Antigravity's CLI from our brief
(tools/mockups/experiment-chamber/ingame/brief.md in the project folder:
sizes, frames, the room's palette, where it stands), checked and placed in
the game by us.

  zcry  22 frames, 100 x 176: the cabinet, two layers (additions/
        cryo-chamber.cos draws part 0 behind a creature inside, part 1 in
        front). 0-3 the back: the cabinet with its door away, the inside
        dark, flickering on, lit, cryo (cyan, frost). 4-21 the front with
        the doorway cut out, and the door: 4 shut and dark; 5 screen on,
        lamp amber; 6 seals lit; 7 bolts back, vapor; 8 door unsealed;
        9-13 swinging open on its left hinges (20-100 degrees); 14 open;
        15 shut and sealed; 16-19 frost spreading over the window; 20-21
        frozen (a slow shimmer; the window's middle clearer, so a creature
        behind it shows). Plinth bottom at y 175, body x 10-89.
  zcrf  16 frames, 240 x 60: fog rolling out along the floor from the
        cabinet's base (floor line y 48, plinth x 80-159): 0 first jets,
        1-5 rolling out both ways, 6-8 churning, 9-15 thinning away.
  zcrt  64 frames, 59 x 51: laid exactly over the screen of the lab's
        monitor (3 10 8; opaque only inside the screen's rounded shape):
        0-3 idle; then norn-like 4-23, ettin-like 24-43, grendel-like
        44-63, each 8 frames of a slow steady heartbeat and 12 of a change
        being made (racing heart, scan line, a part flashing, static, a
        ripple). Our own outlines, not traced from any game.

    python3 art/cryo_cabinet.py OUT_DIR [REF_DIR]

writes OUT_DIR/zcry.png, zcrf.png, zcrt.png (frames stacked, counted in an
openc2e-frames tEXt chunk; art/sprites has them) and preview sheets; the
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

CAB_W, CAB_H = 100, 176
# Key 1x coordinates (consistent across back & front layers)
BODY_X0, BODY_X1 = 11.3, 79.0   # Front face width ~68 px
SIDE_X1 = 89.0                  # Right 3D side face: x 79..89 (body total x 10..89 with plinth)
PLINTH_X0 = 10.35
TOP_Y = 26.0
PLINTH_Y0, PLINTH_Y1 = 160.0, 176.0

# Door & doorway cavity 1x coords
DOOR_X0, DOOR_X1 = 14.5, 76.5   # 62 px wide, center x=45.5
DOOR_Y0, DOOR_Y1 = 58.0, 158.0  # 100 px tall, center y=108.0
CAV_X0, CAV_X1 = 18.0, 73.0     # 55 px wide cavity (fits 55x90 creature cleanly)
CAV_Y0, CAV_Y1 = 62.0, 157.0    # 95 px tall cavity
WIN_X0, WIN_X1 = 22.5, 68.5     # 46 px wide window
WIN_Y0, WIN_Y1 = 67.0, 148.0    # 81 px tall window
WIN_R = 7.5


def make_grid(w=CAB_W, h=CAB_H, s=S):
    """Return 1x-scaled coordinate grids (X, Y) at supersampled resolution (h*s, w*s)."""
    ys = (np.arange(h * s, dtype=np.float32) + 0.5) / s
    xs = (np.arange(w * s, dtype=np.float32) + 0.5) / s
    return np.meshgrid(xs, ys)


def paint_metal_texture(X, Y, seed=101):
    """Chunky 1990s painted gray industrial metal base albedo + micro-grain."""
    H, W = X.shape
    grain = make_fbm(H, W, [(2.0 * S, 0.35), (6.0 * S, 0.40), (18.0 * S, 0.25)], seed)
    speck = make_noise(H, W, 1.0 * S, seed + 555)
    scuff = make_fbm(H, W, [(4.0 * S, 0.5), (12.0 * S, 0.5)], seed + 999)
    # Base warm-neutral gray (slightly warmer on upper-left, cooler toward bottom-right)
    ny = np.clip((Y - TOP_Y) / (PLINTH_Y0 - TOP_Y), 0.0, 1.0)
    nx = np.clip((X - BODY_X0) / (BODY_X1 - BODY_X0), 0.0, 1.0)
    light = 0.66 - 0.14 * ny - 0.07 * nx + 0.05 * np.exp(-((nx - 0.25) ** 2 + (ny - 0.15) ** 2) * 3.0)
    tex = light + (grain - 0.5) * 0.12 + (speck - 0.5) * 0.05
    # Slight warm highlight tint top-left, cool shadow tint bottom-right
    warm = (1.0 - 0.6 * ny) * (1.0 - 0.5 * nx)
    r = tex + 0.018 * warm - 0.014 * (1.0 - warm)
    g = tex + 0.015 * warm - 0.008 * (1.0 - warm)
    b = tex - 0.012 * warm + 0.012 * (1.0 - warm)
    # Subtle brownish-gray wear spots near bottom edges
    wear = smoothstep(0.65, 0.92, scuff) * smoothstep(0.65, 1.0, ny) * 0.14
    r = r - wear * 0.15
    g = g - wear * 0.25
    b = b - wear * 0.38
    return np.stack([np.clip(r, 0, 1), np.clip(g, 0, 1), np.clip(b, 0, 1)], axis=2)


def draw_rivet(canvas, X, Y, cx, cy, rad=1.8, dark_side=False):
    """Draw a 3D dome-headed metal rivet with drop shadow and top-left specular."""
    # Soft drop shadow offset bottom-right
    ds = np.hypot(X - (cx + 0.55), Y - (cy + 0.65))
    sh = (1.0 - smoothstep(rad * 0.65, rad * 1.35, ds)) * 0.45
    blend_layer_inplace(canvas, (0.06, 0.07, 0.08), sh)

    # Rivet dome
    dx = (X - cx) / rad
    dy = (Y - cy) / rad
    r2 = dx * dx + dy * dy
    d = np.sqrt(np.maximum(r2, 0.0))
    mask = 1.0 - smoothstep(0.88, 1.06, d)
    nz = np.sqrt(np.maximum(1.0 - np.minimum(r2, 1.0), 0.0))
    # Upper-left light direction
    lx, ly, lz = -0.45, -0.60, 0.66
    ndotl = np.clip(dx * lx + dy * ly + nz * lz, 0.0, 1.0)
    # Half-vector specular
    hx, hy, hz = -0.26, -0.35, 0.90
    spec = np.clip(dx * hx + dy * hy + nz * hz, 0.0, 1.0) ** 14
    base = 0.22 if dark_side else 0.34
    gain = 0.30 if dark_side else 0.46
    lum = base + gain * ndotl + (0.28 if not dark_side else 0.14) * spec
    rgb = np.stack([
        np.clip(lum * 1.02, 0, 1),
        np.clip(lum * 1.01, 0, 1),
        np.clip(lum * 0.98 + 0.02 * (1.0 - ndotl), 0, 1),
    ], axis=2)
    blend_layer_inplace(canvas, rgb, mask)


def draw_curved_pipe(canvas, X, Y):
    """Curved gray iron pipe hooking over top cap from left-front toward back-right."""
    # Pipe centerline: vertical riser at x=30, y=26->16, semicircle arch centered (41, 16) r=11
    # descending at x=52, y=16->26
    cx, cy, R_arch = 41.0, 16.5, 11.0
    r_pipe = 4.6

    # Distance to horseshoe spine + local tangent & cross-section coord
    # Split into left riser (y >= cy, x <= cx), arch (y < cy), right riser (y >= cy, x > cx)
    # Compute distance and normalized radial vector across pipe cross-section
    d_left = np.where(Y >= cy, np.abs(X - (cx - R_arch)), 1e6)
    d_left = np.where(Y <= 26.5, d_left, 1e6)
    d_right = np.where((Y >= cy) & (Y <= 26.5), np.abs(X - (cx + R_arch)), 1e6)

    ang = np.arctan2(Y - cy, X - cx)  # negative in upper half
    rad_from_c = np.hypot(X - cx, Y - cy)
    d_arch = np.where(Y < cy, np.abs(rad_from_c - R_arch), 1e6)

    # Combine smoothly via min
    d_spine = np.minimum(d_arch, np.minimum(d_left, d_right))
    # Cross-section signed coordinate u in [-1, 1] perpendicular to spine (negative = upper/left)
    u_left = (X - (cx - R_arch)) / r_pipe
    u_right = (X - (cx + R_arch)) / r_pipe
    u_arch = -(rad_from_c - R_arch) / r_pipe  # outer edge is negative (top-lit)
    u = np.where(d_arch <= np.minimum(d_left, d_right), u_arch,
                 np.where(d_left <= d_right, u_left, u_right))

    # Normal in 3D across cylindrical cross-section
    u_c = np.clip(u, -1.0, 1.0)
    nz = np.sqrt(np.maximum(1.0 - u_c * u_c, 0.0))
    # Outward cross-section direction in 2D
    nx_arch = np.cos(ang)
    ny_arch = np.sin(ang)
    nx = np.where(d_arch <= np.minimum(d_left, d_right), -u_c * nx_arch, u_c)
    ny = np.where(d_arch <= np.minimum(d_left, d_right), -u_c * ny_arch, 0.0)

    # Right leg recedes into back (slightly darker/shadowed)
    depth_fade = smoothstep(42.0, 56.0, X)
    # Lighting from upper-left
    ndotl = np.clip(nx * (-0.52) + ny * (-0.65) + nz * 0.55, 0.0, 1.0)
    spec = np.clip(nx * (-0.30) + ny * (-0.42) + nz * 0.85, 0.0, 1.0) ** 10
    noise = make_fbm(X.shape[0], X.shape[1], [(2.0 * S, 0.5), (6.0 * S, 0.5)], 303)

    # Mask: clip cleanly at top cap y <= 26.2
    pipe_mask = (1.0 - smoothstep(r_pipe - 0.35, r_pipe + 0.35, d_spine)) * (1.0 - smoothstep(25.8, 26.4, Y))
    # Coupling collar ring around apex-right (ang ~ -1.05 rad)
    collar_ring = (np.abs(ang - (-1.05)) < 0.14) & (Y < cy) & (d_arch < r_pipe + 0.8)
    collar_mask = (1.0 - smoothstep(r_pipe + 0.35, r_pipe + 0.9, d_arch)) * \
                  (1.0 - smoothstep(0.09, 0.15, np.abs(ang - (-1.05)))) * (Y < cy)
    pipe_mask = np.maximum(pipe_mask, collar_mask)

    lum = (0.14 + 0.52 * ndotl + 0.42 * spec + (noise - 0.5) * 0.07) * (1.0 - 0.38 * depth_fade)
    lum = np.where(collar_ring, lum * 0.85 + 0.08 * spec, lum)
    # Subtle dark outline rim
    rim = smoothstep(r_pipe - 1.0, r_pipe, d_spine) * 0.35
    lum = np.clip(lum - rim * 0.25, 0.05, 0.96)
    rgb = np.stack([lum * 1.01, lum * 1.01, lum * 0.99 + 0.015 * (1.0 - ndotl)], axis=2)
    blend_layer_inplace(canvas, rgb, pipe_mask)

    # Base flanged collar on left riser sitting on top cap (x 24.5..35.5, y 23.0..26.3)
    d_fl = sdf_rrect(X, Y, 24.2, 23.2, 35.8, 26.2, 1.0)
    fl_m = 1.0 - smoothstep(-0.25, 0.25, d_fl)
    fx = (X - 30.0) / 5.8
    fnz = np.sqrt(np.maximum(1.0 - np.clip(fx * fx, 0, 1), 0.0))
    fl_lum = 0.20 + 0.48 * np.clip(-fx * 0.55 + fnz * 0.75, 0, 1) + 0.32 * (np.clip(-fx * 0.3 + fnz * 0.9, 0, 1) ** 10)
    fl_rgb = np.stack([fl_lum * 1.02, fl_lum * 1.01, fl_lum * 0.98], axis=2)
    blend_layer_inplace(canvas, fl_rgb, fl_m)


def build_cabinet_shell(X, Y):
    """Build the shared cabinet outer shell (pipe, top cap, front body, right side, plinth).
    Identical outer silhouette for both back layer (0-3) and front layer (4-21).
    """
    H, W = X.shape
    canvas = np.zeros((H, W, 4), dtype=np.float32)

    # 1. Curved top pipe (behind top cap lip)
    draw_curved_pipe(canvas, X, Y)

    metal = paint_metal_texture(X, Y, seed=101)

    # 2. Shaded 3D right side face (x 78.5..89.0, y 27.5..161.5)
    # Slight perspective taper at top right (y_top slopes from 26.0 at x=79 to 28.5 at x=89)
    side_top = TOP_Y + 0.24 * np.clip(X - BODY_X1, 0.0, 10.0)
    side_bot = PLINTH_Y0 + 1.0 - 0.08 * np.clip(X - BODY_X1, 0.0, 10.0)
    d_side = np.maximum(
        np.maximum(BODY_X1 - 1.0 - X, X - SIDE_X1),
        np.maximum(side_top - Y, Y - side_bot)
    )
    side_mask = 1.0 - smoothstep(-0.25, 0.25, d_side)
    side_nx = np.clip((X - BODY_X1) / (SIDE_X1 - BODY_X1), 0.0, 1.0)
    side_ny = np.clip((Y - TOP_Y) / (PLINTH_Y0 - TOP_Y), 0.0, 1.0)
    side_shade = (0.36 - 0.08 * side_ny - 0.06 * side_nx)
    side_rgb = metal * side_shade[:, :, None] * np.array([0.92, 0.95, 1.00], dtype=np.float32)
    # Subtle side access panels (matching mockup)
    for (py0, py1) in [(41.0, 58.0), (128.0, 149.0)]:
        dp = sdf_rrect(X, Y, 81.5, py0, 87.5, py1, 1.0)
        seam = np.exp(-((dp / 0.55) ** 2)) * 0.45
        hi = np.exp(-(((dp + 0.6) / 0.5) ** 2)) * (X < 84.5) * 0.14
        side_rgb = np.clip(side_rgb * (1.0 - seam[:, :, None]) + hi[:, :, None], 0, 1)
    blend_layer_inplace(canvas, side_rgb, side_mask)

    # 3. Main front cabinet body (x 11..79, y 26..161)
    d_body = sdf_rrect(X, Y, BODY_X0, TOP_Y, BODY_X1, PLINTH_Y0 + 1.0, 2.2)
    body_mask = 1.0 - smoothstep(-0.25, 0.25, d_body)

    # 3D beveled edge lighting around front face perimeter
    bevel_w = 2.6
    in_bevel = smoothstep(-bevel_w, 0.0, d_body)
    # Gradient pointing outward near edges
    left_edge = (1.0 - smoothstep(0.0, 3.0, X - BODY_X0))
    right_edge = (1.0 - smoothstep(0.0, 3.5, BODY_X1 - X))
    top_edge = (1.0 - smoothstep(0.0, 3.5, Y - TOP_Y))
    bot_edge = (1.0 - smoothstep(0.0, 3.0, (PLINTH_Y0 + 1.0) - Y))

    body_rgb = metal.copy()
    # Warm top-left highlight bevel, cool dark right/bottom bevel
    body_rgb += (0.14 * left_edge + 0.18 * top_edge)[:, :, None] * np.array([1.05, 1.03, 0.96], dtype=np.float32)
    body_rgb *= (1.0 - 0.30 * right_edge - 0.18 * bot_edge)[:, :, None]
    # Crisp vertical corner highlight at x ~ 78.2 before dropping into dark right side
    corner_hi = np.exp(-(((X - (BODY_X1 - 1.2)) / 0.9) ** 2)) * 0.09
    body_rgb += corner_hi[:, :, None]
    # Dark outer rim outline (subtle 1990s grounded edge)
    outer_rim = smoothstep(-0.7, 0.1, d_body) * 0.32
    body_rgb *= (1.0 - outer_rim)[:, :, None]
    blend_layer_inplace(canvas, np.clip(body_rgb, 0, 1), body_mask)

    # 4. Chunky beveled top cap molding (y 25.2..30.8, x 10.4..80.0 front + side cap)
    d_cap_side = np.maximum(
        np.maximum(BODY_X1 - 0.5 - X, X - (SIDE_X1 + 0.3)),
        np.maximum((TOP_Y - 0.5 + 0.24 * np.clip(X - BODY_X1, 0, 10)) - Y,
                   Y - (TOP_Y + 4.5 + 0.24 * np.clip(X - BODY_X1, 0, 10)))
    )
    cap_side_m = 1.0 - smoothstep(-0.25, 0.25, d_cap_side)
    blend_layer_inplace(canvas, metal * 0.34, cap_side_m)

    d_cap = sdf_rrect(X, Y, BODY_X0 - 0.6, TOP_Y - 0.8, BODY_X1 + 0.5, TOP_Y + 4.5, 1.4)
    cap_m = 1.0 - smoothstep(-0.25, 0.25, d_cap)
    cap_y = np.clip((Y - (TOP_Y - 0.8)) / 5.3, 0.0, 1.0)
    # Bright warm overhead top face transitioning into rounded front lip and dark underside groove
    cap_shade = 1.25 - 0.32 * cap_y + 0.16 * np.exp(-((cap_y - 0.25) / 0.18) ** 2)
    cap_rgb = metal * cap_shade[:, :, None] * np.array([1.03, 1.02, 0.97], dtype=np.float32)
    cap_rgb *= (1.0 - 0.28 * smoothstep(BODY_X1 - 2.0, BODY_X1 + 0.5, X))[:, :, None]
    blend_layer_inplace(canvas, np.clip(cap_rgb, 0, 1), cap_m)
    # Shadow groove right under the top cap
    groove = np.exp(-(((Y - (TOP_Y + 5.0)) / 0.85) ** 2)) * \
             (X >= BODY_X0 - 0.2) * (X <= BODY_X1 + 0.2) * 0.55
    blend_layer_inplace(canvas, (0.07, 0.08, 0.09), groove)

    # 5. Recessed riveted base plinth (y 160..175.5, x 10.0..89.0)
    # Dark shadow neck between body and plinth
    neck_m = (1.0 - smoothstep(-0.2, 0.2, sdf_rrect(X, Y, PLINTH_X0 + 0.4, 159.5, SIDE_X1, 162.5, 0.5)))
    blend_layer_inplace(canvas, (0.11, 0.12, 0.13), neck_m * 0.85)

    # Right side of plinth (bottom rests solidly on floor row y=175)
    pl_side_bot = PLINTH_Y1 - 0.04 * np.clip(X - BODY_X1, 0.0, 10.0)
    d_pl_side = np.maximum(
        np.maximum(BODY_X1 - 0.5 - X, X - SIDE_X1),
        np.maximum(161.2 - Y, Y - pl_side_bot)
    )
    pl_side_m = 1.0 - smoothstep(-0.25, 0.25, d_pl_side)
    pl_side_rgb = metal * 0.28 * np.array([0.90, 0.94, 1.02], dtype=np.float32)
    blend_layer_inplace(canvas, np.clip(pl_side_rgb, 0, 1), pl_side_m)

    # Front face of plinth (x 10.0..79.5, y 161.0..175.5)
    d_pl = sdf_rrect(X, Y, PLINTH_X0, 161.0, BODY_X1 + 0.4, PLINTH_Y1, 1.2)
    pl_m = 1.0 - smoothstep(-0.25, 0.25, d_pl)
    py_n = np.clip((Y - 161.0) / (PLINTH_Y1 - 161.0), 0.0, 1.0)
    pl_shade = 0.62 - 0.16 * py_n + 0.26 * np.exp(-((py_n - 0.09) / 0.08) ** 2)
    pl_rgb = metal * pl_shade[:, :, None] * np.array([0.96, 0.98, 1.01], dtype=np.float32)
    pl_rgb *= (1.0 - 0.26 * smoothstep(BODY_X1 - 2.2, BODY_X1 + 0.4, X))[:, :, None]
    pl_rgb *= (1.0 - 0.30 * smoothstep(-0.7, 0.2, d_pl))[:, :, None]
    blend_layer_inplace(canvas, np.clip(pl_rgb, 0, 1), pl_m)

    # Plinth rivets (5 across front, 2 on shaded side)
    for rx in [16.5, 30.8, 45.0, 59.2, 73.5]:
        draw_rivet(canvas, X, Y, rx, 168.5, rad=2.0, dark_side=False)
    for rx in [82.5, 86.5]:
        draw_rivet(canvas, X, Y, rx, 168.0, rad=1.4, dark_side=True)

    # Subtle industrial corner rivets on main front body corners
    for (rx, ry) in [(13.5, 33.5), (76.2, 33.5), (13.5, 55.5), (76.2, 55.5)]:
        draw_rivet(canvas, X, Y, rx, ry, rad=1.05, dark_side=False)

    return canvas


def draw_top_instruments(canvas, X, Y, gauge_ang_l, gauge_ang_r, crt_mode, lamp_mode, lamp_pulse=1.0):
    """Draw the two white dial gauges, small CRT readout, and status lamp on top section."""
    # --- Two round white dial gauges ---
    for (gx, gy, nang) in [(22.5, 44.0, gauge_ang_l), (37.0, 44.0, gauge_ang_r)]:
        rad = 6.2
        # Drop shadow
        ds = np.hypot(X - (gx + 0.7), Y - (gy + 0.8))
        blend_layer_inplace(canvas, (0.05, 0.06, 0.07), (1.0 - smoothstep(rad * 0.75, rad * 1.18, ds)) * 0.55)

        dx = X - gx
        dy = Y - gy
        d = np.hypot(dx, dy)
        # Outer metallic bevel ring
        ring_m = 1.0 - smoothstep(rad - 0.25, rad + 0.25, d)
        ang = np.arctan2(dy, dx)
        bevel_l = 0.5 + 0.45 * np.cos(ang + 2.3)  # bright top-left
        bevel_lum = 0.20 + 0.44 * bevel_l
        # Dark recessed inner rim
        in_rim = smoothstep(rad - 2.1, rad - 1.3, d) * (1.0 - smoothstep(rad - 1.3, rad - 0.6, d))
        bevel_lum = bevel_lum * (1.0 - 0.55 * in_rim)
        bevel_rgb = np.stack([bevel_lum * 1.01, bevel_lum * 1.01, bevel_lum * 0.99], axis=2)
        blend_layer_inplace(canvas, np.clip(bevel_rgb, 0, 1), ring_m)

        # Cream-white dial face (r = 4.4)
        face_r = 4.4
        face_m = 1.0 - smoothstep(face_r - 0.25, face_r + 0.25, d)
        # Subtle inner shadow at top of recessed dial
        top_sh = smoothstep(-face_r, face_r * 0.6, dy) * 0.16 + 0.84
        vign = 1.0 - 0.18 * smoothstep(face_r * 0.55, face_r, d)
        face_rgb = np.stack([
            np.clip(0.93 * top_sh * vign, 0, 1),
            np.clip(0.91 * top_sh * vign, 0, 1),
            np.clip(0.86 * top_sh * vign, 0, 1),
        ], axis=2)
        blend_layer_inplace(canvas, face_rgb, face_m)

        # Radial tick marks around perimeter (9 ticks from -135° to +135° relative to up)
        tick_a = np.zeros_like(d)
        for ti in range(9):
            ta = math.radians(-135.0 + ti * 33.75 - 90.0)
            tx0, ty0 = gx + math.cos(ta) * 2.9, gy + math.sin(ta) * 2.9
            tx1, ty1 = gx + math.cos(ta) * 4.0, gy + math.sin(ta) * 4.0
            dt = sdf_segment(X, Y, tx0, ty0, tx1, ty1)
            tick_a = np.maximum(tick_a, 1.0 - smoothstep(0.18, 0.42, dt))
        blend_layer_inplace(canvas, (0.20, 0.20, 0.22), tick_a * face_m * 0.85)

        # Small red danger arc near upper-right ticks
        arc_ang = (ang + math.pi * 2.0) % (math.pi * 2.0)
        # upper-right is around -30°..+35° => 5.6..6.28 or 0..0.6
        in_red = ((ang > -0.75) & (ang < 0.45)) & (np.abs(d - 3.6) < 0.45)
        blend_layer_inplace(canvas, (0.76, 0.22, 0.18), in_red.astype(np.float32) * face_m * 0.65)

        # Gauge needle (angle in degrees, 0 = straight up, positive = clockwise)
        na = math.radians(nang - 90.0)
        nx1, ny1 = gx + math.cos(na) * 3.5, gy + math.sin(na) * 3.5
        nx0, ny0 = gx - math.cos(na) * 0.9, gy - math.sin(na) * 0.9
        dn = sdf_segment(X, Y, nx0, ny0, nx1, ny1)
        needle_m = (1.0 - smoothstep(0.24, 0.50, dn)) * face_m
        blend_layer_inplace(canvas, (0.58, 0.12, 0.10), needle_m)

        # Center hub pin
        hub_m = 1.0 - smoothstep(0.65, 0.95, d)
        blend_layer_inplace(canvas, (0.18, 0.18, 0.20), hub_m)

        # Curved glass specular highlight in upper-left
        spec_d = np.hypot((dx + 1.5) / 2.2, (dy + 1.6) / 1.4)
        spec_m = (1.0 - smoothstep(0.4, 1.1, spec_d)) * face_m * 0.34
        blend_layer_inplace(canvas, (1.0, 1.0, 0.98), spec_m)

    # --- Small gray CRT bezel + screen ---
    bx0, by0, bx1, by1 = 48.0, 35.0, 71.0, 51.5
    # Drop shadow
    d_bsh = sdf_rrect(X - 0.8, Y - 0.9, bx0, by0, bx1, by1, 2.8)
    blend_layer_inplace(canvas, (0.04, 0.05, 0.06), (1.0 - smoothstep(-0.3, 1.2, d_bsh)) * 0.55)

    # Outer dark gray rounded CRT housing
    d_bz = sdf_rrect(X, Y, bx0, by0, bx1, by1, 2.6)
    bz_m = 1.0 - smoothstep(-0.25, 0.25, d_bz)
    bny = np.clip((Y - by0) / (by1 - by0), 0.0, 1.0)
    bnx = np.clip((X - bx0) / (bx1 - bx0), 0.0, 1.0)
    bz_lum = 0.34 - 0.10 * bny - 0.06 * bnx + 0.10 * (1.0 - smoothstep(0.0, 1.6, Y - by0))
    bz_lum *= (1.0 - 0.35 * smoothstep(-0.8, 0.1, d_bz))
    bz_rgb = np.stack([bz_lum * 0.98, bz_lum * 1.00, bz_lum * 0.98], axis=2)
    blend_layer_inplace(canvas, np.clip(bz_rgb, 0, 1), bz_m)

    # Inner recessed CRT screen (15 x 10 px: x 51..66, y 37.5..47.5)
    sx0, sy0, sx1, sy1 = 51.0, 37.6, 66.2, 47.4
    d_scr = sdf_rrect(X, Y, sx0, sy0, sx1, sy1, 2.0)
    scr_m = 1.0 - smoothstep(-0.25, 0.25, d_scr)
    # Dark inner shadow frame around screen
    in_fr = (1.0 - smoothstep(-0.2, 0.9, d_scr)) * (1.0 - scr_m)
    blend_layer_inplace(canvas, (0.08, 0.10, 0.09), in_fr * 0.85)

    scx, scy = 0.5 * (sx0 + sx1), 0.5 * (sy0 + sy1)
    sr = np.hypot((X - scx) / 8.0, (Y - scy) / 5.5)
    scan = 0.90 + 0.10 * np.cos(Y * math.pi * 2.0)

    if crt_mode == "off":
        # Dark olive-gray glass
        base_g = np.clip(0.32 - 0.12 * sr, 0.10, 0.38)
        scr_rgb = np.stack([base_g * 0.78, base_g * 0.96, base_g * 0.74], axis=2)
    elif crt_mode == "flicker":
        # Waking up: uneven medium-bright green
        glow = np.clip(1.0 - 0.45 * sr, 0.25, 1.0) * scan
        scr_rgb = np.stack([0.16 * glow, 0.68 * glow, 0.18 * glow], axis=2)
    else:
        # Bright active green phosphor matching mockup
        glow = np.clip(1.0 - 0.38 * sr, 0.35, 1.0) * scan
        hot = np.exp(-((X - scx) ** 2 / 24.0 + (Y - (scy - 0.5)) ** 2 / 12.0))
        scr_rgb = np.stack([
            np.clip(0.18 * glow + 0.40 * hot, 0, 1),
            np.clip(0.84 * glow + 0.22 * hot, 0, 1),
            np.clip(0.22 * glow + 0.36 * hot, 0, 1),
        ], axis=2)
        # Subtle phosphor wave trace across mini CRT (no text)
        wy = scy + 1.1 * np.sin((X - sx0) * 0.85) * np.exp(-((X - scx) / 6.0) ** 2)
        trace = np.exp(-((Y - wy) / 0.55) ** 2) * 0.35
        scr_rgb = np.clip(scr_rgb + trace[:, :, None] * np.array([0.4, 0.9, 0.4], dtype=np.float32), 0, 1)

    # Glass highlight in upper-left of CRT
    gh = np.exp(-(((X - (sx0 + 3.8)) / 3.0) ** 2 + ((Y - (sy0 + 2.2)) / 1.6) ** 2)) * 0.30
    scr_rgb = np.clip(scr_rgb + gh[:, :, None], 0, 1)
    blend_layer_inplace(canvas, scr_rgb, scr_m)

    # Soft green bezel spill when CRT is on
    if crt_mode in ("on", "flicker"):
        spill_str = 0.20 if crt_mode == "on" else 0.10
        spill = np.exp(-np.maximum(d_scr, 0.0) / 1.8) * (1.0 - scr_m) * bz_m * spill_str
        add_glow_inplace(canvas, (0.18, 0.92, 0.22), spill)

    # --- Status lamp (lower-right of CRT bezel) ---
    lx, ly, lr = 66.8, 49.4, 1.65
    dl = np.hypot(X - lx, Y - ly)
    # Dark socket ring
    blend_layer_inplace(canvas, (0.10, 0.11, 0.11), (1.0 - smoothstep(lr + 0.1, lr + 0.65, dl)) * 0.85)
    lm = 1.0 - smoothstep(lr - 0.25, lr + 0.20, dl)
    lcore = np.exp(-((dl / 0.85) ** 2))
    lhalo = np.exp(-((dl / 3.2) ** 2)) * 0.42 * lamp_pulse

    if lamp_mode == "off":
        lrgb = np.stack([0.28 + 0.15 * lcore, 0.12 + 0.06 * lcore, 0.10 + 0.05 * lcore], axis=2)
        blend_layer_inplace(canvas, lrgb, lm)
    elif lamp_mode == "amber":
        lrgb = np.stack([
            np.clip(0.95 + 0.15 * lcore, 0, 1),
            np.clip(0.55 + 0.42 * lcore, 0, 1),
            np.clip(0.08 + 0.45 * lcore, 0, 1),
        ], axis=2)
        blend_layer_inplace(canvas, lrgb, lm)
        add_glow_inplace(canvas, (1.0, 0.62, 0.12), lhalo)
    elif lamp_mode == "green":
        lrgb = np.stack([
            np.clip(0.18 + 0.65 * lcore, 0, 1),
            np.clip(0.88 + 0.15 * lcore, 0, 1),
            np.clip(0.24 + 0.55 * lcore, 0, 1),
        ], axis=2)
        blend_layer_inplace(canvas, lrgb, lm)
        add_glow_inplace(canvas, (0.22, 0.98, 0.35), lhalo)
    elif lamp_mode == "cyan":
        lrgb = np.stack([
            np.clip(0.24 + 0.72 * lcore, 0, 1),
            np.clip(0.86 + 0.14 * lcore, 0, 1),
            np.clip(0.98 + 0.02 * lcore, 0, 1),
        ], axis=2)
        blend_layer_inplace(canvas, lrgb, lm)
        add_glow_inplace(canvas, (0.28, 0.90, 1.00), lhalo)


def render_back_cavity(X, Y, mode):
    """Render the recessed chamber interior inside the doorway cavity.
    mode: 0=dark, 1=flicker, 2=lit, 3=cryo active
    """
    H, W = X.shape
    cav = np.zeros((H, W, 4), dtype=np.float32)

    # Outer cavity bounds (1 px oversized so front-layer doorway masks it with zero seam)
    d_cav = sdf_rrect(X, Y, CAV_X0 - 1.0, CAV_Y0 - 1.0, CAV_X1 + 1.0, CAV_Y1 + 1.0, 6.0)
    cav_m = 1.0 - smoothstep(-0.25, 0.25, d_cav)

    # Back wall inner rect in perspective
    bx0, by0, bx1, by1 = 24.5, 70.0, 66.5, 146.5

    # Determine which wall region each pixel belongs to (using corner diagonals)
    t_left = (X - CAV_X0) / max(bx0 - CAV_X0, 1e-6)
    t_right = (CAV_X1 - X) / max(CAV_X1 - bx1, 1e-6)
    t_top = (Y - CAV_Y0) / max(by0 - CAV_Y0, 1e-6)
    t_bot = (CAV_Y1 - Y) / max(CAV_Y1 - by1, 1e-6)

    min_t = np.minimum(np.minimum(t_left, t_right), np.minimum(t_top, t_bot))
    is_back = (X >= bx0) & (X <= bx1) & (Y >= by0) & (Y <= by1)
    is_ceil = (~is_back) & (t_top == min_t)
    is_floor = (~is_back) & (t_bot == min_t)
    is_lwall = (~is_back) & (t_left == min_t)
    is_rwall = (~is_back) & (t_right == min_t)

    grain = make_fbm(H, W, [(2.5 * S, 0.45), (8.0 * S, 0.55)], 707)

    # Base cool metallic chamber albedo
    albedo = np.full((H, W, 3), 0.24, dtype=np.float32)
    albedo += (grain[:, :, None] - 0.5) * 0.05
    # Tint cool steel blue-gray
    albedo *= np.array([0.92, 0.96, 1.04], dtype=np.float32)

    # Shade walls differently for 3D box depth
    albedo = np.where(is_lwall[:, :, None], albedo * 0.62, albedo)
    albedo = np.where(is_rwall[:, :, None], albedo * 0.85, albedo)
    albedo = np.where(is_ceil[:, :, None], albedo * 0.55, albedo)
    albedo = np.where(is_floor[:, :, None], albedo * 0.72, albedo)

    # Back wall vertical panel seam lines (2 crisp grooves at x=38.5 and x=52.5)
    for sx in [38.5, 52.5]:
        seam = np.exp(-(((X - sx) / 0.55) ** 2)) * is_back
        hi = np.exp(-(((X - (sx + 0.7)) / 0.45) ** 2)) * is_back
        albedo = albedo * (1.0 - 0.48 * seam[:, :, None]) + 0.05 * hi[:, :, None]

    # Subtle horizontal molding line on back wall
    h_seam = np.exp(-(((Y - 108.0) / 0.6) ** 2)) * is_back
    albedo *= (1.0 - 0.30 * h_seam[:, :, None])

    # Two small vent louver slots on the back wall (upper-left & upper-right, or top & bottom)
    for (vx0, vy0, vx1, vy1) in [(28.0, 82.0, 36.0, 89.5), (55.0, 82.0, 63.0, 89.5)]:
        dv = sdf_rrect(X, Y, vx0, vy0, vx1, vy1, 1.0)
        vm = (1.0 - smoothstep(-0.2, 0.2, dv)) * is_back
        # Dark louver slats inside
        slat = smoothstep(0.25, 0.65, np.sin((Y - vy0) * 3.1) * 0.5 + 0.5)
        vent_col = (0.06 + 0.14 * slat)[:, :, None] * np.array([0.88, 0.94, 1.0], dtype=np.float32)
        albedo = albedo * (1.0 - vm[:, :, None]) + vent_col * vm[:, :, None]

    # Ribbed floor grate (perspective-converging ribs + horizontal slats on floor trapezoid)
    # Map floor pixel (X, Y) -> perspective (u_fl in [0,1], v_fl in [0,1])
    v_fl = np.clip((Y - by1) / max(CAV_Y1 - by1, 1e-6), 0.0, 1.0)
    fl_x0 = bx0 + (CAV_X0 - bx0) * v_fl
    fl_x1 = bx1 + (CAV_X1 - bx1) * v_fl
    u_fl = np.clip((X - fl_x0) / np.maximum(fl_x1 - fl_x0, 1e-4), 0.0, 1.0)
    # 9 vertical grate ribs + 4 crossbars
    rib_x = smoothstep(0.32, 0.55, np.abs(np.cos(u_fl * math.pi * 9.0)))
    rib_y = smoothstep(0.65, 0.85, np.abs(np.cos(v_fl * math.pi * 3.5)))
    grate = np.maximum(rib_x, rib_y)
    # Deep dark sump under the grate bars
    fl_col = (0.05 + 0.25 * grate)[:, :, None] * np.array([0.92, 0.96, 1.02], dtype=np.float32)
    albedo = np.where(is_floor[:, :, None], fl_col, albedo)

    # Corner AO darkening where back wall meets side walls/floor/ceiling
    ao_x = np.minimum(np.abs(X - bx0), np.abs(X - bx1))
    ao_y = np.minimum(np.abs(Y - by0), np.abs(Y - by1))
    ao = 1.0 - 0.35 * np.exp(-np.minimum(ao_x, ao_y) / 2.2)
    albedo *= ao[:, :, None]

    # Top light strip geometry along ceiling (x 27..64, y 64.5..67.5)
    d_strip = sdf_rrect(X, Y, 27.0, 64.5, 64.0, 67.6, 1.1)
    strip_m = 1.0 - smoothstep(-0.25, 0.25, d_strip)

    # Illumination from overhead strip depending on mode
    # Distance below light strip
    dy_l = np.maximum(Y - 66.0, 0.0)
    dx_l = (X - 45.5) / 26.0
    cone = np.exp(-(dy_l / 62.0)) * np.exp(-(dx_l ** 2) * 0.85)
    # Floor grate catches downward specular reflection
    fl_bounce = is_floor.astype(np.float32) * grate * 0.45

    if mode == 0:  # Dark, off
        lit = albedo * 0.46
        # Unlit frosted light diffuser bar
        lit = lit * (1.0 - strip_m[:, :, None]) + np.array([0.20, 0.22, 0.24]) * strip_m[:, :, None]
    elif mode == 1:  # Flickering on (dim, half-lit cool white strip)
        half_lit = smoothstep(55.0, 32.0, X) * 0.75 + 0.15
        lit = albedo * (0.52 + 0.95 * cone[:, :, None] * half_lit[:, :, None])
        lit += fl_bounce[:, :, None] * 0.12 * np.array([0.85, 0.93, 1.0])
        strip_col = (0.35 + 0.60 * half_lit)[:, :, None] * np.array([0.82, 0.93, 1.0], dtype=np.float32)
        lit = lit * (1.0 - strip_m[:, :, None]) + strip_col * strip_m[:, :, None]
        # Soft halo around lit part of strip
        shalo = np.exp(-np.maximum(d_strip, 0.0) / 3.5) * half_lit * 0.25
        lit += shalo[:, :, None] * np.array([0.75, 0.90, 1.0], dtype=np.float32)
    elif mode == 2:  # Lit: bright cool white overhead light
        light_col = np.array([0.88, 0.96, 1.04], dtype=np.float32)
        lit = albedo * (0.68 + 1.85 * cone[:, :, None] * light_col)
        lit += fl_bounce[:, :, None] * 0.26 * light_col
        # Soft bright wash on upper back wall
        wash = np.exp(-(((Y - 76.0) / 24.0) ** 2 + ((X - 45.5) / 24.0) ** 2)) * is_back * 0.22
        lit += wash[:, :, None] * light_col
        # Bright glowing white-blue strip
        lit = lit * (1.0 - strip_m[:, :, None]) + np.array([0.95, 0.98, 1.0]) * strip_m[:, :, None]
        shalo = np.exp(-np.maximum(d_strip, 0.0) / 4.5) * 0.42
        lit += shalo[:, :, None] * np.array([0.82, 0.94, 1.0], dtype=np.float32)
    else:  # mode == 3: Cryo active — glowing cold cyan, frost crystals on back wall & grate, cyan haze
        cyan = np.array([0.38, 0.88, 1.02], dtype=np.float32)
        lit = albedo * np.array([0.52, 0.94, 1.16], dtype=np.float32) * (0.85 + 1.65 * cone[:, :, None])
        # Ambient internal cyan glow (luminous soft blue-cyan chamber)
        rad_glow = np.exp(-(((X - 45.5) / 26.0) ** 2 + ((Y - 104.0) / 48.0) ** 2)) * 0.42
        lit += rad_glow[:, :, None] * np.array([0.24, 0.80, 0.98], dtype=np.float32)
        lit += fl_bounce[:, :, None] * 0.44 * cyan

        # Delicate crystalline frost clinging to edges, corners, vents, and floor grate (cleaner center)
        frost_n = make_fbm(H, W, [(1.0 * S, 0.42), (2.6 * S, 0.36), (7.0 * S, 0.22)], 1303)
        edge_dist = np.minimum(np.minimum(X - CAV_X0, CAV_X1 - X), np.minimum(Y - CAV_Y0, CAV_Y1 - Y))
        edge_frost = smoothstep(11.0, 1.5, edge_dist)
        floor_frost = is_floor.astype(np.float32) * (0.50 + 0.50 * grate)
        vent_frost = (np.exp(-((X - 32.0) ** 2 + (Y - 86.0) ** 2) / 42.0) +
                      np.exp(-((X - 59.0) ** 2 + (Y - 86.0) ** 2) / 42.0)) * 0.58
        frost_zone = np.maximum(edge_frost, np.maximum(floor_frost, vent_frost))
        cryst = smoothstep(0.48, 0.78, frost_n * 0.65 + 0.55 * frost_zone) * smoothstep(0.08, 0.35, frost_zone + 0.12 * frost_n)
        frost_col = np.array([0.80, 0.96, 1.0], dtype=np.float32)
        lit = lit * (1.0 - 0.58 * cryst[:, :, None]) + frost_col * (0.58 * cryst[:, :, None])

        # Bright cyan light strip
        lit = lit * (1.0 - strip_m[:, :, None]) + np.array([0.80, 0.98, 1.0]) * strip_m[:, :, None]
        shalo = np.exp(-np.maximum(d_strip, 0.0) / 5.5) * 0.55
        lit += shalo[:, :, None] * np.array([0.32, 0.90, 1.0], dtype=np.float32)

        # Smooth faint cold cyan mist/haze filling the cavity (stronger low near floor grate)
        haze_n = make_fbm(H, W, [(7.0 * S, 0.5), (18.0 * S, 0.5)], 1309)
        haze = 0.14 + 0.10 * haze_n + 0.16 * smoothstep(122.0, 157.0, Y)
        lit = lit * (1.0 - haze[:, :, None]) + np.array([0.52, 0.90, 1.0]) * haze[:, :, None]

    # Inner shadow from doorway rim
    rim_sh = smoothstep(3.5, 0.0, -d_cav) * 0.42
    lit *= (1.0 - rim_sh[:, :, None])

    cav[:, :, :3] = np.clip(lit, 0.0, 1.0)
    cav[:, :, 3] = cav_m
    return cav


def draw_door_frame_and_glass(X, Y, door_x0, door_y0, door_x1, door_y1,
                              win_x0, win_y0, win_x1, win_y1,
                              glass_mode="dormant", frost_amt=0.0, shimmer=0,
                              show_handle=True, bolts_retracted=False,
                              dark_side_mult=1.0, seed_offset=0):
    """Render the cabinet door (metal frame, rubber window gasket, handle, bolts, semi-transparent glass).
    Returns RGBA float32 array.
    """
    H, W = X.shape
    door = np.zeros((H, W, 4), dtype=np.float32)

    d_door = sdf_rrect(X, Y, door_x0, door_y0, door_x1, door_y1, 3.6)
    d_win = sdf_rrect(X, Y, win_x0, win_y0, win_x1, win_y1, WIN_R)

    door_m = 1.0 - smoothstep(-0.25, 0.25, d_door)
    win_m = 1.0 - smoothstep(-0.25, 0.25, d_win)
    frame_m = np.clip(door_m * (1.0 - win_m), 0.0, 1.0)

    # 1. Semi-transparent window glass inside d_win <= 0
    if glass_mode != "none":
        gx = (X - 0.5 * (win_x0 + win_x1)) / max(0.5 * (win_x1 - win_x0), 1.0)
        gy = (Y - 0.5 * (win_y0 + win_y1)) / max(0.5 * (win_y1 - win_y0), 1.0)
        # Soft diagonal reflection streak across upper-left to mid-right
        diag = (gx * 0.72 + gy * 0.52)
        refl1 = np.exp(-(((diag + 0.32) / 0.24) ** 2)) * smoothstep(0.65, -0.55, gy)
        refl2 = np.exp(-(((diag - 0.12) / 0.10) ** 2)) * 0.45 * smoothstep(0.8, -0.4, gy)
        refl = np.clip(refl1 + refl2, 0.0, 1.0)
        edge_vign = smoothstep(-6.5, 0.0, d_win)

        if glass_mode == "dormant":
            # Dark smoky industrial glass (alpha ~155-170 = 0.61-0.67)
            smudge = make_fbm(H, W, [(4.0 * S, 0.5), (14.0 * S, 0.5)], 404)
            g_rgb = np.stack([
                0.10 + 0.22 * refl + 0.04 * smudge,
                0.12 + 0.24 * refl + 0.05 * smudge,
                0.13 + 0.25 * refl + 0.05 * smudge,
            ], axis=2)
            g_rgb *= (1.0 - 0.35 * edge_vign[:, :, None])
            g_a = (0.61 + 0.08 * edge_vign + 0.06 * refl) * win_m
        elif glass_mode == "waking":
            smudge = make_fbm(H, W, [(4.0 * S, 0.5), (14.0 * S, 0.5)], 404)
            g_rgb = np.stack([
                0.11 + 0.24 * refl + 0.03 * smudge,
                0.14 + 0.26 * refl + 0.04 * smudge,
                0.16 + 0.28 * refl + 0.04 * smudge,
            ], axis=2)
            g_a = (0.55 + 0.07 * edge_vign + 0.05 * refl) * win_m
        elif glass_mode == "clear":
            # Clear-ish glass (alpha ~105-115 = 0.41-0.45) so lit interior shines clearly
            g_rgb = np.stack([
                0.42 + 0.46 * refl,
                0.50 + 0.44 * refl,
                0.54 + 0.42 * refl,
            ], axis=2)
            g_a = (0.37 + 0.09 * edge_vign + 0.11 * refl) * win_m
        elif glass_mode == "open_glass":
            # Clear slightly tinted glass for swinging door
            g_rgb = np.stack([
                0.45 + 0.42 * refl,
                0.54 + 0.40 * refl,
                0.58 + 0.38 * refl,
            ], axis=2)
            g_a = (0.32 + 0.10 * edge_vign + 0.10 * refl) * win_m
        else:  # "freezing" or "frozen"
            # Organic crystalline frost creeping inward from frame & corners:
            # frost_amt = 0.25, 0.50, 0.75, 1.00 clearly spreads inward step by step!
            inward = np.maximum(-d_win, 0.0)
            # Corner boost so frost gathers thickest in the four corners
            corner_boost = np.clip((gx * gx + gy * gy) * 0.62, 0.0, 1.0)
            f_fine = make_fbm(H, W, [(0.9 * S, 0.38), (2.5 * S, 0.36), (6.5 * S, 0.26)], 808)
            f_cryst = make_noise(H, W, 0.7 * S, 819)

            # Progressive reach from edge inward:
            # 0.25 -> ~4.5 px, 0.50 -> ~8.0 px, 0.75 -> ~11.5 px, 1.00 -> ~14.5 px (keeping oval center clearer!)
            reach = 1.2 + 13.3 * frost_amt
            edge_factor = np.clip(1.0 - inward / max(reach, 0.5), 0.0, 1.0)
            # Crisp organic frost front growing from frame & corners
            frost_field = edge_factor * (0.95 + 0.25 * corner_boost) + (f_fine - 0.50) * 0.48
            heavy_frost = smoothstep(0.28, 0.66, frost_field) * smoothstep(0.0, 0.15, frost_amt)
            # Keep central oval visibly clearer (alpha ~ 95-115 => 0.37-0.45) so frozen creature reads clearly!
            center_clear = smoothstep(0.45, 0.92, np.hypot(gx * 1.15, gy * 1.02))
            heavy_frost *= (0.18 + 0.82 * center_clear)

            # Pale icy cyan tint across the clearer middle glass (chills the creature behind it nicely)
            center_film = (0.30 + 0.12 * f_fine) * (0.35 + 0.65 * frost_amt)

            pulse = 1.0 + (0.05 if shimmer == 1 else -0.02) if glass_mode == "frozen" else 1.0
            # Luminous cyan-white frosted glass (crisp cyan glow in center, snowy white-cyan in heavy frost)
            ice_rgb = np.stack([
                np.clip((0.52 + 0.44 * heavy_frost + 0.12 * f_cryst + 0.14 * refl) * pulse, 0, 1),
                np.clip((0.88 + 0.12 * heavy_frost + 0.07 * f_cryst + 0.08 * refl) * pulse, 0, 1),
                np.clip((0.98 + 0.02 * heavy_frost + 0.05 * refl) * pulse, 0, 1),
            ], axis=2)

            # Soft icy cyan inner glow ring around window perimeter
            rim_glow = smoothstep(6.0, 0.0, inward) * frost_amt * 0.28
            ice_rgb = np.clip(ice_rgb + rim_glow[:, :, None] * np.array([0.18, 0.65, 0.85]), 0, 1)

            # Sparkles on frozen steady frames (20 vs 21 in different places)
            if glass_mode == "frozen":
                rng = np.random.default_rng(2020 if shimmer == 0 else 2021)
                spark = np.zeros_like(inward)
                for _ in range(16):
                    ang = rng.uniform(0, 2 * math.pi)
                    rad_f = rng.uniform(0.58, 0.95)
                    sx = 0.5 * (win_x0 + win_x1) + math.cos(ang) * 0.48 * (win_x1 - win_x0) * rad_f
                    sy = 0.5 * (win_y0 + win_y1) + math.sin(ang) * 0.48 * (win_y1 - win_y0) * rad_f
                    dx_s = np.abs(X - sx)
                    dy_s = np.abs(Y - sy)
                    star = np.exp(-((dx_s / 0.50) ** 2 + (dy_s / 1.65) ** 2)) + \
                           np.exp(-((dx_s / 1.65) ** 2 + (dy_s / 0.50) ** 2))
                    spark = np.maximum(spark, np.clip(star * 0.92, 0, 1))
                ice_rgb = np.clip(ice_rgb + spark[:, :, None], 0, 1)
                heavy_frost = np.clip(heavy_frost + spark * 0.45, 0, 1)

            # Alpha: ~0.38-0.44 (97-112) in clearer middle so creature reads well, ~0.82-0.91 in heavy frosted edges
            g_a = np.clip(center_film + 0.50 * heavy_frost + 0.08 * refl, 0.0, 0.91) * win_m
            g_rgb = ice_rgb

        blend_layer_inplace(door, np.clip(g_rgb, 0, 1), g_a)

    # 2. Metal door panel frame (opaque)
    metal = paint_metal_texture(X, Y, seed=202 + seed_offset) * dark_side_mult
    # 3D beveled outer edge of door panel
    l_bev = 1.0 - smoothstep(0.0, 2.2, X - door_x0)
    t_bev = 1.0 - smoothstep(0.0, 2.2, Y - door_y0)
    r_bev = 1.0 - smoothstep(0.0, 2.5, door_x1 - X)
    b_bev = 1.0 - smoothstep(0.0, 2.5, door_y1 - Y)
    fr_rgb = metal.copy()
    fr_rgb += (0.14 * l_bev + 0.16 * t_bev)[:, :, None] * np.array([1.04, 1.02, 0.96], dtype=np.float32)
    fr_rgb *= (1.0 - 0.26 * r_bev - 0.22 * b_bev)[:, :, None]

    # Raised dark rubber/steel window gasket bezel (2.2 px wide around window opening)
    gasket_outer = 1.0 - smoothstep(1.9, 2.5, d_win)
    gasket_m = np.clip(gasket_outer * (1.0 - win_m), 0.0, 1.0)
    # Round bevel shading across gasket width
    gt = np.clip(d_win / 2.3, 0.0, 1.0)
    # Lighting on gasket (brighter along bottom-right inner lip, darker top-left inner lip)
    g_hi = np.sin(gt * math.pi) * (0.28 + 0.16 * smoothstep(win_x0, win_x1, X) + 0.14 * smoothstep(win_y0, win_y1, Y))
    gasket_rgb = np.stack([g_hi * 0.92, g_hi * 0.95, g_hi * 0.98], axis=2) + 0.12
    # Subtle recess shadow outside the gasket on the door metal
    g_sh = (1.0 - smoothstep(2.2, 3.6, d_win)) * (1.0 - gasket_outer) * 0.26
    fr_rgb *= (1.0 - g_sh)[:, :, None]
    fr_rgb = fr_rgb * (1.0 - gasket_m[:, :, None]) + np.clip(gasket_rgb, 0, 1) * gasket_m[:, :, None]

    # Cyan bounce light on inner window bezel when frozen/freezing
    if frost_amt > 0.01:
        b_glow = np.exp(-np.maximum(d_win, 0.0) / 3.0) * frost_amt * 0.28 * (1.0 - win_m)
        fr_rgb = np.clip(fr_rgb + b_glow[:, :, None] * np.array([0.22, 0.80, 1.0]), 0, 1)

    # Crisp dark outline around door outer edge
    d_rim = smoothstep(-0.65, 0.1, d_door) * 0.42
    fr_rgb *= (1.0 - d_rim)[:, :, None]
    blend_layer_inplace(door, np.clip(fr_rgb, 0, 1), frame_m)

    # 3. Handle on door's right stile (cleanly placed between top & middle locking bolts: y=83..100)
    if show_handle:
        hx0, hx1 = door_x1 - 4.7, door_x1 - 2.0
        hy0, hy1 = 83.0, 100.0
        # Handle shadow
        d_hsh = sdf_rrect(X - 0.7, Y - 0.7, hx0, hy0, hx1, hy1, 1.0)
        blend_layer_inplace(door, (0.04, 0.05, 0.06), (1.0 - smoothstep(-0.2, 0.8, d_hsh)) * 0.50 * frame_m)
        # Mounting brackets at top & bottom of handle
        for by_m in [hy0 + 1.2, hy1 - 1.2]:
            d_br = sdf_rrect(X, Y, hx0 - 0.4, by_m - 1.4, hx1 + 0.4, by_m + 1.4, 0.7)
            bm = 1.0 - smoothstep(-0.2, 0.2, d_br)
            blend_layer_inplace(door, (0.24 * dark_side_mult, 0.25 * dark_side_mult, 0.26 * dark_side_mult), bm)
        # Handle vertical grip bar (cylindrical shading)
        d_bar = sdf_rrect(X, Y, hx0 + 0.3, hy0 + 0.5, hx1 - 0.3, hy1 - 0.5, 0.9)
        bar_m = 1.0 - smoothstep(-0.2, 0.2, d_bar)
        bhx = (X - 0.5 * (hx0 + hx1)) / 1.1
        b_lum = (0.20 + 0.42 * np.clip(1.0 - np.abs(bhx + 0.35), 0, 1)) * dark_side_mult
        blend_layer_inplace(door, np.stack([b_lum, b_lum, b_lum * 1.02], axis=2), bar_m)

    return door


def draw_door_bolts_and_hinges(canvas, X, Y, door_shift_x=0.0, door_shift_y=0.0,
                               bolts_retracted=False, door_open=False, frost_amt=0.0):
    """Draw the left hinges (always anchored to cabinet left edge) and the 3 locking bolts/sockets."""
    # --- Two chunky knuckle hinges on left edge (x 12.2..16.2, y 75..88 and y 131..144) ---
    for (hy0, hy1) in [(75.0, 88.0), (131.0, 144.0)]:
        # Drop shadow
        d_hs = sdf_rrect(X - 0.6, Y - 0.6, 12.2, hy0, 16.0, hy1, 0.9)
        blend_layer_inplace(canvas, (0.04, 0.05, 0.05), (1.0 - smoothstep(-0.2, 0.6, d_hs)) * 0.55)
        # Barrel cylinder
        d_h = sdf_rrect(X, Y, 12.2, hy0, 15.8, hy1, 0.8)
        hm = 1.0 - smoothstep(-0.2, 0.2, d_h)
        hx = (X - 14.0) / 1.8
        hnz = np.sqrt(np.maximum(1.0 - np.clip(hx * hx, 0, 1), 0.0))
        hlum = 0.16 + 0.42 * np.clip(-hx * 0.5 + hnz * 0.75, 0, 1) + 0.18 * (np.clip(-hx * 0.3 + hnz * 0.9, 0, 1) ** 8)
        # 3 knuckle divider grooves
        knuck = np.zeros_like(hlum)
        for ky in [hy0 + 3.2, hy0 + 6.5, hy0 + 9.8]:
            knuck = np.maximum(knuck, np.exp(-(((Y - ky) / 0.38) ** 2)))
        hlum *= (1.0 - 0.55 * knuck)
        blend_layer_inplace(canvas, np.stack([hlum, hlum, hlum * 1.01], axis=2), hm)

    # --- Three locking bolt keeper sockets on cabinet right edge (x 75.5..78.5) ---
    bolt_ys = [69.5, 113.0, 147.0]
    for by in bolt_ys:
        # Keeper socket housing on cabinet right frame
        d_sock = sdf_rrect(X, Y, 75.4, by - 2.4, 78.6, by + 2.4, 0.7)
        sm = 1.0 - smoothstep(-0.2, 0.2, d_sock)
        blend_layer_inplace(canvas, (0.24, 0.25, 0.27), sm)
        # Dark socket hole inside (clearly visible when bolt is retracted or door is open!)
        d_hole = sdf_rrect(X, Y, 75.8, by - 1.45, 78.1, by + 1.45, 0.4)
        hm = 1.0 - smoothstep(-0.2, 0.2, d_hole)
        blend_layer_inplace(canvas, (0.04, 0.05, 0.06), hm)

        if not door_open:
            # Draw the sliding steel bolt cylinder on the door
            # Locked: spans x 71.2..77.9 (engaged into socket)
            # Retracted: slides clearly left to x 68.0..74.0 (exposing dark socket on frame!)
            bx0 = (68.0 if bolts_retracted else 71.2) + door_shift_x
            bx1 = (74.0 if bolts_retracted else 77.9) + door_shift_x
            by_c = by + door_shift_y

            # Bolt guide bracket on door edge
            d_gb = sdf_rrect(X, Y, 70.0 + door_shift_x, by_c - 2.3, 74.6 + door_shift_x, by_c + 2.3, 0.6)
            gbm = 1.0 - smoothstep(-0.2, 0.2, d_gb)
            blend_layer_inplace(canvas, (0.30, 0.31, 0.33), gbm)

            # Bright brushed steel bolt pin
            d_pin = sdf_rrect(X, Y, bx0, by_c - 1.35, bx1, by_c + 1.35, 0.6)
            pm = 1.0 - smoothstep(-0.2, 0.2, d_pin)
            py_n = (Y - by_c) / 1.35
            plum = 0.46 + 0.48 * np.clip(1.0 - np.abs(py_n + 0.35), 0, 1)
            blend_layer_inplace(canvas, np.stack([plum * 0.98, plum, plum * 1.04], axis=2), pm)

            # Dark tip outline so bolt edge reads crisply
            tip = np.exp(-(((X - bx1) / 0.35) ** 2)) * pm * 0.48
            blend_layer_inplace(canvas, (0.08, 0.09, 0.10), tip)

    # Subtle frosty rime dusting on hinges & bolts when frozen
    if frost_amt > 0.05:
        rime_n = make_fbm(X.shape[0], X.shape[1], [(1.2 * S, 0.5), (3.5 * S, 0.5)], 909)
        for (hy0, hy1) in [(75.0, 88.0), (131.0, 144.0)]:
            dh = sdf_rrect(X, Y, 12.0, hy0 - 0.5, 16.0, hy0 + 3.0, 0.8)
            rm = (1.0 - smoothstep(-0.2, 0.5, dh)) * smoothstep(0.35, 0.72, rime_n) * frost_amt * 0.7
            blend_layer_inplace(canvas, (0.86, 0.96, 1.0), rm)


def draw_rime_on_cabinet(canvas, X, Y, frost_amt):
    """Add delicate crystalline icy rime gathering along door's lower edge, corners, and plinth lip."""
    if frost_amt <= 0.01:
        return
    H, W = X.shape
    rn = make_fbm(H, W, [(0.8 * S, 0.48), (2.2 * S, 0.32), (6.0 * S, 0.20)], 1404)
    cryst = make_noise(H, W, 0.65 * S, 1488)

    # 1. Delicate crystalline rime hugging the door's bottom bevel & lower corners (y 154..158.5)
    door_bot = np.exp(-(((Y - 157.8) / (1.4 + 1.4 * frost_amt)) ** 2)) * \
               smoothstep(13.5, 16.5, X) * smoothstep(77.5, 74.5, X)
    door_cor = (np.exp(-(((X - 16.0) / 4.2) ** 2 + ((Y - 156.2) / 5.5) ** 2)) +
                np.exp(-(((X - 75.0) / 4.2) ** 2 + ((Y - 156.2) / 5.5) ** 2))) * 0.65
    zone_door = np.maximum(door_bot, door_cor)
    r_door = smoothstep(0.45, 0.78, rn * 0.62 + zone_door * (0.45 + 0.32 * frost_amt)) * \
             smoothstep(0.18, 0.55, zone_door) * (0.38 + 0.44 * frost_amt)

    # 2. Frost crust along the top bevel lip of the base plinth (y 160.5..164.5) leaving rivets clearly visible!
    pl_top = np.exp(-(((Y - 161.6) / (1.2 + 1.1 * frost_amt)) ** 2)) * \
             smoothstep(10.0, 13.0, X) * smoothstep(80.0, 77.0, X)
    r_pl = smoothstep(0.42, 0.76, rn * 0.58 + pl_top * (0.48 + 0.34 * frost_amt)) * \
           smoothstep(0.22, 0.60, pl_top) * (0.36 + 0.42 * frost_amt)

    # 3. Tiny wispy frost tendrils creeping slightly down plinth front (never covering the rivets at y=168.5)
    drips = np.exp(-(((Y - 163.8) / 2.2) ** 2)) * smoothstep(0.58, 0.88, rn) * \
            smoothstep(12.0, 18.0, X) * smoothstep(78.0, 72.0, X) * smoothstep(0.35, 1.0, frost_amt) * 0.45

    rime = np.clip(np.maximum(np.maximum(r_door, r_pl), drips) * canvas[:, :, 3], 0.0, 0.76)
    rime_rgb = np.stack([
        0.78 + 0.18 * rn + 0.06 * cryst,
        0.93 + 0.07 * rn + 0.04 * cryst,
        1.00 * np.ones_like(rn),
    ], axis=2)
    blend_layer_inplace(canvas, np.clip(rime_rgb, 0, 1), rime)


def draw_seam_vapor(canvas, X, Y, intensity, seed=505, spread=1.0):
    """Draw little white wispy jets of cold vapor hissing out from the door's seams."""
    if intensity <= 0.01:
        return
    H, W = X.shape
    vn = make_fbm(H, W, [(1.6 * S, 0.45), (4.5 * S, 0.35), (10.0 * S, 0.20)], seed)
    vapor = np.zeros((H, W), dtype=np.float32)

    # Plume emitter points along right seam, top seam, bottom seam, and left seam
    puffs = [
        # (cx, cy, rx, ry, weight)
        (77.2 + 2.0 * spread, 68.0, 4.8 * spread, 3.6 * spread, 0.90),
        (77.6 + 2.8 * spread, 84.0, 5.4 * spread, 4.2 * spread, 0.95),
        (77.8 + 3.0 * spread, 102.0, 5.8 * spread, 4.6 * spread, 1.00),
        (77.6 + 2.8 * spread, 122.0, 5.4 * spread, 4.4 * spread, 0.95),
        (77.2 + 2.2 * spread, 144.0, 5.0 * spread, 4.0 * spread, 0.92),
        (28.0, 56.8 - 1.3 * spread, 7.5 * spread, 2.8 * spread, 0.72),
        (46.0, 56.6 - 1.5 * spread, 8.0 * spread, 3.0 * spread, 0.78),
        (64.0, 56.8 - 1.3 * spread, 7.0 * spread, 2.8 * spread, 0.74),
        (26.0, 159.4 + 1.4 * spread, 8.0 * spread, 3.2 * spread, 0.86),
        (46.0, 159.6 + 1.5 * spread, 8.5 * spread, 3.4 * spread, 0.92),
        (65.0, 159.4 + 1.4 * spread, 8.0 * spread, 3.2 * spread, 0.88),
        (13.2 - 1.2 * spread, 106.0, 3.5 * spread, 6.5 * spread, 0.58),
    ]
    for (px, py, rx, ry, wt) in puffs:
        d = np.hypot((X - px) / max(rx, 0.5), (Y - py) / max(ry, 0.5))
        blob = (1.0 - smoothstep(0.15, 1.15, d)) * wt
        vapor = np.maximum(vapor, blob)

    # Modulate with organic wispy noise
    wisp = vapor * smoothstep(0.24, 0.78, vn + 0.30 * vapor) * intensity
    # Soft white-cool-cyan vapor color
    v_rgb = np.stack([
        0.92 + 0.06 * vn,
        0.96 + 0.04 * vn,
        1.00 * np.ones_like(vn),
    ], axis=2)
    blend_layer_inplace(canvas, v_rgb, np.clip(wisp, 0.0, 0.85))


def render_swinging_door(X, Y, angle_deg):
    """Render the real 3D door swinging open toward the viewer on its left hinges (x=14.5).
    angle_deg: 20, 40, 60, 80, 100.
    Uses exact perspective projection of front face, inner face, and thickness edges (5 px thick).
    """
    H, W = X.shape
    out = np.zeros((H, W, 4), dtype=np.float32)

    # Door local dimensions (1x)
    DW = DOOR_X1 - DOOR_X0  # 62.0
    DH = DOOR_Y1 - DOOR_Y0  # 100.0
    T = 5.0                 # Door thickness in px

    # Build local supersampled door textures (front face, inner face, right thickness edge, top/bottom edges)
    tw, th = int(round(DW * S)), int(round(DH * S))
    tt = int(round(T * S))
    lx, ly = make_grid(int(round(DW)), int(round(DH)), S)
    # Local window coords relative to door origin
    lwx0, lwy0 = WIN_X0 - DOOR_X0, WIN_Y0 - DOOR_Y0
    lwx1, lwy1 = WIN_X1 - DOOR_X0, WIN_Y1 - DOOR_Y0

    theta = math.radians(angle_deg)
    # Lighting modulation as door rotates relative to upper-left light (-0.42, -0.55, 0.72)
    fnx, fnz = -math.sin(theta), math.cos(theta)
    front_light = np.clip(0.50 + 0.58 * max(0.0, fnx * (-0.42) + fnz * 0.72), 0.38, 1.12)
    inner_light = np.clip(0.32 + 0.45 * max(0.0, (-fnx) * (-0.42) + (-fnz) * 0.72), 0.30, 0.82)
    edge_light = np.clip(0.42 + 0.55 * max(0.0, math.cos(theta) * (-0.42) + math.sin(theta) * 0.72), 0.38, 1.05)

    # 1. Front face texture
    front_tex = draw_door_frame_and_glass(
        lx, ly, 0.0, 0.0, DW, DH, lwx0, lwy0, lwx1, lwy1,
        glass_mode="open_glass", show_handle=False, dark_side_mult=float(front_light), seed_offset=0
    )
    # Add grab handle bar on front face (y 83..100 -> local y 25..42)
    hx0, hx1 = DW - 4.7, DW - 2.0
    hy0, hy1 = 25.0, 42.0
    d_hbar = sdf_rrect(lx, ly, hx0, hy0, hx1, hy1, 0.9)
    blend_layer_inplace(front_tex, (0.22 * front_light, 0.24 * front_light, 0.25 * front_light),
                        1.0 - smoothstep(-0.2, 0.2, d_hbar))

    # 2. Inner face texture (visible past 90 deg: cool shaded metal + dark rubber perimeter gasket)
    inner_tex = draw_door_frame_and_glass(
        lx, ly, 0.0, 0.0, DW, DH, lwx0, lwy0, lwx1, lwy1,
        glass_mode="open_glass", show_handle=False, dark_side_mult=float(inner_light), seed_offset=31
    )
    # Dark perimeter pressure gasket ring on inner face
    d_ig = np.abs(sdf_rrect(lx, ly, 2.2, 2.2, DW - 2.2, DH - 2.2, 2.8))
    blend_layer_inplace(inner_tex, (0.10, 0.11, 0.12), (1.0 - smoothstep(0.6, 1.2, d_ig)) * 0.85)

    # 3. Right thickness edge texture (width T, height DH)
    ex, ey = make_grid(int(round(T)), int(round(DH)), S)
    e_metal = paint_metal_texture(ex + 70.0, ey + DOOR_Y0, seed=606) * float(edge_light)
    edge_tex = np.ones((th, tt, 4), dtype=np.float32)
    edge_tex[:, :, :3] = np.clip(e_metal, 0, 1)
    # Rubber seal strip groove running vertically down inner side of thickness edge
    seal_g = np.exp(-(((ex - 1.1) / 0.55) ** 2)) * 0.65
    edge_tex[:, :, :3] *= (1.0 - seal_g[:, :, None])
    # Front-edge chamfer highlight
    edge_tex[:, :, :3] += np.exp(-(((ex - (T - 0.6)) / 0.55) ** 2))[:, :, None] * 0.14
    # Three retracted locking bolt faceplates on the edge!
    for by in [69.5 - DOOR_Y0, 113.0 - DOOR_Y0, 147.0 - DOOR_Y0]:
        db = sdf_rrect(ex, ey, 1.8, by - 1.8, 4.0, by + 1.8, 0.6)
        bm = 1.0 - smoothstep(-0.2, 0.2, db)
        blend_layer_inplace(edge_tex, (0.14, 0.15, 0.16), bm)
        dp = np.hypot(ex - 2.9, ey - by)
        blend_layer_inplace(edge_tex, (0.62 * edge_light, 0.64 * edge_light, 0.67 * edge_light),
                            1.0 - smoothstep(0.8, 1.1, dp))

    # 4. Top & bottom thickness edges (width DW, height T)
    tx, ty = make_grid(int(round(DW)), int(round(T)), S)
    top_tex = np.ones((tt, tw, 4), dtype=np.float32)
    top_tex[:, :, :3] = np.clip(paint_metal_texture(tx + DOOR_X0, ty + DOOR_Y0, seed=611) * 1.15, 0, 1)
    bot_tex = np.ones((tt, tw, 4), dtype=np.float32)
    bot_tex[:, :, :3] = np.clip(paint_metal_texture(tx + DOOR_X0, ty + DOOR_Y1, seed=612) * 0.45, 0, 1)

    # --- Perspective projection of 3D door box ---
    # Pivot around front-left hinge axis: (u=0, w=T) at world (DOOR_X0, y, z=0)
    # Local coords: u in [0, DW], y in [DOOR_Y0, DOOR_Y1], w in [0, T] (w=T front, w=0 inner)
    D_cam = 840.0
    x_cam = 20.0
    y_cam = 74.0  # Slightly above door vertical center (108), gives subtle from-above view

    def proj(u, y_world, w):
        # Rotate around hinge pin (u=0, w=T) toward viewer (+Z)
        # Front face (w=T) lies along (+cos(theta), +sin(theta))
        # Inner offset (T - w) goes inward (-normal_front) = (+sin(theta), -cos(theta))
        dw_in = T - w
        xw = DOOR_X0 + u * math.cos(theta) + dw_in * math.sin(theta)
        zw = u * math.sin(theta) - dw_in * math.cos(theta)
        sc = D_cam / (D_cam - zw)
        xp = (x_cam + (xw - x_cam) * sc) * S
        yp = (y_cam + (y_world - y_cam) * sc) * S
        return (xp, yp)

    # 8 corners: F=front (w=T), B=back/inner (w=0), L=hinge (u=0), R=outer (u=DW), T=top, D=down/bottom
    FLT = proj(0.0, DOOR_Y0, T)
    FRT = proj(DW,  DOOR_Y0, T)
    FRD = proj(DW,  DOOR_Y1, T)
    FLD = proj(0.0, DOOR_Y1, T)

    BLT = proj(0.0, DOOR_Y0, 0.0)
    BRT = proj(DW,  DOOR_Y0, 0.0)
    BRD = proj(DW,  DOOR_Y1, 0.0)
    BLD = proj(0.0, DOOR_Y1, 0.0)

    # Subtle drop shadow cast on cabinet body near hinge
    # Draw faces in correct back-to-front painter's order!
    if angle_deg < 90.0:
        # Front face is facing viewer; right thickness edge is also facing viewer.
        # Top edge may be slightly visible if camera is above top (y_cam=72 > DOOR_Y0=58, so bottom edge is slightly visible at top? No: y_cam=72 is below y=58, so underside of top edge isn't visible, top of bottom edge isn't visible; actually at y=58 we look slightly UP at top, at y=158 we look slightly DOWN at bottom! Let's check signed area of top/bottom quads to only draw front-facing thickness caps.)
        def signed_area(q):
            a = 0.0
            for i in range(4):
                x0, y0 = q[i]
                x1, y1 = q[(i + 1) % 4]
                a += x0 * y1 - x1 * y0
            return 0.5 * a

        # Right thickness edge: outer side u=DW, from inner (w=0) to front (w=T)
        # Quad [TL=BRT, TR=FRT, BR=FRD, BL=BRD] -> wait: as we look at right edge from +X/+Z,
        # inner (BRT) is on right/back and front (FRT) is on left/front? Let's check X coords at 40 deg:
        # FRT.x = 14.5 + 62*0.766 = 62.0; BRT.x = 62.0 + 5*0.643 = 65.2 (BRT is to the RIGHT of FRT!).
        # So left-to-right on screen is FRT -> BRT!
        # That means right edge quad [TL, TR, BR, BL] = [FRT, BRT, BRD, FRD] (with ex=0 at front? wait edge_tex has seal at ex=1.1 (inner) and highlight at ex=T-0.6 (front), so swap left-right: [BRT, FRT, FRD, BRD] or flip edge_tex!)
        edge_flipped = edge_tex[:, ::-1, :]  # Now left (ex=0) is front (w=T), right (ex=T) is inner (w=0)
        q_right = [FRT, BRT, BRD, FRD]
        q_front = [FLT, FRT, FRD, FLD]
        q_top = [BLT, BRT, FRT, FLT]
        q_bot = [FLD, FRD, BRD, BLD]

        # Back-to-front: top/bot caps (if facing camera), then right thickness edge, then front face?
        # Wait: at angle < 90, front face is closer on the left and right edge is on the right — neither overlaps the other except along the shared seam FRT-FRD!
        if signed_area(q_top) > 1.0:
            out = blend_over(out, warp_rgba_quad(top_tex, W, H, q_top))
        if signed_area(q_bot) > 1.0:
            out = blend_over(out, warp_rgba_quad(bot_tex, W, H, q_bot))
        out = blend_over(out, warp_rgba_quad(edge_flipped, W, H, q_right))
        out = blend_over(out, warp_rgba_quad(front_tex, W, H, q_front))
    else:
        # Past 90 degrees (e.g. 100 deg):
        # Now the INNER face is visible (facing right-and-slightly-toward-viewer),
        # and the RIGHT thickness edge is on the LEFT/front of the door!
        # Check X coords at 100 deg:
        # FLT.x = 14.5, BLT.x = 14.5 + 5*0.985 = 19.4
        # FRT.x = 14.5 - 10.8 = 3.7, BRT.x = 3.7 + 4.9 = 8.6
        # So from left to right on screen: FRT (3.7) -> BRT (8.6) -> BLT (19.4)!
        # Inner face spans BRT (left) to BLT (right) (mirrored u: u=DW on left, u=0 on right)
        inner_flipped = inner_tex[:, ::-1, :]
        q_inner = [BRT, BLT, BLD, BRD]
        edge_flipped = edge_tex[:, ::-1, :]  # ex=0 front (FRT, left), ex=T inner (BRT, right)
        q_right = [FRT, BRT, BRD, FRD]

        out = blend_over(out, warp_rgba_quad(inner_flipped, W, H, q_inner))
        out = blend_over(out, warp_rgba_quad(edge_flipped, W, H, q_right))

    # Protruding 3D metallic grab handle silhouette sticking out from front face near outer edge!
    # Handle stands off front face by +2.4 px along front normal (-sin(theta), cos(theta))
    if angle_deg >= 35.0:
        h_u = DW - 3.6
        hp_top_base = proj(h_u, DOOR_Y0 + 25.5, T)
        hp_bot_base = proj(h_u, DOOR_Y0 + 41.5, T)
        hp_top_tip  = proj(h_u, DOOR_Y0 + 25.5, T + 1.8)
        hp_bot_tip  = proj(h_u, DOOR_Y0 + 41.5, T + 1.8)
        # Convert back to 1x coords for SDF drawing
        p0 = (hp_top_base[0] / S, hp_top_base[1] / S)
        p1 = (hp_top_tip[0] / S,  hp_top_tip[1] / S)
        p2 = (hp_bot_tip[0] / S,  hp_bot_tip[1] / S)
        p3 = (hp_bot_base[0] / S, hp_bot_base[1] / S)
        dh = np.minimum(
            sdf_segment(X, Y, p0[0], p0[1], p1[0], p1[1]),
            np.minimum(
                sdf_segment(X, Y, p1[0], p1[1], p2[0], p2[1]),
                sdf_segment(X, Y, p2[0], p2[1], p3[0], p3[1])
            )
        )
        hm = 1.0 - smoothstep(0.65, 1.05, dh)
        blend_layer_inplace(out, (0.28, 0.30, 0.32), hm)
        # Tiny bright highlight along handle bar
        dh_bar = sdf_segment(X, Y, p1[0], p1[1], p2[0], p2[1])
        blend_layer_inplace(out, (0.55, 0.57, 0.59), (1.0 - smoothstep(0.2, 0.55, dh_bar)) * 0.6)

    return out


def generate_zcry():
    """Generate all 22 frames (100 x 176 RGBA) of the cryo cabinet sprite sheet."""
    X, Y = make_grid(CAB_W, CAB_H, S)
    base_shell = build_cabinet_shell(X, Y)

    # Doorway cutout mask (fully transparent inside cavity on front layer frames 4-21)
    d_cav_cut = sdf_rrect(X, Y, CAV_X0, CAV_Y0, CAV_X1, CAV_Y1, 5.5)
    cav_cut_m = 1.0 - smoothstep(-0.25, 0.25, d_cav_cut)

    # Pre-build recessed doorframe lip (visible on front layer around the open doorway)
    front_shell = base_shell.copy()
    # Darken the doorway interior rim bevel (1.5 px border right around doorway cutout)
    lip_m = (1.0 - smoothstep(-0.2, 1.6, d_cav_cut)) * (1.0 - cav_cut_m)
    blend_layer_inplace(front_shell, (0.14, 0.15, 0.16), lip_m * 0.80)
    # Cut doorway cavity cleanly to alpha = 0!
    front_shell[:, :, 3] *= (1.0 - cav_cut_m)

    frames = []

    # ---- Back layer: frames 0..3 ----
    for back_mode in range(4):
        fr = base_shell.copy()
        # Keep top instruments consistent with the cabinet state for cleanliness (front covers them anyway)
        if back_mode == 0:
            draw_top_instruments(fr, X, Y, -130, -125, "off", "off")
        elif back_mode == 1:
            draw_top_instruments(fr, X, Y, 35, 42, "on", "amber")
        elif back_mode == 2:
            draw_top_instruments(fr, X, Y, -25, -18, "on", "green")
        else:
            draw_top_instruments(fr, X, Y, 52, 58, "on", "cyan")

        # Draw recessed interior cavity
        cav = render_back_cavity(X, Y, back_mode)
        # Mask cavity cleanly to exact doorway opening
        cav[:, :, 3] *= cav_cut_m
        fr = blend_over(fr, cav)
        # Thin beveled doorway lip around cavity
        blend_layer_inplace(fr, (0.15, 0.16, 0.17), lip_m * 0.78)
        frames.append(downsample_rgba(fr, CAB_W, CAB_H))

    # ---- Front layer: frames 4..21 ----
    # Spec table for each front frame 4..21:
    # (frame_idx, gL, gR, crt, lamp, lamp_pulse, door_state, glass_mode, frost_amt, shimmer, bolts_ret, seal_glow, vapor_int, vapor_spread)
    specs = [
        # 4: dormant, door closed
        (4,  -132, -126, "off",     "off",   1.0, ("closed", 0.0),  "dormant",  0.00, 0, False, 0.0, 0.00, 1.0),
        # 5: waking
        (5,  -112, -104, "flicker", "amber", 0.9, ("closed", 0.0),  "waking",   0.00, 0, False, 0.0, 0.00, 1.0),
        # 6: seals energizing
        (6,    40,   48, "on",      "amber", 1.0, ("closed", 0.0),  "waking",   0.00, 0, False, 1.0, 0.00, 1.0),
        # 7: bolts slide back, little jets of vapor hiss from seams
        (7,    12,   18, "on",      "amber", 1.0, ("closed", 0.0),  "clear",    0.00, 0, True,  0.25, 0.58, 0.85),
        # 8: door pops out ~1 px (dark gap, drop shadow, more vapor)
        (8,   -18,  -12, "on",      "amber", 1.0, ("popped", 0.0),  "clear",    0.00, 0, True,  0.0, 0.88, 1.15),
        # 9-13: door swings open 20, 40, 60, 80, 100 deg; vapor thins away
        (9,   -42,  -36, "on",      "amber", 1.0, ("swing",  20.0), "open_glass", 0.0, 0, True, 0.0, 0.62, 1.35),
        (10,  -55,  -48, "on",      "amber", 1.0, ("swing",  40.0), "open_glass", 0.0, 0, True, 0.0, 0.38, 1.50),
        (11,  -62,  -56, "on",      "amber", 1.0, ("swing",  60.0), "open_glass", 0.0, 0, True, 0.0, 0.20, 1.65),
        (12,  -66,  -60, "on",      "amber", 1.0, ("swing",  80.0), "open_glass", 0.0, 0, True, 0.0, 0.09, 1.75),
        (13,  -68,  -62, "on",      "green", 0.9, ("swing", 100.0), "open_glass", 0.0, 0, True, 0.0, 0.00, 1.0),
        # 14: open, steady (same geometry as 13, no vapor, lamp green)
        (14,  -68,  -62, "on",      "green", 1.0, ("swing", 100.0), "open_glass", 0.0, 0, True, 0.0, 0.00, 1.0),
        # 15: closed and sealed again, clear-ish glass, lamp amber
        (15,   32,   38, "on",      "amber", 1.0, ("closed", 0.0),  "clear",    0.00, 0, False, 0.0, 0.00, 1.0),
        # 16-19: freezing (25%, 50%, 75%, 100% frost, lamp cyan, rime gathers)
        (16,   44,   50, "on",      "cyan",  0.85, ("closed", 0.0), "freezing", 0.25, 0, False, 0.0, 0.00, 1.0),
        (17,   52,   58, "on",      "cyan",  0.92, ("closed", 0.0), "freezing", 0.50, 0, False, 0.0, 0.00, 1.0),
        (18,   58,   64, "on",      "cyan",  0.98, ("closed", 0.0), "freezing", 0.75, 0, False, 0.0, 0.00, 1.0),
        (19,   62,   68, "on",      "cyan",  1.00, ("closed", 0.0), "freezing", 1.00, 0, False, 0.0, 0.00, 1.0),
        # 20-21: active, frozen, steady (shimmer pair)
        (20,   64,   70, "on",      "cyan",  0.92, ("closed", 0.0), "frozen",   1.00, 0, False, 0.0, 0.00, 1.0),
        (21,   64,   70, "on",      "cyan",  1.10, ("closed", 0.0), "frozen",   1.00, 1, False, 0.0, 0.00, 1.0),
    ]

    for (fidx, gL, gR, crt, lamp, lpulse, dstate, gmode, frost, shimmer, bret, seal_g, vap_i, vap_sp) in specs:
        fr = front_shell.copy()
        draw_top_instruments(fr, X, Y, gL, gR, crt, lamp, lamp_pulse=lpulse)

        kind, ang = dstate
        if kind in ("closed", "popped"):
            sx = -1.1 if kind == "popped" else 0.0
            sy = 0.8 if kind == "popped" else 0.0

            # Dark recessed door seam line on cabinet face
            d_seam = sdf_rrect(X, Y, DOOR_X0 - 0.5, DOOR_Y0 - 0.5, DOOR_X1 + 0.5, DOOR_Y1 + 0.5, 4.0)
            seam_m = (1.0 - smoothstep(-0.2, 0.8, np.abs(d_seam))) * (1.0 - cav_cut_m)
            blend_layer_inplace(fr, (0.06, 0.07, 0.08), seam_m * 0.85)

            if kind == "popped":
                # Dark gap & soft drop shadow cast right and below popped door
                d_gap = sdf_rrect(X - 1.2, Y - 1.3, DOOR_X0 + sx, DOOR_Y0 + sy, DOOR_X1 + sx, DOOR_Y1 + sy, 3.6)
                sh_m = (1.0 - smoothstep(-0.2, 2.2, d_gap)) * (1.0 - cav_cut_m) * 0.62
                blend_layer_inplace(fr, (0.03, 0.04, 0.05), sh_m)

            door = draw_door_frame_and_glass(
                X, Y, DOOR_X0 + sx, DOOR_Y0 + sy, DOOR_X1 + sx, DOOR_Y1 + sy,
                WIN_X0 + sx, WIN_Y0 + sy, WIN_X1 + sx, WIN_Y1 + sy,
                glass_mode=gmode, frost_amt=frost, shimmer=shimmer,
                show_handle=True, bolts_retracted=bret
            )
            # Re-position handle slightly cleanly on closed door (handled inside draw_door_frame_and_glass)
            fr = blend_over(fr, door)

            # Glowing seal line around door perimeter (frame 6, fading on 7)
            if seal_g > 0.01:
                d_sl = np.abs(sdf_rrect(X, Y, DOOR_X0, DOOR_Y0, DOOR_X1, DOOR_Y1, 3.6))
                core = np.exp(-((d_sl / 0.65) ** 2)) * seal_g
                halo = np.exp(-((d_sl / 2.6) ** 2)) * seal_g * 0.50
                add_glow_inplace(fr, (0.35, 0.92, 1.00), core)
                add_glow_inplace(fr, (0.12, 0.72, 0.95), halo)

            # Hinges and 3 locking bolts/sockets
            draw_door_bolts_and_hinges(fr, X, Y, door_shift_x=sx, door_shift_y=sy,
                                       bolts_retracted=bret, door_open=False, frost_amt=frost)

            # Rime on lower door edge & plinth (frames 16-21)
            if frost > 0.01:
                draw_rime_on_cabinet(fr, X, Y, frost)
                # Subtle cold cyan glow halo around frozen window
                d_w = sdf_rrect(X, Y, WIN_X0, WIN_Y0, WIN_X1, WIN_Y1, WIN_R)
                w_halo = np.exp(-np.maximum(d_w, 0.0) / 5.5) * (d_w > 0) * frost * 0.16 * lpulse
                add_glow_inplace(fr, (0.28, 0.85, 1.00), w_halo)

            # Seam vapor hiss (frames 7-8)
            if vap_i > 0.01:
                draw_seam_vapor(fr, X, Y, vap_i, seed=500 + fidx * 17, spread=vap_sp)
        else:
            # Swinging / open door (frames 9-14)
            # Dark recessed door frame groove + empty bolt sockets on cabinet
            d_seam = sdf_rrect(X, Y, DOOR_X0 - 0.5, DOOR_Y0 - 0.5, DOOR_X1 + 0.5, DOOR_Y1 + 0.5, 4.0)
            seam_m = (1.0 - smoothstep(-0.2, 0.7, np.abs(d_seam))) * (1.0 - cav_cut_m)
            blend_layer_inplace(fr, (0.07, 0.08, 0.09), seam_m * 0.80)
            draw_door_bolts_and_hinges(fr, X, Y, bolts_retracted=True, door_open=True)

            # Thinning vapor from open doorway seams (frames 9-12)
            if vap_i > 0.01:
                draw_seam_vapor(fr, X, Y, vap_i, seed=500 + fidx * 17, spread=vap_sp)

            # 3D swinging door composited over cabinet & hinges
            sw_door = render_swinging_door(X, Y, ang)
            fr = blend_over(fr, sw_door)

            # Re-draw hinge knuckles cleanly gripping the pivot edge
            for (hy0, hy1) in [(75.0, 88.0), (131.0, 144.0)]:
                d_h = sdf_rrect(X, Y, 12.6, hy0, 15.6, hy1, 0.8)
                hm = 1.0 - smoothstep(-0.2, 0.2, d_h)
                hx = (X - 14.1) / 1.5
                hnz = np.sqrt(np.maximum(1.0 - np.clip(hx * hx, 0, 1), 0.0))
                hlum = 0.18 + 0.42 * np.clip(-hx * 0.5 + hnz * 0.75, 0, 1)
                blend_layer_inplace(fr, np.stack([hlum, hlum, hlum * 1.01], axis=2), hm)

        frames.append(downsample_rgba(fr, CAB_W, CAB_H))

    return frames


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

        frames.append(downsample_rgba(canvas, FOG_W, FOG_H))

    return frames


# ---------------------------------------------------------------------------
# SPRITE 3: zcrt.png — Lab CRT Monitor Readout (64 frames of 59 x 51 px)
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


def creature_sdfs(species, X, Y):
    """Compute signed distance fields for the creature body and each flashable part:
    returns (whole_sdf, part_sdfs_dict) where parts = {'head', 'arms', 'legs', 'tail'}.
    Designed cleanly in upper ~36 px (y 2..36), centered at x=29.
    """
    cx = 29.0

    if species == "norn":
        # Small round-bodied, big-headed mammal:
        # Large round head, big rounded ears high on head, short snout, small arms, short legs, curled tail
        head_main = sdf_ellipse(X, Y, cx, 14.5, 6.4, 5.5)
        snout = sdf_ellipse(X, Y, cx, 17.8, 3.6, 2.2)
        # Plump rounded mammal ears perched high on head
        ear_l = _sdf_smin(sdf_capsule(X, Y, cx - 3.8, 10.2, cx - 6.6, 5.2, 2.1),
                          sdf_ellipse(X, Y, cx - 7.0, 4.8, 2.6, 2.2), 0.8)
        ear_r = _sdf_smin(sdf_capsule(X, Y, cx + 3.8, 10.2, cx + 6.6, 5.2, 2.1),
                          sdf_ellipse(X, Y, cx + 7.0, 4.8, 2.6, 2.2), 0.8)
        d_head = _sdf_smin(_sdf_smin(head_main, snout, 1.2), _sdf_union(ear_l, ear_r), 1.0)

        torso = sdf_ellipse(X, Y, cx, 24.4, 5.6, 5.3)
        arm_l = sdf_capsule(X, Y, cx - 5.6, 21.8, cx - 8.6, 27.0, 1.65)
        arm_r = sdf_capsule(X, Y, cx + 5.6, 21.8, cx + 8.6, 27.0, 1.65)
        d_arms = _sdf_union(arm_l, arm_r)

        leg_l = sdf_capsule(X, Y, cx - 2.9, 28.6, cx - 3.5, 34.4, 1.90)
        leg_r = sdf_capsule(X, Y, cx + 2.9, 28.6, cx + 3.5, 34.4, 1.90)
        foot_l = sdf_ellipse(X, Y, cx - 4.2, 34.8, 2.4, 1.3)
        foot_r = sdf_ellipse(X, Y, cx + 4.2, 34.8, 2.4, 1.3)
        d_legs = _sdf_union(_sdf_smin(leg_l, foot_l, 0.8), _sdf_smin(leg_r, foot_r, 0.8))

        # Curled tail to the right
        t1 = sdf_capsule(X, Y, cx + 5.2, 27.6, cx + 10.6, 28.0, 1.30)
        t2 = sdf_capsule(X, Y, cx + 10.6, 28.0, cx + 13.6, 24.8, 1.20)
        t3 = sdf_capsule(X, Y, cx + 13.6, 24.8, cx + 11.4, 22.0, 1.10)
        d_tail = _sdf_smin(_sdf_smin(t1, t2, 0.9), t3, 0.9)

        whole = _sdf_smin(
            _sdf_smin(d_head, torso, 1.1),
            _sdf_union(_sdf_smin(d_arms, torso, 0.9), _sdf_smin(d_legs, torso, 0.9)),
            0.8
        )
        whole = _sdf_smin(whole, d_tail, 0.8)

    elif species == "ettin":
        # Long narrow head with clearly visible LONG SNOUT angled down & forward to the left,
        # two big separate leaf-shaped ear lobes angled up & outward from the back of the head
        # (total ear span ~28-30 px <= 52% of the 59 px screen width),
        # thin body, long thin legs, thin tail.
        def sdf_leaf_ear(x0, y0, x1, y1, max_w):
            """Leaf-shaped ear lobe from root (x0,y0) to pointed tip (x1,y1)."""
            dx, dy = x1 - x0, y1 - y0
            L = math.hypot(dx, dy) + 1e-6
            ux, uy = dx / L, dy / L
            vx, vy = -uy, ux
            # Local coordinates along ear axis (t in [0, 1]) and perpendicular (s)
            px, py = X - x0, Y - y0
            t = np.clip((px * ux + py * uy) / L, 0.0, 1.0)
            # Leaf width profile: narrow at base, full rounded lobe around t=0.48, tapers to soft point at tip
            s_prof = np.maximum(np.sin(t * math.pi), 0.0)
            r_t = max_w * (s_prof ** 0.72) + 0.55 * (1.0 - t)
            # Closest point on segment
            cx_e = x0 + t * dx
            cy_e = y0 + t * dy
            return np.hypot(X - cx_e, Y - cy_e) - r_t

        # Long narrow head shifted slightly right so the long muzzle extends boldly down-left
        hx_c = cx + 2.2  # x = 31.2
        skull = sdf_ellipse(X, Y, hx_c, 10.6, 2.8, 3.6)

        # Clearly visible LONG SNOUT / muzzle angled down and forward to the left (~11.5 px long!)
        # Tapered muzzle: slightly broader bridge joining skull, long narrow nose ending at (19.6, 16.2)
        mx0, my0 = hx_c - 1.2, 10.6
        mx1, my1 = hx_c - 11.6, 16.2
        mdx, mdy = mx1 - mx0, my1 - my0
        mL = math.hypot(mdx, mdy)
        mt = np.clip(((X - mx0) * mdx + (Y - my0) * mdy) / (mL * mL), 0.0, 1.0)
        mr = 2.25 * (1.0 - 0.42 * mt)  # tapers smoothly from 2.25 px at brow to 1.3 px at nose tip
        snout = np.hypot(X - (mx0 + mt * mdx), Y - (my0 + mt * mdy)) - mr

        # Two big separate leaf-shaped ear lobes angled UP and OUTWARD from the back of the head
        # Span: ~30-32 px (~52% of 59 px screen width, well under 60%, clearly separate leaf lobes!)
        ear_l = sdf_leaf_ear(hx_c - 0.8, 8.2, hx_c - 13.8, 2.8, 2.65)
        ear_r = sdf_leaf_ear(hx_c + 1.8, 8.2, hx_c + 14.2, 3.0, 2.65)
        d_head = _sdf_smin(
            _sdf_smin(skull, snout, 0.85),
            _sdf_union(ear_l, ear_r),
            0.65
        )

        # Thin narrow neck & body
        neck = sdf_capsule(X, Y, hx_c + 0.2, 13.4, hx_c - 0.4, 18.2, 1.65)
        torso = _sdf_smin(neck, sdf_ellipse(X, Y, hx_c - 0.6, 21.8, 3.0, 4.3), 0.9)

        # Thin arms hanging cleanly down (well clear of the forward-angled snout!)
        arm_l = sdf_capsule(X, Y, hx_c - 3.2, 19.6, hx_c - 7.4, 27.4, 1.10)
        arm_r = sdf_capsule(X, Y, hx_c + 2.2, 19.4, hx_c + 6.4, 27.4, 1.10)
        d_arms = _sdf_union(arm_l, arm_r)

        # Long thin legs (y 25.0..35.4)
        leg_l = sdf_capsule(X, Y, hx_c - 2.2, 24.8, hx_c - 3.8, 35.0, 1.15)
        leg_r = sdf_capsule(X, Y, hx_c + 1.0, 24.8, hx_c + 2.6, 35.0, 1.15)
        foot_l = sdf_capsule(X, Y, hx_c - 3.8, 35.2, hx_c - 5.8, 35.4, 0.90)
        foot_r = sdf_capsule(X, Y, hx_c + 2.6, 35.2, hx_c + 4.6, 35.4, 0.90)
        d_legs = _sdf_union(_sdf_smin(leg_l, foot_l, 0.6), _sdf_smin(leg_r, foot_r, 0.6))

        # Thin long tail curving out to the right
        t1 = sdf_capsule(X, Y, hx_c + 2.4, 24.2, hx_c + 9.4, 26.2, 0.80)
        t2 = sdf_capsule(X, Y, hx_c + 9.4, 26.2, hx_c + 14.8, 23.0, 0.72)
        d_tail = _sdf_smin(t1, t2, 0.8)

        whole = _sdf_smin(d_head, torso, 0.8)
        whole = _sdf_smin(whole, d_arms, 0.7)
        whole = _sdf_smin(whole, d_legs, 0.7)
        whole = _sdf_smin(whole, d_tail, 0.7)

    else:  # grendel
        # Hunched, heavy build, head low & forward between raised shoulders,
        # jagged row of tapered spines/frills down head & hunched back,
        # long heavy arms hanging to knees with big hands, short bent legs, thick tail
        hunch = sdf_ellipse(X, Y, cx, 14.8, 8.6, 4.6)
        belly = sdf_ellipse(X, Y, cx, 23.0, 6.4, 5.4)
        torso = _sdf_smin(hunch, belly, 1.8)

        # Low forward-jutting brow/jaw nestled between raised hunched shoulders
        head_base = sdf_ellipse(X, Y, cx, 16.5, 5.0, 4.2)
        jaw = sdf_ellipse(X, Y, cx, 20.2, 3.8, 2.2)
        # Tapered organic dorsal spines/frills cresting along the hunched back & head (taller at center, swept outward)
        sp1 = sdf_capsule(X, Y, cx - 7.6, 12.2, cx - 10.0, 8.6, 0.80)
        sp2 = sdf_capsule(X, Y, cx - 4.4, 10.6, cx - 6.0, 6.0, 0.95)
        sp3 = sdf_capsule(X, Y, cx - 1.4, 9.8,  cx - 2.0, 4.4, 1.05)
        sp4 = sdf_capsule(X, Y, cx + 1.8, 9.8,  cx + 2.4, 4.8, 1.00)
        sp5 = sdf_capsule(X, Y, cx + 5.0, 10.8, cx + 6.8, 6.6, 0.90)
        sp6 = sdf_capsule(X, Y, cx + 7.8, 12.4, cx + 10.0, 9.0, 0.78)
        spines = _sdf_union(sp1, sp2, sp3, sp4, sp5, sp6)
        d_head = _sdf_smin(_sdf_smin(head_base, jaw, 0.9), spines, 0.65)

        # Long heavy arms hanging all the way down to knees with big bulky hands!
        arm_lu = sdf_capsule(X, Y, cx - 8.2, 14.8, cx - 11.4, 23.0, 2.2)
        arm_ll = sdf_capsule(X, Y, cx - 11.4, 23.0, cx - 12.2, 30.6, 2.0)
        hand_l = sdf_ellipse(X, Y, cx - 12.4, 32.0, 2.9, 2.3)
        arm_ru = sdf_capsule(X, Y, cx + 8.2, 14.8, cx + 11.4, 23.0, 2.2)
        arm_rl = sdf_capsule(X, Y, cx + 11.4, 23.0, cx + 12.2, 30.6, 2.0)
        hand_r = sdf_ellipse(X, Y, cx + 12.4, 32.0, 2.9, 2.3)
        d_arms = _sdf_union(
            _sdf_smin(_sdf_smin(arm_lu, arm_ll, 1.0), hand_l, 0.8),
            _sdf_smin(_sdf_smin(arm_ru, arm_rl, 1.0), hand_r, 0.8),
        )

        # Short heavy bent legs (wide hunched stance)
        leg_lu = sdf_capsule(X, Y, cx - 4.0, 27.4, cx - 6.4, 31.2, 2.2)
        leg_ll = sdf_capsule(X, Y, cx - 6.4, 31.2, cx - 4.6, 35.0, 2.0)
        leg_ru = sdf_capsule(X, Y, cx + 4.0, 27.4, cx + 6.4, 31.2, 2.2)
        leg_rl = sdf_capsule(X, Y, cx + 6.4, 31.2, cx + 4.6, 35.0, 2.0)
        d_legs = _sdf_union(_sdf_smin(leg_lu, leg_ll, 0.9), _sdf_smin(leg_ru, leg_rl, 0.9))

        # Thick heavy tail curving out to the right
        t1 = sdf_capsule(X, Y, cx + 6.4, 26.8, cx + 13.8, 29.5, 2.3)
        t2 = sdf_capsule(X, Y, cx + 13.8, 29.5, cx + 18.4, 26.8, 1.65)
        t3 = sdf_capsule(X, Y, cx + 18.4, 26.8, cx + 20.6, 24.4, 1.05)
        d_tail = _sdf_smin(_sdf_smin(t1, t2, 1.1), t3, 0.8)

        whole = _sdf_smin(torso, d_head, 0.9)
        whole = _sdf_smin(whole, d_arms, 0.9)
        whole = _sdf_smin(whole, d_legs, 0.9)
        whole = _sdf_smin(whole, d_tail, 0.9)

    return whole, {"head": d_head, "arms": d_arms, "legs": d_legs, "tail": d_tail}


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


def render_crt_frame(mask, base_bg, scan_mult, glass_hi, vignette,
                     mode, species=None, sub_idx=0, total_sub=8):
    """Render one 59 x 51 CRT readout frame at 1x (with smooth subpixel strokes + phosphor bloom).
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

    # ---- Active species frames (steady or change) ----
    # Evaluate silhouette at 2x then downsample for ultra-clean 1-px outline!
    X2, Y2 = make_grid(CRT_W, CRT_H, 2)

    # Apply ripple / glitch horizontal coordinate distortion on change frames
    X_eval = X2.copy()
    scan_y = None
    flash_part = None
    glitch_noise = None
    whole_boost = 1.0
    rng = np.random.default_rng(7000 + ({"norn": 0, "ettin": 100, "grendel": 200}[species]) + sub_idx)

    if mode == "steady":
        # Subtle breathing glow over 8-frame loop
        whole_boost = 0.94 + 0.08 * math.sin(2.0 * math.pi * sub_idx / 8.0)
    else:
        # 12-frame seamless change cycle (sub_idx 0..11):
        # 0..3: bright horizontal scan line sweeping down (and back up), flashing head/arms/legs/tail in turn
        # 4..6: static/glitch (horizontal band tearing + phosphor sparkle noise)
        # 7..9: ripple (sinusoidal sideways wobble advancing in phase)
        # 10..11: bright energetic flash settling cleanly back into frame 0
        if sub_idx <= 3:
            scan_y = [7.0, 16.0, 26.0, 34.0][sub_idx]
            flash_part = ["head", "arms", "legs", "tail"][sub_idx]
        elif sub_idx <= 6:
            # Horizontal tearing offsets in bands
            tear = np.zeros_like(Y2)
            for _ in range(5):
                by0 = rng.uniform(3.0, 34.0)
                bh = rng.uniform(2.0, 5.5)
                dx_off = rng.choice([-4.2, -2.8, 2.8, 4.2])
                tear = np.where((Y2 >= by0) & (Y2 < by0 + bh), dx_off, tear)
            X_eval = X2 + tear
            # Static noise sparkle
            n1 = rng.random((CRT_H, CRT_W)).astype(np.float32)
            glitch_noise = (n1 > (0.90 if sub_idx == 5 else 0.93)).astype(np.float32) * rng.uniform(0.6, 1.0, (CRT_H, CRT_W))
            # Keep glitch inside creature region mostly + faint across whole screen
            glitch_noise *= (ys < 37.5).astype(np.float32)
            whole_boost = 0.88 if sub_idx == 5 else 1.05
            # Secondary sweep line during glitch
            scan_y = [28.0, 18.0, 10.0][sub_idx - 4]
        elif sub_idx <= 9:
            # Ripple wobbling outline sideways smoothly
            r_phase = (sub_idx - 7) * (2.0 * math.pi / 3.0)
            amp = [2.4, 3.0, 2.0][sub_idx - 7]
            X_eval = X2 + amp * np.sin(Y2 * 0.58 + r_phase)
            scan_y = [12.0, 22.0, 30.0][sub_idx - 7]
            flash_part = ["head", "arms", "legs"][sub_idx - 7]
        else:
            # 10: bright full-outline rewrite flash; 11: settling back smoothly
            whole_boost = 1.48 if sub_idx == 10 else 1.15
            scan_y = 20.0 if sub_idx == 10 else None

    whole_sdf, part_sdfs = creature_sdfs(species, X_eval, Y_eval := Y2)

    # Faint inner fill + crisp 1-px glowing outline
    fill_2x = (1.0 - smoothstep(-0.3, 0.3, whole_sdf)) * 0.26 * whole_boost
    outline_2x = (1.0 - smoothstep(0.45, 1.05, np.abs(whole_sdf))) * 0.96 * whole_boost

    # Highlight & thicken ONLY the flashing body part's outer contour on change frames!
    if flash_part is not None:
        psdf = part_sdfs[flash_part]
        # Tight mask: pixels on the outer silhouette belonging specifically to this part
        on_part = (psdf < whole_sdf + 0.55) & (np.abs(whole_sdf) < 1.65)
        thick_outline = (1.0 - smoothstep(0.85, 1.55, np.abs(whole_sdf))) * on_part.astype(np.float32)
        part_fill = (1.0 - smoothstep(-0.3, 0.3, psdf)) * 0.22
        outline_2x = np.maximum(outline_2x, thick_outline * 1.48)
        fill_2x = np.clip(fill_2x + part_fill, 0.0, 0.55)

    # Combine & downsample 2x -> 1x (average 2x2 blocks for exact crisp anti-aliasing)
    comb_2x = np.maximum(fill_2x, outline_2x)
    sil_1x = comb_2x.reshape(CRT_H, 2, CRT_W, 2).mean(axis=(1, 3))
    # Clip cleanly above ECG band (y <= 36.5)
    sil_1x *= (1.0 - smoothstep(35.5, 37.5, ys))
    phosphor += sil_1x

    # Bright horizontal scan line sweeping across the outline
    if scan_y is not None:
        # Brighter where it crosses the creature, softer across screen width
        s_line = np.exp(-(((ys - scan_y) / 0.85) ** 2)) * (xs >= 3) * (xs <= 55)
        on_crea = smoothstep(0.08, 0.35, sil_1x)
        phosphor += s_line * (0.48 + 0.78 * on_crea)

    # Glitch static noise sparkles
    if glitch_noise is not None:
        phosphor += glitch_noise * 0.95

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


def generate_zcrt():
    """Generate all 64 frames (59 x 51 RGBA) of the CRT monitor readout sprite sheet."""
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
    # 0-3: idle/off
    for i in range(4):
        frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "idle", None, i, 4))

    # 4-23 norn, 24-43 ettin, 44-63 grendel
    for sp in ("norn", "ettin", "grendel"):
        # 8 steady frames
        for i in range(8):
            frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "steady", sp, i, 8))
        # 12 change frames
        for i in range(12):
            frames.append(render_crt_frame(mask, base_bg, scan_mult, gh, vignette, "change", sp, i, 12))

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
        # Stand-in creature between layers in panel 3 (standing at cavity floor y=157 of cabinet)
        if has_crea:
            # Cabinet cavity horizontal center is x=45.5 -> left = 45.5 - 27.5 = 18 -> room x = 85 + 18 = 103
            # Cavity floor is y=157 -> top = 157 - 90 = 67 -> room y = 48 + 67 = 115
            p.alpha_composite(standin, (85 + 18, 48 + 67))
        # Front layer at (85, 48)
        p.alpha_composite(zcry_frames[fi], (85, 48))
        # Fog frame 7 at (15, 176)
        if has_fog:
            p.alpha_composite(zcrf_frames[7], (15, 176))
        p3 = p.convert("RGB").resize((sw * 3, sh * 3), Image.NEAREST)
        in_room.paste(p3, (pi * (sw * 3 + gap), 0))
    in_room.save(os.path.join(out_dir, "in-room.png"))

    # 4. out/sheet-zcrt.png: every screen frame (0..63) at 4x (NEAREST), numbered,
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
    csheet.save(os.path.join(out_dir, "sheet-zcrt.png"))


# ---------------------------------------------------------------------------
# Main CLI entry point
# ---------------------------------------------------------------------------

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 cryo_cabinet.py OUT_DIR [REF_DIR]", file=sys.stderr)
        sys.exit(1)

    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    script_dir = os.path.dirname(os.path.abspath(__file__))
    ref_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(script_dir, "ref")

    print("Generating zcry.png (22 frames, 100x176)...")
    zcry_frames = generate_zcry()
    save_spritesheet(zcry_frames, os.path.join(out_dir, "zcry.png"))

    print("Generating zcrf.png (16 frames, 240x60)...")
    zcrf_frames = generate_zcrf()
    save_spritesheet(zcrf_frames, os.path.join(out_dir, "zcrf.png"))

    print("Generating zcrt.png (64 frames, 59x51)...")
    zcrt_frames = generate_zcrt()
    save_spritesheet(zcrt_frames, os.path.join(out_dir, "zcrt.png"))

    print("Generating previews...")
    build_previews(out_dir, ref_dir, zcry_frames, zcrf_frames, zcrt_frames)
    print("Done!")


if __name__ == "__main__":
    main()
