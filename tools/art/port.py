"""The Drydock as you see it, built around the pieces the game collides with.

As in pier.py: whatever can be hit has the size of its piece, and anything more is out
of reach.
"""

import math
import random

import drydock
from bundle import Mesh
from drydock import BOX, DECK, DEEP, DOCK, EAST, HOLD, LEDGE, LOW, NORTH, ROW_A, ROW_B, ROW_C, SHIP, SOUTH, TOWER, WEST
from kit import Art, beam, grid, lathe, mul, shade, text, tube
from layout import quat
from pier import DARK, STEEL, ribbon

# Quiet colours, one for each block of containers. What shouts here are cars and pickups.
BRICK, SLATE, SAND, MOSS, OCHRE, CHALK, PLUM = ((0.33, 0.098, 0.062), (0.060, 0.175, 0.300), (0.52, 0.42, 0.26), (0.075, 0.250, 0.180),
                                                (0.52, 0.27, 0.05), (0.62, 0.61, 0.55), (0.26, 0.055, 0.060))
FLAG = (0.02, 0.13, 0.13)
GULLS = ((20, 24, 25), (-40, 17, -45), (62, 14, 52))
# None that is red or orange stands beside a mark of the crane, whose light is orange.
STACKS = (SLATE, MOSS, SAND, BRICK, BRICK, OCHRE, SLATE, SLATE, MOSS, PLUM)
CONCRETE, WET = (0.62, 0.63, 0.62), (1.0, 1.0, 1.0)
HULL, RED_LEAD, DECKS, IVORY = (0.040, 0.085, 0.125), (0.29, 0.056, 0.034), (0.20, 0.265, 0.245), (0.78, 0.77, 0.72)
YELLOW, FADED = (0.62, 0.37, 0.025), (0.62, 0.60, 0.54)
OCHRE_PAINT = (0.86, 0.46, 0.02)
INK = (0.030, 0.034, 0.040)

LONG, WIDE = 12.2, 2.5  # a container
BEAM = 27.0  # as CRANE_BEAM in app/src/game/view.c
CABLE = 12.0  # m, as long as its mesh is
MARK = 4.0  # half as wide as a mark, CRANE_WIDE


# ── Containers ─────────────────────────────────────────────────────────────


def sheet(art, surface, origin, along, up, color, step=2.45, uv=None):
    """A flat face from `origin`, seen from along x up, in pieces so that shade can vary."""
    la, lu = math.hypot(*along), math.hypot(*up)
    nu, nv = max(1, round(la / step)), max(1, round(lu / 1.5))
    ax, ux = [c / la for c in along], [c / lu for c in up]
    dot = lambda p, q: sum((p[i] - origin[i]) * q[i] for i in range(3))
    place = uv or (lambda a, b: (a, lu - b))
    art[surface].add(grid(origin, along, up, nu, nv, color, lambda p: place(dot(p, ax), dot(p, ux))))


def bar(art, x0, x1, y0, y1, z0, z1, color, faces="xXyYzZ", surface="steel"):
    half = ((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2)
    art.put(surface, beam(half, 0, color, faces=faces), ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))


def side(art, x0, x1, y0, z, out, color):
    """The long side of a container, looking along `out` (+1: +Z)."""
    y1, frame = y0 + BOX, shade(color, 0.78)
    a, b = (x0, x1) if out > 0 else (x1, x0)
    inner = z - out * 0.06
    sheet(art, "ribbed", (a, y0 + 0.14, inner), (b - a, 0, 0), (0, BOX - 0.24, 0), color, uv=lambda p, q: (p + x0 * 0.37 + y0, BOX - 0.1 - q))
    face = "zZ"[out > 0]
    lo, hi = sorted((inner - out * 0.02, z))
    bar(art, x0, x1, y0, y0 + 0.16, lo, hi, frame, face + "Y")
    bar(art, x0, x1, y1 - 0.12, y1, lo, hi, frame, face + "y")
    for x in (x0, x1 - 0.16):
        bar(art, x, x + 0.16, y0 + 0.16, y1 - 0.12, lo, hi, frame, face + "xX")
    if y0 == 0:  # splashed and in its own shade, down at the ground
        for i in range(max(1, round((x1 - x0) / 2.45))):
            p, q = (x0 + (x1 - x0) * k / max(1, round((x1 - x0) / 2.45)) for k in (i, i + 1))
            p, q = (p, q) if out > 0 else (q, p)
            mesh = Mesh()
            mesh.face([(p, 0.16, inner), (q, 0.16, inner), (q, 0.75, inner), (p, 0.75, inner)], color,
                      uvs=[(abs(u - a) + x0 * 0.37, BOX - 0.1 - v) for u, v in ((p, 0.02), (q, 0.02), (q, 0.61), (p, 0.61))])
            mesh.colors = [shade(color, tone) for tone in (0.38, 0.38, 1.0, 1.0)]
            mesh.positions = [(px, py, pz + out * 0.004) for px, py, pz in mesh.positions]
            art["ribbed"].add(mesh)


LINES = ("SLOWBOAT", "PELICAN", "OLD SALT", "TINFISH", "HALF MOON", "BARNACLE")


def label(art, x, y0, z, out, which, color):
    """Whose container it is: letters as they are painted on, over the ribs."""
    ink = IVORY if max(color) < 0.45 or color[2] < 0.2 else INK
    art.put("paint", text(LINES[which % len(LINES)], 1.15, 0.0, ink), (x, y0 + 1.55, z + out * 0.004), quat(0 if out > 0 else 180))


def end(art, x, out, y0, z0, z1, color, doors=True):
    """Its short side, looking along X: doors with their bars, or nothing but ribs."""
    y1, frame, inner = y0 + BOX, shade(color, 0.78), x - out * 0.06
    a, b = (z1, z0) if out > 0 else (z0, z1)
    face = "xX"[out > 0]
    lo, hi = sorted((inner - out * 0.02, x))
    sheet(art, "steel" if doors else "ribbed", (inner, y0 + 0.14, a), (0, 0, b - a), (0, BOX - 0.24, 0), shade(color, 0.96), 1.3)
    bar(art, lo, hi, y0, y0 + 0.16, z0, z1, frame, face + "Y")
    bar(art, lo, hi, y1 - 0.12, y1, z0, z1, frame, face + "y")
    for z in (z0, z1 - 0.13):
        bar(art, lo, hi, y0 + 0.16, y1 - 0.12, z, z + 0.13, frame, face + "zZ")
    if doors:
        middle = (z0 + z1) / 2
        bar(art, lo, hi, y0 + 0.16, y1 - 0.12, middle - 0.02, middle + 0.02, INK, face)
        for z in (-0.85, -0.38, 0.38, 0.85):
            bar(art, lo, hi, y0 + 0.2, y1 - 0.15, middle + z - 0.022, middle + z + 0.022, shade(STEEL, 0.9), face + "zZ")


def roof(art, x0, x1, y, z0, z1, color):
    """What one drives on: flush with the piece."""
    sheet(art, "ribbed", (x0, y, z1), (x1 - x0, 0, 0), (0, 0, z0 - z1), shade(color, 0.95), uv=lambda p, q: (p + z0, 0.25 + q * 0.94))
    for z in (z0, z1 - 0.10):
        bar(art, x0, x1, y, y + 0.004, z, z + 0.10, shade(color, 0.7), "Y")
    for x in (x0, x1 - 0.12):
        bar(art, x, x + 0.12, y, y + 0.005, z0, z1, shade(color, 0.7), "Y")


def tint(r, color):
    return shade(color, r.uniform(0.82, 1.14))


def cut(a, b):
    """Where one container ends and the next begins."""
    whole = max(1, round((b - a) / LONG)) if b - a > 9 else 1
    return [a + (b - a) * i / whole for i in range(whole + 1)]


def stack(art, piece, index):
    (x, y, z), (hx, hy, hz) = piece.position, piece.half
    x0, x1, top, z0, z1 = x - hx, x + hx, y + hy, z - hz, z + hz
    r = random.Random(index * 7 + 1)
    high, joints = round(top / BOX), cut(x0, x1)
    family = STACKS[index % len(STACKS)], STACKS[(index * 3 + 4) % len(STACKS)]
    for level in range(high):
        y0 = level * BOX
        for i, (a, b) in enumerate(zip(joints, joints[1:])):
            colors = [tint(r, family[0] if r.random() < 0.72 else family[1]) for _ in range(3)]
            side(art, a, b, y0, z0, -1, colors[0])
            side(art, a, b, y0, z1, 1, colors[2])
            for z, out, color in ((z0, -1, colors[0]), (z1, 1, colors[2])):
                if r.random() < 0.30 and b - a > 9:
                    label(art, (a + b) / 2, y0, z, out, r.randrange(6), color)
            for lane, color in enumerate(colors):
                w0, w1 = z0 + lane * (z1 - z0) / 3, z0 + (lane + 1) * (z1 - z0) / 3
                if i == 0:
                    end(art, a, -1, y0, w0 + 0.01, w1 - 0.01, color, r.random() < 0.7)
                if i == len(joints) - 2:
                    end(art, b, 1, y0, w0 + 0.01, w1 - 0.01, color, r.random() < 0.7)
                if level == high - 1:
                    roof(art, a, b, top, w0 + 0.01, w1 - 0.01, color)


def tunnel(art):
    """Open containers one can drive through, their doors folded back."""
    z0, z1 = ROW_B
    x0, x1 = -7.6, 16.8
    for i, (a, b) in enumerate(zip(cut(x0, x1), cut(x0, x1)[1:])):
        color = (OCHRE, SLATE)[i]
        side(art, a, b, 0, z0, -1, color)
        side(art, a, b, 0, z1, 1, color)
        inside = shade(color, 0.55)
        sheet(art, "ribbed", (b, 0, z0 + 0.3), (a - b, 0, 0), (0, BOX - 0.25, 0), inside)
        sheet(art, "ribbed", (a, 0, z1 - 0.3), (b - a, 0, 0), (0, BOX - 0.25, 0), inside)
        sheet(art, "ribbed", (a, BOX - 0.25, z0 + 0.3), (b - a, 0, 0), (0, 0, z1 - z0 - 0.6), shade(color, 0.5))
        for lane in range(3):
            w = z0 + lane * (z1 - z0) / 3
            roof(art, a, b, BOX, w + 0.01, w + (z1 - z0) / 3 - 0.01, tint(random.Random(lane + i), color))
    for x, out in ((x0, -1), (x1, 1)):  # a frame around each mouth
        lo, hi = sorted((x, x - out * 0.4))
        for z in ((z0, z0 + 0.3), (z1 - 0.3, z1)):
            bar(art, lo - 0.001, hi + 0.001, 0, BOX - 0.25, *z, CHALK, "xXzZ")
        bar(art, lo - 0.001, hi + 0.001, BOX - 0.25, BOX, z0, z1, CHALK, "xXy")


def plate(art, piece, color=(0.20, 0.205, 0.20)):
    """Steel laid across a gap, with a painted rim."""
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.02, color, step=2.5), frame=piece)
    for s in (-1, 1):
        art.put("steel", beam((x, 0.004, 0.12), 0, FADED, faces="Y"), (0, y + 0.004, s * (z - 0.14)), frame=piece)


def slope(art, piece, color, surface="steel", lines=FADED, open_under=False):
    """A wedge to drive up, with lines across that show how steep it is."""
    x, y, z = piece.half
    far = 2 * math.hypot(y, z)
    n = max(2, round(far / 1.5))
    top = grid((-x, y, z), (2 * x, 0, 0), (0, -2 * y, -2 * z), max(1, round(x / 1.2)), n, color,
               lambda p: ((p[2] + z) / (2 * z) * far, p[0]))
    top.colors = [shade(c, 0.60 + 0.5 * (p[2] + z) / (2 * z)) for p, c in zip(top.positions, top.colors)]  # dirt gathers at its foot
    art.put(surface, top, frame=piece)
    for s in (-1, 1):
        corners = [(s * x, -y, z), (s * x, -y, -z), (s * x, y, z)]
        mesh = Mesh()
        mesh.face(corners if s > 0 else corners[::-1], shade(color, 0.7), uvs=[(p[2], p[1]) for p in (corners if s > 0 else corners[::-1])])
        art.put(surface, mesh, frame=piece)
    back = Mesh()
    back.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], shade(color, 0.6))
    art.put(surface, back, frame=piece)
    angle = math.degrees(math.atan2(y, z))
    for s in (-1, 1):
        art.put("steel", beam((0.09, 0.004, far / 2), 0, lines, faces="Y"), (s * (x - 0.16), 0.006, 0), quat(0, angle), piece)
    for lane, tone in ((-0.24, 0.48), (0.16, 0.56)):  # where tyres have gone up
        for s in (-0.78, 0.78):
            art.put(surface, beam((0.26, 0.002, far / 2 - 0.1), 0, shade(color, tone), faces="Y"), (lane * x + s, 0.004, 0), quat(0, angle), piece)
    for i in range(1, round(2 * x / 2.5)):  # joints between its plates
        art.put(surface, beam((0.03, 0.002, far / 2 - 0.1), 0, shade(color, 0.3), faces="Y"), (-x + i * 2 * x / round(2 * x / 2.5), 0.005, 0), quat(0, angle), piece)
    for i in range(1, round(far / 2.2)):  # treads
        t = -1 + 2 * i / round(far / 2.2)
        art.put("steel", beam((x - 0.4, 0.004, 0.05), 0, shade(color, 1.35), faces="Y"), (0, t * y + 0.006, t * z), quat(0, angle), piece)


# ── Quays ──────────────────────────────────────────────────────────────────


def yard(x, z):
    """Where the ground is asphalt instead of concrete."""
    return z < -8 or x < DOCK[0] - 8 and z < 56 or x > DOCK[1] + 7


def ground(art, piece):
    x0, x1 = piece.position[0] - piece.half[0], piece.position[0] + piece.half[0]
    z0, z1 = piece.position[2] - piece.half[2], piece.position[2] + piece.half[2]
    y, size, r = piece.position[1] + piece.half[1], 2.5, random.Random(int(x0 * 7 + z0))
    nx, nz = math.ceil((x1 - x0) / size - 1e-6), math.ceil((z1 - z0) / size - 1e-6)
    for i in range(nx):
        for k in range(nz):
            a, c = x0 + i * size, z0 + k * size
            b, d = min(a + size, x1), min(c + size, z1)
            dark = piece.tag == "quay" and yard((a + b) / 2, (c + d) / 2)
            tone = r.uniform(0.94, 1.04) if dark else r.uniform(0.80, 1.05) * (0.8 if r.random() < 0.07 else 1.0)
            color = shade(WET if dark else CONCRETE, tone * (0.12 if piece.tag == "dock_floor" else 1.0))
            art["asphalt" if dark else "concrete"].face([(a, y, d), (b, y, d), (b, y, c), (a, y, c)], color,
                                                        uvs=[(p, q) for p, q in ((a, d), (b, d), (b, c), (a, c))])


def feet(art, x0, x1, z0, z1, wide=1.1):
    """Dark ground along the foot of what stands on it. Packing the file moves things by up
    to 4 mm: what lies closer than a centimetre may sink."""
    outer, inner = [(x0 - wide, z0 - wide), (x1 + wide, z0 - wide), (x1 + wide, z1 + wide), (x0 - wide, z1 + wide)], [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    for i in range(4):
        a, b, c, d = inner[i], inner[(i + 1) % 4], outer[(i + 1) % 4], outer[i]
        n = max(1, round(math.dist(a, b) / 2.5))
        at = lambda p, q, t: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
        for k in range(n):
            corners = [at(a, b, k / n), at(a, b, (k + 1) / n), at(d, c, (k + 1) / n), at(d, c, k / n)]
            middle = [sum(p[m] for p in corners) / 4 for m in (0, 1)]
            dark = yard(*middle)
            base, mesh = WET if dark else CONCRETE, Mesh()
            mesh.face([(x, 0.012, z) for x, z in corners], base, uvs=corners)
            mesh.colors = [shade(base, tone) for tone in (0.30, 0.30, 1.0, 1.0)]
            art["asphalt" if dark else "concrete"].add(mesh)


def wall_down(art, x0, z0, x1, z1, top, bottom, color=CONCRETE):
    """The dock's side, seen from its left as one goes from 0 to 1: steps of old concrete, and
    dark where the water stood."""
    along, high = (x1 - x0, 0, z1 - z0), top - bottom
    n = max(1, round(math.hypot(x1 - x0, z1 - z0) / 5))
    for a, b, dark in ((0, 0.22, 0.80), (0.22, 0.5, 0.34), (0.5, 1, 0.13)):
        art["concrete"].add(grid((x0, top - b * high, z0), along, (0, (b - a) * high, 0), n, 1, shade(color, dark),
                                 lambda p: (p[0] + p[2], p[1])))


def quays(art):
    x0, x1, z0, z1 = DOCK
    floor = DEEP + 1
    # Down to the low roads, and from these to the dock's floor.
    for z, way in ((z0, 1), (z1, -1)):
        a, b = (x0, x1) if way > 0 else (x1, x0)
        wall_down(art, a, z, b, z, 0, LOW)
        inner = z + way * LEDGE
        wall_down(art, a, inner, b, inner, LOW, floor)
    wall_down(art, x0, z1 - LEDGE, x0, z0 + LEDGE, 0, floor)
    wall_down(art, x1, z0 + LEDGE, x1, z1 - LEDGE, 0, floor)


def stripes(art, x0, x1, z0, z1, y):
    """Yellow and black beside an edge, on the ground: here it goes down."""
    long_x = x1 - x0 > z1 - z0
    count = max(1, round(max(x1 - x0, z1 - z0) / 1.2))
    for i in range(count):
        a, b, color = i / count, (i + 1) / count, YELLOW if i % 2 == 0 else INK
        lean = 0.5
        if long_x:
            p, q = x0 + (x1 - x0) * a, x0 + (x1 - x0) * b
            corners = [(p, z1), (q, z1), (min(q + lean, x1), z0), (min(p + lean, x1), z0)]
        else:
            p, q = z0 + (z1 - z0) * a, z0 + (z1 - z0) * b
            corners = [(x0, q), (x1, min(q + lean, z1)), (x1, min(p + lean, z1)), (x0, p)]
        flat(art, corners, color, y + 0.012, "paint")


def flat(art, corners, color, y=0.012, surface="paint"):
    """Paint on the ground: corners (x, z), either way round."""
    area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(corners, corners[1:] + corners[:1]))
    mesh = Mesh()
    mesh.face([(x, y, z) for x, z in (corners if area < 0 else corners[::-1])], color)
    art.put(surface, mesh)


def edges(art):
    """Wide, and only where no kerb stands: there one goes over."""
    x0, x1, z0, z1 = DOCK
    for a, b in ((-21, -12), (23, 32)):
        stripes(art, a, b, z0 - 3.0, z0, 0)
        stripes(art, a, b, z1, z1 + 3.0, 0)
    for x in ((x0 - 3.0, x0), (x1, x1 + 3.0)):
        stripes(art, *x, 17, 33, 0)
    for z in ((z0 + LEDGE - 1.8, z0 + LEDGE), (z1 - LEDGE, z1 - LEDGE + 1.8)):
        stripes(art, x0 + 20, -14, *z, LOW)
        stripes(art, 16, x1 - 20, *z, LOW)


def kerb(art, piece):
    """Old concrete that holds a car back, its top painted white once. Yellow and black is
    where nothing does."""
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.05, shade(IVORY, 0.72), step=2.5), frame=piece)
    art.put("paint", beam((max(x - 0.05, 0.02), 0.004, max(z - 0.05, 0.02)), 0, IVORY, faces="Y"), (0, y + 0.004, 0), frame=piece)


def dashes(art, a, b, wide, color=FADED, dash=2.0, gap=2.6, y=0.012):
    (ax, az), (bx, bz) = a, b
    far = math.hypot(bx - ax, bz - az)
    dx, dz = (bx - ax) / far, (bz - az) / far
    at = 0.0
    while at < far:
        to = min(at + dash, far)
        corners = [(ax + dx * t - dz * s, az + dz * t + dx * s) for t, s in ((at, -wide), (to, -wide), (to, wide), (at, wide))]
        flat(art, corners, color, y)
        at = to + gap


def lying(art, words, size, x, z, yaw, color=FADED, y=0.014, surface="paint"):
    """Letters on the ground, read by who drives along `yaw`."""
    art.put(surface, text(words, size, 0.0, color), (x, y, z), quat(yaw + 180, 90))


def markings(art):
    lanes = ((-4.0, WEST + 6, EAST - 6), ((ROW_A[0] + ROW_B[1]) / 2, WEST + 14, EAST - 14), ((ROW_B[0] + ROW_C[1]) / 2, WEST + 24, EAST - 24), (-54.5, WEST + 6, EAST - 6))
    for z, a, b in lanes:
        dashes(art, (a, z), (b, z), 0.09)
    dashes(art, (-68, -50), (-68, 58), 0.09)
    dashes(art, (77, -50), (77, 58), 0.09)
    dashes(art, (DOCK[0] + 4, 56), (DOCK[1] - 4, 56), 0.09)
    for x, z, words in ((-66, -8, "A"), (-66, -29.7, "B"), (-66, -40, "C")):
        lying(art, words, 4.2, x, z, 90)
    for x, z, words in ((70, -20, "A"), (64, -35, "B")):
        lying(art, words, 4.2, x, z, -90)
    lying(art, "SLOW", 2.4, -72, 8, 0)
    lying(art, "SLOWER", 2.0, 77, 14, 180)
    # Oil and water where the pickups wait: their light is seen on dark ground.
    r = random.Random(8)
    for (x, y, z), _ in drydock.build().pickups:
        if y in (0, LOW):
            surface, base, n = ("asphalt", WET, 16) if y == 0 and yard(x, z) else ("concrete", CONCRETE, 16)
            wide = [r.uniform(1.9, 2.7) for _ in range(n)]
            at = lambda k, part: (x + math.cos(k * 2 * math.pi / n) * wide[k % n] * part, y + 0.018, z - math.sin(k * 2 * math.pi / n) * wide[k % n] * part)
            for k in range(n):
                mesh = Mesh()
                mesh.face([(x, y + 0.018, z), at(k, 0.6), at(k + 1, 0.6)], shade(base, 0.35))
                mesh.face([at(k, 0.6), at(k, 1), at(k + 1, 1), at(k + 1, 0.6)], base)
                mesh.colors = [shade(base, tone) for tone in (0.35, 0.35, 0.35, 0.35, 1, 1, 0.35)]
                mesh.uvs = [(q[0], q[2]) for q in mesh.positions]
                art[surface].add(mesh)
    # The old rails of a smaller crane, sunk into the quay.
    for z in (DOCK[2] - 4.6, DOCK[3] + 4.0):
        for s in (-0.10, 0.10):
            flat(art, [(DOCK[0] - 6, z + s - 0.03), (DOCK[1] + 6, z + s - 0.03), (DOCK[1] + 6, z + s + 0.03), (DOCK[0] - 6, z + s + 0.03)], shade(STEEL, 0.8), 0.010, "metal")


def squares(art):
    """Where the crane takes things from, and where it sets them down: old paint, which
    says it all the time. The light that comes before it grabs is crane_mark."""
    layout = drydock.build()
    for x, y, z in layout.marks:
        corner(art, x, y + 0.014, z, MARK, (0.98, 0.30, 0.05), 0.35, 1.9)
        lying(art, "LIFT", 1.9, x - 0.6, z, 90, (0.98, 0.30, 0.05), y + 0.026)
    for x, y, z in layout.drops:
        if (x, z) in ((-40.5, 25), (65, 25)):
            continue
        corner(art, x, y + 0.014, z, 3.2, FADED, 0.12, 0.9)
        for turn in (45, -45):
            art.put("paint", beam((1.1, 0.003, 0.10), 0, FADED, faces="Y"), (x, y + 0.014, z), quat(turn))


def corner(art, x, y, z, far, color, wide, long):
    for sx in (-1, 1):
        for sz in (-1, 1):
            for w, d in ((long / 2, wide / 2), (wide / 2, long / 2)):
                art.put("paint", beam((w, 0.003, d), 0, color, faces="Y"), (x + sx * (far - w), y, z + sz * (far - d)))


# ── The walls around it ────────────────────────────────────────────────────


def walls(art):
    r = random.Random(12)
    # West and east: containers, three high.
    for x, out in ((WEST, 1), (EAST, -1)):
        joints = [SOUTH + (NORTH - SOUTH) * i / 10 for i in range(11)]
        bar(art, *sorted((x, x - out * 0.6)), 0, 0.3, SOUTH, NORTH, CONCRETE, "xXY", "concrete")
        for level in range(3):
            y0 = 0.3 + level * BOX
            for i, (a, b) in enumerate(zip(joints, joints[1:])):
                color = tint(r, STACKS[(i * 7 + level * 2 + (out > 0) * 3) % len(STACKS)] if r.random() < 0.8 else CHALK)
                side_x(art, x, out, y0, a, b, color)
    sheds(art)
    sea_wall(art)


def side_x(art, x, out, y0, z0, z1, color):
    """Like `side`, for a wall that looks along X."""
    part = Art(1)
    side(part, -(z1 - z0) / 2, (z1 - z0) / 2, y0, 0.0, 1, color)
    for name, mesh in part.surfaces.items():
        art[name].add(mesh, (x, 0, (z0 + z1) / 2), quat(90 * out))


def sheds(art):
    """South: the workshops, their gates closed."""
    r, z = random.Random(3), SOUTH
    wide = (EAST - WEST) / 6
    for i in range(6):
        a, b = WEST + i * wide, WEST + (i + 1) * wide
        color = shade((CHALK, SLATE, SAND, CHALK, MOSS, SAND)[i], 0.72)
        sheet(art, "ribbed", (a, 0.9, z - 0.05), (b - a, 0, 0), (0, 8.1, 0), color, 3.5, lambda p, q: (p, 2.7 - q * 0.31))
        bar(art, a, b, 0, 0.9, z - 0.3, z, CONCRETE, "ZY", "concrete")
        for s in (a, b - 0.3):
            bar(art, s, s + 0.3, 0, 9, z - 0.2, z - 0.0, shade(color, 0.6), "ZxX")
        # A gate, with a number over it.
        middle, w = (a + b) / 2 + (-3 if i % 2 else 3), 4.2
        sheet(art, "steel", (middle - w, 0, z - 0.02), (2 * w, 0, 0), (0, 6.0, 0), shade(color, 0.62), 2.1)
        for k in range(1, 12):
            bar(art, middle - w, middle + w, k * 0.5, k * 0.5 + 0.03, z - 0.02, z - 0.005, shade(color, 0.42), "Z")
        for s in (-1, 1):
            bar(art, middle + s * w - 0.15, middle + s * w + 0.15, 0, 6.2, z - 0.1, z, IVORY, "ZxX")
        bar(art, middle - w - 0.15, middle + w + 0.15, 6.0, 6.3, z - 0.1, z, IVORY, "Zy")
        art.put("paint", text(str(i + 1), 1.6, 0.0, IVORY), (middle, 7.4, z - 0.02))
        # Windows under the roof, a few of them lit.
        far = middle - w - 1.0 - a if i % 2 == 0 else b - (middle + w + 1.0)
        start = a + 0.8 if i % 2 == 0 else middle + w + 1.2
        for k in range(int((far - 0.6) / 2.0)):
            px = start + k * 2.0
            on = r.random() < 0.3
            bar(art, px, px + 1.6, 5.4, 7.0, z - 0.04, z - 0.01, (0.62, 0.47, 0.28) if on else (0.10, 0.13, 0.15), "Z", "lit" if on else "glass")
            bar(art, px - 0.08, px + 1.68, 5.3, 5.4, z - 0.05, z, IVORY, "ZY")
    # Roofs like the teeth of a saw, behind the wall's top.
    for i in range(14):
        a = WEST + i * (EAST - WEST) / 14
        mesh, w, high = Mesh(), (EAST - WEST) / 14, 3.4
        mesh.face([(a, 9, z - 0.2), (a + w, 9, z - 0.2), (a + w, 9 + high, z - 0.2)], shade(CHALK, 0.8))
        mesh.face([(a, 9, z - 0.2), (a + w, 9 + high, z - 0.2), (a + w, 9 + high, z - 14), (a, 9, z - 14)], shade(SLATE, 0.9))
        mesh.face([(a + w, 9, z - 14), (a + w, 9 + high, z - 14), (a + w, 9 + high, z - 0.2), (a + w, 9, z - 0.2)], (0.30, 0.36, 0.40))
        art.put("plain", mesh)


LAMPS = [WEST + (i + 0.5) * (EAST - WEST) / 14 for i in range(14)]  # on the north wall


def lamplight():
    """What they shed on it, wider the further down."""
    mesh, z = Mesh(), NORTH - 0.10
    for x in LAMPS:
        n = 6
        for i in range(n):  # in strips, or its shape would show
            u, v = i / n, (i + 1) / n
            at = lambda side, wide, y: (x + (0.5 - side) * wide, y, z)
            mesh.face([at(u, 9.5, 1.5), at(v, 9.5, 1.5), at(v, 2.2, 7.5), at(u, 2.2, 7.5)], (1.0, 0.62, 0.28), uvs=[(u, 1), (v, 1), (v, 0), (u, 0)])
    return mesh


def sea_wall(art):
    """North: concrete against the sea, and the dock's name on it. It is in its own shade
    all morning, so its lamps are still on."""
    r, z, n = random.Random(9), NORTH, 14
    wide = (EAST - WEST) / n

    def dirty(mesh, color):
        """Darker towards the ground."""
        mesh.colors = [shade(color, (0.72 + 0.28 * min(1.0, p[1] / 2.2)) * r.uniform(0.94, 1.04)) for p in mesh.positions]
        return mesh

    # Berths are painted in a colour and have a number, where the dock's name isn't.
    berths = {0: SLATE, 5: MOSS, 7: SLATE, 13: MOSS}
    for i in range(n):
        a, b = WEST + wide * i, WEST + wide * (i + 1)
        wall = grid((b, 0, z), (-wide, 0, 0), (0, 8.4, 0), 4, 5, uv=lambda p: (p[0], p[1]))
        art["concrete"].add(dirty(wall, shade(CONCRETE, 1.1 if i % 2 else 1.0)))
        bar(art, b - 0.35, b + 0.35, 0, 8.4, z - 0.02, z + 0.2, shade(CONCRETE, 0.7), "zxX", "concrete")
        if i in berths:
            panel = grid((b - 0.5, 1.9, z - 0.02), (1.0 - wide, 0, 0), (0, 5.8, 0), 4, 4, uv=lambda p: (p[0], p[1]))
            art["paint"].add(dirty(panel, shade(berths[i], 1.1)))
            art.put("paint", text(str(1 + sorted(berths).index(i)), 5.0, 0.0, FADED), ((a + b) / 2, 4.6, z - 0.05), quat(180))
    for x in LAMPS:
        bar(art, x - 0.35, x + 0.35, 7.55, 7.7, z - 0.45, z, INK)
        bar(art, x - 0.27, x + 0.27, 7.47, 7.56, z - 0.40, z - 0.08, (1.0, 0.62, 0.25), "yzxX", "glow")
    for y, thick in ((8.18, 0.11), (7.93, 0.07)):  # pipes, out of reach
        art.put("steel", tube([(WEST, y, z - 0.16), (EAST, y, z - 0.16)], thick, shade(STEEL, 0.8), 6, caps=False))
    bar(art, WEST, EAST, 8.4, 9.0, z - 0.02, z + 1.6, shade(CONCRETE, 1.05), "zyY", "concrete")
    bar(art, WEST, EAST, 1.1, 1.5, z - 0.03, z, IVORY, "z", "paint")
    for x, words in ((40, "DRYDOCK 7"), (-48, "DRYDOCK 7")):
        art.put("paint", text(words, 3.4, 0.0, FADED), (x, 5.0, z - 0.09), quat(180))


# ── The ship ───────────────────────────────────────────────────────────────


def ship(art):
    x0, x1, z0, z1 = SHIP
    hx0, hx1, ceiling = HOLD
    line = 1.6  # below it she is red
    floor = LOW - 0.4

    def plating(a, b, z, out, low, high, color):
        p, q = (a, b) if out > 0 else (b, a)
        n = max(1, round((high - low) / 1.7))
        for i in range(n):
            y0, y1 = low + (high - low) * i / n, low + (high - low) * (i + 1) / n
            tone = 0.94 if i % 2 else 1.04
            art["steel"].add(grid((p, y0, z), (q - p, 0, 0), (0, y1 - y0, 0), max(1, round((b - a) / 3)), 1, shade(color, tone), lambda v: (v[0], v[1])))

    for z, out in ((z0, -1), (z1, 1)):
        for a, b in ((x0, hx0), (hx1, x1)):
            plating(a, b, z, out, floor, line, RED_LEAD)
            plating(a, b, z, out, line + 0.35, DECK, HULL)
            plating(a, b, z, out, line, line + 0.35, IVORY)
        plating(hx0, hx1, z, out, ceiling, DECK, HULL)
        # Down there she gets narrower. Only who falls comes near.
        steps = ((LOW - 0.4, 0.0), (-7.5, 1.0), (-10.5, 3.2), (-12.0, 6.4))
        for (ya, ina), (yb, inb) in zip(steps, steps[1:]):
            za, zb = z - out * ina, z - out * inb
            p, q = (x0, x1) if out > 0 else (x1, x0)
            art["steel"].add(grid((p, yb, zb), (q - p, 0, 0), (0, ya - yb, za - zb), 24, 1, shade(RED_LEAD, max(0.10, 0.72 + 0.06 * ya)), lambda v: (v[0], v[1])))
    for x, out in ((x0, -1), (x1, 1)):
        a, b = (z0, z1) if out < 0 else (z1, z0)
        for low, high, color in ((-12.0, line, RED_LEAD), (line, line + 0.35, IVORY), (line + 0.35, DECK, HULL)):
            art["steel"].add(grid((x, low, a), (0, 0, b - a), (0, high - low, 0), 8, max(1, round((high - low) / 2)), color, lambda v: (v[2], v[1])))
    # Ribs of the plating, and anchors.
    for x in range(int(x0) + 6, int(x1), 9):
        if hx0 - 1 < x < hx1 + 1:
            continue
        for z, out in ((z0, -1), (z1, 1)):
            bar(art, x - 0.05, x + 0.05, floor, DECK, *sorted((z, z + out * 0.012)), shade(HULL, 0.6), "zZ")
    # The name, at the bow on both sides and on the stern.
    for z, out in ((z0, -1), (z1, 1)):
        art.put("paint", text("PATIENCE", 2.3, 0.0, IVORY), (x0 + 13.5, 3.6, z + out * 0.02), quat(0 if out > 0 else 180))
    art.put("paint", text("PATIENCE", 2.0, 0.0, IVORY), (x1 + 0.02, 3.8, 25), quat(90))
    art.put("paint", text("PATIENCE", 2.0, 0.0, IVORY), (x0 - 0.02, 3.8, 25), quat(-90))
    for z, out in ((z0, -1), (z1, 1)):
        for i in range(9):  # how deep she lies, when she does
            bar(art, x0 + 1.0, x0 + 1.0 + (0.7 if i % 2 else 0.4), -3.4 + i * 0.55, -3.33 + i * 0.55, *sorted((z, z + out * 0.014)), IVORY, "zZ", "paint")
        for x in [x0 + 27 + i * 2.2 for i in range(4)] + [x1 - 24 + i * 2.2 for i in range(9)]:
            if hx0 - 1 < x < hx1 + 1:
                continue
            art.put("steel", lathe([(0.34, 0), (0.34, 0.05), (0.25, 0.05)], IVORY, 14), (x, 3.9, z), quat(0, -90) if out > 0 else quat(180, -90))
            art.put("glass", lathe([(0.25, 0.02), (0, 0.02)], (0.05, 0.07, 0.09), 14), (x, 3.9, z), quat(0, -90) if out > 0 else quat(180, -90))
        # Where water has run down for years.
        r = random.Random(17 + out)
        for x in [x0 + 5 + i * 4.6 for i in range(20)]:
            if hx0 - 1 < x < hx1 + 1:
                continue
            wide, long = r.uniform(0.10, 0.30), r.uniform(1.6, 4.2)
            top = 4.9 if r.random() < 0.6 else 1.6
            mesh = Mesh()
            points = [(x - wide, top, z + out * 0.010), (x + wide, top, z + out * 0.010), (x + wide * 0.4, top - long, z + out * 0.010), (x - wide * 0.3, top - long * 0.9, z + out * 0.010)]
            mesh.face(points[::-1] if out > 0 else points, (0.20, 0.085, 0.040) if top > 4 else (0.24, 0.05, 0.03))
            art.put("steel", mesh)
        # The anchor, up in its place.
        ax = x0 + 4.6
        art.put("steel", lathe([(0.75, 0), (0.75, 0.05), (0.5, 0.05)], shade(HULL, 0.6), 16), (ax, 4.7, z), quat(0, -90) if out > 0 else quat(180, -90))
        for w, h, dx, dy in ((0.12, 0.95, 0, -0.75), (0.75, 0.16, 0, -1.65), (0.13, 0.36, -0.68, -1.35), (0.13, 0.36, 0.68, -1.35), (0.34, 0.09, 0, -0.10)):
            bar(art, ax + dx - w, ax + dx + w, 4.7 + dy - h, 4.7 + dy + h, *sorted((z, z + out * 0.05)), INK, "xXyYzZ", "steel")
    # Her deck.
    for i in range(12):
        for k in range(3):
            a, b = x0 + (x1 - x0) * i / 12, x0 + (x1 - x0) * (i + 1) / 12
            c, d = z0 + (z1 - z0) * k / 3, z0 + (z1 - z0) * (k + 1) / 3
            art["steel"].add(grid((a, DECK, d), (b - a, 0, 0), (0, 0, c - d), 3, 3, shade(DECKS, 0.92 + 0.12 * ((i * 5 + k * 3) % 4) / 3), lambda v: (v[2], v[0])))
    for a, b in ((-24.0, -8.5), (-1.5, 8.5), (19.5, 36.0)):  # hatches, flush with it
        for c, d in ((19.6, 19.85), (30.15, 30.4)):
            bar(art, a, b, DECK, DECK + 0.008, c, d, IVORY, "Y", "paint")
        for c in (a, b - 0.25):
            bar(art, c, c + 0.25, DECK, DECK + 0.008, 19.6, 30.4, IVORY, "Y", "paint")
    # Through her hold.
    inside = (0.17, 0.21, 0.18)
    sheet(art, "steel", (hx0, LOW, z1), (hx1 - hx0, 0, 0), (0, 0, z0 - z1), shade(DECKS, 0.5))
    sheet(art, "steel", (hx0, ceiling, z0), (hx1 - hx0, 0, 0), (0, 0, z1 - z0), shade(inside, 0.45))
    sheet(art, "steel", (hx0, LOW, z1), (0, 0, z0 - z1), (0, ceiling - LOW, 0), inside)
    sheet(art, "steel", (hx1, LOW, z0), (0, 0, z1 - z0), (0, ceiling - LOW, 0), inside)
    for i in range(6):
        z = z0 + 1.2 + i * 3.3
        for x, w in ((hx0, 1), (hx1, -1)):
            bar(art, *sorted((x, x + w * 0.03)), LOW, ceiling, z, z + 0.25, shade(inside, 0.55), "xXzZ")
        bar(art, hx0 + 3, hx1 - 3, ceiling - 0.05, ceiling - 0.02, z + 0.8, z + 1.0, (1.0, 0.86, 0.62), "y", "glow")
    for x0_, x1_ in ((hx0 - 0.35, hx0), (hx1, hx1 + 0.35)):  # a bright frame says that one can drive in
        for z, out in ((z0, -1), (z1, 1)):
            bar(art, x0_, x1_, LOW, ceiling + 0.35, *sorted((z, z + out * 0.015)), IVORY, "zZ", "paint")
    for z, out in ((z0, -1), (z1, 1)):
        bar(art, hx0, hx1, ceiling, ceiling + 0.35, *sorted((z, z + out * 0.015)), IVORY, "zZ", "paint")
    # What she stands on.
    for i in range(18):
        x = x0 + 3 + i * (x1 - x0 - 6) / 17
        for z in (22.2, 25, 27.8):
            bar(art, x - 0.6, x + 0.6, DEEP + 1, -12.0, z - 0.8, z + 0.8, (0.26, 0.20, 0.14), "xXzZ", "plain")
    house(art)
    art.put("steel", tube([(x1 - 0.7, DECK, 25), (x1 - 0.7, DECK + 7.4, 25)], 0.07, IVORY, 6))


def house(art):
    """The white house with the bridge on top. Below it is as wide as its piece."""
    x0, x1, z0, z1, top = TOWER
    levels = 4
    for i in range(levels):
        y0, y1 = DECK + (top - DECK) * i / levels, DECK + (top - DECK) * (i + 1) / levels
        for (ax, az), (bx, bz) in (((x0, z0), (x0, z1)), ((x0, z1), (x1, z1)), ((x1, z1), (x1, z0)), ((x1, z0), (x0, z0))):
            along = (bx - ax, 0, bz - az)
            far = math.hypot(along[0], along[2])
            bridge = i == levels - 1
            count = 1 if bridge else int(far / 2.4)
            # Its corners are between the windows: behind one they would be in the dark.
            art["steel"].add(grid((ax, y0, az), along, (0, y1 - y0, 0), max(4, count), 2, shade(IVORY, 1.0 - 0.03 * (i % 2)), lambda v: (v[0] + v[2], v[1])))
            nx, nz = -(bz - az) / far, (bx - ax) / far
            for k in range(count):
                t = (k + 0.5) / count
                w, h, up = (far / 2 - 0.35, 0.62, 1.45) if bridge else (0.55, 0.36, 1.40)
                yaw = math.degrees(math.atan2(nx, nz))
                at = (ax + along[0] * t + nx * 0.02, y0 + up, az + along[2] * t + nz * 0.02)
                on = not bridge and (i * 5 + k * 3 + round(far)) % 7 == 0
                art.put("lit" if on else "glass", beam((w, h, 0.012), 0, (0.62, 0.47, 0.28) if on else (0.07, 0.10, 0.12), faces="Z"), at, quat(yaw))
                art.put("steel", beam((w + 0.08, 0.05, 0.03), 0, shade(IVORY, 0.7), faces="yYZ"), (at[0], y0 + up - h - 0.05, at[2]), quat(yaw))
                for s in range(1, round(w / 0.8)) if bridge else ():
                    d = -w + 2 * w * s / round(w / 0.8)
                    art.put("steel", beam((0.05, h, 0.02), 0, IVORY, faces="xXZ"), (at[0] + along[0] / far * d, at[1], at[2] + along[2] / far * d), quat(yaw))
                if not bridge and (i * 7 + k * 5) % 3:
                    art.put("steel", beam((0.05 + 0.03 * (k % 3), 0.42, 0.006), 0, (0.42, 0.27, 0.17), faces="Z"), (at[0], y0 + up - h - 0.52, at[2]), quat(yaw))
    # Over everybody's head: the roof, a funnel, a mast.
    bar(art, x0 - 0.6, x1 + 0.6, top, top + 0.25, z0 - 2.6, z1 + 2.6, IVORY)
    # Low in the middle: there the boss's cab goes over her (lift.py).
    funnel = lathe([(1.9, -0.6), (1.85, 2.4), (1.8, 3.6), (1.78, 5.0), (1.9, 5.1), (1.9, 5.5), (1.6, 5.5), (1.5, 4.6), (0, 4.6)],
                   sides=20, colors=[BRICK, IVORY, BRICK, INK, INK, INK, INK, INK])
    funnel.positions = [(px * 0.75, py, pz * 1.25) for px, py, pz in funnel.positions]
    for z in (21.0, 29.0):
        art.put("steel", funnel, (x1 - 4.6, top + 0.25, z), quat(90, 10))
    for s in (-1, 1):
        # The bridge's wings, a boat under each, and air for the engine.
        a, b = sorted((25 + s * (z1 - 25), 25 + s * (z1 - 25 + 3.2)))
        bar(art, x0, x0 + 3.0, top - 2.9, top - 1.9, a, b, IVORY)
        art.put("steel", beam((0.10, 1.0, 0.10), 0, IVORY), (x0 + 0.2, top - 0.95, 25 + s * (z1 - 25 + 3.0)))
        boat = lathe([(0, -2.9), (0.62, -2.3), (0.95, -1.0), (1.0, 0), (0.95, 1.0), (0.62, 2.3), (0, 2.9)], RED_LEAD, 16)
        boat.positions = [(py, pz * 0.85 if pz < 0 else pz * 0.5, px) for px, py, pz in boat.positions]  # laid along the ship
        boat.normals = [(ny, nz, nx) for nx, ny, nz in boat.normals]
        boat.colors = [IVORY if at[1] > 0.02 else color for at, color in zip(boat.positions, boat.colors)]
        art.put("steel", boat, (x0 + 8.6, top - 1.7, 25 + s * (z1 - 25 + 1.4)))
        for k in (6.9, 10.3):
            art.put("steel", tube([(x0 + k, top - 2.2, 25 + s * (z1 - 25)), (x0 + k, top + 0.2, 25 + s * (z1 - 25 + 0.7)), (x0 + k, top + 0.1, 25 + s * (z1 - 25 + 1.5))], 0.10, IVORY, 6))
        art.put("steel", tube([(x0 + 6.4, top, 25 + s * 3.4), (x0 + 6.4, top + 1.6, 25 + s * 3.4), (x0 + 5.7, top + 2.1, 25 + s * 3.4)], [0.34, 0.34, 0.62], IVORY, 10))
        # Her own derricks, folded up.
        art.put("steel", tube([(x0 + 0.5, top, 25 + s * 3.6), (x0 + 0.5, top + 6.6, 25 + s * 3.6)], [0.26, 0.18], IVORY, 8))
        art.put("steel", tube([(x0 + 0.5, top + 0.8, 25 + s * 3.6), (x0 - 3.6, top + 7.2, 25 + s * 3.0)], [0.16, 0.10], IVORY, 6))
        art.put("steel", tube([(x0 + 0.5, top + 6.5, 25 + s * 3.6), (x0 - 3.6, top + 7.2, 25 + s * 3.0)], 0.03, INK, 4))
    bar(art, x0 + 0.35, x0 + 0.65, top + 2.9, top + 3.1, 21.4, 28.6, IVORY)
    art.put("steel", tube([(x0 + 3, top, 25), (x0 + 3, top + 3.3, 25)], 0.16, IVORY, 8))
    for y, w in ((top + 2.3, 1.7), (top + 3.0, 1.0)):
        bar(art, x0 + 2.92, x0 + 3.08, y, y + 0.14, 25 - w, 25 + w, IVORY)
    bar(art, x0 + 2.7, x0 + 3.3, top + 1.5, top + 1.7, 23.6, 26.4, IVORY)


def bulwark(art, piece):
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.04, IVORY, step=2.5), frame=piece)


def gangway(art, piece):
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.03, (0.34, 0.36, 0.35), step=2.4), frame=piece)
    for s in (-1, 1):  # light along its sides
        art.put("steel", beam((0.12, 0.004, z), 0, IVORY, faces="Y"), (s * (x - 0.16), y + 0.004, 0), frame=piece)
    for i in range(int(z / 0.6)):
        art.put("steel", beam((x - 0.4, 0.004, 0.04), 0, (0.52, 0.53, 0.50), faces="Y"), (0, y + 0.004, -z + 0.6 + i * 1.2), frame=piece)


def post(art, piece):
    x, y, z = piece.half
    art.put("steel", beam((x, y, z), 0.03, shade(HULL, 1.6), step=2.0), frame=piece)


# ── Far away, nearly lost in the haze ──────────────────────────────────────


def far_crane(art, x, z, yaw, size=1.0, color=(0.10, 0.12, 0.14), up=0.0):
    """A ship-to-shore crane, its arm raised or out over the water."""
    part, s = Art(2), size
    leg = lambda a, b, w: part.put("plain", tube([tuple(c * s for c in a), tuple(c * s for c in b)], w * s, color, 4))
    for px in (-9, 9):
        for pz in (-9, 9):
            leg((px, 0, pz), (px * 0.8, 40, pz), 0.9)
        leg((px, 14, -9), (px, 14, 9), 0.7)
        leg((px, 14, -9), (px * 0.8, 40, 9), 0.4)
    for px in (-7, 7):
        leg((px, 40, -9), (px, 40, 9), 0.9)
    for px in (-2.5, 2.5):
        leg((px, 41, -26), (px, 41, 12), 0.9)
        far = 52
        a = math.radians(up)
        leg((px, 41, 12), (px, 41 + far * math.sin(a), 12 + far * math.cos(a)), 0.8)
        leg((px, 58, 6), (px, 41 + 0.7 * far * math.sin(a), 12 + 0.7 * far * math.cos(a)), 0.25)
        leg((px, 58, 6), (px, 41, -24), 0.25)
        leg((px, 41, 9), (px, 58, 6), 0.7)
    part.put("plain", beam((3 * s, 2.2 * s, 5 * s), 0, shade(color, 0.9)), (0, 43.5 * s, -18 * s))
    for name, mesh in part.surfaces.items():
        art[name].add(mesh, (x, 0, z), quat(yaw))


def far_away():
    art, r = Art(9), random.Random(4)
    far_crane(art, 150, 120, -60, 1.0)
    far_crane(art, 195, 40, -75, 1.05, up=72)
    far_crane(art, 60, 160, 0, 0.95, up=74)
    far_crane(art, -20, 175, 0, 1.0)
    far_crane(art, -140, 130, 40, 1.0, up=70)
    far_crane(art, -165, -20, 90, 0.9)
    # A freighter at anchor, high with containers, and sheds behind the wall.
    for x, z, yaw, size in ((-90, 210, 80, 1.0), (170, 190, 100, 1.2)):
        part = Art(3)
        part.put("plain", beam((9 * size, 8 * size, 60 * size), 0, (0.16, 0.20, 0.24)), (0, 6 * size, 0))
        part.put("plain", beam((8 * size, 13 * size, 6 * size), 0, (0.62, 0.62, 0.60)), (0, 24 * size, -42 * size))
        for i in range(9):
            high = r.choice((3, 4, 5, 6))
            part.put("plain", beam((8 * size, high * 1.3 * size, 4.6 * size), 0, shade(r.choice(STACKS), 1.1)), (0, (14 + high * 1.3) * size, (-28 + i * 10.4) * size))
        for name, mesh in part.surfaces.items():
            art[name].add(mesh, (x, 0, z), quat(yaw))
    for i in range(16):
        x = -230 + i * 30
        w, h = r.uniform(10, 18), r.uniform(9, 22)
        art.put("plain", beam((w, h, 12), 0, shade((0.36, 0.38, 0.40), r.uniform(0.8, 1.1))), (x, h - 4, -130 - r.uniform(0, 60)))
    for x, z in ((-120, -110), (128, -96), (30, -150)):  # chimneys, tanks
        art.put("plain", lathe([(3.0, 0), (2.2, 58), (0, 58)], (0.46, 0.44, 0.42), 12), (x, 0, z))
    # Water all round it, which the haze swallows.
    for x0, x1, z0, z1 in ((-900, 900, NORTH, 900), (-900, 900, -900, SOUTH), (-900, WEST, SOUTH, NORTH), (EAST, 900, SOUTH, NORTH)):
        art.put("plain", grid((x0, -3, z1), (x1 - x0, 0, 0), (0, 0, z0 - z1), 1, 1, (0.16, 0.19, 0.20)))
    return art


# ── All of it ──────────────────────────────────────────────────────────────


def old_rubber():
    """Where tyres have turned and braked before."""
    r, mesh = random.Random(21), Mesh()
    curves = [((-72, -20), (-70, -4), (-52, -4)), ((60, -4), (76, -2), (77, 18)), ((-60, -22), (-40, -21), (-10, -23)), ((74, 30), (76, 50), (56, 57)),
              ((-70, 30), (-68, 54), (-44, 56)), ((66, -37), (76, -40), (75, -54)), ((-30, -3), (0, -5), (30, -3)), ((20, -55), (46, -53), (70, -56)),
              ((-74, -40), (-72, -55), (-50, -55))]
    for a, b, c in curves:
        points = [tuple((1 - t) ** 2 * a[k] + 2 * t * (1 - t) * b[k] + t * t * c[k] for k in (0, 1)) for t in [i / 14 for i in range(15)]]
        for s in (-0.75, 0.75):
            moved = [(x + s * r.uniform(0.9, 1.1), z + s * 0.6) for x, z in points]
            mesh.add(ribbon(moved, r.uniform(0.11, 0.15), 0.016))
    return mesh


def build():
    art = Art(5)
    count = 0
    for piece in drydock.build().pieces:
        tag = piece.tag
        if tag in ("quay", "low_road", "dock_floor"):
            ground(art, piece)
        elif tag == "stack":
            stack(art, piece, count)
            (x, _, z), (hx, _, hz) = piece.position, piece.half
            feet(art, x - hx, x + hx, z - hz, z + hz)
            count += 1
        elif tag == "plank":
            plate(art, piece)
        elif tag == "box_ramp":
            slope(art, piece, (0.13, 0.135, 0.135))
        elif tag == "kicker":
            slope(art, piece, (0.11, 0.105, 0.10), lines=FADED)
        elif tag == "ramp_foot":
            slope(art, piece, (0.13, 0.135, 0.13))
        elif tag == "low_ramp":
            slope(art, piece, shade(CONCRETE, 0.92), "concrete")
        elif tag == "bank":
            slope(art, piece, shade(CONCRETE, 0.98), "concrete", IVORY)
        elif tag == "kerb":
            kerb(art, piece)
        elif tag in ("bulwark", "scaffold_rail"):
            bulwark(art, piece)
        elif tag in ("gangway", "scaffold"):
            gangway(art, piece)
        elif tag == "post":
            post(art, piece)
    quays(art)
    edges(art)
    tunnel(art)
    ship(art)
    walls(art)
    markings(art)
    squares(art)
    return art
# ── The crane: its bridge runs along the dock, the trolley across it ───────


def bridge():
    """Two girders of steel, with the legs on the walls, where nobody drives."""
    art = Art(6)
    z0, z1, high = SOUTH - 3, NORTH + 3, 2.6
    count = 22
    step = (z1 - z0) / count
    for x in (-2.3, 2.3):
        for y in (BEAM + 0.8, BEAM + 0.8 + high):
            art.put("steel", beam((0.32, 0.24, (z1 - z0) / 2), 0.03, OCHRE_PAINT), (x, y, (z0 + z1) / 2))
        for i in range(count):
            a, b = z0 + i * step, z0 + (i + 1) * step
            lo, hi = (BEAM + 0.8, BEAM + 0.8 + high) if i % 2 == 0 else (BEAM + 0.8 + high, BEAM + 0.8)
            art.put("steel", tube([(x, lo, a), (x, hi, b)], 0.13, shade(OCHRE_PAINT, 0.9), 5, caps=False))
    for i in range(0, count + 1, 2):
        art.put("steel", beam((2.0, 0.12, 0.12), 0, shade(OCHRE_PAINT, 0.85)), (0, BEAM + 0.8 + high, z0 + i * step))
    for z in (SOUTH - 1, NORTH + 1):
        for x in (-5.5, 5.5):
            foot, head = (x, 9.6, z), (x * 0.45, BEAM + 0.8, z)
            art.put("steel", tube([foot, head], 0.42, OCHRE_PAINT, 4))
            art.put("steel", beam((1.1, 0.35, 0.45), 0.04, INK), (x, 9.35, z))
        art.put("steel", beam((5.6, 0.32, 0.36), 0.03, OCHRE_PAINT), (0, 10.4, z))
        art.put("steel", beam((3.6, 0.22, 0.26), 0.03, OCHRE_PAINT), (0, 19.0, z))
        for s in (-1, 1):
            art.put("steel", tube([(s * 5.2, 10.4, z), (-s * 3.4, 19.0, z)], 0.14, shade(OCHRE_PAINT, 0.9), 5, caps=False))
    for x, y, z in ((-5.5, 10.95, SOUTH - 1), (5.5, 10.95, SOUTH - 1), (-5.5, 10.95, NORTH + 1), (5.5, 10.95, NORTH + 1)):  # it is at work
        art.put("lamp", lathe([(0.26, -0.24), (0.26, 0.12), (0.14, 0.30), (0, 0.32)], (1.0, 0.36, 0.02), 10), (x, y, z))
    return art


def trolley():
    """What runs along it: a winch."""
    art = Art(7)
    art.put("steel", beam((2.9, 0.28, 1.8), 0.05, shade(OCHRE_PAINT, 0.7)), (0, 0.35, 0))
    for z in (-0.9, 0.9):
        art.put("steel", tube([(-1.6, 1.0, z), (1.6, 1.0, z)], 0.42, (0.14, 0.14, 0.15), 12))
    return art


def cabin():
    """Beside the winch, with someone in it whom one never sees. The boss has its own: lift.py."""
    art = Art(9)
    art.put("steel", beam((0.95, 1.0, 1.0), 0.06, IVORY), (0, -1.0, 2.9))
    art.put("glass", beam((0.80, 0.55, 0.02), 0, (0.07, 0.10, 0.12)), (0, -1.05, 1.89))
    for s in (-1, 1):
        art.put("glass", beam((0.02, 0.55, 0.75), 0, (0.07, 0.10, 0.12)), (s * 0.96, -1.05, 2.8))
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
    art.put("steel", lathe([(0, 0), (r, 0), (r, 0.30), (r - 0.25, 0.5), (0, 0.5)][::-1], DARK, 28))
    art.put("paint", lathe([(r + 0.02, 0.05), (r + 0.02, 0.24)], YELLOW, 28))
    art.put("steel", lathe([(0.85, 0.45), (0.6, 0.62)], DARK, 16))
    art.put("paint", beam((1.1, 0.18, 1.1), 0.04, YELLOW), (0, 0.75, 0))
    for x in (-0.9, 0.9):  # where the cables are made fast
        for z in (-0.9, 0.9):
            art.put("steel", lathe([(0.13, 0.9), (0.13, 1.1), (0, 1.1)], DARK, 8), (x, 0, z))
    return art


def pull():
    """The light under it, in the colour of its marks: that is what holds a car."""
    mesh, high, n = Mesh(), 2.2, 24
    for i in range(n):
        (px, pz), (qx, qz) = ((math.sin(a), math.cos(a)) for a in (math.tau * i / n, math.tau * (i + 1) / n))
        for top, bottom in ((1.25, 1.9), (0.7, 1.1)):
            mesh.face([(px * bottom, -high, pz * bottom), (qx * bottom, -high, qz * bottom), (qx * top, 0, qz * top), (px * top, 0, pz * top)], (1.0, 0.30, 0.05),
                      uvs=[(0, 1), (1, 1), (1, 0), (0, 0)], normals=[(px, 0, pz), (qx, 0, qz), (qx, 0, qz), (px, 0, pz)])
    return mesh


def curtain():
    mesh, a, high = Mesh(), MARK - 0.1, 4.0
    corners = [(-a, -a), (a, -a), (a, a), (-a, a)]
    for (px, pz), (qx, qz) in zip(corners, corners[1:] + corners[:1]):
        mesh.face([(px, 0, pz), (qx, 0, qz), (qx, high, qz), (px, high, pz)], (1.0, 0.20, 0.03), uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    return mesh


# ── What moves by itself ───────────────────────────────────────────────────

STEAM = (((50.4, 22.6, 25.0), 0, 0.9), ((50.4, 22.6, 25.0), 90, 0.9), ((-120, 58, -110), 45, 3.0), ((30, 58, -150), 0, 3.2), ((-62, 11.5, -64), 0, 0.9))


def gulls(seed):
    """Birds as long as they are wide, all at one point: the shader lets them circle."""
    r, mesh = random.Random(seed + 70), Mesh()
    white, grey, tip = (0.95, 0.95, 0.93), (0.42, 0.46, 0.50), (0.05, 0.05, 0.06)
    for _ in range(11):
        dice = tuple(r.uniform(-1, 1) for _ in range(3))
        size = r.uniform(1.3, 1.7)

        def flat(points, color):
            mesh.face([tuple(c * size for c in p) for p in points], color, normals=[dice] * len(points))

        flat([(0, 0, 0.55), (0.10, 0.03, 0.1), (0, 0.02, -0.5), (-0.10, 0.03, 0.1)], white)
        flat([(0, -0.10, 0.1), (0.10, 0.03, 0.1), (0, 0, 0.55), (-0.10, 0.03, 0.1)], shade(white, 0.7))
        for s in (-1, 1):
            flat([(s * 0.06, 0.03, 0.20), (s * 0.62, 0.07, 0.24), (s * 0.60, 0.06, 0.0), (s * 0.06, 0.03, -0.12)], grey)
            flat([(s * 0.62, 0.07, 0.24), (s * 1.12, 0.03, 0.02), (s * 0.60, 0.06, 0.0)], grey)
            flat([(s * 1.02, 0.036, 0.07), (s * 1.24, 0.02, -0.10), (s * 0.98, 0.036, 0.0)], tip)
    for s in (-1, 1):  # as large as their circles, or the camera leaves them out
        flat([(s * 26, 9 * s, s * 26)] * 3, white)
    return mesh


def flags():
    """Her owner's, on the mast and at the stern: no country's."""
    def cloth(long, high):
        mesh = Mesh()
        for i in range(2):
            for k in range(2):
                color = FLAG if i == k else IVORY
                mesh.add(grid((long * i / 2, high * (k - 1) / 2, 0), (long / 2, 0, 0), (0, high / 2, 0), 7, 2, color))
        return mesh
    return (("flag_mast", cloth(3.4, 1.9), (TOWER[0] + 3.1, TOWER[4] + 6.6, 25), 25), ("flag_stern", cloth(4.2, 2.4), (SHIP[1] - 0.6, DECK + 6.0, 25), 10))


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
