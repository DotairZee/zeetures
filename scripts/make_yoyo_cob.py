#!/usr/bin/env python3
"""Writes art/sprites/objects/Yo-yo.cob: Zeetures's own yo-yo for the Agent
Injector (owner, 2026-12-29; see additions/yoyo.cos, which has its scripts,
and src/openc2e/Yoyo.h). It carries no picture: the injector draws the yo-yo's
own first one. Run from the repository's top folder after changing anything
here.
"""
import struct

NAME = "Yo-yo"
DESCRIPTION = (
    "A yo-yo on a string. Click on nothing to let the string all the way out, "
    "and again to wind it in. Let out, it swings, and stops on anything that "
    "would stop a dropped object, so it finds floors and walls you cannot "
    "see: the string goes slack where something holds it up. Wound in, it "
    "goes where the hand goes. Right-click to let go of the yo-yo. Creatures "
    "like to play with it, too.")
# (it comes to the hand, like the Doozer: attr 2; attr 1, creatures carry it)
INSTALL = ("inst,new: simp zyoy 8 0 1000 0,setv cls2 2 13 460,setv attr 199,"
           "bhvr 1 33,setv accg 4,setv rest 60,setv aero 3,rndv var0 4990 5060,mvto var0 735,"
           "setv grav 1,endm")
REMOVE = "inst,enum 2 13 460,kill targ,next,endm"


def cstr(s):
    return s.encode("latin-1") + b"\0"


def agent_block():
    body = struct.pack("<HIIBBH", 0xFFFF, 0, 60, 0, 0, 0) + b"\0" * 12
    body += cstr(NAME) + cstr(DESCRIPTION) + cstr(INSTALL) + cstr(REMOVE)
    body += struct.pack("<H", 0)  # event scripts: the addition has them
    body += struct.pack("<H", 0)  # dependencies: zyoy is Zeetures's art
    body += struct.pack("<HH", 0, 0)  # no thumbnail: the yo-yo's own picture
    return b"agnt" + struct.pack("<I", len(body)) + body


with open("art/sprites/objects/Yo-yo.cob", "wb") as f:
    f.write(b"cob2" + agent_block())
print("wrote art/sprites/objects/Yo-yo.cob")
