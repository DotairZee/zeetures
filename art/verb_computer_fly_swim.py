"""The verb computer's "fly" and "swim" word pictures (owner, 2026-12-23).

All ours: a figure drawn from scratch in the manner of the computer's own
(one-pixel outlines on the dark green screen, near limbs pale, far ones
dim), four 36 x 35 frames each, looped, with x = 34 and 35 clear as in the
game's. "Fly": off the ground, arms beating as wings, its shadow below and
the air going by. "Swim": the crawl, across moving water.

    python3 art/verb_computer_fly_swim.py OUT_DIR ["/path/to/Images/acmp.s16"]

writes fly.gif, swim.gif, and frames.png into OUT_DIR (with the player's own
acmp.s16, also verbs.png: every word beside them, for comparing), and prints
the rows src/openc2e/madeart/verb_computer_fly_swim.inc holds.
"""
import math
import os
import sys

from PIL import Image

W, H, SCREEN_W = 36, 35, 34
COLOURS = {
    " ": (0, 0, 0, 0),
    ".": (24, 64, 40, 255),    # the screen
    "#": (120, 160, 104, 255),  # near: pale
    "+": (72, 104, 40, 255),    # far: dim
    "-": (48, 72, 40, 255),     # fainter still
    "W": (72, 144, 176, 255),   # water
    "w": (40, 96, 120, 255),    # water, dim
}


class Frame:
    def __init__(self):
        self.g = [["." if x < SCREEN_W else " " for x in range(W)] for _ in range(H)]

    def put(self, x, y, c):
        if 0 <= x < SCREEN_W and 0 <= y < H:
            self.g[y][x] = c

    def shape(self, inside, c):
        """An outline round what `inside` holds, the screen within it."""
        m = [[inside(x, y) for x in range(-1, W + 1)] for y in range(-1, H + 1)]
        for y in range(H):
            for x in range(SCREEN_W):
                if not m[y + 1][x + 1]:
                    continue
                edge = not (m[y][x + 1] and m[y + 2][x + 1] and m[y + 1][x] and m[y + 1][x + 2])
                self.put(x, y, c if edge else ".")

    def limb(self, pts, r, c):
        def inside(x, y):
            for (ax, ay), (bx, by) in zip(pts, pts[1:]):
                dx, dy = bx - ax, by - ay
                n = dx * dx + dy * dy
                t = max(0, min(1, ((x - ax) * dx + (y - ay) * dy) / n)) if n else 0
                if math.hypot(x - ax - t * dx, y - ay - t * dy) <= r:
                    return True
            return False
        self.shape(inside, c)

    def egg(self, x0, y0, x1, y1, r0, r1, c):
        def inside(x, y):
            dx, dy = x1 - x0, y1 - y0
            t = max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
            return math.hypot(x - x0 - t * dx, y - y0 - t * dy) <= r0 + (r1 - r0) * t
        self.shape(inside, c)

    def head(self, x, y, crest):
        """Five by six, the eye looking ahead, the tuft blown back."""
        rows = [".###.", "#...#", "#..##", "#...#", "#...#", ".###."]
        for j, row in enumerate(rows):
            for i, c in enumerate(row):
                if c == "#" or 0 < i < 4 and 0 < j < 5:
                    self.put(x + i, y + j, c)
        for i, (cx, cy) in enumerate(crest):
            self.put(x + cx, y + cy, "#" if i < 2 else "+")

    def rows(self):
        return ["".join(r) for r in self.g]


def fly(k):
    f = Frame()
    up = (0, 1, 2, 1)[k]  # the body rises on the downstroke
    y = 2 - up
    # its shadow on the ground, less of it the higher it is
    for x in range(9 + up, 22 - up):
        f.put(x, 32, "+")
    for x in range(11 + up, 20 - up):
        f.put(x, 33, "-")
    # the air going by
    for (ax, ay, n) in ((27, 24, 4), (23, 28, 3), (4, 6, 4)):
        sx = (ax - 5 * k) % 34
        for i in range(n):
            f.put((sx + i) % 34, ay, "-" if i in (0, n - 1) else "+")
    wing = [
        ([(17, 14 + y), (15, 9 + y), (11, 4 + y)], [(19, 13 + y), (20, 8 + y), (18, 3 + y)]),
        ([(17, 14 + y), (12, 12 + y), (6, 11 + y)], [(19, 13 + y), (22, 10 + y), (26, 8 + y)]),
        ([(17, 14 + y), (15, 20 + y), (12, 25 + y)], [(19, 14 + y), (20, 20 + y), (20, 25 + y)]),
        ([(17, 14 + y), (12, 15 + y), (7, 17 + y)], [(19, 13 + y), (23, 14 + y), (27, 16 + y)]),
    ][k]
    f.limb(wing[1], 1.3, "+")
    kick = (0, 1, 0, -1)[k]
    f.limb([(10, 18 + y), (6, 20 + y - kick), (2, 20 + y - kick)], 1.3, "+")
    f.limb([(10, 19 + y), (6, 22 + y + kick), (2, 24 + y + kick)], 1.3, "#")
    f.egg(11, 18 + y, 19, 14 + y, 3.0, 2.6, "#")
    f.head(21, 7 + y, [(0, 0), (-1, -1), (-2, -1), (-3, 0)])
    f.limb(wing[0], 1.3, "#")
    return f.rows()


def swim(k):
    f = Frame()
    bob = (0, 1, 0, 1)[k]
    y = bob
    arms = [
        [(20, 18 + y), (25, 17 + y), (30, 18 + y)],
        [(20, 18 + y), (23, 22 + y), (23, 27 + y)],
        [(20, 18 + y), (16, 22 + y), (12, 25 + y)],
        [(20, 18 + y), (18, 12 + y), (22, 7 + y)],
    ]
    f.limb(arms[(k + 2) % 4], 1.3, "+")
    kick = (2, 0, -2, 0)[k]
    f.limb([(10, 21 + y), (6, 22 + y - kick), (2, 22 + y - kick)], 1.3, "+")
    f.limb([(10, 21 + y), (6, 22 + y + kick), (2, 23 + y + kick)], 1.3, "#")
    f.egg(11, 21 + y, 19, 19 + y, 2.8, 2.6, "#")
    f.head(22, 10 + y, [(1, -1), (0, -2), (-1, -2), (-2, -1)])
    f.limb(arms[k], 1.3, "#")
    # the water, over what is under it, running back past the swimmer
    wave = (0, 0, 1, 1, 1, 1, 0, 0)
    for x in range(SCREEN_W):
        top = 18 + wave[(x + 2 * k) % 8]
        f.put(x, top, "W")
    for row, (y0, step) in enumerate(((23, 3), (28, 2), (32, 1))):
        for x in range(SCREEN_W):
            if (x + step * k * 2 + row * 5) % 12 < 4 and f.g[y0][x] == ".":
                f.put(x, y0, "w")
    return f.rows()


WORDS = {"fly": [fly(k) for k in range(4)], "swim": [swim(k) for k in range(4)]}


def image(rows):
    im = Image.new("RGBA", (W, H))
    im.putdata([COLOURS[c] for r in rows for c in r])
    return im


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    big = 8
    sheet = Image.new("RGBA", (4 * (W * big + 8), 2 * (H * big + 8)), (28, 28, 28, 255))
    for j, (word, frames) in enumerate(WORDS.items()):
        ims = [image(r).crop((0, 0, SCREEN_W, H)).resize((SCREEN_W * big, H * big), 0) for r in frames]
        ims[0].convert("RGB").save(os.path.join(out, word + ".gif"), save_all=True, append_images=[i.convert("RGB") for i in ims[1:]], duration=200, loop=0)
        for k, im in enumerate(ims):
            sheet.paste(im, (k * (W * big + 8), j * (H * big + 8)))
    sheet.save(os.path.join(out, "frames.png"))
    if len(sys.argv) > 2:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import s16
        game = s16.read(sys.argv[2])
        ours = [image(r) for w in WORDS.values() for r in w]
        verbs = [game[1 + i].convert("RGBA") for i in range(68)] + ours
        s = 3
        im = Image.new("RGBA", (3 * (4 * W * s + 24), 7 * (H * s + 8)), (28, 28, 28, 255))
        for i, v in enumerate(verbs):
            w, k = divmod(i, 4)
            im.alpha_composite(v.resize((v.width * s, v.height * s), 0), ((w % 3) * (4 * W * s + 24) + k * W * s, (w // 3) * (H * s + 8)))
        im.save(os.path.join(out, "verbs.png"))
    for word, frames in WORDS.items():
        for k, rows in enumerate(frames):
            print("\t// %s %d" % (word, k + 1))
            for r in rows:
                print('\t"%s",' % r)


if __name__ == "__main__":
    main()
