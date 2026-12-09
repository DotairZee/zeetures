"""Draw the way down to Creatures 1's map (C1Layer): the ground eruption, the
shaft opening in the swamp's left bank, growing bamboo braces, the hatch the
caller rises from, the root nub that opens it all, the bamboo arch over the
shaft, the curled bamboo pulley wheel, and its hanging vines.

Owner, 2026-12-03/04: lo-fi, dark earth with golden-orange ripe bamboo (and
fresh green while growing), opening cleanly; a hatch flips up and a caller
rises from it left of the shaft; the lift comes up on vine ropes over a
bamboo pulley curled from the arch's apex; the button is a plain root nub,
small, in the earth's own dark brown, easy to overlook.

PNG sprites with real transparency (frames stacked top to bottom, counted in
the "openc2e-frames" tEXt chunk). Drawn from scratch at 4x and downscaled (no
image pixels are read or copied), so the output can ship with the project.

    python3 c1_waydown.py OUT_DIR [PREVIEW_DIR]

writes OUT_DIR/zc1d.png (ground eruption: 24 frames, 260 x 200), zc1s.png (the
shaft: 0 nothing, 1-9 cracks spreading, 10-24 hole opening, 25 spare;
150 x 272 (to the rock ceiling, 100 px lower since 2026-12-08), top-left 13 px left of the shaft and 8 px above the bank's walking
line), zc1b.png (three horizontal bamboo braces growing from the shaft walls to
meet: 24 frames, 150 x 272), zc1h.png (the hatch: 0 shut, 1 half, 2 open, 3
its hole alone; 64 x 60), zc1n.png (the nub: 0 as it is, 1 pressed; 30 x 24),
zc1a.png (the bamboo arch growing green then ripening to golden: 48 frames,
184 x 250), zc1p.png (the bamboo pulley curling into a closed ring with its
hub, stationary once formed: 18 frames, 40 x 40), zc1r.png (two thin green
vines growing down: 20 frames, 40 x 950, to 8 px above the deck since
2026-12-08), and, with PREVIEW_DIR, a preview
sheet and the opening as a GIF there.

Owner, 2026-12-04, the opening: the ground erupts a bit, as in the mockup;
the shaft cracks and opens; bamboo grows from the shaft's sides to meet, like
the bamboo of the treehouse platform's extension; the pulley's structure grows
out of the ground into an arch, green, then turns beige (the platform's golden
bamboo), and curls in on itself in the middle of the arch to form the pulley;
the ropes are thin green vines that run down out of view (the same all the way
down to Old Albia).

Owner, 2026-12-08: the bamboo drawn more fully, like the treehouse's (tone
varying along each pole, broad soft highlight, raised nodes, cord lashings,
the pulley bound to its stem where it meets the ring), and the shaft given
depth (lit and shaded side walls, strata, stones, roots, the braces'
shadows, a little of Old Albia's sky light at its foot); drawn by
Antigravity from our brief. A fixed grain over both (GRAIN): the shaft's
like the bank's earth, the bamboo's and vines' lighter.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, PngImagePlugin

SS = 4
rng = np.random.default_rng(1204)


_NOISE_CACHE = {}


def noise(w, h, scale, seed):
    """smooth value noise, 0-1 (cached by size/scale/seed for zero-flicker reuse)"""
    key = (w, h, scale, seed)
    arr = _NOISE_CACHE.get(key)
    if arr is not None:
        return arr
    r = np.random.default_rng(seed)
    gw, gh = w // scale + 3, h // scale + 3
    g = r.random((gh, gw))
    img = Image.fromarray((g * 255).astype(np.uint8)).resize((gw * scale, gh * scale), Image.BICUBIC)
    arr = np.asarray(img).astype(np.float32)[:h, :w] / 255.0
    _NOISE_CACHE[key] = arr
    return arr


def canvas(w, h):
    return np.zeros((h * SS, w * SS, 4), np.float32)


def paint(cv, mask, col, alpha=1.0):
    """over-paint col where mask (0-1) is"""
    a = np.clip(mask, 0, 1)[..., None] * alpha
    col = np.asarray(col, np.float32)
    if col.ndim == 1:
        col = col[None, None, :]
    cv[..., :3] = cv[..., :3] * (1 - a) + col[..., :3] * a
    cv[..., 3:] = cv[..., 3:] * (1 - a) + 255 * a


def done(cv):
    """to an RGBA image at 1x"""
    img = Image.fromarray(np.clip(cv, 0, 255).astype(np.uint8), 'RGBA')
    return img.resize((cv.shape[1] // SS, cv.shape[0] // SS), Image.LANCZOS)


def grid(w, h):
    y, x = np.mgrid[0:h * SS, 0:w * SS].astype(np.float32)
    return x / SS, y / SS


# ---- bamboo shading (weathered golden platform look + fresh growing green)
# 3D directional light from upper-left and front, matching the platform bamboo
_L3 = np.array([-0.54, -0.60, 0.59], np.float32)
_L3 /= np.linalg.norm(_L3)
_H3 = _L3 + np.array([0.0, 0.0, 1.0], np.float32)
_H3 /= np.linalg.norm(_H3)

# 5-stop color ramps: deep red-brown core shadow -> burnt sienna -> rich amber -> warm ochre -> straw
_GOLD_STOPS = np.array([
    [62, 24, 10],
    [116, 50, 16],
    [174, 98, 28],
    [214, 148, 48],
    [238, 192, 86],
], np.float32)
_GOLD_HI = np.array([252, 232, 152], np.float32)
_GOLD_BOUNCE = np.array([148, 88, 36], np.float32)
_GOLD_STRAW = np.array([244, 216, 130], np.float32)
_GOLD_AMBER = np.array([134, 66, 22], np.float32)
_GOLD_DARK = np.array([46, 20, 8], np.float32)
_GOLD_GRIME = np.array([84, 42, 16], np.float32)

_GREEN_STOPS = np.array([
    [24, 48, 16],
    [50, 88, 25],
    [88, 138, 38],
    [132, 180, 58],
    [172, 210, 92],
], np.float32)
_GREEN_HI = np.array([218, 238, 144], np.float32)
_GREEN_BOUNCE = np.array([72, 106, 40], np.float32)
_GREEN_PALE = np.array([180, 212, 86], np.float32)
_GREEN_DEEP = np.array([44, 82, 22], np.float32)
_GREEN_DARK = np.array([20, 38, 12], np.float32)
_GREEN_GRIME = np.array([40, 62, 20], np.float32)
_TIP_TINT = np.array([206, 234, 134], np.float32)
_RIPE_MID_TINT = np.array([198, 184, 68], np.float32)


def _ramp(stops, t):
    """piecewise linear RGB interpolation across N stops for t in [0, 1]"""
    n_seg = len(stops) - 1
    u = np.clip(t, 0.0, 1.0) * n_seg
    i0 = np.clip(np.floor(u).astype(np.int32), 0, n_seg - 1)
    f = (u - i0)[..., None]
    return stops[i0] * (1.0 - f) + stops[i0 + 1] * f


def _pole_noise(s_arr, c_arr, scale_s, scale_c, seed, gs=128, gc=32):
    """Smooth periodic 2D value noise locked to pole coordinates (s, c) for zero flicker."""
    key = ('pole', seed, gs, gc)
    grid_v = _NOISE_CACHE.get(key)
    if grid_v is None:
        r = np.random.default_rng(seed)
        grid_v = r.random((gs, gc), dtype=np.float32)
        _NOISE_CACHE[key] = grid_v
    u = (s_arr / scale_s) % gs
    v = (c_arr / scale_c) % gc
    i0 = np.floor(u).astype(np.int32)
    j0 = np.floor(v).astype(np.int32)
    fu = u - i0
    fv = v - j0
    fu = fu * fu * (3.0 - 2.0 * fu)
    fv = fv * fv * (3.0 - 2.0 * fv)
    i1 = (i0 + 1) % gs
    j1 = (j0 + 1) % gc
    v00 = grid_v[i0, j0]
    v10 = grid_v[i1, j0]
    v01 = grid_v[i0, j1]
    v11 = grid_v[i1, j1]
    return (v00 * (1.0 - fu) + v10 * fu) * (1.0 - fv) + (v01 * (1.0 - fu) + v11 * fu) * fv


def _jitter_nodes(base_nodes, jitter, seed, min_s=6.0, max_s=1e9, keep_idx=()):
    """Add deterministic irregularity to node positions so spacing is not machine-even."""
    r = np.random.default_rng(seed)
    out = []
    for i, sn in enumerate(base_nodes):
        off = 0.0 if i in keep_idx else float(r.uniform(-jitter, jitter))
        val = float(sn) + off
        if min_s <= val <= max_s:
            out.append(val)
    return out


def _paint_cut_end(cv, cx, cy, tx, ty, r, gold=1.0, alpha=1.0, tilt=0.78):
    """Draw a cut bamboo pole end showing its pale wall rim and a soft dark hollow ring."""
    if alpha <= 0.0 or r < 0.8:
        return
    H4, W4 = cv.shape[:2]
    pad = int(np.ceil((r + 2.0) * SS))
    x0 = max(0, int(np.floor(cx * SS)) - pad)
    x1 = min(W4, int(np.ceil(cx * SS)) + pad)
    y0 = max(0, int(np.floor(cy * SS)) - pad)
    y1 = min(H4, int(np.ceil(cy * SS)) + pad)
    if x1 <= x0 or y1 <= y0:
        return

    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs / SS - cx
    dy = ys / SS - cy

    # slightly oval face aligned with the pole direction so it reads in 3/4 view
    t_len = max(float(np.hypot(tx, ty)), 1e-4)
    ux, uy = tx / t_len, ty / t_len
    vx, vy = -uy, ux
    du = dx * ux + dy * uy
    dv = dx * vx + dy * vy
    rr = np.hypot(du / max(tilt, 0.35), dv)
    aa = 0.45
    mask = np.clip((r - rr + aa * 0.5) / aa, 0.0, 1.0)
    if not np.any(mask > 0):
        return

    # clear bamboo wall rim (outer ~48%) around a soft dark warm-brown hollow cavity
    u_rad = rr / max(r, 0.5)
    hollow_r = 0.52
    wall_rim = np.clip((u_rad - hollow_r) / (1.0 - hollow_r), 0.0, 1.0)
    # soft transition from inner wall edge into hollow so it never reads as a hard black pixel
    in_hole = np.clip((hollow_r - u_rad + 0.14) / 0.28, 0.0, 1.0)
    # recessed shadow ring just inside the hollow rim (darkest on upper-left inner wall)
    inner_ring = np.exp(-((u_rad - hollow_r * 0.74) / 0.24) ** 2)

    ang_lit = np.clip((-dx * 0.55 - dy * 0.62) / max(r, 0.5), -1.0, 1.0)
    rim_lit = np.clip(0.76 + 0.26 * ang_lit - 0.16 * (wall_rim ** 2), 0.38, 1.05)

    g = float(np.clip(gold, 0.0, 1.0))
    rim_gold = np.array([236, 194, 108], np.float32) * rim_lit[..., None]
    rim_green = np.array([158, 198, 90], np.float32) * rim_lit[..., None]
    rim_col = rim_green * (1.0 - g) + rim_gold * g

    # gentle warm-brown outer rind edge around the cut end
    outer_rind = np.clip((u_rad - 0.80) / 0.20, 0.0, 1.0)
    rind_col = np.array([46, 74, 24], np.float32) * (1.0 - g) + np.array([118, 66, 26], np.float32) * g
    rim_col = rim_col * (1.0 - outer_rind[..., None] * 0.48) + rind_col * (outer_rind[..., None] * 0.48)

    # soft warm dark-brown hollow (never harsh black), slightly deeper around the upper-left inner wall
    hole_shade = np.clip(0.46 - 0.28 * ang_lit - 0.22 * inner_ring * np.clip(ang_lit + 0.5, 0.0, 1.0), 0.14, 0.82)
    hole_dark = np.array([62, 30, 13], np.float32)
    hole_mid = np.array([122, 72, 32], np.float32)
    hole_col = hole_dark * (1.0 - hole_shade[..., None]) + hole_mid * hole_shade[..., None]

    col = rim_col * (1.0 - in_hole[..., None]) + hole_col * in_hole[..., None]
    paint(cv[y0:y1, x0:x1], mask, col, alpha)


def _paint_lashing(cv, cx, cy, r, alpha=1.0, angle=0.0, width=9.2, n_turns=4,
                   slant=0.18, seed=0):
    """Multi-turn wrapped cord lashing around a bamboo pole, each turn 3D-shaded and darker."""
    if alpha <= 0.0:
        return
    H4, W4 = cv.shape[:2]
    r_outer = r + 0.95
    half_w = width * 0.5
    pad = int(np.ceil((max(half_w, r_outer) + 3.0) * SS))
    x0 = max(0, int(np.floor(cx * SS)) - pad)
    x1 = min(W4, int(np.ceil(cx * SS)) + pad)
    y0 = max(0, int(np.floor(cy * SS)) - pad)
    y1 = min(H4, int(np.ceil(cy * SS)) + pad)
    if x1 <= x0 or y1 <= y0:
        return

    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs / SS - cx
    dy = ys / SS - cy
    ca, sa = float(np.cos(angle)), float(np.sin(angle))
    # u along the pole, v across the pole
    u = dx * ca + dy * sa
    v = -dx * sa + dy * ca

    # soft cast shadow on the bamboo just outside the wrapped cord
    sh_u = np.clip(1.0 - np.maximum(0.0, np.abs(u) - half_w) / 1.6, 0.0, 1.0)
    sh_v = np.clip((r + 0.10 - np.abs(v)) / 0.5, 0.0, 1.0)
    cast_sh = sh_u * sh_v * (np.abs(u) > half_w - 0.3).astype(np.float32)
    if np.any(cast_sh > 0):
        paint(cv[y0:y1, x0:x1], cast_sh, (42, 20, 9), 0.36 * alpha)

    # slightly slanted cord turns with rounded bulge on each turn
    pitch = width / float(n_turns)
    u_s = u + v * slant
    # subtle wavy organic irregularity per turn
    u_s = u_s + 0.14 * np.sin(v * 0.8 + seed * 1.7)
    turn_pos = (u_s + half_w) / pitch
    in_turns = (turn_pos >= 0.0) & (turn_pos <= float(n_turns))
    frac = turn_pos - np.floor(turn_pos)
    q = (frac - 0.5) * 2.0  # -1..1 across each cord strand

    # scalloped silhouette slightly proud of the pole radius, gently rounded at wrap ends
    cord_prof = np.sqrt(np.maximum(0.0, 1.0 - np.clip(q * 0.92, -1.0, 1.0) ** 2))
    end_round = np.clip(np.minimum(turn_pos, float(n_turns) - turn_pos) / 0.35, 0.0, 1.0)
    r_here = r + (0.28 + 0.72 * cord_prof) * (0.55 + 0.45 * end_round)
    aa = 0.40
    mask_v = np.clip((r_here - np.abs(v) + aa * 0.5) / aa, 0.0, 1.0)
    edge_u = np.minimum(turn_pos, float(n_turns) - turn_pos)
    mask_u = np.clip((edge_u * pitch + aa * 0.5) / aa, 0.0, 1.0)
    mask = np.where(in_turns | (mask_u > 0), mask_v * mask_u, 0.0)
    if not np.any(mask > 0):
        return

    # 3D normal combining cylinder wrap around pole + individual cord strand roundness
    vn = np.clip(v / np.maximum(r_here, 0.5), -1.0, 1.0)
    nz_cyl = np.sqrt(np.maximum(0.0, 1.0 - vn * vn))
    nx = (-sa * vn) * 0.76 + (ca * q) * 0.56
    ny = (ca * vn) * 0.76 + (sa * q) * 0.56
    nz = np.maximum(0.08, nz_cyl * cord_prof)
    n_len = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-5
    nx /= n_len
    ny /= n_len
    nz /= n_len

    ndotl = nx * _L3[0] + ny * _L3[1] + nz * _L3[2]
    # deep crevice ambient occlusion between adjacent turns
    crevice = np.clip((np.abs(q) - 0.64) / 0.36, 0.0, 1.0) ** 1.35
    # fine twisted hemp fiber grain along each turn
    twist = 0.5 + 0.5 * np.sin(v * 3.8 + q * 2.4 + np.floor(turn_pos) * 1.9 + seed)
    lit = np.clip((ndotl + 0.44) / 1.30 + (twist - 0.5) * 0.10 - crevice * 0.50, 0.0, 1.0)

    cord_stops = np.array([
        [36, 19, 9],
        [68, 40, 19],
        [106, 66, 32],
        [142, 96, 48],
        [164, 118, 62],
    ], np.float32)
    col = _ramp(cord_stops, lit)
    # subtle per-turn tone variation so turns read as separate strands
    turn_idx = np.clip(np.floor(turn_pos), 0, n_turns - 1)
    turn_var = 0.92 + 0.14 * np.sin(turn_idx * 2.3 + seed * 1.1)
    col = np.clip(col * turn_var[..., None], 0.0, 255.0)
    paint(cv[y0:y1, x0:x1], mask, col, alpha)


def _paint_cross_lashing(cv, cx, cy, r_main, r_branch, alpha=1.0, seed=0):
    """Crossed diagonal wrapped cord lashing at a T-joint (arch apex to pulley stem)."""
    if alpha <= 0.0:
        return
    # crossed diagonal cord turns hugging the arch apex junction cleanly (no blocky collar below)
    _paint_lashing(cv, cx, cy + 0.25, r_main * 0.94, alpha=alpha,
                   angle=0.58, width=5.6, n_turns=2, slant=0.06, seed=seed)
    _paint_lashing(cv, cx, cy + 0.25, r_main * 0.94, alpha=alpha,
                   angle=-0.58, width=5.6, n_turns=2, slant=-0.06, seed=seed + 1)


def _paint_pulley_lashing(cv, cx, cy_ring, r_tube, alpha=1.0, seed=75):
    """Figure-eight crossed cord lashing binding the hanger stem's foot around the
    top of the closed pulley ring (wraps on both sides of the stem + diagonal X-turns).
    """
    if alpha <= 0.0:
        return
    # turns wrapped tightly around the top of the ring on both sides of the stem, following its curve
    _paint_lashing(cv, cx - 3.4, cy_ring + 0.60, r_tube * 0.96, alpha=alpha,
                   angle=-0.32, width=3.8, n_turns=2, slant=0.14, seed=seed)
    _paint_lashing(cv, cx + 3.4, cy_ring + 0.60, r_tube * 0.96, alpha=alpha,
                   angle=0.32, width=3.8, n_turns=2, slant=-0.14, seed=seed + 1)
    # crossed figure-eight binding over the stem's foot and looping around the ring
    _paint_lashing(cv, cx, cy_ring + 0.05, r_tube * 0.96, alpha=alpha,
                   angle=0.68, width=4.2, n_turns=2, slant=0.08, seed=seed + 2)
    _paint_lashing(cv, cx, cy_ring + 0.05, r_tube * 0.96, alpha=alpha,
                   angle=-0.68, width=4.2, n_turns=2, slant=-0.08, seed=seed + 3)


def bamboo_curve(cv, pts, radii, gold_vals, node_s=(), taper_end=0.0,
                 taper_start=0.0, seed=0, cap_start=True, cap_end=True,
                 tex_s0=0.0, tex_s_dir=1.0, grime_start=False, grime_end=False,
                 cut_start=False, cut_end=False):
    """Draw a 3D-shaded bamboo stalk along a polyline with organic tone variation,
    broad soft highlight, deep red-brown core shadow with reflected edge light,
    raised node ridges, lengthwise fibre texture, and optional hollow cut ends.

    pts: array (N, 2) in 1x pixel coordinates
    radii: scalar or array (N,) of tube radius in 1x pixels
    gold_vals: scalar or array (N,) in [0, 1] (0=fresh green, 1=ripe golden)
    node_s: sequence of arc-length positions (1x px) for node ridges
    taper_end/taper_start: length in px of pointed pale growing shoot tip
    tex_s0, tex_s_dir: maps local arc length s -> global pole coordinate for zero-flicker joins
    grime_start/grime_end: add subtle earthy grime near rooted/embedded ends
    cut_start/cut_end: draw a cut bamboo end showing its hollow inner ring
    """
    pts = np.asarray(pts, np.float32)
    if len(pts) < 2:
        return
    segs = pts[1:] - pts[:-1]
    seg_lens = np.hypot(segs[:, 0], segs[:, 1])
    if not np.any(seg_lens > 1e-4):
        return
    cum_s = np.concatenate([[0.0], np.cumsum(seg_lens)])
    total_len = float(cum_s[-1])

    if np.ndim(radii) == 0:
        r_arr = np.full(len(pts), float(radii), np.float32)
    else:
        r_arr = np.asarray(radii, np.float32)
    if np.ndim(gold_vals) == 0:
        g_arr = np.full(len(pts), float(gold_vals), np.float32)
    else:
        g_arr = np.asarray(gold_vals, np.float32)

    H4, W4 = cv.shape[:2]
    r_max = float(np.max(r_arr)) + 2.6
    pad = int(np.ceil(r_max * SS)) + 2

    # tight overall bounding box of the whole curve in 4x indices
    bx0 = max(0, int(np.floor(np.min(pts[:, 0]) * SS)) - pad)
    bx1 = min(W4, int(np.ceil(np.max(pts[:, 0]) * SS)) + pad)
    by0 = max(0, int(np.floor(np.min(pts[:, 1]) * SS)) - pad)
    by1 = min(H4, int(np.ceil(np.max(pts[:, 1]) * SS)) + pad)
    if bx1 <= bx0 or by1 <= by0:
        return

    bh, bw = by1 - by0, bx1 - bx0
    best_d2 = np.full((bh, bw), 1e9, np.float32)
    best_s = np.zeros((bh, bw), np.float32)
    best_c = np.zeros((bh, bw), np.float32)
    best_rx = np.zeros((bh, bw), np.float32)
    best_ry = np.zeros((bh, bw), np.float32)
    best_tx = np.zeros((bh, bw), np.float32)
    best_ty = np.zeros((bh, bw), np.float32)
    best_r = np.full((bh, bw), float(r_arr[0]), np.float32)
    best_g = np.full((bh, bw), float(g_arr[0]), np.float32)

    # evaluate only inside each segment's local bounding box for speed
    for i in range(len(pts) - 1):
        sl = float(seg_lens[i])
        if sl <= 1e-4:
            continue
        x0, y0 = float(pts[i, 0]), float(pts[i, 1])
        x1, y1 = float(pts[i + 1, 0]), float(pts[i + 1, 1])
        sx0 = max(bx0, int(np.floor(min(x0, x1) * SS)) - pad)
        sx1 = min(bx1, int(np.ceil(max(x0, x1) * SS)) + pad)
        sy0 = max(by0, int(np.floor(min(y0, y1) * SS)) - pad)
        sy1 = min(by1, int(np.ceil(max(y0, y1) * SS)) + pad)
        if sx1 <= sx0 or sy1 <= sy0:
            continue

        ys, xs = np.mgrid[sy0:sy1, sx0:sx1].astype(np.float32)
        xs /= SS
        ys /= SS
        dx = x1 - x0
        dy = y1 - y0
        tx = dx / sl
        ty = dy / sl
        proj = ((xs - x0) * dx + (ys - y0) * dy) / (sl * sl)
        if i == 0 and not cap_start:
            proj = np.minimum(proj, 1.0)
        elif i == len(pts) - 2 and not cap_end:
            proj = np.maximum(proj, 0.0)
        else:
            proj = np.clip(proj, 0.0, 1.0)
        valid = (proj >= 0.0) & (proj <= 1.0)
        cx = x0 + proj * dx
        cy = y0 + proj * dy
        rx = xs - cx
        ry = ys - cy
        d2 = rx * rx + ry * ry
        c_val = rx * (-ty) + ry * tx

        sl_y = slice(sy0 - by0, sy1 - by0)
        sl_x = slice(sx0 - bx0, sx1 - bx0)
        better = valid & (d2 < best_d2[sl_y, sl_x])
        if np.any(better):
            best_d2[sl_y, sl_x] = np.where(better, d2, best_d2[sl_y, sl_x])
            s_val = float(cum_s[i]) + proj * sl
            best_s[sl_y, sl_x] = np.where(better, s_val, best_s[sl_y, sl_x])
            best_c[sl_y, sl_x] = np.where(better, c_val, best_c[sl_y, sl_x])
            best_rx[sl_y, sl_x] = np.where(better, rx, best_rx[sl_y, sl_x])
            best_ry[sl_y, sl_x] = np.where(better, ry, best_ry[sl_y, sl_x])
            best_tx[sl_y, sl_x] = np.where(better, tx, best_tx[sl_y, sl_x])
            best_ty[sl_y, sl_x] = np.where(better, ty, best_ty[sl_y, sl_x])
            r_val = float(r_arr[i]) + proj * float(r_arr[i + 1] - r_arr[i])
            g_val = float(g_arr[i]) + proj * float(g_arr[i + 1] - g_arr[i])
            best_r[sl_y, sl_x] = np.where(better, r_val, best_r[sl_y, sl_x])
            best_g[sl_y, sl_x] = np.where(better, g_val, best_g[sl_y, sl_x])

    # pole-locked coordinates (strictly invariant across growth and stalk joining)
    tex_s = float(tex_s0) + float(tex_s_dir) * best_s
    tex_c = float(tex_s_dir) * best_c

    # node ridges: ~2 px tall raised bump at 1x, clearly lit upper/left lip, dark groove underneath
    # weight vertical slightly over horizontal so the lit lip & groove never collapse on diagonal curves
    t_eff = best_tx * (-0.46) + best_ty * (-0.76)
    sh_sign = np.where(t_eff >= 0.0, -1.0, 1.0).astype(np.float32)

    swell_px = np.zeros((bh, bw), np.float32)
    dh_ds = np.zeros((bh, bw), np.float32)
    groove = np.zeros((bh, bw), np.float32)
    ridge_band = np.zeros((bh, bw), np.float32)
    lip_hi = np.zeros((bh, bw), np.float32)
    near_node = np.zeros((bh, bw), np.float32)
    knuckle_add = np.minimum(1.55, best_r * 0.31)
    for sn in node_s:
        if sn < -4.0 or sn > total_len + 4.0:
            continue
        ds = best_s - float(sn)
        # clearly wider physical bump across the node (~2.5-3 px shoulder, +1.4-1.55 px each side)
        swell_px = np.maximum(swell_px, knuckle_add * np.exp(-np.abs(ds / 2.25) ** 2.2))
        # ~2 px tall raised ridge body sitting above/left of the groove
        ds_ridge = ds + 0.45 * sh_sign
        r_body = np.exp(-np.abs(ds_ridge / 1.15) ** 2.4)
        ridge_band = np.maximum(ridge_band, r_body)
        # raised ridge slope perturbs the 3D normal for crisp sunlit top / shadowed underside
        h_r = np.exp(-(ds_ridge / 1.35) ** 2)
        dh_ds += (-2.0 * ds_ridge / (1.35 * 1.35)) * h_r
        # bright upper/left edge of the raised ridge
        lip_hi = np.maximum(lip_hi, np.exp(-((ds + 0.85 * sh_sign) / 0.88) ** 2))
        # dark recessed groove tucked directly below/behind the raised ridge
        g_main = np.exp(-((ds - 1.35 * sh_sign) / 0.72) ** 2)
        g_top = 0.16 * np.exp(-((ds + 1.70 * sh_sign) / 0.62) ** 2)
        groove = np.maximum(groove, np.maximum(g_main, g_top))
        # subtle grime below the groove (kept off the bright raised ridge)
        near_node = np.maximum(near_node, np.exp(-((ds - 2.3 * sh_sign) / 2.8) ** 2))

    # growing shoot tip taper (pointed and paler)
    tip_mask = np.zeros((bh, bw), np.float32)
    taper = np.ones((bh, bw), np.float32)
    node_vis = np.ones((bh, bw), np.float32)
    if taper_end > 0.0:
        u_end = np.clip((total_len - best_s) / taper_end, 0.0, 1.0)
        taper *= 0.20 + 0.80 * np.power(u_end, 0.55)
        tip_mask = np.maximum(tip_mask, (1.0 - u_end) ** 1.35)
        node_vis *= np.clip((total_len - best_s - 2.0) / max(taper_end * 0.65, 3.0), 0.0, 1.0)
    if taper_start > 0.0:
        u_st = np.clip(best_s / taper_start, 0.0, 1.0)
        taper *= 0.20 + 0.80 * np.power(u_st, 0.55)
        tip_mask = np.maximum(tip_mask, (1.0 - u_st) ** 1.35)
        node_vis *= np.clip((best_s - 2.0) / max(taper_start * 0.65, 3.0), 0.0, 1.0)

    swell_px *= node_vis
    dh_ds *= node_vis
    groove *= node_vis
    ridge_band *= node_vis
    lip_hi *= node_vis
    near_node *= node_vis

    r_eff = np.maximum((best_r + swell_px) * taper, 0.4)
    dist = np.sqrt(best_d2)
    aa = 0.42
    mask = np.clip((r_eff - dist + aa * 0.5) / aa, 0.0, 1.0)
    if not np.any(mask > 0):
        return

    # 3D cylinder normal perturbed by node ridge slope
    rad_frac = np.minimum(1.0, dist / r_eff)
    nx0 = np.clip(best_rx / r_eff, -1.0, 1.0)
    ny0 = np.clip(best_ry / r_eff, -1.0, 1.0)
    nz0 = np.sqrt(np.maximum(0.0, 1.0 - rad_frac * rad_frac))

    bump_str = 0.56
    nx = nx0 - dh_ds * bump_str * best_tx
    ny = ny0 - dh_ds * bump_str * best_ty
    nz = nz0
    n_len = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-5
    nx /= n_len
    ny /= n_len
    nz /= n_len

    ndotl = nx * _L3[0] + ny * _L3[1] + nz * _L3[2]
    ndotl0 = nx0 * _L3[0] + ny0 * _L3[1] + nz0 * _L3[2]

    # pole-locked multi-scale organic variation (zero flicker as pole grows)
    def _stretch(v, gain=1.75):
        return np.clip((v - 0.5) * gain + 0.5, 0.0, 1.0)

    # 1) broad segment-to-segment tone shifts (mostly warm amber to straw, occasional deeper patches)
    n_seg = _stretch(_pole_noise(tex_s, tex_c, 24.0, 28.0, 101 + seed), 1.85)
    # 2) organic mottled patches along the pole
    n_patch = _stretch(_pole_noise(tex_s, tex_c, 15.0, 4.8, 137 + seed), 1.80)
    # 3) occasional darker weathered streaks running lengthwise
    n_streak = _stretch(_pole_noise(tex_s, tex_c, 20.0, 1.45, 173 + seed), 1.85)
    # 4) fine lengthwise bamboo fibre texture (subtle at 1x, zero noise)
    n_fibre = _pole_noise(tex_s, tex_c, 26.0, 0.85, 211 + seed)
    fibre_wave = (0.55 * (n_fibre - 0.5)
                  + 0.25 * np.sin(tex_c * 3.9 + tex_s * 0.02 + seed * 1.3)
                  + 0.20 * np.sin(tex_c * 7.6 - tex_s * 0.015 + seed * 2.1))
    # 5) small organic flecks
    n_flk = _pole_noise(tex_s, tex_c, 3.6, 1.85, 251 + seed)

    # tonal shift along each pole so no two segments match, biased warm amber-to-straw
    tone_var = (n_seg - 0.46) * 0.28 + (n_patch - 0.48) * 0.24
    ridge_lift = ridge_band * np.clip(ndotl0 + 0.65, 0.22, 1.0) * 0.26
    t_lit = np.clip((ndotl + 0.50) / 1.44 + tone_var * 0.42 + fibre_wave * 0.070 + ridge_lift, 0.0, 1.0)

    # patch-by-patch ripening: intermediate frames ripen in distinct straw/amber patches
    patch_bias = (n_patch - 0.5) * 0.68 + (n_seg - 0.5) * 0.44 + (n_streak - 0.5) * 0.16
    ripe_env = np.sin(np.clip(best_g, 0.0, 1.0) * np.pi)
    g_raw = np.clip((best_g + patch_bias * ripe_env * 1.35 - 0.10) / 0.80, 0.0, 1.0)
    g_val = np.where(best_g <= 0.0, 0.0, np.where(best_g >= 1.0, 1.0, g_raw))
    g_mix = g_val[..., None]

    col_gold = _ramp(_GOLD_STOPS, t_lit)
    col_green = _ramp(_GREEN_STOPS, t_lit)

    # hue-rich stretches: paler straw-yellow stretches and occasional deeper amber patches
    lit_scale = np.clip(0.32 + 0.78 * t_lit, 0.24, 1.12)[..., None]
    mix_tone = n_seg * 0.56 + n_patch * 0.44
    pale_w = np.clip((mix_tone - 0.52) / 0.38, 0.0, 1.0)
    deep_w = np.clip((0.38 - mix_tone) / 0.34, 0.0, 1.0)

    col_gold = (col_gold * (1.0 - pale_w[..., None] * 0.44)
                + (_GOLD_STRAW * lit_scale) * (pale_w[..., None] * 0.44))
    col_gold = (col_gold * (1.0 - deep_w[..., None] * 0.38)
                + (_GOLD_AMBER * (0.48 + 0.74 * t_lit)[..., None]) * (deep_w[..., None] * 0.38))

    col_green = (col_green * (1.0 - pale_w[..., None] * 0.38)
                 + (_GREEN_PALE * lit_scale) * (pale_w[..., None] * 0.38))
    col_green = (col_green * (1.0 - deep_w[..., None] * 0.36)
                 + (_GREEN_DEEP * (0.46 + 0.74 * t_lit)[..., None]) * (deep_w[..., None] * 0.36))

    col = col_green * (1.0 - g_mix) + col_gold * g_mix

    # subtle warm chartreuse tint right at the green-to-gold ripening boundary
    mid_ripe = (4.0 * g_val * (1.0 - g_val) * 0.26)[..., None]
    col = col * (1.0 - mid_ripe) + (_RIPE_MID_TINT * lit_scale) * mid_ripe

    # occasional darker weathered streaks running lengthwise along the pole
    streak = np.clip((0.30 - n_streak) / 0.28, 0.0, 1.0) ** 1.45
    streak *= (0.40 + 0.60 * deep_w) * (0.50 + 0.50 * g_val) * (1.0 - ridge_band * 0.7)
    streak_col = (_GREEN_GRIME * (1.0 - g_mix) + _GOLD_GRIME * g_mix) * (0.54 + 0.56 * t_lit)[..., None]
    col = col * (1.0 - (streak * 0.40)[..., None]) + streak_col * (streak * 0.40)[..., None]

    # subtle grime tucked below node grooves and right near rooted/embedded ends
    end_grime = np.zeros((bh, bw), np.float32)
    if grime_start:
        end_grime = np.maximum(end_grime, np.clip(1.0 - best_s / 11.0, 0.0, 1.0) ** 1.7)
    if grime_end:
        end_grime = np.maximum(end_grime, np.clip(1.0 - (total_len - best_s) / 11.0, 0.0, 1.0) ** 1.7)
    grime_w = np.clip(near_node * (0.18 + 0.18 * (1.0 - n_patch)) + end_grime * (0.26 + 0.16 * (1.0 - n_streak)), 0.0, 0.44)
    grime_w *= (1.0 - ridge_band * 0.90)
    grime_col = (_GREEN_GRIME * (1.0 - g_mix) + _GOLD_GRIME * g_mix) * (0.48 + 0.62 * t_lit)[..., None]
    col = col * (1.0 - grime_w[..., None]) + grime_col * grime_w[..., None]

    # small organic flecks (subtle so they do not turn to noise at 1x)
    fleck = np.clip((n_flk - 0.68) / 0.32, 0.0, 1.0) ** 1.6
    fleck *= (0.34 + 0.48 * near_node + 0.34 * deep_w) * (0.50 + 0.50 * g_val) * (1.0 - ridge_band * 0.8)
    flk_col = _GREEN_DARK * (1.0 - g_mix) + _GOLD_DARK * g_mix
    col = col * (1.0 - (fleck * 0.28)[..., None]) + flk_col * (fleck * 0.28)[..., None]

    # broad, soft highlight on the lit side + bright sunlit catch along the ~2 px raised node ridge
    ndoth = nx * _H3[0] + ny * _H3[1] + nz * _H3[2]
    broad_hi = np.clip((ndoth - 0.58) / 0.42, 0.0, 1.0) ** 1.85 * 0.44
    satin_hi = np.clip((ndoth - 0.80) / 0.20, 0.0, 1.0) ** 2.2 * 0.20
    node_lip = (lip_hi * 0.46 + ridge_band * 0.20) * np.clip(ndotl0 + 0.55, 0.18, 1.0)
    hi_w = np.clip((broad_hi + satin_hi) * (1.0 - streak * 0.45) * (1.0 - grime_w * 0.45) + node_lip, 0.0, 0.80)
    hi_col = _GREEN_HI * (1.0 - g_mix) + _GOLD_HI * g_mix
    col = col * (1.0 - hi_w[..., None]) + hi_col * hi_w[..., None]

    # faint reflected bounce light just inside the dark edge on the shadow side
    sh_side = np.clip((-ndotl0 - 0.10) / 0.62, 0.0, 1.0)
    rim_band = np.exp(-((rad_frac - 0.85) / 0.12) ** 2) * sh_side * (1.0 - groove * 0.8)
    bounce_col = _GREEN_BOUNCE * (1.0 - g_mix) + _GOLD_BOUNCE * g_mix
    col = col * (1.0 - (rim_band * 0.28)[..., None]) + bounce_col * (rim_band * 0.28)[..., None]

    # pale tender shoot tint on green growing tips
    tip_w = (tip_mask * (1.0 - g_val) * 0.56)[..., None]
    col = col * (1.0 - tip_w) + _TIP_TINT * tip_w

    # dark recessed groove under each raised node ridge (modulated by shadow side)
    dark_col = _GREEN_DARK * (1.0 - g_mix) + _GOLD_DARK * g_mix
    grv_w = (groove * (0.62 + 0.28 * sh_side))[..., None]
    col = col * (1.0 - grv_w) + dark_col * grv_w

    # no hard dark outline all the way round: only a very gentle shadow-edge deepening
    edge_roll = np.clip((rad_frac - 0.90) / 0.10, 0.0, 1.0) * sh_side * 0.36
    col = col * (1.0 - edge_roll[..., None]) + dark_col * edge_roll[..., None]

    sub = cv[by0:by1, bx0:bx1]
    paint(sub, mask, col)

    # optional cut ends showing the dark hollow inner ring
    if cut_start and taper_start <= 0.0:
        sl0 = float(seg_lens[0])
        if sl0 > 1e-4:
            _paint_cut_end(cv, float(pts[0, 0]), float(pts[0, 1]),
                           float(segs[0, 0] / sl0), float(segs[0, 1] / sl0),
                           float(r_arr[0]), gold=float(g_arr[0]))
    if cut_end and taper_end <= 0.0:
        sl1 = float(seg_lens[-1])
        if sl1 > 1e-4:
            _paint_cut_end(cv, float(pts[-1, 0]), float(pts[-1, 1]),
                           float(segs[-1, 0] / sl1), float(segs[-1, 1] / sl1),
                           float(r_arr[-1]), gold=float(g_arr[-1]))


def bamboo_h(cv, x0, x1, y, r, seed=0, gold=1.0, node_step=22.0,
             taper_end=0.0, taper_start=0.0, cap_start=True, cap_end=True,
             cut_start=False, cut_end=False):
    """horizontal bamboo pole matching the platform reference"""
    n_pts = max(8, int(abs(x1 - x0) / 3))
    xs = np.linspace(x0, x1, n_pts, dtype=np.float32)
    ys = np.full(n_pts, float(y), np.float32)
    pts = np.stack([xs, ys], -1)
    L = abs(x1 - x0)
    nodes = _jitter_nodes(np.arange(node_step, L - 2.0, node_step), 2.8, 300 + seed, max_s=L - 3.0) if node_step > 0 else ()
    bamboo_curve(cv, pts, r, gold, node_s=nodes, taper_end=taper_end,
                 taper_start=taper_start, seed=seed,
                 cap_start=cap_start, cap_end=cap_end,
                 cut_start=cut_start, cut_end=cut_end)


def bamboo_v(cv, x, y0, y1, r, seed=0, gold=1.0, node_step=22.0,
             cut_start=False, cut_end=False):
    """vertical bamboo pole matching the platform reference"""
    n_pts = max(8, int(abs(y1 - y0) / 3))
    xs = np.full(n_pts, float(x), np.float32)
    ys = np.linspace(y0, y1, n_pts, dtype=np.float32)
    pts = np.stack([xs, ys], -1)
    L = abs(y1 - y0)
    nodes = _jitter_nodes(np.arange(node_step, L - 2.0, node_step), 2.8, 320 + seed, max_s=L - 3.0) if node_step > 0 else ()
    bamboo_curve(cv, pts, r, gold, node_s=nodes, seed=seed,
                 cut_start=cut_start, cut_end=cut_end)


# ---- 1. zc1d: THE ERUPTION (8 frames, 260 x 200)
# placed at world (4182, 2075); ground line y=180, shaft center x=130.
DW, DH, DCX, DGY = 260, 200, 130.0, 180.0


def _clod_specs():
    """deterministic ballistic specs for chunky earth clods, red-brown lumps, and gray stones"""
    r = np.random.default_rng(739)
    specs = []
    # g_acc = 33.0: H = vy^2 / 66, t_land = 2*|vy|/33
    # 46 clods (4-14 px across): 8 large high-arcing hero clods (balanced left/right),
    # 20 mid chunky clods, 18 lower clods
    hero_dirs = [-1.0, 1.0, -0.62, 0.68, -0.25, 0.30, -0.88, 0.92]
    for k in range(46):
        if k < 8:
            # large hero clods arcing 120-150 px high (vy -89..-99 -> H = 120..149 px, t_land ~5.5-5.9)
            d = hero_dirs[k]
            x0 = DCX + d * r.uniform(10, 32)
            vx = d * r.uniform(13, 21) + r.uniform(-3, 3)
            vy = -r.uniform(89, 99)
            rad = r.uniform(4.4, 6.9)  # 9-13.8 px across
            t_delay = r.uniform(0.0, 0.10)
        elif k < 28:
            # mid-arcing chunky clods (50-102 px high, t_land ~3.7-5.0)
            side = -1.0 if (k % 2 == 0) else 1.0
            if k < 16:
                # central clods shooting straighter up through the core of the plume
                x0 = DCX + r.uniform(-26, 26)
                vx = r.uniform(-9, 9)
            else:
                x0 = DCX + side * r.uniform(10, 44)
                vx = side * r.uniform(11, 26) + r.uniform(-5, 5)
            vy = -r.uniform(58, 82)
            rad = r.uniform(2.8, 5.6)  # 5.6-11.2 px across
            t_delay = r.uniform(0.0, 0.22)
        else:
            # lower scattering clods (38-62 px high, t_land ~3.0-3.9) landing along the ground
            side = -1.0 if (k % 2 == 0) else 1.0
            x0 = DCX + side * r.uniform(8, 48)
            vx = side * r.uniform(12, 28) + r.uniform(-6, 6)
            vy = -r.uniform(48, 64)
            rad = r.uniform(2.1, 4.2)  # 4.2-8.4 px across
            t_delay = r.uniform(0.0, 0.26)

        y0 = DGY - r.uniform(1.0, 6.0)
        # palette kind: 0=dark earth brown (60%), 1=reddish-brown clay (20%), 2=gray stone (20%)
        if k % 5 == 0:
            kind = 2
        elif k % 5 == 2:
            kind = 1
        else:
            kind = 0
        tone = r.uniform(0.76, 1.16)
        spin = r.uniform(-1.6, 1.6)
        ang0 = r.uniform(0, 2 * np.pi)
        # chunky irregular lumpy harmonics
        h1, h2 = r.uniform(0.14, 0.30), r.uniform(0.10, 0.24)
        p1, p2 = r.uniform(0, 2 * np.pi), r.uniform(0, 2 * np.pi)
        land_jit = r.uniform(-1.2, 2.0)
        rests = (k % 3 != 1)
        specs.append((x0, y0, vx, vy, rad, kind, tone, ang0, spin, h1, h2, p1, p2, t_delay, land_jit, rests))
    return specs


_CLODS = _clod_specs()


def _paint_clod(cv, cx, cy, rad, kind, tone, ang, h1, h2, p1, p2, alpha=1.0, seed=0):
    """draw a chunky lumpy earth clod or rock with a light top edge and near-black underside"""
    H4, W4 = cv.shape[:2]
    pad = int(np.ceil((rad * 1.48 + 1.5) * SS))
    x0 = max(0, int(np.floor(cx * SS)) - pad)
    x1 = min(W4, int(np.ceil(cx * SS)) + pad)
    y0 = max(0, int(np.floor(cy * SS)) - pad)
    y1 = min(H4, int(np.ceil(cy * SS)) + pad)
    if x1 <= x0 or y1 <= y0:
        return
    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs / SS - cx
    dy = ys / SS - cy
    rr = np.hypot(dx, dy)
    th = np.arctan2(dy, dx) - ang
    # irregular jagged/lumpy silhouette
    r_shape = rad * (1.0 + h1 * np.cos(2 * th + p1) + h2 * np.cos(3 * th + p2)
                     + 0.12 * np.cos(5 * th + p1 * 2))
    mask = np.clip((r_shape - rr + 0.32) / 0.58, 0.0, 1.0)
    if not np.any(mask > 0):
        return
    # directional lighting: strong light top-left edge, near-black shadow underside
    nx = np.clip(dx / np.maximum(r_shape, 0.5), -1.0, 1.0)
    ny = np.clip(dy / np.maximum(r_shape, 0.5), -1.0, 1.0)
    nz = np.sqrt(np.maximum(0.0, 1.0 - np.minimum(1.0, (rr / np.maximum(r_shape, 0.5)) ** 2)))
    lit = np.clip(-0.48 * nx - 0.72 * ny + 0.50 * nz, -1.0, 1.0)
    lit = np.clip(0.52 + 0.56 * lit, 0.14, 1.18)

    # rough soil/stone grain locked to clod-local rotated coordinates (zero shimmer)
    ca, sa = float(np.cos(ang)), float(np.sin(ang))
    lu = dx * ca + dy * sa
    lv = -dx * sa + dy * ca
    tile = noise(64, 64, SS, 400 + seed)
    iu = np.clip((lu * SS + 32.0).astype(np.int32), 0, 63)
    iv = np.clip((lv * SS + 32.0).astype(np.int32), 0, 63)
    tex = (tile[iv, iu] - 0.5) * 0.28
    lit = np.clip(lit + tex, 0.10, 1.22)

    if kind == 2:
        # gray stone
        base = np.array([86, 82, 74], np.float32) * tone
        hi = np.array([156, 150, 138], np.float32)
        sh = np.array([18, 16, 14], np.float32)
    elif kind == 1:
        # reddish-brown clay/earth
        base = np.array([84, 46, 28], np.float32) * tone
        hi = np.array([144, 92, 60], np.float32)
        sh = np.array([16, 9, 6], np.float32)
    else:
        # dark earth browns: (40,28,18) to (90,62,40)
        base = np.array([68, 47, 30], np.float32) * tone
        hi = np.array([138, 104, 70], np.float32)
        sh = np.array([14, 9, 6], np.float32)

    col = base[None, None, :] * lit[..., None]
    # crisp light top edge and strong near-black underside
    edge = np.clip((rr / np.maximum(r_shape, 0.5) - 0.50) / 0.50, 0.0, 1.0)
    top_edge = edge * np.clip(-0.38 * nx - 0.90 * ny, 0.0, 1.0)
    bot_edge = np.clip(edge * np.clip(0.35 * nx + 0.92 * ny, 0.0, 1.0) * 1.15
                       + np.clip(ny - 0.35, 0.0, 1.0) * 0.55, 0.0, 1.0)
    col = col * (1.0 - top_edge[..., None] * 0.62) + hi * (top_edge[..., None] * 0.62)
    col = col * (1.0 - bot_edge[..., None] * 0.85) + sh * (bot_edge[..., None] * 0.85)
    paint(cv[y0:y1, x0:x1], mask, col, alpha)


def _draw_ground_heave(cv, X, Y, s):
    """dark soil heaving up along the ground line (y=180) with a jagged split (s in 0..3.6)"""
    if s >= 3.6:
        return
    n0 = noise(DW * SS, DH * SS, 4 * SS, 501)
    n1 = noise(DW * SS, DH * SS, 2 * SS, 507)

    ks = [0.0, 1.0, 2.0, 3.0, 3.6]
    heave_h = float(np.interp(s, ks, [13.0, 15.0, 12.5, 8.0, 4.5]))
    half_w = float(np.interp(s, ks, [56.0, 62.0, 66.0, 68.0, 68.0]))
    al_mound = float(np.interp(s, ks, [1.0, 0.98, 0.88, 0.64, 0.0]))
    tear = float(np.clip(s, 0.0, 3.0))
    open_w = float(np.clip(s, 0.0, 1.0))

    dx = X - DCX
    bx = dx / half_w
    mound_profile = heave_h * np.exp(-bx * bx * 1.55)
    if open_w > 0.0:
        shoulder_l = 6.5 * open_w * np.exp(-((dx + 16.0 + tear * 5.0) / 13.0) ** 2)
        shoulder_r = 5.5 * open_w * np.exp(-((dx - 18.0 - tear * 5.0) / 14.0) ** 2)
        notch = open_w * (0.55 + 0.15 * tear) * np.exp(-(dx / (9.0 + tear * 4.0)) ** 2)
        mound_profile = mound_profile * (1.0 - notch) + shoulder_l + shoulder_r

    mound_top = DGY - mound_profile + (n0 - 0.5) * 6.5 + (n1 - 0.5) * 3.0
    bulge = ((Y >= mound_top) & (Y <= DGY + 3.5) & (np.abs(bx) < 1.25)).astype(np.float32)
    bulge *= np.clip((DGY + 3.5 - Y) / 2.5, 0, 1) * np.clip((1.25 - np.abs(bx)) / 0.25, 0, 1)

    crust = np.clip(1.0 - (Y - mound_top) / 4.2, 0.0, 1.0)
    shade = 46.0 + 34.0 * crust + 26.0 * (n0 - 0.5) + 12.0 * (n1 - 0.5)
    soil_col = np.stack([shade * 1.06, shade * 0.74, shade * 0.48], -1)
    bot_sh = np.clip((Y - (DGY - 1.5)) / 4.0, 0.0, 1.0)[..., None]
    soil_col = soil_col * (1.0 - bot_sh * 0.65) + np.array([16, 10, 6], np.float32) * (bot_sh * 0.65)
    paint(cv, bulge, soil_col, al_mound)

    # jagged dark fissures ripping through the heaved earth at the base
    im = Image.new('L', (DW * SS, DH * SS), 0)
    dr = ImageDraw.Draw(im)
    w_main = max(1, int(round((2.6 + tear * 1.3) * SS)))
    w_branch = max(1, int(round((1.8 + tear * 0.7) * SS)))
    cracks = [
        [((DCX - 3) * SS, (DGY - 12) * SS), ((DCX + 4) * SS, (DGY - 6) * SS),
         ((DCX - 2) * SS, (DGY - 1) * SS), ((DCX - 6) * SS, (DGY + 3) * SS)],
        [((DCX + 2) * SS, (DGY - 9) * SS), ((DCX - 10) * SS, (DGY - 5) * SS),
         ((DCX - 22 - tear * 4) * SS, (DGY - 6) * SS), ((DCX - 36 - tear * 6) * SS, (DGY + 2) * SS)],
        [((DCX + 3) * SS, (DGY - 8) * SS), ((DCX + 14 + tear * 2) * SS, (DGY - 4) * SS),
         ((DCX + 26 + tear * 5) * SS, (DGY - 5) * SS), ((DCX + 40 + tear * 6) * SS, (DGY + 2) * SS)],
        [((DCX - 12 - tear * 3) * SS, (DGY - 6) * SS), ((DCX - 18 - tear * 4) * SS, (DGY + 3) * SS)],
        [((DCX + 15 + tear * 3) * SS, (DGY - 5) * SS), ((DCX + 22 + tear * 4) * SS, (DGY + 3) * SS)],
    ]
    for ci, pts in enumerate(cracks):
        dr.line(pts, fill=255, width=w_main if ci == 0 else w_branch)
    if s > 0.25:
        g = (6.0 + tear * 5.0) * min(1.0, (s - 0.25) / 0.75)
        poly = [
            ((DCX - g * 1.1) * SS, (DGY + 3) * SS),
            ((DCX - g * 0.8) * SS, (DGY - 4) * SS),
            ((DCX - g * 0.35) * SS, (DGY - 9) * SS),
            ((DCX + g * 0.05) * SS, (DGY - 5) * SS),
            ((DCX + g * 0.45) * SS, (DGY - 8) * SS),
            ((DCX + g * 0.85) * SS, (DGY - 3) * SS),
            ((DCX + g * 1.05) * SS, (DGY + 3) * SS),
        ]
        dr.polygon(poly, fill=255)
    crack = np.asarray(im.filter(ImageFilter.GaussianBlur(SS * 0.3))).astype(np.float32) / 255.0
    crack *= np.clip((DGY + 3.5 - Y) / 2.0, 0.0, 1.0)
    al_crack = float(np.interp(s, ks, [0.96, 0.96, 0.96, 0.78, 0.0]))
    paint(cv, crack, (12, 8, 5), al_crack)


def _clod_position(sp, idx, s, g_acc=33.0):
    """compute (cx, cy, rad_eff, ang, alpha, visible) for a clod at continuous progress s in 0..7"""
    x0, y0, vx, vy, rad, kind, tone, ang0, spin, h1, h2, p1, p2, td, land_jit, rests = sp
    t_now = float(np.interp(s, [0, 1, 2, 3, 4, 5, 6, 7],
                            [0.0, 0.72, 1.54, 2.40, 3.30, 4.24, 5.20, 6.20]))

    # first 12 clods peek out from the bulge at s=0; remaining clods emerge smoothly as t_now > td
    if idx < 12:
        t = t_now + 0.12 * max(0.0, 1.0 - s)
        rad_eff = rad * float(np.interp(s, [0.0, 0.7], [0.72, 1.0]))
        emerge = 1.0
    else:
        t = t_now - td
        if t <= 0.0:
            return x0, y0, rad, ang0, 0.0, False
        rad_eff = rad
        emerge = min(1.0, t / 0.16)

    cx = x0 + vx * t
    cy = y0 + vy * t + 0.5 * g_acc * t * t
    y_land = DGY - rad_eff * 0.22 + land_jit

    if cy <= y_land:
        if cy < 4.0 or cx < 4.0 or cx > DW - 4.0:
            return cx, cy, rad_eff, ang0, 0.0, False
        al = float(np.interp(s, [0.0, 5.0, 6.0, 7.0], [0.98, 1.0, 0.90, 0.75])) * emerge
        return cx, cy, rad_eff, ang0 + spin * t, al, True

    # clod has fallen back to ground level: some settle along the ground line in the second half
    disc = vy * vy - 2.0 * g_acc * (y0 - y_land)
    t_hit = (-vy + np.sqrt(max(0.0, disc))) / g_acc
    x_land = x0 + vx * t_hit
    if rests and s >= 3.5 and 10.0 < x_land < DW - 10.0 and abs(x_land - DCX) > 28.0:
        dt_rest = max(0.0, t - t_hit)
        skid = np.sign(vx) * min(5.0, abs(vx) * 0.18 * (1.0 - np.exp(-dt_rest * 2.5)))
        cx_r = float(np.clip(x_land + skid, 8.0, DW - 8.0))
        al = float(np.interp(s, [3.5, 5.0, 6.0, 7.0], [1.0, 1.0, 0.88, 0.65]))
        return cx_r, y_land, rad_eff, ang0 + spin * t_hit, al, True
    if s <= 5.5 and cy <= DGY + 10.0 and 10.0 < cx < DW - 10.0:
        al = float(np.interp(cy, [y_land, DGY + 10.0], [0.85, 0.0]))
        return cx, cy, rad_eff, ang0 + spin * t, al, al > 0.02
    return cx, cy, rad_eff, ang0, 0.0, False


def eruption(u):
    """zc1d: 24 frames (u in 0.0..1.0), 260 x 200. Ground y=180, shaft center x=130."""
    s = float(np.clip(u, 0.0, 1.0)) * 7.0
    cv = canvas(DW, DH)
    X, Y = grid(DW, DH)

    # background clods (a few tucked behind the dust plume for 3D depth)
    for idx, sp in enumerate(_CLODS):
        if idx % 4 != 3:
            continue
        cx, cy, rad_eff, ang, al, vis = _clod_position(sp, idx, s)
        if vis:
            _paint_clod(cv, cx, cy, rad_eff, sp[5], sp[6], ang, sp[9], sp[10], sp[11], sp[12], al, idx)

    # dense, dark-core earth-brown billowing dust cloud (rolls outward along ground + rises)
    r_dust = np.random.default_rng(771)
    ks = [0, 1, 2, 3, 4, 5, 6, 7]
    up_spread_x = float(np.interp(s, ks, [0.34, 0.70, 0.98, 1.18, 1.36, 1.50, 1.62, 1.72]))
    up_rise_y =   float(np.interp(s, ks, [0.24, 0.76, 1.08, 1.20, 1.14, 1.02, 0.96, 0.94]))
    up_rad_mul =  float(np.interp(s, ks, [0.54, 0.88, 1.08, 1.20, 1.28, 1.34, 1.40, 1.46]))

    roll_x =      float(np.interp(s, ks, [0.32, 0.66, 0.96, 1.24, 1.52, 1.74, 1.88, 1.96]))
    roll_y =      float(np.interp(s, ks, [0.25, 0.64, 0.90, 0.98, 0.92, 0.82, 0.76, 0.72]))
    roll_rad =    float(np.interp(s, ks, [0.52, 0.84, 1.04, 1.16, 1.24, 1.30, 1.36, 1.42]))
    dust_op =     float(np.interp(s, ks, [0.62, 0.84, 0.91, 0.92, 0.84, 0.64, 0.38, 0.18]))

    density = np.zeros_like(X)
    # 1) rising central blast billows (fixed random layout across all frames)
    for k in range(24):
        ox = r_dust.normal(0.0, 26.0)
        oy = abs(r_dust.normal(24.0, 21.0)) + 5.0
        base_r = r_dust.uniform(14.0, 26.0)
        weight = r_dust.uniform(0.55, 0.95)
        px = DCX + ox * up_spread_x
        py = DGY - oy * up_rise_y
        rad = base_r * up_rad_mul
        d2 = ((X - px) ** 2 + (Y - py) ** 2) / (rad * rad)
        density += weight * np.exp(-d2 * 1.55)

    # 2) ground-hugging rolling billows pushing wide left & right along the bank
    for k in range(24):
        side = -1.0 if (k % 2 == 0) else 1.0
        ox = side * r_dust.uniform(16.0, 48.0)
        oy = r_dust.uniform(6.0, 25.0)
        base_r = r_dust.uniform(13.0, 23.0)
        weight = r_dust.uniform(0.50, 0.88)
        px = DCX + ox * roll_x
        py = DGY - oy * roll_y
        rad = base_r * roll_rad
        d2 = ((X - px) ** 2 + (Y - py) ** 2) / (rad * rad)
        density += weight * np.exp(-d2 * 1.50)

    # fixed-seed multi-scale noise (never changes seed across frames -> zero flicker)
    n_big = noise(DW * SS, DH * SS, 13 * SS, 510)
    n_mid = noise(DW * SS, DH * SS, 6 * SS, 540)
    n_sm = noise(DW * SS, DH * SS, 3 * SS, 570)
    billow = 0.56 + 0.28 * n_big + 0.12 * n_mid + 0.04 * n_sm

    cloud_core = 1.0 - np.exp(-density * 1.55)
    cloud = np.clip((cloud_core * billow - 0.055) / 0.72, 0.0, 1.0)
    above = np.clip((DGY + 1.5 - Y) / 4.0, 0.0, 1.0)
    side_clip = np.clip((X - 3.0) / 14.0, 0.0, 1.0) * np.clip((DW - 3.0 - X) / 14.0, 0.0, 1.0)
    top_clip = np.clip((Y - 3.0) / 10.0, 0.0, 1.0)
    dust_m = cloud * above * side_clip * top_clip

    gy_c = np.gradient(cloud_core, axis=0) * 11.0
    height_f = np.clip((DGY - Y) / 85.0, 0.0, 1.0)
    top_lit = np.clip(0.20 + 0.38 * np.clip(gy_c, -0.3, 1.0) + 0.30 * height_f
                      + 0.30 * (n_big - 0.45) + 0.16 * (n_mid - 0.5), 0.0, 1.0)
    core_dark = np.clip((density - 1.1) / 2.2, 0.0, 1.0) * (1.0 - height_f * 0.65)

    d_core = np.array([84, 62, 42], np.float32)
    d_body = np.array([110, 85, 60], np.float32)
    d_top = np.array([170, 145, 115], np.float32)

    d_col = d_body * (1.0 - top_lit[..., None]) + d_top * top_lit[..., None]
    d_col = d_col * (1.0 - (core_dark * 0.55)[..., None]) + d_core * (core_dark * 0.55)[..., None]
    paint(cv, dust_m, d_col, dust_op)

    # dark jagged split & heaving dark soil right along the ground base
    _draw_ground_heave(cv, X, Y, s)

    # foreground chunky clods & rocks
    for idx, sp in enumerate(_CLODS):
        if idx % 4 == 3:
            continue
        cx, cy, rad_eff, ang, al, vis = _clod_position(sp, idx, s)
        if vis:
            _paint_clod(cv, cx, cy, rad_eff, sp[5], sp[6], ang, sp[9], sp[10], sp[11], sp[12], al, idx)

    return done(cv)


# ---- 2. zc1s: THE SHAFT (26 frames, 150 x 272)
# shaft edges x 13-137 (124 wide), ground line y 8
SW, SH, SX0, SX1, GY = 150, 172, 13, 137, 8
# the shaft itself reaches 100 px further, through the earth between C2's map
# and Old Albia, now 100 px lower (owner, 2026-12-08: C1Layer::TOP 2500)
SHH = SH + 100


def _crack_paths():
    """build the 7 fixed-seed full crack polylines once so growth is continuous and flicker-free"""
    r = np.random.default_rng(31)
    paths = []
    for _ in range(7):
        x, y = 75.0 + r.uniform(-6, 6), GY + r.uniform(0, 4)
        ang = r.uniform(0.3, 2.85)
        pts = [(x, y)]
        for _ in range(11):
            ang += r.uniform(-0.6, 0.6)
            ang = float(np.clip(ang, 0.2, 2.94))
            x += float(np.cos(ang)) * 7.0
            y += abs(float(np.sin(ang))) * 6.0
            pts.append((x, y))
        paths.append(pts)
    return paths


_CRACK_PATHS = _crack_paths()


def _crack_mask(progress):
    """jagged cracks smoothly spreading from middle of bank (progress in 0.0..1.0)"""
    reach = float(np.interp(progress, [0.0, 1.0 / 3.0, 2.0 / 3.0, 1.0], [0.0, 0.35, 0.65, 1.0]))
    im = Image.new('L', (SW * SS, SHH * SS), 0)
    d = ImageDraw.Draw(im)
    width = max(1, int(round((1.2 + progress * 3.0 * 0.7) * SS)))
    f_steps = reach * 10.0 + 1.0
    n_whole = int(f_steps)
    frac = f_steps - n_whole
    for pts in _CRACK_PATHS:
        sub = [(p[0] * SS, p[1] * SS) for p in pts[:min(n_whole + 1, len(pts))]]
        if frac > 1e-3 and n_whole + 1 < len(pts):
            p0, p1 = pts[n_whole], pts[n_whole + 1]
            sub.append(((p0[0] + (p1[0] - p0[0]) * frac) * SS,
                        (p0[1] + (p1[1] - p0[1]) * frac) * SS))
        if len(sub) >= 2:
            d.line(sub, fill=255, width=width)
    return np.asarray(im.filter(ImageFilter.GaussianBlur(SS * 0.6))).astype(np.float32) / 255.0


_SHAFT_INTERIOR_CACHE = None


def _paint_shaft_stone(col_buf, sh_buf, cx, cy, rx, ry, ang, base_col, wall_lit, sky_u, seed):
    """Paint a small embedded stone with a lit top-left edge, dark socket underneath,
    and faint cool blue catch on its underside near the bottom of the shaft."""
    H4, W4 = col_buf.shape[:2]
    rmax = max(rx, ry) * 1.45 + 3.0
    pad = int(np.ceil(rmax * SS))
    x0 = max(0, int(np.floor(cx * SS)) - pad)
    x1 = min(W4, int(np.ceil(cx * SS)) + pad)
    y0 = max(0, int(np.floor(cy * SS)) - pad)
    y1 = min(H4, int(np.ceil(cy * SS)) + pad)
    if x1 <= x0 or y1 <= y0:
        return

    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs / SS - cx
    dy = ys / SS - cy
    ca, sa = float(np.cos(ang)), float(np.sin(ang))
    lx = dx * ca + dy * sa
    ly = -dx * sa + dy * ca

    # slightly angular organic pebble shape
    r_ell = np.hypot(lx / max(rx, 0.5), ly / max(ry, 0.5))
    th = np.arctan2(ly, lx)
    r_mod = 1.0 + 0.14 * np.cos(2.0 * th + seed * 1.7) + 0.09 * np.cos(3.0 * th + seed * 2.9)
    rr = r_ell / r_mod

    # recessed dark shadow socket just below and slightly right of the stone
    sdx = (dx - 0.55) / max(rx * 1.15, 0.8)
    sdy = (dy - 1.15) / max(ry * 1.05, 0.8)
    s_mask = np.clip(1.0 - np.hypot(sdx, sdy) * 0.85, 0.0, 1.0) ** 1.4
    sh_buf[y0:y1, x0:x1] = np.maximum(sh_buf[y0:y1, x0:x1], s_mask * 0.62)

    mask = np.clip((1.0 - rr + 0.14) / 0.28, 0.0, 1.0)
    if not np.any(mask > 0):
        return

    nx = np.clip(dx / max(rx, 0.5), -1.0, 1.0)
    ny = np.clip(dy / max(ry, 0.5), -1.0, 1.0)
    nz = np.sqrt(np.maximum(0.0, 1.0 - np.minimum(1.0, rr * rr)))
    ndotl = -0.45 * nx - 0.74 * ny + 0.50 * nz
    lit = np.clip(0.46 + 0.54 * ndotl, 0.14, 1.18) * wall_lit

    scol = base_col[None, None, :] * lit[..., None]
    # crisp lit upper-left rim and deep shadowed underside
    edge = np.clip((rr - 0.45) / 0.55, 0.0, 1.0)
    top_hi = edge * np.clip(-0.40 * nx - 0.90 * ny, 0.0, 1.0) * np.clip(wall_lit, 0.35, 1.15)
    bot_sh = edge * np.clip(0.30 * nx + 0.92 * ny, 0.0, 1.0)
    hi_col = np.minimum(255.0, base_col * 1.65 + np.array([22, 16, 10], np.float32))
    sh_col = np.array([10, 7, 5], np.float32)
    scol = scol * (1.0 - (top_hi * 0.58)[..., None]) + hi_col * (top_hi * 0.58)[..., None]
    scol = scol * (1.0 - (bot_sh * 0.72)[..., None]) + sh_col * (bot_sh * 0.72)[..., None]

    # faint cool blue sky rim light on the underside of stones near the bottom
    if sky_u > 0.01:
        sky_rim = edge * np.clip(ny - 0.15, 0.0, 1.0) * sky_u * 0.45
        scol = scol * (1.0 - sky_rim[..., None]) + np.array([72, 108, 184], np.float32) * sky_rim[..., None]

    m = mask[..., None]
    col_buf[y0:y1, x0:x1] = col_buf[y0:y1, x0:x1] * (1.0 - m) + scol * m


def _paint_shaft_root(col_buf, pts, r0, r1, col_hi, col_sh, sky_u_map):
    """Draw a thin organic root tendril along pts with a soft drop shadow behind it."""
    pts = np.asarray(pts, np.float32)
    if len(pts) < 2:
        return
    segs = pts[1:] - pts[:-1]
    seg_lens = np.hypot(segs[:, 0], segs[:, 1])
    if not np.any(seg_lens > 1e-4):
        return
    cum_s = np.concatenate([[0.0], np.cumsum(seg_lens)])
    tot = float(cum_s[-1])

    H4, W4 = col_buf.shape[:2]
    pad = int(np.ceil((max(r0, r1) + 4.0) * SS))
    bx0 = max(0, int(np.floor(np.min(pts[:, 0]) * SS)) - pad)
    bx1 = min(W4, int(np.ceil(np.max(pts[:, 0]) * SS)) + pad)
    by0 = max(0, int(np.floor(np.min(pts[:, 1]) * SS)) - pad)
    by1 = min(H4, int(np.ceil(np.max(pts[:, 1]) * SS)) + pad)
    if bx1 <= bx0 or by1 <= by0:
        return

    bh, bw = by1 - by0, bx1 - bx0
    best_d2 = np.full((bh, bw), 1e9, np.float32)
    best_s = np.zeros((bh, bw), np.float32)
    best_rx = np.zeros((bh, bw), np.float32)
    best_ry = np.zeros((bh, bw), np.float32)
    best_d2_sh = np.full((bh, bw), 1e9, np.float32)

    for i in range(len(pts) - 1):
        sl = float(seg_lens[i])
        if sl <= 1e-4:
            continue
        x0, y0 = float(pts[i, 0]), float(pts[i, 1])
        x1, y1 = float(pts[i + 1, 0]), float(pts[i + 1, 1])
        sx0 = max(bx0, int(np.floor(min(x0, x1) * SS)) - pad)
        sx1 = min(bx1, int(np.ceil(max(x0, x1) * SS)) + pad)
        sy0 = max(by0, int(np.floor(min(y0, y1) * SS)) - pad)
        sy1 = min(by1, int(np.ceil(max(y0, y1) * SS)) + pad)
        if sx1 <= sx0 or sy1 <= sy0:
            continue
        ys, xs = np.mgrid[sy0:sy1, sx0:sx1].astype(np.float32)
        xs /= SS
        ys /= SS
        dx, dy = x1 - x0, y1 - y0
        inv_l2 = 1.0 / (sl * sl)

        # main root distance
        proj = np.clip(((xs - x0) * dx + (ys - y0) * dy) * inv_l2, 0.0, 1.0)
        rx = xs - (x0 + proj * dx)
        ry = ys - (y0 + proj * dy)
        d2 = rx * rx + ry * ry
        sl_y = slice(sy0 - by0, sy1 - by0)
        sl_x = slice(sx0 - bx0, sx1 - bx0)
        better = d2 < best_d2[sl_y, sl_x]
        if np.any(better):
            best_d2[sl_y, sl_x] = np.where(better, d2, best_d2[sl_y, sl_x])
            best_s[sl_y, sl_x] = np.where(better, float(cum_s[i]) + proj * sl, best_s[sl_y, sl_x])
            best_rx[sl_y, sl_x] = np.where(better, rx, best_rx[sl_y, sl_x])
            best_ry[sl_y, sl_x] = np.where(better, ry, best_ry[sl_y, sl_x])

        # soft drop shadow shifted slightly down-right behind the root
        xs_s, ys_s = xs - 1.1, ys - 1.4
        proj_s = np.clip(((xs_s - x0) * dx + (ys_s - y0) * dy) * inv_l2, 0.0, 1.0)
        d2_s = (xs_s - (x0 + proj_s * dx)) ** 2 + (ys_s - (y0 + proj_s * dy)) ** 2
        best_d2_sh[sl_y, sl_x] = np.minimum(best_d2_sh[sl_y, sl_x], d2_s)

    u = np.clip(best_s / max(tot, 1e-4), 0.0, 1.0)
    r_here = r0 * (1.0 - u) + r1 * u
    dist = np.sqrt(best_d2)
    dist_sh = np.sqrt(best_d2_sh)

    # soft drop shadow onto the wall behind the root
    sh_m = np.clip((r_here + 1.2 - dist_sh) / 1.8, 0.0, 1.0) * 0.45
    sub = col_buf[by0:by1, bx0:bx1]
    sub *= (1.0 - sh_m[..., None])

    aa = 0.42
    mask = np.clip((r_here - dist + aa * 0.5) / aa, 0.0, 1.0)
    if not np.any(mask > 0):
        return
    nx = np.clip(best_rx / np.maximum(r_here, 0.35), -1.0, 1.0)
    ny = np.clip(best_ry / np.maximum(r_here, 0.35), -1.0, 1.0)
    lit = np.clip(0.54 - 0.36 * nx - 0.38 * ny, 0.15, 1.0)
    rcol = col_sh * (1.0 - lit[..., None]) + col_hi * lit[..., None]

    # faint cool sky-blue touch on lower hanging roots
    sky_sub = sky_u_map[by0:by1, bx0:bx1]
    sky_w = (sky_sub * np.clip(ny + 0.3, 0.0, 1.0) * 0.28)[..., None]
    rcol = rcol * (1.0 - sky_w) + np.array([76, 108, 176], np.float32) * sky_w

    m = mask[..., None]
    col_buf[by0:by1, bx0:bx1] = sub * (1.0 - m) + rcol * m


def _build_shaft_interior():
    """Precompute the fixed world-space shaft interior (150*SS x 272*SS RGB) once so
    walls, strata, stones, and roots stay strictly locked as the hole opens (zero flicker).
    """
    global _SHAFT_INTERIOR_CACHE
    if _SHAFT_INTERIOR_CACHE is not None:
        return _SHAFT_INTERIOR_CACHE

    X, Y = grid(SW, SHH)
    H4, W4 = X.shape

    # final full-open jagged edges (matching open_p=1.0 in shaft())
    n_el = noise(1, SHH * SS, 6 * SS, 11)[:, 0] - 0.5
    n_er = noise(1, SHH * SS, 6 * SS, 12)[:, 0] - 0.5
    edge_l_full = SX0 + n_el * 6.0
    edge_r_full = SX1 + n_er * 6.0

    # irregular inner side-wall widths (8-14 px wide, slightly undulating)
    w_var_l = noise(1, SHH * SS, 11 * SS, 311)[:, 0]
    w_var_r = noise(1, SHH * SS, 11 * SS, 312)[:, 0]
    w_fine_l = noise(1, SHH * SS, 4 * SS, 313)[:, 0]
    w_fine_r = noise(1, SHH * SS, 4 * SS, 314)[:, 0]
    wall_w_l = 9.0 + w_var_l * 4.6 + (w_fine_l - 0.5) * 2.2  # ~8.5-14.2 px
    wall_w_r = 9.0 + w_var_r * 4.6 + (w_fine_r - 0.5) * 2.2

    wall_l_in = edge_l_full + wall_w_l
    wall_r_in = edge_r_full - wall_w_r

    # normalized position across each side wall (0 at outer cut rim, 1 at inner back corner)
    u_left = np.clip((X - edge_l_full[:, None]) / np.maximum(wall_w_l[:, None], 1.0), 0.0, 1.0)
    u_right = np.clip((edge_r_full[:, None] - X) / np.maximum(wall_w_r[:, None], 1.0), 0.0, 1.0)
    in_left_wall = np.clip((wall_l_in[:, None] - X + 1.2) / 2.4, 0.0, 1.0)
    in_right_wall = np.clip((X - wall_r_in[:, None] + 1.2) / 2.4, 0.0, 1.0)
    in_back = np.clip(1.0 - in_left_wall - in_right_wall, 0.0, 1.0)

    # gentle perspective drop of strata from outer cut rim back into the recessed back wall
    depth_in = np.where(in_left_wall > 0.5, u_left, np.where(in_right_wall > 0.5, u_right, 1.0))
    n_warp = noise(W4, H4, 16 * SS, 321)
    n_warp2 = noise(W4, H4, 6 * SS, 322)
    y_strata = Y + depth_in * 3.8 + (n_warp - 0.5) * 8.5 + (n_warp2 - 0.5) * 3.2

    # multi-scale soil texture & relief heightmap (matching the bank's dark chunky warm earth)
    n_clump = noise(W4, H4, 7 * SS, 331)
    n_med = noise(W4, H4, 3 * SS, 332)
    n_fine = noise(W4, H4, max(2, int(1.6 * SS)), 333)
    # horizontal bedding micro-striations
    n_bed = noise(W4, H4, 2 * SS, 334)
    bed_wave = 0.5 + 0.5 * np.sin(y_strata * 0.42 + (n_warp - 0.5) * 3.0)

    # define geological strata along y_strata (topsoil -> dark loam -> red-brown clay ->
    # dark seam -> gravelly band -> deep earth -> lower rocky layer)
    y_stops = np.array([8.0, 24.0, 56.0, 74.0, 102.0, 120.0, 140.0, 178.0, 198.0, 232.0, 272.0], np.float32)
    # warm earth colors matching the swamp bank's rich dark brown/clay earth (never gray)
    s_rgb = np.array([
        [68, 46, 26],   # y=8   topsoil crust
        [52, 35, 19],   # y=24  dark rooty humus
        [58, 39, 22],   # y=56  upper loam
        [76, 42, 22],   # y=74  reddish-brown clay layer starts
        [72, 38, 21],   # y=102 reddish-brown clay layer ends
        [44, 29, 17],   # y=120 dark organic seam
        [70, 52, 31],   # y=140 gravelly sandy-ochre band starts
        [66, 48, 29],   # y=178 gravelly band ends
        [50, 34, 20],   # y=198 deep compacted earth
        [54, 36, 23],   # y=232 lower clay-rock seam
        [46, 33, 24],   # y=272 rock ceiling base
    ], np.float32)
    base_col = np.stack([
        np.interp(y_strata, y_stops, s_rgb[:, 0]),
        np.interp(y_strata, y_stops, s_rgb[:, 1]),
        np.interp(y_strata, y_stops, s_rgb[:, 2]),
    ], -1).astype(np.float32)

    # extra fine speckled gravel texture in the gravelly stratum (y ~ 134..184)
    gravel_zone = (np.clip((y_strata - 130.0) / 10.0, 0.0, 1.0)
                   * np.clip((186.0 - y_strata) / 10.0, 0.0, 1.0))
    gravel_grain = (n_fine - 0.5) * gravel_zone * 26.0
    base_col += np.stack([gravel_grain * 1.05, gravel_grain * 0.85, gravel_grain * 0.65], -1)

    # build 3D soil relief heightmap for real cut-earth ledges and clods (not flat noise)
    h_map = (0.48 * n_clump + 0.32 * n_med + 0.14 * n_fine
             + 0.16 * bed_wave + 0.12 * gravel_zone * n_fine)
    # horizontal stratum shelf steps between layers
    for sy in (26.0, 66.0, 108.0, 136.0, 182.0, 224.0):
        h_map += 0.11 * np.tanh((y_strata - sy) / 2.6)
    gy_h, gx_h = np.gradient(h_map)
    # normalize gradients to 1x pixel scale
    gx_h *= SS * 1.65
    gy_h *= SS * 1.65

    # upper-left directional bump shading on soil clods and horizontal stratum ledges
    bump_lit = np.clip(-0.48 * gx_h - 0.82 * gy_h, -0.50, 0.62)
    # deep earthy crevices in low heightmap hollows (gives bank-like richness)
    crevice = np.clip((0.36 - (0.6 * n_clump + 0.4 * n_med)) / 0.28, 0.0, 1.0)

    # vertical light attenuation: shaft gets darker going down from the bank opening
    top_daylight = np.clip(1.08 - 0.50 * np.clip((Y - GY) / 192.0, 0.0, 1.0) ** 0.85, 0.54, 1.08)

    # 3D wall plane shading:
    # - Left inner side wall: faces upper-left light -> warmer and lighter, sloping gently darker into corner
    # - Right inner side wall: in shadow, but clearly turned inward with a subtle bevel from outer rim to corner
    # - Back wall: recedes deeper -> darker and slightly cooler than the left side wall
    left_shade = (1.34 - 0.44 * (u_left ** 1.15)) * (0.74 + 0.32 * top_daylight)
    right_shade = (0.72 - 0.32 * (u_right ** 1.10)) * (0.72 + 0.30 * top_daylight)
    back_shade = 0.66 * top_daylight

    wall_mul = in_left_wall * left_shade + in_right_wall * right_shade + in_back * back_shade

    # crisp lit bevel right along the outer cut edge of the left wall
    left_rim = np.exp(-((X - edge_l_full[:, None] - 1.2) / 2.2) ** 2) * in_left_wall
    wall_mul += left_rim * 0.22 * top_daylight

    # soft ambient occlusion creases where the back wall meets both side walls
    ao_left = np.exp(-((X - wall_l_in[:, None]) / 6.5) ** 2) * 0.42
    ao_right = np.exp(-((X - wall_r_in[:, None]) / 7.5) ** 2) * 0.48
    # overhang shadow directly under the bank's top lip (y=8..32) on the recessed back wall
    ao_top = np.exp(-np.maximum(0.0, Y - (GY + 2.0)) / 14.0) * (0.46 * in_back + 0.16 * (1.0 - in_back))
    ao = np.clip(1.0 - ao_left - ao_right - ao_top, 0.34, 1.0)

    # combine base earth color, relief lighting, wall face shading, AO, and crevices
    col = base_col * (wall_mul * ao)[..., None]
    col *= np.clip(1.0 + bump_lit * (0.72 + 0.32 * in_left_wall) - crevice * 0.38, 0.32, 1.62)[..., None]

    # warm tint on the sunlit left wall, slight cool recession on the back wall
    left_warm = np.array([1.08, 1.00, 0.88], np.float32)
    back_cool = np.array([0.93, 0.96, 1.05], np.float32)
    right_tone = np.array([0.97, 0.95, 0.97], np.float32)
    tint = (in_left_wall[..., None] * left_warm
            + in_back[..., None] * back_cool
            + in_right_wall[..., None] * right_tone)
    col *= tint

    # subtle cool blue under-light from Old Albia's sky in the last ~60 px above the fade (y ~ 198..264)
    sky_u = np.clip((Y - 196.0) / 62.0, 0.0, 1.0) ** 1.65
    # catches downward-facing stratum ledges (gy_h > 0) and the inner side-wall edges
    down_ledge = np.clip(gy_h * 1.40, 0.0, 1.0)
    wall_edge_rim = (0.75 * np.exp(-((X - wall_l_in[:, None]) / 4.5) ** 2)
                     + 0.75 * np.exp(-((X - wall_r_in[:, None]) / 4.5) ** 2)
                     + 0.65 * np.exp(-((X - edge_l_full[:, None] - 1.5) / 3.0) ** 2)
                     + 0.70 * np.exp(-((edge_r_full[:, None] - X - 1.5) / 3.0) ** 2))
    wall_edge_rim = np.clip(wall_edge_rim, 0.0, 1.0)
    sky_blue = np.array([64, 96, 158], np.float32)
    # keep it subtle: delicate rim catch on wall edges and stratum undersides
    sky_w = np.clip(sky_u * (0.035 * in_back + 0.13 * down_ledge + 0.095 * wall_edge_rim), 0.0, 0.18)
    col = col * (1.0 - sky_w[..., None]) + sky_blue * sky_w[..., None]

    # ---- embedded stones (fixed deterministic layout, lit top edge + shadow under)
    rng_st = np.random.default_rng(341)
    stone_sh = np.zeros((H4, W4), np.float32)
    stone_specs = []
    # 22 stones concentrated in the gravelly stratum (y=134..186) + 28 scattered across walls/strata
    for k in range(50):
        if k < 22:
            sy = float(rng_st.uniform(133.0, 186.0))
            sx = float(rng_st.uniform(14.0, 136.0))
            rad = float(rng_st.uniform(1.6, 3.2))
        else:
            sy = float(rng_st.uniform(22.0, 248.0))
            if k % 3 == 0:
                sx = float(rng_st.uniform(13.5, 25.5))  # left side wall
            elif k % 3 == 1:
                sx = float(rng_st.uniform(124.5, 136.5))  # right side wall
            else:
                sx = float(rng_st.uniform(28.0, 122.0))  # back wall
            rad = float(rng_st.uniform(1.8, 3.8))
        aspect = float(rng_st.uniform(1.20, 1.65))
        ang = float(rng_st.uniform(-0.35, 0.35))
        kind = k % 3
        if kind == 0:
            scol = np.array([96, 84, 66], np.float32) * float(rng_st.uniform(0.84, 1.15))
        elif kind == 1:
            scol = np.array([102, 70, 48], np.float32) * float(rng_st.uniform(0.84, 1.15))
        else:
            scol = np.array([78, 72, 64], np.float32) * float(rng_st.uniform(0.84, 1.15))
        stone_specs.append((sx, sy, rad * aspect, rad, ang, scol, k))

    # first pass: collect stone shadows, then darken soil behind stones, then paint stones
    # compute per-stone local lighting from its wall position and depth
    col_stones = col.copy()
    for sx, sy, rx, ry, ang, scol, k in stone_specs:
        iy = int(np.clip(round(sy * SS), 0, H4 - 1))
        ix = int(np.clip(round(sx * SS), 0, W4 - 1))
        w_lit = float(wall_mul[iy, ix] * ao[iy, ix])
        su = float(sky_u[iy, ix])
        _paint_shaft_stone(col_stones, stone_sh, sx, sy, rx, ry, ang, scol, w_lit, su, k)
    # apply stone socket shadows to soil (re-paint stones cleanly over shadows)
    col *= (1.0 - stone_sh[..., None])
    dummy_sh = np.zeros((H4, W4), np.float32)
    for sx, sy, rx, ry, ang, scol, k in stone_specs:
        iy = int(np.clip(round(sy * SS), 0, H4 - 1))
        ix = int(np.clip(round(sx * SS), 0, W4 - 1))
        w_lit = float(wall_mul[iy, ix] * ao[iy, ix])
        su = float(sky_u[iy, ix])
        _paint_shaft_stone(col, dummy_sh, sx, sy, rx, ry, ang, scol, w_lit, su, k)

    # ---- thin root tendrils hanging from the side walls + a few crossing the back wall
    rng_rt = np.random.default_rng(367)
    # 16 side-wall hanging roots (8 left, 8 right)
    for k in range(16):
        side = -1 if k < 8 else 1
        y_start = float(rng_rt.uniform(16.0, 215.0))
        iy = int(np.clip(round(y_start * SS), 0, H4 - 1))
        x_start = float(edge_l_full[iy] - 1.0) if side == -1 else float(edge_r_full[iy] + 1.0)
        n_seg = int(rng_rt.integers(5, 9))
        pts = [(x_start, y_start)]
        x, y = x_start, y_start
        ang = float(rng_rt.uniform(0.35, 1.15)) if side == -1 else float(np.pi - rng_rt.uniform(0.35, 1.15))
        step = float(rng_rt.uniform(2.8, 4.6))
        for _ in range(n_seg):
            # curve gently downward under gravity
            ang += (np.pi * 0.5 - ang) * 0.24 + float(rng_rt.uniform(-0.32, 0.32))
            x += float(np.cos(ang)) * step
            y += abs(float(np.sin(ang))) * step
            pts.append((x, y))
        depth_f = float(np.clip(1.0 - (y_start - GY) / 260.0, 0.45, 1.0))
        if side == -1:
            c_hi = np.array([98, 70, 42], np.float32) * depth_f
            c_sh = np.array([34, 22, 13], np.float32) * depth_f
        else:
            c_hi = np.array([62, 43, 26], np.float32) * depth_f
            c_sh = np.array([22, 14, 9], np.float32) * depth_f
        r_base = float(rng_rt.uniform(1.05, 1.55))
        _paint_shaft_root(col, pts, r_base, 0.42, c_hi, c_sh, sky_u)
        # occasional tiny fork off the hanging root
        if k % 2 == 0 and len(pts) >= 4:
            fx, fy = pts[2]
            fpts = [(fx, fy)]
            fang = ang + (0.45 if side == -1 else -0.45)
            for _ in range(3):
                fang += float(rng_rt.uniform(-0.25, 0.25))
                fx += float(np.cos(fang)) * 3.0
                fy += abs(float(np.sin(fang))) * 3.0
                fpts.append((fx, fy))
            _paint_shaft_root(col, fpts, r_base * 0.58, 0.34, c_hi * 0.92, c_sh, sky_u)

    # 4 thin root tendrils creeping across the recessed back wall
    back_root_ys = (36.0, 88.0, 152.0, 212.0)
    for k, by0 in enumerate(back_root_ys):
        from_left = (k % 2 == 0)
        x = float(SX0 + 4.0) if from_left else float(SX1 - 4.0)
        y = by0 + float(rng_rt.uniform(-6.0, 6.0))
        pts = [(x, y)]
        span = float(rng_rt.uniform(42.0, 78.0))
        n_steps = 12
        dx_step = (span / n_steps) * (1.0 if from_left else -1.0)
        for _ in range(n_steps):
            x += dx_step
            y += float(rng_rt.uniform(-1.8, 3.8))
            pts.append((x, y))
        depth_f = float(np.clip(0.92 - (by0 - GY) / 280.0, 0.42, 0.92))
        c_hi = np.array([68, 48, 30], np.float32) * depth_f
        c_sh = np.array([20, 14, 9], np.float32) * depth_f
        _paint_shaft_root(col, pts, 0.95, 0.38, c_hi, c_sh, sky_u)

    # warm crumbly sunlit lip right along the top cut edge (y=8)
    lip = np.clip(1.0 - np.abs(Y - GY) / 3.0, 0.0, 1.0)
    lip_col = np.array([82, 56, 33], np.float32) * (0.78 + 0.36 * n_med)[..., None]
    col = col * (1.0 - (lip * 0.65)[..., None]) + lip_col * (lip * 0.65)[..., None]

    # precompute soft shadow mask cast by the three braces onto the recessed back wall
    # (drops ~7.5 px below each brace across the back wall, angling up to meet the pole at side walls)
    brace_sh = np.zeros((H4, W4), np.float32)
    drop_y = 2.6 + 5.2 * depth_in  # meets pole near side walls, drops ~7.8 px on recessed back wall
    shift_x = 3.0 * depth_in       # shifted slightly right from upper-left light
    for by in BRACE_YS:
        dy_b = Y - (by + drop_y)
        # soft horizontal shadow band across the back wall + subtle socket shadow at walls
        band_y = np.exp(-((dy_b) / (BRACE_R * 1.15)) ** 2)
        in_span = (np.clip((X - (edge_l_full[:, None] + shift_x - 3.0)) / 5.0, 0.0, 1.0)
                   * np.clip(((edge_r_full[:, None] + 2.0) - X) / 4.0, 0.0, 1.0))
        # strongest on the recessed back wall, softer on the side walls
        w_back = 0.58 * in_back + 0.30 * in_right_wall + 0.24 * in_left_wall
        brace_sh = np.maximum(brace_sh, band_y * in_span * w_back)
        # small darker contact shadow directly under where the brace embeds in each side wall
        sock_l = np.exp(-(((X - (edge_l_full[:, None] + 4.0)) / 5.5) ** 2 + ((Y - (by + 3.2)) / 3.6) ** 2))
        sock_r = np.exp(-(((X - (edge_r_full[:, None] - 3.5)) / 5.5) ** 2 + ((Y - (by + 3.2)) / 3.6) ** 2))
        brace_sh = np.maximum(brace_sh, (sock_l + sock_r) * 0.38)

    _SHAFT_INTERIOR_CACHE = (np.clip(col, 0.0, 255.0), brace_sh)
    return _SHAFT_INTERIOR_CACHE


def shaft(crack_p=0.0, open_p=0.0):
    """zc1s: 150 x 272.
    crack_p in (0..1] draws spreading cracks; open_p in (0..1] opens the dark earth hole.
    """
    cv = canvas(SW, SHH)
    if crack_p <= 0.0 and open_p <= 0.0:
        return done(cv)
    X, Y = grid(SW, SHH)
    n = noise(SW * SS, SHH * SS, 10 * SS, 7)
    if open_p <= 0.0:
        m = _crack_mask(crack_p)
        paint(cv, m, (18, 12, 8))
        paint(cv, m * 0.5 * (n > 0.5), (40, 28, 18), 0.6)
        return done(cv)

    # continuous hole opening from the cracks' middle to full shaft width (open_p in 0..1)
    mid = (SX0 + SX1) / 2.0
    full_half = (SX1 - SX0) / 2.0
    open_frac = float(np.interp(open_p, [0.0, 0.25, 0.50, 0.75, 1.0], [0.14, 0.36, 0.60, 0.82, 1.0]))
    half_w = full_half * open_frac

    n_el = noise(1, SHH * SS, 6 * SS, 11)[:, 0] - 0.5
    n_er = noise(1, SHH * SS, 6 * SS, 12)[:, 0] - 0.5
    jag = 6.0 + 4.0 * (1.0 - open_frac)
    taper_y = 1.0 - (1.0 - open_frac) * 0.30 * np.clip((Y[:, 0] - GY) / 145.0, 0.0, 1.0)
    edge_l = (mid - half_w * taper_y) + n_el * jag
    edge_r = (mid + half_w * taper_y) + n_er * jag
    inside = ((X >= edge_l[:, None]) & (X <= edge_r[:, None]) & (Y >= GY - 1)).astype(np.float32)

    # cracks appear ONLY outside the opening hole and fade out as it reaches full width
    if open_p < 1.0:
        cm = _crack_mask(1.0) * (1.0 - inside)
        c_fade = float(np.clip(1.0 - open_p * 1.05, 0.0, 1.0))
        paint(cv, cm, (18, 12, 8), c_fade)
        paint(cv, cm * 0.5 * (n > 0.5), (40, 28, 18), 0.6 * c_fade)

    # reveal the fixed world-space shaft interior (zero flicker while opening)
    interior, brace_sh = _build_shaft_interior()
    col = interior.copy()

    # while the hole is still widening, darken the moving tear rim slightly so it reads as an opening split
    if open_p < 1.0:
        rim_dist = np.minimum(np.maximum(0.0, X - edge_l[:, None]),
                              np.maximum(0.0, edge_r[:, None] - X))
        tear_sh = np.exp(-rim_dist / 3.8) * (1.0 - open_p) * 0.45
        col *= (1.0 - tear_sh[..., None])

    # soft shadows cast by the three braces onto the back wall, fading in over the last few frames
    brace_sh_a = float(np.clip((open_p - 0.78) / 0.22, 0.0, 1.0))
    if brace_sh_a > 0.0:
        col *= (1.0 - (brace_sh * brace_sh_a)[..., None])

    paint(cv, inside, col)

    # bottom fades out cleanly from y=258 through the rock ceiling rim
    fade = np.clip((Y - (SHH - 14)) / 12.0, 0.0, 1.0)
    cv[..., 3] *= 1.0 - fade
    return done(cv)


# ---- 3. zc1b: THE SHAFT BRACES (24 frames, 150 x 272)
# Three horizontal bamboo braces at y=62, y=118, and y=174, x=9..141, growing out
# of both walls toward the middle (x=75) and meeting.
BRACE_X0, BRACE_X1, BRACE_MID = 9.0, 141.0, 75.0
BRACE_YS = (62.0, 118.0, 174.0)
BRACE_R = 4.4
_BRACE_LEN = BRACE_X1 - BRACE_X0
# irregular node positions per brace (avoiding the center lashing zone around s=66)
_BRACE_NODES = (
    _jitter_nodes([22.0, 44.0, 88.0, 110.0], 3.4, seed=410, min_s=14.0, max_s=_BRACE_LEN - 14.0),
    _jitter_nodes([22.0, 44.0, 88.0, 110.0], 3.4, seed=411, min_s=14.0, max_s=_BRACE_LEN - 14.0),
    _jitter_nodes([22.0, 44.0, 88.0, 110.0], 3.4, seed=412, min_s=14.0, max_s=_BRACE_LEN - 14.0),
)


def braces(u):
    """zc1b: 24 frames (u in 0.0..1.0), 150 x 272. Three bamboo braces growing from walls."""
    s = float(np.clip(u, 0.0, 1.0)) * 7.0  # continuous equivalent of old 0..7
    cv = canvas(SW, SHH)

    for idx, by in enumerate(BRACE_YS):
        full_nodes = _BRACE_NODES[idx]
        if s >= 5.2:
            # tips met: fuse seamlessly into full golden joined pole, lashing wraps on smoothly
            join_t = float(np.clip((s - 5.2) / 1.3, 0.0, 1.0))
            xs = np.linspace(BRACE_X0, BRACE_X1, 48, dtype=np.float32)
            ys = np.full_like(xs, by)
            pts = np.stack([xs, ys], -1)
            # residual green right at the center fades cleanly to 100% golden
            dist_mid = np.abs(xs - BRACE_MID)
            g_vals = np.clip(join_t + dist_mid / 12.0, 0.0, 1.0)
            bamboo_curve(cv, pts, BRACE_R, g_vals, node_s=full_nodes, seed=10 + idx,
                         grime_start=True, grime_end=True)
            lash_a = float(np.clip((s - 5.5) / 1.0, 0.0, 1.0))
            _paint_lashing(cv, BRACE_MID, by, BRACE_R, alpha=lash_a,
                           angle=0.0, width=9.6, n_turns=4, slant=0.20, seed=20 + idx)
            continue

        # continuous growth from left wall (x=9) and right wall (x=141) toward x=75
        reach = float(np.interp(s, [0, 1, 2, 3, 4, 5, 5.2], [11.0, 23.0, 36.0, 48.5, 59.0, 65.5, 66.0]))
        green_tip_len = float(np.interp(s, [0, 1, 2, 3, 4, 5.2], [13.0, 17.0, 18.0, 17.0, 14.0, 7.0]))
        taper_len = float(np.interp(s, [0, 4.0, 5.0, 5.2], [8.5, 8.5, 4.2, 2.0]))
        base_gold = float(np.clip(s / 0.85, 0.0, 1.0))

        for side in (-1, 1):
            n_pts = max(10, int(reach / 2.0))
            s_arr = np.linspace(0.0, reach, n_pts, dtype=np.float32)
            xs = BRACE_X0 + s_arr if side == -1 else BRACE_X1 - s_arr
            ys = np.full(n_pts, by, np.float32)
            pts = np.stack([xs, ys], -1)

            dist_from_tip = reach - s_arr
            g_vals = np.clip((dist_from_tip - green_tip_len * 0.45) / (green_tip_len * 0.85), 0.0, 1.0)
            g_vals *= base_gold
            if s > 4.2:
                g_vals = np.clip(g_vals + 0.35 * ((s - 4.2) / 1.0), 0.0, 1.0)

            if side == -1:
                side_nodes = [n for n in full_nodes if n < _BRACE_LEN * 0.5]
                ts0, ts_dir = 0.0, 1.0
            else:
                side_nodes = [_BRACE_LEN - n for n in full_nodes if n > _BRACE_LEN * 0.5]
                ts0, ts_dir = _BRACE_LEN, -1.0

            bamboo_curve(cv, pts, BRACE_R, g_vals, node_s=side_nodes,
                         taper_end=taper_len, seed=10 + idx,
                         tex_s0=ts0, tex_s_dir=ts_dir, grime_start=True)

    # soft embed fade right at the outer wall edges (x=9 and x=141)
    X, _ = grid(SW, SHH)
    embed = np.clip((X - (BRACE_X0 - 1.5)) / 3.0, 0, 1) * np.clip(((BRACE_X1 + 1.5) - X) / 3.0, 0, 1)
    cv[..., 3] *= embed
    return done(cv)


# ---- the hatch: 64 x 60; its hole x 18-58 at the walking line (y 52)
# KEPT EXACTLY AS IS.
HW, HH, HY = 64, 60, 52


def hatch(stage):
    """0 shut (flush with the ground), 1 half open, 2 open (leaning back, left), 3 the hole only"""
    cv = canvas(HW, HH)
    X, Y = grid(HW, HH)
    hole = ((X >= 18) & (X <= 58) & (Y >= HY - 1) & (Y <= HY + 4)).astype(np.float32)
    if stage > 0:
        paint(cv, hole, (16, 11, 7))
    if stage == 3:
        return done(cv)
    # the lid: weathered planks 40 wide, 5 thick, hinged at its left end (x 18)
    ang = [0.0, 0.85, 1.75][stage]
    L, T = 40, 5
    # hinged at (18, HY): u along the lid from the hinge, v across it (up
    # from its underside); shut it points right, open it leans back past upright
    u = (X - 18) * np.cos(ang) + (HY - Y) * np.sin(ang)
    v = -(X - 18) * np.sin(ang) + (HY - Y) * np.cos(ang)
    lid = ((u >= 0) & (u <= L) & (v >= 0) & (v <= T)).astype(np.float32)
    n = noise(HW * SS, HH * SS, 2 * SS, 3)
    plank = 0.85 + 0.15 * np.sin(u / L * 3.1 * 3) + 0.2 * (n - 0.5)
    wood = np.stack([96 * plank, 68 * plank, 40 * plank], -1)
    paint(cv, lid, wood)
    seams = lid * ((np.abs((u % 14) - 7) > 6.2) | (v < 0.2))
    paint(cv, seams, (52, 36, 20), 0.8)
    # an iron band near the far end
    paint(cv, lid * (np.abs(u - 33) < 1.2), (60, 58, 54))
    return done(cv)


# ---- the root nub: 30 x 24; KEPT EXACTLY AS IS.
def nub(pressed):
    """a plain root nub poking out of the bank: 30 x 24, its foot at y 22"""
    W, H = 30, 24
    cv = canvas(W, H)
    X, Y = grid(W, H)
    drop = 1.5 if pressed else 0.0
    # a stubby, slightly bent knob rising from a wider foot
    cx = 15 + (Y - 22) * -0.12
    rad = 5.2 + np.clip((Y - 12) / 10, 0, 1) * 4.5
    top = 8 + drop
    m = ((np.abs(X - cx) <= rad) & (Y >= top) & (Y <= 23)).astype(np.float32)
    cap = (((X - (15 - 1.2)) / 5.4) ** 2 + ((Y - top) / 3.2) ** 2 <= 1).astype(np.float32)
    m = np.maximum(m, cap)
    m = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(SS * 0.4))).astype(np.float32) / 255
    n = noise(W * SS, H * SS, 2 * SS, 9)
    lit = np.clip(0.75 + 0.35 * (cx - X) / 9 - 0.25 * (Y - top) / 15, 0.45, 1.15)
    k = 0.85 if pressed else 1.0
    col = np.stack([74 * lit * k + 10 * n, 52 * lit * k + 7 * n, 34 * lit * k + 5 * n], -1)
    paint(cv, m, col)
    # bark grain and a ring
    paint(cv, m * (np.abs(np.sin((X - cx) * 1.9 + Y * 0.15)) > 0.93), (44, 30, 18), 0.6)
    paint(cv, m * (np.abs(Y - (top + 6)) < 0.6), (48, 33, 20), 0.7)
    # fades into the ground at its foot
    cv[..., 3] *= np.clip((23.5 - Y) / 3, 0, 1)
    return done(cv)


# ---- 5. zc1a: THE ARCH (16 frames, 184 x 250)
# top-left world (4220, 2010), ground y=245, feet x=25 & 159, apex (92, 22).
# pulley center at (92, 58), radius 12; zc1p top edge enters at (92, 40).
AW, AH, AGY, AFL, AFR, A_APEX_X, A_APEX_Y = 184, 250, 245.0, 25.0, 159.0, 92.0, 22.0


def _arch_stalk_path(side):
    """Build dense polyline (pts, cum_s) for left (side=-1) or right (side=1) stalk.
    Rises gently to ~2/3 height (y=89), then curves inward in a rounded arch to (92, 22).
    """
    r_arch = A_APEX_X - AFL  # 67 px
    y_curve = A_APEX_Y + r_arch  # 89 px (~2/3 up from 245 to 22)
    x_foot = AFL if side == -1 else AFR

    # lower vertical rise with a subtle organic outward bow (1.5 px)
    n1 = 56
    t1 = np.linspace(0.0, 1.0, n1, dtype=np.float32)
    y1 = AGY + 2.0 - t1 * ((AGY + 2.0) - y_curve)
    x1 = x_foot + side * 1.6 * np.sin(t1 * np.pi)

    # rounded quarter-circle arch curving inward to the apex (92, 22)
    n2 = 48
    t2 = np.linspace(0.0, 1.0, n2, dtype=np.float32)[1:]
    ang = t2 * (np.pi / 2.0)
    x2 = A_APEX_X + side * r_arch * np.cos(ang)
    y2 = y_curve - r_arch * np.sin(ang)

    pts = np.stack([np.concatenate([x1, x2]), np.concatenate([y1, y2])], -1)
    segs = pts[1:] - pts[:-1]
    cum_s = np.concatenate([[0.0], np.cumsum(np.hypot(segs[:, 0], segs[:, 1]))])
    return pts, cum_s


_ARCH_L = _arch_stalk_path(-1)
_ARCH_R = _arch_stalk_path(1)
_ARCH_L_FULL = float(_ARCH_L[1][-1])
_ARCH_NODES_FULL = _jitter_nodes(
    [(_ARCH_L_FULL / 12.0) * k for k in range(1, 24)],
    3.4,
    seed=450,
    min_s=10.0,
    max_s=2.0 * _ARCH_L_FULL - 10.0,
    keep_idx=(11,),  # keep apex node locked at L_full
)


def _trim_path(pts, cum_s, s_max):
    """truncate polyline (pts, cum_s) cleanly at arc length s_max"""
    if s_max >= cum_s[-1]:
        return pts, cum_s
    idx = int(np.searchsorted(cum_s, s_max))
    idx = max(1, min(idx, len(pts) - 1))
    s0, s1 = float(cum_s[idx - 1]), float(cum_s[idx])
    f = (s_max - s0) / max(s1 - s0, 1e-5)
    p_end = pts[idx - 1] * (1.0 - f) + pts[idx] * f
    new_pts = np.vstack([pts[:idx], p_end[None, :]])
    new_s = np.concatenate([cum_s[:idx], [s_max]])
    return new_pts, new_s


def arch(grow_p=1.0, ripe_p=0.0):
    """zc1a: 48 frames (0-26 green growth: grow_p 0..1, ripe_p=0;
    27-47 ripening to gold: grow_p=1, ripe_p 0..1), 184 x 250.
    """
    cv = canvas(AW, AH)
    L_full = _ARCH_L_FULL
    nodes_l = [n for n in _ARCH_NODES_FULL if n <= L_full + 0.5]
    nodes_r = [2.0 * L_full - n for n in _ARCH_NODES_FULL if n >= L_full - 0.5]

    if grow_p < 1.0:
        # growing phase (green): two stalks rising and curving smoothly toward the apex
        grow_frac = float(np.interp(grow_p, np.linspace(0.0, 1.0, 9),
                                    [0.06, 0.18, 0.31, 0.44, 0.58, 0.71, 0.83, 0.93, 1.0]))
        s_max = L_full * grow_frac
        taper_len = float(np.interp(grow_p, [0.0, 0.88, 1.0], [14.0, 14.0, 2.0]))
        for side_idx, (pts_full, cum_full) in enumerate((_ARCH_L, _ARCH_R)):
            pts, s_arr = _trim_path(pts_full, cum_full, s_max)
            radii = 5.4 - 0.7 * (s_arr / L_full)
            if side_idx == 0:
                sn, ts0, ts_dir = nodes_l, 0.0, 1.0
            else:
                sn, ts0, ts_dir = nodes_r, 2.0 * L_full, -1.0
            bamboo_curve(cv, pts, radii, 0.0, node_s=sn,
                         taper_end=taper_len, seed=50,
                         tex_s0=ts0, tex_s_dir=ts_dir, grime_start=True)
    else:
        # joined arch (ripe_p=0 green, 0..1 ripening from feet up, 1.0 fully golden + hanger)
        stem_p = float(np.clip((ripe_p - 0.82) / 0.18, 0.0, 1.0))
        if stem_p > 0.0:
            stem_end = A_APEX_Y + (41.0 - A_APEX_Y) * stem_p
            stem_pts = np.array([[A_APEX_X, A_APEX_Y], [A_APEX_X, stem_end]], np.float32)
            bamboo_curve(cv, stem_pts, 3.2, 1.0, node_s=[11.5],
                         taper_end=4.0 * (1.0 - stem_p), seed=59, cap_end=(stem_p < 1.0))

        # single seamless continuous polyline from left foot over apex to right foot
        pts_l, s_l = _ARCH_L
        pts_r, s_r = _ARCH_R
        pts_full = np.vstack([pts_l, pts_r[-2::-1]])
        s_full = np.concatenate([s_l, L_full + (L_full - s_r[-2::-1])])
        u = 1.0 - np.abs(s_full - L_full) / L_full
        radii = 5.4 - 0.7 * u
        apex_swell = float(np.clip((ripe_p - 0.80) / 0.20, 0.0, 1.0))
        if apex_swell > 0.0:
            radii = radii + (0.55 * apex_swell) * np.exp(-((s_full - L_full) / 4.5) ** 2)

        if ripe_p <= 0.0:
            g_vals = np.zeros_like(u)
        elif ripe_p >= 1.0:
            g_vals = np.ones_like(u)
        else:
            # wider ripening front so organic patches ripen ahead of neighboring stretches
            ripe_front = float(np.interp(ripe_p, [0.0, 0.86, 1.0], [0.0, 1.32, 1.56]))
            g_vals = np.clip((ripe_front - u) / 0.46, 0.0, 1.0)

        bamboo_curve(cv, pts_full, radii, g_vals, node_s=_ARCH_NODES_FULL, seed=50,
                     grime_start=True, grime_end=True)

        # wrapped cord cross-lashing where the arch apex meets the pulley hanger
        if stem_p > 0.0:
            _paint_cross_lashing(cv, A_APEX_X, A_APEX_Y, 4.9, 3.2, alpha=stem_p, seed=61)

    # ground-line collar fade so feet emerge cleanly from the bank at y=245
    _, Y = grid(AW, AH)
    cv[..., 3] *= np.clip((AGY + 2.5 - Y) / 3.5, 0.0, 1.0)
    return done(cv)


# ---- 6. zc1p: THE PULLEY CIRCLE (18 frames, 40 x 40 — curl only, no spin)
# top-left world (4292, 2050); center (20, 18), radius 12; shoot enters at (20, 0).
PW, PH, WX, WY, WR = 40, 40, 20.0, 18.0, 12.0
RING_R = 10.6   # centerline radius (with tube r=3.2 -> outer ~13.8, inner ~7.4)
TUBE_R = 3.2


def _pulley_inner_spiral(ang_span):
    """Inner spiral tucking from the ring (RING_R) cleanly into the center hub."""
    full_span = 1.06 * np.pi
    a = np.linspace(0.0, ang_span, max(12, int(ang_span * 16)), dtype=np.float32)
    th = -np.pi / 2.0 + a
    u = np.clip(a / full_span, 0.0, 1.0)
    r = RING_R * (1.0 - 0.83 * np.power(u, 0.85))
    pts = np.stack([WX + r * np.cos(th), WY + r * np.sin(th)], -1)
    rad = TUBE_R - 0.35 * u
    return pts, rad


def pulley(u):
    """zc1p: 18 frames (u in 0.0..1.0), 40 x 40.
    Golden bamboo shoot enters at (20, 0) and curls smoothly into a closed ring
    with a tucked-in center spiral hub (no spin).
    """
    u = float(np.clip(u, 0.0, 1.0))
    cv = canvas(PW, PH)
    ring_top_y = WY - RING_R + 1.4  # ~8.8

    # phase 1 (u in 0..0.12): stub poking down from top (20, 0) to top of ring
    if u < 0.12:
        p = u / 0.12
        y_end = 4.5 + (ring_top_y - 4.5) * p
        pts = np.array([
            [WX, 0.0],
            [WX, y_end * 0.65],
            [WX + 1.2 * p, y_end],
        ], np.float32)
        bamboo_curve(cv, pts, TUBE_R, 1.0, node_s=(), taper_end=3.6, seed=59,
                     cap_start=False, tex_s0=18.0)
        return done(cv)

    # stationary stem connecting top (20, 0) into the top of the ring (matches zc1a stem seamlessly)
    stem_pts = np.array([[WX, 0.0], [WX, WY - RING_R + 0.8]], np.float32)
    bamboo_curve(cv, stem_pts, TUBE_R, 1.0, node_s=(), seed=59,
                 cap_start=False, tex_s0=18.0)

    # 3 slightly irregular node ridges around the ring circumference (away from top join)
    circ = 2.0 * np.pi * RING_R
    ring_nodes = [circ * 0.19, circ * 0.51, circ * 0.84]

    # phase 2 (u in 0.12..0.72): curling clockwise around the outer ring (0 -> 2*pi)
    # phase 3 (u in 0.72..1.00): ring closed, curling inward to center spiral hub (0 -> 1.06*pi)
    outer_p = float(np.clip((u - 0.12) / 0.60, 0.0, 1.0))
    ang_out = max(0.18, outer_p * 2.0 * np.pi)
    a_out = np.linspace(0.0, ang_out, max(12, int(outer_p * 80)), dtype=np.float32)
    th_o = -np.pi / 2.0 + a_out
    pts_o = np.stack([WX + RING_R * np.cos(th_o), WY + RING_R * np.sin(th_o)], -1)
    taper_o = 3.4 * (1.0 - float(np.clip((outer_p - 0.90) / 0.10, 0.0, 1.0)))
    bamboo_curve(cv, pts_o, TUBE_R, 1.0, node_s=ring_nodes, taper_end=taper_o, seed=71)

    if u > 0.72:
        inner_p = float(np.clip((u - 0.72) / 0.28, 0.0, 1.0))
        ang_in = max(0.10, inner_p * 1.06 * np.pi)
        pts_i, rad_i = _pulley_inner_spiral(ang_in)
        taper_i = 2.8 * (1.0 - float(np.clip((inner_p - 0.82) / 0.18, 0.0, 1.0)))
        bamboo_curve(cv, pts_i, rad_i, 1.0, node_s=[8.5], taper_end=taper_i, seed=72)
        # finished spiral hub shows a soft dark hollow cut end with visible wall rim
        cut_a = float(np.clip((inner_p - 0.76) / 0.24, 0.0, 1.0))
        if cut_a > 0.0 and len(pts_i) >= 2:
            d_end = pts_i[-1] - pts_i[-2]
            _paint_cut_end(cv, float(pts_i[-1, 0]), float(pts_i[-1, 1]),
                           float(d_end[0]), float(d_end[1]),
                           float(rad_i[-1]), gold=1.0, alpha=cut_a, tilt=0.92)

    # figure-eight cord lashing wrapping around the top of the closed ring and stem foot
    lash_p = float(np.clip((u - 0.76) / 0.22, 0.0, 1.0))
    if lash_p > 0.0:
        _paint_pulley_lashing(cv, WX, WY - RING_R, TUBE_R, alpha=lash_p, seed=75)

    return done(cv)


# ---- 7. zc1r: THE VINES (20 frames, 40 x 950)
# top-left world (4292, 2068), so the vines end at 3018, 8 px above the
# treehouse deck (3026; owner, 2026-12-08: 850 stopped 100 px short once Old
# Albia moved 100 px down); two thin dark-rich green vines at x=10 and x=30.
# Leaves fixed in place along the length; tiny leaves (<= 5 px) every 72 px.
RW, RH = PW, 950
VINE_XS = (10.0, 30.0)
VINE_PERIOD = 144.0  # 2 alternating leaves per period -> 72 px spacing (in 60-90 px)


def _paint_tiny_leaf(cv, vx, vy, side, reach):
    """Draw a tiny pointed vine leaf (<= 4.4 px long) fixed at (vx, vy), budding smoothly."""
    if vy < 6.0 or vy > reach - 4.0:
        return
    scale = float(np.clip((reach - (vy + 4.0)) / 12.0, 0.0, 1.0))
    if scale <= 0.05:
        return
    H4, W4 = cv.shape[:2]
    ang = (0.62 if side == 1 else np.pi - 0.62)
    ca, sa = float(np.cos(ang)), float(np.sin(ang))
    length = 4.4 * scale   # strictly <= 5 px
    half_w = 1.55 * scale  # ~3.1 px wide at full size

    cx = vx + side * 0.45
    cy = vy
    pad = int(np.ceil((length + 2.0) * SS))
    x0 = max(0, int(np.floor(cx * SS)) - pad)
    x1 = min(W4, int(np.ceil(cx * SS)) + pad)
    y0 = max(0, int(np.floor(cy * SS)) - pad)
    y1 = min(H4, int(np.ceil(cy * SS)) + pad)
    if x1 <= x0 or y1 <= y0:
        return

    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs / SS - cx
    dy = ys / SS - cy
    u = dx * ca + dy * sa
    v = -dx * sa + dy * ca
    u_norm = u / max(length, 0.2)
    sin_u = np.maximum(0.0, np.sin(np.clip(u_norm, 0.0, 1.0) * np.pi))
    w_at_u = half_w * (sin_u ** 0.72) * (1.15 - 0.35 * np.clip(u_norm, 0.0, 1.0))
    inside = (u_norm >= 0.0) & (u_norm <= 1.0)
    dist = np.abs(v) - w_at_u
    mask = np.where(inside, np.clip((-dist + 0.25) / 0.5, 0.0, 1.0), 0.0)
    if not np.any(mask > 0):
        return

    lit = np.clip(0.88 - 0.35 * (v / max(half_w, 0.5)) * (1 if side == 1 else -1)
                  + 0.22 * (1.0 - u_norm), 0.42, 1.28)
    midrib = np.exp(-(v / max(0.32 * scale, 0.12)) ** 2) * (1.0 - u_norm * 0.45)
    col = np.stack([
        34 * lit + 22 * midrib,
        102 * lit + 36 * midrib,
        36 * lit + 14 * midrib,
    ], -1)
    paint(cv[y0:y1, x0:x1], mask, col)


def vines(frac):
    """zc1r: 20 frames (frac in (0..1]), 40 x 950. Grows to frac * 950 px with fixed leaves."""
    cv = canvas(RW, RH)
    X, Y = grid(RW, RH)
    reach = RH * float(np.clip(frac, 0.0, 1.0))

    for idx, vx0 in enumerate(VINE_XS):
        phase_y = idx * 36.0
        wobble = 0.32 * np.sin((Y + phase_y) * (2.0 * np.pi / 36.0))
        vx = vx0 + wobble

        tip_u = np.clip((reach - Y) / 10.0, 0.0, 1.0)
        half_w = 0.92 * (0.28 + 0.72 * np.sqrt(tip_u))

        dx = X - vx
        in_y = (Y <= reach)
        mask = np.where(in_y, np.clip((half_w - np.abs(dx) + 0.28) / 0.55, 0.0, 1.0), 0.0)

        nx = np.clip(dx / np.maximum(half_w, 0.25), -1.0, 1.0)
        twist_phase = (Y + phase_y) * (2.0 * np.pi / 18.0) + nx * 1.4
        sheen = 0.5 + 0.5 * np.sin(twist_phase)
        cyl = np.clip(0.72 - 0.38 * nx + 0.24 * sheen, 0.32, 1.25)

        col = np.stack([34.0 * cyl + 10.0 * sheen,
                        96.0 * cyl + 22.0 * sheen,
                        36.0 * cyl + 8.0 * sheen], -1)

        tip_tint = ((1.0 - tip_u) ** 1.3)[..., None] * 0.55
        pale_tip = np.array([112.0, 174.0, 74.0], np.float32)
        col = col * (1.0 - tip_tint) + pale_tip * tip_tint
        paint(cv, mask, col)

        y_offset = 24.0 if idx == 0 else 60.0
        y_pos = y_offset
        side = -1 if idx == 0 else 1
        while y_pos < reach - 4.0:
            wob_at = 0.32 * float(np.sin((y_pos + phase_y) * (2.0 * np.pi / 36.0)))
            _paint_tiny_leaf(cv, vx0 + wob_at, y_pos, side, reach)
            y_pos += VINE_PERIOD / 2.0
            side = -side

    return done(cv)


# ---- grain dither (owner, 2026-12-08: "D" for the shaft, "light grain" for
# the bamboo and vines). Each sprite gets one fixed random speckle per pixel
# (its own seed), the same in every frame, so nothing flickers as things grow
# or open: colour is nudged by the speckle and rounded to STEP levels.
GRAIN = {
    'zc1s': (14.0, 1.6, 101),  # step, strength, seed: the shaft, like the bank's earth
    'zc1a': (10.0, 1.4, 102),  # light grain on the bamboo and vines
    'zc1b': (10.0, 1.4, 103),
    'zc1p': (10.0, 1.4, 104),
    'zc1r': (10.0, 1.4, 105),
}


def grain(frames, step, amp, seed):
    w, h = frames[0].size
    speck = (np.random.default_rng(seed).random((h, w, 1)).astype(np.float32) - 0.5) * step * amp
    out = []
    for f in frames:
        a = np.asarray(f.convert('RGBA')).astype(np.float32)
        rgb = np.clip(np.round((a[..., :3] + speck) / step) * step, 0, 255)
        rgb = np.where(a[..., 3:] > 0, rgb, a[..., :3])  # (clear pixels untouched)
        out.append(Image.fromarray(np.concatenate([rgb, a[..., 3:]], -1).astype(np.uint8), 'RGBA'))
    return out


def write_png(path, frames):
    """Frames stacked top to bottom, counted in a tEXt chunk."""
    w, h = frames[0].size
    sheet = Image.new('RGBA', (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        assert f.size == (w, h)
        sheet.paste(f, (0, i * h))
    info = PngImagePlugin.PngInfo()
    info.add_text('openc2e-frames', str(len(frames)))
    sheet.save(path, pnginfo=info)


def _sample_indices(n, step=3):
    """sample every step-th frame, always including first and last"""
    if n <= 8:
        return list(range(n))
    idxs = list(range(0, n, step))
    if idxs[-1] != n - 1:
        idxs.append(n - 1)
    return idxs


def make_preview(sets, out_path):
    """Render a compact labeled preview (every 3rd frame for long animations) on dark
    brown (60, 44, 30), plus zc1d over a pale root-colored patch (205, 190, 140).
    """
    bg = (60, 44, 30, 255)
    pale_bg = (205, 190, 140, 255)
    pad_x, pad_y = 10, 14
    label_h = 16
    order = ['zc1d', 'zc1s', 'zc1b', 'zc1a', 'zc1p', 'zc1h', 'zc1n', 'zc1r']
    max_per_row = {'zc1d': 5, 'zc1s': 10, 'zc1b': 9, 'zc1a': 9}

    rows = []
    # zc1d sampled over the pale sunlit-root patch first
    d_frames = sets['zc1d']
    d_idxs = _sample_indices(len(d_frames), 3)
    dfw, dfh = d_frames[0].size
    for start in range(0, len(d_idxs), 5):
        chunk = [(f'zc1d {i}/{len(d_frames)} (pale)', d_frames[i]) for i in d_idxs[start:start + 5]]
        rows.append((dfw, dfh, chunk, pale_bg))

    for name in order:
        frames = sets[name]
        fw, fh = frames[0].size
        cell_w = max(fw, 64)
        idxs = _sample_indices(len(frames), 3)
        per = max_per_row.get(name, len(idxs))
        for start in range(0, len(idxs), per):
            chunk = [(f'{name} {i}/{len(frames)}', frames[i]) for i in idxs[start:start + per]]
            rows.append((cell_w, fh, chunk, None))

    sheet_w = max(pad_x + len(chunk) * (cw + pad_x) for cw, _, chunk, _ in rows)
    sheet_h = pad_y + sum(fh + label_h + pad_y for _, fh, _, _ in rows)

    prev = Image.new('RGBA', (sheet_w, sheet_h), bg)
    draw = ImageDraw.Draw(prev)
    y = pad_y
    for cw, fh, chunk, cell_bg in rows:
        x = pad_x
        for label, img in chunk:
            draw.text((x, y), label, fill=(235, 222, 198, 255))
            fw, ih = img.size
            if cell_bg is not None:
                draw.rectangle([x, y + label_h, x + fw - 1, y + label_h + ih - 1],
                               fill=cell_bg, outline=(145, 130, 92, 255))
                draw.rectangle([x, y + label_h + int(DGY), x + fw - 1, y + label_h + ih - 1],
                               fill=(44, 30, 20, 255))
            else:
                draw.rectangle([x, y + label_h, x + fw - 1, y + label_h + ih - 1],
                               outline=(82, 62, 44, 255))
            prev.alpha_composite(img, (x, y + label_h))
            x += cw + pad_x
        y += fh + label_h + pad_y

    prev.convert('RGB').save(out_path)


def make_sequence_gif(sets, out_path):
    """Compose the full opening animation in world coords (x 4150-4480, y 2000-2400)
    playing every frame at 10 fps (0.1 s/frame) in the game's exact order:
    eruption + shaft (shaft = eruption + 1), braces, arch, pulley curl, vines.
    """
    WX0, WY0 = 4150, 2000
    VW, VH = 330, 400
    GY_WORLD = 2255
    gy = GY_WORLD - WY0  # 255

    # plain backdrop (solid sky/earth tones avoid GIF palette banding in the dust)
    px = np.zeros((VH, VW, 4), np.uint8)
    px[:gy, :, :3] = np.array([54, 70, 62], np.uint8)
    px[gy:, :, :3] = np.array([46, 32, 22], np.uint8)
    px[gy - 2:gy + 1, :, :3] = np.array([58, 72, 42], np.uint8)
    px[:, :, 3] = 255
    bg = Image.fromarray(px, 'RGBA')

    def place(frame, sprite, wx, wy):
        frame.alpha_composite(sprite, (int(round(wx - WX0)), int(round(wy - WY0))))

    n_d = len(sets['zc1d'])  # 24 (shaft plays 1..24 alongside eruption 0..23)
    n_b = len(sets['zc1b'])  # 24
    n_a = len(sets['zc1a'])  # 48
    n_p = len(sets['zc1p'])  # 18
    n_r = len(sets['zc1r'])  # 20

    t_erupt = 2
    t_brace = t_erupt + n_d
    t_arch = t_brace + n_b
    t_pulley = t_arch + n_a
    t_vines = t_pulley + n_p
    total_t = t_vines + n_r + 6

    gif_frames = []
    for t in range(total_t):
        fr = bg.copy()

        # 1. shaft (zc1s): frame = eruption + 1 during eruption, then stays open at 24
        if t >= t_erupt:
            s_idx = min(24, (t - t_erupt) + 1)
            place(fr, sets['zc1s'][s_idx], 4237, 2247)

        # 2. shaft braces (zc1b): 0..23, then stay at 23
        if t >= t_brace:
            b_idx = min(n_b - 1, t - t_brace)
            place(fr, sets['zc1b'][b_idx], 4237, 2247)

        # 3. vines (zc1r): 0..19, drawn behind the pulley wheel
        if t >= t_vines:
            r_idx = min(n_r - 1, t - t_vines)
            place(fr, sets['zc1r'][r_idx], 4292, 2068)

        # 4. bamboo arch (zc1a): 0..47, then stays at 47
        if t >= t_arch:
            a_idx = min(n_a - 1, t - t_arch)
            place(fr, sets['zc1a'][a_idx], 4220, 2010)

        # 5. pulley circle (zc1p): curls 0..17, then stays stationary at 17
        if t >= t_pulley:
            p_idx = min(n_p - 1, t - t_pulley)
            place(fr, sets['zc1p'][p_idx], 4292, 2050)

        # 6. ground eruption (zc1d): plays 0..23 over ground and cracking/opening shaft
        if t_erupt <= t < t_erupt + n_d:
            place(fr, sets['zc1d'][t - t_erupt], 4182, 2075)

        gif_frames.append(fr.convert('P', palette=Image.ADAPTIVE, colors=256))

    gif_frames[0].save(
        out_path,
        save_all=True,
        append_images=gif_frames[1:],
        duration=100,
        loop=0,
        optimize=False,
    )


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    # build shaft frames: 0 empty, 1-9 cracks spreading, 10-24 hole opening, 25 copy of 24
    shaft_frames = (
        [shaft(0.0, 0.0)]
        + [shaft(crack_p=k / 9.0, open_p=0.0) for k in range(1, 10)]
        + [shaft(crack_p=1.0, open_p=(k - 10) / 14.0) for k in range(10, 25)]
    )
    shaft_frames.append(shaft_frames[-1].copy())

    # build arch frames: 0-26 green growth (26 = met), 27-47 ripening to gold (47 = final)
    arch_frames = (
        [arch(grow_p=k / 26.0, ripe_p=0.0) for k in range(27)]
        + [arch(grow_p=1.0, ripe_p=(k - 26) / 21.0) for k in range(27, 48)]
    )

    sets = {
        'zc1d': [eruption(k / 23.0) for k in range(24)],
        'zc1s': shaft_frames,
        'zc1b': [braces(k / 23.0) for k in range(24)],
        'zc1h': [hatch(k) for k in range(4)],
        'zc1n': [nub(False), nub(True)],
        'zc1a': arch_frames,
        'zc1p': [pulley(k / 17.0) for k in range(18)],
        'zc1r': [vines((k + 1) / 20.0) for k in range(20)],
    }
    for name in GRAIN:
        sets[name] = grain(sets[name], *GRAIN[name])
    for name, frames in sets.items():
        write_png(os.path.join(out, name + '.png'), frames)
    # the preview sheet and the opening as a GIF go to a separate folder, if
    # one is given (never into art/sprites, which ships)
    if len(sys.argv) > 2:
        prev = sys.argv[2]
        os.makedirs(prev, exist_ok=True)
        make_preview(sets, os.path.join(prev, 'preview.png'))
        make_sequence_gif(sets, os.path.join(prev, 'sequence.gif'))
    print('written to', out)
