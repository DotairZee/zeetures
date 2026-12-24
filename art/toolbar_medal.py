"""The Achievements Kit's toolbar button (owner, 2026-12-14: achievements, a
kit of their own, first in the toolbar's Special band): our own art, drawn
here, written to data/toolbar/achievements.png and built into the program
(C2Kits.cpp, C2ToolBar.cpp).

    python3 toolbar_medal.py ../data/toolbar/achievements.png

One 22 x 21 picture, as the game's kit buttons are: a gold medal on a red
and blue ribbon, with a dark outline so it reads on the toolbar's buttons,
and a transparent background.
"""
import math
import sys
from PIL import Image, ImageDraw

W, H, S = 22, 21, 8  # the picture's size; drawn 8 times as big, then shrunk
OUT = (40, 26, 6, 255)


def star(cx, cy, r_out, r_in, points=5):
    pts = []
    for k in range(points * 2):
        a = math.radians(-90 + 180 * k / points)
        r = r_out if k % 2 == 0 else r_in
        pts.append((cx + math.cos(a) * r, cy + math.sin(a) * r))
    return pts


def main(out):
    big = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    # the ribbon: two tails from the top, red and blue
    for x0, col in ((5.0, (196, 40, 44, 255)), (11.0, (40, 76, 170, 255))):
        poly = [(x0 * S, 0.5 * S), ((x0 + 6) * S, 0.5 * S), ((x0 + 6) * S, 9 * S), ((x0 + 3) * S, 7.5 * S), (x0 * S, 9 * S)]
        d.polygon(poly, fill=col, outline=OUT, width=int(0.9 * S))
    # the medal
    cx, cy, r = 11 * S, 13.2 * S, 7.2 * S
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=OUT)
    r2 = r - 1.1 * S
    # gold, lighter at the top left
    gold = Image.new('RGBA', big.size, (0, 0, 0, 0))
    px = gold.load()
    for y in range(int(cy - r2), int(cy + r2) + 1):
        for x in range(int(cx - r2), int(cx + r2) + 1):
            if math.hypot(x - cx, y - cy) <= r2:
                t = max(0.0, min(1.0, ((x - cx) + (y - cy)) / (2 * r2) + 0.5))
                px[x, y] = (int(255 - 40 * t), int(222 - 70 * t), int(110 - 80 * t), 255)
    big.alpha_composite(gold)
    d = ImageDraw.Draw(big)
    d.polygon(star(cx, cy + 0.2 * S, 4.3 * S, 1.8 * S), fill=(255, 248, 210, 255), outline=(150, 100, 20, 255))
    small = big.resize((W, H), Image.LANCZOS)
    a = small.split()[3].point(lambda v: 0 if v < 24 else v)
    small.putalpha(a)
    small.save(out)
    print(f'wrote {out} ({W}x{H})')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '../data/toolbar/achievements.png')
