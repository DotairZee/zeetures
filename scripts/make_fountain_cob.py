#!/usr/bin/env python3
"""Writes art/sprites/objects/Water fountain.cob: a Creatures 2 COB that adds
the game's own water fountain (2 7 1) from the Agent Injector (owner,
2026-12-13).

The fountain's scripts are already in every Creatures 2 world, so the COB only
makes the object, as the game's own respawn does. It carries no picture: the
injector draws the game's own fountain sprite (CobManager::getPicture). Run
from the repository's top folder after changing anything here.
"""
import struct

NAME = "Water fountain"
DESCRIPTION = ("A water fountain, like Albia's own. Creatures drink from it "
               "when they are thirsty.")
# by the incubator, where C2's objects without a place of their own go; the
# Agent Injector then puts it into the hand. As the game's own (2 7 1: sprite
# foun, plane 100, creatures may activate it or drink from it, bhvr 1 67),
# but the hand may move it (attr 198, not the game's fixed 196)
INSTALL = ("inst,new: simp foun 8 0 100 0,setv cls2 2 7 1,setv attr 198,"
           "bhvr 1 67,rndv var0 4900 5000,mvto var0 700,setv grav 1,endm")


def cstr(s):
    return s.encode("latin-1") + b"\0"


def agent_block():
    body = struct.pack("<HIIBBH", 0xFFFF, 0, 60, 0, 0, 0) + b"\0" * 12
    body += cstr(NAME) + cstr(DESCRIPTION) + cstr(INSTALL) + cstr("")
    body += struct.pack("<H", 0)  # event scripts: the world has them
    body += struct.pack("<H", 0)  # dependencies: the game's own dooz.s16
    body += struct.pack("<HH", 0, 0)  # no thumbnail
    return b"agnt" + struct.pack("<I", len(body)) + body


with open("art/sprites/objects/Water fountain.cob", "wb") as f:
    f.write(b"cob2" + agent_block())
print("wrote art/sprites/objects/Water fountain.cob")
