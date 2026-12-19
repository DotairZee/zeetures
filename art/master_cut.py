"""Helpers for art made from large drawn masters (medicine_cabinet.py,
medicines.py, cryo_cabinet.py): load a master as float RGBA, cut and shrink
part of it into a game frame without dark fringes, and read or write frame
sheets (frames stacked top to bottom, counted in an openc2e-frames tEXt
chunk, as lift.py's write_png).

The masters themselves are large and are not committed (they live in the
project folder beside the mock-ups); the scripts that use these helpers
commit only the small frame sheets they make from them.
"""
import numpy as np
from PIL import Image, PngImagePlugin

ALPHA_FLOOR = 0.12   # alpha below this is dropped (stray haze around the edges)


def load(path):
    """A master as float32 RGBA in 0..1, shape (h, w, 4)."""
    return np.asarray(Image.open(path).convert('RGBA'), np.float32) / 255.0


def to_image(arr):
    return Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), 'RGBA')


def opaque_box(arr, level=0.5):
    """(x0, y0, x1, y1) of the pixels at least `level` opaque, inclusive."""
    ys, xs = np.nonzero(arr[:, :, 3] >= level)
    return int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())


def cut(arr, x0, y0, scale, w, h, floor=ALPHA_FLOOR):
    """A w x h frame whose pixel (u, v) covers the master from
    (x0 + u / scale, y0 + v / scale): premultiplied, Lanczos, then alpha
    below `floor` dropped. The master is padded, so the frame may reach past
    its edges."""
    pad = int(max(w, h) / scale) + 4
    a = arr[:, :, 3:4]
    pm = np.concatenate([arr[:, :, :3] * a, a], axis=2)
    pm = np.pad(pm, ((pad, pad), (pad, pad), (0, 0)))
    im = to_image(pm)
    box = (x0 + pad, y0 + pad, x0 + pad + w / scale, y0 + pad + h / scale)
    out = np.asarray(im.resize((w, h), Image.LANCZOS, box=box), np.float32) / 255.0
    oa = out[:, :, 3:4]
    rgb = np.where(oa > 1e-4, out[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    oa = np.where(oa < floor, 0.0, oa)
    return to_image(np.concatenate([np.clip(rgb, 0, 1), np.clip(oa, 0, 1)], axis=2))


def read_frames(path, n=None):
    """The frames of a sheet (stacked top to bottom); n from its tEXt chunk
    unless given."""
    sheet = Image.open(path)
    n = n or int(sheet.info.get('openc2e-frames', 1))
    sheet = sheet.convert('RGBA')
    h = sheet.height // n
    assert h * n == sheet.height, (path, sheet.size, n)
    return [sheet.crop((0, i * h, sheet.width, (i + 1) * h)) for i in range(n)]


def write_frames(path, frames):
    w, h = frames[0].size
    sheet = Image.new('RGBA', (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        assert f.size == (w, h), (path, i, f.size)
        sheet.paste(f, (0, i * h))
    info = PngImagePlugin.PngInfo()
    info.add_text('openc2e-frames', str(len(frames)))
    sheet.save(path, pnginfo=info, optimize=True)


def feather_rect(shape, x0, y0, x1, y1, soft=3.0):
    """A 0..1 mask of the rectangle (master pixels, inclusive), its edges
    softened over `soft` pixels."""
    h, w = shape[:2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    dx = np.minimum(xs - (x0 - soft), (x1 + soft) - xs)
    dy = np.minimum(ys - (y0 - soft), (y1 + soft) - ys)
    return np.clip(np.minimum(dx, dy) / max(soft, 1e-3), 0, 1)[:, :, None]


def mix(a, b, m):
    """a where m is 0, b where m is 1 (float RGBA arrays)."""
    return a * (1.0 - m) + b * m
