"""A patch of plain copper wall for the domed lab's back wall, behind the
cryo cabinet (owner, 2026-12-11: clear the wall clutter behind the cabinet),
made on the player's own machine from their installed Creatures 2
(bring-your-own-data: only this recipe is part of the project, never the
game's pixels).

The background paints a round gauge, a pinned sheet of paper, a glass tube
and flask, and a wooden stand with a clipboard (and their shadows) on the
wall between the central column and the right-hand arch, x 4348 to the
arch's edge, y 1352-1542. This paints them out with plain wall: each row is
the wall's own color just left of them (x 4340-4347, where the panel seams
run through), brightened toward the right as the wall is under the lamp at
the top (fading out over the first 48 rows), darkened a little against the
arch, with the fine grain of the clean wall at x 4320-4339 laid over it. Integer
arithmetic only, so madeart/dome_wall_patch.cpp makes exactly the same
picture. additions/cryo-chamber.cos places it (2 3 270, plane 1).

    python3 dome_wall_patch.py C2_DIR OUT_DIR

writes OUT_DIR/zdwp.png, 93 x 191, top-left at (X0, Y0).
"""
import sys
import os
import numpy as np
from PIL import Image, PngImagePlugin
from background import region

X0, Y0, X1, Y1 = 4348, 1352, 4441, 1543    # the patch (x1, y1 exclusive)
RX0 = 4320                                  # what is read: x RX0..X1, y TOP..Y1
TOP = 1347
ANCHOR = (4340, 4348)                       # the wall's color, each row
GRAIN = (4322, 4338)                        # the clean wall whose grain is used
HP = 2                                      # its grain: each pixel less the mean of 2 HP + 1 around it
FADE = 48                                   # rows over which the top's lighting fades
# the arch's left edge (the first pixel of the arch), traced by eye
EDGE = ((1328, 4382), (1332, 4384), (1350, 4394), (1370, 4403), (1390, 4413),
        (1410, 4420), (1430, 4426), (1450, 4431), (1470, 4435), (1490, 4438),
        (1510, 4440), (1543, 4440))


def edge(y):
    """The arch's left edge in row y (integer interpolation, rounding down)."""
    for (ya, xa), (yb, xb) in zip(EDGE, EDGE[1:]):
        if ya <= y <= yb:
            return xa + (xb - xa) * (y - ya) // (yb - ya)
    return EDGE[-1][1]


def make(P):
    """P: the background, rows TOP..Y1-1, columns RX0..X1-1, int64 RGB.
    Returns the patch as an RGBA uint8 array."""
    W, H = X1 - X0, Y1 - Y0
    out = np.zeros((H, W, 4), np.uint8)

    def px(x, y):
        return P[y - TOP, x - RX0]

    def anchor8(y):          # 8 x the mean color of the anchor, per channel
        return sum(px(x, y) for x in range(*ANCHOR))

    # the top rows' brightening, x relative to the anchor (scale 1024), from
    # rows TOP..Y0-1; past the arch's edge there, the last wall column's
    TA = sum(anchor8(y) for y in range(TOP, Y0))
    last = edge(Y0 - 1) - 1
    R = {}
    for x in range(X0, X1):
        xs = min(x, last)
        T = sum(px(xs, y) for y in range(TOP, Y0))
        R[x] = T * 8 * 1024 // np.maximum(TA, 1)
    gn = GRAIN[1] - GRAIN[0]
    k = 2 * HP + 1
    for y in range(Y0, Y1):
        A8 = anchor8(y)
        w = max(0, FADE - (y - Y0))
        e = edge(y)
        for x in range(X0, min(X1, e)):
            Rmix = (R[x] * w + 1024 * (FADE - w)) // FADE
            d = e - x
            f = 1024 - max(0, 16 - d) * 8
            t = (x - X0) % (2 * gn)        # the grain, mirrored back and forth
            gx = GRAIN[0] + (t if t < gn else 2 * gn - 1 - t)
            tex = px(gx, y) * k - sum(px(gx + i, y) for i in range(-HP, HP + 1))
            v = A8 * Rmix // 1024 * f // (8 * 1024) + tex * 2 // (3 * k)
            out[y - Y0, x - X0, :3] = np.clip(v, 0, 255)
            out[y - Y0, x - X0, 3] = 255
    return out


def main():
    c2, dest = sys.argv[1], sys.argv[2]
    P = np.asarray(region(c2, RX0, TOP, X1, Y1).convert('RGB')).astype(np.int64)
    a = make(P)
    os.makedirs(dest, exist_ok=True)
    info = PngImagePlugin.PngInfo()
    info.add_text('openc2e-frames', '1')
    path = os.path.join(dest, 'zdwp.png')
    Image.fromarray(a, 'RGBA').save(path, pnginfo=info)
    print('wrote', path, a.shape[1], 'x', a.shape[0])


if __name__ == '__main__':
    main()
