#!/usr/bin/env python3
"""The Bag of Holding's toolbar picture, an open sack with a night sky inside:
drawn here, written to data/toolbar/bag.png and built into the program
(CMakeLists.txt). 22 x 21, as the game's own toolbar pictures, and drawn as
they are (see toolbar_medal.py).

    python3 toolbar_bag.py ../data/toolbar/bag.png
"""
import sys

from PIL import Image

INKS = {
    'K': (0, 0, 0), 'W': (255, 255, 255), 'Y': (255, 255, 0), 'y': (128, 128, 0),
    'M': (255, 0, 255), 'm': (128, 0, 128), 'B': (0, 0, 255), 'b': (0, 0, 128),
    'C': (0, 255, 255),
}  # ('.' is clear)
SACK = """
.......W..............
...C..WWW....Y....C...
.......W..............
.....KKKKKKKKKKKK.....
...KKbbbBbbbbbWbbKK...
..KMbbWbbbBBBbbbbbmK..
..KMbbbbBBCCCBBbWbmK..
..KMMbbWbBBCBBbbbmmK..
...KMMbbbbbbbbWbmmK...
....KKMMMmMmmmmmKK....
.....KYYYYyYyYyyK.....
....KMMMMMmMmMmmmK....
...KMWMMMMMmMmMmmmK...
..KMWMMMMMmMmMmmmmmK..
..KMMMMMMMMmMmMmmmmK..
..KMMMMMMMmMmMmmmmmK..
..KMMMMMMMMmMmMmmmmK..
..KMMMMMMmMmMmmmmmmK..
...KMMMMMMmMmMmmmmK...
....KKmMmMmmmmmmKK....
......KKKKKKKKKK......
""".split()

image = Image.new('RGBA', (22, 21))
for y, row in enumerate(SACK):
    for x, ink in enumerate(row):
        if ink != '.':
            image.putpixel((x, y), INKS[ink] + (255,))
image.save(sys.argv[1])
