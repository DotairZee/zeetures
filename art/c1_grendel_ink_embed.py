"""Find the black the Grouchy grendels lost, for madeart/c1_grendel_faces.cpp.

The C1-in-C2 Grendel pack (RudeDog; eem.foo 68a3) was turned over from
Creatures 1, whose palette has solid blacks (243-245) beside the clear 0. In
the pack's 565 pictures both came out as 0, which is clear: holes in the
shut eyes above all. This finds them against the originals and writes down
only where they are; what was clear in Creatures 1 too stays clear.

    python3 art/c1_grendel_ink_embed.py C1_IMAGES PACK_IMAGES FACES OUT.inc

The females' arms were drawn with bites out of them in Creatures 1 already,
from the front and the back, where the males' are whole (owner, 2026-12-29:
"looks like there are female grouchy transparency issues too"). BITES and
nicks() say what is filled there: each pixel is a copy of a painted one beside
it, so that this too is only a list of places. Loose specks are taken away.

C1_IMAGES is Creatures 1's Images folder (palette not needed), PACK_IMAGES
the folder with the pack's files (a10b.s16 and so on), and FACES the owner's
side faces, as for c1_grendel_faces_embed.py: they are drawn in first, and
were made from the pack's, holes and all.
"""

import os
import struct
import sys

import numpy as np
from scipy import ndimage as nd

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c1_grendel_faces_embed import fingerprint, picture, read

INK = (243, 244, 245)


# the females': (file, frame): {row: columns to fill}, in the males' outline
BITES = {
    ("i50b", 8): {8: [7], 10: [8], 11: [3, 8], 12: [3, 4, 8, 9], 13: [4]},
    ("i50b", 9): {15: [7], 16: [7], 17: [3, 7, 8], 18: [8]},
    ("k50b", 9): {7: [8, 9], 8: [9], 9: [10], 16: [6], 17: [6], 18: [5, 6, 7], 19: [5]},
    ("l50b", 8): {2: [8], 3: [7, 8, 9], 4: [9]},
}
NICKED = "cdfgik"  # (not the hands and feet: the gaps are fingers and claws)
CLEAR = 65535


def nicks(solid):
    """clear pixels with paint on three sides or more, until there are none"""
    solid, out = solid.copy(), []
    while True:
        p = np.pad(solid, 1).astype(int)
        beside = p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]
        more = np.flatnonzero(~solid & (beside >= 3))
        if not len(more):
            return out
        out += more.tolist()
        solid.flat[more] = True


def patches(file, game):
    """(frame, where, the pixel to copy there or CLEAR), in order"""
    out = []
    for f, frame in enumerate(game):
        h, w = frame.shape
        solid, light = frame != 0, (frame >> 11) * 2.4 + (frame >> 5 & 63) * 2.4 + (frame & 31) * 0.9
        bite = [y * w + x for y, xs in BITES.get((file, f), {}).items() for x in xs]
        if file[0] in NICKED:
            whole = solid.copy()
            whole.flat[bite] = True
            bite += nicks(whole)
        while bite:  # (those with the most paint beside them first)
            def beside(at):
                y, x = divmod(at, w)
                return [(y + dy) * w + x + dx for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                        if (dy or dx) and 0 <= y + dy < h and 0 <= x + dx < w and solid[y + dy, x + dx]]
            at = max(bite, key=lambda b: len(beside(b)))
            bite.remove(at)
            by = sorted(beside(at), key=lambda b: light.flat[b])
            if not by:
                raise SystemExit(f"{file} {f}: nothing beside {at}")
            out.append((f, at, by[len(by) // 2]))  # (neither the lightest nor the darkest)
            solid.flat[at], light.flat[at] = True, light.flat[by[len(by) // 2]]
        lab, n = nd.label(solid, np.ones((3, 3)))
        for k in range(1, n + 1):
            if (lab == k).sum() <= 3:
                out += [(f, int(at), CLEAR) for at in np.flatnonzero(lab == k)]
    return out


def spr(path):
    data = open(path, "rb").read()
    out = []
    for i in range(struct.unpack("<H", data[:2])[0]):
        at, w, h = struct.unpack("<IHH", data[2 + 8 * i:10 + 8 * i])
        if w and h:
            out.append(np.frombuffer(data, "u1", w * h, at).reshape(h, w))
    return out


def original(frame, c1):
    """the Creatures 1 picture this one was made from"""
    def apart(q):
        ink = np.isin(q, INK)
        return int(((frame == 0) & (q != 0) & ~ink).sum() + ((frame != 0) & ((q == 0) | ink)).sum())
    best = min((q for q in c1 if q.shape == frame.shape), key=apart)
    return best, apart(best)


def inside(clear):
    """clear, but not joined to the outside"""
    lab, _ = nd.label(np.pad(clear, 1, constant_values=True))
    return (clear & (lab != lab[0, 0])[1:-1, 1:-1])


def main(c1_images, images, faces, path):
    spots, heads, mends, mended = [], [], [], []
    for part in "abcdefghijkl":
        for sex, face in ((1, "b0"), (5, "b4")):
            file, first = f"{part}{sex}0b", len(spots)
            game = read(os.path.join(images, file + ".s16"))
            c1 = spr(os.path.join(c1_images, f"{part}{sex}00.spr"))
            whole = [frame.copy() for frame in game]  # (with its black)
            for f, frame in enumerate(game):
                was, apart = original(frame, c1)
                if apart > 25:
                    print("  ", file, f, apart, "pixels unlike Creatures 1's")
                lost = (frame == 0) & np.isin(was, INK)
                made = f"{faces}/{face}/{f}.png"
                if part == "a" and 20 <= f < 100 and f % 10 < 8 and os.path.exists(made):
                    # (a face of the owner's: its own holes, but for those Creatures 1 had)
                    new = picture(made)
                    lost = (new == 0) & (np.isin(was, INK) | (inside(new == 0) & ~inside(was == 0)))
                spots += [(f, int(i)) for i in np.flatnonzero(lost)]
                whole[f][lost] = 0x0020
            if len(spots) > first:
                heads.append(f"\t{{0x{fingerprint(game):08x}u,{first},{len(spots) - first}}}, // {file}")
            new = patches(file, whole) if sex == 5 else []
            if new:
                mended.append(f"\t{{0x{fingerprint(game):08x}u,{len(mends)},{len(new)}}}, // {file}")
                mends += new
            print(file, len(spots) - first, len(new))
    text = ["// Generated by art/c1_grendel_ink_embed.py; do not edit by hand. Where the",
            "// pack's pictures are clear and Creatures 1's were black.",
            "struct Ink { uint32_t fnv; int first, count; };",
            "struct Spot { uint8_t frame; uint16_t at; }; // (row by row)",
            "static const Spot kSpots[] = {"]
    text += ["\t" + ",".join("{%d,%d}" % s for s in spots[i:i + 16]) + "," for i in range(0, len(spots), 16)] + ["};"]
    text += ["static const Ink kInk[] = {"] + heads + ["};"]
    text += ["// ... and where the females' were bitten into: a copy of the pixel at `from`",
             f"// ({CLEAR}: a loose speck, taken away)",
             "struct Patch { uint8_t frame; uint16_t at, from; };",
             "static const Patch kPatches[] = {"]
    text += ["\t" + ",".join("{%d,%d,%d}" % m for m in mends[i:i + 12]) + "," for i in range(0, len(mends), 12)] + ["};"]
    text += ["static const Ink kPatched[] = {"] + mended + ["};"]
    with open(path, "w") as fh:
        fh.write("\n".join(text) + "\n")
    print(len(spots), "pixels,", len(mends), "mended,", os.path.getsize(path) // 1024, "KB")


if __name__ == "__main__":
    main(*sys.argv[1:5])
