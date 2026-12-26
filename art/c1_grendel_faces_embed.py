"""Pack the owner's C1 grendel faces for madeart/c1_grendel_faces.cpp.

The C1-in-C2 Grendel pack (heads by RudeDog; eem.foo 68a3) shows every feeling
toward the camera, but from the side its happy, sad, angry, and surprised
faces are copies of the normal one. The owner's faces fill those in (views
0-7, eyes open and shut, both sexes). Neither the game's pictures nor the
pack's can ship, so this writes only what is new; the engine builds the rest
from the player's own copy of the pack:

- each new frame is pieces of the pack's own frames, or of new frames made
  before it (as they are, or turned round), each at an offset, plus the
  pixels that are newly painted (565);
- which pixels of every frame are hair (his crest, her tails and hairline),
  told by color: the engine grays them once a grendel is old.

    python3 art/c1_grendel_faces_embed.py FACES PACK_IMAGES OUT.inc

FACES holds b0/N.png (male) and b4/N.png (female), N the frame in the head
file. PACK_IMAGES is the folder with the pack's a10b.s16 and a50b.s16.
"""

import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy import ndimage as nd

MAX_PIECES, MIN_PIECE, OWN = 7, 6, 15


def read(path):
    """the frames as they are in the file: 565, 0 clear"""
    data = open(path, "rb").read()
    flags, n = struct.unpack("<IH", data[:6])
    assert flags == 1
    out = []
    for i in range(n):
        at, w, h = struct.unpack("<IHH", data[6 + 8 * i:14 + 8 * i])
        out.append(np.frombuffer(data, "<u2", w * h, at).reshape(h, w))
    return out


def fingerprint(frames):
    """FNV-1a (32-bit): each frame's size, then its values row by row"""
    h = 2166136261
    for f in frames:
        for b in np.array([f.shape[1], f.shape[0]], "<u2").tobytes() + f.astype("<u2").tobytes():
            h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def picture(path):
    a = np.asarray(Image.open(path).convert("RGBA")).astype(np.uint16)
    v = ((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)
    v[v == 0] = 32  # (565 0 is clear: black is the darkest green, as art/s16.py writes it)
    v[a[..., 3] == 0] = 0
    return v


def rgba(f):
    return np.dstack([(f >> 11) << 3, ((f >> 5) & 63) << 2, (f & 31) << 3, np.where(f, 255, 0)]).astype(np.uint8)


def hsv(a):
    f = a[..., :3]/255.; mx = f.max(-1); mn = f.min(-1); d = np.where(mx > mn, mx-mn, 1)
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    h = np.where(mx == r, (g-b)/d % 6, np.where(mx == g, (b-r)/d+2, (r-g)/d+4))*60
    return h, np.where(mx > 0, (mx-mn)/np.where(mx > 0, mx, 1), 0), mx

def hair(a, sex, view=1):
    """the blond pixels: tan crest (male), yellow tails and band (female)"""
    h, sat, v = hsv(a); on = a[..., 3] > 0; H = a.shape[0]
    y = np.arange(H)[:, None]*np.ones(a.shape[1])
    if sex == 0:
        core = on & ((h < 62) | (h > 345)) & (sat > .22) & (v > .38) & (y < H*.36)
        near = on & (y < H*.40) & ((h < 100) | (h > 300)) & (v > .30)
    else:
        core = on & (h > 28) & (h < 60) & (sat > .55) & (v > .42) & (y < H*.40)
        near = on & (y < H*.42) & (h > 25) & (h < 72) & (sat > .5) & (v > .3)
    lab, n = nd.label(core, np.ones((3, 3)))
    if n:
        size = nd.sum(core, lab, range(1, n+1)); top = nd.minimum(y, lab, range(1, n+1)); core = np.isin(lab, 1+np.flatnonzero((size >= 4) & ((top < H*.2) | (sex == 4))))
    m = nd.binary_propagation(core, np.ones((3, 3)), near) if sex else core | nd.binary_dilation(core, np.ones((3, 3)), 2, near)
    # the greenish fringe round the hair's outline goes with it, down to the skull
    rim = on & nd.binary_dilation(~np.pad(on, 1)[1:-1, 1:-1] | (y == 0), np.ones((3, 3)))
    x = np.ones(H)[:, None]*np.arange(a.shape[1]); edge = (x == 0) | (x == a.shape[1]-1) | rim
    thin = on & ~nd.binary_opening(np.pad(on, 5, 'edge'), np.ones((9, 9)))[5:-5, 5:-5] # (the tails and the curl stand clear of the skull)
    band = np.zeros_like(on)
    if sex: band = (sat < .3) # (her bobbles stay as they are)
    ok = edge & (v > .3) & (y < H*(.33 if sex else .30)) & ~((h > 280) & (sat > .1) & (sex == 4))
    ok = thin & (v > .2) & (y < H*(.5 if sex else .2 if view >= 8 else .4)) & ~band
    for _ in range(6): m = m | (nd.binary_dilation(m, np.ones((3, 3))) & ok)
    above = on & np.vstack([np.ones((1, a.shape[1]), bool), ~on[:-1]]) # (specks along the top of the hair)
    return m | (above & np.vstack([m[1:], np.zeros((1, a.shape[1]), bool)]) & ~band)


def laid(ref, shape, dx, dy):
    out = np.zeros(shape, np.uint16)
    h, w = ref.shape
    x0, y0, x1, y1 = max(0, dx), max(0, dy), min(shape[1], w + dx), min(shape[0], h + dy)
    if x1 > x0 and y1 > y0:
        out[y0:y1, x0:x1] = ref[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
    return out


def pack(new, f, game, made):
    refs = [(0, f % 20, game[f % 20], 4, 4)]
    if f - 20 in made:
        refs.append((1, f - 20, made[f - 20], 2, 2))
    if f % 20 >= 10:
        refs.append((1, f - 10, made[f - 10], 4, 4))
    if f % 10 >= 4:
        refs.append((2, f - 4, made[f - 4][:, ::-1], 12, 4))
    if f % 10 == 1:
        refs.append((0, f // 20 * 20 + 8, game[f // 20 * 20 + 8], 30, 20))
        refs.append((0, 68, game[68], 30, 20))
    left, codes, pieces = new != 0, np.zeros(new.shape, np.uint8), []
    while len(pieces) < MAX_PIECES:
        best = (0,)
        for kind, g, ref, rx, ry in refs:
            for dy in range(-ry, ry + 1):
                for dx in range(-rx, rx + 1):
                    hit = left & (laid(ref, new.shape, dx, dy) == new)
                    if hit.sum() > best[0]:
                        best = (int(hit.sum()), kind, g, dx, dy, hit)
        if best[0] < MIN_PIECE:
            break
        pieces.append(best[1:5])
        codes[best[5]] = len(pieces)
        left &= ~best[5]
    codes[left] = OWN
    return pieces, codes


def main(faces, images, path):
    runs, colors, frames, heads, hairs = [], [], [], [], []
    for sex, file in ((0, "a10b"), (4, "a50b")):
        game = read(os.path.join(images, file + ".s16"))
        first, made, painted = len(frames), {}, 0
        for f in [e * 20 + q + v for v in range(8) for q in (0, 10) for e in (1, 2, 3, 4)]:
            new = picture(f"{faces}/b{sex}/{f}.png")
            assert new.shape == game[f].shape, (file, f)
            assert (game[f] == game[f % 20]).all(), (file, f)
            pieces, codes = pack(new, f, game, made)
            made[f] = new
            own = new[codes == OWN]
            painted += len(own)
            flat, start, i = codes.ravel(), len(runs), 0
            while i < len(flat):
                j = i
                while j < len(flat) and flat[j] == flat[i] and j - i < 255:
                    j += 1
                runs.append((int(flat[i]), j - i))
                i = j
            text = ",".join("{%d,%d,%d,%d}" % p for p in pieces) or "{0,0,0,0}"
            frames.append(f"\t{{{f},{len(pieces)},{{{text}}},{start},{len(runs) - start},{len(colors)}}},")
            colors += [int(c) for c in own]
        at = len(hairs)
        for f in range(120):
            m, last, n = hair(rgba(made.get(f, game[f])), sex, f % 10).ravel(), False, 0
            for bit in m:  # (runs, not hair and hair by turns, each frame from not hair)
                if bit != last or n == 255:
                    hairs += [n] if bit != last else [n, 0]
                    last, n = bit, 0
                n += 1
            hairs.append(n)
        heads.append(f"\t{{0x{fingerprint(game):08x}u,{first},{len(frames) - first},{at}}}, // {file}")
        print(file, len(frames) - first, "faces,", painted, "painted pixels")

    def rows(vals, per):
        return ["\t" + ",".join(vals[i:i + per]) + "," for i in range(0, len(vals), per)]

    text = ["// Generated by art/c1_grendel_faces_embed.py from the owner's C1 grendel faces;",
            "// do not edit by hand. Where each new frame's pixels come from in the player's",
            "// own copy of the pack, and the pixels that are newly painted (565).",
            "struct Piece { uint8_t kind; int16_t frame, dx, dy; }; // kind: 0 a pack frame, 1 a new frame, 2 a new frame turned round",
            "struct Face {",
            "\tint16_t frame; uint8_t npieces;",
            f"\tPiece pieces[{MAX_PIECES}];",
            "\tint run0, nruns, color0;",
            "};",
            "struct Pack { uint32_t fnv; int face0, nfaces, hair0; };",
            "// code (0 clear; 1-7 a piece; 15 its own color), run length",
            "static const uint8_t kRuns[] = {"]
    text += rows([f"{c},{n}" for c, n in runs], 24) + ["};", "static const uint16_t kColors[] = {"] + rows([f"0x{c:04x}" for c in colors], 20) + ["};"]
    text += ["// the hair: run lengths, not hair and hair by turns, the 120 frames in order", "static const uint8_t kHair[] = {"] + rows([str(n) for n in hairs], 40) + ["};"]
    text += ["static const Face kFaces[] = {"] + frames + ["};", "static const Pack kPacks[] = {"] + heads + ["};"]
    with open(path, "w") as fh:
        fh.write("\n".join(text) + "\n")
    print(len(frames), "frames,", len(colors), "colors,", os.path.getsize(path) // 1024, "KB")


if __name__ == "__main__":
    main(*sys.argv[1:4])
