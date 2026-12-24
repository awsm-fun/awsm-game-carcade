"""Zest: a tiny lemon of a city car, and furious about it.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the
game collides with (app/src/sim/cars.c).

The lemon on its roof is where its six seeds will come from: the cut end shows them to
whoever drives, and they leave through the front, at SEEDS.
"""

import math

from bundle import Mesh, ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, arch_lips, body_shape, cabin_shape, lay_along, shell, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.31, 0.20, 0.68, 1.02, -1.00
PIPES = ((-0.105, 0.40, -1.62), (0.105, 0.40, -1.62))
SEEDS = (0.0, 1.58, -0.28)
RIND, PITH, FLESH = (0.86, 0.62, 0.025), (0.88, 0.84, 0.66), (0.92, 0.56, 0.03)

BODY = {
    1.47: (0.42, (0.44, 0.42), (0.60, 0.44), (0.66, 0.56), (0.62, 0.70), (0.50, 0.755), 0.77),
    1.37: (0.33, (0.52, 0.33), (0.70, 0.37), (0.755, 0.56), (0.71, 0.77), (0.56, 0.84), 0.86),
    1.02: (0.27, (0.58, 0.27), (0.77, 0.31), (0.815, 0.58), (0.765, 0.85), (0.61, 0.92), 0.95),
    0.55: (0.26, (0.60, 0.26), (0.745, 0.30), (0.775, 0.56), (0.755, 0.885), (0.68, 0.935), 0.965),
    -0.10: (0.26, (0.60, 0.26), (0.735, 0.30), (0.765, 0.56), (0.755, 0.90), (0.70, 0.935), 0.955),
    -0.58: (0.26, (0.60, 0.26), (0.745, 0.30), (0.775, 0.57), (0.760, 0.91), (0.70, 0.945), 0.955),
    -1.00: (0.27, (0.58, 0.27), (0.775, 0.31), (0.818, 0.60), (0.780, 0.915), (0.69, 0.955), 0.965),
    -1.34: (0.33, (0.54, 0.33), (0.735, 0.37), (0.785, 0.60), (0.750, 0.905), (0.65, 0.950), 0.955),
    -1.47: (0.41, (0.48, 0.41), (0.665, 0.44), (0.715, 0.60), (0.690, 0.865), (0.60, 0.910), 0.915),
}

#        z      waist          roof's edge    roof          crown
CABIN = [(0.93, (0.69, 0.925), (0.62, 0.935), (0.52, 0.945), 0.965),
         (0.42, (0.725, 0.915), (0.615, 1.345), (0.52, 1.410), 1.435),
         (-0.25, (0.735, 0.925), (0.625, 1.400), (0.53, 1.460), 1.480),
         (-0.98, (0.725, 0.935), (0.605, 1.365), (0.51, 1.420), 1.440),
         (-1.40, (0.67, 0.900), (0.615, 0.925), (0.53, 0.935), 0.945)]
WINDOWS = {(0, 2), (0, 3), (3, 2), (3, 3), (0, 0), (0, 5), (1, 0), (1, 5), (2, 0), (2, 5)}

LAY = lay_along(((1.47, 2.30), (0.95, 0.92), (0.43, 0.15), (-0.47, -0.75), (-0.98, -1.30), (-1.38, -1.95), (-1.47, -2.26)),
                ((1.47, 2.30), (0.62, 0.62), (-0.55, -0.55), (-1.47, -2.26)))


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.40
    if s == t and s in (1, 3):
        return 0.35
    return 1.0 if s in (0, 4) and s == t else 0.0


def slice_(radius, seeds=True):
    """A lemon cut in half, seen from +Y: rind, pith, six pieces, and a seed in each."""
    mesh = Mesh()
    r = radius
    mesh.add(lathe([(r, -0.02), (r, 0.004), (r * 0.93, 0.004)], RIND, 30))
    mesh.add(lathe([(r * 0.93, 0.004), (0.0, 0.004)], PITH, 30))
    for i in range(6):
        a = math.radians(i * 60)
        half = math.radians(25)
        corners = [(0.10, 0.0)] + [(0.84, half * k / 3) for k in range(-3, 4)]
        points = []
        for k, (far, turn) in enumerate(corners):
            points.append((r * far * math.sin(a + turn), 0.010, r * far * math.cos(a + turn)))
        mesh.face(points, shade(FLESH, 0.92 + 0.08 * (i % 2)))
        if seeds:
            mesh.add(ball(r * 0.11, BLACK, sides=8), (r * 0.55 * math.sin(a), 0.008, r * 0.55 * math.cos(a)))
    return mesh


def lemon(r=0.185):
    """Lying along Z, cut towards the tail."""
    art = Art(6)
    skin = [(r, -0.17), (r * 1.02, -0.05), (r * 0.95, 0.06), (r * 0.72, 0.16), (r * 0.40, 0.225), (r * 0.26, 0.245), (r * 0.24, 0.285), (r * 0.12, 0.30), (0.0, 0.30)]
    forward = quat(0, -90)  # +Y to +Z
    art.put("trim", lathe(skin, RIND, 26, sharp=60), (0, 0, 0), forward)
    art.put("trim", slice_(r), (0, 0, -0.17), quat(0, 90))
    return art


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(5)
    axles = (FRONT, BACK)
    shell(art, body_shape(BODY, axles, RADIUS, corner=0.70, shoulder=0.45, sill=0.5, gap=0.07), cabin_shape(CABIN, WINDOWS, creases))
    wells(art, axles, RADIUS, x=0.765, deep=0.24, gap=0.07)
    arch_lips(art, axles, RADIUS, 0.785, gap=0.07, thick=0.026)
    art.put("trim", beam((0.55, 0.05, 1.20), 0.02, BLACK), (0, 0.28, 0.0))
    for s in (-1, 1):
        art.put("trim", beam((0.045, 0.045, 0.56), 0.015, BLACK), (s * 0.755, 0.285, 0.01))

    # ── The face: round eyes under one angry brow, and bared teeth ──
    for s in (-1, 1):
        at = (s * 0.425, 0.665, 1.480)
        turn = quat(s * 9, -90)
        art.put("metal", lathe([(0.128, -0.06), (0.134, 0.03), (0.110, 0.042), (0.106, 0.008)], CHROME, 24), at, turn)
        art.put("lamp", lathe([(0.106, 0.008), (0.075, 0.034), (0.0, 0.044)], shade(LAMP, 0.55), 18), at, turn)
        art.put("paint", beam((0.155, 0.040, 0.085), 0.018, (1, 1, 1)), (s * 0.415, 0.752, 1.500), quat(s * 7, 14, s * 20))
        art.put("lamp", beam((0.050, 0.020, 0.012), 0.005, shade(AMBER, 0.6)), (s * 0.56, 0.485, 1.458), quat(s * 14))
    art.put("trim", beam((0.27, 0.085, 0.02), 0.012, BLACK), (0, 0.555, 1.468))
    for i in range(7):
        x = (i - 3) * 0.074
        for y, turn, long in ((0.640, 180, 0.085 - 0.008 * abs(i - 3)), (0.470, 0, 0.060)):
            fang = lathe([(0.036, 0.0), (0.024, long * 0.5), (0.0, long)], shade(PITH, 0.9), 6, sharp=5)
            art.put("trim", fang, (x + (0.037 if turn == 0 else 0), y, 1.492), quat(0, 0, turn))
    bar = lambda y, w, z: [(-w, y, z - 0.12), (-w * 0.90, y, z - 0.02), (0, y, z), (w * 0.90, y, z - 0.02), (w, y, z - 0.12)]
    art.put("metal", tube(bar(0.40, 0.66, 1.53), 0.034, CHROME, 10))

    # ── Two guns on the hood, much too big for it ──
    art.put("trim", beam((0.19, 0.035, 0.17), 0.02, BLACK), (0, 0.955, 1.06), quat(0, -9))
    for s in (-1, 1):
        x = s * 0.105
        art.put("metal", tube([(x, 0.985, 0.98), (x, 0.965, 1.62)], 0.026, GUNMETAL, 10))
        art.put("metal", tube([(x, 0.967, 1.52), (x, 0.963, 1.68)], 0.042, shade(GUNMETAL, 0.7), 10))
        art.put("metal", beam((0.065, 0.05, 0.13), 0.012, shade(GUNMETAL, 0.8)), (x, 1.005, 1.02))
        for k in range(4):
            z = 1.24 + k * 0.05
            art.put("metal", tube([(x, 0.977, z), (x, 0.976, z + 0.02)], 0.037, GUNMETAL, 10))

    # ── Mirrors, handles, wipers ──
    for s in (-1, 1):
        art.put("trim", tube([(s * 0.715, 0.95, 0.60), (s * 0.80, 1.00, 0.57)], 0.014, BLACK, 6))
        art.put("paint", ball(0.070, (1, 1, 1), sides=12), (s * 0.825, 1.02, 0.56))
        art.put("metal", beam((0.012, 0.014, 0.06), 0.005, CHROME), (s * 0.772, 0.80, -0.36))
        art.put("trim", tube([(s * 0.36, 0.975, 0.88), (s * 0.08, 1.06, 0.77)], 0.008, BLACK, 5))
        art.put("trim", tube([(s * 0.715, 0.940, 0.84), (s * 0.745, 0.925, 0.42), (s * 0.752, 0.935, -0.25), (s * 0.745, 0.945, -0.96)], 0.012, BLACK, 6))
        art.put("trim", tube([(s * 0.738, 0.94, -0.14), (s * 0.640, 1.375, -0.14)], 0.020, BLACK, 6))

    # ── The roof: a lemon in its cradle, over the back window ──
    for name, mesh in lemon().surfaces.items():
        art.put(name, mesh, (SEEDS[0], SEEDS[1], SEEDS[2] - 0.32))
    for z in (-0.50, -0.70):
        art.put("metal", tube([(-0.26, 1.435, z), (-0.20, 1.52, z), (-0.12, 1.425, z), (0.12, 1.425, z), (0.20, 1.52, z), (0.26, 1.435, z)], 0.019, GUNMETAL, 7))
    art.put("paint", beam((0.53, 0.018, 0.085), 0.012, (1, 1, 1)), (0, 1.425, -1.055), quat(0, 6))
    art.put("tail", beam((0.10, 0.010, 0.008), 0.003, shade(RED, 1.2)), (0, 1.412, -1.143))

    # ── The tail: two round lamps, and pipes it has no right to ──
    for s in (-1, 1):
        at, back = (s * 0.475, 0.735, -1.445), quat(s * -7, 90)
        art.put("trim", lathe([(0.152, -0.05), (0.152, 0.012), (0.0, 0.012)], BLACK, 24), at, back)
        art.put("metal", lathe([(0.138, -0.05), (0.144, 0.026), (0.120, 0.036), (0.114, 0.010)], CHROME, 24), at, back)
        art.put("tail", lathe([(0.114, 0.012), (0.080, 0.028), (0.066, 0.031)], shade(RED, 0.35), 20), at, back)
        art.put("tail", lathe([(0.062, 0.020), (0.045, 0.042), (0.0, 0.050)], shade(RED, 2.0), 16), at, back)
        # It frowns at whoever follows, too.
        art.put("paint", beam((0.165, 0.034, 0.055), 0.014, (1, 1, 1)), (s * 0.462, 0.842, -1.478), quat(s * -7, 0, s * 17))
        art.put("lamp", beam((0.050, 0.018, 0.010), 0.004, shade(AMBER, 0.5)), (s * 0.50, 0.535, -1.475), quat(s * -7))
    art.put("trim", beam((0.27, 0.075, 0.015), 0.010, BLACK), (0, 0.735, -1.478))
    art.put("trim", text("ZEST", 0.150, 0.006, PITH, 1.1), (0, 0.735, -1.496), quat(180))
    art.put("trim", beam((0.50, 0.085, 0.035), 0.015, BLACK), (0, 0.435, -1.445))
    art.put("metal", tube(bar(0.575, 0.62, 1.525), 0.026, CHROME, 10), (0, 0, 0), quat(180))
    for x in (-0.42, -0.30, 0.30, 0.42):
        art.put("trim", beam((0.010, 0.085, 0.075), 0.004, GUNMETAL), (x, 0.385, -1.455))
    for x, y, z in PIPES:
        pipe = lathe([(0.066, -0.05), (0.074, 0.16), (0.086, 0.17), (0.086, 0.215), (0.066, 0.215), (0.058, 0.04), (0.0, 0.04)], sides=18,
                     colors=(CHROME, CHROME, CHROME, CHROME, BLACK, BLACK))
        art.put("metal", pipe, (x, y, z + 0.215), quat(0, 90))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: a slice of lemon in a chrome ring."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, PITH)
    art.put("metal", lathe([(rim - 0.03, -w * 0.7), (rim + 0.010, -w * 0.82), (rim + 0.012, w * 0.80), (rim, w * 0.88), (rim - 0.022, w * 0.80), (rim - 0.03, w * 0.4)], CHROME, 28), (0, 0, 0), lie)
    art.put("tyre", slice_(rim - 0.022, seeds=False), (w * 0.62, 0, 0), lie)
    art.put("metal", lathe([(0.030, w * 0.66), (0.026, w * 0.86), (0.0, w * 0.92)], CHROME, 12), (0, 0, 0), lie)
    return art
