"""Draw Zeetures's own medicines: cough syrup, fever drops, and a painkiller
(owner, 2026-12-02, from a player's stream: bring back Creatures 1's cough,
fever, and pain medicines; creatures/Medicine.h, additions/medicines.cos).

Three small bottles in the plain, friendly look of the game's medicines (a
little glass and a bright label), each told apart by shape and colour:
  0 cough syrup: a round-shouldered amber bottle of dark red syrup, a cream
    label with a red band and a drop, a black screw cap
  1 fever drops: a short cobalt-blue dropper bottle, a white collar and a
    black rubber bulb, a white label with a blue band and a thermometer
  2 painkiller: a white tub of tablets with a green cap, its label banded
    in green with a cross
Each is drawn from one outline in design units (16 x 24, the size of the
game's own medicine bottles) at two scales: the bottle in the world
(zmdb.png, 16 x 24, one picture each, standing on its frame's bottom edge)
and the Doctor shelf's picture (zmdp.png, 40 x 60, the same three).

PNG with real transparency (see lift.py). Drawn from scratch at 4x (no game
pixels are read or copied), so the output can ship with the project.

    python3 medicines.py OUT_DIR

writes OUT_DIR/zmdb.png and OUT_DIR/zmdp.png, with a preview sheet.
"""
import sys
import os
import numpy as np
from PIL import Image
from lift import Layer, blur, mix, cyl_light, write_png

DW, DH = 16, 24              # design units: the bottle in the world

WHITE = np.array([255, 255, 255], np.float32)
BLACK = np.array([26, 26, 30], np.float32)


def col(*c):
    return np.array(c, np.float32)


# ---- the three bottles: outline (half-width by height, design units from
# the bottom), materials, label ---------------------------------------------
BOTTLES = [
    dict(  # cough syrup
        body=[(0.0, 5.6), (0.6, 6.0), (11.0, 6.0), (13.0, 5.0), (14.6, 2.6), (16.0, 2.3)],
        glass=col(150, 82, 22), glass_a=0.92, liquid=col(120, 22, 26), fill=12.4,
        cap=(16.0, 19.2, 2.8), cap_col=BLACK, ridges=True,
        label=(2.6, 10.0), label_col=col(244, 232, 204), band=col(204, 44, 44), icon='drop',
    ),
    dict(  # fever drops
        body=[(0.0, 4.4), (0.5, 4.8), (8.6, 4.8), (10.2, 3.6), (11.4, 1.9), (12.2, 1.8)],
        glass=col(30, 70, 168), glass_a=0.9, liquid=col(150, 196, 236), fill=7.6,
        cap=(12.2, 14.2, 2.3), cap_col=col(236, 238, 240), ridges=True,
        bulb=(14.2, 20.4, 1.7), bulb_col=col(34, 30, 32),
        label=(1.6, 7.0), label_col=col(250, 250, 252), band=col(52, 120, 220), icon='thermometer',
    ),
    dict(  # painkiller
        body=[(0.0, 6.4), (0.5, 6.8), (10.4, 6.8), (10.8, 6.6)],
        glass=col(238, 238, 234), glass_a=1.0, liquid=None, fill=0,
        cap=(10.6, 13.8, 7.0), cap_col=col(48, 168, 88), ridges=True,
        label=(2.2, 8.8), label_col=col(252, 252, 250), band=col(48, 168, 88), icon='cross',
    ),
]


def half_width(profile, h):
    """The outline's half-width at height h (linear between points), 0 past it."""
    hs = np.array([p[0] for p in profile], np.float32)
    ws = np.array([p[1] for p in profile], np.float32)
    w = np.interp(h, hs, ws)
    return np.where((h >= hs[0]) & (h <= hs[-1]), w, 0.0)


def bottle(spec, w, h, k):
    """Bottle `spec` in a w x h picture, k pixels to a design unit, standing
    on the bottom edge, centred."""
    L = Layer(w, h)
    X, Y = L.X, L.Y
    cx = w / 2
    hgt = (h - Y) / k                     # design height above the bottom edge
    dx = (X - cx) / k                     # design distance from the middle

    # the body (glass or plastic)
    hw = half_width(spec['body'], hgt)
    inside = np.abs(dx) - hw
    body = np.clip(0.5 - inside * k / 0.7, 0, 1) * (hw > 0)
    u = np.where(hw > 0, dx / np.maximum(hw, 1e-3), 0)
    L.over(body * spec['glass_a'], cyl_light(u, spec['glass'], amb=0.5, spec=0.35, shine=14))

    # what is inside, seen through the glass
    if spec['liquid'] is not None:
        wall = 0.75
        liq = np.clip(0.5 - (np.abs(dx) - (hw - wall)) * k / 0.7, 0, 1) * (hgt > 0.6) * (hgt < spec['fill']) * (hw > wall)
        L.over(liq * 0.85, cyl_light(u, spec['liquid'], amb=0.55, spec=0.0))
        # the surface, a thin brighter line
        L.over(liq * np.exp(-((hgt - spec['fill'] + 0.35) / 0.3) ** 2) * 0.6, mix(spec['liquid'], WHITE, 0.4))

    # the label: a wrapped band, its colour stripe, and an icon
    y0, y1 = spec['label']
    lab = body * np.clip(0.5 - (np.maximum(y0 - hgt, hgt - y1)) * k / 0.6, 0, 1) * (np.abs(u) < 0.97)
    L.over(lab, cyl_light(u, spec['label_col'], amb=0.62, spec=0.15, shine=10))
    bh = (y1 - y0) * 0.22
    stripe = lab * np.clip(0.5 - (np.abs(hgt - (y1 - bh * 0.9)) - bh / 2) * k / 0.6, 0, 1)
    L.over(stripe, cyl_light(u, spec['band'], amb=0.6, spec=0.1))
    stripe2 = lab * np.clip(0.5 - (np.abs(hgt - (y0 + bh * 0.6)) - bh / 4) * k / 0.6, 0, 1)
    L.over(stripe2, cyl_light(u, spec['band'], amb=0.6, spec=0.1))
    # the icon in the middle of the label
    ic = (y0 + y1) / 2 - bh * 0.15
    s = (y1 - y0) * 0.2
    if spec['icon'] == 'drop':
        # a drop: a circle with a point above it
        r = np.hypot(dx, (hgt - (ic - s * 0.3)))
        tip = (np.abs(dx) < (ic + s * 1.3 - hgt) * 0.55) & (hgt > ic - s * 0.3) & (hgt < ic + s * 1.3)
        m = np.maximum(np.clip(0.5 - (r - s * 0.75) * k / 0.6, 0, 1), tip.astype(np.float32))
        L.over(lab * m, spec['band'])
    elif spec['icon'] == 'thermometer':
        stem = np.clip(0.5 - (np.abs(dx) - s * 0.22) * k / 0.6, 0, 1) * (hgt > ic - s * 0.6) * (hgt < ic + s * 1.4)
        ball = np.clip(0.5 - (np.hypot(dx, hgt - (ic - s * 0.7)) - s * 0.5) * k / 0.6, 0, 1)
        L.over(lab * np.maximum(stem, ball), col(214, 48, 40))
    elif spec['icon'] == 'cross':
        a = np.clip(0.5 - (np.maximum(np.abs(dx) - s * 1.05, np.abs(hgt - ic) - s * 0.36)) * k / 0.6, 0, 1)
        b = np.clip(0.5 - (np.maximum(np.abs(dx) - s * 0.36, np.abs(hgt - ic) - s * 1.05)) * k / 0.6, 0, 1)
        L.over(lab * np.maximum(a, b), spec['band'])

    # a soft highlight down the glass's left side
    if spec['glass_a'] < 1:
        hl = body * np.exp(-((u + 0.55) / 0.13) ** 2) * (hgt > 1.0) * (hgt < spec['body'][-2][0] - 0.5)
        L.over(hl * 0.45, WHITE)

    # the cap (and the dropper's bulb)
    c0, c1, cw = spec['cap']
    cap = np.clip(0.5 - (np.maximum(np.abs(dx) - cw, np.maximum(c0 - hgt, hgt - c1))) * k / 0.6, 0, 1)
    cu = np.clip(dx / cw, -1, 1)
    L.over(cap, cyl_light(cu, spec['cap_col'], amb=0.5, spec=0.3, shine=12))
    if spec.get('ridges') and k >= 1.5:
        rid = cap * (0.5 + 0.5 * np.cos(dx * np.pi * 2.2 * (2.0 / max(cw, 1)))) * (hgt > c0 + 0.3) * (hgt < c1 - 0.3)
        L.over(rid * 0.25, BLACK)
    if 'bulb' in spec:
        b0, b1, bw = spec['bulb']
        mid = (b0 + b1) / 2
        e = np.hypot(dx / bw, (hgt - mid) / ((b1 - b0) / 2))
        bulb = np.clip(0.5 - (e - 1) * k * bw / 0.6, 0, 1) * (hgt > b0 - 0.2)
        L.over(bulb, cyl_light(np.clip(dx / bw, -1, 1), spec['bulb_col'], amb=0.55, spec=0.45, shine=16))

    # a faint dark outline, so it reads against any background
    a = L.a.copy()
    ring = np.clip(blur(a, 0.45) * 1.6 - a, 0, 1)
    out = Layer(w, h)
    out.over(ring * 0.55, col(30, 24, 20))
    out.over(L.a, L.rgb)
    return out.image()


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    world = [bottle(b, DW, DH, 1.0) for b in BOTTLES]
    shelf = [bottle(b, 40, 60, 2.5) for b in BOTTLES]
    write_png(os.path.join(out, 'zmdb.png'), world)
    write_png(os.path.join(out, 'zmdp.png'), shelf)
    sheet = Image.new('RGBA', (3 * 50 + 3 * 22 + 30, 70), (96, 112, 92, 255))
    x = 5
    for im in shelf:
        sheet.alpha_composite(im, (x, 5))
        x += 50
    for im in world:
        sheet.alpha_composite(im, (x, 65 - im.height))
        x += 22
    sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(os.path.join(out, 'medicines-sheet.png'))
    print('wrote', out)
