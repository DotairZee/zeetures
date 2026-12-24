"""The verb computer's "stay" word picture, made on the player's own machine
from their installed Creatures 2 (bring-your-own-data: only this recipe is
part of the project, never the game's pixels).

The verb computer (Images/acmp.s16) holds 17 words in frames 1-68 (four
36 x 35 frames each, looped, with x=34..35 transparent). We add "stay"
(stand still, stay where you are) as four frames appended after the game's
88 frames (88-91):

- Start from frame 22 (the second frame of "yes", where the pale-green
  outline figure stands straight and faces forward without nodding), shifted
  up 2 pixels so the soles of its feet sit at y=31 while y=34 stays a clean
  bottom margin like the other 17 words. The figure stays still across all
  four frames.
- Paint our own red marker on background pixels only: a small filled oval
  spot on the floor under the feet (x=8..24, y=30..33, centered at x=16,
  just wider than the feet) and a short downward tick above the head
  (x=14..18, y=2..4).
- Pulse the red brightness across the four frames using the exact (main, dim)
  RGB pairs from "stop" (frames 17-20): medium, bright, medium, dim.

    python3 art/verb_computer_stay.py "/path/to/Creatures 2/Images/acmp.s16" [OUT_DIR]

writes stay-frames.png (the four frames at 5x) and stay-in-row.png (all 17
existing words plus stay at 3x) into OUT_DIR (the current folder if none).
The engine's port is src/openc2e/madeart/verb_computer_stay.cpp, which keeps
these numbers.
"""
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import s16  # noqa: E402

BASE_FRAME = 22  # "yes" frame 2: standing straight, head upright
SHIFT_UP = 2     # move figure up 2 px (soles y=33 -> y=31, y=34 stays margin)
SCREEN_W = 34    # visible dark-green screen width (x=34..35 are transparent)
BG = (24, 64, 40, 255)

# Exact (main, dim) red pairs per frame from "stop" (acmp.s16 frames 17-20):
# medium, bright, medium, dim (all exact RGB565 colors).
PULSE_REDS = (
    ((168, 48, 40, 255), (144, 24, 32, 255)),
    ((208, 40, 24, 255), (168, 48, 40, 255)),
    ((168, 48, 40, 255), (144, 24, 32, 255)),
    ((144, 24, 32, 255), (104, 24, 32, 255)),
)

# Explicit pixel coordinates for the red marker (centered on figure x=16).
# Every coordinate lies on background pixels of the shifted base frame, so
# the green figure's feet stand cleanly in front of the floor spot.
SPOT_MAIN = (
    [(x, 31) for x in range(15, 18)] +  # between the soles
    [(x, 32) for x in range(9, 24)] +   # full width under the soles
    [(x, 33) for x in range(11, 22)]    # curved front edge
)
SPOT_DIM = (
    [(x, 30) for x in range(15, 18)] +  # shaded back edge between heels
    [(8, 31), (24, 31), (8, 32), (24, 32), (10, 33), (22, 33)]  # rounded ends
)
TICK_MAIN = (
    [(15, 2), (16, 2), (17, 2), (15, 3), (16, 3), (17, 3), (16, 4)]
)
TICK_DIM = (
    [(14, 2), (18, 2)]
)

MAIN_PIXELS = SPOT_MAIN + TICK_MAIN
DIM_PIXELS = SPOT_DIM + TICK_DIM

EXISTING_WORDS = (
    "rest", "look", "push", "pull", "stop", "yes", "no", "come", "run",
    "get", "drop", "what", "left", "right", "eat", "hit", "why",
)

DEFAULT_OUT_DIR = "."


def _shifted_base(frame):
    """Copy the 36 x 35 base frame shifted up by SHIFT_UP pixels."""
    src = frame.convert("RGBA")
    w, h = src.size
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    # Fill visible screen area at the bottom with screen green; keep x=34..35 clear.
    out.paste(Image.new("RGBA", (SCREEN_W, h), BG), (0, 0))
    out.paste(src.crop((0, SHIFT_UP, w, h)), (0, 0))
    return out


def frames(acmp_frames):
    """Return 4 RGBA PIL images (36 x 35) for the verb computer's "stay" word."""
    base = _shifted_base(acmp_frames[BASE_FRAME])
    out = []
    for main_color, dim_color in PULSE_REDS:
        im = base.copy()
        px = im.load()
        for x, y in DIM_PIXELS:
            px[x, y] = dim_color
        for x, y in MAIN_PIXELS:
            px[x, y] = main_color
        out.append(im)
    return out


def _save_previews(acmp_frames, stay_frames, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    w, h = stay_frames[0].size

    # 1. stay-frames.png: the four "stay" frames at 5x, side by side.
    scale, pad = 5, 6
    fw, fh = w * scale, h * scale
    strip = Image.new("RGBA", (pad + 4 * (fw + pad), fh + 2 * pad), (28, 28, 28, 255))
    for i, im in enumerate(stay_frames):
        strip.alpha_composite(im.resize((fw, fh), Image.NEAREST), (pad + i * (fw + pad), pad))
    strip_path = os.path.join(out_dir, "stay-frames.png")
    strip.save(strip_path)

    # 2. stay-in-row.png: all 17 existing words plus "stay" at 3x, labeled (2 x 9).
    scale, gap, pad = 3, 3, 10
    fw, fh = w * scale, h * scale
    label_w, col_gap = 52, 20
    col_w = label_w + 4 * fw + 3 * gap
    rows = 9
    sheet = Image.new(
        "RGBA",
        (2 * pad + 2 * col_w + col_gap, 2 * pad + rows * fh + (rows - 1) * pad),
        (28, 28, 28, 255),
    )
    draw = ImageDraw.Draw(sheet)

    entries = [
        (name, [acmp_frames[1 + idx * 4 + k].convert("RGBA") for k in range(4)])
        for idx, name in enumerate(EXISTING_WORDS)
    ]
    entries.append(("stay", stay_frames))

    for i, (name, word_frames) in enumerate(entries):
        col, row = divmod(i, rows)
        x0 = pad + col * (col_w + col_gap)
        y0 = pad + row * (fh + pad)
        text_color = (255, 190, 175, 255) if name == "stay" else (215, 215, 215, 255)
        draw.text((x0 + 4, y0 + fh // 2 - 5), name, fill=text_color)
        for k, im in enumerate(word_frames):
            sheet.alpha_composite(
                im.resize((fw, fh), Image.NEAREST),
                (x0 + label_w + k * (fw + gap), y0),
            )

    sheet_path = os.path.join(out_dir, "stay-in-row.png")
    sheet.save(sheet_path)
    return strip_path, sheet_path


def main():
    if len(sys.argv) < 2:
        raise SystemExit(f"usage: {sys.argv[0]} ACMP_S16 [OUT_DIR]")
    acmp_path = sys.argv[1]
    out_dir = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_OUT_DIR
    acmp_frames = s16.read(acmp_path)
    stay_frames = frames(acmp_frames)
    strip_path, sheet_path = _save_previews(acmp_frames, stay_frames, out_dir)
    print(f"wrote {strip_path}")
    print(f"wrote {sheet_path}")


if __name__ == "__main__":
    main()
