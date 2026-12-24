"""Big Kahuna: a surfers' van. Tall, slow to anger, and then the sea comes with it.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the
game collides with (app/src/sim/cars.c); only the boards on the roof stick out of it.
"""

import math

from bundle import Mesh, ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, arch_lips, badge, body_shape, cabin_shape, lay_along, shell, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.40, 0.28, 0.87, 1.40, -1.36
PIPES = ((-0.62, 0.37, -2.30), (0.62, 0.37, -2.30))
COARSE = 0.045  # its wreck
WOOD, PALE, CREAM = (0.34, 0.135, 0.040), (0.62, 0.36, 0.15), (0.80, 0.72, 0.55)
CORAL, SEA, SUN = (0.90, 0.16, 0.09), (0.02, 0.42, 0.42), (0.95, 0.55, 0.05)

BODY = {
    2.27: (0.54, (0.64, 0.54), (0.84, 0.57), (0.90, 0.78), (0.87, 1.00), (0.70, 1.08), 1.11),
    2.10: (0.43, (0.74, 0.43), (0.97, 0.48), (1.02, 0.76), (0.985, 1.05), (0.84, 1.12), 1.14),
    1.40: (0.37, (0.76, 0.37), (1.00, 0.42), (1.045, 0.76), (1.02, 1.07), (0.90, 1.13), 1.15),
    0.00: (0.36, (0.76, 0.36), (0.99, 0.41), (1.040, 0.76), (1.02, 1.07), (0.90, 1.13), 1.15),
    -1.36: (0.37, (0.76, 0.37), (1.00, 0.42), (1.045, 0.76), (1.02, 1.07), (0.90, 1.13), 1.15),
    -2.12: (0.43, (0.74, 0.43), (0.97, 0.48), (1.02, 0.76), (0.985, 1.05), (0.84, 1.12), 1.14),
    -2.28: (0.52, (0.66, 0.52), (0.87, 0.55), (0.93, 0.78), (0.90, 1.02), (0.74, 1.09), 1.12),
}

#        z      waist          roof's edge    roof          crown
CABIN = [(2.15, (0.92, 1.10), (0.86, 1.12), (0.74, 1.13), 1.15),
         (1.74, (0.985, 1.09), (0.875, 1.72), (0.735, 1.885), 1.955),
         (0.70, (1.000, 1.09), (0.905, 1.76), (0.780, 1.950), 2.025),
         (-0.95, (1.000, 1.09), (0.905, 1.76), (0.780, 1.950), 2.025),
         (-2.00, (0.985, 1.09), (0.880, 1.73), (0.740, 1.895), 1.965),
         (-2.23, (0.93, 1.10), (0.87, 1.12), (0.75, 1.13), 1.15)]
WINDOWS = {(0, 2), (0, 3), (0, 0), (0, 5), (1, 0), (1, 5), (2, 0), (2, 5), (3, 0), (3, 5), (4, 2), (4, 3)}

_lay = lay_along(((2.30, 2.30), (1.75, 0.85), (0.45, 0.25), (-0.75, -0.95), (-1.95, -1.70), (-2.30, -2.26)),
                 ((2.30, 2.30), (0.62, 0.62), (-0.55, -0.55), (-2.30, -2.26)), rise=0.12)


def LAY(p, n):
    """The mark on the roof lies beside the boards."""
    x, y, z = _lay(p, n)
    return (max(-1.0, min(1.0, x + 0.36)) if p[1] > 1.6 and n[1] > 0.62 else x, y, z)


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.30
    if s == t and s in (1, 4):
        return 0.45
    return 1.0 if s in (0, 5) and s == t else 0.0


def board(long, wide, colors, bitten=False):
    """Lying along Z, nose forwards, its fins up. `colors`: the deck, and a stripe."""
    art, n, thick = Art(3), 18, 0.036
    left, right = [], []
    for k in range(n + 1):
        t = k / n  # 0 at the tail
        w = wide * min(1.0, (0.50 + 1.7 * t)) * math.sqrt(max(0.0, 1 - max(0.0, (t - 0.45) / 0.55) ** 2.6))
        z, rocker = (t - 0.5) * long, 0.16 * max(0.0, t - 0.6) ** 2 / 0.16 * 0.6
        gone = 0.0
        if bitten and 0.03 < t < 0.33:  # somebody was hungry
            gone = 0.80 * wide * math.sqrt(max(0.0, 1 - ((t - 0.18) / 0.15) ** 2)) + 0.035 * (k % 2)
        left.append((-w, rocker, z)), right.append((max(-w * 0.4, w - gone), rocker, z))
    mesh = Mesh()
    up = lambda p, y: (p[0], p[1] + y, p[2])
    for k in range(n):
        for y, flip in ((thick, False), (-thick, True)):
            for a, b in ((0.0, 0.42), (0.42, 0.58), (0.58, 1.0)):
                at = lambda m, f: up(tuple(left[m][i] + (right[m][i] - left[m][i]) * f for i in range(3)), y)
                corners = [at(k, a), at(k + 1, a), at(k + 1, b), at(k, b)]
                mesh.face(corners[::-1] if flip else corners, colors[1] if a == 0.42 else colors[0])
        for edge, flip in ((left, False), (right, True)):
            corners = [up(edge[k], -thick), up(edge[k + 1], -thick), up(edge[k + 1], thick), up(edge[k], thick)]
            mesh.face(corners[::-1] if flip else corners, CREAM)
    mesh.face([up(right[0], -thick), up(left[0], -thick), up(left[0], thick), up(right[0], thick)], CREAM)
    art.put("trim", mesh)
    fin = [(0.0, 0.0), (0.20, 0.0), (0.11, 0.10), (0.02, 0.20), (-0.05, 0.21), (-0.015, 0.10)]
    for x, size in ((0, 1.0), (-0.6 * wide, 0.75)) if bitten else ((0, 1.1), (-0.6 * wide, 0.75), (0.6 * wide, 0.75)):
        blade = Mesh()
        side = [(thick / 2, y * size, z * size) for z, y in fin]
        blade.face(side[::-1], BLACK)
        blade.face([(-a, y, z) for a, y, z in side], BLACK)
        for (_, ya, za), (_, yb, zb) in zip(side, side[1:] + side[:1]):
            blade.face([(-thick / 2, ya, za), (thick / 2, ya, za), (thick / 2, yb, zb), (-thick / 2, yb, zb)], BLACK)
        art.put("trim", blade, (x, thick, -0.5 * long + 0.10))
    return art["trim"]


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(9)
    axles = (FRONT, BACK)
    shell(art, body_shape(BODY, axles, RADIUS, corner=0.55, shoulder=0.35, sill=0.5), cabin_shape(CABIN, WINDOWS, creases))
    wells(art, axles, RADIUS, x=1.00, deep=0.32)
    arch_lips(art, axles, RADIUS, 1.02, thick=0.030)
    art.put("trim", beam((0.70, 0.06, 1.95), 0.02, BLACK), (0, 0.39, 0.0))

    # ── Wood: it was a summer's work ──
    for s in (-1, 1):
        art.put("trim", beam((0.022, 0.034, 1.92), 0.010, PALE), (s * 1.022, 1.085, -0.02))
        art.put("trim", beam((0.020, 0.030, 0.88), 0.010, PALE), (s * 1.012, 0.47, 0.02))
        for z in (0.72, -0.66):
            art.put("trim", beam((0.018, 0.29, 0.028), 0.008, PALE), (s * 1.030, 0.78, z))
        for z in (0.70, -0.12, -0.95):
            art.put("paint", tube([(s * 0.998, 1.10, z), (s * 0.972, 1.42, z), (s * 0.905, 1.765, z)], 0.040, (1, 1, 1), 8))
        art.put("metal", beam((0.012, 0.016, 0.075), 0.005, CHROME), (s * 1.048, 0.98, 0.56))
        art.put("metal", tube([(s * 1.03, 0.90, -0.30), (s * 1.03, 0.90, -1.60)], 0.012, CHROME, 6))
        art.put("trim", tube([(s * 0.96, 1.20, 1.86), (s * 1.12, 1.27, 1.90)], 0.015, BLACK, 6))
        art.put("metal", lathe([(0.0, -0.025), (0.085, -0.02), (0.095, 0.015), (0.0, 0.03)], CHROME, 16), (s * 1.135, 1.32, 1.90), quat(0, -90))

    # ── The face: sleepy eyes, a wooden nose, and a grin with all its teeth ──
    for s in (-1, 1):
        at, turn = (s * 0.60, 0.905, 2.235), quat(s * 8, -90)
        art.put("metal", lathe([(0.150, -0.08), (0.160, 0.03), (0.134, 0.045), (0.128, 0.010)], CHROME, 24), at, turn)
        art.put("lamp", lathe([(0.128, 0.010), (0.085, 0.036), (0.0, 0.048)], shade(LAMP, 0.55), 18), at, turn)
        art.put("paint", beam((0.170, 0.062, 0.060), 0.022, (1, 1, 1)), (s * 0.598, 0.975, 2.262), quat(s * 8, 14, s * -8))
        art.put("lamp", beam((0.055, 0.022, 0.012), 0.005, shade(AMBER, 0.6)), (s * 0.80, 0.685, 2.215), quat(s * 24))
        art.put("trim", tube([(s * 0.10, 1.17, 2.12), (s * 0.58, 1.36, 2.03)], 0.010, BLACK, 5))
    art.put("trim", beam((0.085, 0.165, 0.055), 0.030, WOOD), (0, 0.985, 2.285), quat(0, -6))
    art.put("trim", beam((0.135, 0.050, 0.075), 0.026, WOOD), (0, 0.835, 2.300))
    grin = lambda t: (0.52 * t, 0.625 + 0.105 * t * t, 2.292 - 0.050 * t * t)
    for k in range(8):
        a, b = grin(-1 + k / 4), grin(-1 + (k + 1) / 4)
        middle = tuple((a[i] + b[i]) / 2 for i in range(3))
        roll = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        art.put("trim", beam((0.072, 0.098, 0.022), 0.006, BLACK), middle, quat(0, 0, roll))
        for y in (0.044, -0.044):
            lean = math.radians(roll)
            art.put("trim", beam((0.055, 0.036, 0.018), 0.012, CREAM), (middle[0] - y * math.sin(lean), middle[1] + y * math.cos(lean), middle[2] + 0.018), quat(0, 0, roll))
    # Two guns that look like driftwood.
    for s in (-1, 1):
        x = s * 0.40
        art.put("metal", tube([(x, 0.470, 2.10), (x, 0.470, 2.52)], 0.034, GUNMETAL, 10))
        art.put("trim", tube([(x, 0.470, 2.38), (x, 0.470, 2.56)], 0.052, WOOD, 10))
    bumper = lambda z, w: [(-w, 0.47, z - 0.22), (-w * 0.93, 0.47, z - 0.05), (0, 0.47, z), (w * 0.93, 0.47, z - 0.05), (w, 0.47, z - 0.22)]
    art.put("trim", tube(bumper(2.34, 1.00), 0.060, PALE, 10))

    # ── The roof: a rack, and the boards ──
    for z in (1.05, -1.15):
        art.put("metal", tube([(-0.80, 1.90, z), (-0.76, 2.08, z), (0.76, 2.08, z), (0.80, 1.90, z)], 0.021, CHROME, 7))
        art.put("trim", tube([(-0.66, 2.10, z), (-0.62, 2.245, z), (0.02, 2.245, z), (0.06, 2.10, z)], 0.012, BLACK, 5))
    art.put("trim", board(3.55, 0.31, (SEA, SUN)), (-0.30, 2.135, -0.50), quat(-2))
    art.put("trim", board(3.20, 0.31, (CORAL, CREAM), bitten=True), (-0.31, 2.225, -0.72), quat(2.5))

    # ── The tail: two doors, a spare wheel that says whose it is, and its name ──
    art.put("trim", beam((0.010, 0.27, 0.012), 0.004, BLACK), (0, 0.80, -2.292))
    art.put("paint", tube([(0, 1.12, -2.245), (0, 1.55, -2.150), (0, 1.90, -2.035)], 0.034, (1, 1, 1), 8))
    for s in (-1, 1):
        for y, half in ((1.085, 0.74), (0.555, 0.78)):
            art.put("trim", beam((half / 2, 0.030, 0.018), 0.008, PALE), (s * half / 2, y, -2.292))
        art.put("trim", beam((0.028, 0.25, 0.018), 0.008, PALE), (s * 0.70, 0.82, -2.292))
        for y, color, r in ((0.955, shade(RED, 1.7), 0.074), (0.785, shade(RED, 0.6), 0.074), (0.640, shade(AMBER, 0.45), 0.050)):
            at, back = (s * 0.835, y, -2.245), quat(s * -10, 90)
            art.put("metal", lathe([(r + 0.018, -0.03), (r + 0.018, 0.020), (r, 0.026)], CHROME, 18), at, back)
            art.put("tail" if color[0] != AMBER[0] * 0.45 else "lamp", lathe([(r, 0.016), (r * 0.6, 0.042), (0.0, 0.050)], color, 14), at, back)
        for y in (1.02, 0.66):
            art.put("metal", beam((0.050, 0.014, 0.010), 0.004, CHROME), (s * 0.735, y, -2.312))
        art.put("trim", beam((0.16, 0.13, 0.012), 0.006, BLACK), (s * 0.84, 0.30, -1.92))
    spare = Art(1)
    tyre(spare, 0.335, 0.17, None)
    art.put("trim", spare["tyre"], (0, 0.845, -2.375), quat(90))
    art.put("trim", lathe([(0.262, 0.0), (0.250, 0.03), (0.0, 0.03)], CREAM, 28), (0, 0.845, -2.430), quat(0, 90))
    art.put("badge", badge(0.175), (0, 0.845, -2.4635), quat(180))
    art.put("trim", tube([(x, y, -z) for x, y, z in bumper(2.36, 1.00)], 0.060, PALE, 10))
    art.put("trim", beam((0.60, 0.082, 0.016), 0.012, WOOD), (0, 1.985, -2.115), quat(0, 0, 1.5))
    art.put("trim", text("BIG KAHUNA", 0.150, 0.006, CREAM, 1.05), (0, 1.985, -2.137), quat(180, 0, -1.5))
    for x, y, z in PIPES:
        pipe = lathe([(0.052, -0.05), (0.056, 0.17), (0.066, 0.18), (0.066, 0.215), (0.050, 0.215), (0.044, 0.04), (0.0, 0.04)], sides=16,
                     colors=(CHROME, CHROME, CHROME, CHROME, BLACK, BLACK))
        art.put("metal", pipe, (x, y, z + 0.215), quat(0, 90))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: a daisy on a white wall."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, None)
    art.put("tyre", lathe([(RADIUS - 0.045, w * 0.990), (RADIUS - 0.098, w * 0.90)], CREAM, 36), (0.003, 0, 0), lie)
    art.put("metal", lathe([(rim - 0.03, -w * 0.7), (rim + 0.010, -w * 0.82), (rim + 0.012, w * 0.80), (rim, w * 0.88), (rim - 0.022, w * 0.80), (rim - 0.03, w * 0.35), (0.0, w * 0.35)], sides=28,
                              colors=(CHROME, CHROME, CHROME, CHROME, CHROME, (0.05, 0.05, 0.055))), (0, 0, 0), lie)
    for i in range(8):
        a = math.radians(i * 45)
        petal = Mesh()
        points = [(w * 0.62, 0.155 + 0.090 * math.sin(k * math.pi / 5), 0.058 * math.cos(k * math.pi / 5)) for k in range(10)]
        petal.face(points[::-1], (0.88, 0.86, 0.80))
        art.put("tyre", petal, (0, 0, 0), quat(0, math.degrees(a)))
    art.put("tyre", ball(0.075, SUN, sides=12), (w * 0.56, 0, 0))
    return art
