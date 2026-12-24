#!/usr/bin/env python3
"""Writes art/sprites/objects/Doozer.cob: a Creatures 2 COB that adds one of
the game's own doozers (2 20 2) from the Agent Injector (owner, 2026-12-12).

The doozer's scripts are already in every Creatures 2 world, so the COB only
makes the object, as the game's own respawn does. It carries no picture: the
injector draws the game's own doozer sprite (CobManager::getPicture). Run
from the repository's top folder after changing anything here.
"""
import struct

NAME = "Doozer"
DESCRIPTION = ("A doozer, the little critter that hops about Albia. Push it, "
               "or let a creature play with it, and it says the name of a thing "
               "three times: the young learn words from it.")
# by the incubator, where C2's objects without a place of their own go; the
# Agent Injector then puts it into the hand
INSTALL = ("inst,new: simp dooz 18 0 1000 0,setv cls2 2 20 2,setv attr 198,"
           "bhvr 1 9,setv rest 50,rndv var0 4900 5000,mvto var0 735,"
           "setv grav 1,tick 4,endm")


def cstr(s):
    return s.encode("latin-1") + b"\0"


def agent_block():
    body = struct.pack("<HIIBBH", 0xFFFF, 0, 60, 0, 0, 0) + b"\0" * 12
    body += cstr(NAME) + cstr(DESCRIPTION) + cstr(INSTALL) + cstr("")
    body += struct.pack("<H", 0)  # event scripts: the world has them
    body += struct.pack("<H", 0)  # dependencies: the game's own dooz.s16
    body += struct.pack("<HH", 0, 0)  # no thumbnail
    return b"agnt" + struct.pack("<I", len(body)) + body


with open("art/sprites/objects/Doozer.cob", "wb") as f:
    f.write(b"cob2" + agent_block())
print("wrote art/sprites/objects/Doozer.cob")
