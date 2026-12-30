"""Draw Zeetures's yo-yo (sprite zyoy; owner, 2026-12-29: "make him a yo-yo",
for late, a playtester who looks for invisible floors): a turned wooden
yo-yo seen from its face, lacquered red with a cream star, 21 px across, in
eight pictures of a turn. Each picture is drawn afresh with the star further
round, under the same light from the upper left (nothing is turned as a
picture). From scratch: no game pixels are read.

    python3 art/yoyo.py            writes art/sprites/zyoy.s16
"""
import os
import sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import s16

N, SS, SIZE = 8, 12, 21


def frame(turn):
    n = SIZE * SS
    c = (np.arange(n) + 0.5) / SS - SIZE / 2
    X, Y = np.meshgrid(c, c)
    r = np.hypot(X, Y)
    R = 10.0
    ang = np.arctan2(Y, X) - turn
    # the face: a shallow dish with a rounded rim
    slope = np.where(r > 7.6, np.clip((r - 7.6) / 2.4, 0, 1), -0.35 * np.clip(r / 7.6, 0, 1) ** 2)
    u = np.where(r > 0, X / np.maximum(r, 1e-6), 0) * slope
    v = np.where(r > 0, Y / np.maximum(r, 1e-6), 0) * slope
    w = np.sqrt(np.clip(1 - u * u - v * v, 0.05, 1))
    lx, ly, lz = -0.50, -0.62, 0.60
    lit = np.clip(u * lx + v * ly + w * lz, 0, 1)
    red, cream, brass = np.array([186, 38, 34.]), np.array([240, 222, 176.]), np.array([206, 164, 84.])
    # a five-pointed star
    a = np.mod(ang, 2 * np.pi / 5) - np.pi / 5
    k = np.abs(a) / (np.pi / 5)            # 0 at a valley's middle, 1 at a point
    edge = 2.5 + (6.6 - 2.5) * np.clip(k, 0, 1) ** 1.6
    instar = r < edge
    hub = r < 1.5
    ring = (r > 7.1) & (r < 7.9)
    col = np.where(instar[..., None], cream, red)
    col = np.where(ring[..., None], red * 0.55, col)
    col = np.where(hub[..., None], brass, col)
    # grain, turning with it
    gx, gy = X * np.cos(turn) + Y * np.sin(turn), -X * np.sin(turn) + Y * np.cos(turn)
    grain = 1 + 0.05 * np.sin(gy * 2.3 + 0.7 * np.sin(gx * 0.6))
    col = col * (0.30 + 1.0 * lit)[..., None] * grain[..., None]
    gloss = np.clip(1 - np.hypot(X + 4.6, Y + 5.6) / 2.4, 0, 1) ** 1.5
    col = col + gloss[..., None] * 150
    # a dark edge, as the game's own small objects have
    col = np.where((r > 9.35)[..., None], col * 0.35, col)
    a = (r <= R).astype(float)
    col = np.clip(col, 0, 255)

    def down(z):
        return z.reshape(SIZE, SS, SIZE, SS, -1).mean((1, 3))
    al = down(a[..., None])
    rgb = down(col * a[..., None]) / np.maximum(al, 1e-6)
    return Image.fromarray(np.concatenate([rgb, (al > 0.5) * 255.0], -1).astype(np.uint8), "RGBA")


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    fs = [frame(2 * np.pi / 5 * i / N) for i in range(N)]
    s16.write(os.path.join(here, "sprites", "zyoy.s16"), fs)
    if len(sys.argv) > 1:
        o = Image.new("RGB", (N * 24 * 6, 24 * 6), (110, 92, 70))
        for i, f in enumerate(fs):
            b = f.resize((SIZE * 6, SIZE * 6), 0)
            o.paste(b, (i * 144 + 9, 9), b)
        o.save(sys.argv[1])
