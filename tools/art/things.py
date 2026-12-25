"""What lies about, flies, and burns: loose things, pickups, shots and effects."""

import math
import random

from bundle import Mesh, ball, unit
from kit import Art, beam, grid, lathe, occlude, shade, text, tube
from layout import quat
from pier import CORAL, CREAM, CYAN_GLOW, DARK, GOLD_GLOW, MUSTARD, NAVY, PINK_GLOW, RED_GLOW, STEEL, TEAL, WHITE

RED, GREEN, SILVER, ORANGE, BLUE = (1.0, 0.10, 0.04), (0.16, 1.0, 0.22), (0.72, 0.80, 0.95), (1.0, 0.36, 0.03), (0.10, 0.55, 1.0)
PINK, YELLOW, PURPLE, AQUA = (1.0, 0.16, 0.42), (1.0, 0.66, 0.20), (0.34, 0.14, 1.0), (0.20, 1.0, 0.80)
GUM = (0.95, 0.20, 0.42)


# ── Loose things: as big as their bodies in app/src/sim/arena.c ────────────


def crate():
    art, h = Art(1), 0.55
    art.put("planks", beam((h - 0.03, h - 0.03, h - 0.03), 0.01, (0.80, 0.74, 0.66)))
    for a in range(3):
        for i in (-1, 1):
            for j in (-1, 1):
                size, at = [0.055, 0.055, 0.055], [0, 0, 0]
                size[a] = h
                at[(a + 1) % 3], at[(a + 2) % 3] = i * (h - 0.055), j * (h - 0.055)
                art.put("planks", beam(tuple(size), 0.012, (1.0, 0.95, 0.88), i + j + a), tuple(at))
    for turn in (0, 90, 180, 270):
        art.put("planks", beam((0.05, 0.62, 0.02), 0.008, (0.95, 0.9, 0.84), turn), (0, 0, h - 0.028) if turn == 0 else rotated(turn, h - 0.028),
                mix_turn(turn, 45))
    return art


def rotated(turn, far):
    a = math.radians(turn)
    return (far * math.sin(a), 0, far * math.cos(a))


def mix_turn(yaw, roll):
    return quat(yaw, 0, roll)


def barrel():
    art, r, h = Art(2), 0.38, 0.55
    side = [(0.0, -h), (r - 0.03, -h), (r - 0.02, -h + 0.02), (r - 0.03, -h + 0.05), (r - 0.03, -0.22), (r, -0.19), (r - 0.03, -0.16),
            (r - 0.03, 0.16), (r, 0.19), (r - 0.03, 0.22), (r - 0.03, h - 0.05), (r - 0.02, h - 0.02), (r - 0.03, h), (r - 0.05, h - 0.03), (0.0, h - 0.03)]
    bands = lambda b, k: (0.55, 0.06, 0.03) if not 6 <= b <= 7 else (0.80, 0.52, 0.10)
    art.put("paint", lathe(side, sides=20, colors=bands))
    art.put("paint", lathe([(0.05, h - 0.03), (0.05, h - 0.005), (0.0, h - 0.005)], STEEL, 8), (0.2, 0, 0))
    return art


def beach_ball():
    # Faded by the sun: what one looks for on the deck are the pickups.
    colors = ((0.66, 0.62, 0.55), (0.46, 0.20, 0.16), (0.66, 0.62, 0.55), (0.18, 0.28, 0.35), (0.66, 0.62, 0.55), (0.52, 0.38, 0.18))
    mesh, r, sides, rows = Mesh(), 0.8, 30, 16
    at = lambda i, j: (math.sin(math.pi * j / rows) * math.sin(2 * math.pi * i / sides), math.cos(math.pi * j / rows),
                       math.sin(math.pi * j / rows) * math.cos(2 * math.pi * i / sides))
    for j in range(rows):
        for i in range(sides):
            corners = [at(i, j + 1), at(i + 1, j + 1), at(i + 1, j), at(i, j)]
            corners = corners[:3] if j == 0 else ([corners[0], corners[2], corners[3]] if j == rows - 1 else corners)
            color = (0.66, 0.62, 0.55) if j in (0, rows - 1) else colors[i * 6 // sides]
            mesh.face([tuple(c * r for c in p) for p in corners], color, corners)
    return mesh


def bin_():
    art, r, h = Art(3), 0.30, 0.5
    art.put("paint", lathe([(0.0, -h), (r - 0.05, -h), (r - 0.02, h - 0.12), (r, h - 0.12), (r, h - 0.04), (r - 0.04, h), (r - 0.09, h - 0.05), (0, h - 0.10)],
                           sides=16, colors=lambda b, k: DARK if b > 5 else shade(TEAL, 0.8 if k % 2 and b == 1 else 1.0)))
    art.put("paint", lathe([(r - 0.028, 0.05), (r - 0.024, 0.18)], CREAM, 16))
    return art


# ── Shots and pickups ──────────────────────────────────────────────────────


def rocket(color, size=1.0):
    """Flies towards +Z."""
    art, k = Art(4), size
    turn = quat(0, -90)
    art.put("metal", lathe([(0.0, -0.34 * k), (0.055 * k, -0.34 * k), (0.08 * k, -0.28 * k), (0.085 * k, 0.12 * k), (0.085 * k, 0.16 * k)], (0.75, 0.74, 0.70), 14), (0, 0, 0), turn)
    art.put("bright", lathe([(0.088 * k, 0.12 * k), (0.085 * k, 0.24 * k), (0.05 * k, 0.36 * k), (0.0, 0.42 * k)], color, 14), (0, 0, 0), turn)
    art.put("bright", lathe([(0.089 * k, -0.12 * k), (0.089 * k, -0.06 * k)], color, 14), (0, 0, 0), turn)
    for i in range(4):
        a = i * 90 + 45
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        art.put("metal", beam((0.09 * k, 0.008 * k, 0.09 * k), 0.003, (0.25, 0.25, 0.27)), (c * 0.13 * k, s * 0.13 * k, -0.26 * k), quat(0, 0, a))
    return art


def flame(art, color):
    art.put("glow", lathe([(0.0, -0.75), (0.05, -0.55), (0.075, -0.40), (0.05, -0.33), (0.0, -0.33)], (1.0, 0.55, 0.18), 10), (0, 0, 0), quat(0, -90))
    # A streak in the nose's colour, so that one sees it coming from across the pier.
    art.put("glow", tube([(0, 0, -0.45), (0, 0, -1.0), (0, 0, -3.6)], [0.03, 0.10, 0.004], color, 8))


def pinball(r=0.42):
    art = Art(5)
    art.put("chrome", ball(r, (0.95, 0.95, 0.97), sides=28))
    return art


def gum_ball(r=0.22):
    art = Art(11)
    art.put("bright", ball(r, GUM, sides=20))
    return art


def blob(radius, height, seed, color=GUM, sides=36, lobes=5):
    """A sticky puddle: thick rounded edge, a dent in the middle, never quite round."""
    dice, mesh = random.Random(seed), Mesh()
    waves = [(k, dice.uniform(0.03, 0.13), dice.uniform(0, 6.28)) for k in range(2, 2 + lobes)]
    edge = lambda a: radius * (0.82 + sum(s * math.sin(k * a + p) for k, s, p in waves) * 0.8)
    profile = [(1.0, 0.0), (1.0, 0.55), (0.94, 0.95), (0.84, 1.0), (0.62, 0.62), (0.34, 0.55), (0.12, 0.9), (0.0, 0.95)]
    at = lambda i, k: (edge(2 * math.pi * i / sides) * profile[k][0] * math.sin(2 * math.pi * i / sides), height * profile[k][1],
                       edge(2 * math.pi * i / sides) * profile[k][0] * math.cos(2 * math.pi * i / sides))
    for i in range(sides):
        for k in range(len(profile) - 1):
            corners = [at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k + 1)]
            normals = [unit((p[0] * n, 1.0, p[2] * n)) for p, n in zip(corners, (3 / radius, 3 / radius, *(([1.2 / radius] * 2) if k < 3 else [-0.3 / radius] * 2)))]
            if k == len(profile) - 2:
                corners, normals = corners[:3], normals[:3]
            mesh.face(corners, shade(color, 0.85 + 0.15 * profile[k][1]), normals)
    return mesh


def gum_patch():
    art = Art(12)
    art.put("bright", blob(2.1, 0.17, 3))
    for x, z, r in ((0.7, 0.5, 0.50), (-0.8, 0.2, 0.65), (0.1, -0.9, 0.46), (0.3, 1.2, 0.34), (-0.4, 1.0, 0.30)):
        art.put("bright", ball(r, GUM, sides=16), (x, 0.02 - r * 0.72, z))
    return art


def gum_on_wheels():
    """Under a car that is stuck: a puddle at each wheel, and threads up to it."""
    art = Art(13)
    for i, (x, z) in enumerate(((0.86, 1.45), (-0.86, 1.45), (0.86, -1.40), (-0.86, -1.40))):
        art.put("bright", blob(0.72, 0.10, 20 + i, sides=24), (x, 0.0, z))
        for k in range(6):
            a = k * 1.047 + i
            foot = (x + 0.52 * math.sin(a), 0.03, z + 0.52 * math.cos(a))
            top = (x + 0.10 * math.sin(a), 0.36, z + 0.26 * math.cos(a))
            middle = tuple((p + q) / 2 for p, q in zip(foot, top))
            art.put("bright", tube([foot, middle, top], [0.075, 0.022, 0.05], GUM, 7))
    return art


def zigzag():
    """The sign for lightning, cut from a plate."""
    art = Art(14)
    outline = [(0.10, 0.44), (-0.24, -0.02), (-0.04, -0.02), (-0.12, -0.44), (0.24, 0.08), (0.04, 0.08), (0.24, 0.44)]
    # Two halves without inward corners.
    for part in ([(0.10, 0.44), (-0.24, -0.02), (0.04, 0.08), (0.24, 0.44)], [(-0.24, -0.02), (-0.04, -0.02), (0.04, 0.08)],
                 [(-0.04, -0.02), (-0.12, -0.44), (0.24, 0.08), (0.04, 0.08)]):
        mesh = Mesh()
        mesh.face([(x, y, 0.06) for x, y in part], YELLOW)
        mesh.face([(x, y, -0.06) for x, y in reversed(part)], YELLOW)
        art.put("bright", mesh)
    rim = Mesh()
    for (ax, ay), (bx, by) in zip(outline, outline[1:] + outline[:1]):
        rim.face([(ax, ay, -0.06), (bx, by, -0.06), (bx, by, 0.06), (ax, ay, 0.06)], shade(YELLOW, 0.55))
    art.put("bright", rim)
    return art


def remote():
    """A puck with a lamp on it. +Y points away from what it sticks to."""
    art, dark = Art(15), (0.10, 0.10, 0.12)
    art.put("metal", lathe([(0.0, -0.02), (0.30, -0.02), (0.33, 0.03), (0.30, 0.12), (0.20, 0.17), (0.0, 0.17)], dark, 24))
    art.put("bright", lathe([(0.332, 0.035), (0.306, 0.11)], PURPLE, 24))
    for i in range(3):
        a = math.radians(i * 120)
        art.put("metal", beam((0.05, 0.02, 0.09), 0.01, (0.7, 0.7, 0.72)), (0.34 * math.sin(a), 0.0, 0.34 * math.cos(a)), quat(i * 120))
    art.put("glow", ball(0.115, (1.0, 0.03, 0.02), sides=14), (0, 0.19, 0))
    return art


def skyrocket(size=1.0):
    """The kind one lights and runs away from. Flies towards +Z."""
    art, k = Art(16), size
    turn = quat(0, -90)
    stripes = lambda b, i: AQUA if (i // 3) % 2 else (0.95, 0.94, 0.90)
    art.put("bright", lathe([(0.0, -0.22 * k), (0.11 * k, -0.22 * k), (0.11 * k, 0.16 * k)], sides=18, colors=stripes), (0, 0, 0), turn)
    art.put("bright", lathe([(0.15 * k, 0.15 * k), (0.0, 0.42 * k)], (0.95, 0.10, 0.10), 18), (0, 0, 0), turn)
    art.put("metal", beam((0.014 * k, 0.014 * k, 0.42 * k), 0.003, (0.62, 0.45, 0.28)), (0, -0.12 * k, -0.36 * k))
    return art


def three(make):
    """A bunch of them, nose up."""
    art = Art(17)
    for i in range(3):
        a = math.radians(i * 120)
        for name, mesh in make().surfaces.items():
            art.put(name, mesh, (0.13 * math.sin(a), 0.04 * i, 0.13 * math.cos(a)), quat(0, -90))
    return art


def lightning(seed, long=3.0):
    """One crooked piece from Z = 0 to `long`; the next one starts where it ends."""
    dice, art = random.Random(seed), Art(18)
    points = [(0.0, 0.0, 0.0)]
    for i in range(1, 7):
        points.append((dice.uniform(-0.26, 0.26), dice.uniform(-0.26, 0.26), long * i / 7))
    points.append((0.0, 0.0, long))
    art.put("glow", tube(points, 0.030, (0.72, 0.82, 1.0), 5, caps=False))
    art.put("glow", tube(points, [0.030 + 0.02 * dice.random() for _ in points], (0.30, 0.42, 1.0), 5, caps=False), (0.03, 0.03, 0))
    for i in (2, 4):
        x, y, z = points[i]
        way = (dice.uniform(-0.5, 0.5), dice.uniform(-0.5, 0.5))
        art.put("glow", tube([(x, y, z), (x + way[0] * 0.6, y + way[1] * 0.4, z + 0.25), (x + way[0], y + way[1], z + 0.6)], [0.018, 0.012, 0.002], (0.45, 0.58, 1.0), 4))
    return art["glow"]


ROPE_LONG, CHAIN_LONG = 48.0, 6.0  # m, as the game's greatest distances
WAVE_FAR = 32.5  # as far as it rolls, and how far the whirlpool pulls: app/src/sim/tuning.h
POOL_REACH = 16.0


def rope():
    """Two strands around each other, along +Z."""
    mesh = Mesh()
    steps = 160
    for side in (0, math.pi):
        points = [(0.028 * math.cos(i * 1.5 + side), 0.028 * math.sin(i * 1.5 + side), ROPE_LONG * i / steps) for i in range(steps + 1)]
        mesh.add(tube(points, 0.036, (0.42, 0.32, 0.18) if side else (0.32, 0.23, 0.12), 5))
    return mesh


def chain():
    """Links in turn upright and flat."""
    mesh, links = Mesh(), 34
    pitch = CHAIN_LONG / links
    for i in range(links):
        ring = []
        for k in range(10):
            a = 2 * math.pi * k / 9
            ring.append((0.072 * math.sin(a), 0.0, pitch * (i + 0.5) + pitch * 0.72 * math.cos(a)))
        if i % 2:
            ring = [(y, x, z) for x, y, z in ring]
        mesh.add(tube(ring, 0.024, (0.20, 0.19, 0.19), 5, caps=False))
    return mesh


def wrecking_ball(r=0.72):
    art, dark = Art(19), (0.10, 0.10, 0.11)
    art.put("metal", ball(r, dark, sides=28))
    art.put("bright", lathe([(r * 1.004, -0.09), (r * 1.012, 0.0), (r * 1.004, 0.09)], (0.95, 0.60, 0.05), 32))
    art.put("metal", lathe([(0.20, r * 0.94), (0.22, r * 1.06), (0.13, r * 1.12), (0.0, r * 1.12)], (0.30, 0.29, 0.28), 18))
    return art


def harpoon():
    """Flies towards +Z: a shaft, a head and two barbs."""
    art, steel = Art(20), (0.72, 0.73, 0.76)
    art.put("metal", tube([(0, 0, -0.75), (0, 0, 0.35)], 0.045, (0.32, 0.33, 0.36), 10))
    art.put("metal", lathe([(0.10, 0.30), (0.085, 0.42), (0.0, 0.80)], steel, 10), (0, 0, 0), quat(0, -90))
    for i in range(3):
        a = i * 2 * math.pi / 3
        x, y = math.sin(a), math.cos(a)
        art.put("metal", tube([(0.06 * x, 0.06 * y, 0.46), (0.22 * x, 0.22 * y, 0.20), (0.27 * x, 0.27 * y, 0.05)], [0.045, 0.035, 0.008], steel, 7))
    art.put("bright", lathe([(0.055, -0.62), (0.075, -0.60), (0.075, -0.44), (0.055, -0.42)], (0.0, 0.42, 0.85), 12), (0, 0, 0), quat(0, -90))
    return art


def wave(whole):
    """A breaking wave in a ring, `whole` metres from its middle, rolling outwards."""
    side = [(-5.6, 0.02), (-4.0, 0.10), (-2.7, 0.34), (-1.6, 0.80), (-0.8, 1.32), (-0.2, 1.66), (0.3, 1.74), (0.68, 1.56), (0.74, 1.28), (0.48, 1.12), (0.24, 0.76), (0.28, 0.32), (0.70, 0.0)]
    mesh, sides, n = Mesh(), 72, len(side)
    for k in range(sides + 1):
        a = 2 * math.pi * k / sides
        for i, (out, y) in enumerate(side):
            before, after = side[max(i - 1, 0)], side[min(i + 1, n - 1)]
            slope = unit((before[1] - after[1], after[0] - before[0], 0))
            mesh.positions.append(((whole + out) * math.sin(a), y, (whole + out) * math.cos(a)))
            mesh.normals.append((slope[0] * math.sin(a), slope[1], slope[0] * math.cos(a)))
            mesh.uvs.append((k / sides, i / (n - 1))), mesh.colors.append((1, 1, 1))
    for k in range(sides):
        for i in range(n - 1):
            a, b = k * n + i, (k + 1) * n + i
            mesh.indices += [a, b, b + 1, a, b + 1, a + 1]
    return mesh


def pool(reach):
    """A whirlpool: a bank of water around a hollow, `reach` metres wide. uv: around, and
    outwards."""
    side = [(0.0, 0.05), (0.05, 0.05), (0.12, 0.09), (0.22, 0.19), (0.34, 0.33), (0.47, 0.46), (0.60, 0.53), (0.73, 0.47), (0.86, 0.26), (1.0, 0.02)]
    mesh, sides, n = Mesh(), 48, len(side)
    for k in range(sides + 1):
        a = 2 * math.pi * k / sides
        for i, (out, y) in enumerate(side):
            before, after = side[max(i - 1, 0)], side[min(i + 1, n - 1)]
            slope = unit((before[1] - after[1], (after[0] - before[0]) * reach, 0))
            mesh.positions.append((out * reach * math.sin(a), y, out * reach * math.cos(a)))
            mesh.normals.append((slope[0] * math.sin(a), slope[1], slope[0] * math.cos(a)))
            mesh.uvs.append((k / sides, out)), mesh.colors.append((1, 1, 1))
    for k in range(sides):
        for i in range(n - 1):
            a, b = k * n + i, (k + 1) * n + i
            mesh.indices += [a, a + 1, b + 1, a, b + 1, b]
    return mesh


def pip():
    """A lemon seed with a will of its own. Flies towards +Z."""
    art = Art(21)
    art.put("bright", lathe([(0.0, -0.22), (0.085, -0.15), (0.125, -0.02), (0.10, 0.12), (0.04, 0.22), (0.0, 0.25)], (1.0, 0.84, 0.30), 14), (0, 0, 0), quat(0, -90))
    return art


def slot_machine():
    """One armed, and fatter than life."""
    art, body, trim = Art(22), (0.09, 0.03, 0.16), (1.0, 0.72, 0.16)
    art.put("bright", beam((0.52, 0.62, 0.36), 0.06, body))
    art.put("gold", beam((0.44, 0.24, 0.03), 0.01, trim), (0, 0.06, 0.185))
    for x in (-0.135, 0, 0.135):
        art.put("glow", beam((0.115, 0.19, 0.02), 0.005, (1.0, 0.92, 0.75)), (x, 0.06, 0.200))
        art.put("bright", ball(0.036, (0.9, 0.05, 0.08), sides=10), (x, 0.06, 0.212))
    art.put("gold", beam((0.34, 0.07, 0.10), 0.02, trim), (0, -0.20, 0.19))
    art.put("glow", ball(0.09, (1.0, 0.20, 0.60), sides=14), (0, 0.36, 0))
    art.put("chrome", tube([(0.27, -0.02, 0), (0.36, 0.0, 0), (0.38, 0.30, 0)], 0.026, (0.9, 0.9, 0.92), 8))
    art.put("bright", ball(0.062, (0.95, 0.10, 0.08), sides=14), (0.38, 0.33, 0))
    return art


def pickup(color, thing, size=1.0):
    """What you get, over a ring of light with a beam you see from afar."""
    art = Art(6)
    for name, mesh in thing.surfaces.items():
        mesh.positions = [tuple(v * size for v in p) for p in mesh.positions]
        art.put(name, mesh, (0, 0.06, 0), quat(20, 24))
    art.put("glow", lathe([(0.86, -0.90), (0.86, -0.86), (0.74, -0.86), (0.74, -0.90)], color, 40, sharp=10))
    art.put("glow", lathe([(0.64, -0.90), (0.64, -0.885), (0.60, -0.885)], shade(color, 0.55), 40))
    for i in range(3):
        a = i * 120
        art.put("glow", beam((0.02, 0.07, 0.10), 0.005, color), (0.70 * math.sin(math.radians(a)), -0.80, 0.70 * math.cos(math.radians(a))), quat(a))
    # The light itself stands up from the ring and fades. `glow` is solid, `beam` isn't.
    pillar = Mesh()
    for i in range(20):
        a, b = 2 * math.pi * i / 20, 2 * math.pi * (i + 1) / 20
        at = lambda c, y: (0.62 * math.sin(c), y, 0.62 * math.cos(c))
        pillar.face([at(a, -0.88), at(b, -0.88), at(b, 5.6), at(a, 5.6)], color, [at(a, 0), at(b, 0), at(b, 0), at(a, 0)],
                    uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    art.put("beam", pillar)
    return art


def bolt():
    """A cross with rounded arms."""
    art = Art(7)
    for size in ((0.34, 0.115, 0.10), (0.115, 0.34, 0.10)):
        art.put("bright", beam(size, 0.04, (0.90, 0.05, 0.04)))
    for size in ((0.40, 0.175, 0.07), (0.175, 0.40, 0.07)):
        art.put("metal", beam(size, 0.03, (0.95, 0.94, 0.90)))
    return art


def bottle():
    art = Art(8)
    art.put("bright", lathe([(0.0, -0.36), (0.13, -0.36), (0.15, -0.32), (0.15, 0.12), (0.10, 0.22), (0.05, 0.25)], (0.06, 0.18, 0.90), 18))
    art.put("metal", lathe([(0.152, -0.12), (0.152, 0.02)], WHITE, 18))
    art.put("metal", lathe([(0.05, 0.25), (0.05, 0.30), (0.085, 0.31), (0.085, 0.36), (0.03, 0.38), (0.0, 0.38)], (0.8, 0.8, 0.8), 14))
    art.put("glow", lathe([(0.153, -0.085), (0.153, -0.015)], ORANGE, 18))
    return art


def badge():
    art = Art(9)
    outline = [(0, -0.38), (0.24, -0.16), (0.30, 0.10), (0.28, 0.28), (0, 0.36), (-0.28, 0.28), (-0.30, 0.10), (-0.24, -0.16)]
    for name, k, half, color in (("metal", 1.0, 0.05, (0.9, 0.9, 0.92)), ("bright", 0.80, 0.075, (0.04, 0.30, 0.85))):
        mesh = Mesh()
        points = [(x * k, y * k) for x, y in outline]
        mesh.face([(x, y, half) for x, y in points], color)
        mesh.face([(x, y, -half) for x, y in reversed(points)], color)
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            mesh.face([(ax, ay, -half), (bx, by, -half), (bx, by, half), (ax, ay, half)], shade(color, 0.8))
        art.put(name, mesh)
    return art


def crown():
    art, gold = Art(10), (1.0, 0.70, 0.16)
    n = 40
    points = 5
    top = lambda a: 0.10 + 0.22 * max(0.0, 1 - abs(((a * points / (2 * math.pi)) % 1.0) - 0.5) * 3.2)
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        for r, flip in ((0.40, False), (0.36, True)):
            p = lambda t, y, grow: (r * grow * math.sin(t), y, r * grow * math.cos(t))
            corners = [p(a, -0.12, 1), p(b, -0.12, 1), p(b, top(b), 1.12), p(a, top(a), 1.12)]
            normals = [unit((math.sin(t) * (-1 if flip else 1), 0, math.cos(t) * (-1 if flip else 1))) for t in (a, b, b, a)]
            if flip:
                corners.reverse(), normals.reverse()
            mesh = Mesh()
            mesh.face(corners, gold, normals)
            art.put("gold", mesh)
    art.put("gold", lathe([(0.36, -0.12), (0.42, -0.12), (0.425, -0.05), (0.40, -0.03)], gold, 40))
    for i in range(points):
        a = 2 * math.pi * (i + 0.5) / points
        art.put("gold", ball(0.045, gold, sides=10), (0.45 * math.sin(a), 0.34, 0.45 * math.cos(a)))
        art.put("glow", ball(0.035, (RED_GLOW, CYAN_GLOW)[i % 2], sides=8), (0.42 * math.sin(a), -0.07, 0.42 * math.cos(a)))
    return art


# ── Effects: see shaders.py ────────────────────────────────────────────────


def particles(count, reach, seed, flat=1.0, up=0.0, start=0.0):
    """Squares whose places spread over a ball of radius `reach`; `flat` squashes it,
    `up` keeps them above, `start` keeps the middle free."""
    dice, mesh = random.Random(seed), Mesh()
    for i in range(count):
        while True:
            p = tuple(dice.uniform(-1, 1) for _ in range(3))
            length = math.sqrt(sum(c * c for c in p))
            if start <= length <= 1.0:
                break
        y = abs(p[1]) * up + p[1] * (1 - up)
        at = (p[0] * reach, y * reach * flat, p[2] * reach)
        chance = tuple(dice.random() for _ in range(3))
        base = len(mesh.positions)
        for uv in ((0, 0), (1, 0), (1, 1), (0, 1)):
            mesh.positions.append(at), mesh.uvs.append(uv)
            mesh.normals.append(tuple(c * 2 - 1 for c in chance)), mesh.colors.append(chance)
        mesh.indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    return mesh


def color3(*rgb):
    return ("color3", [float(c) for c in rgb])


# name: count, reach, how they are spread, and the shader's values.
EFFECTS = {
    # A rocket, or a car, going up: fire that turns to smoke, and sparks.
    "fx_blast": [
        (26, 1.9, {"up": 0.6}, dict(size=0.7, size_end=1.75, burst=4.0, rise=2.6, burn=0.42, heat=16.0, alpha=0.85, spread=0.12, drift=0.8)),
        (34, 5.5, {"up": 0.75, "start": 0.3}, dict(size=0.045, size_end=0.02, burst=2.2, rise=2.0, fall=5.0, stretch=7.0, heat=26.0, alpha=1.0, spread=0.1)),
    ],
    # Something small: a bullet that hits, a scrape.
    "fx_spark": [
        (12, 1.1, {"up": 0.7, "start": 0.3}, dict(size=0.022, size_end=0.01, burst=2.0, rise=0.5, fall=1.6, stretch=7.0, heat=22.0, alpha=1.0, spread=0.15)),
        (3, 0.10, {}, dict(size=0.10, size_end=0.45, burst=2.0, rise=0.25, alpha=0.35, spread=0.1)),
    ],
    "fx_muzzle": [(5, 0.16, {}, dict(size=0.16, size_end=0.26, burst=2.0, rise=0.0, burn=1.2, heat=20.0, alpha=0.0, spread=0.0))],
    # Behind a rocket.
    "fx_trail": [(3, 0.22, {}, dict(size=0.16, size_end=0.62, burst=2.0, rise=0.35, burn=0.10, heat=14.0, alpha=0.6, spread=0.1, drift=0.3))],
    # Off the tyres.
    "fx_tyre": [(4, 0.45, {"up": 0.8}, dict(size=0.24, size_end=1.05, burst=2.2, rise=0.7, alpha=0.5, spread=0.15, drift=0.6, tint=color3(0.62, 0.58, 0.55)))],
    "fx_dust": [(6, 1.5, {"up": 1.0, "flat": 0.35}, dict(size=0.30, size_end=1.2, burst=2.6, rise=0.5, alpha=0.5, spread=0.1, drift=0.5, tint=color3(0.62, 0.50, 0.38)))],
    # Into the sea.
    "fx_splash": [(30, 3.4, {"up": 1.0, "flat": 1.6}, dict(size=0.35, size_end=1.1, burst=2.0, rise=3.5, fall=7.0, alpha=0.75, spread=0.15, tint=color3(0.80, 0.82, 0.84)))],
    # The whirlpool bursts: a spout, and drops all around.
    "fx_spout": [
        (26, 3.0, {"up": 2.2, "flat": 0.7}, dict(size=0.45, size_end=1.7, burst=2.0, rise=7.5, fall=9.0, alpha=0.75, spread=0.12, tint=color3(0.42, 0.78, 0.84))),
        (60, 6.5, {"up": 1.2, "flat": 0.8}, dict(size=0.16, size_end=0.07, burst=2.2, rise=6.0, fall=9.0, alpha=0.95, spread=0.10, tint=color3(0.55, 0.90, 0.95))),
    ],
    "fx_scrap": [
        (18, 2.0, {"up": 0.9, "start": 0.2}, dict(size=0.10, size_end=0.07, burst=2.6, rise=3.2, fall=6.0, alpha=1.0, spread=0.05, tint=color3(0.20, 0.19, 0.18))),
        (6, 1.0, {"up": 0.9, "flat": 0.6}, dict(size=0.25, size_end=1.0, burst=2.2, rise=0.8, alpha=0.45, spread=0.15, drift=0.5, tint=color3(0.36, 0.30, 0.22)))],
    "fx_gum": [(16, 1.0, {"up": 0.9, "start": 0.2}, dict(size=0.16, size_end=0.05, burst=2.4, rise=1.4, fall=2.6, alpha=1.0, spread=0.05, tint=color3(1.0, 0.25, 0.45)))],
    "fx_zapped": [
        (22, 1.7, {"start": 0.3}, dict(size=0.020, size_end=0.01, burst=2.0, rise=0.2, fall=0.6, stretch=8.0, heat=34.0, alpha=1.0, spread=0.2, spark=color3(0.35, 0.55, 1.0))),
        (3, 0.10, {}, dict(size=0.35, size_end=0.55, burst=2.0, rise=0.1, alpha=0.25, spread=0.1, tint=color3(0.5, 0.6, 1.0))),
    ],
    # A skyrocket's stars, in three colours.
    **{f"fx_stars_{i + 1}": [(60, 8.5, {"up": 0.8, "start": 0.75}, dict(size=0.13, size_end=0.05, burst=3.4, rise=2.2, fall=4.0, stretch=6.0, heat=44.0, alpha=1.0, spread=0.12, spark=color3(*color)))]
       for i, color in enumerate(((1.0, 0.25, 0.55), (0.25, 0.85, 1.0), (1.0, 0.80, 0.20)))},
    # These run by themselves, on a car.
    "fx_fire": [
        (20, 1.7, {"flat": 0.3, "up": 1.0}, dict(size=0.46, size_end=0.20, loops=0.8, burst=0.7, rise=2.9, burn=0.85, heat=1.5, alpha=0.10)),
        (20, 1.0, {"flat": 0.3, "up": 1.0}, dict(size=0.60, size_end=2.3, loops=0.36, burst=0.8, rise=6.5, alpha=0.85, drift=2.4, tint=color3(0.12, 0.11, 0.11))),
    ],
    # A burning patch of road.
    "road_fire": [
        (12, 1.5, {"flat": 0.12, "up": 1.0}, dict(size=0.62, size_end=0.16, loops=1.2, burst=0.6, rise=2.3, burn=0.9, heat=3.2, alpha=0.08)),
        (4, 1.2, {"flat": 0.05, "up": 1.0}, dict(size=0.95, size_end=0.70, loops=0.7, burst=0.4, rise=0.3, burn=1.0, heat=2.4, alpha=0.0)),
    ],
    "fx_smoke": [(7, 0.25, {"flat": 0.4, "up": 1.0}, dict(size=0.16, size_end=0.85, loops=0.8, burst=0.8, rise=1.9, alpha=0.6, drift=1.0, tint=color3(0.30, 0.29, 0.29)))],
}


def turbo(pipes, size=1.0, pitch=90):
    """A flame out of each of a car's exhausts, along its -Z, or up at a `pitch` of 0. `strength` flickers in the game."""
    mesh = Mesh()
    for place in pipes:
        for r, long, color in ((0.060 * size, 0.62 * size, (0.16, 0.30, 1.0)), (0.036 * size, 0.42 * size, (1.0, 0.72, 0.40))):
            mesh.add(lathe([(r * 0.7, 0), (r, long * 0.18), (r * 0.62, long * 0.55), (0, long)], color, 10), place, quat(0, pitch))
    return mesh


def effects(scene, shader, table, smoke=None):
    for name, layers in table.items():
        scene.group(name, template=True)
        for i, (count, reach, how, values) in enumerate(layers):
            typed = {k: v if isinstance(v, tuple) else ("f32", float(v)) for k, v in values.items()}
            if smoke:
                typed |= {"dark_side": color3(*smoke[0]), "light_side": color3(*smoke[1])}
            scene.mesh(f"layer{i}", particles(count, reach, i + len(name), **how), group=name, shader=shader["fx"], uniforms=typed, shadow=False)


def add(scene, shader, surface, smoke=None, cover=0.0):
    """`surface(name)`: a material of carcade.py's. `smoke`: the colours of its dark and
    its light side, if this isn't golden hour. `cover`: how much the light over a pickup hides."""
    flat = {
        "planks": surface("planks", 4.0), "paint": surface("paint", 3.0, 0.6), "metal": {"metallic": 0.85, "roughness": 0.3},
        "bright": {"roughness": 0.25, "extensions": {"clearcoat": {"factor": 1.0, "roughness_factor": 0.08}}},
        "chrome": {"metallic": 1.0, "roughness": 0.06}, "gold": {"metallic": 1.0, "roughness": 0.22},
    }

    def show(name, art, strength=4.0, dark=True):
        if dark:
            solid = [m for k, m in art.surfaces.items() if k not in ("glow", "beam")]
            occlude(solid, reach=0.4, rays=20, floor=0.45)
        scene.group(name, template=True)
        for part, mesh in art.surfaces.items():
            if part == "glow":
                scene.mesh(part, mesh, group=name, shader=shader["glow"], uniforms={"strength": ("f32", strength)}, shadow=False)
            elif part == "beam":
                scene.mesh(part, mesh, group=name, shader=shader["beam"], uniforms={"cover": ("f32", cover)}, shadow=False)
            else:
                scene.mesh(part, mesh, group=name, **flat[part])

    show("prop_crate", crate())
    show("prop_barrel", barrel())
    scene.mesh("prop_ball", beach_ball(), roughness=0.32, template=True)
    show("prop_bin", bin_())

    for name, color, art in (("shot_rocket", RED, rocket(RED, 1.5)), ("shot_seeker", GREEN, rocket(GREEN, 1.35))):
        flame(art, color)
        show(name, art, 9.0)
    show("shot_pinball", pinball())
    show("shot_gum", gum_ball())
    show("gum_patch", gum_patch(), dark=False)
    show("gum_on_wheels", gum_on_wheels(), dark=False)
    show("shot_remote", remote())
    fire = skyrocket(1.5)
    flame(fire, AQUA)
    show("shot_skyrocket", fire, 9.0)
    small = skyrocket(0.8)
    flame(small, PINK)
    show("shot_star", small, 9.0)
    seed = pip()
    flame(seed, YELLOW)
    show("shot_pip", seed, 9.0)
    show("shot_harpoon", harpoon())
    show("wrecking_ball", wrecking_ball())
    for name, mesh, whole in (("rope", rope(), ROPE_LONG), ("chain", chain(), CHAIN_LONG)):
        scene.mesh(name, mesh, template=True, shader=shader["rope"], uniforms={"whole": ("f32", whole), "long": ("f32", whole)})
    scene.mesh("fx_wave", wave(WAVE_FAR), template=True, shader=shader["wave"], uniforms={"whole": ("f32", WAVE_FAR)}, shadow=False)
    scene.mesh("fx_pool", pool(POOL_REACH), template=True, shader=shader["pool"], shadow=False)
    for i in range(3):
        scene.mesh(f"fx_zap_{i + 1}", lightning(31 + i), template=True, shader=shader["glow"], uniforms={"strength": ("f32", 22.0)}, shadow=False)
    show("pickup_rocket", pickup(RED, rocket(RED, 1.25)))
    show("pickup_seeker", pickup(GREEN, rocket(GREEN, 1.25)))
    show("pickup_pinball", pickup(SILVER, pinball(0.36)))
    show("pickup_gum", pickup(PINK, gum_ball(0.32)))
    show("pickup_zapper", pickup(YELLOW, zigzag()))
    show("pickup_remote", pickup(PURPLE, remote()))
    show("pickup_skyrocket", pickup(AQUA, three(skyrocket)))
    show("pickup_repair", pickup((1.0, 0.86, 0.80), bolt()))
    show("pickup_turbo", pickup(ORANGE, bottle()))
    show("pickup_shield", pickup(BLUE, badge()))
    show("pickup_jackpot", pickup((1.0, 0.30, 0.10), slot_machine(), 1.45))
    show("crown", crown())

    effects(scene, shader, EFFECTS, smoke)
    scene.mesh("fx_tracer", tube([(0, 0, -1.7), (0, 0, 1.0), (0, 0, 1.7)], [0.004, 0.028, 0.006], (1.0, 0.62, 0.22), 6), template=True,
               shader=shader["glow"], uniforms={"strength": ("f32", 14.0)}, shadow=False)
    bubble = ball(1.0, (1, 1, 1), sides=40)
    bubble.uvs = [(math.atan2(p[0], p[2]) / (2 * math.pi) + 0.5, p[1] * 0.5 + 0.5) for p in bubble.positions]
    # Where the way around ends, the last triangles end it at 1 and not at 0.
    for t in range(0, len(bubble.indices), 3):
        for k in range(3):
            corner = bubble.indices[t + k]
            if bubble.uvs[corner][0] < 0.25 and max(bubble.uvs[c][0] for c in bubble.indices[t:t + 3]) > 0.75:
                bubble.indices[t + k] = len(bubble.positions)
                for part in (bubble.positions, bubble.normals, bubble.colors):
                    part.append(part[corner])
                bubble.uvs.append((bubble.uvs[corner][0] + 1, bubble.uvs[corner][1]))
    bubble.positions = [(x * 1.55, y * 1.35, z * 2.95) for x, y, z in bubble.positions]
    scene.mesh("fx_shield", bubble, template=True, shader=shader["shield"], shadow=False,
               uniforms={"color": color3(0.10, 0.75, 1.0), "strength": ("f32", 1.3)})
    skid = Mesh()
    skid.face([(-0.12, 0, 1.0), (0.12, 0, 1.0), (0.12, 0, -1.0), (-0.12, 0, -1.0)], (1, 1, 1), uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    scene.mesh("fx_skid", skid, template=True, shader=shader["skid"], shadow=False)
