#!/usr/bin/env python3
"""The dome plants' seed shooters with their own fruit on the label
(owner, 2026-12-13: "they should have a picture of the fruit that they are
growing on them; currently they have a picture of something else").

The shooters (additions/seed-shooters.cos) are the game's two cactus seed
launchers, clau and slau, whose blue label shows a cactus. This makes
    zgdl  clau with the Terrarium Bell-Gourd's ripe fruit (zgdf frame 0)
    zswl  slau with the Pearl-Drop Sea-Willow's ripe fruit (zswf frame 0)
by painting the label (x 11-23, y 18-33 of each 48 x 40 frame, the same
in all eight) plain blue again, each row the mean of its own blue pixels,
and setting the fruit, shrunk to fit, in its middle.

The launchers are the game's, so Zeetures cannot ship the result: the
engine makes it on the player's machine (src/openc2e/madeart/
shooter_labels.cpp, a C++ port of this). The fruit are our own art, and
this script writes them, already shrunk and placed, as
src/openc2e/madeart/shooter_labels_data.inc for the port.

    python3 art/shooter_labels.py            # writes the .inc
    python3 art/shooter_labels.py OUT_DIR    # also OUT_DIR/zgdl.s16, zswl.s16
"""
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import s16  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
GAME = os.path.expanduser(
    "~/.steam/steam/steamapps/common/Creatures The Albian Years/Creatures 2/Images")

LX0, LX1, LY0, LY1 = 11, 23, 18, 33  # the label, inclusive
FIT_W, FIT_H = 11, 14                # the fruit's largest size on it
PICTURES = (("zgdl", "clau", "zgdf"), ("zswl", "slau", "zswf"))


def is_blue(p):
    r, g, b = p[:3]
    return b > r + 40 and b > g + 15


def fruit(name):
    """The ripe fruit, shrunk to fit the label, and its top-left on it."""
    im = Image.open(os.path.join(HERE, "sprites", name + ".png")).convert("RGBA")
    im = im.crop((0, 0, 48, 24))
    im = im.crop(im.getbbox())
    k = min(FIT_W / im.width, FIT_H / im.height)
    w, h = max(1, round(im.width * k)), max(1, round(im.height * k))
    im = im.resize((w, h), Image.LANCZOS)
    x = LX0 + (LX1 - LX0 + 1 - w) // 2
    y = LY0 + (LY1 - LY0 + 1 - h) // 2
    return im, x, y


def relabel(frame, fr, fx, fy):
    im = frame.convert("RGBA")
    px = im.load()
    means = {}
    for y in range(LY0, LY1 + 1):
        blues = [px[x, y] for x in range(LX0, LX1 + 1) if is_blue(px[x, y])]
        if blues:
            means[y] = tuple(sum(p[c] for p in blues) // len(blues) for c in range(3))
    rows = sorted(means)
    for y in range(LY0, LY1 + 1):
        c = means.get(y) or means[min(rows, key=lambda r: abs(r - y))]
        for x in range(LX0, LX1 + 1):
            px[x, y] = c + (255,)
    im.alpha_composite(fr, (fx, fy))
    return im


def write_inc(path):
    lines = ["// made by art/shooter_labels.py: the dome plants' ripe fruit,",
             "// shrunk for the seed shooters' labels (our own art)",
             "// {name, launcher, x, y, w, h, RGBA bytes}"]
    for made, launcher, name in PICTURES:
        fr, x, y = fruit(name)
        data = ",".join(str(v) for p in fr.getdata() for v in p)
        lines.append('{"%s", "%s", %d, %d, %d, %d, {%s}},' % (made, launcher, x, y, fr.width, fr.height, data))
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def main():
    write_inc(os.path.join(ROOT, "src", "openc2e", "madeart", "shooter_labels_data.inc"))
    if len(sys.argv) > 1:
        out = sys.argv[1]
        os.makedirs(out, exist_ok=True)
        for made, launcher, name in PICTURES:
            fr, x, y = fruit(name)
            frames = [relabel(f, fr, x, y) for f in s16.read(os.path.join(GAME, launcher + ".s16"))]
            s16.write(os.path.join(out, made + ".s16"), frames)
            sheet = Image.new("RGBA", (52 * len(frames), 40), (255, 0, 255, 255))
            for i, f in enumerate(frames):
                sheet.alpha_composite(f, (52 * i, 0))
            sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(os.path.join(out, made + ".png"))


if __name__ == "__main__":
    main()
