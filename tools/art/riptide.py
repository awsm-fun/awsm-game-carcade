"""Riptide: a lifeguard's beach buggy. It is on duty, and nobody is allowed to leave the water.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the
game collides with (app/src/sim/cars.c): a narrow tub between four fat tyres, and an awning
on the roll cage.
"""

import math

from bundle import Mesh, ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, badge, lay_along, smooth_mesh, split, body_shape, tyre
from kit import Art, beam, lathe, shade, text, tube, two_sided
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.44, 0.34, 0.80, 1.08, -1.12
PIPES = ((-0.17, 0.92, -1.76), (0.17, 0.92, -1.76))
COARSE = 0.045  # its wreck
CREAM, ROPE, CAN = (0.84, 0.80, 0.70), (0.62, 0.48, 0.28), (0.86, 0.10, 0.04)

BODY = {
    1.72: (0.56, (0.20, 0.56), (0.34, 0.58), (0.38, 0.66), (0.35, 0.75), (0.24, 0.79), 0.80),
    1.52: (0.46, (0.30, 0.46), (0.45, 0.50), (0.49, 0.66), (0.46, 0.82), (0.33, 0.88), 0.90),
    1.00: (0.41, (0.36, 0.41), (0.51, 0.45), (0.55, 0.66), (0.52, 0.89), (0.40, 0.96), 0.99),
    0.62: (0.40, (0.42, 0.40), (0.60, 0.44), (0.66, 0.66), (0.62, 0.90), (0.50, 0.97), 1.00),
    0.50: (0.40, (0.44, 0.40), (0.64, 0.44), (0.72, 0.62), (0.70, 0.80), (0.62, 0.82), 0.62),
    -0.46: (0.40, (0.44, 0.40), (0.64, 0.44), (0.72, 0.62), (0.70, 0.80), (0.62, 0.82), 0.62),
    -0.62: (0.40, (0.42, 0.40), (0.58, 0.44), (0.63, 0.66), (0.60, 0.88), (0.48, 0.92), 0.93),
    -1.12: (0.44, (0.36, 0.44), (0.50, 0.48), (0.54, 0.66), (0.51, 0.84), (0.40, 0.88), 0.89),
    -1.38: (0.52, (0.32, 0.52), (0.45, 0.55), (0.48, 0.66), (0.45, 0.78), (0.35, 0.81), 0.82),
}

LAY = lay_along(((1.75, 2.30), (0.62, 0.62), (-0.60, -0.75), (-1.40, -2.26)),
                ((1.75, 2.30), (0.62, 0.62), (-0.55, -0.55), (-1.40, -2.26)), rise=0.10)


def tub(art):
    import bpy

    thing = body_shape(BODY, (), RADIUS, corner=0.5, shoulder=0.45, sill=0.5)
    bpy.context.view_layer.update()
    art.put("paint", split(thing, 0))
    for each in list(bpy.data.objects):
        bpy.data.objects.remove(each)


def guard(z, s):
    """A mudguard that floats over its tyre."""
    mesh, r, n, half = Mesh(), RADIUS + 0.085, 10, 0.205
    ring, turns = [], []
    for k in range(n + 1):
        a = math.radians(28 + 128 * k / n)  # from the front, over the top, to the back
        ring.append([(s * TRACK + x, RADIUS + (r + lift) * math.sin(a), z + (r + lift) * math.cos(a))
                     for x, lift in ((-half, -0.035), (-half * 0.8, 0.0), (0.0, 0.018), (half * 0.8, 0.0), (half, -0.035))])
        turns.append([(x, math.sqrt(1 - x * x) * math.sin(a), math.sqrt(1 - x * x) * math.cos(a)) for x in (-0.75, -0.35, 0.0, 0.35, 0.75)])
    for one, two in zip(ring, turns):
        for p, normal in zip(one, two):
            mesh.positions.append(p), mesh.normals.append(normal), mesh.uvs.append((0.0, 0.0)), mesh.colors.append((1, 1, 1))
    for k in range(n):
        for i in range(4):
            a, b = 5 * k + i, 5 * (k + 1) + i
            mesh.indices += [a, b + 1, b, a, a + 1, b + 1]
    inside = Mesh()
    for one, two in zip(ring, ring[1:]):
        low = lambda p: (p[0], p[1] - 0.014 * (p[1] - RADIUS) / r, p[2] - 0.014 * (p[2] - z) / r)
        for i in range(4):
            inside.face([low(p) for p in (one[i], two[i], two[i + 1], one[i + 1])], BLACK)
    return mesh, inside


def awning():
    """Striped cloth on the cage, sagging a little, with a scalloped edge."""
    paint, trim = Mesh(), Mesh()
    n, half, front, back = 9, 0.70, 0.50, -0.86
    for i in range(n):
        mesh = paint if i % 2 == 0 else trim
        color = (1, 1, 1) if i % 2 == 0 else CREAM
        a, b = -half + 2 * half * i / n, -half + 2 * half * (i + 1) / n
        up = lambda x, z: 1.605 - 0.05 * (x / half) ** 2 - 0.025 * math.sin((front - z) / (front - back) * math.pi)
        rows = [front, 0.05, -0.42, back]
        for z, y in zip(rows, rows[1:]):
            mesh.face([(a, up(a, z), z), (b, up(b, z), z), (b, up(b, y), y), (a, up(a, y), y)], color)
        for z, out in ((front, 0.035), (back, -0.035)):
            m = (a + b) / 2
            mesh.face([(a, up(a, z), z), (a, up(a, z) - 0.075, z + out), (m, up(m, z) - 0.125, z + out), (b, up(b, z) - 0.075, z + out), (b, up(b, z), z)], color)
    return two_sided(paint), two_sided(trim)


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(13)
    tub(art)
    for z in (FRONT, BACK):
        for s in (-1, 1):
            top, inside = guard(z, s)
            art.put("paint", top)
            art.put("trim", inside)
            # Arms, and a spring that one can see work for its money.
            for y in (0.40, 0.54):
                art.put("metal", tube([(s * 0.40, y + 0.06, z + 0.10), (s * 0.66, y, z)], 0.020, GUNMETAL, 6))
            art.put("metal", tube([(s * 0.46, 0.88, z - 0.06), (s * 0.62, 0.50, z - 0.02)], 0.022, CHROME, 7))
            for k in range(5):
                f = 0.2 + 0.13 * k
                at = (s * (0.46 + 0.16 * f), 0.88 - 0.38 * f, z - 0.06 + 0.04 * f)
                art.put("trim", lathe([(0.030, -0.012), (0.050, 0.0), (0.030, 0.012)], CAN, 10), at, quat(0, 0, s * -23))

    # ── The cage, and the awning on it ──
    for s in (-1, 1):
        art.put("metal", tube([(s * 0.60, 0.86, 0.60), (s * 0.655, 1.50, 0.42), (s * 0.655, 1.53, -0.52), (s * 0.60, 1.40, -0.92), (s * 0.44, 0.80, -1.40)], 0.030, CREAM, 8))
        art.put("metal", tube([(s * 0.655, 1.53, -0.46), (s * 0.62, 0.80, -0.52)], 0.030, CREAM, 8))
        art.put("metal", tube([(s * 0.68, 0.46, 0.52), (s * 0.76, 0.42, 0.36), (s * 0.76, 0.42, -0.36), (s * 0.68, 0.46, -0.48)], 0.030, CREAM, 8))
    for y, z, w in ((1.50, 0.42, 0.655), (1.53, -0.50, 0.655), (1.40, -0.92, 0.60)):
        art.put("metal", tube([(-w, y, z), (w, y, z)], 0.026, CREAM, 8))
    paint, trim = awning()
    art.put("paint", paint)
    art.put("trim", trim)

    # ── Inside: two seats, a wheel, no doors ──
    for s in (-1, 1):
        art.put("trim", beam((0.19, 0.06, 0.22), 0.03, BLACK), (s * 0.30, 0.68, -0.10))
        art.put("trim", beam((0.19, 0.27, 0.05), 0.04, BLACK), (s * 0.30, 0.95, -0.36), quat(0, 12))
        art.put("trim", beam((0.10, 0.07, 0.035), 0.02, CAN), (s * 0.30, 1.27, -0.43), quat(0, 12))
    art.put("trim", tube([(-0.30 + 0.13 * math.cos(a), 1.00 + 0.13 * math.sin(a), 0.33 - 0.05 * math.sin(a)) for a in (k * math.pi / 6 for k in range(13))], 0.016, BLACK, 6))
    art.put("glass", two_sided(plate((-0.56, 0.97, 0.60), (0.56, 0.97, 0.60), (0.58, 1.27, 0.50), (-0.58, 1.27, 0.50))))

    # ── The face: goggles, and a whistle between its teeth ──
    for s in (-1, 1):
        at, turn = (s * 0.27, 0.93, 1.50), quat(s * 6, -90)
        art.put("trim", lathe([(0.0, -0.13), (0.10, -0.11), (0.165, 0.0), (0.172, 0.05), (0.150, 0.062), (0.140, 0.02)], BLACK, 22), at, turn)
        art.put("lamp", lathe([(0.142, 0.020), (0.09, 0.045), (0.0, 0.056)], shade(LAMP, 0.55), 18), at, turn)
        art.put("trim", tube([(s * 0.42, 0.95, 1.46), (s * 0.50, 0.94, 1.10), (s * 0.55, 0.92, 0.70)], 0.020, BLACK, 6))
        art.put("lamp", beam((0.05, 0.022, 0.014), 0.006, shade(AMBER, 0.6)), (s * 0.26, 0.655, 1.735), quat(s * 14))
        # Two guns, on the bumper's arms.
        art.put("metal", tube([(s * 0.44, 0.64, 1.36), (s * 0.44, 0.64, 1.80)], 0.036, GUNMETAL, 10))
        art.put("metal", tube([(s * 0.44, 0.64, 1.72), (s * 0.44, 0.64, 1.84)], 0.050, CHROME, 10))
    art.put("trim", tube([(-0.10, 0.93, 1.60), (0.0, 0.95, 1.63), (0.10, 0.93, 1.60)], 0.026, BLACK, 7))
    art.put("metal", tube([(-0.62, 0.50, 1.52), (-0.50, 0.50, 1.72), (0.50, 0.50, 1.72), (0.62, 0.50, 1.52)], 0.040, CREAM, 9))
    art.put("metal", tube([(-0.30, 0.50, 1.72), (-0.24, 0.72, 1.76), (0.24, 0.72, 1.76), (0.30, 0.50, 1.72)], 0.022, CREAM, 7))

    # ── The tail: the engine is outside, and a ring for whoever goes overboard ──
    art.put("metal", beam((0.22, 0.15, 0.20), 0.04, GUNMETAL), (0, 0.80, -1.38))
    for s in (-1, 1):
        art.put("metal", beam((0.10, 0.075, 0.17), 0.02, CHROME), (s * 0.29, 0.86, -1.38), quat(0, 0, s * -28))
        x = s * 0.17
        pipe = lathe([(0.055, -0.30), (0.055, 0.10), (0.075, 0.20), (0.062, 0.20), (0.045, 0.02), (0.0, 0.02)], sides=16, colors=(CHROME, CHROME, CHROME, BLACK, BLACK))
        art.put("metal", pipe, (x, 0.92, -1.56), quat(0, 90))
        for y, color, r in ((0.80, shade(RED, 1.5), 0.082), (0.62, shade(AMBER, 0.45), 0.050)):
            at, turn = (s * 0.56, y, -1.50), quat(s * -6, 90)
            art.put("trim", lathe([(0.0, -0.09), (r + 0.02, -0.05), (r + 0.02, 0.020), (r, 0.024)], BLACK, 18), at, turn)
            art.put("tail" if r > 0.06 else "lamp", lathe([(r, 0.016), (r * 0.6, 0.040), (0.0, 0.048)], color, 14), at, turn)
        art.put("metal", tube([(s * 0.40, 0.66, -1.36), (s * 0.60, 0.70, -1.48)], 0.020, CREAM, 6))
        # A rescue can on each side: that is what one swims out with.
        can = lathe([(0.0, -0.36), (0.055, -0.34), (0.095, -0.24), (0.105, 0.0), (0.095, 0.24), (0.055, 0.34), (0.0, 0.36)], CAN, 14)
        art.put("trim", can, (s * 0.80, 1.17, -0.78), quat(0, 90))
        art.put("metal", tube([(s * 0.60, 1.10, -0.70), (s * 0.80, 1.17, -0.70)], 0.018, CREAM, 6))
        art.put("trim", tube([(s * 0.86, 1.27, -0.92), (s * 0.90, 1.32, -0.78), (s * 0.86, 1.27, -0.64)], 0.014, BLACK, 5))
    art.put("metal", tube([(-0.62, 0.50, -1.42), (-0.50, 0.50, -1.62), (0.50, 0.50, -1.62), (0.62, 0.50, -1.42)], 0.040, CREAM, 9))
    # The ring hangs on the cage, and the seat's mark in the ring.
    middle, lean = (0.0, 1.20, -1.22), -24
    ring = Mesh()
    for k in range(8):
        arc = [(0.255 * math.cos(a), 0.255 * math.sin(a), 0.0) for a in (math.radians(45 * k + 11.25 * j - 22.5) for j in range(5))]
        ring.add(tube(arc, 0.072, CAN if k % 2 else CREAM, 9, caps=False))
    art.put("trim", ring, middle, quat(0, lean))
    art.put("trim", lathe([(0.0, -0.012), (0.20, -0.012), (0.20, 0.012), (0.0, 0.012)], BLACK, 22), middle, quat(0, 90 + lean))
    art.put("badge", badge(0.135), (middle[0], middle[1] + 0.012, middle[2] - 0.032), quat(180, -lean))
    # Its name, between the lamps.
    art.put("trim", beam((0.40, 0.072, 0.014), 0.012, CREAM), (0, 0.625, -1.630))
    art.put("trim", text("RIPTIDE", 0.120, 0.006, CAN, 1.15), (0, 0.625, -1.650), quat(180))
    return art


def plate(*corners):
    mesh = Mesh()
    mesh.face(list(corners), (1, 1, 1))
    return mesh


def wheel():
    """Lying with its face towards +X, turning around X: a balloon for soft sand."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    profile = [(0.225, -w * 0.72), (0.33, -w), (0.405, -w * 0.86), (RADIUS, -w * 0.42), (RADIUS, w * 0.42), (0.405, w * 0.86), (0.33, w), (0.225, w * 0.72)]
    art.put("tyre", lathe(profile, BLACK, 32), (0, 0, 0), lie)
    for k in range(18):
        a = 360 / 18 * k
        t = math.radians(a)
        art.put("tyre", beam((w * 0.80, 0.016, 0.026), 0.006, shade(BLACK, 1.5)), (0, RADIUS * math.cos(t), RADIUS * math.sin(t)), quat(0, a))
    art.put("metal", lathe([(0.20, -w * 0.6), (0.232, -w * 0.76), (0.236, w * 0.74), (0.215, w * 0.80), (0.195, w * 0.5), (0.0, w * 0.34)], sides=24,
                              colors=(CREAM, CREAM, CREAM, CREAM, CREAM)), (0, 0, 0), lie)
    for k in range(5):
        t = 2 * math.pi * k / 5
        hole = lathe([(0.046, 0.0), (0.0, 0.004)], BLACK, 10)
        art.put("tyre", hole, (w * 0.47, 0.125 * math.cos(t), 0.125 * math.sin(t)), lie)
    art.put("tyre", ball(0.048, CAN, sides=10), (w * 0.36, 0, 0))
    return art
