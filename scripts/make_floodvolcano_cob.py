#!/usr/bin/env python3
"""Writes art/sprites/objects/Flood Volcano.cob: Zeetures's own Flood Volcano
for the Agent Injector (owner, 2026-12-16: "include our version of this,
while giving credit to the original creator(s)").

It is after Jay Dino's Flood Volcano v2.0 (a C2 COB, 2 3 21000-21002), which
fills the volcano's floor with warm sea water. Nothing of that COB is used:
this one only makes a keeper (2 3 277), and everything the flood is (the
water, the waves, the rooms, the two airlocks and the rest) is in
additions/volcano-waterlocks.cos, made from the player's own game and
Zeetures's own art at each load while the keeper is in the world. Removing
it (the injector's "Remove from world") takes the keeper away, and the
addition then puts the volcano back as it was, its rooms' own settings
included. Zeetures swaps Jay Dino's COB for this one wherever it finds it
(additions/replaced-cobs.txt).

The picture is drawn here (no game art). Run from the repository's top
folder after changing anything here.
"""
import math
import struct

NAME = "Flood Volcano"
DESCRIPTION = (
    "Floods the volcano's floor with warm sea water, a home for your "
    "water-loving creatures, with an airlock at each hatch so the rooms "
    "beside it stay dry. The lava's heat and radiation are calmed while it "
    "is under water. Remove it and the volcano drains and is as it was. "
    "After Jay Dino's Flood Volcano v2.0.")
# the keeper: an unseen object the addition watches for, in the middle of
# the volcano (creatures cannot see it: attr 16), so the Agent Injector
# shows the volcano when it is added
INSTALL = ("inst,enum 2 3 277,kill targ,next,"
           "new: simp blnk 1 0 0 0,setv cls2 2 3 277,setv attr 16,"
           "bhvr 0 0,mvto 7440 2080,endm")
REMOVE = "inst,enum 2 3 277,kill targ,next,endm"


def picture(w=64, h=56):
    """A volcano under water: rock, a lava glow, a wavy surface, stippled
    water; black is see-through. Returns RGB565 little-endian bytes."""
    px = [[(0, 0, 0)] * w for _ in range(h)]
    surface = 16
    for y in range(h):
        for x in range(w):
            # the cone: a trapezium, its crater at the top
            half = 6 + (y - 6) * 0.62
            inside = y >= 6 and abs(x - w / 2) <= half
            crater = y < 12 and abs(x - w / 2) < 5 - (y - 6) * 0.3
            c = (0, 0, 0)
            if inside and not crater:
                shade = 70 + int(25 * math.sin(x * 0.7 + y * 0.4))
                c = (shade, shade // 2 + 10, shade // 3 + 6)
                # the lava's glow along the floor and up its middle
                glow = max(0.0, 1 - abs(x - w / 2) / 9) * max(0.0, (y - 30) / 26)
                if glow > 0:
                    c = (min(255, c[0] + int(200 * glow)), min(255, c[1] + int(90 * glow)), c[2])
            elif y >= surface:
                c = (8, 20, 34)  # the volcano's dark inside, behind the water
            wave = surface + 1.6 * math.sin(x * 0.45)
            if y >= wave:
                # water: a stipple of sea colours over what is behind
                if (x + y) % 2 == 0:
                    c = (16, 44 + (x * 7 + y * 3) % 9, 48 + (x * 5 + y) % 9)
                if abs(y - wave) < 1.5:
                    c = (118, 140, 222)
            elif y >= wave - 1.5 and c == (0, 0, 0):
                c = (86, 104, 196)
            if c != (0, 0, 0) and c[0] < 8 and c[1] < 4 and c[2] < 8:
                c = (8, 8, 8)  # (pure black is see-through)
            px[y][x] = c
    out = bytearray()
    for row in px:
        for r, g, b in row:
            v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            out += struct.pack("<H", v)
    return w, h, bytes(out)


def cstr(s):
    return s.encode("latin-1") + b"\0"


def agent_block():
    body = struct.pack("<HIIBBH", 0xFFFF, 0, 60, 0, 0, 0) + b"\0" * 12
    body += cstr(NAME) + cstr(DESCRIPTION) + cstr(INSTALL) + cstr(REMOVE)
    body += struct.pack("<H", 0)  # event scripts: the addition has them
    body += struct.pack("<H", 0)  # dependencies: none
    w, h, data = picture()
    body += struct.pack("<HH", w, h) + data
    return b"agnt" + struct.pack("<I", len(body)) + body


with open("art/sprites/objects/Flood Volcano.cob", "wb") as f:
    f.write(b"cob2" + agent_block())
print("wrote art/sprites/objects/Flood Volcano.cob")
