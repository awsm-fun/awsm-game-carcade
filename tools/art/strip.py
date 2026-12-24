"""Neon Mile as you see it, built around the pieces the game collides with.

As in pier.py: whatever can be hit has the size of its piece, and anything more is out
of reach. `Strip.lamps` are the lights that the signs throw onto the street.
"""

import math
import random

import neon_mile
from bundle import Mesh, ball
from kit import Art, beam, lathe, mul, shade, text, tube, width
from layout import quat
from neon_mile import BRIDGE_Z, CANAL, CASINO, CHAPEL, EAST, EDGE_Z, FLOOR, MOTEL, PARK, POOL, RAILS, ROOF, SKYWAY_Y, SKYWAY_Z, STRIP, TOWER, WATER, WEST
from pier import (CORAL, CREAM, CYAN_GLOW, DARK, GOLD_GLOW, HOT, MUSTARD, NAVY, OLD_WOOD, PINK, PINK_GLOW, RED_GLOW, STEEL, TEAL, WARM, WHITE,
                  awning, bulbs, chevrons, concrete_box, palm, quad, ramp, top)

VIOLET_GLOW, GREEN_GLOW, ICE = (0.55, 0.22, 1.0), (0.20, 1.0, 0.45), (0.72, 0.88, 1.0)
CORAL_GLOW = (1.0, 0.34, 0.14)
DROP_GLOW = (0.62, 0.40, 0.08)  # paint that one sees by night
INSIDE = (0.29, 0.150, 0.060)  # a lit room, seen from outside
PLUM, ROSE, NIGHT = (0.24, 0.10, 0.24), (0.55, 0.22, 0.28), (0.045, 0.055, 0.10)
PAVING, KERB = (0.80, 0.78, 0.80), (0.86, 0.80, 0.66)
WALLS = (PLUM, ROSE, (0.16, 0.26, 0.34), (0.46, 0.34, 0.30), NAVY, (0.12, 0.30, 0.30), (0.50, 0.44, 0.40), (0.34, 0.16, 0.20))


def place(art, part, position, yaw=0.0):
    """Puts something built around the origin, looking along +Z, where it belongs."""
    for name, mesh in part.surfaces.items():
        art[name].add(mesh, position, quat(yaw))


def lit(w, h, color, r=None):
    """A window someone left the light on behind: brighter under the ceiling."""
    mesh = quad(w, h, color)
    mesh.colors = [shade(color, 1.05 if y > 0 else 0.22) for _, y, _ in mesh.positions]
    return mesh


def guest(art, position, yaw=0.0, size=1.0, frame=None):
    """Someone in a window, from the chest up, against the light."""
    mesh, s = Mesh(), size
    side = [(0.27, -0.42), (0.27, -0.16), (0.22, -0.07), (0.08, 0.0)]
    mesh.face([(x * s, y * s, 0) for x, y in side] + [(-x * s, y * s, 0) for x, y in side[::-1]], NIGHT)
    mesh.face([(-0.05 * s, -0.02 * s, 0), (0.05 * s, -0.02 * s, 0), (0.05 * s, 0.10 * s, 0), (-0.05 * s, 0.10 * s, 0)], NIGHT)
    mesh.face([(0.115 * s * math.cos(t * math.pi / 6), (0.19 + 0.145 * math.sin(t * math.pi / 6)) * s, 0) for t in range(12)], NIGHT)
    art.put("plain", mesh, position, quat(yaw), frame=frame)


def neon(art, points, color, radius=0.045, frame=None, sides=5):
    """A bent glass tube."""
    art.put("glow", tube(points, radius, color, sides, caps=False), frame=frame)


def circle(x, y, z, r, start=0, end=360, n=24):
    at = [math.radians(start + (end - start) * i / n) for i in range(n + 1)]
    return [(x + r * math.cos(a), y + r * math.sin(a), z) for a in at]


def dots(art, points, colors, size=0.06):
    for i, p in enumerate(points):
        art.put("glow", lathe([(0.0, -size), (size, 0.0), (0.0, size)], colors[i % len(colors)], 4), p)


def along(a, b, count):
    return [tuple(a[k] + (b[k] - a[k]) * (i + 0.5) / count for k in range(3)) for i in range(count)]


def sign(art, words, size, glow, position, board=NAVY, rim=None, spacing=1.08, yaw=0.0):
    """Letters of light on a dark board, with a tube around it. The board is thin."""
    part = Art(3)
    letters = text(words, size, 0.0, glow, spacing)
    w, h = width(letters) / 2 + size * 0.5, size * 0.72
    if board is not None:
        part.put("plain", beam((w, h, 0.07), 0.03, board))
    part.put("glow", letters, (0, 0, 0.14))
    if rim is not None:
        corners = [(-w + 0.1, -h + 0.1), (w - 0.1, -h + 0.1), (w - 0.1, h - 0.1), (-w + 0.1, h - 0.1), (-w + 0.1, -h + 0.1)]
        for (x0, y0), (x1, y1) in zip(corners, corners[1:]):
            neon(part, [(x0, y0, 0.12), (x1, y1, 0.12)], rim, 0.035)
    place(art, part, position, yaw)
    return w


def upright(art, words, size, glow, position, board=NAVY, rim=None, yaw=0.0):
    """The same, one letter over the other."""
    part, step = Art(4), size * 1.04
    high = step * len(words) / 2
    part.put("plain", beam((size * 0.62, high + size * 0.2, 0.10), 0.04, board))
    for i, letter in enumerate(words):
        if letter != " ":
            for turn in (0, 180):
                part.put("glow", text(letter, size, 0.0, glow), (0, high - step * (i + 0.5), 0.15 * (1 if turn == 0 else -1)), quat(turn))
    if rim is not None:
        for s in (-1, 1):
            neon(part, [(s * size * 0.62, -high - size * 0.2, 0), (s * size * 0.62, high + size * 0.2, 0)], rim, 0.05)
    place(art, part, position, yaw)


# ── The street ─────────────────────────────────────────────────────────────


def paved(x, z):
    """Where the ground is stone instead of asphalt."""
    if CANAL[0] - 3 < x < CANAL[1] + 3 and abs(z) > STRIP:
        return True
    if x > CANAL[1]:
        return CHAPEL[0] - 4 < x < CHAPEL[1] + 4 and CHAPEL[2] - 4 < z < CHAPEL[3] + 4
    if 13 < z < 24 or -18 < z < -13 and x > PARK[1] + 8:
        return True
    return POOL[0] - 6 < x and z > 37


def ground(art, piece):
    """Square by square: asphalt or slabs, no two quite alike."""
    x0, x1 = piece.position[0] - piece.half[0], piece.position[0] + piece.half[0]
    z0, z1 = piece.position[2] - piece.half[2], piece.position[2] + piece.half[2]
    y, size = piece.position[1] + piece.half[1], 2.0
    r = random.Random(int(x0 * 7 + z0))
    nx, nz = math.ceil((x1 - x0) / size - 1e-6), math.ceil((z1 - z0) / size - 1e-6)
    for i in range(nx):
        for k in range(nz):
            a, c = x0 + i * size, z0 + k * size
            b, d = min(a + size, x1), min(c + size, z1)
            stone = paved((a + b) / 2, (c + d) / 2)
            tone = r.uniform(0.86, 1.06) if stone else r.uniform(0.95, 1.03)
            color = shade(PAVING if stone else (1.0, 1.0, 1.0), tone * (0.8 if stone and r.random() < 0.08 else 1.0))
            art["concrete" if stone else "asphalt"].face([(a, y, d), (b, y, d), (b, y, c), (a, y, c)], color,
                                                         uvs=[(p, q) for p, q in ((a, d), (b, d), (b, c), (a, c))])


def flat(art, corners, color, y=0.012, surface="paint"):
    """Paint on the ground: corners (x, z), either way round."""
    area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(corners, corners[1:] + corners[:1]))
    mesh = Mesh()
    mesh.face([(x, y, z) for x, z in (corners if area < 0 else corners[::-1])], color)
    art.put(surface, mesh)


def strip_of(art, x0, x1, z0, z1, color, y=0.012, surface="paint"):
    flat(art, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], color, y, surface)


def quays(art, piece):
    """The walls of the canal, green where the water stands."""
    x, y, z = piece.half
    line = WATER - piece.position[1]
    for y1, y0, color in ((y - 0.35, line + 0.7, (0.55, 0.52, 0.55)), (line + 0.7, -y, (0.13, 0.17, 0.14))):
        art.put("concrete", beam((x, (y1 - y0) / 2, z), 0.0, color, step=4, faces="xX"), (0, (y1 + y0) / 2, 0), frame=piece)
    for s in (-1, 1):
        art.put("concrete", beam((0.14, 0.18, z), 0.03, KERB, step=4), (s * (x - 0.14), y - 0.18, 0), frame=piece)
        # As on the pier, yellow and black mean that it goes down here. One sees the far side.
        n = round(2 * z / 1.4)
        for i in range(n):
            a, b = -z + 2 * z * i / n, -z + 2 * z * (i + 1) / n
            mesh, lean, out = Mesh(), 0.55, s * (x + 0.015)
            face = [(out, y - 0.40, a), (out, y - 0.40, b), (out, y - 1.25, min(b + lean, z)), (out, y - 1.25, min(a + lean, z))]
            mesh.face(face if s < 0 else face[::-1], (DROP_GLOW, DARK)[i % 2])
            art.put(("glow", "plain")[i % 2], mesh, frame=piece)


def rails(art):
    """Two grooves in a bed of concrete slabs, and a line of light on both sides."""
    y = 0.006
    for i in range(int((EAST - WEST) / 3)):
        x = WEST + i * 3
        strip_of(art, x, x + 2.96, -RAILS, RAILS, shade((0.42, 0.40, 0.42), 0.9 + 0.1 * (i * 7 % 3)), y, "concrete")
    for s in (-1, 1):
        strip_of(art, WEST, EAST, s * 0.72 - 0.05, s * 0.72 + 0.05, (0.75, 0.76, 0.80), 0.014, "metal")
        strip_of(art, WEST, EAST, s * 0.72 - 0.13 * s - 0.03, s * 0.72 - 0.13 * s + 0.03, DARK, 0.013)
        n = round((EAST - WEST) / 1.5)
        for i in range(n):  # striped, so that nobody takes it for a lane
            x = WEST + i * 1.5
            strip_of(art, x, x + 1.5, s * (RAILS + 0.16) - 0.15, s * (RAILS + 0.16) + 0.15, (shade(MUSTARD, 0.9), DARK)[i % 2], 0.012)


def markings(art):
    pale = (0.62, 0.62, 0.60)
    r = random.Random(4)
    # Dashes between the lanes, a line where they end.
    for s in (-1, 1):
        for i in range(27):
            x = WEST + 3 + i * 6
            strip_of(art, x, x + 2.8, s * 6.9 - 0.09, s * 6.9 + 0.09, shade(pale, r.uniform(0.75, 1.0)))
        for x0, x1 in ((WEST, CANAL[0]), (CANAL[0], CANAL[1]), (CANAL[1], EAST)):
            strip_of(art, x0, x1, s * (STRIP - 0.6) - 0.07, s * (STRIP - 0.6) + 0.07, shade(MUSTARD, 0.8))
    # Crossings.
    for x in (-37, 8, 56):
        for i in range(-6, 7):
            if abs(i) > 1:
                strip_of(art, x, x + 3.6, i * 1.9 - 0.45, i * 1.9 + 0.45, shade(pale, r.uniform(0.8, 1.0)))
        for s in (-1, 1):
            art.put("paint", text("TRAM", 1.5, 0.0, shade(MUSTARD, 0.9)), (x + 1.8 + s * 5.0, 0.013, s * 4.1), lying(180 if s < 0 else 0))
    # Arrows to the jump over the canal, and hazard stripes where the quay is open.
    for z, x0, way in ((-37, 14, 1), (47, 78, -1)):
        for i in range(5):
            x = x0 + way * i * 3.2
            for s in (-1, 1):
                flat(art, [(x, z + s * 2.2), (x + way * 1.6, z), (x + way * 2.4, z), (x + way * 0.8, z + s * 2.2)], shade(CORAL, 0.9))
    for x, way in ((CANAL[0], -1), (CANAL[1], 1)):
        for z0, z1 in ((-EDGE_Z, -20), (24, BRIDGE_Z[0]), (BRIDGE_Z[1], EDGE_Z)):
            n = round((z1 - z0) / 1.4)
            for i in range(n):
                a, b = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
                flat(art, [(x + way * 0.3, a), (x + way * 0.3, b), (x + way * 2.1, min(b + 1.2, z1)), (x + way * 2.1, min(a + 1.2, z1))],
                     (DROP_GLOW, DARK)[i % 2], surface=("glow", "plain")[i % 2])
    # Places to park behind the diner, and in the alley.
    for x in range(-18, 10, 4):
        strip_of(art, x - 0.06, x + 0.06, -57.4, -51.5, shade(pale, 0.8))
    for x in range(-34, 10, 4):
        strip_of(art, x - 0.06, x + 0.06, 52.0, 57.4, shade(pale, 0.7))
    # Lids over what runs below.
    for x, z in ((-20, -5), (12, 4.6), (-52, 5), (60, -5), (-68, -14), (30, -8), (4, 47), (-8, -42)):
        art.put("metal", lathe([(0.48, 0.013), (0.44, 0.022), (0.0, 0.022)], (0.30, 0.30, 0.32), 20), (x, 0, z))
    for i in range(150):  # leaves and paper, stuck to the wet ground
        x, z = r.uniform(WEST + 1, EAST - 1), r.choice((r.uniform(12, 24), r.uniform(-24, -12), r.uniform(-56, 56)))
        if CANAL[0] - 1 < x < CANAL[1] + 1 or POOL[0] < x < POOL[1] and z > POOL[2] or abs(z) < 2.5:
            continue
        size, a = r.uniform(0.06, 0.17), r.uniform(0, 360)
        mesh = Mesh()
        mesh.face([(-size, 0.0, size * 0.7), (size, 0.0, size * 0.6), (size * 0.9, 0.0, -size * 0.7), (-size * 0.8, 0.0, -size * 0.6)],
                  r.choice(((0.34, 0.24, 0.10), (0.30, 0.13, 0.08), CREAM, (0.30, 0.30, 0.12), PINK)))
        art.put("plain", mesh, (x, 0.011, z), quat(a))


def lying(yaw):
    """Letters on the ground, read when one drives towards `yaw`."""
    return mul(quat(yaw), quat(0, 90))


def pointing(yaw):
    """Turns what lathe() makes so that its axis points towards `yaw`."""
    return mul(quat(yaw), quat(0, -90))


# ── The car park ───────────────────────────────────────────────────────────

BANDS = {0: CORAL, FLOOR: TEAL}


def park(art):
    x0, x1, z0, z1 = PARK
    r = random.Random(9)
    for y in (0, FLOOR):
        # Bays along the walls, tubes under the ceiling, some of them dead.
        for x in range(int(x0) + 4, int(x1) - 2, 3):
            for a, b in ((z0 + 0.6, z0 + 5.6),) + (((z1 - 5.6, z1 - 0.8),) if y else ()):
                strip_of(art, x - 0.05, x + 0.05, a, b, (0.66, 0.66, 0.62), y + 0.012)
        for x in (x0 + 6, (x0 + x1) / 2, x1 - 6):
            for z in range(int(z0) + 4, int(z1), 6):
                dead = r.random() < 0.12
                art.put("plain" if dead else "glow", beam((0.09, 0.04, 1.1), 0.01, (0.2, 0.2, 0.2) if dead else shade(ICE, 0.62)),
                        (x, y + FLOOR - 0.56, z))
    for y, words in ((0, "LEVEL 1"), (FLOOR, "LEVEL 2")):
        for x in (x0 + 11, x1 - 11):
            art.put("paint", text(words[-1], 1.5, 0.01, WHITE), (x, y + 1.9, z1 - 0.13))
    # On its corner, over the strip, readable from the far end of it.
    cx, cy, cz = x1 - 0.6, ROOF + 4.2, z1 - 0.5
    for x in (cx - 0.5, cx + 0.5):
        art.put("paint", tube([(x, ROOF, cz), (x, ROOF + 7.4, cz)], 0.10, STEEL, 6))
    for turn in (90, -90):
        sign(art, "PARK", 1.7, CYAN_GLOW, (cx + 0.12 * (1 if turn > 0 else -1), cy + 1.7, cz), NIGHT, CYAN_GLOW, yaw=turn)
        sign(art, "+ FLY", 1.7, PINK_GLOW, (cx + 0.12 * (1 if turn > 0 else -1), cy - 0.75, cz), NIGHT, PINK_GLOW, yaw=turn)
    # The front: a big P, and what one pays.
    sign(art, "ALL DAY 2 COINS", 0.75, GOLD_GLOW, (-46, ROOF - 0.30 - 0.6, z1 + 0.10), None)
    for i in range(5):  # lights that lead up the ramp on the roof
        for s in (-1, 1):
            art.put("glow", ball(0.12, PINK_GLOW if i % 2 else HOT, sides=6), (-46 + s * 4.7, ROOF + 0.08, z1 - 1 - i * 2.4))
    neon(art, [(-51.8, ROOF - 0.25, z1 + 0.06), (-40.2, ROOF - 0.25, z1 + 0.06)], PINK_GLOW)
    for y in (FLOOR, ROOF):
        neon(art, [(x0 - 0.0, y - 0.45, z1 + 0.05), (x1, y - 0.45, z1 + 0.05)], VIOLET_GLOW, 0.04)
        neon(art, [(x1 + 0.05, y - 0.45, z0 if y == ROOF else -36), (x1 + 0.05, y - 0.45, z1)], VIOLET_GLOW, 0.04)


def park_floor(art, piece):
    x, y, z = piece.half
    top(art, piece, "asphalt", (1.25, 1.2, 1.2), 2.5)
    art.put("plaster", beam((x, y, z), 0.04, (0.78, 0.76, 0.76), step=4, faces="xXyzZ"), frame=piece)


def park_column(art, piece):
    x, y, z = piece.half
    art.put("plaster", beam((x, y, z), 0.05, (0.85, 0.83, 0.82), step=2), frame=piece)
    base = piece.position[1] - y
    art.put("paint", beam((x + 0.006, 0.55, z + 0.006), 0.05, BANDS.get(round(base), CORAL)), (0, -y + 0.95, 0), frame=piece)


def slope(art, piece, arrows=CREAM):
    """A road on a slab that leads up."""
    x, y, z = piece.half
    top(art, piece, "asphalt", (1.2, 1.15, 1.15), 2.0)
    art.put("concrete", beam((x, y, z), 0.04, (0.78, 0.76, 0.76), step=4, faces="xXyzZ"), frame=piece)
    for s in (-1, 1):
        art.put("paint", beam((0.10, 0.006, z), 0.002, MUSTARD, step=4), (s * (x - 0.35), y + 0.006, 0), frame=piece)
    if arrows:
        chevrons(art, piece, arrows, max(2, round(z / 2.6)))


def low_wall(art, piece, color, light=None):
    x, y, z = piece.half
    art.put("concrete", beam((x, y, z), 0.04, (0.86, 0.84, 0.84), step=2.5), frame=piece)
    art.put("paint", beam((x + 0.004, 0.10, z + 0.004), 0.02, color, step=3), (0, y - 0.10, 0), frame=piece)
    if light:
        for s in (-1, 1):
            neon(art, [(s * (x + 0.03), y - 0.32, -z), (s * (x + 0.03), y - 0.32, z)], light, 0.03, piece)


# ── The skyway ─────────────────────────────────────────────────────────────


def skyway(art, piece):
    x, y, z = piece.half
    top(art, piece, "asphalt", (1.2, 1.15, 1.15), 2.0)
    art.put("paint", beam((x, y, z), 0.04, shade(TEAL, 0.75), step=3, faces="xXyzZ"), frame=piece)
    n = max(1, round(z / 2))
    for i in range(n):  # dashes
        art.put("paint", beam((0.08, 0.005, 0.8), 0.002, (0.62, 0.62, 0.60)), (0, y + 0.005, -z + 2 * z * (i + 0.5) / n), frame=piece)


def guard_rail(art, piece):
    x, y, z = piece.half
    n = max(1, round(z / 1.4))
    for i in range(n + 1):
        art.put("metal", beam((0.05, y, 0.05), 0.01, STEEL), (0, 0, -z + 0.06 + (2 * z - 0.12) * i / n), frame=piece)
    for h in (y - 0.09, y - 0.36):
        art.put("metal", beam((x * 0.55, 0.08, z), 0.03, (0.70, 0.72, 0.76), step=3), (0, h, 0), frame=piece)
    for s in (-1, 1):
        neon(art, [(s * 0.10, y - 0.225, -z), (s * 0.10, y - 0.225, z)], CYAN_GLOW, 0.03, piece)


def pillar(art, piece):
    x, y, z = piece.half
    art.put("concrete", beam((x, y, z), 0.12, (0.85, 0.83, 0.82), step=2), frame=piece)
    for i in range(4):
        art.put("paint", beam((x + 0.006, 0.14, z + 0.006), 0.10, (MUSTARD, DARK)[i % 2]), (0, -y + 0.35 + i * 0.28, 0), frame=piece)


def skyway_end(art, piece):
    skyway(art, piece)
    chevrons(art, piece, MUSTARD, 3)
    x, y, z = piece.half
    for s in (-1, 1):
        for i in range(5):
            art.put("glow", ball(0.09, RED_GLOW, sides=6), (s * (x - 0.1), y + 0.03, -z + 0.7 + i * 1.3), frame=piece)
    neon(art, [(-x, 0, z + 0.05), (x, 0, z + 0.05)], RED_GLOW, 0.06, piece)


# ── Along the strip ────────────────────────────────────────────────────────


def diner(art, piece):
    """A railway carriage that stayed: ribbed chrome, a red band, light in every window."""
    x, y, z = piece.half
    art.put("metal", beam((x, 0.62, z), 0.06, (0.62, 0.64, 0.68), step=3), (0, -y + 0.62, 0), frame=piece)
    art.put("paint", beam((x - 0.05, 0.75, z - 0.05), 0.02, shade(CORAL, 0.35), step=3), (0, -y + 1.95, 0), frame=piece)
    art.put("metal", beam((x, 0.40, z), 0.10, (0.62, 0.64, 0.68), step=3), (0, -y + 3.10, 0), frame=piece)
    art.put("metal", beam((x - 0.5, 0.42, z - 0.5), 0.30, (0.56, 0.58, 0.62), step=3), (0, y - 0.45, 0), frame=piece)
    for h in (-y + 0.35, -y + 0.60, -y + 0.85, -y + 3.0, -y + 3.2):
        art.put("metal", beam((x + 0.02, 0.05, z + 0.02), 0.02, (0.75, 0.77, 0.80), step=4), (0, h, 0), frame=piece)
    art.put("paint", beam((x + 0.015, 0.10, z + 0.015), 0.02, CORAL, step=4), (0, -y + 1.12, 0), frame=piece)
    for turn, w, far in ((0, x, z), (180, x, z), (90, z, x), (-90, z, x)):
        part = Art(2)
        n = round(2 * w / 1.55)
        for i in range(n):
            at = -w + 2 * w * (i + 0.5) / n
            part.put("glow", lit(w / n - 0.12, 0.62, shade(INSIDE, 1.15)), (at, 1.95, far - 0.02))
            part.put("plain", beam((0.34, 0.03, 0.01), 0.005, NIGHT), (at, 1.46, far - 0.01))
            part.put("glow", lathe([(0.0, -0.10), (0.16, -0.02), (0.02, 0.10)], CORAL_GLOW, 10), (at, 2.40, far - 0.01))
            for side in (-0.36, 0.36):
                if art.random.random() < 0.6:  # someone sits there
                    guest(part, (at + side, 1.75, far - 0.01), size=0.95)
        neon(part, [(-w, 3.52, far + 0.05), (w, 3.52, far + 0.05)], PINK_GLOW)
        neon(part, [(-w, 2.78, far + 0.05), (w, 2.78, far + 0.05)], CYAN_GLOW, 0.035)
        place(art, part, (piece.position[0], 0, piece.position[2]), turn)
    for turn in (0, 180):
        side = 1 if turn == 0 else -1
        sign(art, "OPEN 25 HOURS", 1.6, RED_GLOW, (piece.position[0], 2 * y + 1.35, piece.position[2] + side * (z - 0.8)), NIGHT, GOLD_GLOW, yaw=turn)


def canopy(art, piece):
    """White light from above, the brightest place on the street."""
    x, y, z = piece.half
    art.put("paint", beam((x, y, z), 0.05, WHITE, step=3), frame=piece)
    art.put("paint", beam((x + 0.01, 0.12, z + 0.01), 0.03, CORAL, step=3), (0, 0.05, 0), frame=piece)
    for i in range(-1, 2):
        for k in (-1, 1):
            art.put("glow", beam((1.0, 0.02, 1.4), 0.005, shade(ICE, 0.8)), (i * 3.6, -y - 0.01, k * 2.6), frame=piece)
    for turn, w, far in ((0, x, z), (180, x, z), (90, z, x), (-90, z, x)):
        part = Art(2)
        neon(part, [(-w, 4.24, far + 0.04), (w, 4.24, far + 0.04)], GOLD_GLOW, 0.05)
        place(art, part, (piece.position[0], 0, piece.position[2]), turn)
    for turn in (0, 180):
        sign(art, "GAS + GIGGLES", 0.95, GOLD_GLOW, (piece.position[0], 5.75, piece.position[2] + (z - 0.4) * (1 if turn == 0 else -1)), NIGHT, CORAL_GLOW, yaw=turn)


def pumps(art, piece):
    x, y, z = piece.half
    art.put("concrete", beam((x, 0.12, z), 0.04, KERB), (0, -y + 0.12, 0), frame=piece)
    for k in (-1, 1):
        art.put("paint", beam((x - 0.12, y - 0.12, 0.16), 0.03, WHITE), (0, 0.12, k * (z - 0.2)), frame=piece)
        art.put("paint", beam((x - 0.05, 0.72, 0.55), 0.10, (CORAL, TEAL)[k > 0]), (0, -y + 0.96, k * 1.1), frame=piece)
        for s in (-1, 1):
            art.put("glow", beam((0.01, 0.16, 0.34), 0.004, shade(ICE, 0.7)), (s * (x - 0.045), -y + 1.32, k * 1.1), frame=piece)
        art.put("glow", ball(0.26, (CORAL_GLOW, CYAN_GLOW)[k > 0], sides=12), (0, -y + 1.98, k * 1.1), frame=piece)


def casino(art, stage):
    """THE LUCKY LOBSTER. Its hall is open; its roof is where jumps end."""
    x0, x1, z0, z1, top_ = CASINO
    mid = (x0 + x1) / 2
    part = Art(6)  # the front, seen from the strip
    w = (x1 - x0) / 2
    for h, colors in ((top_ - 0.12, (HOT, GOLD_GLOW)), (top_ - 0.48, (PINK_GLOW, HOT))):
        dots(part, along((-w, h, 0.05), (w, h, 0.05), 44), colors, 0.085)
    neon(part, [(-w, top_ - 0.30, 0.05), (w, top_ - 0.30, 0.05)], RED_GLOW, 0.05)
    place(art, part, (mid, 0, z0), 180)
    # The sign stands on the edge of the roof, beside where one lands.
    sx = x0 + 6.2
    for s in (-4, 0, 4):
        art.put("paint", tube([(sx + s, top_, z0 + 0.35), (sx + s, top_ + 5.6, z0 + 0.35)], 0.08, STEEL, 6))
    sign(art, "THE LUCKY", 1.15, GOLD_GLOW, (sx, top_ + 3.55, z0 + 0.2), NIGHT, None, yaw=180)
    sign(art, "LOBSTER", 1.75, RED_GLOW, (sx, top_ + 1.75, z0 + 0.2), NIGHT, GOLD_GLOW, yaw=180)
    lobster(art, (sx, top_ + 5.6, z0 + 0.15), 1.5, 180)
    # Inside: machines along the back wall, a carpet, lamps.
    for i in range(13):
        x = x0 + 13.5 + i * 1.2 if i > 2 else x0 + 1.4 + i * 1.2
        glow = (CYAN_GLOW, PINK_GLOW, GOLD_GLOW, RED_GLOW, GREEN_GLOW)[i % 5]
        if not (-58.9 < x < -49.7):
            slot_machine(art, (x, 0, z1 - 0.83), 180, glow, i)
    for i in range(8):
        slot_machine(art, (x0 + 0.83, 0, z0 + 2.2 + i * 1.9), 90, (GOLD_GLOW, PINK_GLOW, CYAN_GLOW)[i % 3], i)
    for i in range(9):
        for k in range(6):
            strip_of(art, x0 + 1.4 + i * 2.8, x0 + 4.1 + i * 2.8, z0 + 1.4 + k * 2.9, z0 + 4.2 + k * 2.9, ((0.34, 0.04, 0.07), (0.24, 0.03, 0.10))[(i + k) % 2], 0.011, "plain")
    for x in range(int(x0) + 4, int(x1), 5):
        for z in range(int(z0) + 4, int(z1), 6):
            art.put("glow", lathe([(0.0, -0.20), (0.42, -0.16), (0.5, 0.0)], shade(GOLD_GLOW, 0.9), 12), (x, top_ - 0.62, z))
    # The other sides.
    for turn, x, z, w in ((-90, x0, (z0 + z1) / 2, (z1 - z0) / 2), (90, x1, (z0 + z1) / 2, (z1 - z0) / 2), (0, mid, z1, (x1 - x0) / 2)):
        part = Art(6)
        dots(part, along((-w, top_ - 0.12, 0.05), (w, top_ - 0.12, 0.05), 24), (HOT, GOLD_GLOW), 0.085)
        neon(part, [(-w, top_ - 0.40, 0.05), (w, top_ - 0.40, 0.05)], RED_GLOW, 0.05)
        place(art, part, (x, 0, z), turn)
    sign(art, "DINNER BITES BACK", 0.62, GOLD_GLOW, (x1 + 0.08, 3.2, 33), None, yaw=90)
    stage.append(((mid, 3.6, z0 - 3.5), (1.0, 0.42, 0.20), 60, 17))
    stage.append(((mid, 3.2, (z0 + z1) / 2), (1.0, 0.62, 0.25), 45, 17))
    stage.append(((sx, top_ + 3, z0 - 3), (1.0, 0.22, 0.12), 50, 18))


def slot_machine(art, position, yaw, glow, i):
    part = Art(5)
    part.put("paint", beam((0.48, 1.0, 0.03), 0.02, (NAVY, CORAL, TEAL, PLUM)[i % 4]), (0, 1.0, 0))
    part.put("glow", beam((0.38, 0.26, 0.02), 0.01, shade(glow, 0.8)), (0, 1.32, 0.03))
    part.put("glow", beam((0.44, 0.10, 0.02), 0.01, shade(HOT, 0.8)), (0, 1.84, 0.03))
    place(art, part, position, yaw)


def lobster(art, position, size, yaw):
    """A big one, in red tubes, with its claws up."""
    part, s = Art(7), size
    line = lambda points, r=0.055: neon(part, [(x * s, y * s, 0) for x, y in points], RED_GLOW, r)
    line([(0.32 * math.cos(math.radians(a)), 0.9 + 0.62 * math.sin(math.radians(a))) for a in range(-60, 241, 20)])
    for i in range(4):  # the tail
        w, y = 0.30 - i * 0.05, 0.30 - i * 0.22
        line([(-w, y), (-w * 0.9, y - 0.18), (w * 0.9, y - 0.18), (w, y)])
    line([(-0.12, -0.55), (-0.42, -0.85), (-0.08, -0.80), (0, -0.95), (0.08, -0.80), (0.42, -0.85), (0.12, -0.55)])
    for side in (-1, 1):
        line([(side * 0.30, 1.1), (side * 0.85, 1.25), (side * 1.05, 1.75)])
        line([(side * (1.05 + 0.34 * math.cos(math.radians(a))), 2.12 + 0.42 * math.sin(math.radians(a))) for a in range(120, 421, 25)], 0.065)
        line([(side * 1.22, 2.46), (side * 1.08, 2.10), (side * 0.90, 2.46)])
        for k in range(3):
            line([(side * 0.32, 0.95 - k * 0.2), (side * 0.75, 0.90 - k * 0.24), (side * 0.90, 0.62 - k * 0.26)], 0.035)
        line([(side * 0.10, 1.52), (side * 0.30, 2.1), (side * 0.75, 2.75)], 0.03)
        part.put("glow", ball(0.09 * s, HOT, sides=8), (side * 0.14 * s, 1.45 * s, 0.02))
    place(art, part, position, yaw)


def tower(art, stage):
    """The Splendido. Its crown is what one steers by."""
    x0, x1, z0, z1 = TOWER
    cx, cz, w, d = (x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2
    r = random.Random(31)
    # The lower floors fill the block one can hit.
    art.put("plaster", beam((w - 0.04, 5.96, d - 0.04), 0.10, (1.0, 0.80, 0.76), step=3), (cx, 6.0, cz))
    for turn, half, far in ((180, w, d), (0, w, d), (90, d, w), (-90, d, w)):
        part = Art(8)
        part.put("concrete", beam((half, 0.35, 0.05), 0.02, (0.6, 0.58, 0.6)), (0, 0.35, far - 0.01))
        n = round(2 * half / 2.6)
        for i in range(n):  # tall arches with light behind them
            x = -half + 2 * half * (i + 0.5) / n
            arch = Mesh()
            arch.face([(x - 0.82, 0.7, 0), (x + 0.82, 0.7, 0)] + [(x + 0.82 * math.cos(math.radians(a)), 3.7 + 0.82 * math.sin(math.radians(a)), 0) for a in range(0, 181, 20)],
                      shade(INSIDE, r.uniform(0.75, 1.1)))
            arch.colors = [shade(c, 0.45 + 0.22 * y) for c, (_, y, _) in zip(arch.colors, arch.positions)]
            part.put("glow", arch, (0, 0, far + 0.012))
            part.put("paint", beam((0.03, 1.5, 0.03), 0.01, WHITE), (x, 2.2, far + 0.03))
            part.put("paint", beam((0.16, 2.3, 0.07), 0.04, WHITE), (x + half / n, 2.3, far + 0.02))
        for y in (4.95, 8.4, 11.75):
            part.put("paint", beam((half + 0.05, 0.16, 0.12), 0.05, WHITE), (0, y, far + 0.02))
        neon(part, [(-half, 5.25, far + 0.12), (half, 5.25, far + 0.12)], PINK_GLOW, 0.06)
        neon(part, [(-half, 11.5, far + 0.12), (half, 11.5, far + 0.12)], VIOLET_GLOW, 0.06)
        for y in (6.9, 10.1):
            for i in range(round(2 * half / 2.0)):
                x = -half + 1.0 + i * 2.0
                part.put("glow" if r.random() < 0.55 else "glass", quad(0.55, 0.85, shade(INSIDE, r.uniform(0.6, 1.2)) if r.random() < 0.85 else shade(ICE, 0.3)), (x, y, far + 0.0))
        place(art, part, (cx, 0, cz), turn)
    # The tower: rounded ends, a balcony round every floor.
    a, b, floors, base = 9.0, 5.2, 9, 12.0
    outline = [(a - b + b * math.cos(math.radians(t)), b * math.sin(math.radians(t))) for t in range(-90, 91, 18)]
    outline += [(-x, -z) for x, z in outline]
    high = base + floors * 3.2
    for y0, y1, grow, color, surface in [(base, high, 0.0, (1.0, 0.80, 0.86), "plaster")] + [
            (base + i * 3.2 - 0.12, base + i * 3.2 + 0.12, 0.7, WHITE, "paint") for i in range(floors + 1)]:
        ring = [(cx + x * (1 + grow / a), cz + z * (1 + grow / b)) for x, z in outline]
        mesh = Mesh()
        for (ax, az), (bx, bz) in zip(ring, ring[1:] + ring[:1]):
            if math.hypot(bx - ax, bz - az) > 0.01:
                mesh.face([(bx, y0, bz), (ax, y0, az), (ax, y1, az), (bx, y1, bz)], color)
        if grow:
            mesh.face([(x, y1, z) for x, z in ring[::-1]], color)
            mesh.face([(x, y0, z) for x, z in ring], shade(color, 0.5))
        art.put(surface, mesh)
    for i in range(floors):
        y = base + i * 3.2 + 1.5
        for x, z in [(k * 1.9 - 3.8, s * b) for k in range(5) for s in (-1, 1)] + [(s * (a - 0.02), 0) for s in (-1, 1)]:
            on = r.random() < 0.6
            glow = shade(r.choice((INSIDE, INSIDE, INSIDE, shade(PINK_GLOW, 0.45), shade(CYAN_GLOW, 0.4))), r.uniform(0.7, 1.4))
            turn = 90 * (1 if x > 0 else -1) if z == 0 else (0 if z > 0 else 180)
            art.put("glow" if on else "glass", lit(0.75, 0.95, glow) if on else quad(0.75, 0.95, (0.06, 0.08, 0.14)), (cx + x + (0.03 if turn == 90 else -0.03 if turn == -90 else 0), y, cz + z + (0.03 if turn == 0 else -0.03 if turn == 180 else 0)), quat(turn))
    for i in range(0, floors + 1):  # a thread of light under every balcony
        y = base + i * 3.2 + 0.0
        ring = [(cx + x * (1 + 0.73 / a), y, cz + z * (1 + 0.73 / b)) for x, z in outline + outline[:1]]
        neon(art, ring, (PINK_GLOW, VIOLET_GLOW, CYAN_GLOW)[min(2, i // 4)], 0.05, sides=4)
    # The name, up its corners.
    for s in (-1, 1):
        upright(art, "SPLENDIDO", 2.35, PINK_GLOW if s < 0 else GOLD_GLOW, (cx + s * (a + 1.9), base + 14.0, cz), NIGHT, CYAN_GLOW)
        for y in (base + 4, base + 14, base + 24):
            art.put("paint", tube([(cx + s * (a - 0.3), y, cz), (cx + s * (a + 0.6), y, cz)], 0.12, STEEL, 6))
    # The crown: a sun of tubes that never goes down.
    y = high + 0.4
    for i in range(3):
        neon(art, circle(cx, y, cz, 2.2 + i * 0.35, 0, 180, 16), GOLD_GLOW if i < 2 else CORAL_GLOW, 0.09)
    for i in range(13):
        t = math.radians(180 * i / 12)
        far = 6.6 if i % 2 == 0 else 5.2
        neon(art, [(cx + 3.4 * math.cos(t), y + 3.4 * math.sin(t), cz), (cx + far * math.cos(t), y + far * math.sin(t), cz)], (PINK_GLOW, GOLD_GLOW)[i % 2], 0.10)
    for x in (-6.5, 0, 6.5):
        art.put("paint", tube([(cx + x, high, cz + 0.3), (cx + x * 0.3, y + 2.0, cz + 0.12)], 0.08, STEEL, 5))
    # Over the door.
    sign(art, "HOTEL SPLENDIDO", 1.25, GOLD_GLOW, (cx, 6.55, z0 - 0.10), NIGHT, PINK_GLOW, yaw=180)
    sign(art, "BACK DOOR", 0.8, CYAN_GLOW, (cx, 6.55, z1 + 0.10), NIGHT, None)
    stage += [((cx, 3.5, z0 - 3), (1.0, 0.50, 0.34), 60, 18), ((cx, 4.5, z1 + 3), (0.55, 0.35, 1.0), 40, 16),
              ((x0 - 3, 4.5, cz), (1.0, 0.25, 0.50), 35, 15), ((x1 + 3, 4.5, cz), (0.40, 0.30, 1.0), 30, 15)]


def fountain(art, piece, stage):
    x, y = piece.half[0], piece.half[1]
    art.put("concrete", lathe([(x, -y), (x, y - 0.12), (x - 0.05, y), (x - 0.35, y), (x - 0.4, y - 0.2), (0, y - 0.2)], (0.85, 0.8, 0.82), 28), frame=piece)
    art.put("gloss", lathe([(x - 0.4, y - 0.12), (0, y - 0.12)], (0.03, 0.10, 0.13), 28), frame=piece)
    neon(art, [(math.sin(t * math.pi / 14) * (x - 0.42), y - 0.10, math.cos(t * math.pi / 14) * (x - 0.42)) for t in range(29)], CYAN_GLOW, 0.05, piece)
    art.put("concrete", lathe([(0.5, y - 0.2), (0.2, y + 0.5), (1.1, y + 1.0), (1.15, y + 1.1), (0, y + 0.95)], (0.85, 0.8, 0.82), 18), frame=piece)
    px, _, pz = piece.position
    stage.append(((px, 2.4, pz), (0.20, 0.75, 1.0), 22, 11))


def motel(art, stage):
    x0, x1, z0, z1 = MOTEL
    cx, cz, w, d = (x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2
    art.put("plaster", beam((w - 0.04, 3.25, d - 0.04), 0.08, (0.36, 0.84, 0.86), step=3), (cx, 3.27, cz))
    r = random.Random(12)
    for turn, half, far in ((180, w, d), (0, w, d), (90, d, w), (-90, d, w)):
        part = Art(8)
        n = round(2 * half / 3.2)
        for y in (0.0, 3.3):
            for i in range(n):  # a door and a window for each room
                x = -half + 2 * half * (i + 0.5) / n
                part.put("paint", beam((0.46, 1.05, 0.04), 0.02, (CORAL, MUSTARD, PINK)[(i + (y > 0)) % 3]), (x - 0.75, y + 1.07, far))
                on = r.random() < 0.6
                part.put("glow" if on else "glass", lit(0.55, 0.55, shade(INSIDE, r.uniform(0.7, 1.3))) if on else quad(0.55, 0.55, (0.06, 0.08, 0.12)), (x + 0.55, y + 1.5, far + 0.01))
                part.put("glow", ball(0.07, HOT, sides=6), (x - 0.75, y + 2.35, far + 0.07))
        part.put("paint", beam((half + 0.06, 0.12, 0.10), 0.04, CREAM), (0, 3.25, far + 0.02))
        part.put("paint", beam((half + 0.06, 0.20, 0.10), 0.05, CREAM), (0, 6.42, far + 0.02))
        neon(part, [(-half, 6.1, far + 0.08), (half, 6.1, far + 0.08)], CYAN_GLOW, 0.05)
        neon(part, [(-half, 3.0, far + 0.08), (half, 3.0, far + 0.08)], GREEN_GLOW, 0.04)
        place(art, part, (cx, 0, cz), turn)
    # Its sign, on the roof.
    for x in (cx - 3, cx + 3):
        art.put("paint", tube([(x, 6.5, z0 + 0.8), (x, 10.6, z0 + 0.8)], 0.09, STEEL, 6))
    for turn, z in ((180, z0 + 0.62), (0, z0 + 0.98)):
        sign(art, "SANDY SHEETS", 1.35, CYAN_GLOW, (cx, 9.6, z), NIGHT, PINK_GLOW, yaw=turn)
        sign(art, "MOTEL", 0.8, GOLD_GLOW, (cx - 2.2, 7.75, z), NIGHT, None, yaw=turn)
        sign(art, "NO VACANCY", 0.55, RED_GLOW, (cx + 2.6, 7.75, z), NIGHT, None, yaw=turn)
    stage += [((cx, 3.4, z0 - 2.5), (0.25, 0.85, 1.0), 38, 15), ((x0 - 2.5, 3.4, cz), (0.30, 1.0, 0.55), 24, 13), ((cx, 3.6, z1 + 3), (0.25, 0.80, 1.0), 28, 13)]


def pool(art, stage):
    x0, x1, z0, z1, low = POOL
    pale, blue = (0.62, 0.86, 0.86), (0.16, 0.50, 0.58)
    for z, turn in ((z0, 0), (z1, 180)):
        part, w = Art(8), (x1 - x0) / 2
        part.put("concrete", beam((w, -low / 2, 0.2), 0.0, (0.52, 0.80, 0.80), step=2, faces="Z"), (0, low / 2, -0.2))
        for i in range(22):
            part.put("paint", beam((w / 22 - 0.02, 0.24, 0.02), 0.01, (blue, pale)[i % 2]), (-w + 2 * w * (i + 0.5) / 22, -0.26, 0.0))
        for i in range(4):
            part.put("glow", lathe([(0.24, 0), (0.0, 0.05)], ICE, 14), (-5 + i * 3.4, -1.1, 0.02), quat(0, -90))
        place(art, part, ((x0 + x1) / 2, 0, z), turn)
        neon(art, [(x0, -0.52, z + (0.04 if turn == 0 else -0.04)), (x1, -0.52, z + (0.04 if turn == 0 else -0.04))], CYAN_GLOW, 0.05)
    # Lines along the bottom, and what it says there.
    for k in range(3):
        z = z0 + 3 + k * 3
        strip_of(art, x0 + 7.5, x1 - 7.5, z - 0.12, z + 0.12, blue, low + 0.012)
    art.put("paint", text("NO DIVING", 1.4, 0.0, CORAL), ((x0 + x1) / 2, low + 0.014, z0 + 1.5), lying(180))
    for x in (x0, x1):
        strip_of(art, x - 0.35, x + 0.35, z0, z1, KERB)
    for z in (z0, z1):
        strip_of(art, x0, x1, z - (0.4 if z == z0 else 0), z + (0.4 if z == z1 else 0), KERB)
    stage.append((((x0 + x1) / 2, 0.2, (z0 + z1) / 2), (0.10, 0.80, 1.0), 40, 14))


def chapel(art, stage):
    x0, x1, z0, z1, top_ = CHAPEL
    cx, cz, w, d = (x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2
    for turn in (0, 180):
        part = Art(9)
        dots(part, along((-w, top_ - 0.14, d + 0.05), (w, top_ - 0.14, d + 0.05), 26), (HOT, PINK_GLOW), 0.085)
        neon(part, [(-w, top_ - 0.42, d + 0.05), (w, top_ - 0.42, d + 0.05)], PINK_GLOW, 0.05)
        for s in (-1.6, 1.6):  # two hearts over the way in
            heart = [(0.095 * 16 * math.sin(t) ** 3 + s * 0.8, 0.095 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) + top_ + 5.0, d - 0.4)
                     for t in [2 * math.pi * i / 28 for i in range(29)]]
            neon(part, heart, RED_GLOW if s < 0 else PINK_GLOW, 0.075)
        sign(part, "DRIVE-IN WEDDINGS", 1.05, PINK_GLOW, (0, top_ + 0.95, d - 0.4), NIGHT, GOLD_GLOW)
        sign(part, "I DO... NEXT!", 0.72, HOT, (0, top_ + 2.45, d - 0.4), NIGHT, None)
        place(art, part, (cx, 0, cz), turn)
    # A white steeple on the roof, and an aisle to drive along.
    art.put("plaster", beam((1.3, 1.6, 1.3), 0.05, WHITE), (cx, top_ + 1.6, cz))
    art.put("paint", lathe([(1.7, 0), (0.0, 5.2)], (0.55, 0.62, 0.72), 4), (cx, top_ + 3.2, cz), quat(45))
    neon(art, [(cx, top_ + 8.4, cz), (cx, top_ + 10.0, cz)], HOT, 0.08)
    neon(art, [(cx - 0.55, top_ + 9.4, cz), (cx + 0.55, top_ + 9.4, cz)], HOT, 0.08)
    strip_of(art, cx - 2.0, cx + 2.0, z0 - 2, z1 + 2, (0.50, 0.05, 0.10), 0.011, "plain")
    for s in (-1, 1):
        for i in range(5):
            z = z0 + 1.8 + i * 3.6
            glow = (PINK_GLOW, CYAN_GLOW, GOLD_GLOW)
            for at, turn in ((w - 0.83, -90 * s), (w + 0.02, 90 * s)):  # leaded glass, inside and out
                part = Art(9)
                for k in range(4):
                    part.put("glow", lit(0.36, 0.56, shade(glow[(i + (k in (1, 2))) % 3], 0.42)), ((k % 2 - 0.5) * 0.76, (k // 2 - 0.5) * 1.16, 0))
                for half, x, y in ((0.84, 0, 1.2), (0.84, 0, -1.2), (0.84, 0, 0)):
                    part.put("paint", beam((half, 0.05, 0.05), 0.0, WHITE, faces="yYZ"), (x, y, 0.01))
                for x in (-0.80, 0, 0.80):
                    part.put("paint", beam((0.05, 1.2, 0.05), 0.0, WHITE, faces="xXZ"), (x, 0, 0.01))
                place(art, part, (cx + s * at, 2.3, z), turn)
    for z in (cz - 5, cz, cz + 5):
        art.put("glow", lathe([(0.0, -0.22), (0.5, -0.16), (0.6, 0.0)], HOT, 12), (cx, top_ - 0.62, z))
    stage += [((cx, 3.4, cz), (1.0, 0.55, 0.50), 40, 15), ((cx, 4.0, z0 - 4), (1.0, 0.20, 0.45), 45, 16), ((cx, 4.0, z1 + 4), (1.0, 0.20, 0.45), 40, 15)]


def die(art, piece):
    """As big as a car, off the roof of some casino."""
    h = piece.half[0]
    art.put("plain", beam((h, h, h), 0.14, (0.72, 0.05, 0.06)), frame=piece)
    spots = {1: [(0, 0)], 2: [(-1, -1), (1, 1)], 3: [(-1, -1), (0, 0), (1, 1)], 4: [(-1, -1), (-1, 1), (1, -1), (1, 1)],
             5: [(-1, -1), (-1, 1), (0, 0), (1, -1), (1, 1)]}
    for count, turn in ((1, quat(0)), (4, quat(90)), (3, quat(180)), (5, quat(-90)), (2, quat(0, 90))):
        part = Mesh()
        for x, y in spots[count]:
            part.add(lathe([(0.27, 0.0), (0.0, 0.012)], WHITE, 16), (x * h * 0.5, y * h * 0.5, h), quat(0, -90))
        art.put("plain", part, rotation=turn, frame=piece)


def planter(art, piece, tree):
    x, y = piece.half[0], piece.half[1]
    art.put("concrete", lathe([(x * 0.86, -y), (x, y - 0.08), (x, y), (x - 0.15, y), (x - 0.17, y - 0.12), (0, y - 0.10)],
                              sides=20, colors=((0.80, 0.78, 0.78),) * 4 + ((0.16, 0.11, 0.08),)), frame=piece)
    neon(art, [(math.sin(t * math.pi / 10) * x * 0.93, -y + 0.35, math.cos(t * math.pi / 10) * x * 0.93) for t in range(21)], VIOLET_GLOW, 0.03, piece)
    px, py, pz = piece.position
    if tree:
        palm(art, px, pz, 8.5, py)
        spiral = [(px + 0.27 * math.sin(t * 0.9), 1.1 + t * 0.075, pz + 0.27 * math.cos(t * 0.9)) for t in range(44)]
        dots(art, spiral[::2], (HOT,), 0.04)
    else:
        mast(art, px, pz)


def mast(art, x, z):
    """Holds a street lamp and the wire over the rails."""
    iron = shade(TEAL, 0.45)
    side = 1 if z < 0 else -1
    art.put("paint", tube([(x, 0.7, z), (x, 7.2, z)], [0.13, 0.08], iron, 8))
    art.put("paint", tube([(x, 6.0, z), (x, 6.35, 0)], 0.05, iron, 6))
    art.put("paint", tube([(x, 7.1, z), (x, 6.35, 0)], 0.02, iron, 4))
    art.put("paint", beam((0.09, 0.40, 0.40), 0.0, DARK), (x, 5.55, z * 0.35))  # for signals()
    art.put("paint", tube([(x, 5.9, z * 0.35), (x, 6.2, z * 0.35)], 0.04, iron, 5))
    for s in (-1, 1):
        art.put("paint", tube([(x, 6.9, z), (x + s * 0.9, 7.35, z), (x + s * 1.5, 7.2, z)], 0.045, iron, 6))
        art.put("paint", lathe([(0.30, 0), (0.08, 0.22), (0, 0.24)], iron, 10), (x + s * 1.5, 7.02, z))
        art.put("glow", lathe([(0.0, -0.05), (0.24, 0.0)], HOT, 10), (x + s * 1.5, 7.0, z))
    neon(art, [(x, 1.4, z + side * 0.15), (x, 4.4, z + side * 0.13)], VIOLET_GLOW, 0.035)


# ── The town around it ─────────────────────────────────────────────────────

NORTH = (("NIGHT SCHOOL", CYAN_GLOW), ("DRY-ISH CLEANING", GREEN_GLOW), ("WIGS", PINK_GLOW), ("HOT NOODLES", RED_GLOW), ("LOST + FOUND", GOLD_GLOW),
         ("KARAOKE", VIOLET_GLOW), ("UMBRELLAS", CYAN_GLOW), ("LAST RESORT", PINK_GLOW), ("TOWELS", GOLD_GLOW))
SOUTH = (("PAWN AGAIN", GOLD_GLOW), ("TWINS + TWINS", PINK_GLOW), ("TATTOOS, SPELLED RIGHT", RED_GLOW), ("CLUB SANDWICH", VIOLET_GLOW), ("BAIT + JEWELS", CYAN_GLOW))
FAR_EAST = (("CAKES ALL NIGHT", PINK_GLOW), ("GETAWAY CARS", CYAN_GLOW))
EAST_SIDE = (("FORTUNES, HALF PRICE", VIOLET_GLOW), ("TACOS", GOLD_GLOW))
WEST_SIDE = (("BAD DECISIONS", RED_GLOW), ("TIKI TAXI", GREEN_GLOW))


GATE = 6.45  # half of the wall the tram comes out of


def house(art, w, high, color, name, glow, r, seen=True):
    """A front `w` to each side, looking along +Z, with its face at z = 0."""
    art.put("plaster", beam((w, high / 2, 3), 0.0, tuple(min(1.0, c * 2.6 + 0.10) for c in color), step=3, faces="xXYZ"), (0, high / 2, -3.02))
    art.put("paint", beam((w, 0.20, 0.25), 0.05, shade(color, 1.5)), (0, high, -0.12))
    if seen:
        art.put("concrete", beam((w - 0.03, 0.3, 0.04), 0.02, (0.55, 0.54, 0.56)), (0, 0.3, -0.01))
        art.put("glow", lit(w - 1.7, 0.95, r.choice((INSIDE, INSIDE, shade(INSIDE, 0.75), shade(glow, 0.40)))), (-0.8, 1.65, 0.02))
        for k in range(6):
            x = -w + 1.4 + k * (2 * w - 3.6) / 5.5
            if r.random() < 0.35:
                guest(art, (x, 1.75, 0.04), size=1.1)
            else:
                h = r.uniform(0.15, 0.5)
                art.put("plain", beam((r.uniform(0.15, 0.45), h, 0.01), 0.005, r.choice((NIGHT, PLUM, NAVY, CORAL))), (x, 0.72 + h, 0.03))
        for k in range(4):
            art.put("paint", beam((0.05, 1.0, 0.05), 0.02, shade(color, 0.6)), (-0.8 + (w - 1.7) * (k / 1.5 - 1), 1.65, 0.03))
        art.put("paint", beam((0.58, 1.2, 0.05), 0.02, shade(color, 0.4)), (w - 0.95, 1.2, 0.02))
        art.put("glow", beam((0.32, 0.5, 0.02), 0.01, INSIDE), (w - 0.95, 1.65, 0.07))
        awning(art, w - 0.4, 1.0, 0.45, (0, 3.45, 0), quat(), r.choice((CORAL, TEAL, MUSTARD, PLUM)), stripe=0.9)
    else:
        art.put("concrete", beam((w - 0.03, 0.55, 0.06), 0.03, (0.34, 0.32, 0.36)), (0, 0.55, 0.0))
        posters(art, w, r)
    if name:
        letters = text(name, 1.0, 0.0, glow, 1.06)
        size = min(1.55, (w - 0.8) * 2 / width(letters))
        letters.positions = [(x * size, y * size, z) for x, y, z in letters.positions]
        half = width(letters) / 2 + 0.45
        tall = size * 0.5 + 0.28
        art.put("plain", beam((half, tall, 0.07), 0.03, NIGHT), (0, 5.0, 0.06))
        art.put("glow", letters, (0, 5.0, 0.18))
        for s in (-1, 1):
            neon(art, [(-half, 5.0 + s * (tall - 0.08), 0.15), (half, 5.0 + s * (tall - 0.08), 0.15)], glow, 0.045)
    y = 7.2
    while y + 1.0 < high - 0.4:
        n = max(2, round(2 * w / 2.4))
        for k in range(n):
            x = -w + 2 * w * (k + 0.5) / n
            on = r.random() < 0.42
            c = shade(r.choice((INSIDE, INSIDE, INSIDE, shade(CYAN_GLOW, 0.4), shade(PINK_GLOW, 0.4))), r.uniform(0.6, 1.3)) if on else (0.06, 0.08, 0.14)
            art.put("glow" if on else "glass", lit(0.55, 0.8, c) if on else quad(0.55, 0.8, c), (x, y, 0.012))
            art.put("paint", beam((0.68, 0.06, 0.07), 0.0, shade(color, 1.5), faces="xXyYZ"), (x, y - 0.87, 0.05))  # too high up for bevels
        y += 2.9
    top_ = r.random()
    if top_ < 0.45:
        neon(art, [(-w + 0.1, high - 0.32, 0.05), (w - 0.1, high - 0.32, 0.05)], glow or VIOLET_GLOW, 0.05)
    if top_ > 0.6:
        art.put("paint", lathe([(0.9, 0), (0.95, 2.0), (0, 2.8)], (0.24, 0.17, 0.14), 10), (r.uniform(-w / 2, w / 2), high + 0.7, -3))


POSTERS = (("LOST: ONE GONDOLA", CORAL), ("MAGIC-ISH, TONIGHT", TEAL), ("FREE PARKING, ONCE", MUSTARD), ("BUFFET OF THE BRAVE", ROSE), ("MIND THE TRAM", CORAL), ("WET PAINT SINCE MAY", TEAL))


def posters(art, w, r):
    """Pasted on at eye height, a little crooked, one over the other."""
    x = r.uniform(-w + 1.2, 0)
    while x < w - 1.2:
        words, color = r.choice(POSTERS)
        part, tall = Art(7), r.uniform(0.8, 1.05)
        part.put("plain", beam((0.72, tall, 0.012), 0.0, shade(color, 0.55)))
        lines = words.replace(",", "").replace(":", "").split()
        for k, word in enumerate(lines):
            part.put("plain", text(word, min(0.42, 1.9 / len(word)), 0.0, CREAM), (0, tall * (0.62 - 1.24 * (k + 0.5) / len(lines)), 0.02))
        for name, mesh in part.surfaces.items():
            art[name].add(mesh, (x, r.uniform(2.1, 2.4), 0.03 + 0.004 * r.random()), quat(0, 0, r.uniform(-4, 4)))
        x += r.choice((1.6, 9.0, 12.0))


def row(art, names, a, b, turn, at, r, lamps, seen=True, tall=1.0):
    """Houses from a to b along a wall."""
    each = (b - a) / len(names)
    for i, (name, glow) in enumerate(names):
        middle = a + each * (i + 0.5)
        part = Art(50 + i)
        house(part, each / 2, r.uniform(9.6, 15.0) * tall, WALLS[(i * 3 + int(abs(a))) % len(WALLS)], name, glow, r, seen)
        place(art, part, at(middle), turn)
        x, _, z = at(middle)
        nx, nz = math.sin(math.radians(turn)), math.cos(math.radians(turn))
        lamps.append(((x + nx * 3.2, 4.0, z + nz * 3.2), mixed(glow), 26, 13))


def mixed(glow):
    """The light of a sign, with some of the window's under it."""
    return tuple(0.65 * g + 0.35 * w for g, w in zip(glow, WARM))


def town(art, lamps):
    r = random.Random(77)
    west, east = CANAL
    row(art, NORTH, WEST, west - 0.6, 180, lambda v: (v, 0, EDGE_Z - 0.05), r, lamps)
    row(art, FAR_EAST, east + 0.6, EAST, 180, lambda v: (v, 0, EDGE_Z - 0.05), r, lamps)
    row(art, SOUTH, PARK[1] + 9, west - 0.6, 0, lambda v: (v, 0, -EDGE_Z + 0.05), r, lamps)
    row(art, FAR_EAST[::-1], east + 0.6, EAST, 0, lambda v: (v, 0, -EDGE_Z + 0.05), r, lamps)
    row(art, EAST_SIDE, GATE, 40, -90, lambda v: (EAST - 0.05, 0, v), r, lamps, tall=0.9)
    row(art, EAST_SIDE[::-1], -38, -GATE, -90, lambda v: (EAST - 0.05, 0, v), r, lamps, tall=0.9)
    row(art, WEST_SIDE, GATE, 34, 90, lambda v: (WEST + 0.05, 0, v), r, lamps, tall=0.68)
    # Plain walls where a bank or the car park stands in front.
    for x0, x1, z, turn in ((WEST, PARK[1] + 9, -EDGE_Z + 0.05, 0),):
        n = 5
        for i in range(n):
            part, w = Art(60 + i), (x1 - x0) / n / 2
            house(part, w, r.uniform(9.5, 13), WALLS[i + 1], None, None, r, False)
            place(art, part, (x0 + (2 * i + 1) * w, 0, z), turn)
    for x, turn, spans in ((WEST + 0.05, 90, ((-58, -GATE), (34, 58))), (EAST - 0.05, -90, ((-58, -38), (40, 58)))):
        for a, b in spans:
            n = round((b - a) / 11)
            for i in range(n):
                part, w = Art(70 + i), (b - a) / n / 2
                house(part, w, r.uniform(9.2, 10.5) if x < 0 else r.uniform(10, 14), WALLS[(i + 3) % 8], None, None, r, False)
                place(art, part, (x, 0, a + (2 * i + 1) * w), turn)
    # Where the canal goes on under the houses.
    for z, turn in ((EDGE_Z - 0.05, 180), (-EDGE_Z + 0.05, 0)):
        part, w = Art(80), (east - west) / 2 + 0.6
        part.put("plaster", beam((w, 8.0, 2), 0.05, (0.42, 0.40, 0.44), step=3, faces="xXYZ"), (0, 1.0, -2.02))
        arch = Mesh()
        arch.face([(-4.2, -7, 0), (4.2, -7, 0)] + [(4.2 * math.cos(math.radians(t)), -3.6 + 3.0 * math.sin(math.radians(t)), 0) for t in range(0, 181, 15)], (0.01, 0.012, 0.02))
        part.put("plain", arch, (0, 0, 0.02))
        part.put("concrete", tube([(4.4 * math.cos(math.radians(t)), -3.6 + 3.2 * math.sin(math.radians(t)), 0.06) for t in range(0, 181, 15)], 0.22, KERB, 5))
        sign(part, "GONDOLAS: NO", 0.95, CYAN_GLOW, (0, 2.4, 0.08), NIGHT, None)
        place(art, part, ((east + west) / 2, 0, z), turn)
        lamps.append((((east + west) / 2, -2.5, z - 6 if z > 0 else z + 6), (0.15, 0.7, 1.0), 40, 16))


def portal(art, x, turn, lamps):
    """Where the tram comes out. The gate itself moves: see gate()."""
    part = Art(90)
    for s in (-1, 1):
        part.put("plaster", beam((2.0, 3.6, 0.5), 0.06, (0.50, 0.47, 0.52), step=3), (s * 4.45, 3.6, -0.46))
        for i in range(7):
            part.put("paint", beam((0.20, 0.25, 0.03), 0.01, (MUSTARD, DARK)[i % 2]), (s * 2.25, 0.25 + i * 0.5, 0.05))
        # Two dead lamps that wake up when it is announced: see signals().
        part.put("paint", beam((0.42, 0.42, 0.10), 0.06, DARK), (s * 3.4, 4.9, 0.08))
        part.put("gloss", lathe([(0.28, 0.0), (0.0, 0.08)], (0.20, 0.02, 0.02), 14), (s * 3.4, 4.9, 0.16), quat(0, -90))
    # High enough to hide the open gate.
    part.put("plaster", beam((GATE, 2.25, 0.2), 0.06, (0.50, 0.47, 0.52), step=3), (0, 6.45, -0.16))
    part.put("plain", quad(2.45, 2.1, (0.006, 0.007, 0.012)), (0, 2.1, -0.9))
    sign(part, "TRAM DOES NOT STOP", 0.62, GOLD_GLOW, (0, 6.35, 0.10), NIGHT, RED_GLOW)
    place(art, part, (x, 0, 0), turn)
    lamps.append(((x + 4 * math.sin(math.radians(turn)), 4.5, 0), (1.0, 0.55, 0.25), 24, 13))


SKY_SIGNS = {8: ("BINGO", GOLD_GLOW), 17: ("SPA-ISH", CYAN_GLOW), 27: ("GRAND-ISH", PINK_GLOW), 38: ("SLEEP", VIOLET_GLOW), 50: ("BUFFET", RED_GLOW)}


def skyline(far):
    """Bigger hotels behind these, paler the farther away, and their lights."""
    r = random.Random(8)
    for i in range(66):
        t = 2 * math.pi * (i + r.uniform(-0.3, 0.3)) / 66
        step = 0 if i in SKY_SIGNS else r.choice((0, 1, 1, 2, 2))
        away = (150, 215, 300)[step] + r.uniform(-14, 14)
        x, z = 7 + away * math.sin(t) * 1.12, away * math.cos(t)
        if abs(math.degrees(math.atan2(x, z)) + 90) < 9:
            continue  # leaves the west open, where the glow is
        w, h, d = r.uniform(6, 12), r.uniform(10, 21) + step * 9, r.uniform(6, 9)
        air = (0.35, 0.58, 0.76)[step]
        color = tuple(c * (1 - air) + a * air for c, a in zip(shade(r.choice(WALLS), 0.30), (0.060, 0.070, 0.165)))
        part = Art(5)
        # Narrower towards the top, one or two times.
        levels = r.choice(((1.0,), (0.7, 1.0), (0.55, 0.8, 1.0)))
        under = 0.0
        for k, level in enumerate(levels):
            wide = w * (1 - 0.24 * k)
            part.put("plain", beam((wide, h * (level - under), d * (1 - 0.2 * k)), 0.1, color), (0, h * (level + under), 0))
            face, y = d * (1 - 0.2 * k) + 0.05, max(9.0, 2 * h * under + 1.5)
            while y < 2 * h * level - 1.2:  # lights in rows, as long as a corridor or a room
                at = -wide + 0.9
                while at < wide - 1.4:
                    long = r.choice((0.45, 0.45, 1.0, 2.2))
                    if r.random() < 0.40 and at + 2 * long < wide - 0.4:
                        c = shade(r.choice((INSIDE, INSIDE, shade(HOT, 0.4), shade(ICE, 0.35))), r.uniform(0.5, 1.3) * (1 - 0.6 * air))
                        part.put("glow", quad(long, 0.55, c), (at + long, y, face))
                    at += 2 * long + 0.7
                y += 2.7
            under = level
        glow = shade(r.choice((PINK_GLOW, CYAN_GLOW, GOLD_GLOW, VIOLET_GLOW, RED_GLOW)), 0.9 * (1 - 0.5 * air))
        kind = r.random()
        if i in SKY_SIGNS:
            words, glow = SKY_SIGNS[i]
            size = min(7.0, 2 * w / (0.72 * len(words)))
            letters = text(words, size, 0.0, shade(glow, 0.9), 1.1)
            half = width(letters) / 2
            part.put("glow", letters, (0, 2 * h + size * 0.6 + 0.4, d))
            for at in (0.1, 1.15):
                part.put("plain", beam((half + 0.4, 0.14, 0.14), 0.0, shade(color, 0.6)), (0, 2 * h + size * at + 0.2, d - 0.3))
            for k in range(5):
                part.put("plain", beam((0.14, size * 0.6 + 0.2, 0.14), 0.0, shade(color, 0.6)), (half * (k / 2 - 1), 2 * h + size * 0.6, d - 0.3))
        elif kind < 0.25:
            for s in (-1, 1):
                part.put("glow", beam((0.14, h * levels[0] * 0.8, 0.1), 0.0, glow), (s * (w - 0.2), h * levels[0] * 1.15, d + 0.1))
        elif kind < 0.45:
            part.put("glow", beam((w * (1 - 0.24 * (len(levels) - 1)), 0.22, 0.1), 0.0, glow), (0, 2 * h - 0.4, d + 0.1))
        elif kind < 0.65:  # a mast with a red light, for the planes
            part.put("plain", beam((0.12, 4, 0.12), 0.0, color), (0, 2 * h + 4, 0))
            part.put("glow", ball(0.45, RED_GLOW, sides=6), (0, 2 * h + 8, 0))
        place(far, part, (x, 0, z), math.degrees(math.atan2(-x, -z)))
    # A wheel far off, so that one knows which town this is.
    wheel, c = Art(5), (-165, 26, 118)
    for i in range(3):
        neon(wheel, circle(0, 0, 0, 19 - i * 4, n=40), (shade(PINK_GLOW, 0.5), shade(GOLD_GLOW, 0.45), shade(CYAN_GLOW, 0.4))[i], 0.35, sides=4)
    for i in range(12):
        a = math.radians(30 * i)
        neon(wheel, [(0, 0, 0), (19 * math.cos(a), 19 * math.sin(a), 0)], shade(HOT, 0.22), 0.16, sides=3)
    place(far, wheel, c, 125)


def strings(art):
    """Lights across the street, from house to house."""
    for x, z0, z1, y0, y1, colors in ((-20, -16, 24, 8.0, 10.0, HOT), (13, -19, 18, 8.4, 6.4, HOT), (28, 18, -20, 6.4, 8.6, PINK_GLOW)):
        art.put("paint", tube([(x, y0 - 0.3, z0), (x, y0, z0)], 0.05, STEEL, 5))
        bulbs(art, (x, y0, z0), (x + 2, y1, z1), 1.0, 15, colors)


# ── What moves ─────────────────────────────────────────────────────────────


def tram(x=12.0, sign="NOT STOPPING", empty=False):
    """As long and wide as its body in the game. The origin is its middle, on the street.
    `x`: half its length. `empty`: nobody drives it, and nobody rides."""
    art = Art(33)
    y, z = 1.65, 1.25
    low = 0.15
    cream, red = (0.86, 0.78, 0.62), (0.62, 0.06, 0.05)
    # Its nose bends in a little towards the top.
    side = [(-x, low), (x, low), (x, low + 1.35), (x - 0.35, low + 2 * y - 0.45), (x - 0.75, low + 2 * y), (-x + 0.75, low + 2 * y),
            (-x + 0.35, low + 2 * y - 0.45), (-x, low + 1.35)]
    for s in (-1, 1):
        for y0, y1, color in ((low, 0.55, DARK), (0.55, 1.30, red), (1.30, 1.42, MUSTARD), (1.42, 2.75, (0.10, 0.10, 0.12)), (2.75, 3.45, cream)):
            inset = 0.0 if y1 <= 1.5 else 0.35 * (min(y1, 3.0) - 1.5) / 1.5
            art.put("gloss", beam((x - inset, (y1 - y0) / 2, 0.03), 0.01, color, step=2), (0, (y0 + y1) / 2, s * (z - 0.03)))
        windows = round(x - 1.0)
        for i in range(windows):
            at = 1.0 - windows + i * 2.0
            art.put("glow", beam((0.84, 0.50, 0.012), 0.004, shade(INSIDE, 1.2)), (at, 2.10, s * (z - 0.002)))
            if i % 3 != 1 and not empty:
                guest(art, (at + 0.3, 1.98, s * (z + 0.014)), 0 if s > 0 else 180, 0.95)
        art.put("glow", tube([(-x + 0.8, 2.92, s * z), (x - 0.8, 2.92, s * z)], 0.035, GOLD_GLOW, 5, caps=False))
        art.put("glow", text("COSTA CARCADE LINE 1", 0.36, 0.0, HOT), (0, 3.14, s * (z + 0.0)), quat(0 if s > 0 else 180))
    art.put("gloss", beam((x - 0.75, 0.05, z - 0.02), 0.04, shade(cream, 0.8), step=2), (0, low + 2 * y - 0.05, 0))
    art.put("metal", beam((3.0, 0.14, 0.7), 0.05, STEEL), (0, low + 2 * y + 0.12, 0))
    art.put("metal", tube([(-1.5, low + 2 * y + 0.2, 0), (0.6, 4.6, 0), (-0.4, 5.9, 0)], 0.05, STEEL, 6))
    art.put("metal", tube([(-0.4, 5.9, -0.8), (-0.4, 5.9, 0.8)], 0.04, STEEL, 6))
    for e in (-1, 1):  # both ends are fronts
        turn = quat(90 * e)
        face = Art(3)
        face.put("gloss", beam((z, 0.45, 0.06), 0.05, red), (0, 0.90, x - 0.06))
        face.put("paint", beam((z, 0.20, 0.08), 0.03, DARK), (0, 0.36, x - 0.07))
        for i in range(8):
            face.put("paint", beam((z / 8 - 0.01, 0.10, 0.01), 0.004, (MUSTARD, DARK)[i % 2]), (-z + z * (i + 0.5) / 4, 0.36, x + 0.005))
        slant = Mesh()
        slant.face([(-z + 0.04, 1.36, x), (z - 0.04, 1.36, x), (z - 0.10, 2.85, x - 0.33), (-z + 0.10, 2.85, x - 0.33)], shade(WARM, 0.30))
        face.put("glow", slant)
        if not empty:
            face.put("plain", ball(0.18, NIGHT, sides=8), (0.0, 2.05, x - 0.10))  # the driver looks straight ahead
            face.put("plain", beam((0.30, 0.22, 0.02), 0.01, NIGHT), (0.0, 1.68, x - 0.05))
        roof = Mesh()
        roof.face([(-z, 2.85, x - 0.33), (z, 2.85, x - 0.33), (z, low + 2 * y, x - 0.75), (-z, low + 2 * y, x - 0.75)], cream)
        face.put("gloss", roof)
        face.put("glow", text(sign, 0.30, 0.0, GOLD_GLOW), (0, 3.08, x - 0.44), quat(0, 42))
        for s in (-1, 1):
            face.put("glow", lathe([(0.20, 0.0), (0.0, 0.07)], ICE, 16), (s * 0.82, 0.95, x + 0.005), quat(0, -90))
            face.put("metal", lathe([(0.25, 0.0), (0.20, 0.03)], (0.8, 0.8, 0.82), 16), (s * 0.82, 0.95, x + 0.0), quat(0, -90))
        face.put("glow", lathe([(0.26, 0.0), (0.0, 0.10)], ICE, 16), (0, 0.98, x + 0.005), quat(0, -90))
        for name, mesh in face.surfaces.items():
            art[name].add(mesh, (0, 0, 0), turn)
    return art


def gate():
    """The shutter in front of a tunnel, looking along +Z. It goes up for the tram."""
    art = Art(34)
    for i in range(14):
        art.put("metal", beam((2.05, 0.145, 0.03), 0.02, (0.58, 0.60, 0.66) if i % 4 else MUSTARD), (0, 0.15 + i * 0.30, 0))
    return art


def signals(masts):
    """Everything red that goes on when it comes."""
    art = Art(35)
    for x, z in masts:  # a lamp for each way, over the rails
        for turn in (90, -90):
            art.put("glow", lathe([(0.30, 0.0), (0.0, 0.12)], RED_GLOW, 14), (x + (0.10 if turn > 0 else -0.10), 5.55, z * 0.35), pointing(turn))
    for s in (-1, 1):
        art.put("glow", beam(((EAST - WEST) / 2, 0.012, 0.15), 0.0, RED_GLOW), ((EAST + WEST) / 2, 0.016, s * (RAILS + 0.16)))
        for x, turn in ((WEST, 90), (EAST, -90)):
            way = 1 if turn > 0 else -1
            art.put("glow", lathe([(0.28, 0.0), (0.0, 0.12)], RED_GLOW, 14), (x + way * 0.30, 4.9, s * 3.4), pointing(turn))
    return art


# ── Which piece is drawn how ───────────────────────────────────────────────


class Strip:
    def __init__(self):
        layout = neon_mile.build()
        art, far, lamps, masts = Art(5), Art(), [], []
        self.art, self.far, self.lamps, self.masts = art, far, lamps, masts
        plants = 0
        for piece in layout.pieces:
            tag, (x, y, z) = piece.tag, piece.half
            if tag == "street":
                ground(art, piece)
                if x > 15 and (piece.position[0] > 0 or z > 30):
                    quays(art, piece)
            elif tag == "strip_bridge":
                ground(art, piece)
                art.put("concrete", beam((x, y, z), 0.02, (0.6, 0.58, 0.6), step=3, faces="yzZ"), frame=piece)
            elif tag == "footbridge":
                top(art, piece, "planks", OLD_WOOD)
                art.put("planks", beam((x, y, z), 0.02, (0.42, 0.36, 0.32), step=3, faces="yzZ"), frame=piece)
                for s in (-1, 1):
                    neon(art, [(-x, y - 0.3, s * (z + 0.05)), (x, y - 0.3, s * (z + 0.05))], PINK_GLOW, 0.06, piece)
            elif tag == "pool":
                concrete_box(art, piece, (0.52, 0.80, 0.80))
            elif tag == "pool_end":
                ramp(art, piece, "concrete", (0.56, 0.84, 0.84), None)
            elif tag == "parapet":
                low_wall(art, piece, CORAL, CYAN_GLOW)
            elif tag == "park_floor":
                park_floor(art, piece)
            elif tag == "park_column":
                park_column(art, piece)
            elif tag in ("park_ramp", "casino_ramp", "skyway_down"):
                slope(art, piece)
            elif tag == "ramp_foot":
                ramp(art, piece, "asphalt", (1.0, 1.0, 1.0), None)
            elif tag == "park_rail":
                low_wall(art, piece, MUSTARD)
            elif tag == "big_ramp":
                ramp(art, piece, "paint", shade(CORAL, 0.7), CREAM)
            elif tag == "kicker":
                ramp(art, piece, "planks", OLD_WOOD, CREAM)
            elif tag == "bank":
                ramp(art, piece, "concrete", (0.8, 0.78, 0.82), None)
                neon(art, [(-x, y - 0.06, z - 0.05), (x, y - 0.06, z - 0.05)], VIOLET_GLOW, 0.06, piece)
            elif tag == "skyway":
                skyway(art, piece)
            elif tag == "skyway_end":
                skyway_end(art, piece)
            elif tag == "skyway_rail":
                guard_rail(art, piece)
            elif tag == "pillar":
                pillar(art, piece)
            elif tag == "diner":
                diner(art, piece)
            elif tag == "canopy":
                canopy(art, piece)
            elif tag == "pumps":
                pumps(art, piece)
            elif tag in ("casino_roof", "chapel_roof"):
                concrete_box(art, piece, (0.70, 0.62, 0.66) if tag == "casino_roof" else (0.85, 0.78, 0.82))
            elif tag == "casino_wall":
                art.put("plaster", beam(piece.half, 0.04, (1.0, 0.16, 0.18), step=2.5), frame=piece)
            elif tag == "chapel_wall":
                art.put("plaster", beam(piece.half, 0.04, (1.0, 0.74, 0.82), step=2.5), frame=piece)
            elif tag == "casino_column":
                art.put("paint", lathe([(x, -y), (x, -y + 0.5), (x * 0.8, -y + 0.6), (x * 0.8, y - 0.3), (x, y - 0.2), (x, y)],
                                       sides=14, colors=(MUSTARD, MUSTARD, WHITE, MUSTARD, MUSTARD)), frame=piece)
            elif tag == "fountain":
                fountain(art, piece, lamps)
            elif tag == "planter":
                planter(art, piece, plants % 2)
                px, _, pz = piece.position
                if plants % 2:  # a palm, lit from its pot
                    lamps.append(((px + 0.9, 1.4, pz + 0.9), (1.0, 0.45, 0.55), 5, 9))
                else:  # a street lamp
                    masts.append((px, pz))
                    lamps.append(((px, 6.4, pz), (1.0, 0.60, 0.28), 170, 20))
                plants += 1
            elif tag == "die":
                die(art, piece)
            elif tag not in ("edge", "sky", "tower", "motel"):
                raise ValueError(f"nobody draws a {tag}")
        rails(art)
        markings(art)
        park(art)
        casino(art, lamps)
        tower(art, lamps)
        motel(art, lamps)
        pool(art, lamps)
        chapel(art, lamps)
        town(art, lamps)
        portal(art, WEST + 0.12, 90, lamps)
        portal(art, EAST - 0.12, -90, lamps)
        strings(art)
        skyline(far)
        # The wire over the rails.
        art.put("paint", tube([(WEST, 6.0, 0), (EAST, 6.0, 0)], 0.018, DARK, 4, caps=False))
        lamps += [((24, 3.9, -27), (0.80, 0.90, 1.0), 70, 16), ((-4, 3.6, -21), (1.0, 0.30, 0.40), 20, 14), ((-4, 3.0, -37), (1.0, 0.40, 0.40), 26, 12),
                  ((-54, 2.6, -36), (0.70, 0.88, 1.0), 65, 19), ((-38, 2.6, -36), (0.70, 0.88, 1.0), 65, 19),
                  ((-54, 6.6, -36), (0.70, 0.88, 1.0), 40, 17), ((-38, 6.6, -36), (0.70, 0.88, 1.0), 40, 17), ((-46, ROOF + 3.5, -26), (1.0, 0.30, 0.55), 30, 14),
                  ((-32, ROOF + 3, -23), (0.2, 0.8, 1.0), 30, 14), ((14, SKYWAY_Y + 2.5, SKYWAY_Z), (0.3, 0.85, 1.0), 20, 13)]
