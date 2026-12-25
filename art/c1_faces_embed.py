"""Pack the owner's C1 norn faces for madeart/c1_faces.cpp.

The owner's faces for the C1 norns (twelve heads: slots a, b, c, e, f, g,
both sexes) show every feeling, from the side and toward the camera, at
every age. Zeetures cannot ship the game's head pictures, so this writes
only what is new, and the engine builds the rest from the player's own copy:

- Adult: each new frame is pieces of the game's own frames, or of new
  frames made before it (a frame, turned round or not, and an offset), plus
  the pixels that are newly painted (565, as the file stores them).
- Baby and child: the game shrank its adult heads (0.70 and 0.85), so the
  new faces are shrunk the same way when they are made (shrink() below),
  over the younger head's own pixels wherever the feeling changes nothing.
  Only the few pixels tidied by hand rules afterwards are written here.
- Old: the younger head with gray hair. The hair is found by its color when
  the picture is made (c1_faces_hair.cpp); where it has the color of the fur
  (the male Horse, Ron) by an outline drawn by hand, written here.

    python3 art/c1_faces_embed.py FACES GAME_IMAGES OUT.inc

FACES holds the finished faces, one HEAD.npz and HEAD.json for each head
("a4": the slot, then 4 for female or 0 for male), every frame laid on a
canvas of 160 x 124 with the game's own frame at (26, 26). GAME_IMAGES is
the game's Images folder.
"""

import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import s16  # noqa: E402

P, W, H = 26, 160, 124
HEADS = [s + x for s in "abcefg" for x in "40"]
STAGE = {"baby": "0", "child": "1", "adult": "3", "old": "5"}
SCALE = {"baby": 0.70, "child": 0.85}
MAX_PIECES, MIN_PIECE = 7, 8
CLEAR, OWN = 14, 15


def fingerprint(path):
    """FNV-1a (32-bit) of a head file's frames: their sizes, then their 565
    values row by row; nothing is made from a file that differs"""
    h = 2166136261
    for im in s16.read(path):
        a = np.asarray(im.convert("RGBA")).astype(np.uint16)
        v = ((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)
        v[a[..., 3] == 0] = 0
        data = np.array([im.width, im.height], "<u2").tobytes() + v.astype("<u2").tobytes()
        for b in data:
            h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def shifted(a, dy, dx):
    return np.roll(np.roll(a, dy, 0), dx, 1)


def pieces_of(f, new, game, made, width):
    """the pieces that explain most of new, then the pixels nothing explains"""
    refs, seen = [], set()
    order = [f % 20, f] + [g for g in range(120) if g % 10 == f % 10]
    for g in order:
        key = game[g].tobytes()
        if key not in seen:
            seen.add(key)
            refs.append((0, g, game[g], 0, 3))
    refs += [(1, g, m, 0, 3) for g, m in made.items() if g % 10 == f % 10]
    if 4 <= f % 10 < 8 and f - 4 in made:  # turned round: the canvas is mirrored
        refs.append((2, f - 4, made[f - 4][:, ::-1], 2 * P + width - W, 9))
    left, codes, out = new != 0, np.zeros((H, W), np.uint8), []
    while len(out) < MAX_PIECES:
        best = (0,)
        for kind, g, ref, mid, reach in refs:
            for dy in range(-3, 4):
                for dx in range(mid - reach, mid + reach + 1):
                    hit = left & (shifted(ref, dy, dx) == new)
                    n = int(hit.sum())
                    if n > best[0]:
                        best = (n, kind, g, dx, dy, hit)
        if best[0] < MIN_PIECE:
            break
        out.append(best[1:5])
        codes[best[5]] = len(out)
        left &= ~best[5]
    codes[left] = OWN
    return out, codes


def rebuilt(f, out, codes, own, game, made):
    a = np.zeros((H, W), np.uint16)
    for i, (kind, g, dx, dy) in enumerate(out, 1):
        ref = game[g] if kind == 0 else made[g] if kind == 1 else made[g][:, ::-1]
        a[codes == i] = shifted(ref, dy, dx)[codes == i]
    a[codes == OWN] = own
    return a


def rgba(v):
    """565 to premultiplied floats, alpha 0 or 1"""
    on = v != 0
    return np.stack([((v >> 11) & 31) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3, on], -1).astype(float) * on[..., None]


def kernel(n, k, o):
    """each output pixel's weights over the input (Catmull-Rom, widened by the shrink)"""
    c = (np.arange(n) + 0.5 - P) / k + P + o
    x = np.abs(c[:, None] - (np.arange(n) + 0.5)[None]) * k
    a = -0.5
    m = np.where(x < 1, (a + 2) * x**3 - (a + 3) * x**2 + 1, np.where(x < 2, a * x**3 - 5 * a * x**2 + 8 * a * x - 4 * a, 0))
    return m / np.maximum(m.sum(1, keepdims=True), 1e-6)


def shrink(a, k, at):
    return np.einsum("xj,yjc->yxc", kernel(W, k, at[1]), np.einsum("yi,ijc->yjc", kernel(H, k, at[0]), a))


def younger(new, rest, small, k, at):
    """the adult's new face on the younger head: c1_faces.cpp's younger()"""
    n, o, q = rgba(new), rgba(rest), rgba(small)
    ch = ((new != rest) * 1.0)[..., None]
    if not ch.any():
        return small
    d = shrink(ch, k, at)[..., 0].clip(0, 1)
    d[d < 0.04] = 0
    e = shrink(n, k, at) + (q - shrink(o, k, at)) * ((1 - d) ** 2)[..., None]
    rgb = np.round((e[..., :3] / np.maximum(e[..., 3:], 0.5)).clip(0, 255)).astype(np.uint16)
    v = ((rgb[..., 0] >> 3) << 11) | ((rgb[..., 1] >> 2) << 5) | (rgb[..., 2] >> 3)
    v[v == 0] = 32
    v[e[..., 3] < 0.5] = 0
    return np.where(d > 0, v, small).astype(np.uint16)


class Out:
    def __init__(self):
        self.runs, self.colors, self.frames = [], [], []

    def add(self, stage, f, pieces, codes, colors):
        """the box of codes that says anything, run-length coded"""
        ys, xs = np.nonzero(codes)
        if len(ys):
            y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        else:
            y0 = y1 = x0 = x1 = 0
        flat = codes[y0:y1, x0:x1].ravel()
        start, i = len(self.runs), 0
        while i < len(flat):
            j = i
            while j < len(flat) and flat[j] == flat[i] and j - i < 255:
                j += 1
            self.runs.append((int(flat[i]), j - i))
            i = j
        p = [list(q) for q in pieces] + [[0] * 4] * (MAX_PIECES - len(pieces))
        self.frames.append([stage, f, int(x0), int(y0), int(x1 - x0), int(y1 - y0), len(pieces), p, start, len(self.runs) - start, len(self.colors)])
        self.colors += [int(c) for c in colors]


def bits(m):
    """a mask as runs of off, on, off, ..."""
    flat, out, on, i = m.ravel(), [], False, 0
    while i < len(flat):
        j = i
        while j < len(flat) and flat[j] == on:
            j += 1
        out.append(j - i)
        on, i = not on, j
    return out


def pack(args):
    head, faces, images = args
    d, num = np.load(f"{faces}/{head}.npz"), json.load(open(f"{faces}/{head}.json"))
    out, made = Out(), {}
    game = {n: {f: d[f"game-{n}-{f}"] for f in range(120)} for n in STAGE}
    fs = sorted(int(k[4:]) for k in d.files if k.startswith("new-"))
    painted = 0
    for f in fs:
        new = d[f"new-{f}"]
        pcs, codes = pieces_of(f, new, game["adult"], made, num["size"]["adult"][f % 20][0])
        own = new[codes == OWN]
        assert (rebuilt(f, pcs, codes, own, game["adult"], made) == new).all(), (head, f)
        out.add(3, f, pcs, codes, own)
        made[f] = new
        painted += len(own)
    tidied = 0
    for age, stage in (("child", 1), ("baby", 0)):
        for f in fs:
            r = f % 20
            v = younger(made[f], game["adult"][r], game[age][r], SCALE[age], num[age][str(r)])
            want = d[f"{age}-{f}"]
            codes = np.where(v == want, 0, np.where(want == 0, CLEAR, OWN)).astype(np.uint8)
            tidied += int((codes > 0).sum())
            if codes.any():
                out.add(stage, f, [], codes, want[codes == OWN])
    # how far each view's frames, any feeling, reach past the game's own left and up
    margins = []
    for n in STAGE:
        final = [d[f"{k}-{f}"] if f"{k}-{f}" in d.files else game[n][f] for k in ("new" if n == "adult" else n,) for f in range(120)]
        margins.append([[max(0, P - min(int(np.nonzero(c.any(ax))[0][0]) for c in final[v::10])) for ax in (0, 1)] for v in range(10)])
    num["margins"] = margins
    hair = [(k, bits(d[k])) for k in d.files if k.startswith(("hair-", "sad-"))]
    fnv = {n: fingerprint(next(os.path.join(images, x) for x in os.listdir(images) if x.lower() == f"a{head[1]}{STAGE[n]}{head[0]}.s16")) for n in STAGE}
    print(head, len(fs), "faces,", painted, "painted pixels,", tidied, "tidied at the younger ages", flush=True)
    return head, out, num, hair, fnv


def rows(vals, per):
    return ["\t" + ",".join(vals[i:i + per]) + "," for i in range(0, len(vals), per)]


def main(faces, images, path):
    from multiprocessing import Pool
    with Pool(6) as pool:
        packed = pool.map(pack, [(h, faces, images) for h in HEADS], chunksize=1)
    runs, colors, frames, heads, seats, olds, hairs, hairruns, margins = ([] for _ in range(9))
    for head, out, num, hair, fnv in packed:
        first = len(frames)
        for st, f, x, y, w, h, n, p, r0, rn, c0 in out.frames:
            ptxt = ",".join("{%d,%d,%d,%d}" % tuple(q) for q in p[:max(n, 1)])
            frames.append(f"\t{{{st},{f},{x},{y},{w},{h},{n},{{{ptxt}}},{r0 + len(runs)},{rn},{c0 + len(colors)}}},")
        runs += out.runs
        colors += out.colors
        for age in ("child", "baby"):
            seats.append("\t{" + ",".join("{%.17g,%.17g}" % tuple(num[age].get(str(r), (0, 0))) for r in range(20)) + "},")
            assert all(str(r) in num[age] for r in range(20) if r % 10 != 9)
        margins += ["\t{" + ",".join("{%d,%d}" % tuple(m) for m in views) + "}," for views in num["margins"]]
        old = num["old"]
        lie = ",".join("{%d,%d,%d}" % (old["S"][str(r)][2], old["S"][str(r)][0], old["S"][str(r)][1]) for r in range(20))
        own = sorted((int(f), v) for f, v in old["own"].items())
        assert len(own) == 16
        ownt = ",".join("{%d,%d,%d,%d,%d}" % (f, *v) for f, v in own)
        front = ",".join("{%d,%d}" % tuple(old["front"][str(f)]) for f in (88, 98, 108, 118))
        shut = ",".join("{%d,%d}" % tuple(num["shut"][str(v)]) for v in range(9))
        at = ",".join("{%d,%d}" % tuple(old["AT"].get(str(v), (0, 0))) for v in range(4, 8))
        lv = old["lv"] or (0, 0)
        olds.append(f"\t{{{{{lie}}},{{{ownt}}},{{{front}}},{{{shut}}},{{{at}}},{lv[0]:.17g},{lv[1]:.17g}}},")
        for k, b in hair:
            kind, v = k.split("-")
            hairs.append(f'\t{{"{head}",{int(kind == "sad")},{v},{len(hairruns)},{len(b)}}},')
            hairruns += b
        heads.append(f'\t{{"{head}",{first},{len(frames) - first},{{{",".join("0x%08xu" % fnv[n] for n in STAGE)}}},{int(num["older"] == "child")}}},')
    text = ["// Generated by art/c1_faces_embed.py from the owner's C1 norn faces; do not",
            "// edit by hand. Where each new frame's pixels come from in the player's own",
            "// copy of the game, and the pixels that are newly painted (565).",
            "struct C1Piece { uint8_t kind; int16_t frame, dx, dy; }; // kind: 0 a game frame, 1 a new frame, 2 a new frame turned round",
            "struct C1Frame {",
            "\tuint8_t stage; int16_t frame, x, y, w, h; uint8_t npieces;",
            f"\tC1Piece pieces[{MAX_PIECES}];",
            "\tint run0, nruns, color0;",
            "};",
            "struct C1Old { // the old head: which younger frame each resting one shows and how far it lies from it,",
            "\tint16_t lie[20][3]; // (frame, down, right)",
            "\tint16_t own[16][5]; // the game's own feelings toward the camera and away: frame, down, right, and the eyes' shift",
            "\tint16_t front[4][2], shut[9][2], turned[4][2]; // the eyes' shift; the shut head's; the outlines' on the left views",
            "\tdouble dark, light; // the hair's own range",
            "};",
            "struct C1Head { const char* head; int frame0, nframes; uint32_t fnv[4]; bool oldFromChild; }; // fnv: baby, child, adult, old",
            "// code (0 clear, or as made; 1-7 a piece; 14 cleared; 15 its own color), run length",
            "static const uint8_t kC1Runs[] = {"]
    text += rows([f"{c},{n}" for c, n in runs], 24) + ["};", "static const uint16_t kC1Colors[] = {"] + rows([f"0x{c:04x}" for c in colors], 20) + ["};"]
    text += ["static const C1Frame kC1Frames[] = {"] + frames + ["};"]
    text += ["// where the adult head lies under the child's and the baby's (down, right), by resting frame", "static const double kC1Seats[][20][2] = {"] + seats + ["};"]
    text += ["// how far each view reaches past the game's frame (left, up), by age", "static const uint8_t kC1Margins[][10][2] = {"] + margins + ["};"]
    text += ["static const C1Old kC1Olds[] = {"] + olds + ["};"]
    text += ["// hair outlined by hand: head, 1 for the lock a drooping ear uncovers, view", "static const struct { const char* head; int sad, view, run0, nruns; } kC1Hair[] = {"] + hairs + ["};"]
    text += ["static const uint16_t kC1HairRuns[] = {"] + rows([str(b) for b in hairruns], 24) + ["};"]
    text += ["static const C1Head kC1Heads[] = {"] + heads + ["};"]
    with open(path, "w") as fh:
        fh.write("\n".join(text) + "\n")
    print(len(frames), "frames,", len(colors), "colors,", os.path.getsize(path) // 1024, "KB")


if __name__ == "__main__":
    main(*sys.argv[1:4])
