"""The Cryolab's toolbar button (owner, 2026-12-11: a snowflake, in the
toolbar's style, to the right of the Ecology Kit): our own art, drawn here,
written to data/toolbar/cryolab.png and built into the program
(C2Kits.cpp, C2ToolBar.cpp).

    python3 toolbar_snowflake.py ../data/toolbar/cryolab.png

One 22 x 21 picture, as the game's kit buttons are: a six-armed snowflake,
icy white shading to pale blue, with a dark outline so it reads on the
toolbar's buttons, and a transparent background.
"""
import math
import sys
from PIL import Image, ImageDraw

W, H, S = 22, 21, 8  # the picture's size; drawn 8 times as big, then shrunk
CX, CY = W * S / 2, H * S / 2
R = 9.6 * S  # an arm's length


def arms(d, width, color, scale=1.0):
    """The six arms, each with a pair of side branches."""
    for k in range(6):
        a = math.radians(90 + 60 * k)
        ux, uy = math.cos(a), -math.sin(a)
        tip = (CX + ux * R * scale, CY + uy * R * scale)
        d.line([(CX, CY), tip], fill=color, width=width)
        for at, length in ((0.58, 0.34),):
            bx, by = CX + ux * R * at * scale, CY + uy * R * at * scale
            for side in (-1, 1):
                b = a + side * math.radians(50)
                ex = bx + math.cos(b) * R * length * scale
                ey = by - math.sin(b) * R * length * scale
                d.line([(bx, by), (ex, ey)], fill=color, width=width)
        # a round end to each arm
        r = width / 2
        d.ellipse([tip[0] - r, tip[1] - r, tip[0] + r, tip[1] + r], fill=color)


def main(out):
    big = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    # the dark outline, then the ice over it
    outline = Image.new('RGBA', big.size, (0, 0, 0, 0))
    arms(ImageDraw.Draw(outline), int(3.6 * S), (16, 30, 64, 255))
    big.alpha_composite(outline)
    ice = Image.new('RGBA', big.size, (0, 0, 0, 0))
    arms(ImageDraw.Draw(ice), int(1.9 * S), (255, 255, 255, 255))
    # shaded: white at the middle, pale blue toward the tips
    shade = Image.new('RGBA', big.size, (0, 0, 0, 0))
    px = shade.load()
    for y in range(big.size[1]):
        for x in range(big.size[0]):
            t = min(1.0, math.hypot(x - CX, y - CY) / R)
            px[x, y] = (int(250 - 110 * t), int(253 - 50 * t), 255, 255)
    ice_alpha = ice.split()[3]
    shade.putalpha(ice_alpha)
    big.alpha_composite(shade)
    # a bright hexagonal heart
    d = ImageDraw.Draw(big)
    hexagon = [(CX + math.cos(math.radians(30 + 60 * k)) * 2.6 * S, CY - math.sin(math.radians(30 + 60 * k)) * 2.6 * S) for k in range(6)]
    d.polygon(hexagon, fill=(255, 255, 255, 255), outline=(150, 205, 255, 255))
    small = big.resize((W, H), Image.LANCZOS)
    # no faint fringe: nearly clear pixels made clear
    a = small.split()[3].point(lambda v: 0 if v < 24 else v)
    small.putalpha(a)
    small.save(out)
    print(f'wrote {out} ({W}x{H})')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '../data/toolbar/cryolab.png')
