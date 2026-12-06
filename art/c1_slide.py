"""Make zc1v.png, an extra slide for Old Albia's slide projector (3 4 402):
the owner's own portrait, projected (owner, 2026-12-05: "make it generally
faded, and particularly faded around the edges, like it is being projected";
of the mockup's three strengths, "medium fade").

The whole head is fitted to the slide's 60 px height, centred in its 80 x 60,
and given an alpha of 0.65 that falls away smoothly to nothing at the edges
of an ellipse, so the screen shows through as light on cloth. Only the
owner's picture is read; no game pixels.

    python3 c1_slide.py PORTRAIT.png OUT_DIR

writes OUT_DIR/zc1v.png: 2 frames of 80 x 60, 0 blank, 1 the portrait.
"""
import sys
import numpy as np
from PIL import Image
from PIL.PngImagePlugin import PngInfo

W, H, STRENGTH, EDGE = 80, 60, 0.65, 0.7

src = Image.open(sys.argv[1]).convert("RGB")
head = np.array(src.resize((62, 62), Image.LANCZOS))[1:61]
rgb = np.zeros((H, W, 3), np.uint8)
rgb[:, 9:71] = head
yy, xx = np.mgrid[0:H, 0:W]
r = np.sqrt(((xx - 39.5) / 34) ** 2 + ((yy - 29.5) / 31) ** 2)
v = np.clip((1 - r) / EDGE, 0, 1)
v = v * v * (3 - 2 * v)
alpha = (STRENGTH * v * 255).round().astype(np.uint8)
alpha[:, :9] = 0
alpha[:, 71:] = 0
frame = np.dstack([rgb, alpha])
sheet = np.vstack([np.zeros((H, W, 4), np.uint8), frame])
info = PngInfo()
info.add_text("openc2e-frames", "2")
Image.fromarray(sheet, "RGBA").save(sys.argv[2] + "/zc1v.png", pnginfo=info)
