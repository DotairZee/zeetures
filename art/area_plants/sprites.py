#!/usr/bin/env python3
"""Make the game sprites of the three area food plants (additions/area-plants.cos)
from render_anim.py's frames: our own art, drawn from scratch in 3D by these
scripts (no image is read or copied), so the output ships with the project.

    python3 art/area_plants/sprites.py [OUT_DIR]     # default art/sprites

Each plant has two sprites, frames stacked top to bottom (counted in the
"openc2e-frames" tEXt chunk), laid out as the game's tomato plant is:
  plant, 22 frames of 48 x 48: 0 just rooted, 1-5 growing, 6 grown (its ripe
    fruit hang on it as fruit objects), 7-10 a fruit regrowing on the left,
    11-14 on the right, 15-21 withering;
  fruit, 10 frames of 48 x 24: 0 ripe, 1 riper, 2 overripe, 3-4 rotting,
    5-9 eaten down to its seed.
A hanging fruit's top-left is 10 px left of and 5 px below the plant's
(the left one), or 10 px right of and 20 px below (the right one).

  zgdp, zgdf  Terrarium Bell-Gourd (the biodomes)
  zplp, zplf  Stone-Speckled Plum (the grey rock with the stone head)
  zswp, zswf  Pearl-Drop Sea-Willow (the willow garden in the glass sphere)

render_anim.py also writes preview strips, life-cycle GIFs and a sheet when
run on its own.
"""
import os
import sys

from PIL import Image, PngImagePlugin

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import render_anim  # noqa: E402

SPRITES = {
    "biodome-c": ("zgdp", "zgdf", render_anim.render_biodome_c_frame),
    "rock-a": ("zplp", "zplf", render_anim.render_rock_a_frame),
    "willow-c": ("zswp", "zswf", render_anim.render_willow_c_frame),
}


def stack(frames, path):
    w, h = frames[0].size
    out = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        assert f.size == (w, h)
        out.paste(f.convert("RGBA"), (0, i * h))
    info = PngImagePlugin.PngInfo()
    info.add_text("openc2e-frames", str(len(frames)))
    out.save(path, pnginfo=info, optimize=True)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "sprites")
    for kind, (plant, fruit, render) in SPRITES.items():
        stack([render(i) for i in range(22)], os.path.join(out, plant + ".png"))
        stack([render_anim.render_fruit_frame(kind, i) for i in range(10)], os.path.join(out, fruit + ".png"))
        print(kind, plant, fruit)


if __name__ == "__main__":
    main()
