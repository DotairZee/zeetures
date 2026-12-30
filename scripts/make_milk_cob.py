#!/usr/bin/env python3
"""Writes art/sprites/objects/Baby's Milk.cob: Zeetures's own Baby's Milk
vendor for the Agent Injector (owner, 2026-12-19: "I would like to include
the milk vendor, but I want to redo the sprites for it, because I do not like
them or think that they fit well graphically in the game").

It is after Lis Morris's "Baby's Milk vendor" (milk.cob, 1999, from her Kai
Norns pack, 2 8 53200 and its bottles 2 6 53200), which feeds Kai babies.
Nothing of that COB is used: this one only makes the vendor (2 8 480, sprite
zmkv, art/milk_vendor.py), and the vendor's and bottles' scripts are in
additions/milk-vendor.cos, run at every load. Zeetures swaps Lis Morris's
COB for this one wherever it finds it (additions/replaced-cobs.txt).

It stands beside the incubator, on the incubator cave's own floor (y 866)
between the medicine cabinet and the incubator (owner, 2026-12-19: design
G, narrow enough for the 58 px there; "have the base sit 3 pixels lower into
the ground"). Its pictures keep the floor on their last row, as every
design's do, so the place sets it 3 px into the soil: MVTO to y 777 (a 92 px
frame), at rest (GRAV 0), so physics does not lift it back onto the floor
line. Carried off and let go by the hand, it falls to the floor and settles
the same 3 px into it wherever it lands (SinksInto, PointerAgent.cpp). A vendor placed in the arcade's westmost arch by the
first build (4296, 1086) is moved here by additions/milk-vendor.cos.
"Into the hand" takes it to the hand instead. Once it stands somewhere, or the
hand has let go of it, additions/milk-vendor.cos fixes it there (owner,
2026-12-30).

It carries no picture: the injector draws the vendor's own first picture
(CobManager::getPicture). Run from the repository's top folder after changing
anything here.
"""
import struct

NAME = "Baby's Milk"
DESCRIPTION = (
    "A nursery machine that gives out bottles of milk, for babies. Press it, "
    "or let a baby press it, and it drops a bottle to drink from five times. "
    "Milk fills a baby up at once, eases loneliness and fear a little, and "
    "for a while helps keep illness away. Kai babies, who cannot eat solid "
    "food until they are children, live on it: a hungry one standing beside "
    "it is given a bottle. Children and grown creatures "
    "do not want it. After Lis Morris's Baby's Milk vendor, with pictures of "
    "our own.")
# the vendor: beside the incubator (the frame at x 4938-4998, the machine
# itself 4946-4992, its lever out to 4996; the cabinet ends at 4944 and the
# incubator's tube starts at 5000), its feet 3 px into the soil (frame
# bottom 869, the floor 866), resting (grav 0); the hand may carry it (attr
# 198: physics, collisions, activateable, carried by the hand), creatures
# may press it (bhvr 1 1), and the hand's click presses it too
INSTALL = ("inst,new: simp zmkv 10 0 200 0,setv cls2 2 8 480,setv attr 198,"
           "bhvr 1 1,setv accg 3,mvto 4938 777,setv grav 0,tick 30,endm")
REMOVE = "inst,enum 2 8 480,kill targ,next,enum 2 6 480,kill targ,next,endm"


def cstr(s):
    return s.encode("latin-1") + b"\0"


def agent_block():
    body = struct.pack("<HIIBBH", 0xFFFF, 0, 60, 0, 0, 0) + b"\0" * 12
    body += cstr(NAME) + cstr(DESCRIPTION) + cstr(INSTALL) + cstr(REMOVE)
    body += struct.pack("<H", 0)  # event scripts: the addition has them
    body += struct.pack("<H", 0)  # dependencies: zmkv and zmkb are Zeetures's art
    body += struct.pack("<HH", 0, 0)  # no thumbnail: the vendor's own picture
    return b"agnt" + struct.pack("<I", len(body)) + body


with open("art/sprites/objects/Baby's Milk.cob", "wb") as f:
    f.write(b"cob2" + agent_block())
print("wrote art/sprites/objects/Baby's Milk.cob")
