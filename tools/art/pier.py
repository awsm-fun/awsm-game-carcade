"""The Boardwalk as you see it, built around the pieces the game collides with.

Whatever can be hit has the size of its piece. Anything more is out of reach:
above the cars, behind walls, or below the decks.
"""

import math
import random

import boardwalk
from boardwalk import COASTER_X, COASTER_Y, DECK, LOW_X0, LOW_Y, PIER_X, PIER_Z1, RAILS, SHORE_X, SHORE_Z0, SHORE_Z1, WHEEL, WHEEL_RADIUS
from bundle import Mesh, ball
from kit import Art, beam, grid, lathe, shade, text, tube, two_sided, width
from layout import quat, rotate

SEA = -8.2
CREAM, WHITE = (0.84, 0.77, 0.64), (0.88, 0.86, 0.80)
TEAL, CORAL, MUSTARD, NAVY = (0.10, 0.40, 0.40), (0.70, 0.20, 0.13), (0.80, 0.48, 0.10), (0.07, 0.12, 0.22)
PINK, SKY = (0.80, 0.42, 0.42), (0.36, 0.56, 0.64)
STEEL, DARK = (0.42, 0.44, 0.46), (0.06, 0.06, 0.07)
OLD_WOOD, DARK_WOOD, PALE_WOOD = (0.95, 0.92, 0.88), (0.42, 0.36, 0.32), (1.0, 0.98, 0.94)
WARM, HOT, RED_GLOW = (1.0, 0.62, 0.26), (1.0, 0.80, 0.50), (1.0, 0.16, 0.10)
CYAN_GLOW, PINK_GLOW, GOLD_GLOW = (0.16, 0.85, 0.95), (1.0, 0.20, 0.48), (1.0, 0.66, 0.14)


# ── Decks and ramps ────────────────────────────────────────────────────────


def top(art, piece, surface, color=(1, 1, 1), step=1.25):
    """The upper face, its boards lying across the way you drive."""
    x, y, z = piece.half
    nu, nv = max(1, round(2 * x / step)), max(1, round(2 * z / step))
    shift = art.random.random() * 4 if any(piece.rotation[:3]) else 0.0
    px, _, pz = piece.position if not shift else (shift, 0, shift * 3)
    sheet = grid((-x, y, z), (2 * x, 0, 0), (0, 0, -2 * z), nu, nv, color, lambda p: (p[2] + pz, p[0] + px))
    art.put(surface, sheet, frame=piece)


def deck(art, piece):
    x, y, z = piece.half
    top(art, piece, "planks", OLD_WOOD)
    # A heavy beam around the edge, and the underside.
    for sx in (-1, 1):
        art.put("planks", beam((0.12, y - 0.02, z), 0.03, DARK_WOOD, sx, step=4), (sx * (x - 0.12), -0.03, 0), frame=piece)
    for sz in (-1, 1):
        art.put("planks", beam((x - 0.24, y - 0.02, 0.12), 0.03, DARK_WOOD, sz + 5, step=4), (0, -0.03, sz * (z - 0.12)), frame=piece)
    art.put("planks", grid((-x, -y, -z), (2 * x, 0, 0), (0, 0, 2 * z), 4, 4, shade(DARK_WOOD, 0.5)), frame=piece)


def posts_under(art, x0, x1, z0, z1, y, step=7.0):
    """Pilings from a deck down into the sea."""
    nx, nz = max(1, round((x1 - x0) / step)), max(1, round((z1 - z0) / step))
    for i in range(nx + 1):
        for j in range(nz + 1):
            if 1 < i < nx - 1 and 1 < j < nz - 1:
                continue  # nobody sees the middle
            x, z = x0 + (x1 - x0) * i / nx, z0 + (z1 - z0) * j / nz
            lean = art.random.uniform(-0.12, 0.12)
            art.put("planks", tube([(x + lean, SEA - 1.5, z), (x, y, z)], 0.26, shade(DARK_WOOD, 0.8), 8, caps=False))
            if i < nx and j in (0, nz):
                far = x + (x1 - x0) / nx
                art.put("planks", tube([(x, y - 0.6, z), (far, SEA + 1.2, z)], 0.09, shade(DARK_WOOD, 0.7), 5, caps=False))


def concrete_box(art, piece, color=(1, 1, 1)):
    x, y, z = piece.half
    # Slab by slab, each a little different: poured in other years, by other people.
    slab, r = 2.5, random.Random(8)
    px, _, pz = piece.position
    nx, nz = math.ceil(2 * x / slab), math.ceil(2 * z / slab)
    sheet = Mesh()
    for i in range(nx):
        for k in range(nz):
            x0, z0 = -x + i * slab, -z + k * slab
            x1, z1 = min(x0 + slab, x), min(z0 + slab, z)
            tone = r.uniform(0.80, 1.08) * (0.72 if r.random() < 0.06 else 1.0)
            tint = (color[0] * tone * r.uniform(0.98, 1.03), color[1] * tone, color[2] * tone * r.uniform(0.96, 1.02))
            sheet.face([(x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0)], tint,
                       uvs=[(pz + b, px + a) for a, b in ((x0, z1), (x1, z1), (x1, z0), (x0, z0))])
    art.put("concrete", sheet, frame=piece)
    art.put("concrete", beam((x, y, z), 0.05, shade(color, 0.8), step=4, faces="xXyzZ"), frame=piece)


def chevrons(art, piece, color, count=3, slope=0.0):
    """Painted arrows up a ramp, a hair above its boards."""
    x, y, z = piece.half
    run = 2 * z / count
    at = lambda u, v: (u, -y + (v + z) / (2 * z) * 2 * y + 0.012, v) if slope else (u, y + 0.012, v)
    arm, wide = x * 0.72, min(0.55, run * 0.34)
    for i in range(count):
        v = -z + run * (i + 0.30)
        tip = v + min(arm * 0.6, run * 0.5)
        for s in (-1, 1):
            corners = [at(s * arm, v), at(0, tip), at(0, tip + wide), at(s * arm, v + wide)]
            if s > 0:
                corners.reverse()
            mesh = Mesh()
            mesh.face(list(reversed(corners)), color)
            art.put("paint", mesh, frame=piece)


def ramp(art, piece, surface="planks", color=OLD_WOOD, arrows=CREAM):
    """A wedge: boards on the slope, cladding at the sides, a steel lip."""
    x, y, z = piece.half
    n = max(2, round(2 * math.hypot(y, z) / 1.0))
    slope = 2 * math.hypot(y, z)
    shift = art.random.random() * 4
    sheet = grid((-x, y, z), (2 * x, 0, 0), (0, -2 * y, -2 * z), max(1, round(x / 0.7)), n, color,
                 lambda p: ((p[2] + z) / (2 * z) * slope + shift, p[0] + shift))
    art.put(surface, sheet, frame=piece)
    side = shade(color, 0.75)
    for s in (-1, 1):
        corners = [(s * x, -y, z), (s * x, -y, -z), (s * x, y, z)]
        mesh = Mesh()
        mesh.face(corners if s > 0 else list(reversed(corners)), side, uvs=[(p[1], p[2]) for p in (corners if s > 0 else reversed(corners))])
        art.put(surface, mesh, frame=piece)
        # A painted edge that catches the light.
        angle = math.degrees(math.atan2(y, z))
        art.put("paint", beam((0.05, 0.05, slope / 2), 0.015, CORAL if surface == "planks" else CREAM), (s * (x - 0.05), -0.045, 0),
                quat(0, angle), piece)
    back = Mesh()
    back.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], shade(color, 0.6))
    art.put(surface, back, frame=piece)
    if arrows:
        chevrons(art, piece, arrows, max(1, round(slope / 2.6)), 1.0)


def bank(art, piece):
    ramp(art, piece, "concrete", (1, 1, 1), None)


# ── Railings and lamps ─────────────────────────────────────────────────────


def lamp(art, position, frame=None):
    iron = shade(TEAL, 0.55)
    x, y, z = position
    art.put("paint", lathe([(0.0, 0), (0.17, 0), (0.17, 0.25), (0.10, 0.45), (0.065, 0.6), (0.05, 4.2), (0.09, 4.3), (0.0, 4.35)], iron, 10), position, frame=frame)
    for s in (-1, 1):
        arm = [(0, 4.0, 0), (s * 0.25, 4.32, 0), (s * 0.5, 4.36, 0), (s * 0.62, 4.24, 0)]
        art.put("paint", tube(arm, 0.028, iron, 6), position, frame=frame)
        art.put("paint", lathe([(0.0, 0.26), (0.02, 0.26), (0.15, 0.14), (0.16, 0.10)][::-1], iron, 10), (x + s * 0.62, y + 3.98, z), frame=frame)
        art.put("glow", ball(0.13, HOT, sides=10), (x + s * 0.62, y + 4.0, z), frame=frame)


def railing(art, piece, lamps=True):
    """White posts with a wooden rail, as wide as the wall that stands there."""
    x, y, z = piece.half
    n = max(1, round(2 * z / 2.2))
    for i in range(n + 1):
        at = -z + 0.08 + (2 * z - 0.16) * i / n
        art.put("paint", beam((0.075, y - 0.02, 0.075), 0.02, WHITE), (0, -0.02, at), frame=piece)
        art.put("paint", ball(0.085, WHITE, sides=8), (0, y + 0.02, at), frame=piece)
        if lamps and i % 5 == 2:
            lamp(art, (0, -y, at), piece)
    art.put("planks", beam((x - 0.04, 0.035, z), 0.015, shade(PALE_WOOD, 0.9), art.random.random(), step=2), (0, y - 0.075, 0), frame=piece)
    for h in (0.28, 0.55):
        art.put("paint", tube([(0, -y + h, -z), (0, -y + h, z)], 0.028, WHITE, 6, caps=False), frame=piece)
    art.put("planks", beam((0.05, 0.09, z), 0.015, DARK_WOOD, art.random.random(), step=2), (0, -y + 0.09, 0), frame=piece)


def bulbs(art, a, b, sag=0.9, count=9, color=WARM):
    """A string of lights between two points."""
    points = []
    for i in range(count * 2 + 1):
        t = i / (count * 2)
        points.append(tuple(a[k] + (b[k] - a[k]) * t - (sag * 4 * t * (1 - t) if k == 1 else 0) for k in range(3)))
    art.put("paint", tube(points, 0.014, DARK, 4, caps=False))
    for p in points[1::2]:
        art.put("glow", ball(0.075, color, sides=6), (p[0], p[1] - 0.09, p[2]))


# ── The coaster ────────────────────────────────────────────────────────────


def track(art, piece):
    """Boards on steel, with a rail along each side, flush with the road."""
    x, y, z = piece.half
    top(art, piece, "planks", shade(OLD_WOOD, 0.95), 1.4)
    art.put("planks", grid((-x, -y, -z), (2 * x, 0, 0), (0, 0, 2 * z), 2, max(1, round(z / 2)), shade(DARK_WOOD, 0.7)), frame=piece)
    for s in (-1, 1):
        art.put("paint", beam((0.11, y, z), 0.03, CORAL, step=3), (s * (x - 0.11), 0, 0), frame=piece)
        art.put("paint", tube([(s * (x - 0.11), y + 0.03, -z), (s * (x - 0.11), y + 0.03, z)], 0.05, CREAM, 6), frame=piece)
        n = max(1, round(z / 1.6))
        for i in range(n):
            at = -z + 2 * z * (i + 0.5) / n
            art.put("glow", ball(0.06, WARM, sides=6), (s * (x + 0.02), 0, at), frame=piece)


def trestle(art, x, z, across, high):
    """Between two posts: beams and a cross, above the roofs of the cars."""
    dx, dz = (3.1, 0) if across == "x" else (0, 3.1)
    a, b = (x - dx, z - dz), (x + dx, z + dz)
    at = lambda p, y: (p[0], y, p[1])
    for y in (3.0, high - 0.75):
        art.put("paint", tube([at(a, y), at(b, y)], 0.1, CREAM, 6))
    art.put("paint", tube([at(a, 3.0), at(b, high - 0.75)], 0.065, CREAM, 6))
    art.put("paint", tube([at(b, 3.0), at(a, high - 0.75)], 0.065, CREAM, 6))


def sea_trestles(art):
    """Where the track is out over the water it stands on long legs."""
    for z in range(-28, 30, 7):
        if -2 < z < 8:
            continue
        for s in (-1, 1):
            foot, head = (COASTER_X + s * 5.2, SEA - 1, z), (COASTER_X + s * 3.0, COASTER_Y - 0.55, z)
            if z > -26:
                art.put("paint", tube([foot, head], [0.2, 0.15], CREAM, 7))
                art.put("paint", tube([(COASTER_X - s * 4.4, -4.0, z), (COASTER_X + s * 3.3, 4.6, z)], 0.07, CREAM, 5))
        art.put("paint", tube([(COASTER_X - 3.6, 2.6, z), (COASTER_X + 3.6, 2.6, z)], 0.09, CREAM, 6))
    for s in (-1, 1):
        for z0, z1 in ((-22, -8), (10, 28)):
            art.put("paint", tube([(COASTER_X + s * 3.9, -1.0, z0), (COASTER_X + s * 3.9, -1.0, z1)], 0.08, CREAM, 6))


# ── The Ferris wheel ───────────────────────────────────────────────────────

GONDOLAS = 12
GONDOLA_COLORS = (CORAL, TEAL, MUSTARD, CREAM)


def wheel_frame(art):
    """What stands still: four legs up to the hub."""
    hx, hy, hz = WHEEL
    for side in (-1, 1):
        for lean in (-1, 1):
            foot = (side * 6.5, 3.2, hz + lean * 7)
            head = (side * 2.0, hy, hz)
            art.put("paint", tube([foot, head], [0.42, 0.28], WHITE, 12))
            for t in (0.3, 0.6):
                p = tuple(foot[k] + (head[k] - foot[k]) * t for k in range(3))
                if lean > 0:
                    q = (p[0], p[1], 2 * hz - p[2])
                    art.put("paint", tube([p, q], 0.11, WHITE, 8))
            for i in range(12):
                p = tuple(foot[k] + (head[k] - foot[k]) * (i + 0.5) / 12 for k in range(3))
                art.put("glow", ball(0.09, HOT, sides=6), (p[0] + side * 0.42, p[1], p[2]))
        art.put("paint", tube([(side * 1.4, hy, hz), (side * 2.5, hy, hz)], 0.7, CORAL, 16))
        # A target, to be read from the ground: shoot it, and the wheel comes down.
        out = quat(0, 0, -90 * side)
        for i, (radius, color) in enumerate(((2.1, CORAL), (1.6, WHITE), (1.1, CORAL), (0.62, WHITE))):
            rim = [(0, 0.05 * i), (radius - 0.06, 0.05 * i), (radius, 0.05 * i - 0.05), (radius, 0.05 * i - 0.12)]
            art.put("paint", lathe(rim[::-1], color, 28), (side * 2.6, hy, hz), out)
        art.put("glow", lathe([(0.34, 0.2), (0.0, 0.32)], RED_GLOW, 16), (side * 2.6, hy, hz), out)
        for i in range(16):
            a = 2 * math.pi * i / 16
            art.put("glow", ball(0.09, HOT, sides=6), (side * 2.68, hy + 2.1 * math.cos(a), hz + 2.1 * math.sin(a)))


def wheel_foot(art, piece):
    x, y, z = piece.half
    art.put("concrete", beam((x, 0.45, z), 0.06, (1, 1, 1)), (0, -y + 0.45, 0), frame=piece)
    art.put("paint", beam((x * 0.92, y - 0.45, z * 0.92), 0.10, WHITE), (0, 0.45, 0), frame=piece)
    for h in (0.10, 0.75):
        art.put("paint", beam((x * 0.94, 0.13, z * 0.94), 0.02, CORAL), (0, h, 0), frame=piece)
    art.put("paint", beam((x, 0.08, z), 0.03, CORAL), (0, y - 0.08, 0), frame=piece)


def wheel_turning():
    """What turns around the hub: the origin is the hub, the axle along X."""
    art = Art(7)
    n = 36
    ring = lambda x, r: [(x, r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n)) for i in range(n + 1)]
    for x in (-1.15, 1.15):
        art.put("paint", tube(ring(x, WHEEL_RADIUS), 0.13, WHITE, 8, caps=False))
        art.put("paint", tube(ring(x, WHEEL_RADIUS * 0.62), 0.08, CORAL, 6, caps=False))
        for i in range(GONDOLAS * 2):
            a = math.pi * i / GONDOLAS
            c, s = math.cos(a), math.sin(a)
            r = WHEEL_RADIUS
            art.put("paint", tube([(x * 0.8, 0.5 * c, 0.5 * s), (x, r * c, r * s)], 0.05 if i % 2 else 0.09, WHITE if i % 2 else CREAM, 6, caps=False))
        for i in range(n * 2):
            a = math.pi * i / n
            art.put("glow", ball(0.11, HOT if i % 2 else RED_GLOW, sides=6), (x * 1.13, WHEEL_RADIUS * math.cos(a), WHEEL_RADIUS * math.sin(a)))
        for i in range(GONDOLAS):
            a = 2 * math.pi * i / GONDOLAS
            for k in range(3, 12):
                r = WHEEL_RADIUS * k / 12.5
                art.put("glow", ball(0.075, WARM, sides=6), (x * 1.08, r * math.cos(a), r * math.sin(a)))
    for i in range(GONDOLAS):
        a = 2 * math.pi * i / GONDOLAS
        c, s = WHEEL_RADIUS * math.cos(a), WHEEL_RADIUS * math.sin(a)
        art.put("paint", tube([(-1.2, c, s), (1.2, c, s)], 0.09, STEEL, 8))
        for k in (0.62,):
            art.put("paint", tube([(-1.15, c * k, s * k), (1.15, c * k, s * k)], 0.06, WHITE, 6))
    art.put("paint", tube([(-1.6, 0, 0), (1.6, 0, 0)], 0.55, CORAL, 14))
    return art


def gondola():
    """Hangs from the origin."""
    art = Art(9)
    art.put("paint", tube([(-0.95, 0, 0), (0.95, 0, 0)], 0.05, STEEL, 6))
    art.put("paint", lathe([(1.05, -0.62), (1.10, -0.55), (0.7, -0.3), (0.0, -0.12)], sides=12, colors=lambda b, k: (WHITE if k % 2 else CORAL)))
    for i in range(6):
        a = 2 * math.pi * i / 6
        art.put("paint", tube([(0.9 * math.sin(a), -1.6, 0.9 * math.cos(a)), (0.9 * math.sin(a), -0.55, 0.9 * math.cos(a))], 0.03, WHITE, 5))
    art.put("paint", lathe([(0.0, -2.25), (0.55, -2.2), (0.9, -1.95), (1.0, -1.6), (0.95, -1.58), (0.8, -1.9), (0.0, -2.05)],
                           sides=12, colors=lambda b, k: TEAL if b < 3 else DARK))
    art.put("glow", ball(0.1, HOT, sides=8), (0, -0.66, 0))
    return art


# ── The carousel ───────────────────────────────────────────────────────────


def carousel(art, core):
    x, z = core.position[0], core.position[2]
    art.put("paint", lathe([(2.2, 0.3), (2.2, 5.0)], sides=16, colors=lambda b, k: (CREAM, CORAL)[k % 2]), (x, 0, z))
    # Mirrors in golden frames, with a row of bulbs over them.
    for i in range(8):
        a = 2 * math.pi * i / 8 + math.pi / 16
        at = lambda r, y: (x + r * math.sin(a), y, z + r * math.cos(a))
        art.put("paint", beam((0.66, 1.35, 0.03), 0.03, MUSTARD), at(2.17, 2.35), quat(math.degrees(a)))
        art.put("gloss", beam((0.54, 1.22, 0.02), 0.01, (0.10, 0.17, 0.20)), at(2.20, 2.35), quat(math.degrees(a)))
        art.put("paint", ball(0.16, CORAL, sides=10), at(2.22, 3.80))
        for k in range(-2, 3):
            b = a + k * 0.07
            art.put("glow", ball(0.05, HOT, sides=6), (x + 2.24 * math.sin(b), 4.15, z + 2.24 * math.cos(b)))
    stripes = lambda b, k: (WHITE, CORAL)[k // 1 % 2]
    canopy = lathe([(8.1, 4.55), (8.25, 4.6), (8.3, 5.3), (5.2, 6.3), (2.4, 7.4), (0.6, 8.9), (0.0, 9.0)], sides=32, colors=stripes)
    art.put("cloth", canopy, (x, 0, z))
    art.put("cloth", lathe([(0.0, 5.6), (8.2, 4.62)][::-1], shade(CREAM, 0.7), 32, sharp=0), (x, 0, z))
    # The canopy's edge hangs down in scallops.
    edge = Mesh()
    for i in range(32):
        a = [2 * math.pi * (i + k / 4) / 32 for k in range(5)]
        drop = (4.55, 4.28, 4.18, 4.28, 4.55)
        low = [(8.27 * math.sin(b), y, 8.27 * math.cos(b)) for b, y in zip(a, drop)]
        edge.face(low + [(8.27 * math.sin(a[4]), 4.62, 8.27 * math.cos(a[4])), (8.27 * math.sin(a[0]), 4.62, 8.27 * math.cos(a[0]))], (CORAL, MUSTARD)[i % 2])
    art.put("cloth", two_sided(edge), (x, 0, z))
    art.put("paint", ball(0.35, MUSTARD, sides=12), (x, 9.2, z))
    art.put("paint", tube([(x, 9.4, z), (x, 11.0, z)], 0.04, WHITE, 6))
    flag = Mesh()
    flag.face([(x, 10.3, z), (x + 1.5, 10.55, z), (x, 11.0, z)], CORAL)
    art.put("cloth", two_sided(flag))
    for i in range(48):
        a = 2 * math.pi * i / 48
        art.put("glow", ball(0.09, HOT if i % 2 else PINK_GLOW, sides=6), (x + 8.33 * math.sin(a), 4.95, z + 8.33 * math.cos(a)))


def horse(art, color, saddle, position, rotation):
    """In full jump, on its pole, looking along +Z. Its hooves are above every car."""
    mesh = Mesh()
    mesh.add(tube([(0, 0.02, -0.62), (0, 0.06, -0.45), (0, 0, -0.10), (0, 0.02, 0.28), (0, 0.10, 0.52), (0, 0.14, 0.62)], [0.10, 0.23, 0.22, 0.24, 0.20, 0.10], color, 12))
    mesh.add(tube([(0, 0.08, 0.45), (0, 0.38, 0.66), (0, 0.68, 0.78), (0, 0.76, 0.80)], [0.19, 0.14, 0.10, 0.06], color, 10))
    mesh.add(tube([(0, 0.76, 0.72), (0, 0.70, 0.90), (0, 0.56, 1.10), (0, 0.52, 1.14)], [0.07, 0.10, 0.065, 0.04], color, 10))
    for s in (-1, 1):
        mesh.add(tube([(s * 0.05, 0.78, 0.76), (s * 0.06, 0.90, 0.76)], [0.03, 0.005], color, 5))
        mesh.add(tube([(s * 0.12, -0.06, 0.46), (s * 0.13, -0.22, 0.78), (s * 0.13, -0.50, 0.66)], [0.09, 0.055, 0.035], color, 7))
        mesh.add(tube([(s * 0.12, -0.04, -0.48), (s * 0.13, -0.32, -0.62), (s * 0.13, -0.50, -0.94)], [0.11, 0.055, 0.035], color, 7))
        mesh.add(tube([(s * 0.13, -0.50, 0.66), (s * 0.13, -0.58, 0.64)], 0.045, MUSTARD, 7))
        mesh.add(tube([(s * 0.13, -0.50, -0.94), (s * 0.13, -0.56, -1.00)], 0.045, MUSTARD, 7))
    mane = shade(saddle, 0.8)
    mesh.add(tube([(0, 0.84, 0.70), (0, 0.66, 0.60), (0, 0.42, 0.44), (0, 0.24, 0.32)], [0.03, 0.07, 0.08, 0.03], mane, 7))
    mesh.add(tube([(0, 0.08, -0.60), (0, 0.16, -0.82), (0, -0.06, -1.05), (0, -0.28, -1.02)], [0.05, 0.08, 0.07, 0.01], mane, 7))
    mesh.add(tube([(0, 0.13, -0.24), (0, 0.10, 0.02), (0, 0.14, 0.24)], [0.17, 0.18, 0.15], saddle, 10))
    mesh.add(tube([(0, 0.12, 0.52), (0, 0.02, 0.50)], [0.235, 0.235], MUSTARD, 12))
    mesh.positions = [tuple(0.88 * v for v in p) for p in mesh.positions]
    art.put("paint", mesh, position, rotation)
    art.put("paint", tube([(0, -0.35, 0), (0, 5.2 - position[1], 0)], 0.035, MUSTARD, 8), position, rotation)


def carousel_turning():
    """What goes round under the canopy, around (0, 0, 0) at the deck's height."""
    art = Art(21)
    colors = ((WHITE, CORAL), (CREAM, TEAL), ((0.16, 0.11, 0.09), MUSTARD), (WHITE, NAVY), (PINK, CREAM))
    for i in range(10):
        a = 2 * math.pi * i / 10
        r = 6.4 if i % 2 else 4.5
        horse(art, *colors[i % 5], (r * math.sin(a), 3.80 + 0.16 * math.sin(i * 2.4), r * math.cos(a)), quat(math.degrees(a) + 90))
    return art


def carousel_floor(art, piece):
    r, y = piece.half[0], piece.half[1]
    stripe = lambda b, k: (CREAM, shade(TEAL, 1.2), CORAL, shade(TEAL, 1.2))[k % 4]
    art.put("paint", lathe([(r, -y), (r, y)], CORAL, 48), frame=piece)
    art.put("planks", lathe([(r, y), (r - 0.5, y)], PALE_WOOD, 48), frame=piece)
    art.put("paint", lathe([(r - 0.5, y), (2.0, y)], sides=48, colors=stripe), frame=piece)


# ── Stalls, sheds, bumpers ─────────────────────────────────────────────────

STALLS = (("DONUTS", PINK, PINK_GLOW), ("LEMONADE", MUSTARD, GOLD_GLOW), ("TICKETS", TEAL, CYAN_GLOW),
          ("CORN DOGS", CORAL, GOLD_GLOW), ("RING TOSS", TEAL, PINK_GLOW), ("ICE CREAM", SKY, CYAN_GLOW))


def awning(art, w, depth, drop, position, rotation, color, frame=None, stripe=0.5):
    """Striped cloth sloping away from a wall towards +Z, with a scalloped edge."""
    n = max(2, round(2 * w / stripe))
    mesh = Mesh()
    for i in range(n):
        x0, x1 = -w + 2 * w * i / n, -w + 2 * w * (i + 1) / n
        c = color if i % 2 else WHITE
        mesh.face([(x0, -drop, depth), (x1, -drop, depth), (x1, 0, 0), (x0, 0, 0)], c)
        mid = (x0 + x1) / 2
        mesh.face([(x0, -drop - 0.12, depth), (mid, -drop - 0.24, depth), (x1, -drop - 0.12, depth), (x1, -drop, depth), (x0, -drop, depth)], c)
    art.put("cloth", two_sided(mesh), position, rotation, frame)


def stall(art, piece, index):
    name, color, glow = STALLS[index % len(STALLS)]
    x, y, z = piece.half
    art.put("planks", beam((x, 0.5, z), 0.03, PALE_WOOD), (0, -y + 0.5, 0), frame=piece)
    for s in (-1, 1):
        for t in (-1, 1):
            art.put("paint", beam((0.09, y - 0.5, 0.09), 0.02, WHITE), (s * (x - 0.09), 0.5, t * (z - 0.09)), frame=piece)
    art.put("paint", beam((x - 0.12, y - 0.55, z - 0.12), 0.02, shade(color, 0.30)), (0, 0.45, 0), frame=piece)
    art.put("paint", beam((x, 0.06, z), 0.02, CREAM), (0, -y + 1.05, 0), frame=piece)
    for t in (-1, 1):
        turn = quat(0 if t > 0 else 180)
        # A lit counter with things on its shelves.
        art.put("glow", beam((x - 0.4, 0.5, 0.01), 0.005, shade(WARM, 0.55)), (0, 0.25, t * (z - 0.105)), turn, piece)
        for i in range(9):
            c = (CORAL, TEAL, MUSTARD, WHITE, PINK)[art.random.randrange(5)]
            h = art.random.uniform(0.08, 0.17)
            art.put("paint", beam((0.09, h, 0.05), 0.02, c), (-x + 0.6 + i * (2 * x - 1.2) / 8, -0.18 + h, t * (z - 0.07)), turn, piece)
        awning(art, x + 0.1, 0.75, 0.42, (0, y - 0.35, t * z), turn, color, piece)
        words = text(name, 0.52, 0.03, glow)
        board = min(x - 0.1, width(words) / 2 + 0.25)
        art.put("paint", beam((board, 0.36, 0.05), 0.02, NAVY), (0, y + 0.18, t * z * 0.8), turn, piece)
        art.put("glow", words, (0, y + 0.18, t * (z * 0.8 + 0.06)), turn, piece)
    for t in (-1, 1):
        turn = quat(90 * t)
        poster = (CORAL, TEAL, MUSTARD)[(index + t) % 3]
        art.put("paint", beam((z - 0.35, 0.75, 0.015), 0.01, CREAM), (t * (x - 0.10), 0.5, 0), turn, piece)
        art.put("paint", beam((z - 0.45, 0.62, 0.016), 0.01, poster), (t * (x - 0.09), 0.5, 0), turn, piece)
    art.put("paint", beam((x, 0.05, z), 0.02, shade(color, 0.8)), (0, y - 0.05, 0), frame=piece)
    for i in range(14):
        for t in (-1, 1):
            art.put("glow", ball(0.05, HOT, sides=6), (-x + 2 * x * (i + 0.5) / 14, y - 0.27, t * (z + 0.03)), frame=piece)


def shed(art, piece):
    x, y, z = piece.half
    art.put("planks", beam((x - 0.05, y - 0.15, z - 0.05), 0.02, shade(SKY, 1.0), step=1.5), (0, -0.15, 0), frame=piece)
    for s in (-1, 1):
        for t in (-1, 1):
            art.put("paint", beam((0.1, y - 0.1, 0.1), 0.02, WHITE), (s * (x - 0.1), -0.1, t * (z - 0.1)), frame=piece)
    n = 24
    for i in range(n):  # a corrugated roof
        at = -z + 2 * z * (i + 0.5) / n
        art.put("paint", beam((x, 0.05, z / n * 0.7), 0.03, shade(CORAL, 0.75) if i % 7 else shade(CORAL, 0.55)), (0, y - 0.05, at), frame=piece)
    art.put("paint", beam((x, 0.02, z), 0.01, shade(CORAL, 0.5)), (0, y - 0.12, 0), frame=piece)
    for s in (-1, 1):
        art.put("planks", beam((0.03, 1.15, 1.2), 0.02, PALE_WOOD), (s * x * 0.995, -y + 1.2, 0), frame=piece)
        art.put("glow", beam((0.02, 0.3, 0.5), 0.01, WARM), (s * x * 0.992, 0.5, z * 0.65), frame=piece)


def bumper(art, piece):
    """From a pinball table, as big as a car."""
    r, y = piece.half[0], piece.half[1]
    rings = [(r, -y), (r, -y + 0.25), (r - 0.18, -y + 0.35), (r - 0.18, y - 0.55), (r, y - 0.45), (r, y - 0.18), (r * 0.82, y - 0.02), (r * 0.8, y), (0, y)]
    colors = (DARK, DARK, WHITE, WHITE, CORAL, CORAL, WHITE, MUSTARD)
    art.put("gloss", lathe(rings, sides=28, colors=lambda b, k: CORAL if b == 7 and k % 4 < 2 else colors[b]), frame=piece)
    art.put("glow", lathe([(r - 0.10, -0.12), (r - 0.10, 0.12)], GOLD_GLOW, 28), frame=piece)
    for s in (-1, 1):
        art.put("glow", lathe([(r - 0.16, s * 0.12), (r - 0.10, s * 0.12)][::s], GOLD_GLOW, 28), frame=piece)


# ── The shore ──────────────────────────────────────────────────────────────

SHOPS = (("TAFFY", PINK, PINK_GLOW, 9.0), ("SURF SHOP", SKY, CYAN_GLOW, 11.5), ("OYSTERS", CREAM, GOLD_GLOW, 8.6),
         ("PENNY ARCADE", TEAL, PINK_GLOW, 12.5), ("PALM READER", MUSTARD, RED_GLOW, 9.4), ("HOTEL CORAL", PINK, RED_GLOW, 15.5),
         ("BAIT + TACKLE", CREAM, CYAN_GLOW, 8.6), ("PIZZA", CORAL, GOLD_GLOW, 10.0), ("PAWN", SKY, GOLD_GLOW, 9.0),
         ("STARDUST BAR", NAVY, PINK_GLOW, 12.0))


def window(art, x, y, z, w, h, lit, frame_color=WHITE):
    art.put("glow" if lit else "glass", beam((w, h, 0.02), 0.005, shade(WARM, 0.5) if lit else (0.10, 0.14, 0.18)), (x, y, z + 0.02))
    art.put("paint", beam((w + 0.12, 0.07, 0.06), 0.02, frame_color), (x, y - h - 0.05, z + 0.05))
    art.put("paint", beam((w + 0.08, 0.05, 0.05), 0.02, frame_color), (x, y + h + 0.04, z + 0.04))
    for s in (-1, 1):
        art.put("paint", beam((0.05, h, 0.05), 0.02, frame_color), (x + s * (w + 0.03), y, z + 0.04))
    art.put("paint", beam((0.02, h, 0.03), 0.01, frame_color), (x, y, z + 0.03))


def shops(art):
    z = SHORE_Z0
    total = 2 * (SHORE_X + 1)
    each = total / len(SHOPS)
    for i, (name, color, glow, high) in enumerate(SHOPS):
        x = -SHORE_X - 1 + each * (i + 0.5)
        w = each / 2
        art.put("paint", beam((w - 0.03, high / 2, 4), 0.06, color, i, step=3), (x, high / 2, z - 4.02))
        art.put("paint", beam((w, 0.22, 0.30), 0.05, WHITE), (x, high - 0.05, z - 0.18))
        art.put("paint", beam((w - 0.2, 0.10, 0.10), 0.03, WHITE), (x, high - 0.75, z - 0.02))
        art.put("concrete", beam((w - 0.03, 0.3, 0.04), 0.02, (0.7, 0.7, 0.7)), (x, 0.3, z - 0.01))
        # The shop window, a door, and an awning.
        art.put("glow", beam((w - 2.0, 0.95, 0.02), 0.005, shade(WARM, 0.62)), (x - 1.0, 1.65, z + 0.01))
        for k in range(7):
            c = (CORAL, TEAL, MUSTARD, DARK, PINK, NAVY)[art.random.randrange(6)]
            h = art.random.uniform(0.2, 0.6)
            art.put("paint", beam((art.random.uniform(0.15, 0.4), h, 0.01), 0.005, c), (x - w + 1.5 + k * (2 * w - 4.0) / 6.5, 0.72 + h, z + 0.035))
        for k in range(5):
            art.put("paint", beam((0.05, 1.0, 0.05), 0.02, WHITE), (x - 1.0 + (w - 2.0) * (k / 2 - 1), 1.65, z + 0.04))
        art.put("paint", beam((w - 1.9, 0.06, 0.08), 0.02, WHITE), (x - 1.0, 0.68, z + 0.05))
        art.put("paint", beam((0.62, 1.25, 0.05), 0.02, shade(color, 0.45)), (x + w - 1.15, 1.25, z + 0.02))
        art.put("glow", beam((0.36, 0.55, 0.02), 0.01, shade(WARM, 0.6)), (x + w - 1.15, 1.7, z + 0.07))
        awning(art, w - 0.35, 1.4, 0.55, (x, 3.45, z), quat(), color if color not in (CREAM,) else TEAL, stripe=0.7)
        words = text(name, 1.05 if len(name) < 9 else 0.9, 0.06, glow, 1.05)
        half = min(w - 0.4, width(words) / 2 + 0.5)
        art.put("paint", beam((half, 0.72, 0.08), 0.03, NAVY if color != NAVY else CORAL), (x, 4.55, z + 0.06))
        art.put("glow", words, (x, 4.55, z + 0.2))
        for k in range(int(half * 2 / 0.45)):
            for s in (-1, 1):
                art.put("glow", ball(0.045, HOT, sides=6), (x - half + 0.2 + k * 0.45, 4.55 + s * 0.66, z + 0.15))
        floor = 6.6
        while floor + 1.2 < high - 0.7:
            for k in range(4):
                window(art, x + (k - 1.5) * (2 * w - 2) / 4, floor, z, 0.62, 0.85, art.random.random() < 0.45)
            floor += 3.0
        # Things on the roof.
        art.put("paint", beam((1.1, 0.6, 0.9), 0.05, STEEL), (x + art.random.uniform(-3, 3), high + 0.6, z - 3))
        if i % 3 == 1:
            art.put("planks", lathe([(1.2, 0), (1.25, 2.6), (0, 3.6)], DARK_WOOD, 14), (x - 2, high + 1.4, z - 4))
            for s, t in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
                art.put("paint", tube([(x - 2 + s, high, z - 4 + t), (x - 2 + s * 0.8, high + 1.5, z - 4 + t * 0.8)], 0.07, STEEL, 5))


def hall(art, layout):
    """The arcade you can drive through."""
    x0, x1, z0, z1, high = -34, -6, -66, -50, 5.0
    mid = (x0 + x1) / 2
    words = text("ARCADE", 2.3, 0.12, PINK_GLOW, 1.12)
    half = width(words) / 2 + 0.9
    # The sign stands on the edge of the roof, thin, over the pillars' line.
    for s in (-1, 1):
        art.put("paint", tube([(mid + s * half * 0.8, high, z1 - 0.3), (mid + s * half * 0.8, high + 2.7, z1 - 0.3)], 0.07, STEEL, 6))
    art.put("glow", words, (mid, high + 1.45, z1 - 0.15))
    for y in (high + 0.35, high + 2.65):
        art.put("glow", tube([(mid - half, y, z1 - 0.2), (mid + half, y, z1 - 0.2)], 0.045, CYAN_GLOW, 6))
    for i in range(56):
        x = x0 + (x1 - x0) * (i + 0.5) / 56
        art.put("glow", ball(0.065, HOT if i % 2 else GOLD_GLOW, sides=6), (x, high - 0.3, z1 + 0.05))
    # Machines along the back wall, inside its thickness.
    for i in range(14):
        x = x0 + 1.6 + i * 1.95
        glow = (CYAN_GLOW, PINK_GLOW, GOLD_GLOW, RED_GLOW)[i % 4]
        art.put("paint", beam((0.55, 1.0, 0.03), 0.02, (NAVY, CORAL, TEAL)[i % 3]), (x, 1.0, z0 + 0.82))
        art.put("glow", beam((0.42, 0.32, 0.02), 0.01, glow), (x, 1.35, z0 + 0.86))
        art.put("glow", beam((0.5, 0.10, 0.02), 0.01, shade(glow, 0.7)), (x, 1.86, z0 + 0.86))
    for x in range(int(x0) + 3, int(x1), 5):
        for z in (-62, -58, -54):
            art.put("glow", beam((1.1, 0.03, 0.09), 0.01, HOT), (x, high - 0.64, z))


def palm(art, x, z, high, y=0.0):
    r = art.random
    lean, turn = r.uniform(0.4, 1.6), r.uniform(0, 6.28)
    points, radii = [], []
    for i in range(9):
        t = i / 8
        points.append((x + math.sin(turn) * lean * t * t, y + high * t, z + math.cos(turn) * lean * t * t))
        radii.append(0.27 - 0.13 * t + (0.12 if i == 0 else 0))
    art.put("bark", tube(points, radii, (0.42, 0.33, 0.25), 8, caps=False))
    crown = points[-1]
    count = 17
    mesh = Mesh()
    for i in range(count):
        a = 2 * math.pi * i / count + r.uniform(-0.15, 0.15)
        rise = r.uniform(-0.25, 1.05)
        length = r.uniform(3.0, 3.9)
        green = shade((0.20, 0.27, 0.09), r.uniform(0.7, 1.25)) if rise > -0.05 else (0.36, 0.25, 0.12)
        spine, d = [], (math.sin(a), math.cos(a))
        for k in range(9):
            t = k / 8
            out = length * (t - 0.18 * t * t)
            up = length * (rise * 0.55 * t - (0.62 + 0.25 * rise) * t * t)
            spine.append((crown[0] + d[0] * out, crown[1] + up, crown[2] + d[1] * out))
        for k in range(8):
            p, q = spine[k], spine[k + 1]
            w = 0.85 * math.sin(math.pi * min(1.0, 0.16 + (k + 0.5) / 8 * 0.9))
            for s in (-1, 1):
                for part in range(3):  # leaflets, hanging a little
                    f, g = part / 3, part / 3 + 0.24
                    m = tuple(p[c] + (q[c] - p[c]) * f for c in range(3))
                    e = tuple(p[c] + (q[c] - p[c]) * g for c in range(3))
                    tip = (m[0] + s * d[1] * w + d[0] * 0.35, m[1] - 0.38 * w, m[2] - s * d[0] * w + d[1] * 0.35)
                    mesh.face([m, e, tip] if s > 0 else [e, m, tip], shade(green, r.uniform(0.85, 1.15)))
    art.put("leaves", two_sided(mesh))
    for i in range(5):
        a = i * 1.26
        art.put("bark", ball(0.14, (0.30, 0.20, 0.10), sides=7), (crown[0] + 0.22 * math.sin(a), crown[1] - 0.2, crown[2] + 0.22 * math.cos(a)))


def mural(art, piece):
    """The sun going down behind the waves, on the walls of the arcade."""
    x, y, z = piece.half
    w = x - 0.35
    bottom, top_ = -y + 0.85, y - 0.35
    middle = bottom + 0.42 * (top_ - bottom)
    art.put("paint", quad(w, (top_ - bottom) / 2, NAVY), (0, (top_ + bottom) / 2, z + 0.012), frame=piece)
    # Rays, cut off at the edge of the picture.
    n = 18
    for i in range(n):
        ray = Mesh()
        ends = []
        for k in (i, i + 1):
            a = math.pi * k / n
            dx, dy = math.cos(a), math.sin(a)
            far = min(w / max(abs(dx), 1e-6), (top_ - middle) / max(dy, 1e-6))
            ends.append((dx * far, middle + dy * far, 0))
        corners = [(0, middle, 0), ends[0], ends[1]]
        if abs(ends[0][0]) == w and abs(ends[1][1] - top_) < 1e-6 or abs(ends[1][0]) == w and abs(ends[0][1] - top_) < 1e-6:
            corners.insert(2, (math.copysign(w, ends[0][0] + ends[1][0]), top_, 0))
        ray.face(corners, (shade(CORAL, 1.1), MUSTARD)[i % 2])
        art.put("paint", ray, (0, 0, z + 0.016), frame=piece)
    sun = Mesh()
    r = 0.62 * (top_ - middle)
    sun.face([(0, middle, 0)] + [(r * math.cos(math.pi * k / 24), middle + r * math.sin(math.pi * k / 24), 0) for k in range(25)], (0.92, 0.80, 0.52))
    art.put("paint", sun, (0, 0, z + 0.020), frame=piece)
    # Waves, one before the other.
    for row, color in enumerate((TEAL, SKY, shade(TEAL, 0.7), NAVY)):
        wave, base = Mesh(), middle + 0.18 - row * 0.36
        steps = 60
        at = lambda k: base + 0.10 * abs(math.sin(k / steps * math.pi * 9 + row * 0.8)) ** 0.7
        for k in range(steps):
            x0, x1 = -w + 2 * w * k / steps, -w + 2 * w * (k + 1) / steps
            wave.face([(x0, bottom, 0), (x1, bottom, 0), (x1, at(k + 1), 0), (x0, at(k), 0)], color)
        art.put("paint", wave, (0, 0, z + 0.024 + row * 0.004), frame=piece)
    for sx in (-1, 1):
        art.put("paint", beam((0.06, (top_ - bottom) / 2 + 0.06, 0.03), 0.015, WHITE), (sx * w, (top_ + bottom) / 2, z + 0.02), frame=piece)
    for at in (bottom, top_):
        art.put("paint", beam((w + 0.06, 0.06, 0.03), 0.015, WHITE), (0, at, z + 0.02), frame=piece)


def posters(art, piece):
    """Inside, one next to the other: old shows, by their colours."""
    x, y, z = piece.half
    r = art.random
    n = round(2 * x / 1.55)
    for i in range(n):
        at = -x + 2 * x * (i + 0.5) / n
        color, second = r.choice(((CORAL, CREAM), (MUSTARD, NAVY), (TEAL, CREAM), (PINK, NAVY), (CREAM, CORAL), (SKY, WHITE)))
        lean, up = quat(180, 0, r.uniform(-2, 2)), 0.35 + r.uniform(-0.08, 0.08)
        art.put("plain", quad(0.58, 0.85, color), (at, up, -z - 0.012), lean, piece)
        disc = lathe([(r.uniform(0.25, 0.42), 0.0), (0.0, 0.0)], second, 20)
        art.put("plain", disc, (at, up + 0.2, -z - 0.018), quat(0, -90), piece)
        for k in range(3):
            art.put("plain", quad(r.uniform(0.25, 0.48), 0.045, second), (at, up - 0.38 - k * 0.15, -z - 0.018), lean, piece)
    # A warm tube over them.
    art.put("glow", beam((x - 0.4, 0.03, 0.03), 0.01, HOT), (0, y - 0.35, -z - 0.10), frame=piece)


def ramp_front(art, piece):
    """The high side of the ramp to the roof is what one looks at from inside the hall."""
    x, y, z = piece.half
    n = 14
    for i in range(n):
        art.put("paint", beam((x / n - 0.01, y - 0.06, 0.02), 0.008, (CREAM, shade(CORAL, 1.1))[i % 2], step=1.5), (-x + 2 * x * (i + 0.5) / n, 0, z + 0.0), frame=piece)
    words = text("WIN BIG", 1.5, 0.08, GOLD_GLOW, 1.1)
    art.put("paint", beam((width(words) / 2 + 0.5, 0.85, 0.05), 0.03, NAVY), (0, 0.5, z + 0.06), frame=piece)
    art.put("glow", words, (0, 0.5, z + 0.16), frame=piece)
    for i in range(26):
        for up in (y - 0.25, -y + 0.25):
            art.put("glow", ball(0.075, HOT if i % 2 else PINK_GLOW, sides=6), (-x + 0.15 + (2 * x - 0.3) * i / 25, up, z + 0.07), frame=piece)


def litter(art):
    """What the wind has left on the street: paper, leaves, sand."""
    r = random.Random(17)
    for i in range(170):
        x = r.uniform(-SHORE_X + 1, SHORE_X - 1)
        z = r.choice((SHORE_Z0 + 0.4 + abs(r.gauss(0, 1.6)), r.uniform(SHORE_Z0 + 2, SHORE_Z1 - 1)))
        size, a = r.uniform(0.06, 0.20), r.uniform(0, 360)
        color = r.choice((CREAM, WHITE, shade(CORAL, 0.8), (0.30, 0.22, 0.10), (0.22, 0.20, 0.08), (0.30, 0.22, 0.10)))
        mesh = Mesh()
        mesh.face([(-size, 0.0, size * 0.7), (size, 0.02, size * 0.6), (size * 0.9, 0.03, -size * 0.7), (-size * 0.8, 0.0, -size * 0.6)], color)
        art.put("plain", two_sided(mesh), (x, 0.012, z), quat(a))
    # Lids over what runs below.
    for x, z in ((-44, -47), (-2, -58), (18, -48), (44, -60), (3, -68)):
        art.put("paint", lathe([(0.48, 0.013), (0.44, 0.022), (0.0, 0.022)], (0.13, 0.13, 0.14), 24), (x, 0, z))
        for k in range(-3, 4):
            art.put("paint", beam((math.sqrt(0.16 - (k * 0.1) ** 2), 0.004, 0.015), 0.002, (0.24, 0.24, 0.25)), (x, 0.025, z + k * 0.1))


def city(art):
    """Hotels behind the shops, simpler the farther away."""
    r = art.random
    for i in range(26):
        x = -210 + i * 17 + r.uniform(-4, 4)
        far = r.choice((0, 0, 1, 2))
        z = -96 - far * 45 + r.uniform(-6, 6)
        w, h, d = r.uniform(6, 10), r.uniform(9, 17) + far * 9, r.uniform(6, 9)
        # Paler and more alike the farther away: the air between is part of the colour.
        air = (0.40, 0.52, 0.64)[far]
        hazy = lambda c: tuple(k * (1 - air) + h * air for k, h in zip(c, (0.46, 0.37, 0.36)))
        color = hazy(shade(r.choice((CREAM, PINK, WHITE, SKY, (0.72, 0.52, 0.40))), r.uniform(0.34, 0.52)))
        dark = shade(color, r.uniform(0.62, 0.72))
        art.put("plain", beam((w, h, d), 0.1, color), (x, h, z))
        art.put("plain", beam((w * 0.4, 1.5, d * 0.4), 0.1, shade(color, 0.8)), (x + r.uniform(-2, 2), 2 * h + 1.5, z))
        cols, rows = int(w / 1.3), int(h / 1.8)
        for a in range(cols):
            for b in range(rows):
                y = 3 + b * 3.6
                if y > 2 * h - 2 or r.random() < 0.12:
                    continue
                lit = r.random() < 0.22
                art.put("glow" if lit else "plain", quad(0.75, 0.95, shade(WARM, r.uniform(0.12, 0.3)) if lit else dark),
                        (x - w + 1.3 + a * (2 * w - 2.6) / max(1, cols - 1), y, z + d + 0.05))


def quad(w, h, color):
    mesh = Mesh()
    mesh.face([(-w, -h, 0), (w, -h, 0), (w, h, 0), (-w, h, 0)], color)
    return mesh


def beach(art):
    """Sand under the promenade, running into the sea on both sides."""
    for side in (-1, 1):
        x0, x1 = (SHORE_X, 420) if side > 0 else (-420, -SHORE_X)
        sheet = grid((x0, -1.5, -76), (x1 - x0, 0, 0), (0, 0, -90), 14, 3, (0.46, 0.35, 0.24), lambda p: (p[0], p[2]))
        art.put("sand", sheet)
        slope = grid((x0, SEA - 0.8, -34), (x1 - x0, 0, 0), (0, -SEA - 0.7, -42), 14, 8, (0.36, 0.27, 0.19), lambda p: (p[0], p[2]))
        art.put("sand", slope)
    r = art.random
    for i in range(26):  # parasols
        side = r.choice((-1, 1))
        x, z = side * r.uniform(SHORE_X + 8, SHORE_X + 110), r.uniform(-74, -56)
        y = -1.5 + (z + 76) / 42 * (SEA + 0.7) * 1.0 if z > -76 else -1.5
        c = r.choice((CORAL, TEAL, MUSTARD, PINK))
        art.put("cloth", two_sided(lathe([(1.7, 1.9), (0.9, 2.35), (0, 2.5)], sides=12, colors=lambda b, k, c=c: c if k % 2 else WHITE)), (x, y, z))
        art.put("paint", tube([(x, y - 0.3, z), (x, y + 2.4, z)], 0.04, WHITE, 5))


# ── The barge ──────────────────────────────────────────────────────────────


def sea_wall(art, piece):
    x, y, z = piece.half
    art.put("concrete", beam((x, y, z), 0.05, (0.62, 0.60, 0.58), step=4, faces="xXZ"), frame=piece)
    # Wet and green as far as the waves reach.
    line = SEA - piece.position[1]
    art.put("concrete", grid((-x, -y, z + 0.02), (2 * x, 0, 0), (0, line + 0.9 + y, 0), 24, 2, (0.16, 0.19, 0.14)), frame=piece)
    for i in range(13):
        art.put("concrete", beam((0.5, y, 0.35), 0.1, (0.55, 0.53, 0.52), step=3, faces="xXZ"), (-x + 2 * x * (i + 0.5) / 13, 0, z + 0.2), frame=piece)


def barge(art, piece):
    x, y, z = piece.half
    top(art, piece, "paint", shade(TEAL, 0.85), 2.0)
    art.put("paint", beam((x, 2.2, z), 0.08, shade(CORAL, 0.55), faces="xXzZ", step=3), (0, y - 2.22, 0), frame=piece)
    # The hull down into the water, red under the line and dark with weed at it.
    top_, line = y - 4.4, SEA - piece.position[1]
    for y1, y0, color in ((top_, line + 1.3, shade(NAVY, 1.5)), (line + 1.3, line + 1.05, WHITE),
                                 (line + 1.05, line + 0.35, shade(CORAL, 0.5)), (line + 0.35, -y, (0.05, 0.07, 0.05))):
        art.put("paint", beam((x - 0.02, (y1 - y0) / 2, z - 0.02), 0.0, color, faces="xXzZ", step=3), (0, (y1 + y0) / 2, 0), frame=piece)
    # Tyres along its side, weed and rust where the water reaches.
    for s in (-1, 1):
        for i in range(7):
            for end, turn in (((-x + 2 * x * (i + 0.5) / 7, s * (z + 0.12)), 0), ((s * (x + 0.12), -z + 2 * z * (i + 0.5) / 7), 90)):
                ring = [(0.42 * math.cos(k * math.pi / 6), 0.42 * math.sin(k * math.pi / 6), 0) for k in range(13)]
                art.put("rubber", tube(ring, 0.15, (0.05, 0.05, 0.05), 6), (end[0], y - 1.35, end[1]), quat(turn), frame=piece)
    # Yellow and black along the edge you land on.
    n = 24
    for i in range(n):
        at = -x + 2 * x * (i + 0.5) / n
        art.put("paint", grid((at - x / n, y + 0.01, -z + 0.7), (2 * x / n, 0, 0), (0, 0, -0.7), 1, 1, MUSTARD if i % 2 else DARK), frame=piece)
    # A target to aim for.
    for r0, r1, color in ((7.0, 5.6, WHITE), (4.2, 2.8, WHITE), (1.4, 0.0, CORAL)):
        art.put("paint", lathe([(r0, y + 0.012), (r1, y + 0.012)], color, 36), frame=piece)


def barge_rail(art, piece):
    x, y, z = piece.half
    art.put("paint", beam((x, y, z), 0.05, shade(CORAL, 0.8), step=2), frame=piece)
    art.put("paint", beam((x + 0.01, 0.10, z), 0.02, WHITE), (0, 0.05, 0), frame=piece)
    for i in range(max(1, round(z / 1.6))):
        at = -z + 0.8 + i * 3.2
        art.put("glow", ball(0.09, RED_GLOW if i % 2 else HOT, sides=6), (0, y + 0.05, at), frame=piece)


def metal_slab(art, piece):
    top(art, piece, "paint", STEEL)
    art.put("paint", beam(piece.half, 0.03, shade(STEEL, 0.7), step=3, faces="xXyzZ"), frame=piece)


# ── What the ground remembers ──────────────────────────────────────────────


def ribbon(points, wide, y):
    """A flat strip along a line on the ground: `u` across it, `v` along it in metres."""
    mesh, far = Mesh(), 0.0
    for i, (x, z) in enumerate(points):
        (ax, az), (bx, bz) = points[max(i - 1, 0)], points[min(i + 1, len(points) - 1)]
        long = math.hypot(bx - ax, bz - az)
        sx, sz = (bz - az) / long * wide / 2, -(bx - ax) / long * wide / 2
        far += math.hypot(x - points[i - 1][0], z - points[i - 1][1]) if i else 0.0
        for u, s in ((0, 1), (1, -1)):
            mesh.positions.append((x + s * sx, y, z + s * sz))
            mesh.normals.append((0, 1, 0))
            mesh.uvs.append((u, far))
            mesh.colors.append((1, 1, 1))
    for i in range(len(points) - 1):
        a = 2 * i
        mesh.indices += [a, a + 1, a + 3, a, a + 3, a + 2]
    return mesh


def bend(x, z, radius, start, end):
    n = max(3, round(abs(math.radians(end - start)) * radius / 0.9))
    at = lambda i: math.radians(start + (end - start) * i / n)
    return [(x + radius * math.sin(at(i)), z + radius * math.cos(at(i))) for i in range(n + 1)]


def old_rubber():
    """Where everybody brakes, slides and turns on the spot: two tyres side by side."""
    r = random.Random(12)
    mesh = Mesh()
    slides = [  # the middle of a slide, its radius, from where to where
        (0, 4, 15, 20, 130), (0, 4, 17, 200, 290), (0, 4, 13, 300, 390), (-22, 24, 11, 100, 215), (-22, 24, 13, -40, 60),
        (24, -12, 13, 150, 260), (24, -12, 16, 40, 120), (8, 38, 14, 60, 170), (-8, 40, 17, 180, 260), (-6, -20, 9, 0, 280),
        (30, 22, 6, 30, 380), (-30, -22, 7, 80, 300), (10, -30, 12, 190, 300), (-26, 44, 8, 200, 420), (18, 44, 5, 0, 330),
        (0, -57, 12, 70, 160), (24, -58, 10, 200, 330), (42, -56, 8, 20, 250), (-48, -56, 7, 60, 300),
    ]
    for x, z, radius, start, end in slides:
        turn = r.uniform(-8, 8)
        for side in (-0.82, 0.82):
            mesh.add(ribbon(bend(x, z, radius + side, start + turn, end + turn - 14 * (side > 0)), 0.24, 0.016))
    for x, z, long in ((0, 34, 13), (1.2, 30, 16), (-4, 0, 11), (4, 8, 12), (33, 12, 9), (-30, -36, 9), (-14, -8, 7), (14, 22, 8)):
        lean = r.uniform(-0.08, 0.08)  # straight on, before a ramp or a leg of the wheel
        for side in (-0.82, 0.82):
            mesh.add(ribbon([(x + side + lean * t, z + t) for t in [long * i / 8 for i in range(9)]], 0.24, 0.016))
    return mesh


def markings(art):
    """Paint that has seen many summers."""
    pale, warm, cool = shade(CREAM, 0.62), shade(CORAL, 0.62), shade(TEAL, 0.75)

    def patch(corners, color):
        mesh = Mesh()
        mesh.face([(x, 0.012, z) for x, z in corners], color)
        art.put("paint", mesh)

    # Yellow and black wherever the railing has gone: here one falls, or jumps.
    def hazard(from_, to, y=0.0):
        (x0, z0), (x1, z1) = from_, to
        far = math.hypot(x1 - x0, z1 - z0)
        dx, dz = (x1 - x0) / far, (z1 - z0) / far
        n = max(1, round(far / 1.1))
        for i in range(n):
            # Slanted, and 0.7 wide, to the left of the way from one end to the other.
            a, b = far * i / n, far * (i + 1) / n
            lean = lambda t: min(max(t + 0.5, 0.0), far)
            corners = [(a, 0.0), (b, 0.0), (lean(b), 0.7), (lean(a), 0.7)]
            mesh = Mesh()
            mesh.face([(x0 + dx * t + dz * w, y + 0.014, z0 + dz * t - dx * w) for t, w in corners], (shade(MUSTARD, 0.9), DARK)[i % 2])
            art.put("paint", mesh)

    for side, rails in RAILS.items():
        edge = SHORE_Z1 + 0.2
        for z0, z1 in rails + [(PIER_Z1, PIER_Z1)]:
            if z0 - edge > 2:
                ends = (side * PIER_X, edge + 0.2), (side * PIER_X, z0 - 0.2)
                hazard(*(ends if side > 0 else ends[::-1]))
            edge = z1
    hazard((21.8, PIER_Z1), (-21.8, PIER_Z1))
    hazard((LOW_X0, 12.8), (LOW_X0, 5.2), LOW_Y)

    # A ring road around the wheel, in dashes.
    for i in range(28):
        a, b = 360 * i / 28, 360 * i / 28 + 7.5
        line = bend(0, 4, 19, a, b)
        art.put("paint", ribbon(line, 0.45, 0.012 if i % 2 else 0.013), (0, 0, 0))
    # Arrows down the middle, to the big jump.
    for z in (28, 33, 38, 43):
        for s in (1, -1):
            corners = [(0, z + 1.7), (s * 2.4, z), (s * 2.4, z + 0.8), (0, z + 2.5)]
            patch(corners if s < 0 else corners[::-1], warm)
    # Boxes where cars line up.
    for x, z, yaw in ((-14, -12, 5), (14, 18, -175), (30, 34, -145)):
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        at = lambda u, v: (x + c * u + s * v, z - s * u + c * v)
        for u0, u1, v0, v1 in ((-1.7, 1.7, 2.8, 3.05), (-1.7, -1.45, -1.6, 2.8), (1.45, 1.7, -1.6, 2.8)):
            patch([at(u0, v1), at(u1, v1), at(u1, v0), at(u0, v0)], pale)
    # A sun on the boards at the way in from the shore.
    art.put("paint", lathe([(2.6, 0.012), (0.0, 0.012)], shade(MUSTARD, 0.7), 28), (-1, 0, -37))
    for i in range(16):
        a = 2 * math.pi * i / 16
        d, w = (math.sin(a), math.cos(a)), 0.32
        near, far = 3.1, 4.9 if i % 2 else 5.8
        tip = (-1 + d[0] * far, -37 + d[1] * far)
        left = (-1 + d[0] * near + d[1] * w, -37 + d[1] * near - d[0] * w)
        right = (-1 + d[0] * near - d[1] * w, -37 + d[1] * near + d[0] * w)
        patch([left, tip, right], warm if i % 2 else shade(MUSTARD, 0.7))
    # Lanes and a crossing on the promenade.
    for i in range(19):
        x = -52 + i * 5.6
        if not -36 < x < -4:
            patch([(x, -56.8), (x + 2.6, -56.8), (x + 2.6, -57.2), (x, -57.2)], pale)
    for i in range(9):
        z = -68 + i * 1.5
        patch([(8, z + 0.75), (12, z + 0.75), (12, z), (8, z)], pale)


# ── Which piece is drawn how ───────────────────────────────────────────────


def build():
    """What is near, and what is far: a mesh as wide as the beach can't be packed as
    small, because its corners have to be more exact."""
    layout = boardwalk.build()
    art, far = Art(), Art()
    far.random = art.random
    stalls = 0
    for piece in layout.pieces:
        tag, (x, y, z) = piece.tag, piece.half
        if tag in ("deck", "low_deck"):
            deck(art, piece)
        elif tag == "promenade":
            concrete_box(art, piece)
        elif tag == "sea_wall":
            sea_wall(art, piece)
        elif tag == "end_wall":
            art.put("concrete", beam(piece.half, 0.08, (0.95, 0.92, 0.88), step=2.5), frame=piece)
        elif tag == "bank":
            bank(art, piece)
        elif tag == "hall_roof":
            concrete_box(art, piece, (0.92, 0.88, 0.84))
            for t in (-1, 1):
                art.put("paint", beam((x, 0.30, 0.04), 0.02, TEAL), (0, 0, t * (z + 0.0)), frame=piece)
        elif tag == "hall_wall":
            art.put("paint", beam(piece.half, 0.04, CREAM, step=2.5), frame=piece)
            art.put("paint", beam((x, 0.35, z + 0.005), 0.02, shade(TEAL, 0.8)), (0, -y + 0.35, 0), frame=piece)
            if x < 10:  # one of the two at the front
                mural(art, piece)
                posters(art, piece)
        elif tag == "hall_column":
            art.put("paint", lathe([(x, -y), (x, -y + 0.5), (x * 0.8, -y + 0.6), (x * 0.8, y - 0.3), (x, y - 0.2), (x, y)],
                                   sides=16, colors=(TEAL, TEAL, WHITE, TEAL, TEAL)), frame=piece)
        elif tag in ("kicker", "roof_ramp", "big_ramp", "coaster_foot") or (tag == "low_ramp" and piece.shape == "WEDGE"):
            ramp(art, piece, arrows=None if tag == "coaster_foot" else CREAM)
            if tag == "roof_ramp":
                ramp_front(art, piece)
        elif tag == "low_ramp":
            deck(art, piece)
            chevrons(art, piece, CREAM, 3)
        elif tag == "rail":
            railing(art, piece)
        elif tag == "pilings":
            for i in range(int(z / 0.5)):
                art.put("planks", tube([(0, -y, -z + i + 0.5), (0, y, -z + i + 0.5)], 0.3, shade(DARK_WOOD, art.random.uniform(0.8, 1.2)), 7, caps=False), frame=piece)
            art.put("planks", beam((x * 0.6, y, z), 0.01, shade(DARK_WOOD, 0.5)), frame=piece)
        elif tag == "shed":
            shed(art, piece)
        elif tag in ("coaster", "coaster_kicker"):
            track(art, piece)
            if tag == "coaster_kicker":
                chevrons(art, piece, MUSTARD, 3)
        elif tag == "coaster_post":
            art.put("paint", tube([(0, -y, 0), (0, y, 0)], x, CREAM, 10), frame=piece)
            art.put("concrete", lathe([(x, -y), (x, -y + 0.35), (0, -y + 0.36)], (0.8, 0.8, 0.8), 10), frame=piece)
        elif tag == "coaster_rail":
            art.put("paint", beam((x, 0.08, z), 0.03, CREAM, step=3), (0, y - 0.08, 0), frame=piece)
            for i in range(max(1, round(z / 1.0)) + 1):
                art.put("paint", beam((0.05, y - 0.08, 0.05), 0.01, CORAL), (0, -0.08, -z + 0.1 + (2 * z - 0.2) * i / max(1, round(z / 1.0))), frame=piece)
        elif tag == "wheel_foot":
            wheel_foot(art, piece)
        elif tag == "carousel_floor":
            carousel_floor(art, piece)
        elif tag == "carousel_core":
            carousel(art, piece)
        elif tag == "stall":
            stall(art, piece, stalls)
            stalls += 1
        elif tag == "bumper":
            bumper(art, piece)
        elif tag == "barge":
            barge(art, piece)
        elif tag == "barge_rail":
            barge_rail(art, piece)
        elif tag == "gangway":
            metal_slab(art, piece)
        elif tag != "shops":
            raise ValueError(f"nobody draws a {tag}")

    shops(art)
    hall(art, layout)
    wheel_frame(art)
    for x, z in ((30, 40), (17, 40)):
        trestle(art, x, z, "z", COASTER_Y)
    sea_trestles(art)
    posts_under(art, -PIER_X + 1, PIER_X - 1, SHORE_Z1 + 3, PIER_Z1 - 1, -DECK)
    posts_under(art, -61, -PIER_X - 1, -25, 41, -4.0)
    # Lights from roof to roof, on short poles.
    roofs = {"a": (20, -24), "b": (-20, -22), "c": (27, 10), "d": (-30, -6), "e": (12, 24), "f": (-6, -34)}
    for x, z in roofs.values():
        art.put("paint", tube([(x, 3.2, z), (x, 6.2, z)], 0.05, WHITE, 6))
    for one, two in ("fb", "fa", "bd", "ec"):
        (ax, az), (bx, bz) = roofs[one], roofs[two]
        bulbs(art, (ax, 6.1, az), (bx, 6.1, bz), 1.1, round(math.hypot(ax - bx, az - bz) / 1.3))
    for x, z, h in ((-66, -66, 11), (-67, -54, 13), (66, -62, 12), (67, -50, 10), (-52, -82, 17), (-24, -83, 19), (8, -82, 18), (33, -83, 20),
                    (58, -82, 17), (-80, -70, 12), (84, -72, 13), (-98, -74, 11), (104, -70, 12), (-120, -72, 13), (126, -75, 12)):
        palm(far if abs(x) > 70 or z < -80 else art, x, z, h, -1.5 if abs(x) > SHORE_X else 0)
    city(far)
    beach(far)
    markings(art)
    litter(art)
    return art, far
