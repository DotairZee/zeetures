"""Zeetures's own medicines: cough syrup, fever drops, and a painkiller
(owner, 2026-12-02, from a player's stream: bring back Creatures 1's cough,
fever, and pain medicines; creatures/Medicine.h, additions/medicines.cos).

Set A of the redraw mock-ups, "Chemist's bottles, redrawn" (owner,
2026-12-19), each told apart by shape and colour:
  0 cough syrup: a round-shouldered amber bottle of dark red syrup with a
    black screw cap and a red-banded label
  1 fever drops: a slim cobalt-blue dropper bottle with a white collar, a
    black bulb and a blue-banded label
  2 painkiller: a white tablet tub with a green lid and a white cross on a
    green band
Drawn by Nano Banana 3 (the nano-banana plug-in) from our brief (the cave
floor and the creatures' size described in words; nothing of Gameware's art
shown to it): previews/redraws-2026-12-19/masters/nanobanana-meds-A.png in
the project folder (not committed). The three are cut from it at one scale
(the tallest 24 px), each centred in a 16 x 24 frame standing on its bottom
row, with a faint dark outline so they read against any background:

    art/medicines/zmdb_frames.png   the three frames, 16 x 24

The same pictures are the Health Kit Doctor shelf's (C2Kits.cpp), and the
medicine cabinet's shelves and buttons show them (art/medicine_cabinet.py).

    python3 art/medicines.py OUT_DIR
        writes OUT_DIR/zmdb.png from the frame sheet, and a preview sheet
    python3 art/medicines.py --from-masters MASTER
        cuts the frame sheet anew from the master picture

The bottles drawn before (procedural, 2026-12-02) are in this file's
history (commit 54484504).
"""
import os
import sys

import numpy as np
from PIL import Image

import master_cut as mc

HERE = os.path.dirname(os.path.abspath(__file__))
SHEET = os.path.join(HERE, 'medicines', 'zmdb_frames.png')
DW, DH = 16, 24


def columns(alpha):
    """The runs of columns the three bottles stand in, left to right."""
    xs = np.nonzero((alpha >= 0.5).any(axis=0))[0]
    runs, start = [], xs[0]
    for a, b in zip(xs[:-1], xs[1:]):
        if b > a + 1:
            runs.append((start, a))
            start = b
    runs.append((start, xs[-1]))
    assert len(runs) == 3, runs
    return runs


def outlined(im):
    """A faint dark outline around the picture."""
    a = np.asarray(im, np.float32) / 255.0
    al = a[:, :, 3]
    grown = al.copy()
    p = np.pad(al, 1)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        grown = np.maximum(grown, p[1 + dy:1 + dy + al.shape[0], 1 + dx:1 + dx + al.shape[1]] * 0.8)
    ring = np.clip(grown - al, 0, 1) * 0.5
    dark = np.array([30, 24, 20], np.float32) / 255.0
    oa = al + ring * (1 - al)
    rgb = np.where(oa[:, :, None] > 1e-4,
                   (a[:, :, :3] * al[:, :, None] + dark * (ring * (1 - al))[:, :, None]) / np.maximum(oa, 1e-4)[:, :, None], 0)
    return mc.to_image(np.concatenate([rgb, oa[:, :, None]], axis=2))


def from_masters(master):
    arr = mc.load(master)
    runs = columns(arr[:, :, 3])
    boxes = []
    for x0, x1 in runs:
        ys = np.nonzero((arr[:, x0:x1 + 1, 3] >= 0.5).any(axis=1))[0]
        boxes.append((x0, ys.min(), x1, ys.max()))
    tallest = max(b[3] + 1 - b[1] for b in boxes)
    widest = max(b[2] + 1 - b[0] for b in boxes)
    scale = min(DH / tallest, (DW - 1) / widest)
    frames = []
    for x0, y0, x1, y1 in boxes:
        cx = (x0 + x1 + 1) / 2.0
        frames.append(outlined(mc.cut(arr, cx - DW / 2.0 / scale, y1 + 1 - DH / scale, scale, DW, DH)))
    os.makedirs(os.path.dirname(SHEET), exist_ok=True)
    mc.write_frames(SHEET, frames)
    print('wrote', os.path.relpath(SHEET, os.path.dirname(HERE)), '(scale %.4f)' % scale)


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == '--from-masters':
        from_masters(sys.argv[2])
        sys.exit(0)
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    world = mc.read_frames(SHEET, 3)
    mc.write_frames(os.path.join(out, 'zmdb.png'), world)
    sheet = Image.new('RGBA', (3 * 22 + 10, 34), (96, 112, 92, 255))
    x = 5
    for im in world:
        sheet.alpha_composite(im, (x, 29 - im.height))
        x += 22
    sheet.resize((sheet.width * 6, sheet.height * 6), Image.NEAREST).save(os.path.join(out, 'medicines-sheet.png'))
    print('wrote', os.path.join(out, 'zmdb.png'))
