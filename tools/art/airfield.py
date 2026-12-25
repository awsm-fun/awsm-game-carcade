"""Gladeport as you see it, built around the pieces the game collides with. Plain shapes
for now.

As in pier.py: whatever can be hit has the size of its piece, and anything more is out
of reach.
"""

import math

import gladeport
from bundle import Mesh
from gladeport import ARM, BOG, EAST, HANGAR, NORTH, RUNWAY, SOUTH, TOWER, WEST
from kit import Art, beam, lathe, shade, tube
from pier import DARK, STEEL, WHITE

ASPHALT, EARTH, MUD = (0.17, 0.18, 0.18), (0.24, 0.22, 0.11), (0.060, 0.050, 0.025)
SKIN, RED, RUST = (0.66, 0.68, 0.70), (0.52, 0.075, 0.045), (0.30, 0.15, 0.08)
YELLOW, CREAM = (0.86, 0.55, 0.04), (0.60, 0.56, 0.45)
SINKS = -3.2  # where the mud is: water() in app/src/game/view.c
SOCKS = ((33.0, 0.0, -30.0), (-30.0, 0.0, 15.0), (HANGAR[1] - 1.0, HANGAR[3], HANGAR[2] + 1.0))  # as in view.c
POLE = 5.0

LOOKS = {
    "ground": ASPHALT, "causeway": ASPHALT, "edge": shade(EARTH, 0.7), "kerb": WHITE, "lip": shade(ASPHALT, 1.5), "bank": EARTH, "hill": EARTH, "mound": EARTH,
    "body_roof": SKIN, "body_wall": SKIN, "wing": SKIN, "wing_foot": shade(SKIN, 0.7), "fin": RED, "engine": DARK,
    "hangar_roof": RUST, "hangar_bank": RUST, "hangar_wall": RUST, "gangway": STEEL, "gangway_foot": STEEL, "terminal": CREAM, "terminal_roof": shade(CREAM, 0.7),
    "ramp": shade(ASPHALT, 1.7), "post": STEEL, "tower": CREAM, "tank": WHITE, "pad": shade(ASPHALT, 1.7),
}


def stripes(art, x0, x1, z0, z1, y=0.0):
    """Yellow and black beside an edge, on the ground: here it goes down."""
    along = x1 - x0 > z1 - z0
    count = max(round(max(x1 - x0, z1 - z0) / 1.5), 1)
    for i in range(count):
        a, b = i / count, (i + 1) / count
        box = (x0 + (x1 - x0) * a, x0 + (x1 - x0) * b, z0, z1) if along else (x0, x1, z0 + (z1 - z0) * a, z0 + (z1 - z0) * b)
        half = ((box[1] - box[0]) / 2, 0.006, (box[3] - box[2]) / 2)
        art.put("plain", beam(half, 0, YELLOW if i % 2 == 0 else DARK, faces="Y"), ((box[0] + box[1]) / 2, y + 0.012, (box[2] + box[3]) / 2))


def paint(art):
    """The runway's marks, and the edges one falls over."""
    middle = sum(RUNWAY) / 2
    for i in range(-9, 10):
        if abs(i * 8) > 18 and abs(i * 8) < 70:
            art.put("plain", beam((2.4, 0.005, 0.35), 0, WHITE, faces="Y"), (i * 8, 0.012, middle))
    for z in RUNWAY:
        for x0, x1 in ((WEST + 8, ARM[0] - 2), (ARM[1] + 2, EAST - 8)):
            art.put("plain", beam(((x1 - x0) / 2, 0.005, 0.2), 0, WHITE, faces="Y"), ((x0 + x1) / 2, 0.012, z))
    x0, x1, z0, z1 = BOG
    cuts = [x0, *sum(gladeport.CAUSEWAYS, ()), x1]
    for a, b in zip(cuts[::2], cuts[1::2]):
        stripes(art, a, b, z0 - 1.9, z0 - 0.6)
        stripes(art, a, b, z1 + 0.6, z1 + 1.9)
    for side, x in enumerate(cuts[1:-1], 1):
        out = 1 if side % 2 else -1
        stripes(art, *sorted((x + out * 0.4, x + out * 1.6)), z0 + 3, z1 - 3)


def wedge(half, color):
    x, y, z = half
    mesh = Mesh()
    mesh.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], shade(color, 0.7))
    mesh.face([(-x, -y, -z), (-x, y, z), (x, y, z), (x, -y, -z)], color)
    for s in (-1, 1):
        side = [(s * x, -y, z), (s * x, -y, -z), (s * x, y, z)]
        mesh.face(side if s > 0 else side[::-1], shade(color, 0.8))
    return mesh


def build():
    art = Art(9)
    for piece in gladeport.build().pieces:
        if piece.tag == "sky":
            continue
        color = LOOKS[piece.tag]
        if piece.shape == "WEDGE":
            art.put("plain", wedge(piece.half, color), frame=piece)
        elif piece.shape == "CYLINDER":
            r, y, _ = piece.half
            art.put("plain", lathe([(0, -y), (r, -y), (r, y), (0, y)][::-1], color, 24), frame=piece)
        else:
            art.put("plain", beam(piece.half, 0.04, color), frame=piece)
    paint(art)
    # The cab on the tower, out of reach.
    x, z, r, high = TOWER
    art.put("plain", lathe([(0, 0), (r, 0), (r + 2.2, 1.0), (r + 2.6, 3.6), (0, 4.4)][::-1], shade(CREAM, 0.8), 12), (x, high, z))
    art.put("plain", tube([(x, high + 4, z), (x, high + 9, z)], 0.12, DARK, 6))
    for x, y, z in SOCKS:
        art.put("plain", tube([(x, y, z), (x, y + POLE, z)], 0.07, WHITE, 6))
    x0, x1, z0, z1 = -300, 300, -300, 300
    art.put("plain", beam(((x1 - x0) / 2, 0.01, (z1 - z0) / 2), 0, MUD, faces="Y"), (0, SINKS, 0))
    return art


def sock():
    """A windsock along +Z, from the top of its pole."""
    mesh = Mesh()
    for i in range(5):
        a, b = 0.42 - 0.05 * i, 0.42 - 0.05 * (i + 1)
        mesh.add(tube([(0, 0, i * 0.62), (0, 0, (i + 1) * 0.62)], (a + b) / 2, RED if i % 2 == 0 else WHITE, 10))
    return mesh
