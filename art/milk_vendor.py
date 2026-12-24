"""The Baby's Milk vendor's pictures (zmkv, 10 frames of 60 x 92: design G)
and its bottles' (zmkb, 3 frames of 16 x 24: bottle Q), for
additions/milk-vendor.cos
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

Variations of 2026-12-19, after the owner's review ("give me variations on
the milk dome--and note that it should lie flat on the ground, rather than
rounded at its base"; "have agy redraw the milk bottle sprites, as well").
agy was out of image quota (429), so these were drawn by Nano Banana 3
(the nano-banana plugin, at the owner's word) from our brief and C's own
master as the reference; masters, prompts and make_frames.py are in
previews/kai-milk/masters in the project folder. C's dome, lamps, handles
and lever on a base that stands flat on the floor:

    art/milk_vendor/vendor_D_frames.png  D: on a stone-and-brass plinth
    art/milk_vendor/vendor_E_frames.png  E: on a straight-sided drum
    art/milk_vendor/vendor_F_frames.png  F: on a flat-footed cabinet
    art/milk_vendor/vendor_G_frames.png  G: narrow (60 x 92 frames), on
                                         small square feet; its hatch is
                                         at x 30, so the drop in
                                         milk-vendor.cos is posl + 22
    art/milk_vendor/bottle_P_frames.png  bottle P: straight, with marks
    art/milk_vendor/bottle_Q_frames.png  bottle Q: round, ribbed like the dome
    art/milk_vendor/bottle_R_frames.png  bottle R: slim, with a brass band

G with bottle Q is the one in the game (owner, 2026-12-19: "G is great";
the round, ribbed bottle; beside the incubator, where only a narrow vendor
fits). C was the first in the game; A-F are kept here as the designs
compared (previews/kai-milk/ in the project folder). G's frames keep the
floor on their last row, as every design's do: it is set 3 px into the
ground by its place (make_milk_cob.py), not by its pictures.

    python3 art/milk_vendor.py [A-G] [P|Q|R]

writes art/sprites/zmkv.png and art/sprites/zmkb.png (frames stacked top to
bottom, counted in a tEXt chunk, as lift.py's write_png). With no letters it
writes what the game ships: G and Q.
"""
import os
import sys

from PIL import Image, PngImagePlugin

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'milk_vendor')
OUT = os.path.join(HERE, 'sprites')


def frames(path, w, h, n):
    sheet = Image.open(path).convert('RGBA')
    w = w or sheet.width // n   # (0: as wide as the sheet holds)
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
    design = sys.argv[1] if len(sys.argv) > 1 else 'G'
    flask = sys.argv[2] if len(sys.argv) > 2 else 'Q'
    vendor = frames(os.path.join(SRC, f'vendor_{design}_frames.png'), 0, 92, 10)
    bottle = frames(os.path.join(SRC, f'bottle_{flask}_frames.png' if flask else 'bottle_frames.png'), 16, 24, 3)
    write_png(os.path.join(OUT, 'zmkv.png'), vendor)
    write_png(os.path.join(OUT, 'zmkb.png'), bottle)
    print(f"wrote art/sprites/zmkv.png (design {design}, {vendor[0].width} x 92) and art/sprites/zmkb.png (bottle {flask or 'as shipped'})")
