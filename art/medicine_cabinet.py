"""Draw a standing front-on medicine cabinet for the warm sandstone cave
beside the egg incubator, in the glossy chrome, brass, warm-grey, red, and
yellow machine family of the incubator and computer console.

Three distinct design variations (three frames each):
  A  classic framed cabinet: rounded-top housing between two brass-capped
     chrome posts, yellow-ringed rounded-rectangle window, dome lamp with
     red bobbles, red cylindrical chute with yellow lip
  B  arched cabinet-of-curiosities: full round arch housing & arched
     yellow-ringed window crowned by the dome lamp, slimmer side posts
     with smaller brass knobs, horizontal red cylinder chute with yellow
     end caps
  C  console-style dispenser: squarer warm-grey housing with chrome trim
     bands and corner brass bolts, dome lamp on a short chrome neck,
     sloped control strip with three medicine push buttons (cough syrup,
     fever drops, painkiller) and a round glowing green display, red
     rounded hopper chute with yellow rim (6 frames)

Frames:
  A, B (3 frames):
    0  ready (cross lamp glowing green)
    1  giving a dose (lamp green, dispensing chute mouth glowing softly,
       one bottle missing from the middle shelf)
    2  resting (cross lamp dim amber, chute dark)
  C (6 frames):
    0-2  same as A and B
    3-5  giving a dose of cough syrup, fever drops, painkiller
         respectively (that medicine's button pressed down 1 px and
         softly lit from within, missing bottle from its shelf)

PNG sprites with real transparency (see lift.py). Drawn procedurally from
scratch at 4x supersampling and downscaled.

    python3 art/medicine_cabinet.py OUT_DIR [A|B|C]
    python3 art/medicine_cabinet.py OUT_DIR all

writes OUT_DIR/zmcl.png + OUT_DIR/cabinet-sheet.png (single variant,
default C), or zmcl-A.png, zmcl-B.png, zmcl-C.png + cabinet-sheet-all.png
(for `all`), previewed 3x NEAREST on #D6AB57.

The owner chose C (2026-12-02); art/sprites/zmcl.png is C. A and B are kept
here as the designs that were compared. Drawn through Antigravity's CLI from
our briefs (sizes, view, palette sampled from the spot, the incubator
family), checked and placed in the game by us.
"""
import os
import sys
import numpy as np
from PIL import Image
from lift import Layer, soft, blur, mix, write_png, brushed_h, scuffs, SS

# ---- exact shared frame layout (88 x 130; cabinet x 4..84, y 0..124) -------
W, H = 88, 130
CX = 44.0
FLOOR = 124.0

# Exact 1x inclusive pixel rectangles (x0, y0, x1, y1) for C's three unpressed
# medicine push buttons: (cough syrup, fever drops, painkiller).
C_BUTTONS = (
    (12, 84, 25, 95),
    (29, 84, 42, 95),
    (46, 84, 59, 95),
)


def col(r, g, b):
    return np.array([r, g, b], np.float32)


# ---- rich incubator & console palette (never washed out, no large black) ---
# polished chrome (incubator tubes, dome, trim bands)
CHR_SPEC = col(247, 250, 236)     # crisp narrow specular line (renders ~#F4F7E8 at 1x)
CHR_HI1 = col(207, 215, 184)      # #CFD7B8
CHR_HI2 = col(207, 204, 147)      # #CFCC93
CHR_MID1 = col(150, 151, 91)      # #96975B
CHR_MID2 = col(135, 131, 102)     # #878366
CHR_DARK = col(65, 57, 16)        # #413910
CHR_CORE = col(42, 36, 10)        # deep right-side core shadow on polished chrome
CHR_BOUNCE = col(178, 158, 88)    # warm cave bounce on far right rim

# polished brass (incubator ball knobs, collars, corner bolts)
BRASS_SPEC = col(255, 251, 206)   # crisp small upper-left specular spot
BRASS_HI = col(255, 242, 143)     # #FFF28F
BRASS_LIT = col(214, 180, 56)     # lit gold brass
BRASS_MID = col(140, 115, 23)     # #8C7317
BRASS_DARK = col(78, 58, 10)      # deep brass shade
BRASS_RIM = col(52, 37, 6)        # warm dark lower-right rim
BRASS_BOUNCE = col(162, 126, 36)  # subtle warm reflected bounce

# warm-grey console housing (top-left #8A8170 -> bottom-right #4F473B)
BODY_SPEC = col(212, 205, 188)    # crisp top-left bevel catchlight
BODY_BEVEL_HI = col(176, 168, 150)  # soft light bevel on top/left edges
BODY_LIGHT = col(140, 131, 114)   # ~#8A8170 top-left panel tone
BODY_MID = col(104, 96, 82)       # mid warm-grey
BODY_BR_DARK = col(79, 71, 59)    # #4F473B bottom-right panel tone
BODY_DARK = col(58, 51, 41)       # shaded away-facing bevel
BODY_CREVICE = col(38, 32, 23)    # AO crevices & thin seams
GRIME_COL = col(48, 38, 22)       # darker warm grime toward bottom & base

# glossy yellow porthole rings, end caps & chute rims
YEL_SPEC = col(255, 252, 218)     # crisp glossy yellow specular
YEL_HI = col(245, 210, 110)       # #F5D26E
YEL_SHADE = col(229, 174, 67)     # #E5AE43
YEL_DARK = col(148, 98, 22)       # warm golden-ochre underside shade

# glossy red cylinders, hopper, bobbles & push buttons
RED_SPEC = col(255, 224, 216)     # glossy specular on red enamel
RED_HI = col(216, 87, 79)         # #D8574F
RED_MID = col(183, 56, 53)        # #B73835
RED_DARK = col(136, 17, 11)       # #88110B
RED_DEEP = col(90, 14, 10)        # deep crease under red forms

# console screen & glowing medical cross lamp
SCR_DARK = col(24, 65, 41)        # #184129
SCR_GLOW = col(129, 217, 116)     # #81D974
SCR_PALE = col(170, 205, 149)     # #AACD95
SCR_CORE = col(228, 254, 218)     # bright glowing cross center
AMB_DARK = col(48, 40, 22)        # resting dim amber screen
AMB_DIM = col(196, 142, 56)       # dim resting amber cross
AMB_CORE = col(224, 176, 90)

# small round console buttons (purple & green)
PURP_HI = col(218, 152, 242)
PURP_MID = col(146, 74, 178)
PURP_DARK = col(78, 32, 102)
GRN_HI = col(164, 244, 170)
GRN_MID = col(66, 178, 86)
GRN_DARK = col(28, 94, 42)
BTN_SPEC = col(252, 248, 255)

# glass interior, reflections & floor shadow
IN_MID = col(94, 92, 76)          # warm dark back wall (contrasts clearly with dark caps/bulbs)
IN_DARK = col(66, 64, 50)         # shaded interior back wall
GLASS_TINT = col(176, 212, 204)   # subtle cool-warm glass reflection tint
GLASS_HI = col(248, 250, 238)     # bright glass specular glint
FLOOR_SH = col(57, 31, 0)         # #391F00 cave soil contact shadow

# bottles (rich, deep colours matching art/medicines.py)
B_AMBER = col(186, 106, 32)
B_AMBER_HI = col(242, 180, 96)
B_AMBER_SH = col(98, 44, 12)
B_SYRUP = col(132, 26, 28)
B_RED_BAND = col(208, 48, 46)
B_BLUE = col(44, 96, 202)
B_BLUE_HI = col(124, 178, 248)
B_BLUE_SH = col(22, 46, 106)
B_WHITE = col(244, 242, 234)
B_CREAM = col(244, 232, 202)
B_GREEN = col(56, 176, 92)
B_GREEN_HI = col(132, 228, 156)
B_GREEN_SH = col(26, 94, 46)
B_CAP = col(66, 60, 54)
B_CAP_HI = col(146, 138, 126)
B_CAP_SH = col(38, 34, 28)
B_SPEC = col(255, 253, 244)


# ---- signed distance & geometry helpers ------------------------------------
def rbox_sdf(X, Y, x0, y0, x1, y1, r=0.0):
    """Signed distance to an axis-aligned rounded rectangle (negative inside)."""
    cx = 0.5 * (x0 + x1)
    cy = 0.5 * (y0 + y1)
    hx = max(0.5 * (x1 - x0) - r, 0.0)
    hy = max(0.5 * (y1 - y0) - r, 0.0)
    qx = np.abs(X - cx) - hx
    qy = np.abs(Y - cy) - hy
    outside = np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0))
    inside = np.minimum(np.maximum(qx, qy), 0.0)
    return outside + inside - r


def top_rbox_sdf(X, Y, x0, y0, x1, y1, r_top, r_bot=1.0):
    """Rectangle with larger rounded top corners and smaller bottom corners."""
    d_top = rbox_sdf(X, Y, x0, y0, x1, y1 + r_top, r_top)
    d_bot = rbox_sdf(X, Y, x0, y0 - r_bot, x1, y1, r_bot)
    ymid = 0.5 * (y0 + y1)
    return np.where(Y < ymid, d_top, d_bot)


def arch_sdf(X, Y, cx, spring_y, half_w, y_bot, r_bot=1.2):
    """Signed distance to a full round arch (semicircle of radius half_w
    centered at (cx, spring_y), straight vertical sides down to y_bot with
    rounded bottom corners r_bot)."""
    d_top = np.hypot(X - cx, Y - spring_y) - half_w
    d_bot = rbox_sdf(X, Y, cx - half_w, spring_y - 10.0, cx + half_w, y_bot, r_bot)
    return np.where(Y < spring_y, d_top, d_bot)


def hopper_sdf(X, Y, cx, y0, y1, hw_top, hw_bot, r=3.0):
    """Signed distance approximation to a rounded trapezoidal hopper scoop
    (wider at y0, tapering gently toward y1)."""
    t = np.clip((Y - y0) / max(y1 - y0, 1e-3), 0.0, 1.0)
    hw = hw_top * (1.0 - t) + hw_bot * t
    # evaluate rounded box using tapered half-width
    hy = max(0.5 * (y1 - y0) - r, 0.0)
    cy = 0.5 * (y0 + y1)
    hx = np.maximum(hw - r, 0.0)
    qx = np.abs(X - cx) - hx
    qy = np.abs(Y - cy) - hy
    return np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0)) + np.minimum(np.maximum(qx, qy), 0.0) - r


def box(X, Y, x0, y0, x1, y1, w=0.5):
    return soft(rbox_sdf(X, Y, x0, y0, x1, y1, 0.0), w)


def rbox(X, Y, x0, y0, x1, y1, r, w=0.5):
    return soft(rbox_sdf(X, Y, x0, y0, x1, y1, r), w)


def line_h(Y, y, half=0.4):
    return np.exp(-((Y - y) / half) ** 2)


def line_v(X, x, half=0.4):
    return np.exp(-((X - x) / half) ** 2)


# ---- rich material textures, wear & shading helpers ------------------------
def metal_panel_texture(X, Y, seed, amount=0.065):
    """Brushed-metal texture that survives 4x downsampling and reads clearly at
    1x: roughly +/-6% fine horizontal streaks with gentle horizontal drift,
    subtle mottling, plus short light scratches and dark companion scuffs."""
    rng = np.random.default_rng(seed)
    # 1x-row & 2-row horizontal brushed streaks with smooth drift across X
    row_fine = rng.normal(0.0, 1.0, (H, 8)).astype(np.float32)
    row_med = rng.normal(0.0, 1.0, (H // 2 + 1, 6)).astype(np.float32)
    yi = np.clip(np.floor(Y).astype(int), 0, H - 1)
    y2 = np.clip(np.floor(Y * 0.5).astype(int), 0, H // 2)

    tx_f = np.clip(X / W * 7.0, 0.0, 6.999)
    ix_f = tx_f.astype(int)
    fx_f = tx_f - ix_f
    s_fine = row_fine[yi, ix_f] * (1.0 - fx_f) + row_fine[yi, ix_f + 1] * fx_f

    tx_m = np.clip(X / W * 5.0, 0.0, 4.999)
    ix_m = tx_m.astype(int)
    fx_m = tx_m - ix_m
    s_med = row_med[y2, ix_m] * (1.0 - fx_m) + row_med[y2, ix_m + 1] * fx_m

    # combine with lift.brushed_h subpixel streaks & soft mottling
    br_sub = brushed_h(W, H, seed + 3, amount=amount)[..., 0] - 1.0
    scale = amount / 0.065
    streaks = scale * (0.056 * s_fine + 0.032 * s_med + 0.24 * br_sub)
    tex = np.clip(1.0 + streaks, 0.85, 1.15).astype(np.float32)

    # a handful of short crisp light scratches (0.45 px wide so they read at 1x)
    # plus faint dark companion grooves and soft scuffs from lift.scuffs
    sc_base = scuffs(W, H, seed + 17, 24)
    scratch_hi = np.zeros_like(X, np.float32)
    scratch_lo = np.zeros_like(X, np.float32)
    for _ in range(16):
        sx = rng.uniform(8.0, 80.0)
        sy = rng.uniform(20.0, 122.0)
        ang = rng.normal(0.0, 0.14) if rng.random() < 0.78 else rng.uniform(-0.65, 0.65)
        half_len = rng.uniform(2.2, 6.0)
        ca, sa = np.cos(ang), np.sin(ang)
        dx, dy = X - sx, Y - sy
        along = dx * ca + dy * sa
        perp = -dx * sa + dy * ca
        taper = np.clip(1.0 - (along / half_len) ** 2, 0.0, 1.0)
        inten = rng.uniform(0.55, 1.0)
        scratch_hi = np.maximum(scratch_hi, taper * np.exp(-((perp) / 0.46) ** 2) * inten)
        scratch_lo = np.maximum(scratch_lo, taper * np.exp(-((perp - 0.58) / 0.52) ** 2) * inten * 0.65)

    wear_hi = np.clip(scratch_hi * 0.34 + np.clip(sc_base, 0.0, None) * 0.05, 0.0, 0.38).astype(np.float32)
    wear_lo = np.clip(scratch_lo * 0.28 + np.clip(-sc_base, 0.0, None) * 0.09, 0.0, 0.34).astype(np.float32)
    return tex, wear_hi, wear_lo


def grime_field(X, Y, y_start, y_end, seed):
    """Mottled darker warm grime concentrating toward bottom edges & corners."""
    sc = scuffs(W, H, seed, 22)
    mottle = np.clip(0.65 - 0.55 * sc, 0.32, 1.0)
    vert = np.clip((Y - y_start) / max(y_end - y_start, 1e-3), 0.0, 1.0) ** 1.35
    side = np.clip((np.abs(X - CX) - 18.0) / 22.0, 0.0, 1.0)
    return np.clip(vert * (0.72 + 0.28 * side) * mottle, 0.0, 1.0)


def rounded_panel_shading(X, Y, sdf_fn, bevel=5.2, lx=-0.62, ly=-0.78):
    """Outward bevel lighting in [-1, 1] and signed distance from a panel SDF."""
    eps = 0.22
    d = sdf_fn(X, Y)
    gx = sdf_fn(X + eps, Y) - sdf_fn(X - eps, Y)
    gy = sdf_fn(X, Y + eps) - sdf_fn(X, Y - eps)
    gn = np.hypot(gx, gy)
    nx = np.where(gn > 1e-5, gx / np.maximum(gn, 1e-5), 0.0)
    ny = np.where(gn > 1e-5, gy / np.maximum(gn, 1e-5), 0.0)
    ndotl = nx * lx + ny * ly
    depth = np.clip(-d, 0.0, bevel)
    band = np.clip(1.0 - depth / bevel, 0.0, 1.0) ** 1.30
    return ndotl * band, d


def chrome_cyl_shade(u, v_grad=0.0, tex=None):
    """Polished incubator-style chrome shading on a cylinder (u in [-1, 1]):
    crisp narrow specular line near #F4F7E8 on the left third, warm olive
    midtone, deep core shadow on the right, and warm sandstone rim bounce."""
    u = np.clip(u, -1.0, 1.0)
    # left rim up to bright chrome shoulder
    t_left = np.clip((u + 1.0) / 0.50, 0.0, 1.0)
    c = mix(CHR_MID2, CHR_HI1, t_left ** 0.70)
    # bright warm-olive chrome shoulder across left third
    t_mid = np.clip((u + 0.28) / 0.36, 0.0, 1.0)
    c = mix(c, CHR_HI2, np.clip((u + 0.30) / 0.16, 0.0, 1.0) * (1.0 - t_mid))
    c = mix(c, CHR_MID1, t_mid ** 1.05)
    # deeper, stronger core shadow on the right half (u ~ 0.10..0.68)
    t_dark = np.clip((u - 0.02) / 0.42, 0.0, 1.0)
    c = mix(c, CHR_DARK, t_dark ** 1.10)
    core_band = np.exp(-((u - 0.46) / 0.22) ** 2)
    c = mix(c, CHR_CORE, core_band * 0.84)
    # warm cave bounce on the far right rim (+0.62 -> +0.92)
    t_bounce = np.clip((u - 0.62) / 0.30, 0.0, 1.0)
    c = mix(c, CHR_BOUNCE, (t_bounce ** 1.25) * 0.82)
    # crisp dark edge contour on right rim so tube separates from sandstone
    t_edge = np.clip((u - 0.85) / 0.15, 0.0, 1.0)
    c = mix(c, CHR_CORE, t_edge * 0.62)
    # crisp narrow specular highlight line near #F4F7E8 on the left third
    spec = np.exp(-((u + 0.36) / 0.185) ** 2)
    c = mix(c, CHR_SPEC, spec * 0.98)
    # subtle secondary sheen
    spec2 = np.exp(-((u + 0.10) / 0.07) ** 2)
    c = mix(c, CHR_HI1, spec2 * 0.26)
    if np.any(v_grad):
        vg = np.asarray(v_grad, np.float32)
        c = c * (1.0 - 0.14 * vg)[..., None]
    if tex is not None:
        c = c * (0.94 + 0.06 * tex)[..., None]
    return c


def chrome_dome_shade(nx, ny, nz):
    """Polished chrome shading on a 3D dome/sphere surface with top-left light."""
    lx, ly, lz = -0.46, -0.54, 0.70
    ndotl = nx * lx + ny * ly + nz * lz
    env = np.clip(0.5 * (nx * 0.65 + ny * 0.85) + 0.14, -1.0, 1.0)
    c = chrome_cyl_shade(env)
    hx, hy, hz = lx, ly, lz + 1.0
    hn = np.hypot(np.hypot(hx, hy), hz)
    ndoth = np.clip((nx * hx + ny * hy + nz * hz) / hn, 0.0, 1.0)
    c = mix(c, CHR_DARK, np.clip(-ndotl, 0.0, 1.0) * 0.48)
    c = mix(c, CHR_HI1, np.clip(ndotl - 0.52, 0.0, 1.0) * 0.58)
    c = mix(c, CHR_SPEC, (ndoth ** 26.0) * 0.94 + (ndoth ** 6.0) * 0.22)
    return c


def draw_brass_ball(L, X, Y, cx, cy, r):
    """Glossy polished brass ball knob/bolt with bright small specular spot
    upper-left and warm dark rim lower-right."""
    dx = (X - cx) / r
    dy = (Y - cy) / r
    r2 = dx * dx + dy * dy
    dist = (np.sqrt(r2) - 1.0) * r
    m = soft(dist, 0.38)
    nz = np.sqrt(np.clip(1.0 - r2, 0.0, 1.0))
    nx = np.clip(dx, -1.0, 1.0)
    ny = np.clip(dy, -1.0, 1.0)

    lx, ly, lz = -0.48, -0.56, 0.67
    ndotl = nx * lx + ny * ly + nz * lz
    hx, hy, hz = lx, ly, lz + 1.0
    hn = np.hypot(np.hypot(hx, hy), hz)
    ndoth = np.clip((nx * hx + ny * hy + nz * hz) / hn, 0.0, 1.0)

    c = mix(BRASS_DARK, BRASS_MID, np.clip((ndotl + 0.34) / 0.82, 0.0, 1.0))
    c = mix(c, BRASS_LIT, np.clip((ndotl - 0.20) / 0.62, 0.0, 1.0) ** 0.88)
    # subtle warm interior bounce before the dark lower-right rim
    rad = np.sqrt(r2)
    bounce = np.clip(nx * 0.52 + ny * 0.64, 0.0, 1.0) * np.exp(-((rad - 0.58) / 0.22) ** 2)
    c = mix(c, BRASS_BOUNCE, bounce * 0.55)
    # bright small upper-left specular spot (#FFF28F -> #FFFBD0)
    c = mix(c, BRASS_HI, (ndoth ** 10.0) * 0.92)
    c = mix(c, BRASS_SPEC, (ndoth ** 30.0) * 0.98)
    # pronounced warm dark rim on lower-right curve + clean outer contour
    lr_dir = np.clip(nx * 0.64 + ny * 0.76, 0.0, 1.0)
    lr_rim = np.clip((rad - 0.60) / 0.38, 0.0, 1.0) * lr_dir
    c = mix(c, BRASS_RIM, lr_rim * 0.82)
    outer_rim = np.clip((rad - 0.82) / 0.18, 0.0, 1.0)
    c = mix(c, BRASS_RIM, outer_rim * 0.55)
    L.over(m, c)


def draw_brass_bolt(L, X, Y, cx, cy, r=2.0):
    """Polished domed brass corner bolt in a recessed AO socket with screw slot."""
    d = np.hypot(X - cx, Y - cy)
    # ambient occlusion & directional shadow around bolt
    L.over(soft(d - (r + 1.05), 0.75) * 0.42, BODY_CREVICE)
    L.over(soft(np.hypot(X - (cx + 0.45), Y - (cy + 0.55)) - (r + 0.35), 0.5) * 0.45, BODY_CREVICE)
    # washer ring
    wash = soft(d - (r + 0.45), 0.32)
    wu = np.clip(((X - cx) * 0.7 + (Y - cy) * 0.7) / (r + 0.45), -1.0, 1.0)
    L.over(wash, mix(BRASS_DARK, BRASS_LIT, 0.5 - 0.45 * wu))
    # domed brass head
    draw_brass_ball(L, X, Y, cx, cy, r)
    # subtle diagonal screw slot catching dark & glint
    s_u = ((X - cx) * 0.707 + (Y - cy) * 0.707)
    s_v = (-(X - cx) * 0.707 + (Y - cy) * 0.707)
    slot = soft(d - (r - 0.35), 0.25) * soft(np.abs(s_u) - 0.24, 0.22) * (np.abs(s_v) < r * 0.78)
    L.over(slot * 0.52, BRASS_DARK)
    slot_hi = soft(d - (r - 0.35), 0.25) * soft(np.abs(s_u - 0.36) - 0.18, 0.22) * (np.abs(s_v) < r * 0.72)
    L.over(slot_hi * 0.42, BRASS_HI)


def draw_glossy_ball(L, X, Y, cx, cy, r, c_dark, c_mid, c_hi, c_spec):
    """Small glossy spherical bobble or domed button."""
    dx = (X - cx) / r
    dy = (Y - cy) / r
    r2 = dx * dx + dy * dy
    m = soft((np.sqrt(r2) - 1.0) * r, 0.38)
    nz = np.sqrt(np.clip(1.0 - r2, 0.0, 1.0))
    nx = np.clip(dx, -1.0, 1.0)
    ny = np.clip(dy, -1.0, 1.0)

    lx, ly, lz = -0.46, -0.56, 0.69
    ndotl = nx * lx + ny * ly + nz * lz
    hx, hy, hz = lx, ly, lz + 1.0
    hn = np.hypot(np.hypot(hx, hy), hz)
    ndoth = np.clip((nx * hx + ny * hy + nz * hz) / hn, 0.0, 1.0)

    c = mix(c_dark, c_mid, np.clip((ndotl + 0.42) / 0.92, 0.0, 1.0))
    c = mix(c, c_hi, np.clip((ndotl - 0.30) / 0.62, 0.0, 1.0))
    bounce = np.clip(nx * 0.5 + ny * 0.65, 0.0, 1.0) * (1.0 - nz * 0.5)
    c = mix(c, c_hi, bounce * 0.22)
    c = mix(c, c_spec, (ndoth ** 20.0) * 0.94)
    rim = np.clip((np.sqrt(r2) - 0.78) / 0.22, 0.0, 1.0)
    c = mix(c, c_dark, rim * 0.46)
    L.over(m, c)


def draw_round_button(L, X, Y, cx, cy, r, c_dark, c_mid, c_hi):
    """Small round glossy domed console button in a chrome bezel with AO."""
    d = np.hypot(X - cx, Y - cy)
    # radial ambient occlusion + cast shadow bottom-right
    L.over(soft(d - (r + 1.45), 0.95) * 0.38, BODY_CREVICE)
    sh = soft(np.hypot(X - (cx + 0.55), Y - (cy + 0.68)) - (r + 0.90), 0.55)
    L.over(sh * 0.46, BODY_CREVICE)
    # thin chrome collar ring
    bez = soft(d - (r + 0.85), 0.34)
    bu = np.clip(((X - cx) * 0.7 + (Y - cy) * 0.7) / (r + 0.85), -1.0, 1.0)
    L.over(bez, chrome_cyl_shade(bu))
    L.over(soft(d - (r + 0.26), 0.28), BODY_CREVICE)
    draw_glossy_ball(L, X, Y, cx, cy, r, c_dark, c_mid, c_hi, BTN_SPEC)


def draw_rivet(L, X, Y, x, y, r=0.95, brass=False):
    """Small glossy chrome or brass rivet with AO halo and top-left highlight."""
    d = np.hypot(X - x, Y - y)
    L.over(soft(d - (r + 0.55), 0.55) * 0.35, BODY_CREVICE)
    sh = soft(np.hypot(X - (x + 0.36), Y - (y + 0.42)) - r, 0.42)
    L.over(sh * 0.46, BODY_CREVICE)
    if brass:
        draw_brass_ball(L, X, Y, x, y, r)
    else:
        draw_glossy_ball(L, X, Y, x, y, r, CHR_DARK, CHR_MID2, CHR_HI1, CHR_SPEC)


def draw_floor_shadow(L, X, Y):
    """Soft contact shadow strictly in rows 124..129 (~0.45 opacity at centre,
    fading smoothly sideways and downward)."""
    below_floor = (Y >= FLOOR).astype(np.float32)
    dy_sh = np.maximum(Y - FLOOR, 0.0)
    sh_half = 39.4 - dy_sh * 0.72
    horiz = soft(np.abs(X - CX) - sh_half, 4.8)
    vert = np.clip(1.0 - dy_sh / 5.7, 0.0, 1.0) ** 1.45
    core = soft(np.abs(X - CX) - 35.5, 3.6) * np.clip(1.0 - dy_sh / 3.5, 0.0, 1.0) ** 1.35
    shadow_a = below_floor * np.clip(horiz * vert * 0.38 + core * 0.14, 0.0, 0.52)
    L.over(shadow_a, FLOOR_SH)


def draw_solid_base(L, X, Y, above_floor, tex_base, wear_hi, wear_lo, grime_seed,
                    base_x0=4.2, base_x1=83.8, base_y0=116.4, r_top=2.1,
                    trim_brass=False):
    """Solid flat-standing rounded base flush with y = 124 (NO legs), with
    visible brushed texture, scratches, bottom-edge grime, AO seam, and
    inlaid polished chrome/brass strip."""
    base_sdf = lambda px, py: top_rbox_sdf(px, py, base_x0, base_y0, base_x1, FLOOR + 0.6, r_top, 0.4)
    p_edge, p_d = rounded_panel_shading(X, Y, base_sdf, bevel=4.0)
    base_m = soft(p_d, 0.38) * above_floor

    pu = np.clip((X - base_x0) / (base_x1 - base_x0), 0.0, 1.0)
    pv = np.clip((Y - base_y0) / (FLOOR - base_y0), 0.0, 1.0)
    # clear volume gradient from lighter left/upper bevel to darker right/bottom
    p_cyl = np.cos((pv - 0.26) * 1.45)
    p_t = np.clip(0.55 * pu + 0.55 * (1.0 - p_cyl), 0.0, 1.0)
    p_rgb = mix(BODY_LIGHT, BODY_BR_DARK, p_t)
    p_rgb = p_rgb * tex_base[..., None]
    p_rgb = mix(p_rgb, BODY_SPEC, wear_hi * 0.75)
    p_rgb = mix(p_rgb, BODY_CREVICE, wear_lo * 0.70)
    p_hi = np.clip(p_edge, 0.0, 1.0)
    p_sh = np.clip(-p_edge, 0.0, 1.0)
    p_rgb = mix(p_rgb, BODY_BEVEL_HI, p_hi * 0.75)
    p_rgb = mix(p_rgb, BODY_SPEC, (p_hi ** 2.0) * 0.42)
    p_rgb = mix(p_rgb, BODY_DARK, p_sh * 0.65)
    # visible darker warm grime gathering toward the bottom floor contact edge
    gr = grime_field(X, Y, base_y0 + 1.8, FLOOR, grime_seed)
    p_rgb = mix(p_rgb, GRIME_COL, gr * 0.62)
    p_rgb = mix(p_rgb, BODY_CREVICE, np.clip((Y - 122.0) / 2.0, 0.0, 1.0) * 0.62)
    L.over(base_m, p_rgb)

    # inlaid gleaming horizontal chrome (or brass-accented) trim strip
    trim_y = 0.5 * (base_y0 + FLOOR) - 0.3
    trim_m = base_m * soft(np.abs(Y - trim_y) - 1.25, 0.32) * box(X, Y, base_x0 + 1.2, base_y0, base_x1 - 1.2, FLOOR, 0.5)
    tv = np.clip((Y - trim_y) / 1.25, -1.0, 1.0)
    if trim_brass:
        tc = mix(BRASS_RIM, BRASS_MID, np.clip(0.58 - 0.52 * tv - 0.16 * pu, 0.0, 1.0))
        tc = mix(tc, BRASS_LIT, np.clip(-tv - 0.10, 0.0, 1.0) * 0.80)
        tc = mix(tc, BRASS_HI, np.exp(-((tv + 0.42) / 0.22) ** 2) * 0.90)
        L.over(trim_m, tc)
    else:
        L.over(trim_m, chrome_cyl_shade(tv * 0.92, v_grad=pu * 0.25))
    L.over(base_m * line_h(Y, trim_y - 1.38, 0.32) * 0.56, BODY_CREVICE)
    L.over(base_m * line_h(Y, trim_y + 1.38, 0.32) * 0.50, BODY_CREVICE)
    # soft AO where housing meets the top of the base
    L.over(base_m * np.clip(1.0 - (Y - base_y0) / 2.2, 0.0, 1.0) ** 1.4 * 0.58, BODY_CREVICE)
    return base_m


def draw_chrome_dome_lamp(L, X, Y, dome_cx, dome_top, dome_y_base, dome_rx,
                          lens_cy, lens_r, ready, neck_y1=None):
    """Draw the rounded polished chrome dome lamp housing with brass bezel,
    dark-green/amber round screen lens, glowing medical cross, and optional
    short chrome neck (for variation C)."""
    # optional short chrome neck + collar below the dome
    if neck_y1 is not None:
        neck_hw = 4.2
        # shadow on roof under neck collar
        L.over(rbox(X, Y, dome_cx - 8.2, neck_y1 - 0.4, dome_cx + 8.6, neck_y1 + 2.2, 1.2, 0.8) * 0.46, BODY_CREVICE)
        # vertical chrome neck
        neck_m = box(X, Y, dome_cx - neck_hw, dome_y_base - 1.0, dome_cx + neck_hw, neck_y1, 0.38)
        nu = np.clip((X - dome_cx) / neck_hw, -1.0, 1.0)
        L.over(neck_m, chrome_cyl_shade(nu))
        # AO shadow cast by dome onto top of neck
        L.over(neck_m * np.clip(1.0 - (Y - dome_y_base) / 2.2, 0.0, 1.0) * 0.58, BODY_CREVICE)
        # brass neck ring
        ring_y = 0.5 * (dome_y_base + neck_y1) + 0.2
        nr_m = rbox(X, Y, dome_cx - (neck_hw + 0.9), ring_y - 1.05, dome_cx + (neck_hw + 0.9), ring_y + 1.05, 0.65, 0.32)
        nru = np.clip((X - dome_cx) / (neck_hw + 0.9), -1.0, 1.0)
        bc = mix(BRASS_DARK, BRASS_MID, np.clip(0.55 - 0.50 * nru, 0.0, 1.0))
        bc = mix(bc, BRASS_LIT, np.clip(-nru - 0.1, 0.0, 1.0) * 0.75)
        bc = mix(bc, BRASS_HI, np.exp(-((nru + 0.40) / 0.18) ** 2) * 0.88)
        L.over(nr_m, bc)
        # base flange collar on the console roof
        fl_m = rbox(X, Y, dome_cx - 7.6, neck_y1 - 1.6, dome_cx + 7.6, neck_y1 + 0.8, 0.9, 0.35)
        L.over(fl_m, chrome_cyl_shade(np.clip((X - dome_cx) / 7.6, -1.0, 1.0) * 0.90))
        L.over(fl_m * line_h(Y, neck_y1 + 0.6, 0.35) * 0.45, BODY_CREVICE)

    # dome shape: smooth hemispherical arch from dome_top down to dome_y_base
    dome_cy = dome_y_base - 2.0
    dome_ry = max(dome_cy - dome_top, 1.0)
    ddx = (X - dome_cx) / dome_rx
    ddy = (Y - dome_cy) / dome_ry
    dr = np.hypot(ddx, np.minimum(ddy, 0.0))
    dome_d = np.where(Y < dome_cy, (dr - 1.0) * min(dome_rx, dome_ry),
                      np.maximum(np.abs(X - dome_cx) - dome_rx, Y - dome_y_base))
    dome_m = soft(dome_d, 0.40)

    # 3D surface normal on the chrome dome
    dnx = np.clip(ddx, -0.99, 0.99)
    dny = np.clip(np.minimum(ddy, 0.0), -0.99, 0.0)
    dnz = np.sqrt(np.clip(1.0 - dnx * dnx - dny * dny, 0.02, 1.0))
    dome_col = chrome_dome_shade(dnx, dny, dnz)
    # crisp glossy specular crescent on upper-left of chrome dome
    dome_cres = np.exp(-(((X - (dome_cx - dome_rx * 0.42)) / (dome_rx * 0.18)) ** 2
                         + ((Y - (dome_top + dome_ry * 0.24)) / (dome_ry * 0.12)) ** 2))
    dome_col = mix(dome_col, CHR_SPEC, dome_cres * 0.60)
    d_rim = np.clip(1.0 - np.clip(-dome_d, 0.0, 1.2) / 1.2, 0.0, 1.0)
    dome_col = mix(dome_col, CHR_DARK, d_rim * 0.54)
    L.over(dome_m, dome_col)

    # flared chrome base collar rim at bottom of dome
    c_y0, c_y1 = dome_y_base - 2.0, dome_y_base + 0.5
    d_col_m = rbox(X, Y, dome_cx - dome_rx - 0.9, c_y0, dome_cx + dome_rx + 0.9, c_y1, 1.0, 0.34)
    du_c = np.clip((X - dome_cx) / (dome_rx + 0.9), -1.0, 1.0)
    dv_c = np.clip((Y - 0.5 * (c_y0 + c_y1)) / 1.25, -1.0, 1.0)
    L.over(d_col_m, chrome_cyl_shade(du_c * 0.90, v_grad=np.clip(dv_c * 0.4 + 0.2, 0.0, 1.0)))
    L.over(dome_m * line_h(Y, c_y0 - 0.25, 0.35) * 0.50, BODY_CREVICE)

    # round recessed lens with glossy brass bezel ring
    ld = np.hypot(X - dome_cx, Y - lens_cy)
    # AO + cast shadow of brass bezel on chrome dome
    L.over(dome_m * soft(ld - (lens_r + 2.0), 0.9) * 0.35, CHR_DARK)
    L.over(dome_m * soft(np.hypot(X - (dome_cx + 0.5), Y - (lens_cy + 0.6)) - (lens_r + 1.4), 0.55) * 0.44, CHR_DARK)

    bez_w = 1.30
    bez_o = soft(ld - (lens_r + bez_w), 0.36)
    lens_m = soft(ld - lens_r, 0.36)
    bez_ring = bez_o * (1.0 - lens_m)
    ring_mid = lens_r + 0.5 * bez_w
    rt = np.clip((ld - ring_mid) / (0.55 * bez_w), -1.0, 1.0)
    ang_x = (X - dome_cx) / np.maximum(ld, 1e-3)
    ang_y = (Y - lens_cy) / np.maximum(ld, 1e-3)
    r_nx, r_ny = rt * ang_x, rt * ang_y
    r_nz = np.sqrt(np.clip(1.0 - rt * rt, 0.0, 1.0))
    r_lit = np.clip(r_nx * -0.50 + r_ny * -0.58 + r_nz * 0.64, -1.0, 1.0)
    bez_col = mix(BRASS_DARK, BRASS_MID, np.clip((r_lit + 0.30) / 0.80, 0.0, 1.0))
    bez_col = mix(bez_col, BRASS_HI, np.clip((r_lit - 0.42) / 0.58, 0.0, 1.0) ** 1.25)
    L.over(bez_ring, bez_col)

    # lens screen background
    scr_bg = SCR_DARK if ready else AMB_DARK
    L.over(lens_m, scr_bg)
    vig = np.clip((ld / lens_r) ** 2.1, 0.0, 1.0)
    L.over(lens_m * vig * 0.46, col(12, 26, 16) if ready else BODY_CREVICE)

    # crisp medical cross scaled proportionally to lens_r
    arm_l = lens_r * 0.62
    arm_t = lens_r * 0.215
    arm_h = rbox(X, Y, dome_cx - arm_l, lens_cy - arm_t, dome_cx + arm_l, lens_cy + arm_t, 0.4, 0.32)
    arm_v = rbox(X, Y, dome_cx - arm_t, lens_cy - arm_l, dome_cx + arm_t, lens_cy + arm_l, 0.4, 0.32)
    cross = np.maximum(arm_h, arm_v) * lens_m

    if ready:
        glow_wide = blur(cross, 1.5)
        glow_tight = blur(cross, 0.60)
        L.over(lens_m * glow_wide * 0.72, SCR_GLOW)
        L.over(lens_m * glow_tight * 0.60, SCR_PALE)
        L.over(cross, mix(SCR_GLOW, SCR_CORE, 0.64))
        spill = blur(cross, 2.2) * (1.0 - lens_m) * np.maximum(dome_m, d_col_m)
        L.over(spill * 0.26, SCR_GLOW)
    else:
        glow_dim = blur(cross, 1.15)
        L.over(lens_m * glow_dim * 0.35, AMB_DIM)
        L.over(cross * 0.90, mix(AMB_DIM, AMB_CORE, 0.36))

    # curved glass lens reflection upper-left
    lens_hl = lens_m * np.exp(-(((X - (dome_cx - lens_r * 0.36)) / (lens_r * 0.26)) ** 2
                                + ((Y - (lens_cy - lens_r * 0.38)) / (lens_r * 0.18)) ** 2))
    L.over(lens_hl * 0.54, GLASS_HI)


def draw_yellow_ring(L, X, Y, ring_m, outer_sdf_fn, ring_w, tex=None):
    """Shade a thick glossy yellow porthole-style ring as a 3D torus/tube
    with crisp top-left specular and rich golden-ochre shadows."""
    eps = 0.2
    outer_d = outer_sdf_fn(X, Y)
    gx_r = outer_sdf_fn(X + eps, Y) - outer_sdf_fn(X - eps, Y)
    gy_r = outer_sdf_fn(X, Y + eps) - outer_sdf_fn(X, Y - eps)
    gn_r = np.maximum(np.hypot(gx_r, gy_r), 1e-5)
    onx, ony = gx_r / gn_r, gy_r / gn_r
    ring_s = np.clip((outer_d + 0.5 * ring_w) / (0.5 * ring_w), -1.0, 1.0)
    rnz = np.sqrt(np.clip(1.0 - ring_s * ring_s, 0.0, 1.0))
    rnx, rny = ring_s * onx, ring_s * ony

    lx, ly, lz = -0.48, -0.56, 0.67
    r_ndotl = rnx * lx + rny * ly + rnz * lz
    hx, hy, hz = lx, ly, lz + 1.0
    hn = np.hypot(np.hypot(hx, hy), hz)
    r_ndoth = np.clip((rnx * hx + rny * hy + rnz * hz) / hn, 0.0, 1.0)

    ring_col = mix(YEL_DARK, YEL_SHADE, np.clip((r_ndotl + 0.32) / 0.72, 0.0, 1.0))
    ring_col = mix(ring_col, YEL_HI, np.clip((r_ndotl - 0.16) / 0.62, 0.0, 1.0))
    # slight warm bounce on lower-right curve
    bounce = np.clip(rnx * 0.55 + rny * 0.65, 0.0, 1.0) * (1.0 - rnz * 0.5)
    ring_col = mix(ring_col, YEL_HI, bounce * 0.22)
    # crisp glossy specular band running along top-left ridge
    ring_col = mix(ring_col, YEL_SPEC, (r_ndoth ** 20.0) * 0.86 + (r_ndoth ** 6.0) * 0.12)
    # dark AO crease right along inner & outer rim
    rim_dark = np.clip((np.abs(ring_s) - 0.78) / 0.22, 0.0, 1.0)
    ring_col = mix(ring_col, YEL_DARK, rim_dark * 0.58)
    if tex is not None:
        ring_col = ring_col * (0.97 + 0.03 * tex)[..., None]
    L.over(ring_m, ring_col)


# ---- bottles with depth, translucent glass edges, & shelf/wall shadows -----
def half_width(profile, h):
    hs = np.array([p[0] for p in profile], np.float32)
    ws = np.array([p[1] for p in profile], np.float32)
    w = np.interp(h, hs, ws)
    return np.where((h >= hs[0]) & (h <= hs[-1]), w, 0.0)


def bottle_cyl(u, base, hi, sh, spec_amt=0.35, glass_rim=False):
    """Deep cylindrical shading for bottles: bright upper-left, rich darker
    right side, plus subtle translucent rim transmission for glass."""
    u = np.clip(u, -1.0, 1.0)
    lit = np.clip(-u, 0.0, 1.0) ** 0.82
    dark = np.clip(u, 0.0, 1.0) ** 0.92
    c = mix(base, hi, lit * 0.68)
    c = mix(c, sh, dark * 0.78)
    if glass_rim:
        # transmitted light glowing slightly near the right-side glass curve
        trans = np.exp(-((u - 0.74) / 0.18) ** 2)
        c = mix(c, hi, trans * 0.32)
        # dark Fresnel glass contour at very edge
        fres = np.clip((np.abs(u) - 0.82) / 0.18, 0.0, 1.0)
        c = mix(c, sh, fres * 0.42)
    else:
        bounce = np.clip((u - 0.65) / 0.35, 0.0, 1.0)
        c = mix(c, hi, bounce * 0.15)
    if spec_amt > 0.0:
        sp = np.exp(-((u + 0.46) / 0.16) ** 2)
        c = mix(c, B_SPEC, sp * spec_amt)
    return c


def draw_bottle(L, X, Y, clip, bx, sy, kind, sy_scale=1.0, sx_scale=1.0):
    """Draw one rounded medicine bottle with depth, translucent glass edges,
    crisp upper-left highlight, darker right side, and cast shadows onto the
    shelf and back wall."""
    dx = (X - bx) / sx_scale
    hgt = (sy - Y) / sy_scale

    if kind == 0:
        # top shelf: amber cough-syrup bottle, cream label + red band, dark cap
        profile = [(0.0, 4.3), (0.8, 4.9), (9.3, 4.9), (11.7, 3.7), (13.2, 1.9), (14.4, 1.8)]
        hw = half_width(profile, hgt)
        body = clip * soft((np.abs(dx) - hw) * sx_scale, 0.42) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)

        # soft cast shadow on back wall (shifted down-right) & shelf contact AO
        wall_sh = clip * soft((np.abs(dx - 1.5) - (hw + 0.3)) * sx_scale, 1.2) * (hgt > -0.2) * (hgt < 16.5)
        L.over(wall_sh * 0.30, BODY_CREVICE)
        sh_b = clip * np.exp(-(((dx - 0.6) / 4.8) ** 2 + ((Y - (sy + 0.15)) / 0.85) ** 2))
        L.over(sh_b * 0.56, BODY_CREVICE)

        # slightly translucent amber glass edges (0.86 at rim -> 0.96 center)
        glass_a = 0.84 + 0.13 * np.sqrt(np.clip(1.0 - u * u, 0.0, 1.0))
        L.over(body * glass_a, bottle_cyl(u, B_AMBER, B_AMBER_HI, B_AMBER_SH, spec_amt=0.38, glass_rim=True))

        # dark-red cough syrup core inset inside translucent amber glass walls
        liq = body * soft((np.abs(dx) - np.maximum(hw - 0.82, 0.0)) * sx_scale, 0.42) * soft(0.7 - hgt, 0.4) * soft(hgt - 10.2, 0.4)
        L.over(liq * 0.66, bottle_cyl(u, B_SYRUP, B_AMBER_HI, col(64, 18, 12), spec_amt=0.0))
        # bright liquid meniscus line
        men = liq * np.exp(-((hgt - 9.8) / 0.38) ** 2)
        L.over(men * 0.45, B_AMBER_HI)

        # cream label with rich red band & tiny center drop mark
        lab = body * soft(2.0 - hgt, 0.35) * soft(hgt - 8.5, 0.35) * (np.abs(u) < 0.95)
        L.over(lab, bottle_cyl(u, B_CREAM, B_SPEC, mix(B_CREAM, BODY_DARK, 0.54), spec_amt=0.08))
        band = lab * soft(4.2 - hgt, 0.32) * soft(hgt - 6.5, 0.32)
        L.over(band, bottle_cyl(u, B_RED_BAND, RED_HI, RED_DARK, spec_amt=0.08))
        # subtle top/bottom label edge AO
        L.over(body * np.exp(-((hgt - 1.9) / 0.32) ** 2) * 0.25, B_AMBER_SH)

        # dark screw cap with solid rounded silhouette & gentle highlight
        cap = clip * rbox(X, Y, bx - 2.45 * sx_scale, sy - 17.0 * sy_scale, bx + 2.45 * sx_scale, sy - 14.1 * sy_scale, 0.45, 0.34)
        cu = np.clip(dx / 2.45, -1.0, 1.0)
        L.over(cap, bottle_cyl(cu, B_CAP, B_CAP_HI, B_CAP_SH, spec_amt=0.18))
        L.over(cap * line_h(Y, sy - 16.7 * sy_scale, 0.38) * 0.25, B_CAP_HI)

        # crisp upper-left glass specular on shoulder & vertical side glint
        hl = body * np.exp(-(((dx + 2.15) / 0.72) ** 2 + ((hgt - 10.4) / 1.30) ** 2))
        L.over(hl * 0.92, B_SPEC)
        hl2 = body * np.exp(-(((dx + 2.60) / 0.55) ** 2 + ((hgt - 5.2) / 2.4) ** 2))
        L.over(hl2 * 0.38, B_SPEC)

    elif kind == 1:
        # middle shelf: cobalt-blue dropper bottle, white label, dark glossy bulb
        profile = [(0.0, 3.85), (0.7, 4.35), (7.3, 4.35), (9.3, 3.15), (10.6, 1.7), (11.5, 1.7)]
        hw = half_width(profile, hgt)
        body = clip * soft((np.abs(dx) - hw) * sx_scale, 0.42) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)

        wall_sh = clip * soft((np.abs(dx - 1.4) - (hw + 0.3)) * sx_scale, 1.2) * (hgt > -0.2) * (hgt < 16.0)
        L.over(wall_sh * 0.30, BODY_CREVICE)
        sh_b = clip * np.exp(-(((dx - 0.55) / 4.2) ** 2 + ((Y - (sy + 0.15)) / 0.85) ** 2))
        L.over(sh_b * 0.56, BODY_CREVICE)

        # slightly translucent cobalt-blue glass edges
        glass_a = 0.84 + 0.14 * np.sqrt(np.clip(1.0 - u * u, 0.0, 1.0))
        L.over(body * glass_a, bottle_cyl(u, B_BLUE, B_BLUE_HI, B_BLUE_SH, spec_amt=0.36, glass_rim=True))

        # crisp white label with cobalt band
        lab = body * soft(1.5 - hgt, 0.35) * soft(hgt - 6.5, 0.35) * (np.abs(u) < 0.95)
        L.over(lab, bottle_cyl(u, B_WHITE, B_SPEC, mix(B_WHITE, BODY_DARK, 0.52), spec_amt=0.06))
        band = lab * soft(3.2 - hgt, 0.32) * soft(hgt - 4.8, 0.32)
        L.over(band, bottle_cyl(u, B_BLUE, B_BLUE_HI, B_BLUE_SH, spec_amt=0.06))

        # white screw collar + AO seam below it
        L.over(body * np.exp(-((hgt - 11.2) / 0.35) ** 2) * 0.38, BODY_CREVICE)
        collar = clip * box(X, Y, bx - 2.15 * sx_scale, sy - 13.1 * sy_scale, bx + 2.15 * sx_scale, sy - 11.3 * sy_scale, 0.34)
        L.over(collar, bottle_cyl(np.clip(dx / 2.15, -1.0, 1.0), B_WHITE, B_SPEC, BODY_MID, spec_amt=0.18))

        # glossy dark rubber dropper bulb with clear rounded silhouette
        b_cy = sy - 15.0 * sy_scale
        bulb_d = np.hypot(dx / 1.85, (Y - b_cy) / (2.35 * sy_scale)) - 1.0
        bulb = clip * soft(bulb_d * 1.75, 0.36) * (hgt > 12.9)
        bu = np.clip(dx / 1.85, -1.0, 1.0)
        L.over(bulb, bottle_cyl(bu, B_CAP, B_CAP_HI, B_CAP_SH, spec_amt=0.15))
        bhl = bulb * np.exp(-(((dx + 0.62) / 0.52) ** 2 + ((Y - (b_cy - 0.58 * sy_scale)) / (0.68 * sy_scale)) ** 2))
        L.over(bhl * 0.58, B_SPEC)

        # crisp upper-left glass highlight
        hl = body * np.exp(-(((dx + 1.85) / 0.68) ** 2 + ((hgt - 7.9) / 1.15) ** 2))
        L.over(hl * 0.94, B_SPEC)
        hl2 = body * np.exp(-(((dx + 2.10) / 0.52) ** 2 + ((hgt - 4.4) / 1.85) ** 2))
        L.over(hl2 * 0.34, B_SPEC)

    else:
        # bottom shelf: white painkiller tub with vivid green cap & green band
        profile = [(0.0, 4.6), (0.6, 5.0), (10.4, 5.0), (10.9, 4.8)]
        hw = half_width(profile, hgt)
        body = clip * soft((np.abs(dx) - hw) * sx_scale, 0.42) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)

        wall_sh = clip * soft((np.abs(dx - 1.4) - (hw + 0.3)) * sx_scale, 1.2) * (hgt > -0.2) * (hgt < 13.8)
        L.over(wall_sh * 0.30, BODY_CREVICE)
        sh_b = clip * np.exp(-(((dx - 0.55) / 4.8) ** 2 + ((Y - (sy + 0.15)) / 0.85) ** 2))
        L.over(sh_b * 0.56, BODY_CREVICE)

        # white tub with clear rounded shading (brighter left, deeper right)
        L.over(body, bottle_cyl(u, B_WHITE, B_SPEC, mix(B_WHITE, BODY_DARK, 0.54), spec_amt=0.18))

        # green label band
        band = body * soft(3.5 - hgt, 0.32) * soft(hgt - 7.2, 0.32) * (np.abs(u) < 0.98)
        L.over(band, bottle_cyl(u, B_GREEN, B_GREEN_HI, B_GREEN_SH, spec_amt=0.18))

        # crisp AO shadow cast under overhanging green cap
        L.over(body * np.clip(1.0 - np.abs(hgt - 10.1) / 1.1, 0.0, 1.0) * 0.48, BODY_CREVICE)

        # glossy green cap with subtle vertical ridges & lower lip line
        cap = clip * rbox(X, Y, bx - 5.3 * sx_scale, sy - 13.7 * sy_scale, bx + 5.3 * sx_scale, sy - 10.5 * sy_scale, 0.95, 0.34)
        cu = np.clip(dx / 5.3, -1.0, 1.0)
        L.over(cap, bottle_cyl(cu, B_GREEN, B_GREEN_HI, B_GREEN_SH, spec_amt=0.32))
        L.over(cap * line_h(Y, sy - 13.3 * sy_scale, 0.38) * 0.38, B_SPEC)
        L.over(cap * line_h(Y, sy - 10.7 * sy_scale, 0.34) * 0.50, B_GREEN_SH)

        hl_c = cap * np.exp(-(((dx + 2.4) / 0.85) ** 2 + ((hgt - 12.3) / 0.72) ** 2))
        L.over(hl_c * 0.82, B_SPEC)
        hl_t = body * np.exp(-(((dx + 2.3) / 0.78) ** 2 + ((hgt - 8.7) / 1.20) ** 2))
        L.over(hl_t * 0.90, B_SPEC)


def draw_window_interior_and_glass(L, X, Y, inner_g, inner_g_d, gx0, gy0, gx1, gy1,
                                   shelves, bottle_xs_by_shelf, missing_shelf=None,
                                   sy_scale=1.0, sx_scale=1.0):
    """Draw shaded interior back wall with AO, three metallic shelves with
    under-shelf shadows, 3x3 bottles (rightmost bottle missing on
    `missing_shelf` if not None), recess AO, and bright top-left glass
    reflections."""
    # interior back wall: warm dark gradient + deep ambient occlusion at top, left & corners
    sh_l = np.clip(1.0 - (X - gx0) / 16.0, 0.0, 1.0) ** 1.3
    sh_t = np.clip(1.0 - (Y - gy0) / 16.0, 0.0, 1.0) ** 1.3
    back_col = mix(IN_MID, IN_DARK, np.clip(0.55 * sh_l + 0.65 * sh_t, 0.0, 1.0))
    # subtle vertical ribbed/panel backwall texture
    rib = 0.03 * np.sin((X - CX) * 0.95)
    back_col = back_col * (1.0 + rib)[..., None]
    L.over(inner_g, back_col)

    # deep perimeter ambient occlusion inside the window recess
    perim_ao = np.clip(1.0 - np.clip(-inner_g_d, 0.0, 4.5) / 4.5, 0.0, 1.0) ** 1.5
    L.over(inner_g * perim_ao * 0.42, BODY_CREVICE)

    # three metallic shelves with chrome top lips, shaded faces & strong under-shelf AO
    sh_top_col = mix(CHR_HI1, CHR_SPEC, 0.38)
    sh_face_col = CHR_MID1
    sh_left_dim = 1.0 - 0.26 * np.clip(1.0 - (X - gx0) / 12.0, 0.0, 1.0)
    for idx, sy in enumerate(shelves):
        if idx < 2:
            # tight contact AO line + softer shadow cast beneath shelf onto back wall
            under_tight = inner_g * np.exp(-((Y - (sy + 2.1)) / 0.75) ** 2)
            L.over(under_tight * 0.62, BODY_CREVICE)
            under = inner_g * soft(sy + 1.7 - Y, 0.4) * np.clip(1.0 - (Y - (sy + 1.7)) / 5.0, 0.0, 1.0) ** 1.35
            L.over(under * 0.56, BODY_CREVICE)
            face = inner_g * box(X, Y, gx0, sy + 0.5, gx1, sy + 2.0, 0.35)
            L.over(face, sh_face_col * sh_left_dim[..., None])
            top_e = inner_g * box(X, Y, gx0, sy - 0.3, gx1, sy + 0.65, 0.35)
            L.over(top_e, sh_top_col * sh_left_dim[..., None])
        else:
            face = inner_g * box(X, Y, gx0, sy + 0.5, gx1, gy1 + 0.5, 0.35)
            L.over(face, sh_face_col * sh_left_dim[..., None])
            top_e = inner_g * box(X, Y, gx0, sy - 0.3, gx1, sy + 0.65, 0.35)
            L.over(top_e, sh_top_col * sh_left_dim[..., None])

    # three bottles per shelf (rightmost bottle missing on `missing_shelf`)
    for kind, sy in enumerate(shelves):
        bxs = bottle_xs_by_shelf[kind]
        for i, bx in enumerate(bxs):
            if missing_shelf is not None and kind == missing_shelf and i == 2:
                continue
            draw_bottle(L, X, Y, inner_g, bx, sy + 0.15, kind, sy_scale=sy_scale, sx_scale=sx_scale)

    # top-left recess shadow cast by the thick ring over interior (keeps top caps crisp)
    top_sh = np.clip(1.0 - (Y - gy0) / 4.2, 0.0, 1.0) ** 1.45
    left_sh = np.clip(1.0 - (X - gx0) / 4.8, 0.0, 1.0) ** 1.45
    ring_ao = np.clip(1.0 - np.clip(-inner_g_d, 0.0, 2.5) / 2.5, 0.0, 1.0) ** 1.35
    L.over(inner_g * np.clip(0.36 * np.maximum(top_sh, left_sh) + 0.34 * ring_ao, 0.0, 0.58), BODY_CREVICE)

    # glass pane: subtle tint + soft bright top-left glow + diagonal specular reflections
    L.over(inner_g * 0.055, GLASS_TINT)
    # luminous soft reflection pool brightest at upper-left of the glass
    tl_u = np.clip((X - gx0) / max(gx1 - gx0, 1.0), 0.0, 1.0)
    tl_v = np.clip((Y - gy0) / max(gy1 - gy0, 1.0), 0.0, 1.0)
    tl_glow = np.exp(-((tl_u * 1.80) ** 2 + (tl_v * 1.75) ** 2))
    L.over(inner_g * tl_glow * 0.17, GLASS_HI)

    # diagonal glossy reflection bands (brighter toward top-left, fading bottom-right)
    diag = (X - gx0) - (Y - gy0) * 0.62
    broad = blur(np.exp(-((diag - 6.5) / 5.2) ** 2), 1.0)
    streak1 = np.exp(-((diag - 14.8) / 0.80) ** 2)
    streak2 = np.exp(-((diag + 2.8) / 1.05) ** 2)
    tl_weight = np.clip(1.22 - 0.52 * tl_u - 0.58 * tl_v, 0.22, 1.0)
    vfade = np.clip((Y - gy0) / 4.5, 0.30, 1.0) * np.clip((gy1 - Y) / 5.5, 0.18, 1.0)
    L.over(inner_g * broad * tl_weight * vfade * 0.22, GLASS_HI)
    L.over(inner_g * streak1 * tl_weight * vfade * 0.32, GLASS_HI)
    L.over(inner_g * streak2 * tl_weight * vfade * 0.18, GLASS_HI)

    # crisp upper-left inner edge catchlight hugging the glass bevel
    g_edge = np.exp(-((inner_g_d + 0.75) / 0.48) ** 2) * np.clip(1.3 - tl_u * 1.4 - tl_v * 1.1, 0.0, 1.0)
    L.over(inner_g * g_edge * 0.30, GLASS_HI)

    # faint darker edge right where the glass meets the yellow ring (recess depth)
    glass_rim_tight = np.exp(-((inner_g_d + 0.45) / 0.72) ** 2)
    glass_rim_soft = np.clip(1.0 - np.clip(-inner_g_d, 0.0, 2.2) / 2.2, 0.0, 1.0) ** 1.5
    rim_weight = 0.26 + 0.18 * np.clip(1.15 - 0.65 * tl_u - 0.65 * tl_v, 0.0, 1.0)
    L.over(inner_g * np.clip(glass_rim_tight * 0.85 + glass_rim_soft * 0.35, 0.0, 1.0) * rim_weight, col(28, 30, 22))


def draw_chrome_post(L, X, Y, above_floor, body, tx, side, y0, y1, hw, knob_r,
                     body_edge_x, clamp_ys, tex_ch):
    """Draw a vertical polished chrome post with housing AO, chrome mounting
    clamps, brass top & base socket collars, and polished brass ball knob."""
    # soft vertical AO & cast shadow where post meets the cabinet housing
    ao_x = tx + side * (-hw - 0.6)
    post_ao = body * soft(np.abs(X - ao_x) - 1.9, 1.8) * soft(y0 - 1.5 - Y, 1.0) * soft(Y - (y1 + 1.0), 0.8)
    L.over(post_ao * (0.44 if side < 0 else 0.36), BODY_CREVICE)

    # mounting clamp bridges tying the chrome post to the housing
    for cy_cl in clamp_ys:
        bx_a = min(tx, body_edge_x)
        bx_b = max(tx, body_edge_x)
        # AO shadow under clamp bridge
        L.over(body * rbox(X, Y, bx_a, cy_cl + 0.8, bx_b, cy_cl + 3.0, 0.8, 0.8) * 0.48, BODY_CREVICE)
        clamp_bridge = rbox(X, Y, bx_a, cy_cl - 1.85, bx_b, cy_cl + 1.85, 0.55, 0.32)
        L.over(clamp_bridge, chrome_cyl_shade(np.clip((Y - cy_cl) / 2.0, -1.0, 1.0)))

    # vertical chrome tube
    tube_m = soft(np.abs(X - tx) - hw, 0.38) * soft(y0 - Y, 0.42) * soft(Y - y1, 0.42) * above_floor
    tu = np.clip((X - tx) / hw, -1.0, 1.0)
    tv_len = np.clip((Y - y0) / max(y1 - y0, 1.0), 0.0, 1.0)
    t_col = chrome_cyl_shade(tu, v_grad=tv_len * 0.32, tex=tex_ch)
    # subtle grime near very bottom of chrome post
    t_gr = grime_field(X, Y, y1 - 8.0, y1, 83)
    t_col = mix(t_col, GRIME_COL, t_gr * 0.32)
    L.over(tube_m, t_col)

    # collars: brass at top & base socket, chrome at clamp positions
    rings = [(y0 + 1.0, 1.25, True)]
    for cy_cl in clamp_ys:
        rings.append((cy_cl, 1.70, False))
    rings.append((y1 - 1.5, 1.45, True))

    for cy_ring, rh, is_brass in rings:
        rw = hw + (0.42 if cy_ring > y1 - 4.0 else 0.58)
        rm = rbox(X, Y, tx - rw, cy_ring - rh, tx + rw, cy_ring + rh, 0.8, 0.32) * above_floor
        ru = np.clip((X - tx) / rw, -1.0, 1.0)
        rv = np.clip((Y - cy_ring) / rh, -1.0, 1.0)
        # AO shadow beneath collar on chrome tube
        L.over(tube_m * np.exp(-((Y - (cy_ring + rh + 0.6)) / 0.7) ** 2) * 0.56, BODY_CREVICE)
        if is_brass:
            bc = mix(BRASS_DARK, BRASS_MID, np.clip(0.55 - 0.50 * ru - 0.25 * rv, 0.0, 1.0))
            bc = mix(bc, BRASS_LIT, np.clip(-ru - 0.15, 0.0, 1.0) * 0.78)
            bc = mix(bc, BRASS_HI, np.exp(-((ru + 0.40) / 0.18) ** 2) * 0.88)
            bc = mix(bc, BRASS_BOUNCE, np.clip((ru - 0.55) / 0.45, 0.0, 1.0) * 0.58)
            L.over(rm, bc)
        else:
            L.over(rm, chrome_cyl_shade(ru * 0.92, v_grad=np.clip(rv * 0.4 + 0.2, 0.0, 1.0)))
            L.over(rm * line_h(Y, cy_ring - rh + 0.28, 0.32) * 0.38, CHR_SPEC)
            L.over(rm * line_h(Y, cy_ring + rh - 0.28, 0.32) * 0.44, CHR_DARK)

    # AO shadow right under brass ball knob on top collar
    knob_cy = y0 - knob_r + 0.2
    L.over(tube_m * np.exp(-((Y - (y0 + 0.3)) / 0.7) ** 2) * 0.50, BODY_CREVICE)
    draw_brass_ball(L, X, Y, tx, knob_cy, knob_r)


def shade_housing_panel(X, Y, sdf_fn, x0, y0, x1, y1, tex_body, wear_hi, wear_lo,
                        bevel=6.5, grime_seed=47):
    """Render warm-grey brushed-metal console housing with clear top-left
    (#8A8170) to bottom-right (#4F473B) volume gradient, soft lit/shaded
    bevels, visible brushed streaks, short light scratches, and bottom grime."""
    b_edge, b_d = rounded_panel_shading(X, Y, sdf_fn, bevel=bevel)
    u_b = np.clip((X - x0) / max(x1 - x0, 1.0), 0.0, 1.0)
    v_b = np.clip((Y - y0) / max(y1 - y0, 1.0), 0.0, 1.0)
    # clear top-left (#8A8170) to bottom-right (#4F473B) volume gradient
    grad_t = np.clip(0.56 * u_b + 0.56 * v_b - 0.06, 0.0, 1.0)
    # gentle horizontal curvature across the front face for subtle 3D fullness
    face_curve = 1.0 + 0.045 * np.cos((u_b - 0.38) * 2.2)
    b_rgb = mix(BODY_LIGHT, BODY_BR_DARK, grad_t) * (face_curve * tex_body)[..., None]

    # visible short light scratches & dark companion wear marks
    b_rgb = mix(b_rgb, BODY_SPEC, wear_hi * 0.88)
    b_rgb = mix(b_rgb, BODY_CREVICE, wear_lo * 0.82)

    # soft lighter bevel on light-facing edges (top & left), darker on away-facing (bottom & right)
    b_hi = np.clip(b_edge, 0.0, 1.0)
    b_sh = np.clip(-b_edge, 0.0, 1.0)
    b_rgb = mix(b_rgb, BODY_BEVEL_HI, (b_hi ** 0.85) * 0.78)
    b_rgb = mix(b_rgb, BODY_SPEC, (b_hi ** 2.1) * 0.45)
    b_rgb = mix(b_rgb, BODY_DARK, (b_sh ** 0.90) * 0.78)
    b_rgb = mix(b_rgb, BODY_CREVICE, (b_sh ** 2.0) * 0.32)

    # darker warm grime gathering toward the bottom of the housing
    gr = grime_field(X, Y, y1 - 22.0, y1, grime_seed)
    b_rgb = mix(b_rgb, GRIME_COL, gr * 0.54)
    # soft AO along the very bottom where housing meets base
    base_ao = np.clip(1.0 - (y1 - Y) / 3.2, 0.0, 1.0) ** 1.4
    b_rgb = mix(b_rgb, BODY_CREVICE, base_ao * 0.45)
    # crisp edge contour so silhouette separates cleanly from sandstone
    b_rim = np.clip(1.0 - np.clip(-b_d, 0.0, 1.15) / 1.15, 0.0, 1.0)
    b_rgb = mix(b_rgb, BODY_CREVICE, b_rim * 0.38)
    return b_rgb, b_d


# ============================================================================
# VARIATION A: Classic Framed Cabinet (rounded top, chrome posts, yellow ring)
# ============================================================================
def cabinet_A(frame):
    ready = frame in (0, 1)
    dosing = frame == 1

    L = Layer(W, H)
    X, Y = L.X, L.Y
    above_floor = (Y < FLOOR).astype(np.float32)

    tex_body, wear_hi, wear_lo = metal_panel_texture(X, Y, 19, amount=0.07)
    tex_base, b_whi, b_wlo = metal_panel_texture(X, Y, 31, amount=0.065)
    tex_ch, _, _ = metal_panel_texture(X, Y, 43, amount=0.04)

    # 1. floor contact shadow (strictly rows 124..129)
    draw_floor_shadow(L, X, Y)

    # 2. warm-grey brushed housing with generously rounded top corners
    bx0, bx1, by0, by1 = 11.4, 76.6, 18.0, 117.2
    body_sdf = lambda px, py: top_rbox_sdf(px, py, bx0, by0, bx1, by1, 8.5, 1.5)
    b_rgb, b_d = shade_housing_panel(X, Y, body_sdf, bx0, by0, bx1, by1,
                                     tex_body, wear_hi, wear_lo, bevel=6.5, grime_seed=47)
    body = soft(b_d, 0.42) * above_floor
    L.over(body, b_rgb)

    # subtle horizontal seam + bevelled recessed lower apron
    apron_y = 96.6
    L.over(body * line_h(Y, apron_y, 0.35) * 0.46, BODY_CREVICE)
    L.over(body * line_h(Y, apron_y + 0.78, 0.40) * 0.34, BODY_BEVEL_HI)
    apron_in = rbox(X, Y, 14.5, 97.8, 73.5, 114.6, 3.0, 0.45) * body
    L.over(apron_in * 0.14, BODY_DARK)

    # small chrome rivets with AO near corners
    for rx, ry in ((16.2, 23.6), (71.8, 23.6), (15.5, 112.4), (72.5, 112.4)):
        draw_rivet(L, X, Y, rx, ry, r=0.95)

    # 3. solid rounded base on floor y = 124 (NO legs)
    draw_solid_base(L, X, Y, above_floor, tex_base, b_whi, b_wlo, grime_seed=61,
                    base_x0=4.2, base_x1=83.8, base_y0=116.4, r_top=2.1)

    # 4. vertical polished chrome posts + large brass ball knobs (x 4..84)
    for tx, side, bex in ((8.4, -1.0, bx0 + 1.0), (79.6, 1.0, bx1 - 1.0)):
        draw_chrome_post(L, X, Y, above_floor, body, tx, side,
                         y0=21.0, y1=117.2, hw=3.35, knob_r=4.1,
                         body_edge_x=bex, clamp_ys=(32.0, 62.0, 96.0), tex_ch=tex_ch)

    # 5. top console red ball bobbles + rounded chrome dome lamp
    for bx_bob in (24.4, 63.6):
        # roof AO under bobble plinth
        L.over(body * rbox(X, Y, bx_bob - 2.8, by0 - 0.4, bx_bob + 2.8, by0 + 2.0, 0.8, 0.7) * 0.44, BODY_CREVICE)
        stem_base = rbox(X, Y, bx_bob - 2.3, by0 - 1.6, bx_bob + 2.3, by0 + 0.8, 0.7, 0.34)
        L.over(stem_base, chrome_cyl_shade(np.clip((X - bx_bob) / 2.3, -1.0, 1.0)))
        stalk = box(X, Y, bx_bob - 1.05, 13.0, bx_bob + 1.05, by0 - 1.2, 0.34)
        L.over(stalk, chrome_cyl_shade(np.clip((X - bx_bob) / 1.05, -1.0, 1.0)))
        draw_glossy_ball(L, X, Y, bx_bob, 11.4, 2.65, RED_DARK, RED_MID, RED_HI, RED_SPEC)

    # AO shadow cast onto roof beneath dome
    L.over(body * rbox(X, Y, CX - 13.2, by0 - 0.5, CX + 13.6, by0 + 2.6, 1.4, 0.9) * 0.52, BODY_CREVICE)
    draw_chrome_dome_lamp(L, X, Y, CX, dome_top=0.7, dome_y_base=18.4,
                          dome_rx=12.2, lens_cy=10.3, lens_r=5.9, ready=ready)

    # 6. rounded-rectangle glass window + glossy yellow porthole ring
    gx0, gx1, gy0, gy1 = 19.2, 68.8, 26.8, 91.6
    glass_r, ring_w = 6.2, 4.1
    fx0, fx1, fy0, fy1 = gx0 - ring_w, gx1 + ring_w, gy0 - ring_w, gy1 + ring_w
    ring_r = glass_r + ring_w

    outer_sdf = lambda px, py: rbox_sdf(px, py, fx0, fy0, fx1, fy1, ring_r)
    outer_f_d = outer_sdf(X, Y)
    inner_g_d = rbox_sdf(X, Y, gx0, gy0, gx1, gy1, glass_r)
    outer_f = soft(outer_f_d, 0.40)
    inner_g = soft(inner_g_d, 0.40)
    ring_m = outer_f * (1.0 - inner_g)

    # perimeter AO & directional drop shadow of thick yellow ring onto housing
    ring_ao = soft(outer_f_d - 1.8, 1.6) * (1.0 - outer_f) * body
    L.over(ring_ao * 0.38, BODY_CREVICE)
    ring_sh = rbox(X, Y, fx0 + 1.0, fy0 + 1.2, fx1 + 2.0, fy1 + 2.2, ring_r + 0.4, 1.2) * (1.0 - outer_f) * body
    L.over(ring_sh * 0.52, BODY_CREVICE)

    shelves = (46.8, 68.4, 89.2)
    bxs = (29.2, 44.0, 58.8)
    draw_window_interior_and_glass(L, X, Y, inner_g, inner_g_d, gx0, gy0, gx1, gy1,
                                   shelves, (bxs, bxs, bxs),
                                   missing_shelf=1 if dosing else None)
    draw_yellow_ring(L, X, Y, ring_m, outer_sdf, ring_w, tex=tex_ch)

    for rx, ry in ((CX, fy0 + ring_w * 0.5), (CX, fy1 - ring_w * 0.5),
                   (fx0 + ring_w * 0.5, 59.2), (fx1 - ring_w * 0.5, 59.2)):
        draw_rivet(L, X, Y, rx, ry, r=0.85)

    # 7. red cylindrical dispensing chute with glossy yellow tray lip
    cx0, cx1, cy0, cy1 = 30.2, 57.8, 98.8, 113.6
    mx0, mx1, my0, my1 = 34.4, 53.6, 103.0, 110.8
    # AO + drop shadow under protruding red chute
    L.over(body * rbox(X, Y, cx0 - 0.8, cy0 - 0.5, cx1 + 1.2, cy1 + 1.2, 5.0, 1.4) * 0.38, BODY_CREVICE)
    L.over(body * rbox(X, Y, cx0 + 0.9, cy0 + 1.2, cx1 + 1.8, cy1 + 2.2, 4.6, 1.2) * 0.54, BODY_CREVICE)

    ch_d = rbox_sdf(X, Y, cx0, cy0, cx1, cy1, 4.4)
    ch_m = soft(ch_d, 0.40)
    ch_cy, ch_hy = 0.5 * (cy0 + cy1), 0.5 * (cy1 - cy0)
    cy_n = np.clip((Y - ch_cy) / ch_hy, -0.98, 0.98)
    cx_end = np.where(X < cx0 + 4.4, (X - (cx0 + 4.4)) / 4.4,
                      np.where(X > cx1 - 4.4, (X - (cx1 - 4.4)) / 4.4, 0.0))
    cx_n = np.clip(cx_end * 0.82, -0.95, 0.95)
    cz_n = np.sqrt(np.clip(1.0 - np.minimum(cx_n * cx_n + cy_n * cy_n, 0.98), 0.02, 1.0))

    ch_ndotl = cx_n * -0.42 + cy_n * -0.62 + cz_n * 0.66
    hx, hy, hz = -0.42, -0.62, 1.66
    hn = np.hypot(np.hypot(hx, hy), hz)
    ch_ndoth = np.clip((cx_n * hx + cy_n * hy + cz_n * hz) / hn, 0.0, 1.0)

    ch_col = mix(RED_DEEP, RED_DARK, np.clip((ch_ndotl + 0.48) / 0.48, 0.0, 1.0))
    ch_col = mix(ch_col, RED_MID, np.clip((ch_ndotl + 0.05) / 0.55, 0.0, 1.0))
    ch_col = mix(ch_col, RED_HI, np.clip((ch_ndotl - 0.35) / 0.50, 0.0, 1.0))
    ch_col = mix(ch_col, RED_SPEC, (ch_ndoth ** 18.0) * 0.90 + (ch_ndoth ** 5.0) * 0.16)
    ch_col = mix(ch_col, RED_DEEP, np.clip(1.0 - np.clip(-ch_d, 0.0, 1.1) / 1.1, 0.0, 1.0) * 0.48)
    L.over(ch_m, ch_col)

    # chute mouth interior + AO + optional dosing glow
    mouth_m = rbox(X, Y, mx0, my0, mx1, my1, 2.2, 0.36)
    m_depth = np.clip((Y - my0) / (my1 - my0), 0.0, 1.0)
    L.over(mouth_m, mix(col(52, 26, 20), col(86, 52, 38), m_depth ** 0.9))
    ramp_hl = mouth_m * np.exp(-((Y - (my1 - 2.3)) / 1.4) ** 2) * np.clip(1.0 - (X - mx0) / 14.0, 0.15, 1.0)
    L.over(ramp_hl * 0.26, col(148, 104, 76))
    # deep interior recess AO at top & sides
    m_top_ao = np.clip(1.0 - (Y - my0) / 2.8, 0.0, 1.0) ** 1.4
    m_side_ao = np.clip(1.0 - np.minimum(X - mx0, mx1 - X) / 2.4, 0.0, 1.0) ** 1.4
    L.over(mouth_m * np.clip(m_top_ao * 0.52 + m_side_ao * 0.32, 0.0, 0.65), col(34, 16, 12))

    if dosing:
        glow_in = blur(rbox(X, Y, mx0 + 1.8, my0 + 2.0, mx1 - 1.8, my1 - 0.4, 1.4, 0.5), 1.3)
        L.over(mouth_m * glow_in * 0.90, col(176, 244, 162))
        core_in = blur(rbox(X, Y, mx0 + 3.4, my0 + 3.2, mx1 - 3.4, my1 - 0.8, 1.0, 0.4), 0.7)
        L.over(mouth_m * core_in * 0.74, col(236, 254, 224))

    # glossy yellow tray lip
    lip_x0, lip_x1, lip_y0, lip_y1 = mx0 - 1.4, mx1 + 1.4, my1 - 1.5, cy1 + 0.6
    L.over(ch_m * rbox(X, Y, lip_x0 + 0.4, lip_y0 + 1.0, lip_x1 + 0.6, lip_y1 + 1.3, 1.4, 0.7) * 0.50, RED_DEEP)
    lip_m = rbox(X, Y, lip_x0, lip_y0, lip_x1, lip_y1, 1.5, 0.34)
    lv = np.clip((Y - 0.5 * (lip_y0 + lip_y1)) / (0.5 * (lip_y1 - lip_y0)), -1.0, 1.0)
    lu = np.clip((X - CX) / (0.5 * (lip_x1 - lip_x0)), -1.0, 1.0)
    lnz = np.sqrt(np.clip(1.0 - lv * lv, 0.02, 1.0))
    l_lit = -0.25 * lu - 0.65 * lv + 0.70 * lnz
    lip_col = mix(YEL_DARK, YEL_SHADE, np.clip((l_lit + 0.35) / 0.75, 0.0, 1.0))
    lip_col = mix(lip_col, YEL_HI, np.clip((l_lit - 0.15) / 0.65, 0.0, 1.0))
    lip_col = mix(lip_col, YEL_SPEC, np.exp(-((lv + 0.42) / 0.24) ** 2) * np.clip(1.0 - 0.35 * lu, 0.4, 1.0) * 0.86)
    L.over(lip_m, lip_col)

    if dosing:
        L.over(lip_m * line_h(Y, lip_y0 + 0.6, 0.75) * 0.62, col(224, 254, 212))
        spill_c = blur(box(X, Y, mx0 + 1.0, lip_y1 - 0.5, mx1 - 1.0, lip_y1 + 2.4, 0.6), 1.3) * body * (1.0 - lip_m)
        L.over(spill_c * 0.26, col(176, 244, 162))

    # 8. glossy purple & green round buttons (right) + recessed 3-slot chrome vent (left)
    draw_round_button(L, X, Y, 62.6, 106.2, 2.25, PURP_DARK, PURP_MID, PURP_HI)
    draw_round_button(L, X, Y, 69.6, 106.2, 2.25, GRN_DARK, GRN_MID, GRN_HI)

    vx0, vx1, vy0, vy1 = 17.6, 26.2, 102.8, 109.6
    L.over(body * rbox(X, Y, vx0 - 1.4, vy0 - 1.2, vx1 + 1.6, vy1 + 1.6, 2.0, 0.9) * 0.38, BODY_CREVICE)
    v_bez = rbox(X, Y, vx0 - 0.9, vy0 - 0.9, vx1 + 0.9, vy1 + 0.9, 1.6, 0.34)
    v_in = rbox(X, Y, vx0, vy0, vx1, vy1, 1.0, 0.34)
    L.over(v_bez * (1.0 - v_in), chrome_cyl_shade(np.clip(((X - 21.9) * 0.5 + (Y - 106.2) * 0.8) / 5.5, -1.0, 1.0)))
    L.over(v_in, BODY_DARK)
    for sy_v in (104.2, 106.2, 108.2):
        slot = v_in * rbox(X, Y, vx0 + 1.0, sy_v - 0.45, vx1 - 1.0, sy_v + 0.45, 0.35, 0.28)
        L.over(slot, BODY_CREVICE)
        L.over(v_in * line_h(Y, sy_v + 0.65, 0.32) * box(X, Y, vx0 + 0.8, vy0, vx1 - 0.8, vy1, 0.4) * 0.40, CHR_HI2)

    return L.image()


# ============================================================================
# VARIATION B: Arched Cabinet-of-Curiosities
# ============================================================================
def cabinet_B(frame):
    ready = frame in (0, 1)
    dosing = frame == 1

    L = Layer(W, H)
    X, Y = L.X, L.Y
    above_floor = (Y < FLOOR).astype(np.float32)

    tex_body, wear_hi, wear_lo = metal_panel_texture(X, Y, 107, amount=0.07)
    tex_base, b_whi, b_wlo = metal_panel_texture(X, Y, 119, amount=0.065)
    tex_ch, _, _ = metal_panel_texture(X, Y, 131, amount=0.04)

    # 1. floor contact shadow (strictly rows 124..129)
    draw_floor_shadow(L, X, Y)

    # 2. full round-arch housing (crown at y=14.6, radius=33.8 -> spring_y=48.4)
    arch_hw = 33.8
    spring_y = 48.4
    by0 = spring_y - arch_hw        # 14.6
    by1 = 117.2
    bx0, bx1 = CX - arch_hw, CX + arch_hw   # 10.2..77.8

    body_sdf = lambda px, py: arch_sdf(px, py, CX, spring_y, arch_hw, by1, r_bot=1.5)
    b_rgb, b_d = shade_housing_panel(X, Y, body_sdf, bx0, by0, bx1, by1,
                                     tex_body, wear_hi, wear_lo, bevel=6.5, grime_seed=141)
    body = soft(b_d, 0.42) * above_floor
    L.over(body, b_rgb)

    # curved polished chrome molding band hugging the outer perimeter of the arch
    arch_trim_d = np.abs(b_d + 1.55) - 0.95
    arch_trim = body * soft(arch_trim_d, 0.36) * soft(Y - (spring_y + 1.5), 1.4)
    at_ang = np.arctan2(Y - spring_y, X - CX)
    at_u = np.clip(np.cos(at_ang + 0.72), -1.0, 1.0)
    L.over(arch_trim, chrome_cyl_shade(at_u * 0.85))
    L.over(body * np.exp(-((b_d + 2.75) / 0.55) ** 2) * (Y < spring_y + 2.0) * 0.48, BODY_CREVICE)

    # subtle horizontal molding seam separating arched window from lower apron
    L.over(body * line_h(Y, 94.2, 0.35) * 0.46, BODY_CREVICE)
    L.over(body * line_h(Y, 95.0, 0.40) * 0.34, BODY_BEVEL_HI)

    # small brass studs flanking the springing line & lower corners
    for rx, ry in ((13.0, 49.5), (75.0, 49.5), (14.2, 113.0), (73.8, 113.0)):
        draw_rivet(L, X, Y, rx, ry, r=0.95, brass=True)

    # 3. solid rounded base on floor y = 124 (NO legs, brass-accented trim strip)
    draw_solid_base(L, X, Y, above_floor, tex_base, b_whi, b_wlo, grime_seed=151,
                    base_x0=4.2, base_x1=83.8, base_y0=116.4, r_top=2.2,
                    trim_brass=True)

    # 4. slimmer chrome side posts with smaller brass knobs at arch springing line
    # cx = 7.4, 80.6; hw = 2.45; knob_r = 3.2 -> outer edges 4.2..83.8 (exact x 4..84!)
    for tx, side, bex in ((7.4, -1.0, bx0 + 0.8), (80.6, 1.0, bx1 - 0.8)):
        draw_chrome_post(L, X, Y, above_floor, body, tx, side,
                         y0=46.6, y1=117.2, hw=2.45, knob_r=3.2,
                         body_edge_x=bex, clamp_ys=(63.5, 92.5), tex_ch=tex_ch)

    # 5. dome lamp sitting regally at the crown of the full round arch (y 0.5..16.2)
    # curved AO shadow pooling onto the arch crown beneath the dome
    L.over(body * rbox(X, Y, CX - 11.4, by0 - 0.5, CX + 11.8, by0 + 3.2, 2.2, 1.2) * 0.54, BODY_CREVICE)
    draw_chrome_dome_lamp(L, X, Y, CX, dome_top=0.5, dome_y_base=16.0,
                          dome_rx=10.4, lens_cy=9.0, lens_r=5.2, ready=ready)

    # 6. arched glass window + thick glossy yellow porthole ring
    # concentric with the housing arch (center CX, spring_y=48.4)
    ring_w = 4.3
    glass_hw = 25.8                 # x = 18.2..69.8 (51.6 px wide), crown at y=22.6
    ring_hw = glass_hw + ring_w     # 30.1 -> x = 13.9..74.1, crown at y=18.3
    gy1 = 88.2
    fy1 = gy1 + ring_w              # 92.5
    gx0, gx1 = CX - glass_hw, CX + glass_hw
    gy0 = spring_y - glass_hw       # 22.6

    outer_sdf = lambda px, py: arch_sdf(px, py, CX, spring_y, ring_hw, fy1, r_bot=7.2)
    inner_sdf = lambda px, py: arch_sdf(px, py, CX, spring_y, glass_hw, gy1, r_bot=3.4)
    outer_f_d = outer_sdf(X, Y)
    inner_g_d = inner_sdf(X, Y)
    outer_f = soft(outer_f_d, 0.40)
    inner_g = soft(inner_g_d, 0.40)
    ring_m = outer_f * (1.0 - inner_g)

    # perimeter AO & drop shadow of arched yellow ring onto housing
    ring_ao = soft(outer_f_d - 1.9, 1.6) * (1.0 - outer_f) * body
    L.over(ring_ao * 0.40, BODY_CREVICE)
    ring_sh_d = arch_sdf(X - 1.2, Y - 1.4, CX, spring_y, ring_hw + 0.3, fy1 + 0.3, r_bot=7.4)
    L.over(soft(ring_sh_d, 1.3) * (1.0 - outer_f) * body * 0.52, BODY_CREVICE)

    # top shelf tucked cleanly inside the full round arch (compact outer spacing)
    shelves = (46.5, 67.2, 86.2)
    bxs_top = (30.8, 44.0, 57.2)
    bxs_low = (29.2, 44.0, 58.8)
    draw_window_interior_and_glass(L, X, Y, inner_g, inner_g_d, gx0, gy0, gx1, gy1,
                                   shelves, (bxs_top, bxs_low, bxs_low),
                                   missing_shelf=1 if dosing else None,
                                   sy_scale=0.94, sx_scale=0.95)
    draw_yellow_ring(L, X, Y, ring_m, outer_sdf, ring_w, tex=tex_ch)

    # decorative brass rivets set around the arched yellow ring
    for ang_deg in (-90, -142, -38):
        rad = np.deg2rad(ang_deg)
        rr = glass_hw + ring_w * 0.5
        draw_rivet(L, X, Y, CX + rr * np.cos(rad), spring_y + rr * np.sin(rad), r=0.85, brass=True)
    draw_rivet(L, X, Y, CX, fy1 - ring_w * 0.5, r=0.85, brass=True)

    # 7. short horizontal red cylinder with yellow end caps (incubator cylinder on its side)
    cyl_x0, cyl_x1 = 27.6, 60.4
    cyl_y0, cyl_y1 = 97.6, 112.4
    cap_w = 4.8                     # yellow domed end caps: 22.8..28.0 and 60.0..65.2
    full_x0, full_x1 = cyl_x0 - cap_w, cyl_x1 + cap_w

    # ambient occlusion & cast shadow beneath the horizontal cylinder
    L.over(body * rbox(X, Y, full_x0 - 0.6, cyl_y0 - 0.4, full_x1 + 1.0, cyl_y1 + 1.6, 4.8, 1.5) * 0.42, BODY_CREVICE)
    L.over(body * rbox(X, Y, full_x0 + 1.0, cyl_y0 + 1.4, full_x1 + 1.8, cyl_y1 + 2.6, 4.8, 1.3) * 0.54, BODY_CREVICE)

    # glossy red horizontal cylinder barrel
    bar_m = rbox(X, Y, cyl_x0, cyl_y0, cyl_x1, cyl_y1, 1.2, 0.38)
    cyl_cy = 0.5 * (cyl_y0 + cyl_y1)
    cyl_hy = 0.5 * (cyl_y1 - cyl_y0)
    ny = np.clip((Y - cyl_cy) / cyl_hy, -0.98, 0.98)
    nz = np.sqrt(np.clip(1.0 - ny * ny, 0.02, 1.0))
    # horizontal lighting shift gently left-to-right
    u_bar = np.clip((X - cyl_x0) / (cyl_x1 - cyl_x0), 0.0, 1.0)
    ndotl = -0.14 * (u_bar - 0.5) - 0.64 * ny + 0.74 * nz
    hx, hy, hz = -0.18, -0.62, 1.74
    hn = np.hypot(np.hypot(hx, hy), hz)
    ndoth = np.clip((-0.18 * 0.0 + ny * hy + nz * hz) / hn, 0.0, 1.0)

    bar_col = mix(RED_DEEP, RED_DARK, np.clip((ndotl + 0.45) / 0.45, 0.0, 1.0))
    bar_col = mix(bar_col, RED_MID, np.clip((ndotl + 0.05) / 0.52, 0.0, 1.0))
    bar_col = mix(bar_col, RED_HI, np.clip((ndotl - 0.35) / 0.48, 0.0, 1.0))
    # crisp horizontal glossy specular bar running across top-front of cylinder
    bar_col = mix(bar_col, RED_SPEC, (ndoth ** 16.0) * 0.94 + (ndoth ** 4.5) * 0.20)
    # warm cave bounce on lower underside of cylinder
    bar_col = mix(bar_col, RED_HI, np.clip((ny - 0.68) / 0.32, 0.0, 1.0) * 0.24)
    # slight AO darkening right beside the yellow end caps
    cap_ao = np.exp(-((X - cyl_x0) / 1.4) ** 2) + np.exp(-((X - cyl_x1) / 1.4) ** 2)
    bar_col = mix(bar_col, RED_DEEP, np.clip(cap_ao, 0.0, 1.0) * 0.55)
    L.over(bar_m, bar_col)

    # glossy yellow rounded end caps on left & right ends of the red cylinder
    for ex0, ex1, side in ((full_x0, cyl_x0 + 0.9, -1.0), (cyl_x1 - 0.9, full_x1, 1.0)):
        # rounded half-capsule end cap
        ec_d = rbox_sdf(X, Y, ex0, cyl_y0 - 0.3, ex1, cyl_y1 + 0.3, 3.6)
        ec_m = soft(ec_d, 0.36)
        ec_nx = np.clip((X - (ex1 if side < 0 else ex0)) / (cap_w + 0.9), -0.95, 0.95)
        ec_ny = np.clip((Y - cyl_cy) / (cyl_hy + 0.3), -0.95, 0.95)
        ec_nz = np.sqrt(np.clip(1.0 - np.minimum(ec_nx * ec_nx + ec_ny * ec_ny, 0.98), 0.02, 1.0))
        ec_lit = ec_nx * -0.46 + ec_ny * -0.58 + ec_nz * 0.67
        hx_e, hy_e, hz_e = -0.46, -0.58, 1.67
        hn_e = np.hypot(np.hypot(hx_e, hy_e), hz_e)
        ec_spec = np.clip((ec_nx * hx_e + ec_ny * hy_e + ec_nz * hz_e) / hn_e, 0.0, 1.0)

        ec_col = mix(YEL_DARK, YEL_SHADE, np.clip((ec_lit + 0.34) / 0.72, 0.0, 1.0))
        ec_col = mix(ec_col, YEL_HI, np.clip((ec_lit - 0.16) / 0.62, 0.0, 1.0))
        ec_col = mix(ec_col, YEL_SPEC, (ec_spec ** 18.0) * 0.88 + (ec_spec ** 5.0) * 0.12)
        ec_col = mix(ec_col, YEL_DARK, np.clip(1.0 - np.clip(-ec_d, 0.0, 1.0) / 1.0, 0.0, 1.0) * 0.45)
        L.over(ec_m, ec_col)

        # slim chrome retaining strap ring where yellow end cap meets red barrel
        sx = cyl_x0 + 1.0 if side < 0 else cyl_x1 - 1.0
        strap = rbox(X, Y, sx - 1.05, cyl_y0 - 0.55, sx + 1.05, cyl_y1 + 0.55, 0.75, 0.32)
        L.over(strap, chrome_cyl_shade(ny * 0.90, v_grad=0.15 if side > 0 else 0.0))

    # recessed dispensing mouth in the center of the horizontal red cylinder
    mx0, mx1, my0, my1 = 34.4, 53.6, 101.8, 109.6
    # slim glossy yellow inner mouth bezel/lip
    m_rim_o = rbox(X, Y, mx0 - 1.15, my0 - 0.95, mx1 + 1.15, my1 + 1.25, 2.8, 0.34)
    mouth_m = rbox(X, Y, mx0, my0, mx1, my1, 2.0, 0.34)
    m_rim = m_rim_o * (1.0 - mouth_m)
    ml_v = np.clip((Y - 0.5 * (my0 + my1)) / (0.5 * (my1 - my0) + 1.2), -1.0, 1.0)
    rim_c = mix(YEL_HI, YEL_DARK, np.clip(0.32 + 0.58 * (-ml_v), 0.0, 1.0))
    # lower tray lip catches bright top-left light
    rim_c = mix(rim_c, YEL_SPEC, np.exp(-((Y - (my1 + 0.3)) / 0.75) ** 2) * 0.65)
    L.over(m_rim, rim_c)

    # mouth cavity interior
    m_depth = np.clip((Y - my0) / (my1 - my0), 0.0, 1.0)
    L.over(mouth_m, mix(col(50, 24, 18), col(84, 50, 36), m_depth ** 0.9))
    m_top_ao = np.clip(1.0 - (Y - my0) / 2.6, 0.0, 1.0) ** 1.4
    m_side_ao = np.clip(1.0 - np.minimum(X - mx0, mx1 - X) / 2.2, 0.0, 1.0) ** 1.4
    L.over(mouth_m * np.clip(m_top_ao * 0.54 + m_side_ao * 0.32, 0.0, 0.65), col(34, 16, 12))

    if dosing:
        glow_in = blur(rbox(X, Y, mx0 + 1.6, my0 + 1.8, mx1 - 1.6, my1 - 0.4, 1.2, 0.5), 1.3)
        L.over(mouth_m * glow_in * 0.92, col(176, 244, 162))
        core_in = blur(rbox(X, Y, mx0 + 3.2, my0 + 3.0, mx1 - 3.2, my1 - 0.8, 0.9, 0.4), 0.7)
        L.over(mouth_m * core_in * 0.76, col(236, 254, 224))
        L.over(m_rim * line_h(Y, my1 + 0.5, 0.85) * 0.65, col(224, 254, 212))
        spill_c = blur(box(X, Y, mx0, my1, mx1, my1 + 2.8, 0.6), 1.3) * (1.0 - mouth_m)
        L.over(spill_c * 0.25, col(176, 244, 162))

    # 8. glossy purple & green round console buttons flanking the yellow end caps
    draw_round_button(L, X, Y, 16.8, 105.0, 2.2, PURP_DARK, PURP_MID, PURP_HI)
    draw_round_button(L, X, Y, 71.2, 105.0, 2.2, GRN_DARK, GRN_MID, GRN_HI)

    return L.image()


# ============================================================================
# VARIATION C: Console-Style Dispenser (6 frames + medicine picture buttons)
# ============================================================================
def draw_medicine_button(L, X, Y, rect, kind, pressed=False, strip_clip=None):
    """Draw one raised, beveled console keycap at inclusive 1x pixel rectangle
    `rect` = (x0, y0, x1, y1), carrying a crisp 1x-readable miniature picture
    of medicine `kind` (0=cough syrup, 1=fever drops, 2=painkiller).
    When `pressed` is True, shifts down 1 px with a darker recess shadow and
    a soft backlit glow from within."""
    x0, y0, x1, y1 = rect
    # exact continuous bounds matching inclusive 1x pixels [x0..x1] x [y0..y1]
    kx0, ky0 = float(x0), float(y0)
    kx1, ky1 = float(x1) + 1.0, float(y1) + 1.0
    dy_p = 1.0 if pressed else 0.0
    ky0_d, ky1_d = ky0 + dy_p, ky1 + dy_p
    cx = 0.5 * (kx0 + kx1)
    key_r = 1.65

    # recessed dark socket well around the button (stays fixed in the strip)
    sock_d = rbox_sdf(X, Y, kx0 - 0.85, ky0 - 0.75, kx1 + 0.85, ky1 + 1.35, 2.15)
    sock_m = soft(sock_d, 0.34)
    if strip_clip is not None:
        sock_m = sock_m * strip_clip
    # subtle outer socket bevel glint on bottom-right edge of bezel well
    L.over(soft(rbox_sdf(X, Y, kx0 - 0.6, ky0 - 0.5, kx1 + 1.15, ky1 + 1.65, 2.2), 0.38) * (1.0 - sock_m) * (strip_clip if strip_clip is not None else 1.0) * 0.28, BODY_BEVEL_HI)
    L.over(sock_m * (0.86 if pressed else 0.72), BODY_CREVICE)

    # gentle outer backlit glow around the pressed button
    key_sdf = lambda px, py: rbox_sdf(px, py, kx0, ky0_d, kx1, ky1_d, key_r)
    kd = key_sdf(X, Y)
    km = soft(kd, 0.28)
    if pressed:
        halo = blur(km, 1.65) * (1.0 - km)
        if strip_clip is not None:
            halo = halo * strip_clip
        L.over(halo * 0.56, col(168, 240, 148))
    else:
        # raised key drop shadow down-right onto the socket/strip
        drop = soft(rbox_sdf(X, Y, kx0 + 0.55, ky0 + 0.85, kx1 + 0.95, ky1 + 1.35, 1.75), 0.42) * (1.0 - km)
        L.over(drop * 0.62, BODY_CREVICE)

    # beveled console keycap surface
    k_edge, _ = rounded_panel_shading(X, Y, key_sdf, bevel=1.85)
    ku = np.clip((X - kx0) / (kx1 - kx0), 0.0, 1.0)
    kv = np.clip((Y - ky0_d) / (ky1_d - ky0_d), 0.0, 1.0)
    k_hi = np.clip(k_edge, 0.0, 1.0)
    k_sh = np.clip(-k_edge, 0.0, 1.0)

    if pressed:
        # pushed-in key: slightly darker base, softly backlit warm-green from within
        base_f = mix(col(94, 92, 80), col(72, 70, 60), 0.50 * ku + 0.50 * kv)
        r_in = np.hypot((ku - 0.5) * 1.45, (kv - 0.5) * 1.45)
        lit_in = np.exp(-(r_in ** 2) * 1.30)
        k_rgb = mix(base_f, col(172, 236, 148), 0.26 + 0.28 * lit_in)
        k_rgb = mix(k_rgb, col(206, 244, 190), (k_hi ** 1.1) * 0.38)
        k_rgb = mix(k_rgb, col(40, 44, 34), (k_sh ** 0.9) * 0.76)
        top_well_sh = np.clip(1.0 - (Y - ky0_d) / 2.0, 0.0, 1.0) ** 1.35
        left_well_sh = np.clip(1.0 - (X - kx0) / 1.5, 0.0, 1.0) ** 1.45
        k_rgb = mix(k_rgb, BODY_CREVICE, np.clip(top_well_sh * 0.60 + left_well_sh * 0.32, 0.0, 0.66))
    else:
        # raised console key: warm medium slate face so both dark caps and white tubs pop
        k_rgb = mix(col(122, 117, 102), col(92, 87, 75), 0.52 * ku + 0.52 * kv)
        # crisp raised upper-left bevel highlight & lower-right bevel shadow
        k_rgb = mix(k_rgb, col(206, 200, 182), (k_hi ** 0.85) * 0.82)
        k_rgb = mix(k_rgb, col(236, 232, 216), (k_hi ** 2.2) * 0.48)
        k_rgb = mix(k_rgb, col(52, 47, 38), (k_sh ** 0.85) * 0.82)
        k_rgb = mix(k_rgb, BODY_CREVICE, (k_sh ** 2.0) * 0.35)

    # subtle inner recessed face border to frame the medicine picture
    inner_d = rbox_sdf(X, Y, kx0 + 1.15, ky0_d + 1.15, kx1 - 1.15, ky1_d - 1.25, 0.85)
    inner_m = soft(inner_d, 0.28) * km
    L.over(km, k_rgb)
    L.over(inner_m * (0.10 if pressed else 0.14), BODY_CREVICE)

    # ---- miniature 1x-readable medicine picture centred on the keycap ------
    sy_ic = ky1_d - 1.35
    dx = X - cx
    hgt = sy_ic - Y

    if kind == 0:
        # cough syrup: round-shouldered amber bottle, cream label + red band, dark cap
        prof = [(0.0, 2.75), (0.55, 3.15), (5.0, 3.15), (6.35, 2.25), (7.15, 1.35), (7.8, 1.30)]
        hw = half_width(prof, hgt)
        b_m = inner_m * soft(np.abs(dx) - hw, 0.34) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)
        cap_m = inner_m * rbox(X, Y, cx - 1.75, sy_ic - 9.45, cx + 1.75, sy_ic - 7.65, 0.35, 0.28)
        full_m = np.maximum(b_m, cap_m)

        rim = np.clip(blur(full_m, 0.42) * 1.8 - full_m, 0.0, 1.0) * inner_m
        L.over(rim * 0.62, BODY_CREVICE)

        L.over(b_m, bottle_cyl(u, col(194, 112, 34), B_AMBER_HI, B_AMBER_SH, spec_amt=0.35))
        lab = b_m * soft(1.15 - hgt, 0.28) * soft(hgt - 4.95, 0.28) * (np.abs(u) < 0.94)
        L.over(lab, bottle_cyl(u, B_CREAM, B_SPEC, mix(B_CREAM, BODY_DARK, 0.42), spec_amt=0.05))
        band = lab * soft(2.30 - hgt, 0.26) * soft(hgt - 3.85, 0.26)
        L.over(band, bottle_cyl(u, col(218, 46, 44), RED_HI, RED_DARK, spec_amt=0.06))
        cu = np.clip(dx / 1.75, -1.0, 1.0)
        L.over(cap_m, bottle_cyl(cu, col(54, 48, 44), col(138, 130, 118), col(32, 28, 24), spec_amt=0.16))
        hl = b_m * np.exp(-(((dx + 1.35) / 0.55) ** 2 + ((hgt - 5.65) / 0.85) ** 2))
        L.over(hl * 0.90, B_SPEC)

    elif kind == 1:
        # fever drops: short cobalt-blue dropper bottle, white label, white collar, dark rubber bulb
        prof = [(0.0, 2.55), (0.5, 2.95), (4.35, 2.95), (5.45, 2.0), (6.05, 1.25), (6.45, 1.25)]
        hw = half_width(prof, hgt)
        b_m = inner_m * soft(np.abs(dx) - hw, 0.34) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)
        col_m = inner_m * box(X, Y, cx - 1.65, sy_ic - 7.35, cx + 1.65, sy_ic - 6.25, 0.28)
        b_cy = sy_ic - 8.35
        bulb_d = np.hypot(dx / 1.40, (Y - b_cy) / 1.35) - 1.0
        bulb_m = inner_m * soft(bulb_d * 1.4, 0.30) * (hgt > 7.15)
        full_m = np.maximum(np.maximum(b_m, col_m), bulb_m)

        rim = np.clip(blur(full_m, 0.42) * 1.8 - full_m, 0.0, 1.0) * inner_m
        L.over(rim * 0.62, BODY_CREVICE)

        L.over(b_m, bottle_cyl(u, col(46, 102, 214), B_BLUE_HI, B_BLUE_SH, spec_amt=0.34))
        lab = b_m * soft(1.0 - hgt, 0.26) * soft(hgt - 3.85, 0.26) * (np.abs(u) < 0.94)
        L.over(lab, bottle_cyl(u, B_WHITE, B_SPEC, mix(B_WHITE, BODY_DARK, 0.38), spec_amt=0.05))
        stripe = lab * soft(1.95 - hgt, 0.25) * soft(hgt - 2.80, 0.25)
        L.over(stripe, bottle_cyl(u, col(46, 102, 214), B_BLUE_HI, B_BLUE_SH, spec_amt=0.05))
        L.over(col_m, bottle_cyl(np.clip(dx / 1.65, -1.0, 1.0), B_WHITE, B_SPEC, BODY_MID, spec_amt=0.14))
        L.over(bulb_m, bottle_cyl(np.clip(dx / 1.40, -1.0, 1.0), col(54, 48, 44), col(138, 130, 118), col(32, 28, 24), spec_amt=0.14))
        bhl = bulb_m * np.exp(-(((dx + 0.45) / 0.42) ** 2 + ((Y - (b_cy - 0.35)) / 0.45) ** 2))
        L.over(bhl * 0.55, B_SPEC)
        hl = b_m * np.exp(-(((dx + 1.25) / 0.50) ** 2 + ((hgt - 4.75) / 0.78) ** 2))
        L.over(hl * 0.92, B_SPEC)

    else:
        # painkiller: white tub with vivid green cap and green label band
        prof = [(0.0, 3.15), (0.4, 3.45), (6.25, 3.45), (6.55, 3.25)]
        hw = half_width(prof, hgt)
        b_m = inner_m * soft(np.abs(dx) - hw, 0.34) * (hw > 0.1)
        u = np.where(hw > 0.1, dx / np.maximum(hw, 0.1), 0.0)
        cap_m = inner_m * rbox(X, Y, cx - 3.75, sy_ic - 8.85, cx + 3.75, sy_ic - 6.45, 0.70, 0.28)
        full_m = np.maximum(b_m, cap_m)

        rim = np.clip(blur(full_m, 0.42) * 1.8 - full_m, 0.0, 1.0) * inner_m
        L.over(rim * 0.65, BODY_CREVICE)

        L.over(b_m, bottle_cyl(u, B_WHITE, B_SPEC, mix(B_WHITE, BODY_DARK, 0.44), spec_amt=0.14))
        band = b_m * soft(1.95 - hgt, 0.26) * soft(hgt - 4.45, 0.26) * (np.abs(u) < 0.97)
        L.over(band, bottle_cyl(u, col(54, 182, 92), B_GREEN_HI, B_GREEN_SH, spec_amt=0.14))
        L.over(b_m * np.exp(-((hgt - 6.15) / 0.42) ** 2) * 0.45, BODY_CREVICE)
        cu = np.clip(dx / 3.75, -1.0, 1.0)
        L.over(cap_m, bottle_cyl(cu, col(54, 182, 92), B_GREEN_HI, B_GREEN_SH, spec_amt=0.28))
        L.over(cap_m * line_h(Y, sy_ic - 6.65, 0.30) * 0.42, B_GREEN_SH)
        hl_c = cap_m * np.exp(-(((dx + 1.6) / 0.65) ** 2 + ((hgt - 7.8) / 0.55) ** 2))
        L.over(hl_c * 0.78, B_SPEC)


def cabinet_C(frame):
    ready = frame in (0, 1, 3, 4, 5)
    dosing = frame in (1, 3, 4, 5)
    pressed_btn = {3: 0, 4: 1, 5: 2}.get(frame, None)
    missing_shelf = {1: 1, 3: 0, 4: 1, 5: 2}.get(frame, None)

    L = Layer(W, H)
    X, Y = L.X, L.Y
    above_floor = (Y < FLOOR).astype(np.float32)

    tex_body, wear_hi, wear_lo = metal_panel_texture(X, Y, 211, amount=0.07)
    tex_base, b_whi, b_wlo = metal_panel_texture(X, Y, 223, amount=0.065)
    tex_ch, _, _ = metal_panel_texture(X, Y, 239, amount=0.04)

    # 1. floor contact shadow (strictly rows 124..129)
    draw_floor_shadow(L, X, Y)

    # 2. squarer boxy console warm-grey housing (x 4.3..83.7, NO side posts!)
    bx0, bx1, by0, by1 = 4.3, 83.7, 19.0, 117.2
    body_sdf = lambda px, py: top_rbox_sdf(px, py, bx0, by0, bx1, by1, 4.2, 1.4)
    b_rgb, b_d = shade_housing_panel(X, Y, body_sdf, bx0, by0, bx1, by1,
                                     tex_body, wear_hi, wear_lo, bevel=6.2, grime_seed=251)
    body = soft(b_d, 0.40) * above_floor
    L.over(body, b_rgb)

    # horizontal chrome trim bands across the console housing (replacing side posts)
    for band_y, band_hh in ((21.4, 1.25), (99.1, 1.05)):
        bm = body * soft(np.abs(Y - band_y) - band_hh, 0.34)
        bv = np.clip((Y - band_y) / band_hh, -1.0, 1.0)
        bu = np.clip((X - bx0) / (bx1 - bx0), 0.0, 1.0)
        L.over(body * np.exp(-((Y - (band_y + band_hh + 0.9)) / 1.1) ** 2) * 0.45, BODY_CREVICE)
        L.over(bm, chrome_cyl_shade(bv * 0.90, v_grad=bu * 0.25, tex=tex_ch))
        L.over(body * line_h(Y, band_y - band_hh - 0.35, 0.34) * 0.56, BODY_CREVICE)
        L.over(body * line_h(Y, band_y + band_hh + 0.42, 0.42) * 0.58, BODY_CREVICE)

    # slim vertical chrome edge-trim strips along left & right flanks of console
    for ex in (6.1, 81.9):
        vm = body * soft(np.abs(X - ex) - 1.35, 0.34) * soft(22.6 - Y, 0.35) * soft(Y - 115.6, 0.35)
        vu = np.clip((X - ex) / 1.35, -1.0, 1.0)
        vv = np.clip((Y - 22.6) / 93.0, 0.0, 1.0)
        in_x = ex + (2.0 if ex < CX else -2.0)
        L.over(body * np.exp(-((X - in_x) / 1.35) ** 2) * ((Y > 22.6) & (Y < 115.6)) * 0.42, BODY_CREVICE)
        L.over(vm, chrome_cyl_shade(vu * 0.92, v_grad=vv * 0.28, tex=tex_ch))
        in_c = ex + (1.65 if ex < CX else -1.65)
        L.over(body * line_v(X, in_c, 0.38) * ((Y > 22.6) & (Y < 115.6)) * 0.50, BODY_CREVICE)

    # 3. solid rounded base on floor y = 124 (NO legs)
    draw_solid_base(L, X, Y, above_floor, tex_base, b_whi, b_wlo, grime_seed=263,
                    base_x0=4.2, base_x1=83.8, base_y0=116.4, r_top=1.8)

    # 4. dome lamp mounted on a short polished chrome neck (y 0.5..19.2)
    draw_chrome_dome_lamp(L, X, Y, CX, dome_top=0.5, dome_y_base=14.4,
                          dome_rx=10.6, lens_cy=8.0, lens_r=5.2, ready=ready,
                          neck_y1=19.0)

    # 5. wide console glass window + glossy yellow ring (y 23.4..81.8)
    ring_w = 3.4
    gx0, gx1, gy0, gy1 = 16.0, 72.0, 26.8, 78.4     # 56.0 x 51.6 px opening
    glass_r = 3.2
    fx0, fx1, fy0, fy1 = gx0 - ring_w, gx1 + ring_w, gy0 - ring_w, gy1 + ring_w
    ring_r = glass_r + ring_w

    outer_sdf = lambda px, py: rbox_sdf(px, py, fx0, fy0, fx1, fy1, ring_r)
    outer_f_d = outer_sdf(X, Y)
    inner_g_d = rbox_sdf(X, Y, gx0, gy0, gx1, gy1, glass_r)
    outer_f = soft(outer_f_d, 0.38)
    inner_g = soft(inner_g_d, 0.38)
    ring_m = outer_f * (1.0 - inner_g)

    # AO & cast shadow of yellow frame onto console face
    L.over(soft(outer_f_d - 1.8, 1.5) * (1.0 - outer_f) * body * 0.40, BODY_CREVICE)
    L.over(rbox(X, Y, fx0 + 1.0, fy0 + 1.1, fx1 + 1.9, fy1 + 2.0, ring_r + 0.3, 1.1) * (1.0 - outer_f) * body * 0.52, BODY_CREVICE)

    shelves = (43.2, 60.4, 76.6)
    bxs = (27.4, 44.0, 60.6)
    draw_window_interior_and_glass(L, X, Y, inner_g, inner_g_d, gx0, gy0, gx1, gy1,
                                   shelves, (bxs, bxs, bxs),
                                   missing_shelf=missing_shelf,
                                   sy_scale=0.84, sx_scale=0.96)
    draw_yellow_ring(L, X, Y, ring_m, outer_sdf, ring_w, tex=tex_ch)

    # 6. sloped control strip below the window (y 82.5..97.9)
    sx0, sx1, sy0, sy1 = 9.4, 78.6, 82.5, 97.9
    # cast shadow underneath the overhanging sloped control ledge
    L.over(body * rbox(X, Y, sx0 + 0.5, sy1 - 0.5, sx1 + 1.2, sy1 + 2.0, 1.5, 0.9) * 0.54, BODY_CREVICE)
    strip_m = rbox(X, Y, sx0, sy0, sx1, sy1, 2.2, 0.36) * body
    su = np.clip((X - sx0) / (sx1 - sx0), 0.0, 1.0)
    sv = np.clip((Y - sy0) / (sy1 - sy0), 0.0, 1.0)
    slope_c = mix(BODY_BEVEL_HI, BODY_BR_DARK, np.clip(0.18 + 0.58 * sv + 0.28 * su, 0.0, 1.0))
    slope_c = slope_c * tex_body[..., None]
    slope_c = mix(slope_c, BODY_SPEC, np.exp(-((Y - (sy0 + 0.7)) / 0.75) ** 2) * (0.56 - 0.20 * su))
    slope_c = mix(slope_c, BODY_DARK, np.clip((sv - 0.84) / 0.16, 0.0, 1.0) * 0.68)
    L.over(strip_m, slope_c)

    # three raised beveled medicine push buttons matching C_BUTTONS exactly
    for kind, rect in enumerate(C_BUTTONS):
        draw_medicine_button(L, X, Y, rect, kind, pressed=(pressed_btn == kind), strip_clip=strip_m)

    # little round glowing green display on right side of the control strip
    dcx, dcy, dr_disp = 70.0, 90.2, 4.1
    dd = np.hypot(X - dcx, Y - dcy)
    L.over(strip_m * soft(dd - (dr_disp + 1.6), 0.8) * 0.44, BODY_CREVICE)
    d_bez = soft(dd - (dr_disp + 1.05), 0.34)
    d_scr = soft(dd - dr_disp, 0.34)
    d_ring = d_bez * (1.0 - d_scr)
    d_ru = np.clip(((X - dcx) * 0.68 + (Y - dcy) * 0.72) / (dr_disp + 1.05), -1.0, 1.0)
    L.over(d_ring, chrome_cyl_shade(d_ru))
    L.over(d_scr, SCR_DARK if ready else AMB_DARK)
    L.over(d_scr * np.clip((dd / dr_disp) ** 2.2, 0.0, 1.0) * 0.42, col(12, 26, 16) if ready else BODY_CREVICE)
    wave_y = dcy + 0.2 - 1.65 * np.exp(-((X - (dcx - 0.6)) / 0.75) ** 2) + 1.25 * np.exp(-((X - (dcx + 0.9)) / 0.7) ** 2)
    wave = d_scr * np.exp(-((Y - wave_y) / 0.56) ** 2) * (np.abs(X - dcx) < dr_disp - 0.6)
    if ready:
        L.over(d_scr * np.exp(-((dd / (dr_disp * 0.85)) ** 2)) * 0.42, SCR_GLOW)
        L.over(d_scr * blur(wave, 1.2) * 0.85, SCR_GLOW)
        L.over(wave, SCR_CORE)
        L.over(d_scr * soft(np.hypot(X - dcx, Y - (dcy + 2.3)) - 0.55, 0.3) * 0.90, SCR_PALE)
    else:
        L.over(d_scr * blur(wave, 0.9) * 0.32, AMB_DIM)
        L.over(wave * 0.75, AMB_CORE)
    L.over(d_scr * np.exp(-(((X - (dcx - 1.5)) / 1.0) ** 2 + ((Y - (dcy - 1.6)) / 0.75) ** 2)) * 0.52, GLASS_HI)

    # 7. red chute as a rounded hopper mouth with a glossy yellow rim (y 100.8..114.8)
    hy0, hy1 = 100.8, 114.8
    hw_top, hw_bot = 17.6, 13.8
    hop_outer_sdf = lambda px, py: hopper_sdf(px, py, CX, hy0, hy1, hw_top, hw_bot, r=4.2)
    hop_d = hop_outer_sdf(X, Y)
    hop_m = soft(hop_d, 0.40)

    # AO + cast shadow of protruding rounded hopper onto lower console apron
    L.over(body * soft(hop_d - 1.6, 1.4) * (1.0 - hop_m) * 0.40, BODY_CREVICE)
    L.over(body * soft(hopper_sdf(X - 1.1, Y - 1.4, CX, hy0, hy1, hw_top + 0.3, hw_bot + 0.3, r=4.3), 1.2) * (1.0 - hop_m) * 0.54, BODY_CREVICE)

    # glossy red 3D hopper scoop body
    h_cy = 0.5 * (hy0 + hy1)
    h_hy = 0.5 * (hy1 - hy0)
    h_ny = np.clip((Y - h_cy) / h_hy, -0.96, 0.96)
    h_nx = np.clip((X - CX) / hw_top, -0.96, 0.96) * 0.65
    h_nz = np.sqrt(np.clip(1.0 - np.minimum(h_nx * h_nx + h_ny * h_ny, 0.96), 0.04, 1.0))
    h_lit = h_nx * -0.44 + h_ny * -0.60 + h_nz * 0.67
    hx_h, hy_h, hz_h = -0.44, -0.60, 1.67
    hn_h = np.hypot(np.hypot(hx_h, hy_h), hz_h)
    h_spec = np.clip((h_nx * hx_h + h_ny * hy_h + h_nz * hz_h) / hn_h, 0.0, 1.0)

    hop_col = mix(RED_DEEP, RED_DARK, np.clip((h_lit + 0.46) / 0.46, 0.0, 1.0))
    hop_col = mix(hop_col, RED_MID, np.clip((h_lit + 0.05) / 0.52, 0.0, 1.0))
    hop_col = mix(hop_col, RED_HI, np.clip((h_lit - 0.34) / 0.48, 0.0, 1.0))
    hop_col = mix(hop_col, RED_SPEC, (h_spec ** 18.0) * 0.88 + (h_spec ** 5.0) * 0.14)
    hop_col = mix(hop_col, RED_DEEP, np.clip(1.0 - np.clip(-hop_d, 0.0, 1.1) / 1.1, 0.0, 1.0) * 0.46)
    L.over(hop_m, hop_col)

    # glossy yellow rim ringing the rounded hopper mouth
    rim_outer_sdf = lambda px, py: hopper_sdf(px, py, CX, hy0 + 2.2, hy1 - 0.6, hw_top - 2.6, hw_bot - 2.2, r=3.6)
    mouth_inner_sdf = lambda px, py: hopper_sdf(px, py, CX, hy0 + 4.0, hy1 - 2.6, hw_top - 4.7, hw_bot - 4.3, r=2.3)
    rim_o_m = soft(rim_outer_sdf(X, Y), 0.36)
    mouth_m = soft(mouth_inner_sdf(X, Y), 0.36)
    hop_rim_m = rim_o_m * (1.0 - mouth_m)

    # mouth cavity interior with curved inner chute ramp & recess AO
    m_depth = np.clip((Y - (hy0 + 4.0)) / max((hy1 - 2.6) - (hy0 + 4.0), 1.0), 0.0, 1.0)
    L.over(mouth_m, mix(col(48, 24, 18), col(84, 50, 36), m_depth ** 0.85))
    L.over(mouth_m * np.exp(-((Y - (hy1 - 4.4)) / 1.2) ** 2) * 0.24, col(146, 102, 74))
    L.over(mouth_m * np.clip(1.0 - (Y - (hy0 + 4.0)) / 2.6, 0.0, 1.0) ** 1.4 * 0.54, col(34, 16, 12))

    if dosing:
        glow_in = blur(soft(hopper_sdf(X, Y, CX, hy0 + 5.0, hy1 - 3.0, hw_top - 5.8, hw_bot - 5.4, r=1.8), 0.5), 1.25)
        L.over(mouth_m * glow_in * 0.92, col(176, 244, 162))
        core_in = blur(soft(hopper_sdf(X, Y, CX, hy0 + 5.8, hy1 - 3.4, hw_top - 7.4, hw_bot - 7.0, r=1.4), 0.4), 0.65)
        L.over(mouth_m * core_in * 0.78, col(236, 254, 224))

    # shadow under yellow rim on red hopper + glossy 3D yellow rim itself
    L.over(hop_m * soft(rim_outer_sdf(X - 0.5, Y - 0.7), 0.6) * (1.0 - rim_o_m) * 0.48, RED_DEEP)
    draw_yellow_ring(L, X, Y, hop_rim_m, rim_outer_sdf, ring_w=2.1)

    if dosing:
        L.over(hop_rim_m * np.clip((Y - (hy1 - 3.4)) / 2.6, 0.0, 1.0) * 0.52, col(224, 254, 212))
        spill = blur(mouth_m, 1.5) * (1.0 - mouth_m) * body
        L.over(spill * 0.22, col(176, 244, 162))

    # 8. polished brass bolts at the four corners of the console housing
    for bx_bolt, by_bolt in ((11.2, 26.0), (76.8, 26.0), (13.4, 108.4), (74.6, 108.4)):
        draw_brass_bolt(L, X, Y, bx_bolt, by_bolt, r=2.05)

    return L.image()


VARIANTS = {
    'A': cabinet_A,
    'B': cabinet_B,
    'C': cabinet_C,
}

VARIANT_FRAMES = {
    'A': 3,
    'B': 3,
    'C': 6,
}


def cabinet(frame, variant='C'):
    """Render one 88 x 130 RGBA frame for variation 'A', 'B', or 'C'."""
    return VARIANTS[variant.upper()](frame)


def make_preview_sheet(rows, bg=(214, 171, 87, 255), scale=3):
    """Compose rows of frames on #D6AB57 and enlarge with NEAREST."""
    pad = 10
    n_rows = len(rows)
    max_cols = max(len(r) for r in rows)
    sw = W * max_cols + pad * (max_cols + 1)
    sh = H * n_rows + pad * (n_rows + 1)
    sheet = Image.new('RGBA', (sw, sh), bg)
    for r, frames in enumerate(rows):
        for i, im in enumerate(frames):
            sheet.alpha_composite(im, (pad + i * (W + pad), pad + r * (H + pad)))
    return sheet.resize((sw * scale, sh * scale), Image.NEAREST)


if __name__ == '__main__':
    out = sys.argv[1]
    mode = sys.argv[2] if len(sys.argv) > 2 else 'C'  # the owner's choice
    os.makedirs(out, exist_ok=True)

    if mode.lower() == 'all':
        all_rows = []
        for v in ('A', 'B', 'C'):
            frames = [cabinet(k, v) for k in range(VARIANT_FRAMES[v])]
            write_png(os.path.join(out, f'zmcl-{v}.png'), frames)
            all_rows.append(frames)
        make_preview_sheet(all_rows).save(os.path.join(out, 'cabinet-sheet-all.png'))
        print('C_BUTTONS:', C_BUTTONS)
    else:
        v = mode.upper()
        if v not in VARIANTS:
            raise SystemExit(f"Unknown variation {mode!r}; expected A, B, C, or all")
        frames = [cabinet(k, v) for k in range(VARIANT_FRAMES[v])]
        write_png(os.path.join(out, 'zmcl.png'), frames)
        make_preview_sheet([frames]).save(os.path.join(out, 'cabinet-sheet.png'))
        if v == 'C':
            print('C_BUTTONS:', C_BUTTONS)

    print('wrote', out)
