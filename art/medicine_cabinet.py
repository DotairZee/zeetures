"""The medicine cabinet beside the incubator (additions/medicine-cabinet.cos,
creatures/Medicine.h): a chemist's steel cabinet, standing flat on the
cave floor, its shelves stocked with the three medicines it gives and its
three buttons showing them (owner, 2026-12-19: option A of the redraw
mock-ups, "Chemist's steel cabinet", "but no legs--and update the items with
the graphics we choose for the medicine items it dispenses").

Drawn by Nano Banana 3 (the nano-banana plug-in; Antigravity's image quota
had run out) from our brief: the cave and its machines described in words
and colours sampled from earlier in-game shots, nothing of Gameware's art
shown to it. The mock-up master (feet, mixed shelves) was edited into the
shipped one: the feet taken away so the base stands flat, one medicine per
shelf (top cough syrup, middle fever drops, bottom painkiller) and the
buttons' pictures as the bottles of art/medicines.py, with
previews/redraws-2026-12-19/masters/nanobanana-meds-A.png as the reference;
then that picture edited into "giving" (tray lit, all three buttons pressed
and lit, the rightmost bottle gone from each shelf), registered to the
pixel. The masters, their prompts and costs are in the project folder,
previews/redraws-2026-12-19/masters/ship (about 2 MB each; not committed).

    art/medicine_cabinet/zmcl_frames.png   the six frames, 88 x 130

Frames (the engine's picture numbers, creatures/Medicine.cpp):
  0  ready: the cross lamp green, the tray dark
  1  giving a dose: the tray lit, a fever-drops bottle gone
  2  resting: the lamp dim amber
  3-5  giving cough syrup, fever drops or painkiller: the tray lit, that
     medicine's button pressed and lit, a bottle gone from its shelf
The cabinet is 64 px wide and stands on row 123 (the cave floor at y 866
with the script's MVTO 4856 743), centred in the 88 x 130 frame as before,
with a soft contact shadow under its base.

    python3 art/medicine_cabinet.py OUT_DIR
        writes OUT_DIR/zmcl.png from the frame sheet, and a preview sheet
    python3 art/medicine_cabinet.py --from-masters MASTER_DIR
        cuts the frame sheet anew from the two masters (ready and giving)
        and prints the buttons' rectangles, which must match
        CABINET_BUTTONS in creatures/Medicine.h

The designs before this one (procedural, drawn through Antigravity's CLI:
the console-style dispenser C that shipped from 2026-12-02, and A and B)
are in this file's history (commit 19cc9d90).
"""
import os
import sys

import numpy as np
from PIL import Image

import master_cut as mc

HERE = os.path.dirname(os.path.abspath(__file__))
SHEET = os.path.join(HERE, 'medicine_cabinet', 'zmcl_frames.png')
W, H = 88, 130
BOTTOM = 123          # the cabinet's lowest row (on the cave floor)
CX = 44.0             # its middle
READY = 'med-ready.png'
GIVING = 'med-giving.png'

# In the masters (832 x 1248; the cabinet x 139-692, y 61-1130): what
# changes between ready and giving, inclusive rectangles, found by
# differencing the two (they are registered to the pixel).
TRAY = (232, 905, 612, 1022)
BUTTONS = ((252, 786, 339, 868), (376, 786, 462, 868), (498, 784, 586, 868))
GONE = ((509, 322, 572, 432), (513, 452, 569, 574), (505, 599, 576, 703))  # a bottle off each shelf
LAMP = (330, 40, 500, 185)


def amber_lamp(arr):
    """The green cross lamp turned dim amber (resting)."""
    out = arr.copy()
    x0, y0, x1, y1 = LAMP
    p = out[y0:y1 + 1, x0:x1 + 1]
    r, g, b = p[:, :, 0], p[:, :, 1], p[:, :, 2]
    w = np.clip((g - np.maximum(r, b)) / 0.25, 0, 1)[:, :, None]
    v = g[:, :, None] * 0.86
    amber = np.concatenate([v, v * 0.66, v * 0.27], axis=2)
    p[:, :, :3] = p[:, :, :3] * (1 - w) + amber * w
    return out


def from_masters(master_dir):
    ready = mc.load(os.path.join(master_dir, READY))
    giving = mc.load(os.path.join(master_dir, GIVING))
    assert ready.shape == giving.shape
    bx0, by0, bx1, by1 = mc.opaque_box(ready)
    scale = (BOTTOM + 1) / (by1 + 1 - by0)
    x0 = (bx0 + bx1 + 1) / 2.0 - CX / scale
    y0 = by0

    def region(base, rect):
        return mc.mix(base, giving, mc.feather_rect(base.shape, *rect, soft=3.0))

    lit = region(ready, TRAY)
    pics = [
        ready,
        region(lit, GONE[1]),
        amber_lamp(ready),
    ] + [region(region(lit, BUTTONS[i]), GONE[i]) for i in range(3)]
    frames = [shadowed(mc.cut(p, x0, y0, scale, W, H)) for p in pics]
    os.makedirs(os.path.dirname(SHEET), exist_ok=True)
    mc.write_frames(SHEET, frames)
    print('wrote', os.path.relpath(SHEET, os.path.dirname(HERE)))
    print('cabinet in the frame: x %.1f-%.1f, rows 0-%d (scale %.5f)' % (
        (bx0 - x0) * scale, (bx1 + 1 - x0) * scale, BOTTOM, scale))
    rects = []
    for (a, b, c, d) in BUTTONS:
        rects.append((int(round((a - x0) * scale)), int(round((b - y0) * scale)),
                      int(round((c + 1 - x0) * scale)) - 1, int(round((d + 1 - y0) * scale)) - 1))
    print('CABINET_BUTTONS ' + ', '.join('{%d, %d, %d, %d}' % r for r in rects))


def shadowed(frame):
    """A soft contact shadow of cave soil under the base, behind the cabinet."""
    a = np.asarray(frame, np.float32) / 255.0
    cols = np.nonzero(a[BOTTOM, :, 3] > 0.5)[0]
    sh = np.zeros((H, W), np.float32)
    if len(cols):
        l, r = cols.min() - 1.5, cols.max() + 1.5
        xs = np.arange(W, dtype=np.float32)
        across = np.clip(np.minimum(xs - l, r - xs) / 3.0, 0, 1)
        for k, row in enumerate(range(BOTTOM - 1, min(H, BOTTOM + 4))):
            sh[row] = across * (0.55 if row <= BOTTOM + 1 else 0.55 - 0.16 * (row - BOTTOM - 1))
    soil = np.array([57, 31, 0], np.float32) / 255.0
    out = np.zeros_like(a)
    out[:, :, :3] = soil
    out[:, :, 3] = sh
    # the cabinet over its shadow
    fa = a[:, :, 3:4]
    oa = fa + out[:, :, 3:4] * (1 - fa)
    rgb = np.where(oa > 1e-4, (a[:, :, :3] * fa + out[:, :, :3] * out[:, :, 3:4] * (1 - fa)) / np.maximum(oa, 1e-4), 0)
    return mc.to_image(np.concatenate([rgb, oa], axis=2))


def preview(frames, path, scale=3):
    sheet = Image.new('RGBA', (len(frames) * (W + 6) + 6, H + 12), (214, 171, 87, 255))
    for i, f in enumerate(frames):
        sheet.alpha_composite(f, (6 + i * (W + 6), 6))
    sheet.resize((sheet.width * scale, sheet.height * scale), Image.NEAREST).save(path)


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == '--from-masters':
        from_masters(sys.argv[2])
        sys.exit(0)
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    frames = mc.read_frames(SHEET, 6)
    mc.write_frames(os.path.join(out, 'zmcl.png'), frames)
    preview(frames, os.path.join(out, 'cabinet-sheet.png'))
    print('wrote', os.path.join(out, 'zmcl.png'))
