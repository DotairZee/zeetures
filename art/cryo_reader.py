"""The cryo cabinet's reader on the domed lab's green monitor (zcrt): the
outline of a real creature facing the viewer, over the reader's screen and
heart monitor (art/sprites/zcrb.png, our own, from art/cryo_cabinet.py).
Owner, 2026-12-11: the outlines come from the real creatures facing
forward: Hebe for norns, Bulbous for grendels, Worker for ettins (the
game's own breeds, slots h, a and a; additions/breed-names.txt). They are
traced on the player's own machine from their installed Creatures 2
(bring-your-own-data: only this recipe is part of the project, never the
game's pixels); madeart/cryo_reader.cpp makes exactly the same pictures in
the engine. Integer arithmetic only, so the two agree to the pixel.

How: each kind's adult body (stage 4, or the youngest stage below it the
game has) is put together as the engine draws a creature facing the camera
(each part's picture 8 hung from its parent's joint by the body data's ATT
points, in the engine's order for facing the camera; as the Breeder's
Kit's full-body preview), shrunk to fit 51 x 34 (a pixel is inside when at
least half of what it covers is), and drawn in green phosphor: a bright
1-pixel outline just inside the edge, the inside faintly shaded by the
creature's own lightness (so eyes and face read), a soft glow, the
screen's scanlines. On top, for a change being made: a scan line, a part
flashing (head, arms, legs, then body), static with torn rows, a ripple,
a bright flash settling back.

Pictures (59 x 51, as before): 0-3 idle; norn 4-23, ettin 24-43, grendel
44-63, each 8 of a slow steady heartbeat (a gentle breathing glow) and 12 of
a change being made (12 tick cycle):
  0-3  scan line at rows 7, 16, 26, 34; flashing head, arms, legs, body
  4-6  static and torn rows, scan line at 28, 18, 10
  7-9  ripple (sideways wobble), scan line at 12, 22, 30; flashing head,
       arms, legs
  10   bright flash, scan line at 20
  11   settling back

    python3 cryo_reader.py C2_DIR OUT_DIR [ZCRB_PNG]

writes OUT_DIR/zcrt.png (64 frames stacked, openc2e-frames 64).
"""
import os
import sys
import struct
import numpy as np
from PIL import Image, PngImagePlugin

W1, H1 = 59, 51
BOX_X0, BOX_X1, BOX_Y0, BOX_Y1 = 4, 55, 3, 37      # where the creature fits
KINDS = (("norn", 0, "h"), ("ettin", 2, "a"), ("grendel", 1, "a"))  # genus digit, breed slot
STAGE = 4
FRAME = 8        # each part's picture toward the camera

# the engine's tables (SkeletalCreature.cpp): part letter, parent, which of
# the parent's points it hangs from; the order parts are drawn facing the
# camera
PARTS = (("b", -1, -1), ("a", 0, 0), ("c", 0, 1), ("f", 0, 2), ("i", 0, 3), ("k", 0, 4), ("m", 0, 5),
         ("d", 2, 1), ("g", 3, 1), ("j", 4, 1), ("l", 5, 1), ("e", 7, 1), ("h", 8, 1), ("n", 6, 1))
FRONT = (6, 13, 2, 4, 9, 5, 3, 7, 8, 10, 0, 11, 12, 1)
RANK = {p: r for r, p in enumerate(FRONT)}
# the part groups that flash: 0 head, 1 arms, 2 legs, 3 body (and tail)
GROUP = (3, 0, 2, 2, 1, 1, 3, 2, 2, 1, 1, 2, 2, 3)

BREATH = (241, 255, 261, 255, 241, 226, 220, 226)   # steady: 256 x (0.94 + 0.08 sin)
WAVE = (0, 35, 58, 63, 48, 18, -18, -48, -63, -58, -35)  # 64 sin, 11 rows a wave
TEARS = (-4, -3, 3, 4)


class Rng:
    """A plain 31-bit LCG (the same in madeart/cryo_reader.cpp)."""

    def __init__(self, seed):
        self.s = seed

    def __call__(self):
        self.s = (self.s * 1103515245 + 12345) % 2147483648
        return self.s >> 16


def listing(c2, folder):
    d = os.path.join(c2, folder)
    return {f.lower(): os.path.join(d, f) for f in os.listdir(d)} if os.path.isdir(d) else {}


def read_s16(path):
    """Every frame: (w, h, rgb list, opaque list), as madeart gameSprite."""
    d = open(path, "rb").read()
    flags, n = struct.unpack_from("<IH", d, 0)
    out = []
    for i in range(n):
        off, w, h = struct.unpack_from("<IHH", d, 6 + 8 * i)
        v = np.frombuffer(d, "<u2", w * h, off).reshape(h, w).astype(np.int64)
        if flags & 1:
            rgb = np.dstack([((v >> 11) & 31) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3])
        else:
            rgb = np.dstack([((v >> 10) & 31) << 3, ((v >> 5) & 31) << 3, (v & 31) << 3])
        out.append((rgb, v != 0))
    return out


def read_att(path):
    """The ATT file's rows of numbers (blank lines skipped)."""
    rows = []
    for line in open(path, "rb").read().decode("latin-1").splitlines():
        nums = line.split()
        if nums:
            rows.append([int(x) for x in nums])
    return rows


def creature(c2, genus, slot):
    """The kind's body facing the camera, shrunk: (inside, group, shade)
    arrays th x tw, or None if the game lacks its body or head."""
    images, body = listing(c2, "Images"), listing(c2, "Body Data")
    pics, atts = [None] * 14, [None] * 14
    for i, (letter, _, _) in enumerate(PARTS):
        for st in range(STAGE, -1, -1):
            stem = f"{letter}{genus}{st}{slot}"
            if stem + ".s16" not in images or stem + ".att" not in body:
                continue
            fr, at = read_s16(images[stem + ".s16"]), read_att(body[stem + ".att"])
            if len(fr) > FRAME and len(at) > FRAME and len(at[FRAME]) >= 2:
                pics[i], atts[i] = fr[FRAME], at[FRAME]
                break
    if pics[0] is None or pics[1] is None:
        return None
    x, y = [0] * 14, [0] * 14
    have = [p is not None for p in pics]
    for i, (_, parent, order) in enumerate(PARTS):
        if parent < 0 or not have[i]:
            continue
        pa = atts[parent]
        if not have[parent] or len(pa) < order * 2 + 2:
            have[i] = False
            continue
        x[i] = x[parent] + pa[order * 2] - atts[i][0]
        y[i] = y[parent] + pa[order * 2 + 1] - atts[i][1]
    present = [i for i in range(14) if have[i]]
    lx = min(x[i] for i in present)
    ly = min(y[i] for i in present)
    W = max(x[i] + pics[i][0].shape[1] for i in present) - lx
    H = max(y[i] + pics[i][0].shape[0] for i in present) - ly
    part = np.zeros((H, W), np.int64)       # the part drawn there, plus 1
    lum = np.zeros((H, W), np.int64)
    for i in FRONT:
        if not have[i]:
            continue
        rgb, op = pics[i]
        ys, xs = np.nonzero(op)
        part[ys + y[i] - ly, xs + x[i] - lx] = i + 1
        lum[ys + y[i] - ly, xs + x[i] - lx] = (77 * rgb[ys, xs, 0] + 150 * rgb[ys, xs, 1] + 29 * rgb[ys, xs, 2]) >> 8

    bw, bh = BOX_X1 - BOX_X0, BOX_Y1 - BOX_Y0
    th = bh
    tw = W * th // H
    if tw > bw:
        tw = bw
        th = H * tw // W
    inside = np.zeros((th, tw), bool)
    group = np.zeros((th, tw), np.int64)
    L = np.zeros((th, tw), np.int64)
    for ty in range(th):
        y0 = ty * H // th
        y1 = max(y0 + 1, (ty + 1) * H // th)
        for tx in range(tw):
            x0 = tx * W // tw
            x1 = max(x0 + 1, (tx + 1) * W // tw)
            blk = part[y0:y1, x0:x1]
            n = int((blk > 0).sum())
            if n == 0 or 2 * n < blk.size:
                continue
            counts = np.bincount(blk.ravel(), minlength=15)
            best = -1
            for p in range(14):
                c = counts[p + 1]
                if c and (best < 0 or c > counts[best + 1] or (c == counts[best + 1] and RANK[p] > RANK[best])):
                    best = p
            inside[ty, tx] = True
            group[ty, tx] = GROUP[best]
            L[ty, tx] = int(lum[y0:y1, x0:x1][blk > 0].sum()) // n
    v = sorted(int(a) for a in L[inside])
    lo, hi = v[len(v) * 5 // 100], v[len(v) * 95 // 100]
    if hi <= lo:
        hi = lo + 1
    shade = np.where(L <= lo, 0, np.where(L >= hi, 256, (np.maximum(L - lo, 0) * 256) // (hi - lo)))
    return inside, group, shade


def effects(kidx, j):
    """The frame's settings: boost, scan row, flashing group, row shifts,
    static (the generator, its threshold)."""
    boost, scan, flash, static = 256, None, None, None
    shift = [0] * H1
    if j < 8:
        return BREATH[j], scan, flash, shift, static
    sub = j - 8
    rng = Rng(7000 + kidx * 100 + sub)
    if sub <= 3:
        scan = (7, 16, 26, 34)[sub]
        flash = sub
    elif sub <= 6:
        for _ in range(5):
            by0 = 3 + rng() % 32
            bh = 1 + rng() % 3
            dx = TEARS[rng() % 4]
            for yy in range(by0, min(H1, by0 + bh)):
                shift[yy] = dx
        static = (rng, 920 if sub == 5 else 945)
        boost = 225 if sub == 5 else 269
        scan = (28, 18, 10)[sub - 4]
    elif sub <= 9:
        amp = (2, 3, 2)[sub - 7]
        for yy in range(H1):
            shift[yy] = (amp * WAVE[(yy + 4 * (sub - 7)) % 11] + 32) // 64
        scan = (12, 22, 30)[sub - 7]
        flash = sub - 7
    elif sub == 10:
        boost, scan = 379, 20
    else:
        boost = 294
    return boost, scan, flash, shift, static


def phosphor(kind, kidx, j):
    """The creature's light on the screen (256 = full), H1 x W1."""
    inside_c, group_c, shade_c = kind
    th, tw = inside_c.shape
    cx0 = BOX_X0 + (BOX_X1 - BOX_X0 - tw) // 2
    cy0 = BOX_Y1 - th
    boost, scan, flash, shift, static = effects(kidx, j)
    IN = np.zeros((H1, W1), bool)
    G = np.zeros((H1, W1), np.int64)
    S = np.zeros((H1, W1), np.int64)
    for yy in range(H1):
        ly = yy - cy0
        if ly < 0 or ly >= th:
            continue
        for xx in range(W1):
            lx = xx - cx0 - shift[yy]
            if 0 <= lx < tw and inside_c[ly, lx]:
                IN[yy, xx] = True
                G[yy, xx] = group_c[ly, lx]
                S[yy, xx] = shade_c[ly, lx]
    pad = np.pad(IN, 1)
    OL = IN & (~pad[:-2, 1:-1] | ~pad[2:, 1:-1] | ~pad[1:-1, :-2] | ~pad[1:-1, 2:])
    P = np.where(IN, 16 + S * 150 // 256, 0)
    P = np.where(OL, 243, P)
    if flash is not None:
        mine = IN & (G == flash)
        P = np.where(mine & ~OL, P + 56, P)
        P = np.where(mine & OL, 360, P)
    P = P * boost // 256
    if flash is not None:
        edge = np.pad(OL & (G == flash), 1)
        near = edge[:-2, 1:-1] | edge[2:, 1:-1] | edge[1:-1, :-2] | edge[1:-1, 2:]
        P = np.where(~IN & near, 180 * boost // 256, P)
    if scan is not None:
        for yy, w in ((scan - 1, 64), (scan, 256), (scan + 1, 64)):
            if 0 <= yy < H1:
                for xx in range(3, 56):
                    P[yy, xx] += w * (123 + (200 if IN[yy, xx] else 0)) // 256
    if static is not None:
        rng, thr = static
        for yy in range(BOX_Y1):
            for xx in range(W1):
                if rng() % 1000 >= thr:
                    P[yy, xx] += 154 + rng() % 103
    return P


def lay(base, P):
    """The creature's light added to a base frame (RGBA uint8)."""
    Pc = np.minimum(P, 256)
    pad1 = np.pad(Pc, 1)
    bt = np.zeros_like(P)
    for dy, wy in ((0, 1), (1, 2), (2, 1)):
        for dx, wx in ((0, 1), (1, 2), (2, 1)):
            bt += wy * wx * pad1[dy:dy + H1, dx:dx + W1]
    bt //= 16
    pad2 = np.pad(Pc, 2)
    bw = np.zeros_like(P)
    for dy in range(5):
        for dx in range(5):
            bw += pad2[dy:dy + H1, dx:dx + W1]
    bw //= 25
    pc = np.minimum(P, 384)
    hot = np.where(pc <= 218, 0, np.minimum(256, (np.maximum(pc - 218, 0) * 256) // 153))
    d = np.dstack([(56 * pc + 36 * bt + 15 * bw + 115 * hot) // 256,
                   (184 * pc + 87 * bt + 41 * bw + 56 * hot) // 256,
                   (51 * pc + 31 * bt + 13 * bw + 102 * hot) // 256])
    rowf = np.where(np.arange(H1) % 2 == 0, 261, 223)[:, None, None]
    out = base.astype(np.int64).copy()
    lit = base[:, :, 3] > 0
    rgb = np.minimum(255, out[:, :, :3] + d * rowf // 256)
    out[:, :, :3] = np.where(lit[:, :, None], rgb, out[:, :, :3])
    return out.astype(np.uint8)


def make(c2, base_frames):
    """The 64 pictures from the 24 base frames."""
    frames = [f.copy() for f in base_frames[:4]]
    for kidx, (_, genus, slot) in enumerate(KINDS):
        kind = creature(c2, genus, slot)
        for j in range(20):
            base = base_frames[4 + j]
            frames.append(lay(base, phosphor(kind, kidx, j)) if kind else base.copy())
    return frames


def main():
    c2, out = sys.argv[1], sys.argv[2]
    zcrb = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "sprites", "zcrb.png")
    im = Image.open(zcrb)
    n = int(im.info.get("openc2e-frames", 1))
    a = np.asarray(im.convert("RGBA"))
    fh = a.shape[0] // n
    base = [a[i * fh:(i + 1) * fh] for i in range(n)]
    frames = make(c2, base)
    sheet = np.concatenate(frames, axis=0)
    info = PngImagePlugin.PngInfo()
    info.add_text("openc2e-frames", str(len(frames)))
    os.makedirs(out, exist_ok=True)
    Image.fromarray(sheet, "RGBA").save(os.path.join(out, "zcrt.png"), pnginfo=info)
    print("wrote", os.path.join(out, "zcrt.png"), len(frames), "frames")


if __name__ == "__main__":
    main()
