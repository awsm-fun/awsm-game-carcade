"""Gladeport as you see it, built around the pieces the game collides with.

As in pier.py: whatever can be hit has the size of its piece, and anything more is out
of reach.
"""

import math
import random

import gladeport
from bundle import Mesh, ball
from gladeport import (ARM, BACK, BODY, BOG, CAUSEWAYS, EAST, FRONT, HANGAR, HEADING, NORTH, PAD, PLANE, RUNWAY, SOUTH, TERMINAL, TOWER, WEST, WIDE)
from kit import Art, beam, grid, lathe, shade, text, tube, two_sided
from layout import quat, rotate
from pier import DARK, STEEL, ribbon
from port import bar, dashes, flat, lying, sheet, slope
from things import color3

TAR, CONCRETE, OLD = (0.92, 0.95, 0.94), (0.50, 0.49, 0.43), (0.36, 0.35, 0.29)
EARTH, WET_EARTH, GRASS, DRY = (0.215, 0.160, 0.085), (0.060, 0.046, 0.026), (0.110, 0.150, 0.045), (0.330, 0.290, 0.120)
DIRT, MUDDY, TURF = (1.0, 0.74, 0.42), (0.34, 0.25, 0.14), (0.40, 0.56, 0.16)  # on the asphalt's grit, which is dark
SKIN, RED, GOLD, RUST = (0.74, 0.76, 0.77), (0.50, 0.050, 0.035), (0.80, 0.44, 0.05), (0.36, 0.17, 0.085)
CREAM, TEAL, FADED, INK, IVORY = (0.62, 0.57, 0.44), (0.09, 0.27, 0.25), (0.66, 0.65, 0.58), (0.030, 0.034, 0.036), (0.78, 0.76, 0.68)
YELLOW = (0.72, 0.43, 0.025)
LEAF = ((0.040, 0.070, 0.024), (0.060, 0.088, 0.028), (0.085, 0.100, 0.034), (0.032, 0.056, 0.030))
THICKET = (0.095, 0.145, 0.050)
SINKS = -1.2  # where the mud is: water() in app/src/game/view.c
SOCKS = ((0.0, -0.4, -24.0), (-20.0, -0.4, 21.2), (25.0, 6.0, 50.0))  # in the bog and on a tank, where nobody drives. As in storm_view.c
POLE = 5.0
MIDDLE = sum(RUNWAY) / 2


def tint(r, color, much=0.12):
    return shade(color, r.uniform(1 - much, 1 + much))


# ── The ground ─────────────────────────────────────────────────────────────


def tarred(x, z):
    """Where the ground is asphalt instead of the apron's concrete."""
    return z < RUNWAY[1] + 2 or z > BOG[3] or x > 33


def ground(art, piece):
    x0, x1 = piece.position[0] - piece.half[0], piece.position[0] + piece.half[0]
    z0, z1 = piece.position[2] - piece.half[2], piece.position[2] + piece.half[2]
    size, r = 2.5, random.Random(int(x0 * 7 + z0))
    nx, nz = math.ceil((x1 - x0) / size - 1e-6), math.ceil((z1 - z0) / size - 1e-6)
    for i in range(nx):
        for k in range(nz):
            a, c = x0 + i * size, z0 + k * size
            b, d = min(a + size, x1), min(c + size, z1)
            dark = piece.tag == "causeway" or tarred((a + b) / 2, (c + d) / 2)
            tone = r.uniform(0.90, 1.06) * (1.35 if dark and r.random() < 0.06 else 1.0) * (0.78 if not dark and r.random() < 0.10 else 1.0)
            art["asphalt" if dark else "concrete"].face([(a, 0, d), (b, 0, d), (b, 0, c), (a, 0, c)], shade(TAR if dark else CONCRETE, tone),
                                                        uvs=[(p, q) for p, q in ((a, d), (b, d), (b, c), (a, c))])
            if not dark and k % 2 == 0 and i % 2 == 0:  # slabs, and what grows between them
                for box in ((a, b, c, c + 0.05), (a, a + 0.05, c, d)):
                    flat(art, [(box[0], box[2]), (box[1], box[2]), (box[1], box[3]), (box[0], box[3])], shade(EARTH, 0.5), 0.010, "plain")


def bank_down(art, x0, z0, x1, z1):
    """The side of the bog, seen from its left as one goes from 0 to 1: a crust of asphalt,
    and wet earth under it."""
    along = (x1 - x0, 0, z1 - z0)
    n = max(1, round(math.hypot(along[0], along[2]) / 2.5))
    for top, low, color in ((0, -0.22, DIRT), (-0.22, -2.4, MUDDY)):
        art["earth"].add(grid((x0, top, z0), along, (0, low - top, 0), n, 1, color, lambda p: (p[0] + p[2], p[1])))


def bog(art):
    x0, x1, z0, z1 = BOG
    cuts = [x0, *sum(CAUSEWAYS, ()), x1]
    for a, b in zip(cuts[::2], cuts[1::2]):
        bank_down(art, a, z0, b, z0)
        bank_down(art, b, z1, a, z1)
        bank_down(art, a, z1, a, z0)
        bank_down(art, b, z0, b, z1)
        for z, out in ((z0, -1), (z1, 1)):
            stripes(art, a + 0.3, b - 0.3, *sorted((z + out * 0.7, z + out * 2.0)))
    for side, x in enumerate(cuts[1:-1], 1):
        out = 1 if side % 2 else -1
        stripes(art, *sorted((x + out * 0.1, x + out * 1.3)), z0 + 3, z1 - 3)
    bank_down(art, ARM[0], ARM[2], ARM[0], SOUTH)
    bank_down(art, ARM[1], SOUTH, ARM[1], ARM[2])
    bank_down(art, ARM[1], ARM[2], ARM[0], ARM[2])
    stripes(art, ARM[0], ARM[1], ARM[2] + 0.7, ARM[2] + 2.0)


def stripes(art, x0, x1, z0, z1):
    """Yellow and black beside an edge, on the ground: here it goes down."""
    long_x = x1 - x0 > z1 - z0
    count = max(1, round(max(x1 - x0, z1 - z0) / 1.2))
    for i in range(count):
        a, b, color = i / count, (i + 1) / count, YELLOW if i % 2 == 0 else INK
        if long_x:
            p, q = x0 + (x1 - x0) * a, x0 + (x1 - x0) * b
            corners = [(p, z1), (q, z1), (min(q + 0.5, x1), z0), (min(p + 0.5, x1), z0)]
        else:
            p, q = z0 + (z1 - z0) * a, z0 + (z1 - z0) * b
            corners = [(x0, q), (x1, min(q + 0.5, z1)), (x1, min(p + 0.5, z1)), (x0, p)]
        flat(art, corners, color, 0.014)


def markings(art):
    """A runway that nobody has painted for years."""
    r = random.Random(6)
    for z in (RUNWAY[0] + 0.6, RUNWAY[1] - 0.6):
        for x0, x1 in ((WEST + 9, -16), (16, EAST - 9)):
            dashes(art, (x0, z), (x1, z), 0.16, FADED, 6.5, 0.25)
    for side in (-1, 1):
        end = WEST + 10 if side < 0 else EAST - 10
        for i in range(-5, 6):  # its first stripes
            if i:
                flat(art, [(end, MIDDLE + i * 1.5 - 0.42), (end - side * 7, MIDDLE + i * 1.5 - 0.42), (end - side * 7, MIDDLE + i * 1.5 + 0.42), (end, MIDDLE + i * 1.5 + 0.42)],
                     tint(r, FADED))
        lying(art, "09" if side < 0 else "27", 6.0, end - side * 12, MIDDLE, -90 * side)
        for i in range(4):
            x = end - side * (18 + i * 5.2)
            if abs(x) > 17:
                flat(art, [(x - 1.6, MIDDLE - 0.28), (x + 1.6, MIDDLE - 0.28), (x + 1.6, MIDDLE + 0.28), (x - 1.6, MIDDLE + 0.28)], tint(r, FADED))
    # Yellow lines lead the airliners to the terminal, and one of them never got there.
    dashes(art, (-52, -26), (-24, -26), 0.10, YELLOW, 3.0, 0.4)
    dashes(art, (-50, -30), (-50, 16), 0.10, YELLOW, 3.0, 0.4)
    dashes(art, (WEST + 8, 40.5), (EAST - 18, 40.5), 0.09, FADED)
    dashes(art, (40, -28), (40, 18), 0.09, FADED)
    # The way up the wing, to be seen from the runway.
    foot, turn = gladeport.on_plane(gladeport.WING, gladeport.FOOT), HEADING - 90
    s, c = math.sin(math.radians(turn)), math.cos(math.radians(turn))
    for i in range(4):
        far = 2.0 + 3.2 * i
        for side in (-1, 1):
            corners = [(0, 1.5 - far), (side * 2.2, -far), (side * 2.2, -0.9 - far), (0, 0.6 - far)]
            corners = [(foot[0] + u * c + w * s, foot[1] - u * s + w * c) for u, w in corners]
            flat(art, corners if side < 0 else corners[::-1], YELLOW, 0.016)
    lying(art, "SLOW", 2.6, 27, 16, 0)
    lying(art, "TOO LATE", 1.6, 27, 22, 0)
    lying(art, "SLOW", 2.6, -30, 16, 0)
    # Oil and water where the pickups wait: their light is seen on dark ground.
    for (x, y, z), _ in gladeport.build().pickups:
        if y == 0:
            surface, base = ("asphalt", TAR) if tarred(x, z) or BOG[2] < z < BOG[3] else ("concrete", CONCRETE)
            puddle(art, surface, base, x, z, r.uniform(1.9, 2.7), r)


def puddle(art, surface, base, x, z, wide, r, dark=0.35):
    n = 16
    far = [wide * r.uniform(0.85, 1.15) for _ in range(n)]
    at = lambda k, part: (x + math.cos(k * math.tau / n) * far[k % n] * part, 0.016, z - math.sin(k * math.tau / n) * far[k % n] * part)
    for k in range(n):
        mesh = Mesh()
        mesh.face([(x, 0.016, z), at(k, 0.6), at(k + 1, 0.6)], base)
        mesh.face([at(k, 0.6), at(k, 1), at(k + 1, 1), at(k + 1, 0.6)], base)
        mesh.colors = [shade(base, tone) for tone in (dark, dark, dark, dark, 1, 1, dark)]
        mesh.uvs = [(q[0], q[2]) for q in mesh.positions]
        art[surface].add(mesh)


def dirt(art, piece, color=DIRT, grass=0.5):
    """A slope of earth: tracks up its middle, and grass where nobody drives."""
    x, y, z = piece.half
    r, far = random.Random(int(piece.position[0] * 3 + piece.position[2])), 2 * math.hypot(y, z)
    nx, nz = max(4, round(2 * x / 1.1)), max(4, round(far / 1.1))
    top = grid((-x, y, z), (2 * x, 0, 0), (0, -2 * y, -2 * z), nx, nz, color, lambda p: ((p[2] + z) / (2 * z) * far, p[0]))
    colors = []
    for p in top.positions:
        beside = abs(p[0]) / x
        green = max(0.0, min(1.0, (beside - 0.55) * 2.4 + r.uniform(-0.35, 0.35))) * grass
        track = 0.62 if 0.22 < beside < 0.5 else 1.0
        base = tuple(a + (b - a) * green for a, b in zip(shade(color, track), TURF))
        colors.append(shade(base, r.uniform(0.86, 1.12)))
    top.colors = colors
    art.put("earth", top, frame=piece)
    for s in (-1, 1):
        corners = [(s * x, -y, z), (s * x, -y, -z), (s * x, y, z)]
        side = Mesh()
        side.face(corners if s > 0 else corners[::-1], shade(color, 0.7), uvs=[(p[2], p[1]) for p in (corners if s > 0 else corners[::-1])])
        art.put("earth", side, frame=piece)
    back = grid((x, -y, z), (-2 * x, 0, 0), (0, 2 * y, 0), 4, 2, shade(color, 0.6), lambda p: (p[0], p[1]))
    back.normals = [(0, 0, 1)] * len(back.positions)
    art.put("earth", flipped(back), frame=piece)


def flipped(mesh):
    for t in range(0, len(mesh.indices), 3):
        mesh.indices[t + 1], mesh.indices[t + 2] = mesh.indices[t + 2], mesh.indices[t + 1]
    return mesh


def lip(art, piece):
    """The runway's broken end: up like a page, with stripes where it stops."""
    slope(art, piece, shade(TAR, 0.95), "asphalt", FADED)
    x, y, z = piece.half
    angle, far = math.degrees(math.atan2(y, z)), 2 * math.hypot(y, z)
    count = round(2 * x / 1.2)
    for i in range(count):
        a, b = -x + 2 * x * i / count, -x + 2 * x * (i + 1) / count
        part = beam(((b - a) / 2, 0.003, 0.62), 0, YELLOW if i % 2 == 0 else INK, faces="Y")
        art.put("paint", part, rotate_about((a + b) / 2, 0.012, far / 2 - 0.65, angle), quat(0, angle), piece)
    r = random.Random(int(piece.position[0]))
    for i in range(8):  # its broken edge
        w, d = r.uniform(0.5, 1.5), r.uniform(0.12, 0.35)
        art.put("concrete", beam((w, 0.11, d), 0.02, tint(r, OLD)), (r.uniform(-x + 2, x - 2), y - 0.13, z + d * 0.6), quat(r.uniform(-6, 6), r.uniform(-14, 4)), piece)


def rotate_about(x, y, z, angle):
    """On a slope through the middle of its piece: `z` metres up it, `y` over it."""
    a = math.radians(angle)
    return (x, z * math.sin(a) + y * math.cos(a), z * math.cos(a) - y * math.sin(a))


def kerb(art, piece):
    x, y, z = piece.half
    art.put("concrete", beam((x, y, z), 0.05, shade(CONCRETE, 1.15), step=2.5), frame=piece)
    art.put("paint", beam((max(x - 0.05, 0.02), 0.004, max(z - 0.05, 0.02)), 0, IVORY, faces="Y"), (0, y + 0.004, 0), frame=piece)


# ── The airliner. Its parts lie along +Z, its left is +X ───────────────────

HALF = WIDE / 2
HULL = [(HALF, 0.0), (HALF, 1.0), (HALF, 2.0), (HALF, 2.85), (HALF - 0.12, 3.40), (HALF - 0.45, 3.86), (HALF - 1.1, 4.13), (HALF - 1.9, BODY)]
HULL = HULL + [(0.0, BODY)] + [(-x, y) for x, y in reversed(HULL)]


def shell(part, z0, z1, r):
    """Its skin in panels, each a little different, and what lines it inside."""
    n = max(1, round((z1 - z0) / 1.5))
    for i in range(n):
        a, b = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
        for k, ((x0, y0), (x1, y1)) in enumerate(zip(HULL, HULL[1:])):
            color = shade(SKIN, r.uniform(0.86, 1.06) * (0.55 if max(y0, y1) < 1.1 else 1.0))
            surface = "skin"
            if 1.95 <= min(y0, y1) and max(y0, y1) <= 2.9 and k in (2, len(HULL) - 4):
                color, surface = shade(RED, r.uniform(0.9, 1.05)), "paint"
            m = Mesh()
            m.face([(x0, y0, a + 0.012), (x1, y1, a + 0.012), (x1, y1, b - 0.012), (x0, y0, b - 0.012)][::-1], color)
            part.put(surface, m)
            joint = Mesh()  # dark between the panels
            joint.face([(x0 * 0.998, y0 * 0.998, b - 0.012), (x1 * 0.998, y1 * 0.998, b - 0.012), (x1 * 0.998, y1 * 0.998, b + 0.012), (x0 * 0.998, y0 * 0.998, b + 0.012)][::-1], INK)
            part.put("plain", joint)
        for s in (-1, 1):  # a window in each panel, in the red
            z = (a + b) / 2
            part.put("glass", beam((0.012, 0.23, 0.17), 0, (0.05, 0.07, 0.08), faces="xX"), (s * (HALF + 0.006), 2.44, z))
            part.put("paint", beam((0.010, 0.29, 0.23), 0, IVORY, faces="xX"), (s * HALF, 2.44, z))
        # Inside: panels, ribs, and lockers over the heads of whoever sat there.
        inner, roof = HALF - 0.4, BODY - 0.5
        lining = shade((0.44, 0.42, 0.35), r.uniform(0.7, 1.0) * (0.35 if r.random() < 0.18 else 1.0))
        for s in (-1, 1):
            sheet(part, "plain", (s * inner, 0.02, a if s < 0 else b), (0, 0, (b - a) * (1 if s < 0 else -1)), (0, roof, 0), lining)
            if r.random() < 0.8:
                part.put("plain", beam((0.22, 0.20, (b - a) / 2 - 0.05), 0.04, shade(lining, 1.15)), (s * (inner - 0.22), roof - 0.30, (a + b) / 2))
            part.put("glass", beam((0.01, 0.23, 0.17), 0, (0.40, 0.26, 0.11) if s > 0 else (0.10, 0.13, 0.13), faces="xX"), (s * (inner - 0.012), 2.44, (a + b) / 2))
            part.put("steel", beam((0.05, roof / 2, 0.05), 0, shade(STEEL, 0.5)), (s * (inner - 0.05), roof / 2, a))
        sheet(part, "plain", (inner, roof, b), (0, 0, a - b), (-2 * inner, 0, 0), shade(lining, 0.7))
        part.put("steel", beam((inner, 0.06, 0.06), 0, shade(STEEL, 0.45)), (0, roof - 0.05, a))
        if i % 2:
            part.put("glow", beam((0.09, 0.02, (b - a) * 0.36), 0, (1.0, 0.80, 0.50), faces="y"), (0, roof - 0.03, (a + b) / 2))


def torn(part, z, out, r):
    """Where it broke: skin in rags, and the ends of its frame."""
    for (x0, y0), (x1, y1) in zip(HULL, HULL[1:]):
        count = max(1, round(math.dist((x0, y0), (x1, y1)) / 0.42))
        for i in range(count):
            t0, t1 = i / count, (i + 1) / count
            a = (x0 + (x1 - x0) * t0, y0 + (y1 - y0) * t0, z)
            b = (x0 + (x1 - x0) * t1, y0 + (y1 - y0) * t1, z)
            long, bent = r.uniform(0.10, 0.62), r.uniform(0.96, 1.03)
            tip = ((a[0] + b[0]) / 2 * bent, max((a[1] + b[1]) / 2 * bent, 0.05), z + out * long)
            m = Mesh()
            m.face([a, b, tip], shade(SKIN, r.uniform(0.45, 0.95)))
            part.put("skin", two_sided(m))
    inner, roof = HALF - 0.4, BODY - 0.5
    for s in (-1, 1):
        part.put("paint", beam((0.2, BODY / 2 - 0.1, 0.03), 0, YELLOW, faces="zZ"), (s * (HALF - 0.2), BODY / 2 - 0.2, z + out * 0.01))
    part.put("paint", beam((inner, 0.22, 0.03), 0, YELLOW, faces="zZ"), (0, roof + 0.22, z + out * 0.01))


def rounded(points, long, blunt, turn_eye=None):
    """What closes the hull in front: its outline shrinks towards a point `long` metres on."""
    mesh, rows = Mesh(), 9
    middle = 1.75
    ring = lambda t: [(x * f(t), middle + (y - middle) * f(t), long * t) for x, y in points]
    f = lambda t: max(1 - t**blunt, 0.0) ** 0.62
    for i in range(rows):
        t0, t1 = i / rows, (i + 1) / rows
        a, b = ring(t0), ring(t1)
        for k in range(len(points) - 1):
            corners = [a[k], b[k], b[k + 1], a[k + 1]]
            mesh.face(corners if i < rows - 1 else [a[k], b[k], a[k + 1]], shade(SKIN, 0.94 + 0.08 * ((i + k) % 2)) if i < rows - 2 else RED)
    return mesh


def nose(art_part):
    """Swung up over the way in, to load it. Somebody has painted it: now it is a mouth."""
    part = Art(21)
    ring = HULL + [HULL[0]]
    part.put("skin", rounded(ring, 5.6, 2.2))
    lining = Mesh()  # what one sees from below
    lining.face([(x * 0.99, y, 0.0) for x, y in HULL], (0.20, 0.012, 0.012))
    part.put("paint", two_sided(lining))
    middle = 2.0
    for (x0, y0), (x1, y1) in zip(ring, ring[1:]):  # teeth all round it
        count = max(1, round(math.dist((x0, y0), (x1, y1)) / 0.72))
        for i in range(count):
            a, b = i / count, (i + 1) / count
            p, q = (x0 + (x1 - x0) * a, y0 + (y1 - y0) * a), (x0 + (x1 - x0) * b, y0 + (y1 - y0) * b)
            m = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
            inwards = (-m[0] * 0.10, (middle - m[1]) * 0.14)
            tooth = Mesh()
            tooth.face([(*p, -0.03), (*q, -0.03), (m[0] + inwards[0], m[1] + inwards[1], -0.95)], (0.34, 0.31, 0.23))
            part.put("lit", two_sided(tooth))
    for s in (-1, 1):  # its eyes are where its chin was, as it is open
        part.put("lit", ball(0.85, (0.50, 0.42, 0.24), 20), (s * 1.75, 0.0, 0.95))
        part.put("paint", ball(0.36, INK, 14), (s * 1.60, -0.60, 0.72))
        part.put("steel", tube([(s * 2.6, 3.8, -0.4), (s * 2.6, 2.6, 0.4)], 0.09, shade(STEEL, 0.7), 6))
    turn = quat(0, 74)
    hinge = (0, BODY, FRONT[1])
    for name, mesh in part.surfaces.items():
        moved = Mesh()
        moved.add(mesh, (0, -BODY, 0))
        art_part.put(name, moved, hinge, turn)


def tail(part):
    """The fin: swept, red, with a cloud that has seen better days."""
    z0, low, top = BACK[0], BODY - 0.05, BODY + 10
    outline = [(z0 + 6.0, low), (z0 + 2.6, top), (z0 - 0.2, top), (z0, low)]
    for s in (-1, 1):
        n = 6
        for i in range(n):
            a, b = i / n, (i + 1) / n
            at = lambda front, t: (s * (0.25 - 0.10 * t), low + (top - low) * t, (outline[0][0] + (outline[1][0] - outline[0][0]) * t) if front else (outline[3][0] + (outline[2][0] - outline[3][0]) * t))
            corners = [at(False, a), at(True, a), at(True, b), at(False, b)]
            m = Mesh()
            m.face(corners[::-1] if s > 0 else corners, shade(RED if not 1 <= i <= 1 else IVORY, 1.0 + 0.04 * (i % 2)))
            part.put("paint", m)
        for x, y, size in ((0.0, 0.0, 0.85), (0.85, 0.12, 0.62), (-0.85, 0.10, 0.60)):
            cloud = lathe([(size, 0), (size * 0.96, 0.02), (0, 0.02)], IVORY, 20)
            part.put("paint", cloud, (s * 0.21, low + 5.6 + y, z0 + 2.1 + x), quat(0, 0, -90 * s))
        part.put("paint", text("?", 1.5, 0.0, RED), (s * 0.24, low + 5.6, z0 + 2.1), quat(90 * s))
    for a, b in zip(outline, outline[1:]):
        m = Mesh()
        m.face([(-0.25, a[1], a[0]), (0.25, a[1], a[0]), (0.15, b[1], b[0]), (-0.15, b[1], b[0])], shade(RED, 0.8))
        part.put("paint", two_sided(m))


def airliner(art):
    r, part = random.Random(14), Art(14)
    for z0, z1 in (FRONT, BACK):
        shell(part, z0, z1, r)
    for z, out in ((FRONT[0], -1), (BACK[1], 1), (BACK[0], -1)):
        torn(part, z, out, r)
    for s in (-1, 1):
        part.put("paint", text("MAYBE AIR", 1.75, 0.0, RED), (s * (HALF + 0.012), 1.12, FRONT[0] + 6.2), quat(90 * s))
        part.put("paint", text("CARGO", 1.75, 0.0, RED), (s * (HALF + 0.012), 1.12, BACK[0] + 11.5), quat(90 * s))
    nose(part)
    tail(part)
    # Which way out, over each mouth.
    for z, out in ((FRONT[0], -1), (FRONT[1] - 0.6, 1), (BACK[0], -1), (BACK[1], 1)):
        part.put("glow", text("EXIT", 0.5, 0.01, (0.20, 1.0, 0.42)), (0, BODY - 0.88, z - out * 0.06), quat(180 if out > 0 else 0))
    for name, mesh in part.surfaces.items():
        art[name].add(mesh, (PLANE[0], 0, PLANE[1]), quat(HEADING))


def wing(art, piece, upper):
    """To drive on. Chevrons point to where one jumps."""
    x, y, z = piece.half
    r = random.Random(3)
    n = round(2 * z / 1.9)
    for i in range(n):
        a, b = -z + 2 * z * i / n, -z + 2 * z * (i + 1) / n
        for k in range(4):
            c, d = -x + 2 * x * k / 4, -x + 2 * x * (k + 1) / 4
            art.put("skin", grid((c + 0.012, y, b - 0.012), (d - c - 0.024, 0, 0), (0, 0, a - b + 0.024), 1, 1, shade(SKIN, r.uniform(0.84, 1.04))), frame=piece)
    art.put("skin", beam((x - 0.02, y - 0.006, z - 0.02), 0.10, shade(SKIN, 0.55)), frame=piece)
    front = lathe([(0.225, -z + 0.05), (0.225, z - 0.05)], shade(SKIN, 1.05), 12)
    for s in (-1, 1):
        art.put("skin", front, (s * (x - 0.03), 0, 0), quat(0, 90), piece)
        art.put("paint", beam((0.10, 0.003, z - 0.1), 0, INK, faces="Y"), (s * (x - 0.55), y + 0.012, 0), frame=piece)
    up = 1 if piece.position[1] > 5 or not upper else -1
    way = 1  # the pieces run from the ground up, and out to the upper tip
    for i in range(3 if not upper else 4):
        at = -z + 3.0 + i * (2 * z - 5.0) / (3 if upper else 2.4)
        for s in (-1, 1):
            m = Mesh()
            corners = [(0, y + 0.014, at + 1.3 * way), (s * 1.7, y + 0.014, at), (s * 1.7, y + 0.014, at - 0.62), (0, y + 0.014, at + 0.68)]
            m.face(corners if s > 0 else corners[::-1], RED)
            art.put("paint", m, frame=piece)
    for s in (-1, 1):  # lamps along its edges, all the way up
        for i in range(round(2 * z / 1.8)):
            art.put("glow", beam((0.07, 0.03, 0.16), 0, (1.0, 0.62, 0.16)), (s * (x - 0.22), y + 0.02, -z + 0.9 + i * 1.8), frame=piece)
    if upper:
        art.put("paint", beam((x - 0.1, 0.003, 0.55), 0, RED, faces="Y"), (0, y + 0.013, z - 0.6), frame=piece)
        for s in (-1, 1):
            art.put("lamp", ball(0.12, (1.0, 0.05, 0.03), 10), (s * (x - 0.2), -0.05, z + 0.03), frame=piece)
    art.put("paint", text("PLEASE STEP", 0.55, 0.0, INK), (x - 1.0, y + 0.015, 0), quat(-90, 90), piece)
    del up


def tailplane(art, piece):
    x, y, z = piece.half
    art.put("skin", beam((x, y, z), 0.10, shade(SKIN, 0.9), step=1.6), frame=piece)
    art.put("paint", beam((x - 0.1, 0.003, 0.4), 0, RED, faces="Y"), (0, y + 0.004, z * (1 if piece.half else 1) - 0.5), frame=piece)


def engine(art, piece):
    """It holds the wing up now, standing on its mouth."""
    r, high = piece.half[0], 2 * piece.half[1]
    x, _, z = piece.position
    profile = [(r - 0.25, 0.0), (r - 0.05, 0.05), (r, 0.25), (r, 1.7), (r - 0.08, 2.4), (r - 0.30, 3.2), (r - 0.34, 3.4)]
    art.put("skin", lathe(profile, SKIN, 26, colors=lambda b, k: RED if b in (1, 2) and False else shade(SKIN, 0.92 + 0.10 * (k % 2))), (x, 0, z))
    art.put("paint", lathe([(r + 0.006, 1.0), (r + 0.006, 1.5)], RED, 26), (x, 0, z))
    art.put("metal", lathe([(r - 0.42, 3.35), (r - 0.5, 4.1), (0.24, high)], shade(STEEL, 0.55), 20), (x, 0, z))


# ── Buildings ──────────────────────────────────────────────────────────────


def box_of(piece):
    p, h = piece.position, piece.half
    return p[0] - h[0], p[0] + h[0], p[1] - h[1], p[1] + h[1], p[2] - h[2], p[2] + h[2]


def terminal(art):
    """From when flying was elegant."""
    x0, x1, z0, z1, top = TERMINAL
    r = random.Random(8)
    low = top - 0.5
    for a, b in ((z0, -4.5), (4.5, z1)):
        for x, out in ((x1, 1), (x0, -1)):
            p, q = (b, a) if out > 0 else (a, b)
            sheet(art, "plaster", (x, 0, p), (0, 0, q - p), (0, 1.0, 0), shade(TEAL, 0.9))
            sheet(art, "plaster", (x, 1.0, p), (0, 0, q - p), (0, low - 1.0, 0), CREAM)
            n = round((b - a) / 1.9)
            for i in range(n):  # a band of windows
                z = a + (b - a) * (i + 0.5) / n
                kind = r.random()
                lit, broken = kind < 0.22, kind > 0.82
                art.put("lit" if lit else "glass", beam((0.012, 0.62, 0.80), 0, (0.36, 0.135, 0.026) if lit else ((0.012, 0.014, 0.014) if broken else (0.07, 0.10, 0.10)), faces="xX"), (x + out * 0.012, 2.35, z))
                art.put("paint", beam((0.03, 0.70, 0.05), 0, IVORY, faces="xXzZ"), (x + out * 0.03, 2.35, z - 0.88))
            for y in (1.66, 3.04):
                art.put("paint", beam((0.04, 0.05, (b - a) / 2 - 0.05), 0, IVORY), (x + out * 0.03, y, (a + b) / 2))
        for z, out in ((a, -1), (b, 1)):
            p, q = (x0, x1) if out > 0 else (x1, x0)
            inside = abs(z) < 5
            sheet(art, "plaster", (p, 0, z), (q - p, 0, 0), (0, 1.0, 0), shade(TEAL, 0.8 if inside else 0.9))
            sheet(art, "plaster", (p, 1.0, z), (q - p, 0, 0), (0, low - 1.0, 0), shade(CREAM, 0.8 if inside else 1.0))
    sheet(art, "plaster", (x0, low, -4.5), (x1 - x0, 0, 0), (0, 0, 9.0), shade(CREAM, 0.55))
    # The roof's edge, and the roof.
    for x, out in ((x0, -1), (x1, 1)):
        bar(art, *sorted((x, x - out * 0.02)), low, top, z0, z1, IVORY, "xX", "plaster")
    for z, out in ((z0, -1), (z1, 1)):
        bar(art, x0, x1, low, top, *sorted((z, z - out * 0.02)), IVORY, "zZ", "plaster")
    for i in range(6):
        for k in range(10):
            a, b = x0 + (x1 - x0) * i / 6, x0 + (x1 - x0) * (i + 1) / 6
            c, d = z0 + (z1 - z0) * k / 10, z0 + (z1 - z0) * (k + 1) / 10
            art["concrete"].face([(a, top, d), (b, top, d), (b, top, c), (a, top, c)], tint(r, OLD, 0.10), uvs=[(a, d), (b, d), (b, c), (a, c)])
    for x in (x0 + 0.2, x1 - 0.2):
        flat(art, [(x - 0.14, z0), (x + 0.14, z0), (x + 0.14, z1), (x - 0.14, z1)], IVORY, top + 0.012)
    # Its name, and in the hall what became of the flights.
    for z, words in ((-10.2, "GLADE"), (9.2, "PORT")):
        art.put("glow", text(words, 1.25, 0.05, (1.0, 0.30, 0.10)), (x1 + 0.12, 3.72, z), quat(90))
    for z, out in ((-4.5, 1), (4.5, -1)):
        yaw = 0 if out > 0 else 180
        middle = (x0 + x1) / 2
        art.put("plain", beam((3.4, 0.95, 0.04), 0.02, INK), (middle, 2.35, z + out * 0.05), quat(yaw))
        for i, (where, how) in enumerate((("LISBON", "DELAYED"), ("OSLO", "DELAYED"), ("ANYWHERE", "SOON"), ("HERE", "ARRIVED"))):
            color = (1.0, 0.62, 0.16) if how != "ARRIVED" else (0.2, 1.0, 0.4)
            art.put("glow", text(f"{where}   {how}", 0.36, 0.0, color), (middle, 2.98 - i * 0.42, z + out * 0.096), quat(yaw))


def tower(art, piece):
    """What one can see from everywhere."""
    x, z, r, high = TOWER
    top = TERMINAL[4]
    art.put("plaster", lathe([(r, top), (r, top + 1.2)], TEAL, 24), (x, 0, z))
    n = 7
    for i in range(n):
        a, b = top + 1.2 + (high - top - 1.2) * i / n, top + 1.2 + (high - top - 1.2) * (i + 1) / n
        art.put("plaster", lathe([(r, a), (r, b)], shade(CREAM, 0.94 + 0.08 * (i % 2)), 24), (x, 0, z))
        for turn in (30, 150, 270):
            s, c = math.sin(math.radians(turn)), math.cos(math.radians(turn))
            art.put("lit" if i in (2, 5) else "glass", beam((0.35, 0.5, 0.02), 0, (0.36, 0.135, 0.026) if i in (2, 5) else (0.07, 0.10, 0.10), faces="Z"),
                    (x + s * r, (a + b) / 2, z + c * r), quat(turn))
    # The cab: glass all round, leaning out, and the light still on.
    cab = [(r, high - 0.4), (r + 1.6, high + 0.5), (r + 1.7, high + 0.9)]
    art.put("plaster", lathe(cab, shade(CREAM, 0.9), 12), (x, 0, z))
    art.put("lit", lathe([(r + 1.55, high + 0.9), (r + 2.15, high + 3.0)], sides=12, colors=lambda b, k: (0.70, 0.30, 0.07) if k % 3 else (0.30, 0.13, 0.03)), (x, 0, z))
    for k in range(12):
        a = math.tau * k / 12
        at = lambda far, y: (x + math.sin(a) * far, y, z + math.cos(a) * far)
        art.put("steel", tube([at(r + 1.60, high + 0.9), at(r + 2.20, high + 3.0)], 0.07, INK, 5))
    art.put("paint", lathe([(r + 2.0, high + 3.0), (r + 2.6, high + 3.1), (r + 2.6, high + 3.45), (r + 1.2, high + 4.1), (0, high + 4.2)], RED, 12), (x, 0, z))
    mast = high + 4.2
    art.put("steel", tube([(x, mast, z), (x, mast + 6.5, z)], [0.13, 0.03], DARK, 6))
    for i in range(3):
        art.put("steel", tube([(x - 0.7 + i * 0.15, mast + 1.5 + i, z), (x + 0.7 - i * 0.15, mast + 1.5 + i, z)], 0.03, DARK, 4))
    art.put("lamp", lathe([(0.32, 0), (0.32, 0.4), (0.18, 0.6), (0, 0.62)], (1.0, 0.10, 0.03), 12), (x + 1.4, mast - 0.4, z))


def hangar(art):
    """One side is open to the west and one to the east: the road goes through."""
    x0, x1, z, top = HANGAR
    low = top - 0.5
    for a, b in ((x0, -12), (-3, x1)):
        sheet(art, "ribbed", (b, 0, z), (a - b, 0, 0), (0, low, 0), shade(TEAL, 1.2))
        sheet(art, "ribbed", (a, 0, z + 0.5), (b - a, 0, 0), (0, low, 0), shade(TEAL, 0.5))
        for x in (a, b):
            bar(art, x - 0.001, x + 0.001, 0, low, z, z + 0.5, shade(TEAL, 0.7), "xX", "steel")
        for i in range(1, round((b - a) / 2.5)):
            x = a + (b - a) * i / round((b - a) / 2.5)
            bar(art, x - 0.05, x + 0.05, 0, low, z - 0.02, z, shade(TEAL, 0.7), "z")
    for x, out in ((-12, 1), (-3, -1)):  # a bright frame says that one can drive in
        bar(art, *sorted((x, x - out * 0.45)), 0, low, z - 0.03, z, YELLOW, "z", "paint")
    # The roof: tin, laid over its beams.
    n = 8
    r = random.Random(5)
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        for k in range(3):
            c, d = z + (NORTH - z) * k / 3, z + (NORTH - z) * (k + 1) / 3
            sheet(art, "ribbed", (a, top, d), (b - a, 0, 0), (0, 0, c - d), shade(RUST if r.random() < 0.6 else (0.40, 0.30, 0.22), r.uniform(0.75, 1.1)), uv=lambda p, q: (p, q))
        bar(art, a - 0.10, a + 0.10, low - 0.45, low, z + 0.5, NORTH, shade(STEEL, 0.5), "xXy")
    sheet(art, "ribbed", (x0, low, z), (x1 - x0, 0, 0), (0, 0, NORTH - z), shade(RUST, 0.5))
    for x, face in ((x0, "x"), (x1, "X")):
        bar(art, x - 0.001, x + 0.001, low, top, z, NORTH, YELLOW, face, "paint")
    bar(art, x0, x1, low, top, z - 0.001, z, IVORY, "z", "paint")
    art.put("paint", text("HANGAR 3", 1.5, 0.0, IVORY), (4.8, 2.9, z - 0.025), quat(180))
    art.put("paint", text("NO FISHING", 0.7, 0.0, IVORY), (-19, 2.9, z - 0.025), quat(180))
    for i in range(6):  # lamps under it
        x = x0 + (x1 - x0) * (i + 0.5) / 6
        art.put("steel", lathe([(0.42, 0), (0.12, 0.32), (0, 0.34)], shade(TEAL, 0.8), 14), (x, low - 0.95, 51))
        art.put("glow", lathe([(0, 0.0), (0.38, 0.03)][::-1], (1.0, 0.66, 0.30), 14), (x, low - 0.98, 51))


def tank(art, piece):
    x, y, z = piece.position
    r, high = piece.half[0], 2 * piece.half[1]
    side = [(r, 0), (r, 0.5), (r, high / 3), (r, high / 3 + 0.12), (r, 2 * high / 3), (r, high - 0.3), (r - 0.05, high), (r * 0.6, high + 0.5), (0, high + 0.65)]
    dice = random.Random(int(r * 10))
    tones = [dice.uniform(0.86, 1.0) for _ in range(40)]
    art.put("steel", lathe(side, IVORY, 32, colors=lambda b, k: shade(RED if b == 3 else IVORY, tones[(k + b * 7) % 40] * (0.5 if b == 0 else 1.0))), (x, 0, z))
    if r > 5:
        for turn, words in ((132, "FUEL"),):
            a = math.radians(turn)
            art.put("paint", text(words, 1.7, 0.0, INK), (x + math.sin(a) * (r + 0.05), 4.9, z + math.cos(a) * (r + 0.05)), quat(turn))


def pad(art, piece):
    x0, x1, _, top, z0, z1 = box_of(piece)
    r = random.Random(2)
    sheet(art, "concrete", (x0, 0, z0), (0, 0, z1 - z0), (0, top, 0), CONCRETE)
    sheet(art, "concrete", (x1, 0, z0), (x0 - x1, 0, 0), (0, top, 0), CONCRETE)
    for i in range(6):
        for k in range(6):
            a, b = x0 + (x1 - x0) * i / 6, x0 + (x1 - x0) * (i + 1) / 6
            c, d = z0 + (z1 - z0) * k / 6, z0 + (z1 - z0) * (k + 1) / 6
            art["concrete"].face([(a, top, d), (b, top, d), (b, top, c), (a, top, c)], tint(r, CONCRETE, 0.10), uvs=[(a, d), (b, d), (b, c), (a, c)])
    ring = lambda far, wide: [flat(art, [(65 + math.sin(p) * f, 51 + math.cos(p) * f) for p, f in ((a, far), (a + 0.18, far), (a + 0.18, far - wide), (a, far - wide))], IVORY, top + 0.012)
                              for a in [i * math.tau / 36 for i in range(36)]]
    ring(4.4, 0.35)
    lying(art, "H", 4.6, 65, 51, 0, IVORY, top + 0.013)


def gangway(art, piece):
    """The bridge that passengers took, without its roof."""
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.03, (0.36, 0.37, 0.34), step=2.4), frame=piece)
    for s in (-1, 1):
        art.put("paint", beam((0.12, 0.004, z), 0, YELLOW, faces="Y"), (s * (x - 0.16), y + 0.005, 0), frame=piece)
        art.put("ribbed", beam((0.02, y, z), 0, shade(TEAL, 1.3), faces="xX"), (s * (x + 0.005), 0, 0), frame=piece)
    for i in range(int(z / 0.6)):
        art.put("steel", beam((x - 0.4, 0.004, 0.04), 0, (0.50, 0.50, 0.46), faces="Y"), (0, y + 0.004, -z + 0.6 + i * 1.2), frame=piece)


# ── The walls around it ────────────────────────────────────────────────────

SIGNS = ("MAYBE AIR", "FLY SOONER OR LATER", "LOST LUGGAGE", "DO NOT FEED IT", "NO FISHING", "GLADEPORT")


def walls(art):
    """Concrete with holes in it, and the swamp that comes in through them."""
    r = random.Random(12)
    for a, b in (((WEST, NORTH), (EAST, NORTH)), ((EAST, NORTH), (EAST, SOUTH)), ((EAST, SOUTH), (WEST, SOUTH)), ((WEST, SOUTH), (WEST, NORTH))):
        far = math.dist(a, b)
        dx, dz = (b[0] - a[0]) / far, (b[1] - a[1]) / far
        yaw = math.degrees(math.atan2(-dz, dx)) + 180  # its face looks inwards
        part = Art(1)
        n = round(far / 5.0)
        for i in range(n):
            p, q = -far / 2 + far * i / n, -far / 2 + far * (i + 1) / n
            high = r.choice((2.6, 2.6, 2.6, 2.6, 2.1, 1.3, 0.7))
            tone = r.uniform(0.82, 1.05)
            m = grid((p, 0, 0), (q - p, 0, 0), (0, high, 0), 3, 3, uv=lambda v: (v[0], v[1]))
            m.colors = [shade(CONCRETE, tone * (0.45 + 0.55 * min(1.0, v[1] / 1.3)) * r.uniform(0.94, 1.05)) for v in m.positions]
            if high < 2.5:  # broken off, never level
                m.positions = [(v[0], v[1] * (1 + 0.16 * math.sin(v[0] * 3.1)) if v[1] > high * 0.9 else v[1], v[2]) for v in m.positions]
            part.put("concrete", m)
            part.put("concrete", beam((0.16, high / 2 + 0.08, 0.02), 0, shade(CONCRETE, 0.8), faces="xXYZ"), (p, high / 2 + 0.08, 0.0))
            if high > 2.5:
                part.put("paint", beam(((q - p) / 2, 0.10, 0.004), 0, shade(RED, 0.8), faces="Z"), ((p + q) / 2, 2.25, 0.004))
                if i % 6 == 2:
                    part.put("paint", text(r.choice(SIGNS), 0.78 if i % 4 else 0.9, 0.0, FADED), ((p + q) / 2, 1.45, 0.02))
        for name, mesh in part.surfaces.items():
            art[name].add(mesh, ((a[0] + b[0]) / 2, 0, (a[1] + b[1]) / 2), quat(yaw))


def canopy(x):
    """How high it grows, along a wall."""
    return 8.2 + 1.1 * math.sin(x * 0.37) + 0.7 * math.sin(x * 0.93 + 1.0)


def foliage(mesh, r):
    """What grows behind the walls, as high as nobody jumps: a dark thicket, and long leaves
    that hang out of it."""
    for a, b in (((WEST, NORTH), (EAST, NORTH)), ((EAST, NORTH), (EAST, SOUTH)), ((EAST, SOUTH), (WEST, SOUTH)), ((WEST, SOUTH), (WEST, NORTH))):
        far = math.dist(a, b)
        dx, dz = (b[0] - a[0]) / far, (b[1] - a[1]) / far
        nx, nz = dz, -dx  # inwards
        wide, high = round(far / 1.6), 6
        for i in range(wide):
            for k in range(high):
                corners, colors = [], []
                for u, v in ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1)):
                    t, y = -far / 2 + far * u / wide, canopy(far / 2 - far * u / wide) * v / high
                    deep = 0.30 + 1.6 * (v / high) ** 2 + 0.4 * math.sin(u * 2.4 + v * 1.7)
                    corners.append(((a[0] + b[0]) / 2 + dx * t - nx * deep, y, (a[1] + b[1]) / 2 + dz * t - nz * deep))
                    # In folds: dark where it lies deep, and lighter towards its top.
                    colors.append(shade(THICKET, (0.45 + 0.75 * v / high) * (1.0 - 0.45 * math.sin(u * 2.4 + v * 1.7))))
                mesh.face(corners, THICKET, normals=[(0, 1, 0)] * 4, uvs=[(1, 0)] * 4)
                mesh.colors[-4:] = colors
        for i in range(round(far * 12)):  # real leaves only where it ends, above and over the wall
            t, above = r.uniform(-far / 2, far / 2), i % 8 > 0
            y = canopy(-t) + r.uniform(-0.7, 0.05) if above else r.uniform(2.0, 2.9)
            deep = 0.05 + 1.45 * (y / 8.2) ** 2
            root = ((a[0] + b[0]) / 2 + dx * t - nx * deep, y, (a[1] + b[1]) / 2 + dz * t - nz * deep)
            long, side = r.uniform(0.35, 0.85), r.uniform(-0.6, 0.6)
            up = r.uniform(-0.1, 1.0) if above else r.uniform(-0.9, -0.3)
            tip = (root[0] + (nx * 0.3 + dx * side) * long, root[1] + up * long, root[2] + (nz * 0.3 + dz * side) * long)
            w = r.uniform(0.035, 0.07)
            bend = tuple((root[j] + tip[j]) / 2 for j in range(3))
            left, right = (bend[0] - dx * w, bend[1] + w * 0.5, bend[2] - dz * w), (bend[0] + dx * w, bend[1] - w * 0.5, bend[2] + dz * w)
            color, sways = shade(THICKET, r.choice((0.35, 0.5, 0.65, 0.8, 1.0))), 0.25 * long
            mesh.face([root, right, tip, left], color, normals=[(0, 1, 0)] * 4, uvs=[(0, 0), (0, sways * 0.6), (0, sways * 1.6), (0, sways * 0.6)])


def mound(art, piece):
    x, y, z = piece.half
    r = random.Random(int(piece.position[0]))
    for s in (-1, 1):
        n = 8
        m = grid((s * x, -y, -z * s), (0, 0, 2 * z * s), (0, 2 * y, 0), n, 4, uv=lambda v: (v[2], v[1])) if s < 0 else grid((x, -y, z), (0, 0, -2 * z), (0, 2 * y, 0), n, 4, uv=lambda v: (v[2], v[1]))
        m.colors = [shade(tuple(a + (b - a) * min(1.0, max(0.0, v[1] / y + r.uniform(-0.2, 0.4))) for a, b in zip(DIRT, TURF)), r.uniform(0.7, 1.0)) for v in m.positions]
        art.put("earth", m, frame=piece)
    art.put("earth", beam((x, 0.02, z), 0, shade(TURF, 0.8), faces="Y"), (0, y - 0.02, 0), frame=piece)


# ── What grows ─────────────────────────────────────────────────────────────


def blade(mesh, x, y, z, high, lean, turn, color, wide):
    """One leaf of grass. uv.y: how much the wind moves its corner."""
    s, c = math.sin(turn), math.cos(turn)
    tip = (x + math.sin(turn * 3.3) * lean * high, y + high, z + math.cos(turn * 2.1) * lean * high)
    mesh.face([(x - c * wide, y, z + s * wide), (x + c * wide, y, z - s * wide), tip], color, normals=[(0, 1, 0)] * 3, uvs=[(0, 0), (0, 0), (0, high)])
    mesh.colors[-3:] = [shade(color, 0.35), shade(color, 0.35), color]


def reeds():
    """All that the wind bends: reeds along the bog, grass where the ground is cracked, and
    the leaves over the walls. Their shader draws them from both sides."""
    r, mesh = random.Random(77), Mesh()
    foliage(mesh, r)

    def clump(x, z, y, high, count, spread, colors):
        for _ in range(count):
            color = shade(r.choice(colors), r.uniform(0.7, 1.2))
            blade(mesh, x + r.gauss(0, spread), y, z + r.gauss(0, spread), high * r.uniform(0.5, 1.2), r.uniform(0.0, 0.38), r.uniform(0, math.tau), color, 0.020 + 0.018 * high)

    tall = (GRASS, shade(GRASS, 0.8), shade(DRY, 0.7), (0.13, 0.15, 0.05))
    x0, x1, z0, z1 = BOG
    cuts = [x0, *sum(CAUSEWAYS, ()), x1]
    for a, b in zip(cuts[::2], cuts[1::2]):
        for _ in range(round((b - a) * 4.2)):  # in the mud, close to its banks and in islands
            near = r.random() < 0.6
            x = r.uniform(a + 0.5, b - 0.5)
            z = r.choice((z0 + r.uniform(0.3, 1.4), z1 - r.uniform(0.3, 1.4))) if near else r.uniform(z0 + 2, z1 - 2)
            if near and -14 < x < 8:
                continue  # not where one jumps
            if not near and math.sin(x * 0.7) + math.sin(z * 0.9 + x * 0.2) < 0.9:
                continue
            clump(x, z, SINKS - 0.1, r.uniform(1.4, 2.4), 15, 0.34, tall)
    for _ in range(46):
        clump(r.choice((ARM[0] + 0.5, ARM[1] - 0.5)), r.uniform(SOUTH + 1, ARM[2] - 1), SINKS - 0.1, r.uniform(0.7, 1.15), 7, 0.2, tall)
    low = (GRASS, shade(GRASS, 1.3), DRY)
    for _ in range(230):  # in the joints of the apron
        x, z = WEST + round(r.uniform(0, 150) / 5) * 5, SOUTH + round(r.uniform(0, 116) / 5) * 5
        if r.random() < 0.5:
            x += r.uniform(-2.5, 2.5)
        else:
            z += r.uniform(-2.5, 2.5)
        if not inside_something(x, z) and BOG[2] - 2 > z > RUNWAY[1] + 1:
            clump(x, z, 0.0, r.uniform(0.14, 0.34), 7, 0.13, low)
    for _ in range(420):  # along the walls
        side, far = r.randrange(4), r.random()
        x = (WEST + (EAST - WEST) * far) if side < 2 else (WEST + 0.4 if side == 2 else EAST - 0.4)
        z = (SOUTH + (NORTH - SOUTH) * far) if side > 1 else (SOUTH + 0.4 if side == 0 else NORTH - 0.4)
        if not inside_something(x, z) and not ARM[0] < x < ARM[1]:
            clump(x, z, 0.0, r.uniform(0.3, 0.9), 7, 0.22, low)
    for piece in gladeport.build().pieces:  # on the hills, beside the tracks
        if piece.tag in ("hill", "bank"):
            hx, hy, hz = piece.half
            for _ in range(26 if piece.shape == "WEDGE" else 6):
                s, t = r.choice((-1, 1)) * r.uniform(0.75, 0.98), r.uniform(-0.95, 0.95)
                up = (hy * t if piece.shape == "WEDGE" else hy) - 0.03
                p = rotate(piece.rotation, (s * hx, up, t * hz))
                clump(*(p[i] + piece.position[i] for i in (0, 2)), p[1] + piece.position[1], r.uniform(0.25, 0.5), 7, 0.16, low)
    return snapped(mesh, 128)


SOLID = None


def inside_something(x, z, room=0.5):
    global SOLID
    if SOLID is None:
        SOLID = [p for p in gladeport.build().pieces if p.tag not in ("ground", "causeway", "edge", "sky", "body_roof", "hangar_roof", "gangway", "wing", "terminal_roof", "nose", "tailplane")]
    for p in SOLID:
        q = p.rotation
        local = rotate((-q[0], -q[1], -q[2], q[3]), (x - p.position[0], 0, z - p.position[2]))
        if abs(local[0]) < p.half[0] + room and abs(local[2]) < p.half[2] + room:
            return True
    return False


def cypress(art, x, z, high, r, tone, close):
    """Its foot spreads in the water, its branches lie in layers, and moss hangs from them."""
    bark = shade((0.105, 0.088, 0.068), tone)
    leaf = [shade(c, tone * 0.95) for c in LEAF]
    lean, w = r.uniform(-0.05, 0.05) * high, high * 0.030
    art.put("plain", tube([(x, SINKS, z), (x + lean * 0.1, SINKS + high * 0.09, z), (x + lean * 0.4, high * 0.45, z), (x + lean, high * 0.97, z)], [w * 3.0, w * 1.2, w * 0.8, w * 0.2], bark, 6, caps=False))
    n = r.randint(9, 13)
    turn = r.uniform(0, math.tau)
    leaves, moss = Mesh(), Mesh()
    tufts, grid = (4, 32) if close else (3, 16)
    for i in range(n):
        t = 0.36 + 0.62 * (i + r.uniform(-0.3, 0.3)) / n
        turn += 2.4 + r.uniform(-0.5, 0.5)
        reach = high * 0.25 * (1.12 - 0.85 * (t - 0.36) / 0.62) * r.uniform(0.65, 1.15)
        s, c = math.sin(turn), math.cos(turn)
        root = (x + lean * t, high * t, z)
        tip = (root[0] + s * reach, root[1] + high * r.uniform(-0.03, 0.05), z + c * reach)
        art.put("plain", snapped(tube([root, tip], [w * 0.35, w * 0.10], bark, 3, caps=False), grid))
        for k in range(tufts):  # along the branch, each a few ragged leaves of its own
            part = 0.35 + 0.80 * k / tufts + r.uniform(-0.05, 0.05)
            px, py, pz = (root[j] + (tip[j] - root[j]) * part for j in range(3))
            size = high * r.uniform(0.055, 0.095) * (1.25 - 0.4 * part) * (1.0 if close else 1.3)
            tuft(leaves, px, py, pz, size, leaf[r.randrange(4)], r, 7 if close else 5)
            if r.random() < 0.55 and high < 26:  # moss, where one can see it
                b, long = r.uniform(0, math.tau), high * r.uniform(0.05, 0.13)
                a1, a2 = math.sin(b) * size * 0.30, math.cos(b) * size * 0.30
                mid = py - long * 0.35
                moss.face([(px - a1, py, pz - a2), (px + a1 * 0.5, mid, pz + a2 * 0.5), (px + a1 * 0.1, py - long, pz), (px - a1 * 1.1, mid * 0.6 + py * 0.4 - long * 0.2, pz - a2)],
                       shade((0.13, 0.14, 0.095), tone * r.uniform(0.7, 1.1)))
    art.put("plain", snapped(leaves, grid))
    art.put("plain", snapped(two_sided(moss), grid))


def snapped(mesh, steps):
    """On a grid of so many steps a metre: nobody sees it, and it takes far less to send."""
    mesh.positions = [tuple(round(v * steps) / steps for v in p) for p in mesh.positions]
    mesh.uvs = [tuple(round(v * steps) / steps for v in uv) for uv in mesh.uvs]
    return mesh


def tuft(mesh, x, y, z, size, color, r, n):
    """Flat and ragged, light on its top. Its faces share their corners: there are thousands."""
    start = r.uniform(0, math.tau)
    rim, tones = [], []
    for k in range(n):
        a, far = start + math.tau * k / n, size * (1.25 if k % 2 else 0.62) * r.uniform(0.75, 1.25)
        tones.append(shade(color, r.choice((0.75, 0.9, 1.05, 1.2, 1.35))))
        rim.append((x + math.sin(a) * far, y - size * r.uniform(0.05, 0.40), z + math.cos(a) * far))
    top, low = (x, y + size * 0.42, z), (x, y - size * 0.18, z)
    for k in range(n):
        p, q = k, (k + 1) % n
        mesh.face([top, rim[p], rim[q]], normals=[(0, 1, 0)] * 3, uvs=[(0, 0)] * 3)
        mesh.colors[-3:] = [color, tones[p], tones[q]]
        mesh.face([low, rim[q], rim[p]], shade(color, 0.35), normals=[(0, -1, 0)] * 3, uvs=[(0, 0)] * 3)


def far_away():
    """The swamp, in three layers that the haze keeps apart."""
    art, r = Art(9), random.Random(41)
    for near, far, count, high, tone in ((6, 16, 58, (11, 17), 1.0), (26, 48, 60, (16, 25), 1.0), (70, 120, 54, (24, 38), 1.0)):
        for i in range(count):
            t = (i + r.uniform(0.1, 0.9)) / count * 4
            side, along, out = int(t), t % 1, r.uniform(near, far)
            wide_x, wide_z = EAST - WEST + 2 * out, NORTH - SOUTH + 2 * out
            x = {0: WEST - out + wide_x * along, 1: EAST + out, 2: EAST + out - wide_x * along, 3: WEST - out}[side]
            z = {0: NORTH + out, 1: NORTH + out - wide_z * along, 2: SOUTH - out, 3: SOUTH - out + wide_z * along}[side]
            if side == 3 and near < 60 and -30 < z < -5:
                continue  # the sun looks in here, over the runway's end
            cypress(art, x, z, r.uniform(*high), r, tone, near < 20)
    # Lights that would lead an airliner in, sunk to their knees.
    for i in range(5):
        for x, s in ((EAST, 1), (WEST, -1)):
            px = x + s * (14 + i * 16)
            for z in (MIDDLE - 5, MIDDLE + 5):
                art.put("plain", tube([(px, SINKS, z), (px, 10.5, z)], 0.14, DARK, 5))
            art.put("plain", beam((0.1, 0.12, 6.5), 0, DARK), (px, 10.5, MIDDLE))
            for k in range(5):
                art.put("glow", ball(0.17, (1.0, 0.75, 0.42) if (i + k) % 3 else (0.16, 0.10, 0.05), 8), (px - s * 0.2, 10.7, MIDDLE - 5 + k * 2.5))
    return art


# ── What moves ─────────────────────────────────────────────────────────────


def sock():
    """A windsock along +Z, from the top of its pole."""
    mesh = Mesh()
    for i in range(5):
        a, b = 0.46 - 0.05 * i, 0.46 - 0.05 * (i + 1)
        mesh.add(tube([(0, 0, i * 0.66), (0, 0, (i + 1) * 0.66)], [a, b], (0.86, 0.20, 0.03) if i % 2 == 0 else IVORY, 12, caps=False))
    return two_sided(mesh)


def rain():
    """Drops in a box around the camera: see shaders.py. Height 1 says that it is a leaf."""
    r, mesh = random.Random(5), Mesh()
    for i in range(1500):
        dice = tuple(r.uniform(-1, 1) for _ in range(3))
        leaf = 1.0 if i % 24 == 0 else 0.0
        for corner in ((0, 0), (1, 0), (1, 1), (0, 1)):
            mesh.positions.append((0.0, leaf, 0.0)), mesh.normals.append(dice)
            mesh.uvs.append(corner), mesh.colors.append((leaf, 0.0, 0.0))
        k = len(mesh.positions) - 4
        mesh.indices += [k, k + 1, k + 2, k, k + 2, k + 3]
    # Two corners far out, so that the renderer always finds it in the picture.
    for x in (-RAIN, RAIN):
        mesh.positions += [(x, x, x)] * 3
        mesh.normals += [(0, 0, 0)] * 3
        mesh.uvs += [(0.5, 0.5)] * 3
        mesh.colors += [(0, 0, 0)] * 3
        mesh.indices += [len(mesh.positions) - 3 + i for i in range(3)]
    return mesh


RAIN = 28.0  # m, the box: as in shaders.py and view.c


def jaws():
    """What lives in the mud: the upper half of its mouth along +Z, hinged at 0. The lower
    one is the same, upside down."""
    art, green, dark = Art(31), (0.034, 0.046, 0.020), (0.016, 0.022, 0.010)
    long = 3.3
    rows = [(0.0, 1.15, 0.80), (0.8, 1.08, 0.72), (1.7, 0.78, 0.46), (2.6, 0.60, 0.36), (3.05, 0.62, 0.40), (long, 0.40, 0.20)]
    top = Mesh()
    for (za, wa, ha), (zb, wb, hb) in zip(rows, rows[1:]):
        for (xa, ya), (xb, yb) in zip([(1, 0), (0.86, 0.62), (0.34, 1.0), (-0.34, 1.0), (-0.86, 0.62)], [(0.86, 0.62), (0.34, 1.0), (-0.34, 1.0), (-0.86, 0.62), (-1, 0)]):
            top.face([(xa * wa, ya * ha, za), (xb * wa, yb * ha, za), (xb * wb, yb * hb, zb), (xa * wb, ya * hb, zb)][::-1], shade(green, 0.8 + 0.4 * ya))
        for side in (-1, 1):  # its palate: dark towards the throat, and hollow
            m = Mesh()
            m.face([(side * wa, 0, za), (0, 0.45 * ha, za), (0, 0.45 * hb, zb), (side * wb, 0, zb)][::side], (1, 1, 1))
            m.colors = [shade((0.17, 0.030, 0.026), 0.10 + 0.90 * (p[2] / long) ** 1.5) for p in m.positions]
            top.add(m)
    art.put("gloss", two_sided(top))
    for s in (-1, 1):
        for i in range(9):
            z = 0.75 + i * 0.29
            w = 1.08 - 0.19 * (z - 0.7) if z < 2.6 else 0.62
            art.put("gloss", lathe([(0.085, 0.0), (0.0, 0.34 if i % 3 else 0.46)], (0.86, 0.82, 0.66), 6), (s * (w - 0.10), 0.02, z), quat(0, 180))
        for i in range(5):  # its back
            art.put("gloss", lathe([(0.13, 0), (0, 0.22)], dark, 5), (s * 0.30, 0.74 - 0.10 * i, 0.1 + i * 0.42))
        art.put("gloss", ball(0.24, green, 12), (s * 0.56, 0.72, 0.55))
        art.put("glow", ball(0.13, (1.0, 0.62, 0.06), 10), (s * 0.66, 0.80, 0.68))
    return art


def eyes():
    """All one sees of it otherwise."""
    art, green = Art(32), (0.034, 0.046, 0.020)
    for s in (-1, 1):
        art.put("gloss", ball(0.20, green, 12), (s * 0.34, 0.02, 0))
        art.put("glow", ball(0.10, (1.0, 0.62, 0.06), 10), (s * 0.40, 0.10, 0.12))
        art.put("gloss", ball(0.12, green, 8), (s * 0.16, 0.0, 1.9))
    for i in range(7):
        art.put("gloss", lathe([(0.12, -0.05), (0, 0.16)], shade(green, 0.7), 5), (0, 0, -0.6 - i * 0.42))
    return art


# As in things.py. The mud: heavy, in clots, and it falls back at once.
EFFECTS = {
    "fx_mud": [
        (34, 3.2, {"up": 1.0, "flat": 1.5}, dict(size=0.30, size_end=0.75, burst=2.0, rise=3.6, fall=8.5, alpha=0.95, spread=0.12, tint=color3(0.22, 0.16, 0.09))),
        (50, 5.2, {"up": 1.0, "flat": 0.9}, dict(size=0.11, size_end=0.06, burst=2.2, rise=4.6, fall=9.0, alpha=1.0, spread=0.10, tint=color3(0.16, 0.12, 0.06))),
    ],
}


# ── All of it ──────────────────────────────────────────────────────────────


def old_rubber():
    """Where the last airliner came down, and where cars have turned since."""
    r, mesh = random.Random(21), Mesh()
    curves = [((-66, -46), (-40, -45), (-18, -44)), ((66, -43), (40, -44), (18, -45)), ((-50, -28), (-52, -8), (-50, 12)), ((30, -38), (24, -24), (21, -18)),
              ((36, 40), (54, 41), (56, 26)), ((-46, 41), (-60, 40), (-70, 34)), ((44, 8), (40, -4), (34, -28)), ((-30, 14), (-29, 26), (-30, 42)), ((27, 12), (27, 26), (22, 41))]
    for a, b, c in curves:
        points = [tuple((1 - t) ** 2 * a[k] + 2 * t * (1 - t) * b[k] + t * t * c[k] for k in (0, 1)) for t in [i / 14 for i in range(15)]]
        for s in (-0.75, 0.75):
            mesh.add(ribbon([(x + s * r.uniform(0.9, 1.1), z + s * 0.6) for x, z in points], r.uniform(0.11, 0.16), 0.018))
    for i in range(12):  # wheels of something much heavier
        x, z = r.uniform(-60, -20), MIDDLE + r.choice((-3.2, 3.2)) + r.uniform(-0.8, 0.8)
        mesh.add(ribbon([(x + k * 1.5, z) for k in range(8)], 0.30, 0.017))
    return mesh


def build():
    art = Art(9)
    wings = 0
    for piece in gladeport.build().pieces:
        tag = piece.tag
        if tag in ("ground", "causeway"):
            ground(art, piece)
        elif tag == "kerb":
            kerb(art, piece)
        elif tag == "lip":
            lip(art, piece)
        elif tag in ("bank", "wing_foot"):
            dirt(art, piece, DIRT if tag == "bank" else shade(DIRT, 0.8), 0.7 if tag == "bank" else 0.2)
        elif tag == "hill":
            if piece.shape == "WEDGE":
                dirt(art, piece)
            else:
                x, y, z = piece.half
                art.put("earth", beam((x, y, z), 0, shade(DIRT, 0.9), step=1.2), frame=piece)
        elif tag == "mound":
            mound(art, piece)
        elif tag == "wing":
            wing(art, piece, wings > 0)
            wings += 1
        elif tag == "tailplane":
            tailplane(art, piece)
        elif tag == "engine":
            engine(art, piece)
        elif tag == "hangar_bank":
            slope(art, piece, shade(RUST, 0.9), "ribbed", YELLOW)
        elif tag == "ramp":
            slope(art, piece, shade(CONCRETE, 1.0), "concrete", IVORY)
        elif tag == "gangway_foot":
            slope(art, piece, (0.30, 0.30, 0.27))
        elif tag == "gangway":
            gangway(art, piece)
        elif tag == "post":
            art.put("steel", beam(piece.half, 0.03, shade(TEAL, 0.9), step=2.0), frame=piece)
        elif tag == "tower":
            tower(art, piece)
        elif tag == "parapet":
            art.put("paint", beam(piece.half, 0.03, YELLOW, step=2.4), frame=piece)
        elif tag == "tank":
            tank(art, piece)
        elif tag == "pad":
            pad(art, piece)
    bog(art)
    markings(art)
    airliner(art)
    terminal(art)
    hangar(art)
    walls(art)
    for x, y, z in SOCKS:
        art.put("steel", tube([(x, y - 1.5, z), (x, y + POLE, z)], 0.07, IVORY, 8))
        art.put("paint", lathe([(0.30, 0), (0.30, 0.25), (0, 0.28)], YELLOW, 10), (x, y, z))
    return art


def mud():
    """All of it lies as low: the bog, and the swamp behind the walls."""
    mesh = Mesh()
    mesh.add(grid((-600, SINKS, 600), (1200, 0, 0), (0, 0, -1200), 2, 2))
    return mesh
