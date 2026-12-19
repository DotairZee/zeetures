"""The Baby's Milk vendor's pictures (zmkv, 10 frames of 84 x 92) and its
bottles' (zmkb, 3 frames of 16 x 24), for additions/milk-vendor.cos
(owner, 2026-12-19: "I would like to include the milk vendor, but I want to
redo the sprites for it, because I do not like them or think that they fit
well graphically in the game").

Drawn by Antigravity's CLI (agy, its built-in image tool) from our brief: the
arcade under the incubator cave described in words and colours sampled from
it (warm dim light from the upper left; the grey, brass and lamp-lit family
of the cheese machine and the computers there), three designs, each a master
picture on magenta edited into its lit and open states, keyed and scaled
down by agy, and a 10-frame press: the lever pulled, the lamps lit in turn,
the milk swirling with a 1 px shudder, the hatch opening and glowing, and
back to rest. Nothing of Lis Morris's milk.s16 or of Creatures 2's art was
used or shown to it.

    art/milk_vendor/vendor_A_frames.png  A: a glass churn on a cabinet
    art/milk_vendor/vendor_B_frames.png  B: a dairy tank on legs
    art/milk_vendor/vendor_C_frames.png  C: a teat-topped milk dome on a
                                         domed base, with a side lever
    art/milk_vendor/bottle_frames.png    the bottle: full, half, empty

C is the one in the game (narrow enough for its spot, and it reads as a
baby's bottle at a glance); A and B are kept here as the designs compared
(previews/kai-milk/ in the project folder). The hatch is at x 29-54, y
66-90 of the 84 x 92 frame (C), its sill on the floor.

    python3 art/milk_vendor.py [A|B|C]

writes art/sprites/zmkv.png and art/sprites/zmkb.png (frames stacked top to
bottom, counted in a tEXt chunk, as lift.py's write_png).
"""
import os
import sys

from PIL import Image, PngImagePlugin

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'milk_vendor')
OUT = os.path.join(HERE, 'sprites')


def frames(path, w, h, n):
    sheet = Image.open(path).convert('RGBA')
    assert sheet.size == (w * n, h), (path, sheet.size)
    return [sheet.crop((i * w, 0, (i + 1) * w, h)) for i in range(n)]


def write_png(path, pics):
    w, h = pics[0].size
    sheet = Image.new('RGBA', (w, h * len(pics)), (0, 0, 0, 0))
    for i, f in enumerate(pics):
        assert f.size == (w, h)
        sheet.paste(f, (0, i * h))
    info = PngImagePlugin.PngInfo()
    info.add_text('openc2e-frames', str(len(pics)))
    sheet.save(path, pnginfo=info, optimize=True)


if __name__ == '__main__':
    design = sys.argv[1] if len(sys.argv) > 1 else 'C'
    vendor = frames(os.path.join(SRC, f'vendor_{design}_frames.png'), 84, 92, 10)
    bottle = frames(os.path.join(SRC, 'bottle_frames.png'), 16, 24, 3)
    write_png(os.path.join(OUT, 'zmkv.png'), vendor)
    write_png(os.path.join(OUT, 'zmkb.png'), bottle)
    print(f"wrote art/sprites/zmkv.png (design {design}) and art/sprites/zmkb.png")
