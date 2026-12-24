"""The Drydock as you see it, built around the pieces the game collides with.

As in pier.py: whatever can be hit has the size of its piece, and anything more is out
of reach.
"""

import math

import drydock
from bundle import Mesh
from drydock import DEEP, DOCK, EAST, LOW, NORTH, SOUTH, WEST
from kit import Art, beam, lathe, shade, tube
from layout import quat
from pier import DARK, STEEL, WHITE

CONCRETE, HULL, DECKS, YELLOW = (0.62, 0.63, 0.62), (0.30, 0.055, 0.040), (0.20, 0.29, 0.27), (0.86, 0.55, 0.04)
STACKS = ((0.36, 0.13, 0.09), (0.13, 0.23, 0.32), (0.42, 0.38, 0.30), (0.17, 0.28, 0.23), (0.45, 0.27, 0.12))
RAIL_Z = 58.0  # the crane's bridge reaches from one rail to the other
BEAM = 27.0  # as CRANE_BEAM in app/src/game/view.c
CABLE = 12.0  # m, as long as its mesh is
MARK = 4.0  # half as wide as a mark, CRANE_WIDE

LOOKS = {
    "quay": CONCRETE, "low_road": CONCRETE, "low_ramp": CONCRETE, "dock_floor": shade(CONCRETE, 0.6), "bank": CONCRETE, "edge": shade(CONCRETE, 0.8),
    "kerb": WHITE, "hull": HULL, "hold": HULL, "bulwark": WHITE, "tower": WHITE, "kicker": DECKS,
}


def stripes(art, x0, x1, z0, z1, y, out):
    """Yellow and black beside an edge, on the ground: here it goes down."""
    along = x1 - x0 > z1 - z0
    count = round(max(x1 - x0, z1 - z0) / 1.5)
    for i in range(count):
        color = YELLOW if i % 2 == 0 else DARK
        a, b = i / count, (i + 1) / count
        if along:
            box = (x0 + (x1 - x0) * a, x0 + (x1 - x0) * b, z0, z1)
        else:
            box = (x0, x1, z0 + (z1 - z0) * a, z0 + (z1 - z0) * b)
        half = ((box[1] - box[0]) / 2, 0.006, (box[3] - box[2]) / 2)
        art.put("plain", beam(half, 0, color, faces="Y"), ((box[0] + box[1]) / 2, y + 0.006, (box[2] + box[3]) / 2))


def edges(art):
    x0, x1, z0, z1 = DOCK
    ledge = drydock.LEDGE
    stripes(art, x0, x1, z0 - 1.6, z0 - 0.3, 0, -1)
    stripes(art, x0, x1, z1 + 0.3, z1 + 1.6, 0, 1)
    for x in ((x0 - 2.0, x0 - 0.7), (x1 + 0.7, x1 + 2.0)):
        stripes(art, *x, z0 + ledge, z1 - ledge, 0, 0)
    for z in ((z0 + ledge - 1.8, z0 + ledge - 0.5), (z1 - ledge + 0.5, z1 - ledge + 1.8)):
        stripes(art, x0 + 20, x1 - 20, *z, LOW, 0)


def build():
    art = Art(5)
    for i, piece in enumerate(drydock.build().pieces):
        if piece.tag == "sky":
            continue
        color = LOOKS.get(piece.tag, STACKS[i % len(STACKS)])
        if piece.shape == "WEDGE":
            x, y, z = piece.half
            mesh = Mesh()
            mesh.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], shade(color, 0.7))
            mesh.face([(-x, -y, -z), (-x, y, z), (x, y, z), (x, -y, -z)], color)
            for s in (-1, 1):
                side = [(s * x, -y, z), (s * x, -y, -z), (s * x, y, z)]
                mesh.face(side if s > 0 else side[::-1], shade(color, 0.8))
            art.put("plain", mesh, frame=piece)
        else:
            art.put("plain", beam(piece.half, 0.04, color), frame=piece)
    edges(art)
    return art


# ── The crane: its bridge runs along the dock, the trolley across it ───────


def bridge():
    art = Art(6)
    for x in (-2.2, 2.2):
        art.put("paint", beam((0.45, 0.9, RAIL_Z + 4), 0.05, YELLOW), (x, BEAM + 1.6, 1))
    for z, y in ((SOUTH - 1, 9), (NORTH + 1, 9)):  # its legs stand on the walls
        for x in (-5, 5):
            art.put("paint", beam((0.5, (BEAM + 0.7 - y) / 2, 0.5), 0.05, YELLOW), (x, (BEAM + 0.7 + y) / 2, z))
        art.put("paint", beam((6.2, 0.5, 0.6), 0.05, YELLOW), (0, y + 0.5, z))
        art.put("paint", beam((6.2, 0.6, 0.5), 0.05, YELLOW), (0, BEAM + 0.6, z))
    return art


def trolley():
    art = Art(7)
    art.put("paint", beam((3.0, 0.5, 1.7), 0.06, shade(YELLOW, 0.8)), (0, 0.5, 0))
    return art


def cables():
    """Four of them along +Z, which the game stretches."""
    mesh = Mesh()
    for x in (-0.9, 0.9):
        for y in (-0.9, 0.9):
            mesh.add(tube([(x, y, 0), (x, y, CABLE)], 0.05, (0.10, 0.10, 0.11), 6))
    return mesh


def magnet():
    art, r = Art(8), 1.4  # as PLATE in crane.c
    art.put("paint", lathe([(0, 0), (r, 0), (r, 0.30), (r - 0.25, 0.5), (0, 0.5)][::-1], DARK, 28))
    art.put("paint", lathe([(r + 0.02, 0.05), (r + 0.02, 0.24)], YELLOW, 28))
    art.put("paint", beam((1.1, 0.18, 1.1), 0.04, YELLOW), (0, 0.75, 0))
    return art


def mark():
    """Where it comes down: a square of corners and a ring, painted with light."""
    mesh, far = Mesh(), MARK
    ring = [(2.3 * math.sin(math.radians(a)), 2.3 * math.cos(math.radians(a))) for a in range(0, 361, 10)]
    inner = [(x * 0.84, z * 0.84) for x, z in ring]
    color, y = (1.0, 0.16, 0.03), 0.03
    for i in range(36):
        mesh.face([(*ring[i][:1], y, ring[i][1]), (ring[i + 1][0], y, ring[i + 1][1]), (inner[i + 1][0], y, inner[i + 1][1]), (inner[i][0], y, inner[i][1])], color)
    for sx in (-1, 1):
        for sz in (-1, 1):
            for w, d in ((1.3, 0.2), (0.2, 1.3)):
                mesh.add(beam((w, 0.004, d), 0, color, faces="Y"), (sx * (far - w), y, sz * (far - d)))
    return mesh
