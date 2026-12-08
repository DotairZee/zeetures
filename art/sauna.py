"""The steam sauna's own pictures (owner, 2026-12-06; additions/sauna.cos).

The old riveted iron sphere in the background west of the incubator room
(world x ~590-1050, its floor y 1840) becomes a steam sauna. These are the
pictures drawn from scratch for it (by the image generator, from the owner's
approved draft animation, and here): they ship in art/sprites. The pictures
cut from the game's own background (the valve wheels that turn, the railing
in front of them, the sphere's shell drawn over a creature inside) are made
on the player's machine instead: src/openc2e/madeart/sauna.cpp.

    python3 art/sauna.py PARTS_DIR

PARTS_DIR holds the draft's parts (2x scale, the draft's canvas being world
(500,1464)-(1188,1848) at twice size) and parts_anchors.json. Writes:

  zsah  the iris hatch under the sphere, 9 frames, closed (0) to open (8)
  zslp  the lift's platform
  zsls  the lift's post, 29 frames, by the platform's height (see POST_*)
  zslb  the lift's base on the floor: 0 the lift down (hidden behind the
        platform), 1 the lift moving
  zsub  the backdrop under the sphere, behind the lift
  zspg  the porthole's warm glow (0) and hot glow (1), the glass only
  zspp  the porthole's pane in front of a creature inside: 0 a line of
        reflected light, dithered; 1-6 fogging up, a white dither over the
        glass that leaves the line showing
  zsvh  the hub behind the bottom valve's wheel
  zswh  the hubs behind the two walkway valves' wheels
  zsst  a puff of steam, 8 frames: grows, then thins away (dithered)
  zssb  a small blast of steam from a valve, 6 frames (dithered)
  zssj  a jet of steam shooting down from the bottom valve, 6 frames

Everything that lets the background through partly is a checkerboard
dither (owner, 2026-12-06: "checkered transparent"): a pixel is wholly
there or not at all.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, PngImagePlugin

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "sprites")

# the draft's canvas: world (500, 1464) at twice size
CX0, CY0 = 500, 1464

# the porthole's glass (canvas)
GLASS = dict(cx=371.5, cy=254.0, rx=39.5, ry=56.5, angle=17.0)
# the iris opening (canvas)
HATCH_CX, HATCH_CY, HATCH_RX, HATCH_RY = 538.5, 557.0, 107.0, 27.5
# the lift: the platform's top at world y 1830 lowered, 1718 raised; the
# post stands in the base at world y 1826
PLAT_W = 196  # (canvas)
PLAT_LOW, PLAT_HIGH = 1830, 1718
POST_BOT = 1826
POST_STEP = 4  # world px a frame
POST_W = 22
# where sauna.cos puts the lift's picture (lowered) and its base (world)
LIFT_X, LIFT_REST_Y = 720, 1826
BASE_X, BASE_Y = 735, 1816

BAYER4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])


def save(name, frames):
    w, h = frames[0].size
    sheet = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for k, f in enumerate(frames):
        assert f.size == (w, h), (name, f.size, (w, h))
        sheet.paste(f, (0, k * h))
    info = PngImagePlugin.PngInfo()
    info.add_text("openc2e-frames", str(len(frames)))
    sheet.save(os.path.join(OUT, name + ".png"), pnginfo=info)
    print(name, w, h, len(frames))


def half(im):
    """2x canvas art to world scale, its edge made hard (a pixel is there or
    not)"""
    a = np.array(im.convert("RGBA")).astype(float)
    # (premultiplied, so transparent black does not darken the edges)
    a[..., :3] *= a[..., 3:4] / 255.0
    p = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA").resize((im.width // 2, im.height // 2), Image.BOX)
    b = np.array(p).astype(float)
    al = b[..., 3:4]
    b[..., :3] = np.where(al > 0, b[..., :3] * 255.0 / np.maximum(al, 1), 0)
    b[..., 3] = np.where(b[..., 3] >= 128, 255, 0)
    return Image.fromarray(np.clip(b, 0, 255).astype(np.uint8), "RGBA")


def region(part, anchors, x0, y0, w, h):
    """a part placed on a transparent canvas region (canvas coordinates,
    even, so it halves onto whole world pixels)"""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    a = anchors[part]
    im.alpha_composite(Image.open(os.path.join(PARTS, part + ".png")).convert("RGBA"), (a["x"] - x0, a["y"] - y0))
    return im


def checker(w, h, parity=0, ox=0, oy=0):
    yy, xx = np.mgrid[0:h, 0:w]
    return ((xx + ox + yy + oy) % 2) == parity


def bayer_on(w, h, level, ox=0, oy=0):
    """the pixels of an ordered dither at level 0..1 (of all pixels)"""
    yy, xx = np.mgrid[0:h, 0:w]
    return BAYER4[(yy + oy) % 4, (xx + ox) % 4] < level * 16


def dithered(rgba, density, parity=0, ox=0, oy=0):
    """steam: wherever it is thick enough, on one parity of a checkerboard,
    thinned by density (0..1) with an ordered dither"""
    a = np.array(rgba).astype(int)
    w, h = rgba.size
    keep = (a[..., 3] >= 90) & checker(w, h, parity, ox, oy)
    # thinner where the puff is faint, and by density
    lv = np.clip(a[..., 3] / 255.0 * 1.3, 0, 1) * density
    yy, xx = np.mgrid[0:h, 0:w]
    keep &= BAYER4[((yy + oy) // 2) % 4, ((xx + ox) // 2) % 4] < lv * 16
    out = np.zeros_like(a)
    out[..., :3] = np.clip(a[..., :3] * 0.6 + 255 * 0.4, 0, 255)  # (light: steam)
    out[..., 3] = np.where(keep, 255, 0)
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def hatch(anchors):
    """the iris: the closed iron cap crossfading to the open ring, and the warm
    interior growing in the opening (the draft's render_hatch, without its
    light spill)"""
    x0, y0, w, h = 392, 510, 292, 100
    hc = np.array(region("hatch_closed", anchors, x0, y0, w, h)).astype(float)
    ho = np.array(region("hatch_open", anchors, x0, y0, w, h)).astype(float)
    frames = []
    for k in range(9):
        t = k / 8.0
        rim = min(1.0, t * 1.25)
        im = np.clip(hc * (1 - rim) + ho * rim, 0, 255)
        if t > 0:
            scale = 0.05 + 0.95 * (t ** 0.85)
            orx, ory = (HATCH_RX + 1) * scale, (HATCH_RY + 1) * scale
            ly, lx = np.mgrid[0:h, 0:w].astype(float)
            lx += x0
            ly += y0
            r = np.hypot((lx - HATCH_CX) / max(orx, 1), (ly - HATCH_CY) / max(ory, 1))
            ova = np.clip((1.02 - r) / 0.06, 0, 1) * min(1.0, t * 3.2)
            ny = (ly - (HATCH_CY - ory)) / max(2 * ory, 1)
            shade = np.clip(1 - 0.30 * r ** 2.2, 0.62, 1)
            vert = np.clip(0.84 + 0.22 * (1 - np.abs(ny - 0.62) * 1.4), 0.72, 1.06)
            R = np.clip(255 * shade * vert, 0, 255)
            G = np.clip((132 + 52 * (1 - 0.45 * r) * (0.35 + 0.65 * ny)) * shade, 0, 255)
            B = np.clip((34 + 30 * (1 - r) * (0.25 + 0.75 * ny)) * shade, 0, 255)
            for c, v in enumerate((R, G, B)):
                im[..., c] = im[..., c] * (1 - ova) + v * ova
            im[..., 3] = np.maximum(im[..., 3], ova * 255)
        frames.append(half(Image.fromarray(im.astype(np.uint8), "RGBA")))
    save("zsah", frames)


def lift(anchors):
    raw = Image.open(os.path.join(PARTS, "lift_platform.png")).convert("RGBA")
    bbox = raw.getbbox()
    raw = raw.crop(bbox)
    plat = raw.resize((PLAT_W, max(1, round(raw.height * PLAT_W / raw.width))), Image.LANCZOS)
    # (even sizes, to halve cleanly)
    pw, ph = plat.width + plat.width % 2, plat.height + plat.height % 2
    p2 = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
    p2.alpha_composite(plat)
    p1 = half(p2)
    save("zslp", [p1])
    # the post, from the platform's underside (12 px above its foot) to the base
    post = Image.open(os.path.join(PARTS, "lift_post.png")).convert("RGBA")
    post = post.crop(post.getbbox())
    tops = list(range(PLAT_HIGH, PLAT_LOW + 1, POST_STEP))
    longest = POST_BOT - (PLAT_HIGH + p1.height - 12)
    frames = []
    for top in tops:
        f = Image.new("RGBA", (POST_W, longest), (0, 0, 0, 0))
        length = POST_BOT - (top + p1.height - 12)
        if length > 2:
            s = half(post.resize((POST_W * 2, length * 2), Image.LANCZOS))
            f.alpha_composite(s, (0, longest - length))
        frames.append(f)
    save("zsls", frames)
    print("  platform", p1.size, "post frames for tops", tops[0], "..", tops[-1], "height", longest)
    # the base: 0 while the lift is down, only what the lowered platform
    # covers (nothing shows: its collar stood above the platform's back rim;
    # owner, 2026-12-07), 1 once the lift moves, all of it
    base = half(region("lift_base", anchors, 470, 704, 142, 60))
    covered = Image.new("RGBA", base.size, (0, 0, 0, 0))
    covered.alpha_composite(p1, (LIFT_X - BASE_X, LIFT_REST_Y - BASE_Y))
    cut = np.array(base)
    cut[..., 3] = np.where(np.array(covered)[..., 3] > 0, cut[..., 3], 0)
    save("zslb", [Image.fromarray(cut, "RGBA"), base])
    save("zsub", [half(region("underside_backdrop", anchors, 416, 578, 210, 178))])


def glass_mask(x0, y0, w, h, shrink=0.0):
    g = GLASS
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    # (world pixel centres, in canvas units)
    xx = (xx + 0.5) * 2 + x0
    yy = (yy + 0.5) * 2 + y0
    a = math.radians(g["angle"])
    dx, dy = xx - g["cx"], yy - g["cy"]
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    return (u / (g["rx"] - shrink)) ** 2 + (v / (g["ry"] - shrink)) ** 2 <= 1.0


def porthole(anchors):
    x0, y0, w, h = 304, 180, 118, 146
    # (a little past the glass's edge: no green of the old glass left)
    m = glass_mask(x0, y0, w // 2, h // 2, shrink=-4.0)
    frames = []
    for part in ("porthole_warm", "porthole_hot"):
        im = np.array(half(region(part, anchors, x0, y0, w, h)))
        im[..., 3] = np.where(m & (im[..., 3] > 0), 255, 0)
        # (where the draft left the glass bare, its warm colour)
        bare = m & (np.array(half(region(part, anchors, x0, y0, w, h)))[..., 3] == 0)
        im[bare] = (226, 140, 58, 255) if part == "porthole_warm" else (245, 120, 40, 255)
        frames.append(Image.fromarray(im, "RGBA"))
    save("zspg", frames)
    # the pane: a line of reflected light along the glass's upper left, and fog
    W, H = w // 2, h // 2
    # (2 px past the glass all round, over the rim's inner edge: owner, 2026-12-07)
    inner = glass_mask(x0, y0, W, H, shrink=-3.0)
    g = GLASS
    a = math.radians(g["angle"])
    line = np.zeros((H, W), bool)
    for k in range(400):
        th = math.radians(200 + 70 * k / 399)
        for s in (0.70, 0.74, 0.78):
            u, v = g["rx"] * s * math.cos(th), g["ry"] * s * math.sin(th)
            cx = g["cx"] + u * math.cos(a) - v * math.sin(a)
            cy = g["cy"] + u * math.sin(a) + v * math.cos(a)
            px, py = int((cx - x0) / 2), int((cy - y0) / 2)
            if 0 <= px < W and 0 <= py < H:
                line[py, px] = True
    # (the world pixel at the sprite's corner, 652,1554, is even: parity 0 is
    # the same squares wherever it is drawn)
    line &= checker(W, H, 0) & inner
    fogsq = checker(W, H, 1) & inner
    frames = []
    for k in range(7):
        im = np.zeros((H, W, 4), np.uint8)
        # (the ordered dither counted along the fog's own squares, every other
        # pixel of a row, so that each level thins them evenly)
        yy, xx = np.mgrid[0:H, 0:W]
        fog = fogsq & (BAYER4[yy % 4, (xx // 2) % 4] < k / 6.0 * 16)
        im[fog] = (232, 236, 240, 255)
        im[line] = (255, 255, 255, 255)
        frames.append(Image.fromarray(im, "RGBA"))
    save("zspp", frames)


def hubs(anchors):
    save("zsvh", [half(region("valve_bottom_hub", anchors, 620, 588, 70, 68))])
    save("zswh", [half(region("valve_walkway_hubs", anchors, 632, 282, 122, 78))])


def steam():
    puff = Image.open(os.path.join(PARTS, "steam_puff_1.png")).convert("RGBA")
    puff = puff.crop(puff.getbbox())
    W, H = 64, 72
    frames = []
    for k in range(8):
        s = 0.35 + 0.65 * min(1.0, k / 5.0)
        dens = 1.0 if k < 5 else (8 - k) / 4.0
        p = puff.resize((max(1, int(W * s)), max(1, int(H * s))), Image.LANCZOS)
        f = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        f.alpha_composite(p, ((W - p.width) // 2, H - p.height))
        frames.append(dithered(f, dens))
    save("zsst", frames)
    # a small blast from a valve
    W, H = 30, 30
    frames = []
    for k in range(6):
        s = 0.3 + 0.7 * min(1.0, k / 3.0)
        dens = 1.0 if k < 3 else (6 - k) / 3.5
        p = puff.resize((max(1, int(W * s)), max(1, int(H * s))), Image.LANCZOS)
        f = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        f.alpha_composite(p, ((W - p.width) // 2, (H - p.height) // 2))
        frames.append(dithered(f, dens))
    save("zssb", frames)
    # the jet down from the bottom valve: the wisp turned to point down,
    # growing from its top
    wisp = Image.open(os.path.join(PARTS, "steam_wisp.png")).convert("RGBA")
    wisp = wisp.crop(wisp.getbbox()).rotate(180, expand=True)
    W, H = 26, 56
    frames = []
    for k in range(6):
        grow = min(1.0, (k + 1) / 4.0)
        dens = 1.0 if k < 4 else (6 - k) / 2.5
        p = wisp.resize((W, max(1, int(H * grow))), Image.LANCZOS)
        f = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        f.alpha_composite(p, (0, 0))
        # (thicker than the wisp, which is faint)
        a = np.array(f)
        a[..., 3] = np.clip(a[..., 3].astype(int) * 3, 0, 255)
        frames.append(dithered(Image.fromarray(a, "RGBA"), dens))
    save("zssj", frames)


if __name__ == "__main__":
    PARTS = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "sauna_parts")
    anchors = json.load(open(os.path.join(PARTS, "parts_anchors.json")))
    hatch(anchors)
    lift(anchors)
    porthole(anchors)
    hubs(anchors)
    steam()
