"""Embed the owner's new C1 norn faces as patches on the game's own heads.

The owner redrew the C1 norns' surprised and sleepy faces toward the camera
(owner, 2026-12-02). Zeetures cannot ship the game's head pictures, so this
writes only what the owner changed: each new frame is described as pieces
of the game's own frames of the same file (a frame and an offset) plus the
pixels that are new, and madeart/c1_faces.cpp rebuilds the frame from the
player's copy of the game.

    python3 art/c1_faces_embed.py NEW_IMAGES GAME_IMAGES OUT.inc

NEW_IMAGES holds the made head files (a{sex}{stage}{slot}.s16: sexes 0
and 4; stages 0, 1, 3, 5; slots a, b, c, e, f, g); GAME_IMAGES is the
game's Images folder. Frames identical to the game's are left out.

Each pixel of a patched frame is one of: transparent, a copy of a game
frame's pixel at an offset (up to four such pieces a frame), or a color of
its own (565, as the file stores it). A piece is kept only if it explains
at least MIN_PIECE pixels.
"""

import sys
import os

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import s16  # noqa: E402

SEXES = "04"
STAGES = "0135"
SLOTS = "abcefg"
# frames toward the camera (view 8) the pieces may come from: every
# expression's open and shut face except the angry ones (a03a's are drawn
# on a box that madeart/head_box.cpp removes)
REF_FRAMES = [8, 18, 28, 38, 48, 58, 88, 98, 108, 118]
MAX_PIECES = 4
MIN_PIECE = 8
SEARCH = 14
EXPLICIT = 15
# each set's scale against the adult's, as the faces were made (eyes on eyes)
SCALES = {}
for line in """a4 0.69 0.85 0.99; a0 0.70 0.86 0.99; b4 0.66 0.85 0.98; b0 0.68 0.83 0.99;
c4 0.72 0.85 0.99; c0 0.71 0.87 0.98; e4 0.71 0.86 0.91; e0 0.73 0.85 0.85;
f4 0.63 0.85 0.85; f0 0.68 0.86 0.81; g4 0.69 0.84 0.84; g0 0.70 0.82 0.86""".replace("\n", " ").split(";"):
    k, s0, s1, s5 = line.split()
    for stage, sc in zip("015", (s0, s1, s5)):
        SCALES["a" + k[1] + stage + k[0]] = float(sc)


def to565(a):
    a = a.astype(np.uint32)
    return ((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)


def lookup(folder, name):
    """the file of that name in folder, whatever its case"""
    for f in os.listdir(folder):
        if f.lower() == name.lower():
            return os.path.join(folder, f)
    return os.path.join(folder, name)


def frames(path):
    out = []
    for im in s16.read(path):
        a = np.asarray(im.convert("RGBA"))
        v = to565(a)
        v[a[..., 3] == 0] = 0
        out.append(v)
    return out


def shifted(ref, dx, dy, h, w):
    """ref's pixel at (x + dx, y + dy) for each (x, y) of an h x w frame; 0 outside."""
    out = np.zeros((h, w), dtype=ref.dtype)
    rh, rw = ref.shape
    y0, y1 = max(0, -dy), min(h, rh - dy)
    x0, x1 = max(0, -dx), min(w, rw - dx)
    if y0 < y1 and x0 < x1:
        out[y0:y1, x0:x1] = ref[y0 + dy:y1 + dy, x0 + dx:x1 + dx]
    return out


def fdiv(a, b):
    return a // b  # floor, as the C++ port's fdiv


def resample(src, S, TX, TY, w, h):
    """src (an adult new face, 565, 0 clear) carried to a w x h frame at scale
    S/1000 and offset (TX, TY)/1000: frame pixel x covers src columns
    round((x - tx) / s) up to round((x + 1 - tx) / s); the block's commonest
    color (the first seen of equals, row by row) if at least half of it is
    opaque. Integer arithmetic, so madeart/c1_faces.cpp gets the same."""
    sh, sw = src.shape
    out = np.zeros((h, w), dtype=src.dtype)

    def span(i, T, n):
        a = fdiv(fdiv((i * 1000 - T) * 1000, S) + 500, 1000)
        b = fdiv(fdiv(((i + 1) * 1000 - T) * 1000, S) + 500, 1000)
        return max(0, a), min(n, b)

    xs = [span(x, TX, sw) for x in range(w)]
    for y in range(h):
        ya, yb = span(y, TY, sh)
        if yb <= ya:
            continue
        for x in range(w):
            xa, xb = xs[x]
            if xb <= xa:
                continue
            block = src[ya:yb, xa:xb].ravel()
            opaque = [int(v) for v in block if v]
            if not opaque or len(opaque) * 2 < len(block):
                continue
            counts = {}
            for v in opaque:
                counts[v] = counts.get(v, 0) + 1
            best = max(counts.values())
            out[y, x] = next(v for v in opaque if counts[v] == best)
    return out


def resample_fast(src, S, TX, TY, w, h):
    """resample() for blocks of at most 2 x 2 (scales above one half), in numpy"""
    sh, sw = src.shape

    def spans(n, T, lim):
        i = np.arange(n, dtype=np.int64)
        a = ((i * 1000 - T) * 1000 // S + 500) // 1000
        b = (((i + 1) * 1000 - T) * 1000 // S + 500) // 1000
        return np.maximum(a, 0), np.minimum(b, lim)

    xa, xb = spans(w, TX, sw)
    ya, yb = spans(h, TY, sh)
    assert (xb - xa).max() <= 2 and (yb - ya).max() <= 2
    YA, XA = np.meshgrid(ya, xa, indexing="ij")
    YB, XB = np.meshgrid(yb, xb, indexing="ij")
    vals, valid = [], []
    for dy in (0, 1):
        for dx in (0, 1):
            ok = (YA + dy < YB) & (XA + dx < XB)
            v = src[np.clip(YA + dy, 0, sh - 1), np.clip(XA + dx, 0, sw - 1)]
            vals.append(np.where(ok, v, 0))
            valid.append(ok)
    V, OK = np.stack(vals), np.stack(valid)
    op = OK & (V != 0)
    size, nop = OK.sum(0), op.sum(0)
    counts = np.stack([(op & (V == V[k]) & op[k]).sum(0) for k in range(4)])
    pick = np.take_along_axis(V, counts.argmax(0)[None], 0)[0]
    keep = (nop > 0) & (nop * 2 >= size)
    return np.where(keep, pick, 0).astype(src.dtype)


def fit(src, new, scale):
    """S, TX, TY (thousandths) that carry src onto new with the most equal
    pixels: the offset from the faces' centres, then searched by sixths"""
    S = int(round(scale * 1000))
    h, w = new.shape
    cy, cx = np.argwhere(new != 0).mean(0)
    ay, ax = np.argwhere(src != 0).mean(0)
    tx0, ty0 = cx + 0.5 - S / 1000 * (ax + 0.5), cy + 0.5 - S / 1000 * (ay + 0.5)
    best = None
    for ds in (-10, 0, 10):
        for j in range(-12, 13):
            for i in range(-12, 13):
                TX, TY = int(round(tx0 * 1000)) + i * 167, int(round(ty0 * 1000)) + j * 167
                r = resample_fast(src, S + ds, TX, TY, w, h)
                n = int(((r == new) & (new != 0)).sum())
                if best is None or n > best[0]:
                    best = (n, S + ds, TX, TY)
    n, S, TX, TY = best
    r = resample(src, S, TX, TY, w, h)
    assert (r == resample_fast(src, S, TX, TY, w, h)).all()
    return n, S, TX, TY, r


def patch(new, game, extra=None):
    h, w = new.shape
    opaque = new != 0
    left = opaque.copy()
    codes = np.zeros((h, w), dtype=np.uint8)
    pieces = []
    while len(pieces) < MAX_PIECES:
        best = None
        refs = [(r, game[r], SEARCH) for r in REF_FRAMES] + ([(-1, extra, 1)] if extra is not None else [])
        for r, ref, reach in refs:
            for dy in range(-reach, reach + 1):
                for dx in range(-reach, reach + 1):
                    s = shifted(ref, dx, dy, h, w)
                    hit = left & (s == new)
                    n = int(hit.sum())
                    if best is None or n > best[0]:
                        best = (n, r, dx, dy, hit)
        if best is None or best[0] < MIN_PIECE:
            break
        n, r, dx, dy, hit = best
        pieces.append((r, dx, dy))
        codes[hit] = len(pieces)
        left &= ~hit
    codes[left] = EXPLICIT
    colors = new[left]  # row-major order, as the codes are read
    return pieces, codes, colors


def runs(codes):
    flat = codes.ravel()
    out = []
    i = 0
    while i < len(flat):
        j = i
        while j < len(flat) and flat[j] == flat[i] and j - i < 255:
            j += 1
        out.append((int(flat[i]), j - i))
        i = j
    return out


def fingerprint(game):
    """FNV-1a (32-bit) of the frames the pieces come from: their sizes, then
    their 565 values row by row; the recipe makes nothing from a file that
    differs (a game whose heads were replaced)"""
    h = 2166136261
    for r in REF_FRAMES:
        a = game[r]
        for v in [a.shape[1], a.shape[0]] + [int(x) for x in a.ravel()]:
            for byte in (v & 255, (v >> 8) & 255):
                h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return h


def main(newdir, gamedir, outpath):
    entries, files = [], []
    total_new = total_px = 0
    for sex in SEXES:
        for stage in STAGES:
            for slot in SLOTS:
                name = "a" + sex + stage + slot
                np_ = os.path.join(newdir, name + ".s16")
                gp = lookup(gamedir, name + ".s16")
                if not os.path.exists(np_):
                    continue
                new, game = frames(np_), frames(gp)
                files.append((name, fingerprint(game)))
                adult = frames(os.path.join(newdir, "a" + sex + "3" + slot + ".s16"))
                for f in range(len(new)):
                    if new[f].shape == game[f].shape and (new[f] == game[f]).all():
                        continue
                    carry, extra = (0, 0, 0), None
                    if stage != "3":
                        n, S, TX, TY, extra = fit(adult[f], new[f], SCALES[name])
                        carry = (S, TX, TY)
                    pieces, codes, colors = patch(new[f], game, extra)
                    entries.append((name, f, new[f].shape, carry, pieces, runs(codes), colors))
                    total_new += len(colors)
                    total_px += int((new[f] != 0).sum())
                    print(f"{name} {f:3d} {new[f].shape[1]}x{new[f].shape[0]} carry {carry} pieces {pieces} own {len(colors)}/{int((new[f] != 0).sum())}")
    print(f"{len(entries)} frames, {total_new} of {total_px} pixels the owner's own")

    lines = [
        "// Generated by art/c1_faces_embed.py from the owner's new C1 norn faces;",
        "// do not edit by hand. Pieces of the game's own frames (frame, dx, dy)",
        "// and the pixels that are new (565): no game pixels.",
        "struct C1FacePatch {",
        "\tconst char* name;",
        "\tint frame, w, h;",
        "\tint carry[3]; // the adult new face carried here: scale, x, y (thousandths); 0: none",
        "\tint npieces; // the pieces: frame (-1: the carried face), dx, dy",
        "\tint pieces[4][3];",
        "\tint run0, nruns, color0, ncolors;",
        "};",
    ]
    allruns, allcolors, rows = [], [], []
    for name, f, (h, w), carry, pieces, rs, colors in entries:
        p = [list(x) for x in pieces] + [[0, 0, 0]] * (MAX_PIECES - len(pieces))
        ptxt = ", ".join("{%d, %d, %d}" % tuple(x) for x in p)
        rows.append(f'\t{{"{name}", {f}, {w}, {h}, {{{carry[0]}, {carry[1]}, {carry[2]}}}, {len(pieces)}, {{{ptxt}}}, {len(allruns)}, {len(rs)}, {len(allcolors)}, {len(colors)}}},')
        allruns.extend(rs)
        allcolors.extend(int(c) for c in colors)

    def block(vals, per):
        return ["\t" + ", ".join(vals[i:i + per]) + "," for i in range(0, len(vals), per)]

    lines.append("// code (0 clear, 1-4 a piece, 15 its own color), run length")
    lines.append("static const uint8_t kC1FaceRuns[] = {")
    lines += block([f"{c}, {n}" for c, n in allruns], 12)
    lines.append("};")
    lines.append("static const uint16_t kC1FaceColors[] = {")
    lines += block([f"0x{c:04x}" for c in allcolors], 12)
    lines.append("};")
    lines.append("// the game's head files patched, and their fingerprints")
    lines.append("static const struct { const char* name; uint32_t fnv; } kC1FaceFiles[] = {")
    lines += [f'\t{{"{n}", 0x{h:08x}u}},' for n, h in files]
    lines.append("};")
    lines.append("static const C1FacePatch kC1FacePatches[] = {")
    lines += rows
    lines.append("};")
    with open(outpath, "w") as fh:
        fh.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main(*sys.argv[1:4])
